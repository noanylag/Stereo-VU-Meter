#include "web_setup.h"
#include "config.h"
#include "display_mgr.h"
#include "audio_input.h"
#include <driver/i2s_std.h>
#include <math.h>

AudioInput g_audio;

namespace {
i2s_chan_handle_t rx_chan = nullptr;
}


namespace {
constexpr i2s_port_t VU_I2S_PORT = I2S_NUM_0;
}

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
  _peakHold[0] = _peakHold[1] = 0.0f;
  _peakTime[0] = _peakTime[1] = millis();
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
    if (_vuLevel[ch] >= _peakHold[ch]) {
      _peakHold[ch] = _vuLevel[ch];
      _peakTime[ch] = now;
    } else if (now - _peakTime[ch] > 1200) {
      _peakHold[ch] = max(0.0f, _peakHold[ch] - 0.65f * dt);
    }
  }
}

