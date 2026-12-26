#pragma once
#include <Arduino.h>
#include "config.h"

class AudioInput {
public:
  void begin();
  void setMode(InputSourceMode mode);
  void setForceZero(bool mute); // Плавный возврат стрелок в ноль при Standby/Mute
  bool isMuted() const { return _forceZero; }
  void update();                // Вызывается в главном цикле


  static constexpr uint8_t SPEC_BANDS = 28;
  float levelL() const { return _vuLevel[0]; }
  float levelR() const { return _vuLevel[1]; }
  float peakL()  const { return _peakLevel[0]; }
  float peakR()  const { return _peakLevel[1]; }
  const float* specBandsL() const { return _specVal[0]; }
  const float* specBandsR() const { return _specVal[1]; }
  const float* specPeaksL() const { return _specPeak[0]; }
  const float* specPeaksR() const { return _specPeak[1]; }

  void  resetPeaks();

private:
  InputSourceMode _mode = IN_ADC_AGC;
  bool     _i2sInstalled = false;
  bool     _forceZero    = false;

  float    _dcOffset[2]  = {2048.0f, 2048.0f};
  float    _agcPeak      = 0.25f;
  float _vuLevel[2]   = {0.0f, 0.0f};
  float _peakLevel[2] = {0.0f, 0.0f};
  uint32_t _peakHoldMs[2] = {0, 0};

  static constexpr uint16_t FFT_N = 256;
  float _fftBuf[2][FFT_N] = {};
  uint16_t _fftPos = 0;
  float _specVal[2][SPEC_BANDS]  = {};
  float _specPeak[2][SPEC_BANDS] = {};
  uint32_t _specPeakMs[2][SPEC_BANDS] = {};
  void _computeSpectrum(float dt, uint32_t now, float inputGain);


  uint32_t _lastStepMs   = 0;

  void _initI2S();
  void _deinitI2S();
  void _readAdcStereo(float& outL, float& outR);
  void _readI2sStereo(float& outL, float& outR);
};

extern AudioInput g_audio;

