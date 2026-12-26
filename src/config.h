#pragma once
#include <Arduino.h>
#include "myoptions.h"

// Дисплеи (общая шина SPI)
constexpr int PIN_SPI_MOSI = OPT_SPI_MOSI;
constexpr int PIN_SPI_SCLK = OPT_SPI_SCLK;
constexpr int PIN_TFT_DC   = OPT_TFT_DC;
constexpr int PIN_TFT_RST  = OPT_TFT_RST;
constexpr int PIN_CS_LEFT  = OPT_CS_LEFT;
constexpr int PIN_CS_RIGHT = OPT_CS_RIGHT;
constexpr int PIN_TFT_BL   = OPT_TFT_BL;

// Аудиовходы и I2S
constexpr int PIN_AUDIO_L  = OPT_AUDIO_L;
constexpr int PIN_AUDIO_R  = OPT_AUDIO_R;
constexpr int PIN_I2S_BCK  = OPT_I2S_BCK;
constexpr int PIN_I2S_WS   = OPT_I2S_WS;
constexpr int PIN_I2S_DIN  = OPT_I2S_DIN;

// Внешнее управление (от усилителя / контроллера)
constexpr int PIN_EXT_DIM  = OPT_EXT_DIM;
constexpr int PIN_EXT_STBY = OPT_EXT_STBY;

// Кнопки управления (замыкание на GND)
#define PIN_BTN_MODE  OPT_BTN_MODE
#define PIN_BTN_SKIN  OPT_BTN_SKIN
#define PIN_BTN_SENS  OPT_BTN_SENS
#define PIN_BTN_WIFI  OPT_BTN_WIFI



// Внешнее управление от усилителя / Arduino
//#define PIN_EXT_DIM      3   // Внешний диммер (аналог 0-3.3В или День/Ночь)
//#define PIN_EXT_STBY    13   // Внешний Standby / Mute

// ============================================================================
// КОНСТАНТЫ РАЗМЕРОВ И ФАЙЛОВОЙ СИСТЕМЫ
// ============================================================================
#define ROUND_W         240
#define ROUND_H         240
#define ROUND_BYTES     (ROUND_W * ROUND_H * 2)   // 115 200 байт

#define STEREO_W        428
#define STEREO_H        142
#define STEREO_BYTES    (STEREO_W * STEREO_H * 2) // 121 552 байта

#define NV3007_SPI_HZ   20000000UL
#define GC9A01A_SPI_HZ  40000000UL

// ============================================================================
// ПЕРЕЧИСЛЕНИЯ РЕЖИМОВ
// ============================================================================
enum DisplayType : uint8_t {
  DISP_DUAL_GC9A01A = 0,
  DISP_SINGLE_NV3007 = 1
};

enum ViewMode : uint8_t {
  VIEW_ANALOG_NEEDLE = 0,
  VIEW_SEGMENT_BARS  = 1,
  VIEW_MAGIC_EYE     = 2,
  VIEW_SPECTRUM      = 3,
  VIEW_MODE_COUNT
};


enum InputSourceMode : uint8_t {
  IN_ADC_AGC  = 0,  // Аналог с автоуровнем
  IN_ADC_LINE = 1,  // Аналог линейный 0 дБ
  IN_ADC_SPK  = 2,  // Аналог выход усилителя
  IN_I2S_DIG  = 3,  // Цифровой вход I2S
  IN_MODE_COUNT
};

enum BrightnessMode : uint8_t {
  BL_100 = 0,
  BL_60  = 1,
  BL_25  = 2,
  BL_EXT = 3,
  BL_MODE_COUNT
};

enum ExtDimType : uint8_t {
  DIM_ANALOG_0_3V3 = 0,
  DIM_DIGITAL_DAY_NIGHT = 1
};

enum StandbyPolarity : uint8_t {
  STBY_OFF = 0,
  STBY_ACTIVE_LOW = 1,
  STBY_ACTIVE_HIGH = 2
};

// ============================================================================
// СТРУКТУРЫ НАСТРОЕК (NVS) И КОНФИГУРАЦИИ СКИНА (.cfg)
// ============================================================================
struct DeviceSettings {
  uint8_t displayType     = DISP_SINGLE_NV3007;
  uint8_t viewMode        = VIEW_ANALOG_NEEDLE;
  uint8_t inputMode       = IN_ADC_AGC;
  uint8_t brightnessMode  = BL_100;
  uint8_t roundSkinIdx    = 0;
  uint8_t stereoSkinIdx   = 0;
  uint8_t barStyleIdx     = 0;
  uint8_t eyeStyleIdx     = 0;    // 0 = EM4 (2 лепестка), 1 = EM1 (Крест), 2 = Круг
  uint8_t specStyleIdx    = 0;    // 0 = VFD бирюза (как на фото), 1 = Classic LED, 2 = Warm Amber
  uint8_t extDimType      = DIM_ANALOG_0_3V3;
  uint8_t stbyPolarity    = STBY_ACTIVE_LOW;
  bool    i2s32Bit        = true;   // true = 32-bit slot, false = 16-bit slot
  bool    i2sUseAgc       = false;  // false = точная шкала 0 dBFS, true = АРУ
  float   gainTrim        = 1.0f;   // Подстройка чувствительности (0.20 .. 3.00)
  uint16_t fadeSpeedMs    = 280;    // Время спада стрелки (80 .. 800 мс)
  bool    barIdleDot      = true;   // Дежурный 1-й сегмент дорожек в тишине
  bool    screenFlip180   = false;  // Переворот изображения на 180 градусов
};




struct SkinConfig {
  int16_t  cxL         = 110;
  int16_t  cxR         = 315;
  int16_t  cy          = 140;
  float    baseOffset  = 32.0f;
  float    needleLen   = 112.0f;
  float    minAngleDeg = -130.5f;
  float    maxAngleDeg = -49.5f;
  float    baseHalfW   = 1.35f;
  float    tipHalfW    = 0.55f;
  uint16_t needleColor = 0xA000;
};

extern DeviceSettings g_settings;
void loadSettings();
void saveSettings();
