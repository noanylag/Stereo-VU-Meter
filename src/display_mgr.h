#pragma once
#include <Arduino.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <Adafruit_GC9A01A.h>
#include "config.h"

 class DisplayManager {
  public:
  void begin(DisplayType type);
  void applyRotation();
  DisplayType type() const { return _type; }
  uint16_t width() const;
  uint16_t height() const;

  void fillScreen(uint16_t color, int8_t target = -1); // -1 = оба, 0 = L, 1 = R
  void drawRGBBitmap(int16_t x, int16_t y, const uint16_t* bitmap,
                     int16_t w, int16_t h, int8_t target = -1);

  // Доступ к объекту GFX для отрисовки заставки и текстовых элементов
  Adafruit_GFX* getGfx(uint8_t channel = 0);
  void selectChannel(int8_t target); // -1 = оба CS активны, 0 = CS_LEFT, 1 = CS_RIGHT

  // Управление подсветкой (0..255) и плавный fade
  void setBrightnessImmediate(uint8_t pwm);
  void fadeBrightnessTo(uint8_t targetPwm, uint16_t durationMs);
  void updateBrightness();
  uint8_t currentBrightness() const { return _currentPwm; }

private:
  DisplayType _type = DISP_SINGLE_NV3007;
  Adafruit_ST7789*  _nv3007 = nullptr;
  Adafruit_GC9A01A* _gcLeft = nullptr;
  Adafruit_GC9A01A* _gcRight = nullptr;

  uint8_t  _currentPwm = 0;
  uint8_t  _startPwm   = 0;
  uint8_t  _targetPwm  = 0;
  uint32_t _fadeStartMs = 0;
  uint16_t _fadeDurMs   = 0;
  bool     _fading      = false;

  void _initNV3007();
  void _initDualGC9A01A();
};

extern DisplayManager g_display;
