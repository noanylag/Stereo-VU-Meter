#pragma once

// ============================================================================
//  ПОЛЬЗОВАТЕЛЬСКИЕ НАСТРОЙКИ И РАСПИНОВКА (NoanyLag Stereo VU-Meter)
// ============================================================================

// --- 1. ПИНЫ ДИСПЛЕЕВ (SPI) ---
#define OPT_SPI_MOSI        9    // SDA
#define OPT_SPI_SCLK        8    // SCL
#define OPT_TFT_DC         11    // DC
#define OPT_TFT_RST        10    // RES
#define OPT_CS_LEFT        12    // CS (левый GC9A01A или единственный NV3007)
#define OPT_CS_RIGHT       14    // CS правого GC9A01A (для NV3007 не используется)
#define OPT_TFT_BL         13    // BL (ШИМ подсветки)

// --- 2. ПИНЫ КНОПОК (замыкание на GND) ---
#define OPT_BTN_MODE        4    // Переключение режимов (удержание 3 с на старте: тип экрана)
#define OPT_BTN_SKIN        5    // Перебор скинов / стилей внутри режима
#define OPT_BTN_SENS        6    // Перебор аудиовходов (удержание 1 с: яркость)
#define OPT_BTN_WIFI       18    // Вход / выход Wi-Fi настройки (на старте или удержание 1 с)

// --- 3. АУДИОВХОДЫ И ВНЕШНЕЕ УПРАВЛЕНИЕ ---
#define OPT_AUDIO_L         1    // Левый аналоговый канал (ADC1_CH0)
#define OPT_AUDIO_R         2    // Правый аналоговый канал (ADC1_CH1)
#define OPT_EXT_DIM         3    // Внешний вход диммера яркости (0..3.3 В или День/Ночь)
#define OPT_EXT_STBY        7    // Внешний вход Standby / Mute

// --- 4. ЦИФРОВОЙ ВХОД I2S (Slave / Sniffer) ---
#define OPT_I2S_BCK        15    // Bit Clock
#define OPT_I2S_WS         16    // Word Select (LRCK)
#define OPT_I2S_DIN        17    // Data In

// --- 5. ТОЧКА ДОСТУПА WI-FI (режим настройки) ---
#define OPT_WIFI_AP_SSID   "VU-Meter-Setup"
#define OPT_WIFI_AP_PASS   ""    // Оставьте пустым для открытой сети или укажите пароль (мин. 8 символов)

// --- 6. СТАРТОВЫЕ НАСТРОЙКИ ПО УМОЛЧАНИЮ (при первом запуске / сбросе NVS) ---
#define OPT_DEF_DISPLAY     1    // 0 = 2x GC9A01A (240x240), 1 = 1x NV3007 (428x142)
#define OPT_DEF_FLIP_180    false// Переворот экрана на 180 градусов по умолчанию
#define OPT_DEF_VIEW_MODE   0    // 0 = Стрелки, 1 = Дорожки, 2 = Магический глаз, 3 = Спектр
#define OPT_DEF_INPUT_MODE  0    // 0 = ADC АРУ, 1 = ADC LINE, 2 = ADC SPK, 3 = I2S DIG
#define OPT_DEF_GAIN_TRIM   1.0f // Базовый множитель чувствительности (1.0 = 100%)
#define OPT_DEF_FADE_MS     280  // Время спада стрелок/дорожек (80..800 мс)
#define OPT_DEF_BAR_IDLE    true // Горит ли дежурный 1-й сегмент дорожек в тишине

// --- 7. ТОНКАЯ КАЛИБРОВКА АУДИО И СПЕКТРА ---
#define OPT_ADC_NOISE_FLOOR 0.0065f // Порог отсечения шума в тишине для АЦП
#define OPT_AGC_MAX_GAIN    32.0f   // Максимальное усиление автомата АРУ
#define OPT_LINE_GAIN       6.5f    // Усиление в режиме ADC LINE
#define OPT_SPK_GAIN        1.5f    // Усиление в режиме ADC SPK
#define OPT_SPEC_SCALE      1.65f   // Масштаб высоты столбиков спектроанализатора
