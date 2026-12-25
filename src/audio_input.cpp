#include "audio_input.h"
#include <driver/i2s_std.h>
#include <math.h>
#include <driver/i2s_std.h>
#include <math.h>

AudioInput g_audio;

namespace {
i2s_chan_handle_t rx_chan = nullptr;

// Границы бинов БПФ (N=256) для 28 логарифмических полос (от баса к ВЧ)
constexpr uint8_t BAND_BIN_START[28] = {
  1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14, 16, 18,
  21, 24, 28, 32, 37, 43, 50, 58, 67, 77, 88, 100, 112, 120
};
constexpr uint8_t BAND_BIN_END[28] = {
  1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 13, 15, 17, 20,
  23, 27, 31, 36, 42, 49, 57, 66, 76, 87, 99, 111, 119, 127
};

void runFFT256(float* re, float* im) {
  constexpr uint16_t N = 256;
  uint16_t j = 0;
  for (uint16_t i = 0; i < N; ++i) {
    if (i < j) {
      float tr = re[i]; re[i] = re[j]; re[j] = tr;
      float ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
    uint16_t m = N >> 1;
    while (m >= 1 && j >= m) { j -= m; m >>= 1; }
    j += m;
  }
  for (uint16_t len = 2; len <= N; len <<= 1) {
    const float ang = -2.0f * 3.14159265f / len;
    const float wLenR = cosf(ang);
    const float wLenI = sinf(ang);
    for (uint16_t i = 0; i < N; i += len) {
      float wR = 1.0f, wI = 0.0f;
      const uint16_t half = len >> 1;
      for (uint16_t k = 0; k < half; ++k) {
        const uint16_t u = i + k;
        const uint16_t v = u + half;
        const float tR = re[v] * wR - im[v] * wI;
        const float tI = re[v] * wI + im[v] * wR;
        re[v] = re[u] - tR;
        im[v] = im[u] - tI;
        re[u] += tR;
        im[u] += tI;
        const float nextR = wR * wLenR - wI * wLenI;
        wI = wR * wLenI + wI * wLenR;
        wR = nextR;
      }
    }
  }
}
} // namespace

void AudioInput::begin() {

  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  pinMode(PIN_AUDIO_L, INPUT);
  pinMode(PIN_AUDIO_R, INPUT);

  // Быстрая калибровка постоянной составляющей (1.65 В) на старте
  uint32_t sumL = 0, sumR = 0;
  for (int i = 0; i < 64; ++i) {
    sumL += analogRead(PIN_AUDIO_L);
    sumR += analogRead(PIN_AUDIO_R);
  }
  _dcOffset[0] = sumL / 64.0f;
  _dcOffset[1] = sumR / 64.0f;

  setMode(static_cast<InputSourceMode>(g_settings.inputMode));
  _lastStepMs = millis();
}

void AudioInput::setMode(InputSourceMode mode) {
  _mode = mode;
  if (_mode == IN_I2S_DIG) {
    _initI2S();
  } else {
    _deinitI2S();
  }
  resetPeaks();
}

void AudioInput::setForceZero(bool mute) {
  if (_forceZero && !mute) {
    // При выходе из Standby сбрасываем пики, чтобы не было броска стрелки
    resetPeaks();
  }
  _forceZero = mute;
}

void AudioInput::resetPeaks() {
  _agcPeak = 0.25f;
  _vuLevel[0] = _vuLevel[1] = 0.0f;
  _peakLevel[0] = _peakLevel[1] = 0.0f;
  _peakHoldMs[0] = _peakHoldMs[1] = millis();
}


void AudioInput::_initI2S() {
  if (_i2sInstalled) return;
  i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_SLAVE);
  chan_cfg.dma_desc_num = 4;
  chan_cfg.dma_frame_num = 128;
  if (i2s_new_channel(&chan_cfg, nullptr, &rx_chan) != ESP_OK) return;

  i2s_std_config_t std_cfg = {};
  std_cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(48000);
  std_cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
      g_settings.i2s32Bit ? I2S_DATA_BIT_WIDTH_32BIT : I2S_DATA_BIT_WIDTH_16BIT,
      I2S_SLOT_MODE_STEREO);
  std_cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  std_cfg.gpio_cfg.bclk = static_cast<gpio_num_t>(PIN_I2S_BCK);
  std_cfg.gpio_cfg.ws   = static_cast<gpio_num_t>(PIN_I2S_WS);
  std_cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
  std_cfg.gpio_cfg.din  = static_cast<gpio_num_t>(PIN_I2S_DIN);

  if (i2s_channel_init_std_mode(rx_chan, &std_cfg) == ESP_OK &&
      i2s_channel_enable(rx_chan) == ESP_OK) {
    _i2sInstalled = true;
  } else {
    i2s_del_channel(rx_chan);
    rx_chan = nullptr;
  }
}

void AudioInput::_deinitI2S() {
  if (!_i2sInstalled || !rx_chan) return;
  i2s_channel_disable(rx_chan);
  i2s_del_channel(rx_chan);
  rx_chan = nullptr;
  _i2sInstalled = false;
}

void AudioInput::_readAdcStereo(float& outL, float& outR) {
  constexpr int samples = 48;
  float sqL = 0.0f, sqR = 0.0f;
  for (int i = 0; i < samples; ++i) {
    const float rawL = static_cast<float>(analogRead(PIN_AUDIO_L));
    const float rawR = static_cast<float>(analogRead(PIN_AUDIO_R));
    _dcOffset[0] += (rawL - _dcOffset[0]) * 0.002f;
    _dcOffset[1] += (rawR - _dcOffset[1]) * 0.002f;

    const float acL = (rawL - _dcOffset[0]) / 2048.0f;
    const float acR = (rawR - _dcOffset[1]) / 2048.0f;
    _fftBuf[0][_fftPos] = acL;
    _fftBuf[1][_fftPos] = acR;
    _fftPos = (_fftPos + 1) % FFT_N;
    sqL += acL * acL;
    sqR += acR * acR;
  }

  outL = sqrtf(sqL / samples);
  outR = sqrtf(sqR / samples);
}

void AudioInput::_readI2sStereo(float& outL, float& outR) {
  outL = outR = 0.0f;
  if (!_i2sInstalled || !rx_chan) return;

  size_t bytesRead = 0;
  if (g_settings.i2s32Bit) {
    int32_t buf[128];
    if (i2s_channel_read(rx_chan, buf, sizeof(buf), &bytesRead, 0) != ESP_OK || bytesRead < 8) return;
    const size_t frames = bytesRead / (2 * sizeof(int32_t));
    float sqL = 0.0f, sqR = 0.0f;
    for (size_t i = 0; i < frames; ++i) {
      const float l = static_cast<float>(buf[i * 2] >> 8) / 8388608.0f;
      const float r = static_cast<float>(buf[i * 2 + 1] >> 8) / 8388608.0f;
      _fftBuf[0][_fftPos] = l;
      _fftBuf[1][_fftPos] = r;
      _fftPos = (_fftPos + 1) % FFT_N;
      sqL += l * l;
      sqR += r * r;
    }

    outL = sqrtf(sqL / frames);
    outR = sqrtf(sqR / frames);
  } else {
    int16_t buf[128];
    if (i2s_channel_read(rx_chan, buf, sizeof(buf), &bytesRead, 0) != ESP_OK || bytesRead < 4) return;
    const size_t frames = bytesRead / (2 * sizeof(int16_t));
    float sqL = 0.0f, sqR = 0.0f;
    for (size_t i = 0; i < frames; ++i) {
      const float l = static_cast<float>(buf[i * 2]) / 32768.0f;
      const float r = static_cast<float>(buf[i * 2 + 1]) / 32768.0f;
      _fftBuf[0][_fftPos] = l;
      _fftBuf[1][_fftPos] = r;
      _fftPos = (_fftPos + 1) % FFT_N;
      sqL += l * l;
      sqR += r * r;
    }

    outL = sqrtf(sqL / frames);
    outR = sqrtf(sqR / frames);
  }
}


void AudioInput::update() {
  const uint32_t now = millis();
  const float dt = constrain((now - _lastStepMs) / 1000.0f, 0.002f, 0.05f);
  _lastStepMs = now;

  float rmsL = 0.0f, rmsR = 0.0f;
  if (!_forceZero) {
    if (_mode == IN_I2S_DIG) _readI2sStereo(rmsL, rmsR);
    else _readAdcStereo(rmsL, rmsR);
  }

  // Подавление микрошума в паузе
  const float noiseFloor = (_mode == IN_I2S_DIG) ? 0.0005f : 0.008f;
  if (rmsL < noiseFloor) rmsL = 0.0f;
  if (rmsR < noiseFloor) rmsR = 0.0f;

  float target[2] = {0.0f, 0.0f};
  const float frameMax = max(rmsL, rmsR);

  if (_mode == IN_ADC_AGC || (_mode == IN_I2S_DIG && g_settings.i2sUseAgc)) {
    if (frameMax > _agcPeak) {
      _agcPeak += (frameMax - _agcPeak) * 0.18f;
    } else {
      _agcPeak = max(0.06f, _agcPeak - 0.04f * dt);
    }
    const float gain = constrain(0.84f / _agcPeak, 0.5f, 14.0f);
    target[0] = constrain(rmsL * gain, 0.0f, 1.0f);
    target[1] = constrain(rmsR * gain, 0.0f, 1.0f);
  } else if (_mode == IN_ADC_LINE) {
    // 0 дБ (~0.775 В RMS -> ~0.47 от половины шкалы 1.65 В)
    target[0] = constrain(rmsL * 2.15f, 0.0f, 1.0f);
    target[1] = constrain(rmsR * 2.15f, 0.0f, 1.0f);
  } else if (_mode == IN_ADC_SPK) {
    // Выход усилителя (через делитель/ограничитель 10 кОм)
    target[0] = constrain(rmsL * 1.15f, 0.0f, 1.0f);
    target[1] = constrain(rmsR * 1.15f, 0.0f, 1.0f);
  } else {
    // Точная цифровая шкала I2S (0 dBFS = 1.0)
    target[0] = constrain(rmsL * 1.414f, 0.0f, 1.0f);
    target[1] = constrain(rmsR * 1.414f, 0.0f, 1.0f);
  }

  // Применяем пользовательскую подстройку чувствительности (20% .. 300%)
  const float trim = constrain(g_settings.gainTrim, 0.2f, 3.0f);
  target[0] = constrain(target[0] * trim, 0.0f, 1.0f);
  target[1] = constrain(target[1] * trim, 0.0f, 1.0f);

  // Для светодиодных дорожек делаем атаку и спад в 2 раза шустрее, чем для тяжёлой стрелки
  const bool isBars        = (g_settings.viewMode == VIEW_SEGMENT_BARS);
  const float releaseSec   = (constrain(g_settings.fadeSpeedMs, 80, 800) / 1000.0f) * (isBars ? 0.45f : 1.0f);
  const float attackSec    = isBars ? 0.008f : 0.022f;
  const float attackCoeff  = 1.0f - expf(-dt / attackSec);
  const float releaseCoeff = 1.0f - expf(-dt / releaseSec);


  for (uint8_t ch = 0; ch < 2; ++ch) {
    const float coeff = (target[ch] >= _vuLevel[ch]) ? attackCoeff : releaseCoeff;

    _vuLevel[ch] += (target[ch] - _vuLevel[ch]) * coeff;
    if (_vuLevel[ch] < 0.001f) _vuLevel[ch] = 0.0f;

    // Peak Hold (удержание пика 1.2 сек + плавное падение)
    if (_vuLevel[ch] >= _peakLevel[ch]) {
      _peakLevel[ch] = _vuLevel[ch];
      _peakHoldMs[ch] = now;
    } else if (now - _peakHoldMs[ch] > 1200) {
      _peakLevel[ch] = max(0.0f, _peakLevel[ch] - 0.65f * dt);
    }
  }

  if (g_settings.viewMode == VIEW_SPECTRUM) {
    _computeSpectrum(dt, now);
  }
}




void AudioInput::_computeSpectrum(float dt, uint32_t now) {
  static float re[FFT_N];
  static float im[FFT_N];
  const float trim = constrain(g_settings.gainTrim, 0.2f, 3.0f);
  const float att = 1.0f - expf(-dt / 0.012f);
  const float rel = 1.0f - expf(-dt / ((constrain(g_settings.fadeSpeedMs, 80, 800) / 1000.0f) * 0.55f));

  for (uint8_t ch = 0; ch < 2; ++ch) {
    for (uint16_t i = 0; i < FFT_N; ++i) {
      const float win = 0.5f * (1.0f - cosf(2.0f * 3.14159265f * i / (FFT_N - 1)));
      re[i] = _fftBuf[ch][(_fftPos + i) % FFT_N] * win;
      im[i] = 0.0f;
    }
    runFFT256(re, im);

    for (uint8_t b = 0; b < SPEC_BANDS; ++b) {
      float maxMag = 0.0f;
      for (uint8_t k = BAND_BIN_START[b]; k <= BAND_BIN_END[b]; ++k) {
        const float mag = sqrtf(re[k] * re[k] + im[k] * im[k]) / (FFT_N * 0.25f);
        if (mag > maxMag) maxMag = mag;
      }
      // Лёгкий подъём высоких частот для сбалансированного вида спектра + учёт чувствительности
      const float tilt = 1.0f + (b * 0.045f);
      float target = _forceZero ? 0.0f : constrain(powf(maxMag * trim * tilt, 0.65f), 0.0f, 1.0f);

      const float coeff = (target >= _specVal[ch][b]) ? att : rel;
      _specVal[ch][b] += (target - _specVal[ch][b]) * coeff;

      if (_specVal[ch][b] >= _specPeak[ch][b]) {
        _specPeak[ch][b] = _specVal[ch][b];
        _specPeakMs[ch][b] = now;
      } else if (now - _specPeakMs[ch][b] > 450) {
        _specPeak[ch][b] = max(0.0f, _specPeak[ch][b] - dt * 1.4f);
      }
    }
  }
}
