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


  float levelL() const { return _vuLevel[0]; } // 0.0 .. 1.0 (с баллистикой VU)
  float levelR() const { return _vuLevel[1]; }
  float peakL()  const { return _peakHold[0]; } // 0.0 .. 1.0 (для пиковых маркеров дорожек)
  float peakR()  const { return _peakHold[1]; }
  void  resetPeaks();

private:
  InputSourceMode _mode = IN_ADC_AGC;
  bool     _i2sInstalled = false;
  bool     _forceZero    = false;

  float    _dcOffset[2]  = {2048.0f, 2048.0f};
  float    _agcPeak      = 0.25f;
  float    _vuLevel[2]   = {0.0f, 0.0f};
  float    _peakHold[2]  = {0.0f, 0.0f};
  uint32_t _peakTime[2]  = {0, 0};
  uint32_t _lastStepMs   = 0;

  void _initI2S();
  void _deinitI2S();
  void _readAdcStereo(float& outL, float& outR);
  void _readI2sStereo(float& outL, float& outR);
};

extern AudioInput g_audio;

