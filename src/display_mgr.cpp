#include "display_mgr.h"
#include <SPI.h>
#include <initializer_list>

DisplayManager g_display;

namespace {
void sendNV3007Cmd(Adafruit_ST7789* disp, uint8_t cmd,
                   std::initializer_list<uint8_t> data = {}) {
  if (data.size() == 0) {
    disp->sendCommand(cmd);
    return;
  }
  uint8_t buf[8];
  uint8_t len = 0;
  for (uint8_t v : data) buf[len++] = v;
  disp->sendCommand(cmd, buf, len);
}

void runNV3007InitSeq(Adafruit_ST7789* disp) {
  sendNV3007Cmd(disp, 0xFF, {0xA5});
  sendNV3007Cmd(disp, 0x9A, {0x08});
  sendNV3007Cmd(disp, 0x9B, {0x08});
  sendNV3007Cmd(disp, 0x9C, {0xB0});
  sendNV3007Cmd(disp, 0x9D, {0x16});
  sendNV3007Cmd(disp, 0x9E, {0xC4});
  sendNV3007Cmd(disp, 0x8F, {0x55, 0x04});
  sendNV3007Cmd(disp, 0x84, {0x90});
  sendNV3007Cmd(disp, 0x83, {0x7B});
  sendNV3007Cmd(disp, 0x85, {0x33});

  sendNV3007Cmd(disp, 0x60, {0x00});
  sendNV3007Cmd(disp, 0x70, {0x00});
  sendNV3007Cmd(disp, 0x61, {0x02});
  sendNV3007Cmd(disp, 0x71, {0x02});
  sendNV3007Cmd(disp, 0x62, {0x04});
  sendNV3007Cmd(disp, 0x72, {0x04});
  sendNV3007Cmd(disp, 0x6C, {0x29});
  sendNV3007Cmd(disp, 0x7C, {0x29});
  sendNV3007Cmd(disp, 0x6D, {0x31});
  sendNV3007Cmd(disp, 0x7D, {0x31});
  sendNV3007Cmd(disp, 0x6E, {0x0F});
  sendNV3007Cmd(disp, 0x7E, {0x0F});
  sendNV3007Cmd(disp, 0x66, {0x21});
  sendNV3007Cmd(disp, 0x76, {0x21});
  sendNV3007Cmd(disp, 0x68, {0x3A});
  sendNV3007Cmd(disp, 0x78, {0x3A});
  sendNV3007Cmd(disp, 0x63, {0x07});
  sendNV3007Cmd(disp, 0x73, {0x07});
  sendNV3007Cmd(disp, 0x64, {0x05});
  sendNV3007Cmd(disp, 0x74, {0x05});
  sendNV3007Cmd(disp, 0x65, {0x02});
  sendNV3007Cmd(disp, 0x75, {0x02});
  sendNV3007Cmd(disp, 0x67, {0x23});
  sendNV3007Cmd(disp, 0x77, {0x23});
  sendNV3007Cmd(disp, 0x69, {0x08});
  sendNV3007Cmd(disp, 0x79, {0x08});
  sendNV3007Cmd(disp, 0x6A, {0x13});
  sendNV3007Cmd(disp, 0x7A, {0x13});
  sendNV3007Cmd(disp, 0x6B, {0x13});
  sendNV3007Cmd(disp, 0x7B, {0x13});
  sendNV3007Cmd(disp, 0x6F, {0x00});
  sendNV3007Cmd(disp, 0x7F, {0x00});

  sendNV3007Cmd(disp, 0x50, {0x00});
  sendNV3007Cmd(disp, 0x52, {0xD6});
  sendNV3007Cmd(disp, 0x53, {0x08});
  sendNV3007Cmd(disp, 0x54, {0x08});
  sendNV3007Cmd(disp, 0x55, {0x1E});
  sendNV3007Cmd(disp, 0x56, {0x1C});

  sendNV3007Cmd(disp, 0xA0, {0x2B, 0x24, 0x00});
  sendNV3007Cmd(disp, 0xA1, {0x87});
  sendNV3007Cmd(disp, 0xA2, {0x86});
  sendNV3007Cmd(disp, 0xA5, {0x00});
  sendNV3007Cmd(disp, 0xA6, {0x00});
  sendNV3007Cmd(disp, 0xA7, {0x00});
  sendNV3007Cmd(disp, 0xA8, {0x36});
  sendNV3007Cmd(disp, 0xA9, {0x7E});
  sendNV3007Cmd(disp, 0xAA, {0x7E});

  sendNV3007Cmd(disp, 0xB9, {0x85});
  sendNV3007Cmd(disp, 0xBA, {0x84});
  sendNV3007Cmd(disp, 0xBB, {0x83});
  sendNV3007Cmd(disp, 0xBC, {0x82});
  sendNV3007Cmd(disp, 0xBD, {0x81});
  sendNV3007Cmd(disp, 0xBE, {0x80});
  sendNV3007Cmd(disp, 0xBF, {0x01});
  sendNV3007Cmd(disp, 0xC0, {0x02});

  sendNV3007Cmd(disp, 0xC1, {0x00});
  sendNV3007Cmd(disp, 0xC2, {0x00});
  sendNV3007Cmd(disp, 0xC3, {0x00});
  sendNV3007Cmd(disp, 0xC4, {0x33});
  sendNV3007Cmd(disp, 0xC5, {0x7E});
  sendNV3007Cmd(disp, 0xC6, {0x7E});
  sendNV3007Cmd(disp, 0xC8, {0x33, 0x33});
  sendNV3007Cmd(disp, 0xC9, {0x68});
  sendNV3007Cmd(disp, 0xCA, {0x69});
  sendNV3007Cmd(disp, 0xCB, {0x6A});
  sendNV3007Cmd(disp, 0xCC, {0x6B});
  sendNV3007Cmd(disp, 0xCD, {0x33, 0x33});
  sendNV3007Cmd(disp, 0xCE, {0x6C});
  sendNV3007Cmd(disp, 0xCF, {0x6D});
  sendNV3007Cmd(disp, 0xD0, {0x6E});
  sendNV3007Cmd(disp, 0xD1, {0x6F});

  sendNV3007Cmd(disp, 0xAB, {0x03, 0x67});
  sendNV3007Cmd(disp, 0xAC, {0x03, 0x6B});
  sendNV3007Cmd(disp, 0xAD, {0x03, 0x68});
  sendNV3007Cmd(disp, 0xAE, {0x03, 0x6C});
  sendNV3007Cmd(disp, 0xB3, {0x00});
  sendNV3007Cmd(disp, 0xB4, {0x00});
  sendNV3007Cmd(disp, 0xB5, {0x00});
  sendNV3007Cmd(disp, 0xB6, {0x32});
  sendNV3007Cmd(disp, 0xB7, {0x7E});
  sendNV3007Cmd(disp, 0xB8, {0x7E});

  sendNV3007Cmd(disp, 0xE0, {0x00});
  sendNV3007Cmd(disp, 0xE1, {0x03, 0x0F});
  sendNV3007Cmd(disp, 0xE2, {0x04});
  sendNV3007Cmd(disp, 0xE3, {0x01});
  sendNV3007Cmd(disp, 0xE4, {0x0E});
  sendNV3007Cmd(disp, 0xE5, {0x01});
  sendNV3007Cmd(disp, 0xE6, {0x19});
  sendNV3007Cmd(disp, 0xE7, {0x10});
  sendNV3007Cmd(disp, 0xE8, {0x10});
  sendNV3007Cmd(disp, 0xEA, {0x12});
  sendNV3007Cmd(disp, 0xEB, {0xD0});
  sendNV3007Cmd(disp, 0xEC, {0x04});
  sendNV3007Cmd(disp, 0xED, {0x07});
  sendNV3007Cmd(disp, 0xEE, {0x07});
  sendNV3007Cmd(disp, 0xEF, {0x09});
  sendNV3007Cmd(disp, 0xF0, {0xD0});
  sendNV3007Cmd(disp, 0xF1, {0x0E});
  sendNV3007Cmd(disp, 0xF9, {0x17});
  sendNV3007Cmd(disp, 0xF2, {0x2C, 0x1B, 0x0B, 0x20});
  sendNV3007Cmd(disp, 0xE9, {0x29});
  sendNV3007Cmd(disp, 0xEC, {0x04});

  sendNV3007Cmd(disp, 0x35, {0x00});
  sendNV3007Cmd(disp, 0x44, {0x00, 0x10});
  sendNV3007Cmd(disp, 0x46, {0x10});
  sendNV3007Cmd(disp, 0x3A, {0x05});
  sendNV3007Cmd(disp, 0xFF, {0x00});

  sendNV3007Cmd(disp, 0x11);
  delay(120);
  sendNV3007Cmd(disp, 0x29);
  delay(20);
}
} // namespace

// Наследник Adafruit_ST7789 с доступом к защищённым смещениям _colstart/_rowstart
class NV3007Driver : public Adafruit_ST7789 {
public:
  NV3007Driver(SPIClass* spi, int8_t cs, int8_t dc, int8_t rst)
      : Adafruit_ST7789(spi, cs, dc, rst) {}
  void setupNV3007() {
    init(142, 428);
    setSPISpeed(NV3007_SPI_HZ);
    runNV3007InitSeq(this);
    setColRowStart(12, 0);
    _colstart2 = 12;
    _rowstart2 = 0;
    invertDisplay(false);
    setRotation(1);
    cp437(true);
    setTextWrap(false);
    fillScreen(0x0000);
  }
};

void DisplayManager::begin(DisplayType type) {
  _type = type;

  // Инициализация ШИМ подсветки (старт с 0% яркости до отрисовки заставки)
  ledcAttach(PIN_TFT_BL, 5000, 8);
  setBrightnessImmediate(0);

  // Аппаратная шина FSPI
  SPI.begin(PIN_SPI_SCLK, -1, PIN_SPI_MOSI, -1);

  if (_type == DISP_SINGLE_NV3007) {
    _initNV3007();
  } else {
    _initDualGC9A01A();
  }
  applyRotation();
}

void DisplayManager::applyRotation() {
  const uint8_t rot = g_settings.screenFlip180 ? 3 : 1;
  if (_type == DISP_SINGLE_NV3007) {
    if (_nv3007) _nv3007->setRotation(rot);
  } else {
    if (_gcLeft)  _gcLeft->setRotation(rot);
    if (_gcRight) _gcRight->setRotation(rot);
  }
}


void DisplayManager::_initNV3007() {
  NV3007Driver* drv = new NV3007Driver(&SPI, PIN_CS_LEFT, PIN_TFT_DC, PIN_TFT_RST);
  drv->setupNV3007();
  _nv3007 = drv;
}

void DisplayManager::_initDualGC9A01A() {
  pinMode(PIN_CS_LEFT, OUTPUT);
  pinMode(PIN_CS_RIGHT, OUTPUT);
  digitalWrite(PIN_CS_LEFT, HIGH);
  digitalWrite(PIN_CS_RIGHT, HIGH);

  // Инициализация левого экрана (с аппаратным сбросом RST)
  _gcLeft = new Adafruit_GC9A01A(&SPI, PIN_CS_LEFT, PIN_TFT_DC, PIN_TFT_RST);
  _gcLeft->begin(GC9A01A_SPI_HZ);
  _gcLeft->invertDisplay(true);
  _gcLeft->setRotation(1);
  _gcLeft->cp437(true);
  _gcLeft->setTextWrap(false);
  _gcLeft->fillScreen(0x0000);

  // Инициализация правого экрана (RST = -1, чтобы не сбросить левый экран)
  _gcRight = new Adafruit_GC9A01A(&SPI, PIN_CS_RIGHT, PIN_TFT_DC, -1);
  _gcRight->begin(GC9A01A_SPI_HZ);
  _gcRight->invertDisplay(true);
  _gcRight->setRotation(1);
  _gcRight->cp437(true);
  _gcRight->setTextWrap(false);
  _gcRight->fillScreen(0x0000);
}

uint16_t DisplayManager::width() const {
  return (_type == DISP_SINGLE_NV3007) ? STEREO_W : ROUND_W;
}

uint16_t DisplayManager::height() const {
  return (_type == DISP_SINGLE_NV3007) ? STEREO_H : ROUND_H;
}

Adafruit_GFX* DisplayManager::getGfx(uint8_t channel) {
  if (_type == DISP_SINGLE_NV3007) return _nv3007;
  const uint8_t hwCh = g_settings.screenFlip180 ? (1 - channel) : channel;
  return (hwCh == 0) ? _gcLeft : _gcRight;
}

void DisplayManager::selectChannel(int8_t target) {
  if (_type != DISP_DUAL_GC9A01A) return;
  const int8_t hwTarget = (target >= 0 && g_settings.screenFlip180) ? (1 - target) : target;
  digitalWrite(PIN_CS_LEFT,  (hwTarget == 0 || hwTarget < 0) ? LOW : HIGH);
  digitalWrite(PIN_CS_RIGHT, (hwTarget == 1 || hwTarget < 0) ? LOW : HIGH);
}

void DisplayManager::fillScreen(uint16_t color, int8_t target) {
  if (_type == DISP_SINGLE_NV3007) {
    if (_nv3007) _nv3007->fillScreen(color);
    return;
  }
  const int8_t hwTarget = (target >= 0 && g_settings.screenFlip180) ? (1 - target) : target;
  if (hwTarget <= 0 && _gcLeft)  _gcLeft->fillScreen(color);
  if (hwTarget != 0 && _gcRight) _gcRight->fillScreen(color);
}

void DisplayManager::drawRGBBitmap(int16_t x, int16_t y, const uint16_t* bitmap,
                                   int16_t w, int16_t h, int8_t target) {
  if (_type == DISP_SINGLE_NV3007) {
    if (_nv3007) _nv3007->drawRGBBitmap(x, y, const_cast<uint16_t*>(bitmap), w, h);
    return;
  }
  const int8_t hwTarget = (target >= 0 && g_settings.screenFlip180) ? (1 - target) : target;
  if (hwTarget <= 0 && _gcLeft)  _gcLeft->drawRGBBitmap(x, y, const_cast<uint16_t*>(bitmap), w, h);
  if (hwTarget != 0 && _gcRight) _gcRight->drawRGBBitmap(x, y, const_cast<uint16_t*>(bitmap), w, h);
}


void DisplayManager::setBrightnessImmediate(uint8_t pwm) {
  _fading = false;
  _currentPwm = _targetPwm = pwm;
  ledcWrite(PIN_TFT_BL, _currentPwm);
}

void DisplayManager::fadeBrightnessTo(uint8_t targetPwm, uint16_t durationMs) {
  if (durationMs == 0 || _currentPwm == targetPwm) {
    setBrightnessImmediate(targetPwm);
    return;
  }
  _startPwm = _currentPwm;
  _targetPwm = targetPwm;
  _fadeStartMs = millis();
  _fadeDurMs = durationMs;
  _fading = true;
}

void DisplayManager::updateBrightness() {
  if (!_fading) return;
  const uint32_t elapsed = millis() - _fadeStartMs;
  if (elapsed >= _fadeDurMs) {
    setBrightnessImmediate(_targetPwm);
    return;
  }
  const float t = static_cast<float>(elapsed) / static_cast<float>(_fadeDurMs);
  const float smooth = t * t * (3.0f - 2.0f * t);
  _currentPwm = static_cast<uint8_t>(lroundf(_startPwm + (_targetPwm - _startPwm) * smooth));
  ledcWrite(PIN_TFT_BL, _currentPwm);
}
