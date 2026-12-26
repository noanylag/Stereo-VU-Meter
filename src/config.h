#pragma once
#include <Arduino.h>

// ============================================================================
// РАСПИНОВКА ESP32-S3-ZERO (совместима с вашей разводкой дисплея yoRadio)
// ============================================================================
// Дисплеи (общая шина SPI)
constexpr int PIN_SPI_MOSI = 9;   // SDA
constexpr int PIN_SPI_SCLK = 8;   // SCL
constexpr int PIN_TFT_DC   = 11;  // DC
constexpr int PIN_TFT_RST  = 10;  // RES
constexpr int PIN_CS_LEFT  = 12;  // CS (левый GC9A01A или единственный NV3007)
constexpr int PIN_CS_RIGHT = 14;  // CS правого GC9A01A
constexpr int PIN_TFT_BL   = 13;  // BL (ШИМ подсветки)

// Внешнее управление (от усилителя / контроллера)
constexpr int PIN_EXT_DIM  = 3;   // Внешний диммер яркости (0..3.3 В или День/Ночь)
constexpr int PIN_EXT_STBY = 7;   // Внешний сигнал Standby / Mute


// Аналоговый аудиовход (ADC1)
#define PIN_AUDIO_L      1
#define PIN_AUDIO_R      2

// Цифровой аудиовход (I2S Slave / Sniffer)
#define PIN_I2S_BCK     15
#define PIN_I2S_WS      16
#define PIN_I2S_DIN     17

// Кнопки управления (замыкание на GND)
#define PIN_BTN_MODE     4   // Стрелки <-> Дорожки (удержание на старте: тип экрана)
#define PIN_BTN_SKIN     5   // Перебор скинов
#define PIN_BTN_SENS     6   // Вход/Чувствительность (удержание: яркость)
#define PIN_BTN_WIFI    18   // Отдельная кнопка входа в Wi-Fi Setup (на старте или удержание 1.5 с)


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
