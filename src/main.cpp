#include <Arduino.h>
#include <Preferences.h>
#include <LittleFS.h>
#include "config.h"
#include "display_mgr.h"
#include "audio_input.h"
#include "vu_renderer.h"
#include "web_setup.h"

DeviceSettings g_settings;
Preferences prefs;

void loadSettings() {
  prefs.begin("noanylag_vu", true);
  g_settings.displayType    = prefs.getUChar("disp", OPT_DEF_DISPLAY);
  g_settings.viewMode       = prefs.getUChar("view", OPT_DEF_VIEW_MODE);
  g_settings.inputMode      = prefs.getUChar("in", OPT_DEF_INPUT_MODE);
  g_settings.brightnessMode = prefs.getUChar("bl", BL_100);
  g_settings.roundSkinIdx   = prefs.getUChar("rSkin", 0);
  g_settings.stereoSkinIdx  = prefs.getUChar("sSkin", 0);
  g_settings.barStyleIdx    = prefs.getUChar("bStyle", 0);
  g_settings.eyeStyleIdx    = prefs.getUChar("eyeStyle", 0);
  g_settings.specStyleIdx   = prefs.getUChar("specStyle", 0);
  g_settings.extDimType     = prefs.getUChar("dimType", DIM_ANALOG_0_3V3);
  g_settings.stbyPolarity   = prefs.getUChar("stbyPol", STBY_ACTIVE_LOW);
  g_settings.i2s32Bit       = prefs.getBool("i2s32", true);
  g_settings.i2sUseAgc      = prefs.getBool("i2sAgc", false);
  g_settings.gainTrim       = prefs.getFloat("gainTrim", OPT_DEF_GAIN_TRIM);
  g_settings.fadeSpeedMs    = prefs.getUShort("fadeMs", OPT_DEF_FADE_MS);
  g_settings.barIdleDot     = prefs.getBool("barIdle", OPT_DEF_BAR_IDLE);
  g_settings.screenFlip180  = prefs.getBool("flip180", OPT_DEF_FLIP_180);
  prefs.end();
}


void saveSettings() {
  prefs.begin("noanylag_vu", false);
  prefs.putUChar("disp", g_settings.displayType);
  prefs.putUChar("view", g_settings.viewMode);
  prefs.putUChar("in", g_settings.inputMode);
  prefs.putUChar("bl", g_settings.brightnessMode);
  prefs.putUChar("rSkin", g_settings.roundSkinIdx);
  prefs.putUChar("sSkin", g_settings.stereoSkinIdx);
  prefs.putUChar("bStyle", g_settings.barStyleIdx);
  prefs.putUChar("eyeStyle", g_settings.eyeStyleIdx);
  prefs.putUChar("specStyle", g_settings.specStyleIdx);
  prefs.putUChar("dimType", g_settings.extDimType);
  prefs.putUChar("stbyPol", g_settings.stbyPolarity);
  prefs.putBool("i2s32", g_settings.i2s32Bit);
  prefs.putBool("i2sAgc", g_settings.i2sUseAgc);
  prefs.putFloat("gainTrim", g_settings.gainTrim);
  prefs.putUShort("fadeMs", g_settings.fadeSpeedMs);
  prefs.putBool("barIdle", g_settings.barIdleDot);
  prefs.putBool("flip180", g_settings.screenFlip180);
  prefs.end();
}

namespace {
struct ButtonState {
  uint8_t  pin;
  bool     lastRaw       = true;
  bool     stable        = true;
  uint32_t debounceMs    = 0;
  uint32_t pressStartMs  = 0;
  bool     longHandled   = false;
};

ButtonState btnMode{PIN_BTN_MODE};
ButtonState btnSkin{PIN_BTN_SKIN};
ButtonState btnSens{PIN_BTN_SENS};
ButtonState btnWifi{PIN_BTN_WIFI};


bool isStandbyActive() {
  if (g_settings.stbyPolarity == STBY_OFF) return false;
  const bool pinHigh = (digitalRead(PIN_EXT_STBY) == HIGH);
  return (g_settings.stbyPolarity == STBY_ACTIVE_HIGH) ? pinHigh : !pinHigh;
}

uint8_t computeTargetBrightnessPwm() {
  switch (g_settings.brightnessMode) {
    case BL_100: return 255;
    case BL_60:  return 150;
    case BL_25:  return 64;
    case BL_EXT: {
      if (g_settings.extDimType == DIM_DIGITAL_DAY_NIGHT) {
        return (digitalRead(PIN_EXT_DIM) == HIGH) ? 255 : 52;
      } else {
        const int raw = analogRead(PIN_EXT_DIM);
        return static_cast<uint8_t>(map(constrain(raw, 0, 4095), 0, 4095, 14, 255));
      }
    }
    default: return 255;
  }
}

void ensureSkinDirs() {
  if (!LittleFS.exists("/skins"))        LittleFS.mkdir("/skins");
  if (!LittleFS.exists("/skins/round"))  LittleFS.mkdir("/skins/round");
  if (!LittleFS.exists("/skins/stereo")) LittleFS.mkdir("/skins/stereo");
  if (!LittleFS.exists("/skins/bars"))   LittleFS.mkdir("/skins/bars");
}

// Возвращает: 0 = нет события, 1 = короткий клик, 2 = длинное удержание (1 сек)
uint8_t pollButton(ButtonState& b, uint32_t now) {
  const bool raw = (digitalRead(b.pin) == HIGH);
  if (raw != b.lastRaw) {
    b.lastRaw = raw;
    b.debounceMs = now;
  }
  if (now - b.debounceMs < 25) return 0;

  if (raw != b.stable) {
    b.stable = raw;
    if (!b.stable) { // Нажатие
      b.pressStartMs = now;
      b.longHandled = false;
    } else { // Отпускание
      if (!b.longHandled) return 1;
    }
  } else if (!b.stable && !b.longHandled && (now - b.pressStartMs >= 1000)) {
    b.longHandled = true;
    return 2;
  }
  return 0;
}
} // namespace

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BTN_MODE, INPUT_PULLUP);
  pinMode(PIN_BTN_SKIN, INPUT_PULLUP);
  pinMode(PIN_BTN_SENS, INPUT_PULLUP);
  pinMode(PIN_BTN_WIFI, INPUT_PULLUP);
  pinMode(PIN_EXT_STBY, INPUT_PULLUP);
  pinMode(PIN_EXT_DIM, INPUT);


  loadSettings();

  if (!LittleFS.begin(true)) {
    Serial.println("##[ERROR]# LittleFS mount failed");
  }
  ensureSkinDirs();

  // Проверка удержания BTN_MODE на старте (3 сек) -> переключение типа экрана
  if (digitalRead(PIN_BTN_MODE) == LOW) {
    const uint32_t t0 = millis();
    while (digitalRead(PIN_BTN_MODE) == LOW && (millis() - t0 < 3000)) {
      delay(10);
    }
    if (millis() - t0 >= 3000) {
      g_settings.displayType = (g_settings.displayType == DISP_SINGLE_NV3007)
          ? DISP_DUAL_GC9A01A : DISP_SINGLE_NV3007;
      saveSettings();
    }
  }

  g_display.begin(static_cast<DisplayType>(g_settings.displayType));

  // Проверка нажатия BTN_WIFI на старте -> запуск Wi-Fi портала настройки
  if (digitalRead(PIN_BTN_WIFI) == LOW) {
    startWebSetupPortal(); // Блокирующий режим до перезагрузки из браузера
  }


  // Стартовая заставка NoanyLag с плавным появлением (300 мс)
  g_renderer.showBootLogo();
  g_display.fadeBrightnessTo(computeTargetBrightnessPwm(), 300);

  // Пока светится заставка (~1.1 сек), в фоне инициализируем аудио и сканируем скины
  const uint32_t logoStart = millis();
  g_audio.begin();
  g_renderer.begin();
  while (millis() - logoStart < 1150) {
    g_display.updateBrightness();
    delay(5);
  }

  // Переход в рабочий режим и плавный тест-взмах стрелок на старт
  g_renderer.applyCurrentMode();
  for (int i = 0; i <= 20; ++i) {
    const float wave = sinf((i / 20.0f) * 3.14159265f) * 0.45f;
    g_renderer.render(wave, wave, wave, wave);
    delay(16);
  }
  g_renderer.render(0.0f, 0.0f, 0.0f, 0.0f);
}

void loop() {
  static uint32_t lastFrameMs   = 0;
  static uint32_t lastDimPollMs = 0;
  static bool     inStandby     = false;
  static uint32_t stbyStartMs   = 0;
  static bool     stbyFadedOut  = false;

  const uint32_t now = millis();
  g_display.updateBrightness();

  // 1. Обработка внешнего входа Standby / Mute
  const bool stbyNow = isStandbyActive();
  if (stbyNow && !inStandby) {
    inStandby = true;
    stbyStartMs = now;
    stbyFadedOut = false;
    g_audio.setForceZero(true);
  } else if (!stbyNow && inStandby) {
    inStandby = false;
    g_audio.setForceZero(false);
    g_display.fadeBrightnessTo(computeTargetBrightnessPwm(), 500);
  }

  if (inStandby) {
    g_audio.update();
    if (now - stbyStartMs < 450) {
      // Первые 450 мс стрелки плавно опускаются на ноль
      if (now - lastFrameMs >= 16) {
        lastFrameMs = now;
        g_renderer.render(g_audio.levelL(), g_audio.levelR(), g_audio.peakL(), g_audio.peakR());
      }
    } else if (!stbyFadedOut) {
      // Затем подсветка плавно гаснет до 0%
      stbyFadedOut = true;
      g_display.fadeBrightnessTo(0, 500);
    }
    delay(2);
    return;
  }

  // 2. Опрос 3 кнопок управления
  if (pollButton(btnMode, now) == 1) {
    g_settings.viewMode = (g_settings.viewMode + 1) % VIEW_MODE_COUNT;
    saveSettings();
    g_renderer.applyCurrentMode();
  }

  if (pollButton(btnSkin, now) == 1) {
    g_renderer.nextSkin();
  }

  const uint8_t sensEvt = pollButton(btnSens, now);
  if (sensEvt == 1) {
    g_settings.inputMode = (g_settings.inputMode + 1) % IN_MODE_COUNT;
    saveSettings();
    g_audio.setMode(static_cast<InputSourceMode>(g_settings.inputMode));
  } else if (sensEvt == 2) {
    g_settings.brightnessMode = (g_settings.brightnessMode + 1) % BL_MODE_COUNT;
    saveSettings();
    g_display.fadeBrightnessTo(computeTargetBrightnessPwm(), 200);
  }

  if (pollButton(btnWifi, now) == 2) {
    startWebSetupPortal(); // Вход в Wi-Fi Setup по удержанию кнопки на 1 сек в любой момент
  }

  // 3. Обновление внешнего диммера (раз в 50 мс)

  if (g_settings.brightnessMode == BL_EXT && (now - lastDimPollMs >= 50)) {
    lastDimPollMs = now;
    g_display.setBrightnessImmediate(computeTargetBrightnessPwm());
  }

  // 4. Захват аудио и рендер 60 FPS (16 мс)
  g_audio.update();
  if (now - lastFrameMs >= 16) {
    lastFrameMs = now;
    g_renderer.render(g_audio.levelL(), g_audio.levelR(), g_audio.peakL(), g_audio.peakR());
  }
}
