#include "vu_renderer.h"
#include "display_mgr.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <algorithm>
#include <math.h>

VuRenderer g_renderer;

namespace {
inline uint16_t blendRGB565(uint16_t c1, uint16_t c2, float a) {
  const float inv = 1.0f - a;
  const uint8_t r = ((c1 >> 11) & 0x1F) * inv + ((c2 >> 11) & 0x1F) * a;
  const uint8_t g = ((c1 >> 5)  & 0x3F) * inv + ((c2 >> 5)  & 0x3F) * a;
  const uint8_t b = (c1 & 0x1F) * inv + (c2 & 0x1F) * a;
  return (r << 11) | (g << 5) | b;
}

void listRgbFiles(const char* dirPath, std::vector<String>& out) {
  out.clear();
  File dir = LittleFS.open(dirPath);
  if (!dir || !dir.isDirectory()) return;
  File f = dir.openNextFile();
  while (f) {
    if (!f.isDirectory()) {
      String name = String(f.name());
      if (name.endsWith(".rgb565")) {
        if (!name.startsWith("/")) name = String(dirPath) + "/" + name;
        out.push_back(name);
      }
    }
    f = dir.openNextFile();
  }
  std::sort(out.begin(), out.end());
}

void drawThickLine(Adafruit_GFX* g, int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t r, uint16_t col) {
  const int16_t dx = x1 - x0;
  const int16_t dy = y1 - y0;
  const int16_t steps = max(abs(dx), abs(dy));
  if (steps == 0) {
    g->fillCircle(x0, y0, r, col);
    return;
  }
  for (int16_t i = 0; i <= steps; ++i) {
    const int16_t x = x0 + (dx * i) / steps;
    const int16_t y = y0 + (dy * i) / steps;
    g->fillCircle(x, y, r, col);
  }
}

void drawEmblemNL(Adafruit_GFX* g, int16_t x, int16_t y) {
  constexpr uint16_t colShadow = 0x8800; // Тёмно-красный стерео-сдвиг
  constexpr uint16_t colGold   = 0xFEA0; // Янтарно-золотой основной контур

  // 1. Задний слой (сдвиг +3 px по X и Y)
  g->drawRoundRect(x + 3, y + 3, 90, 64, 8, colShadow);
  g->drawRoundRect(x + 4, y + 4, 88, 62, 7, colShadow);
  // Буква N (тень)
  drawThickLine(g, x + 23, y + 51, x + 23, y + 19, 1, colShadow);
  drawThickLine(g, x + 23, y + 19, x + 44, y + 51, 1, colShadow);
  drawThickLine(g, x + 44, y + 51, x + 44, y + 19, 1, colShadow);
  // Буква L (тень)
  drawThickLine(g, x + 57, y + 19, x + 57, y + 51, 1, colShadow);
  drawThickLine(g, x + 57, y + 51, x + 73, y + 51, 1, colShadow);

  // 2. Передний слой (основной золотой)
  g->drawRoundRect(x,     y,     90, 64, 8, colGold);
  g->drawRoundRect(x + 1, y + 1, 88, 62, 7, colGold);
  // Буква N
  drawThickLine(g, x + 20, y + 48, x + 20, y + 16, 1, colGold);
  drawThickLine(g, x + 20, y + 16, x + 41, y + 48, 1, colGold);
  drawThickLine(g, x + 41, y + 48, x + 41, y + 16, 1, colGold);
  // Буква L
  drawThickLine(g, x + 54, y + 16, x + 54, y + 48, 1, colGold);
  drawThickLine(g, x + 54, y + 48, x + 70, y + 48, 1, colGold);
}
} // namespace


void VuRenderer::begin() {
  scanSkins();
}

void VuRenderer::scanSkins() {
  listRgbFiles("/skins/round", _roundSkins);
  listRgbFiles("/skins/stereo", _stereoSkins);
  listRgbFiles("/skins/bars", _barSkins);
}

bool VuRenderer::_ensurePatchBuf(size_t pixels) {
  if (pixels <= _patchCap && _patchBuf) return true;
  const size_t bytes = pixels * sizeof(uint16_t);
  uint16_t* nb = static_cast<uint16_t*>(psramInit() ? ps_realloc(_patchBuf, bytes) : realloc(_patchBuf, bytes));
  if (!nb) nb = static_cast<uint16_t*>(realloc(_patchBuf, bytes));
  if (!nb) return false;
  _patchBuf = nb;
  _patchCap = pixels;
  return true;
}

void VuRenderer::showBootLogo() {
  g_display.fillScreen(0x0000);
  const uint8_t screens = (g_display.type() == DISP_DUAL_GC9A01A) ? 2 : 1;

  for (uint8_t ch = 0; ch < screens; ++ch) {
    Adafruit_GFX* gfx = g_display.getGfx(ch);
    if (!gfx) continue;
    gfx->setFont();

    if (g_display.type() == DISP_SINGLE_NV3007) {
      // Широкий экран 428x142: шильдик NL слева, надпись NoanyLag справа
      drawEmblemNL(gfx, 48, 38);

      gfx->setTextSize(4); // 8 символов * 6 * 4 = 192 px
      gfx->setCursor(168, 52);
      gfx->setTextColor(0xFEA0);
      gfx->print("Noany");
      gfx->setTextColor(0xC800);
      gfx->print("Lag");

      gfx->drawFastHLine(168, 92, 192, 0x6280);
    } else {
      // Круглые экраны 240x240: надпись сверху, шильдик NL по центру снизу
      gfx->setTextSize(3); // 8 символов * 6 * 3 = 144 px
      gfx->setCursor(48, 56);
      gfx->setTextColor(0xFEA0);
      gfx->print("Noany");
      gfx->setTextColor(0xC800);
      gfx->print("Lag");

      drawEmblemNL(gfx, 74, 98);
    }
  }
}


void VuRenderer::_loadSkinConfig(const String& cfgPath) {
  if (g_display.type() == DISP_SINGLE_NV3007) {
    _skinCfg.cxL = 110;
    _skinCfg.cxR = 315;
    _skinCfg.cy = 140;
    _skinCfg.baseOffset = 32.0f;
    _skinCfg.needleLen = 112.0f;
    _skinCfg.minAngleDeg = -130.5f;
    _skinCfg.maxAngleDeg = -49.5f;
    _skinCfg.baseHalfW = 1.35f;
    _skinCfg.tipHalfW = 0.55f;
    _skinCfg.needleColor = 0xA000;
  } else {
    _skinCfg.cxL = 120;
    _skinCfg.cxR = 120;
    _skinCfg.cy = 195;
    _skinCfg.baseOffset = 5.0f;
    _skinCfg.needleLen = 140.0f;
    _skinCfg.minAngleDeg = -131.0f;
    _skinCfg.maxAngleDeg = -49.0f;
    _skinCfg.baseHalfW = 1.85f;
    _skinCfg.tipHalfW = 0.85f;
    _skinCfg.needleColor = 0x8800;
  }

  File f = LittleFS.open(cfgPath, "r");
  if (!f) return;
  JsonDocument doc;
  if (deserializeJson(doc, f) == DeserializationError::Ok) {
    _skinCfg.cxL         = doc["cxL"]         | _skinCfg.cxL;
    _skinCfg.cxR         = doc["cxR"]         | _skinCfg.cxR;
    _skinCfg.cy          = doc["cy"]          | _skinCfg.cy;
    _skinCfg.baseOffset  = doc["baseOffset"]  | _skinCfg.baseOffset;
    _skinCfg.needleLen   = doc["needleLen"]   | _skinCfg.needleLen;
    _skinCfg.minAngleDeg = doc["minAngleDeg"] | _skinCfg.minAngleDeg;
    _skinCfg.maxAngleDeg = doc["maxAngleDeg"] | _skinCfg.maxAngleDeg;
    _skinCfg.baseHalfW   = doc["baseHalfW"]   | _skinCfg.baseHalfW;
    _skinCfg.tipHalfW    = doc["tipHalfW"]    | _skinCfg.tipHalfW;
    if (doc["needleColor"].is<const char*>()) {
      _skinCfg.needleColor = static_cast<uint16_t>(strtoul(doc["needleColor"], nullptr, 16));
    } else if (doc["needleColor"].is<uint16_t>()) {
      _skinCfg.needleColor = doc["needleColor"].as<uint16_t>();
    }
  }
  f.close();
}

bool VuRenderer::_loadSkinAsset(const String& rgbPath) {
  const size_t expectedBytes = (g_display.type() == DISP_SINGLE_NV3007) ? STEREO_BYTES : ROUND_BYTES;
  File f = LittleFS.open(rgbPath, "r");
  if (!f || f.size() != expectedBytes) {
    if (f) f.close();
    return false;
  }

  if (!_bgPixels || _bgCap < expectedBytes) {
    uint16_t* nb = static_cast<uint16_t*>(psramInit() ? ps_realloc(_bgPixels, expectedBytes) : realloc(_bgPixels, expectedBytes));
    if (!nb) nb = static_cast<uint16_t*>(realloc(_bgPixels, expectedBytes));
    if (!nb) { f.close(); return false; }
    _bgPixels = nb;
    _bgCap = expectedBytes;
  }

  const bool ok = (f.read(reinterpret_cast<uint8_t*>(_bgPixels), expectedBytes) == expectedBytes);
  f.close();
  return ok;
}

void VuRenderer::_drawFallbackDial() {
  const size_t pixels = static_cast<size_t>(g_display.width()) * g_display.height();
  const size_t bytes = pixels * sizeof(uint16_t);
  if (!_bgPixels || _bgCap < bytes) {
    _bgPixels = static_cast<uint16_t*>(psramInit() ? ps_malloc(bytes) : malloc(bytes));
    _bgCap = bytes;
  }
  if (_bgPixels) {
    for (size_t i = 0; i < pixels; ++i) _bgPixels[i] = 0x1082;
    g_display.drawRGBBitmap(0, 0, _bgPixels, g_display.width(), g_display.height(), -1);
  }
  _bgLoaded = (_bgPixels != nullptr);
}
void VuRenderer::applyCurrentMode() {
  _needleDrawn[0] = _needleDrawn[1] = false;
  _drawnLevel[0] = _drawnLevel[1] = -1.0f;
  _barsInitialized = false;
  _bgLoaded = false;

  if (g_settings.viewMode == VIEW_ANALOG_NEEDLE) {
    const auto& list = (g_display.type() == DISP_SINGLE_NV3007) ? _stereoSkins : _roundSkins;
    uint8_t& idx = (g_display.type() == DISP_SINGLE_NV3007) ? g_settings.stereoSkinIdx : g_settings.roundSkinIdx;

    if (!list.empty()) {
      if (idx >= list.size()) idx = 0;
      String cfgPath = list[idx];
      cfgPath.replace(".rgb565", ".cfg");
      _loadSkinConfig(cfgPath);
      if (_loadSkinAsset(list[idx])) {
        _bgLoaded = true;
        g_display.drawRGBBitmap(0, 0, _bgPixels, g_display.width(), g_display.height(), -1);
      }
    } else {
      _loadSkinConfig("");
    }
    if (!_bgLoaded) _drawFallbackDial();
    _renderNeedleChannel(0, 0.0f);
    _renderNeedleChannel(1, 0.0f);
  } else {
    _initBarsStatic();
  }
}

void VuRenderer::nextSkin() {
  if (g_settings.viewMode == VIEW_ANALOG_NEEDLE) {
    if (g_display.type() == DISP_SINGLE_NV3007) {
      if (!_stereoSkins.empty()) g_settings.stereoSkinIdx = (g_settings.stereoSkinIdx + 1) % _stereoSkins.size();
    } else {
      if (!_roundSkins.empty()) g_settings.roundSkinIdx = (g_settings.roundSkinIdx + 1) % _roundSkins.size();
    }
  } else {
    const uint8_t totalBarModes = 5 + static_cast<uint8_t>(_barSkins.size());
    g_settings.barStyleIdx = (g_settings.barStyleIdx + 1) % totalBarModes;
  }
  saveSettings();
  applyCurrentMode();
}

void VuRenderer::_renderNeedleChannel(uint8_t channel, float level) {
  if (!_bgLoaded || !_bgPixels) return;
  constexpr float pi = 3.14159265f;

  const uint16_t scrW = g_display.width();
  const uint16_t scrH = g_display.height();
  const float cx = static_cast<float>(channel == 0 ? _skinCfg.cxL : _skinCfg.cxR);
  const float cy = static_cast<float>(_skinCfg.cy);
  const float spanDeg = _skinCfg.maxAngleDeg - _skinCfg.minAngleDeg;
  const float pad = _skinCfg.baseHalfW + 2.0f;

  auto calcBounds = [&](float lvl, int16_t& bx0, int16_t& by0, int16_t& bx1, int16_t& by1) {
    const float ang = (_skinCfg.minAngleDeg + lvl * spanDeg) * pi / 180.0f;
    const float ux = cosf(ang);
    const float uy = sinf(ang);
    const float bX = cx + ux * _skinCfg.baseOffset;
    const float bY = cy + uy * _skinCfg.baseOffset;
    const float tX = cx + ux * _skinCfg.needleLen;
    const float tY = cy + uy * _skinCfg.needleLen;
    bx0 = constrain(static_cast<int16_t>(floorf(min(bX, tX) - pad)), 0, static_cast<int16_t>(scrW - 1));
    bx1 = constrain(static_cast<int16_t>(ceilf(max(bX, tX) + pad)),  0, static_cast<int16_t>(scrW - 1));
    by0 = constrain(static_cast<int16_t>(floorf(min(bY, tY) - pad)), 0, static_cast<int16_t>(scrH - 1));
    by1 = constrain(static_cast<int16_t>(ceilf(max(bY, tY) + pad)),  0, static_cast<int16_t>(scrH - 1));
  };

  int16_t x0, y0, x1, y1;
  calcBounds(level, x0, y0, x1, y1);
  if (_needleDrawn[channel]) {
    int16_t ox0, oy0, ox1, oy1;
    calcBounds(_drawnLevel[channel], ox0, oy0, ox1, oy1);
    x0 = min(x0, ox0);
    y0 = min(y0, oy0);
    x1 = max(x1, ox1);
    y1 = max(y1, oy1);
  }

  const int16_t rectW = x1 - x0 + 1;
  const int16_t rectH = y1 - y0 + 1;
  if (rectW <= 0 || rectH <= 0) return;
  if (!_ensurePatchBuf(static_cast<size_t>(rectW) * rectH)) return;

  const float angle = (_skinCfg.minAngleDeg + level * spanDeg) * pi / 180.0f;
  const float ux = cosf(angle);
  const float uy = sinf(angle);
  const float nx = -uy;
  const float ny = ux;
  const float spanLen = max(1.0f, _skinCfg.needleLen - _skinCfg.baseOffset);

  size_t idx = 0;
  for (int16_t y = y0; y <= y1; ++y) {
    const float py = static_cast<float>(y) - cy;
    const uint16_t* bgRow = _bgPixels + static_cast<size_t>(y) * scrW;
    for (int16_t x = x0; x <= x1; ++x) {
      uint16_t color = bgRow[x];
      const float px = static_cast<float>(x) - cx;
      const float s = px * ux + py * uy;
      if (s >= _skinCfg.baseOffset - 1.0f && s <= _skinCfg.needleLen + 1.0f) {
        const float t = constrain((s - _skinCfg.baseOffset) / spanLen, 0.0f, 1.0f);
        const float halfW = _skinCfg.baseHalfW + (_skinCfg.tipHalfW - _skinCfg.baseHalfW) * t;
        const float d = fabsf(px * nx + py * ny);
        if (d <= halfW + 1.0f) {
          const float edgePerp = halfW + 0.5f - d;
          const float edgeTip  = _skinCfg.needleLen + 0.5f - s;
          const float edgeBase = s - _skinCfg.baseOffset + 0.5f;
          const float alpha = constrain(min(edgePerp, min(edgeTip, edgeBase)), 0.0f, 1.0f);
          if (alpha > 0.01f) color = blendRGB565(color, _skinCfg.needleColor, alpha);
        }
      }
      _patchBuf[idx++] = color;
    }
  }

  const int8_t target = (g_display.type() == DISP_DUAL_GC9A01A) ? static_cast<int8_t>(channel) : -1;
  g_display.drawRGBBitmap(x0, y0, _patchBuf, rectW, rectH, target);

  _drawnLevel[channel] = level;
  _needleDrawn[channel] = true;
}

void VuRenderer::_initBarsStatic() {
  const uint8_t style = g_settings.barStyleIdx;
  if (style >= 5 && (style - 5) < _barSkins.size()) {
    if (_loadSkinAsset(_barSkins[style - 5])) {
      _bgLoaded = true;
      g_display.drawRGBBitmap(0, 0, _bgPixels, g_display.width(), g_display.height(), -1);
      _barsInitialized = true;
      return;
    }
  }

  const uint16_t bgCol = (style == 1) ? 0x0122 : (style == 2 ? 0x1040 : 0x0000);
  g_display.fillScreen(bgCol);

  if (g_display.type() == DISP_SINGLE_NV3007) {
    Adafruit_GFX* gfx = g_display.getGfx(0);
    if (gfx) {
      gfx->setFont();
      gfx->setTextSize(1);
      gfx->setTextColor(0x9CD3);
      gfx->setCursor(14, 22);  gfx->print("L");
      gfx->setCursor(14, 112); gfx->print("R");
      gfx->setCursor(32, 67);  gfx->print("-40   -30   -20   -10    -6   -3    0   +3 dB");
    }
  } else {
    for (uint8_t ch = 0; ch < 2; ++ch) {
      Adafruit_GFX* gfx = g_display.getGfx(ch);
      if (!gfx) continue;
      gfx->setFont();
      gfx->setTextSize(2);
      gfx->setTextColor(0x9CD3);
      gfx->setCursor(114, 72);
      gfx->print(ch == 0 ? "L" : "R");
      gfx->setTextSize(1);
      gfx->setCursor(26, 152);
      gfx->print("-30   -20   -10   -3   0  +3");
    }
  }
  _barsInitialized = true;
}

void VuRenderer::_renderBarsFrame(float lvlL, float lvlR, float peakL, float peakR) {
  if (!_barsInitialized) _initBarsStatic();
  const uint8_t style = g_settings.barStyleIdx % 5;

  uint16_t colLow = 0x07E0, colMid = 0xFFE0, colHigh = 0xF800, colOff = 0x10A2;
  if (style == 1) {
    colLow = 0x07FF; colMid = 0x57FF; colHigh = 0xF810; colOff = 0x0244;
  } else if (style == 2) {
    colLow = 0xFD20; colMid = 0xFEA0; colHigh = 0xF800; colOff = 0x20C0;
  } else if (style == 3) {
    colLow = 0x27E8; colMid = 0xFDE0; colHigh = 0xF800; colOff = 0x0841;
  } else if (style == 4) {
    colLow = 0x3DDF; colMid = 0x867F; colHigh = 0xF800; colOff = 0x10C4;
  }

  const uint8_t numSegs = (style == 3) ? 48 : 28;
  const uint8_t gapPx   = (style == 3) ? 1  : 2;
  const float lvls[2]   = {lvlL, lvlR};
  const float pks[2]    = {peakL, peakR};

  if (g_display.type() == DISP_SINGLE_NV3007) {
    const int16_t bx = 32, bw = 382, bh = 28;
    const int16_t by[2] = {20, 94};
    if (!_ensurePatchBuf(static_cast<size_t>(bw) * bh)) return;

    const float segStep = static_cast<float>(bw) / numSegs;
    const int16_t segW = max<int16_t>(1, static_cast<int16_t>(segStep) - gapPx);

    for (uint8_t ch = 0; ch < 2; ++ch) {
      const uint8_t activeSeg = lroundf(lvls[ch] * numSegs);
      const uint8_t peakSeg   = lroundf(pks[ch] * numSegs);
      memset(_patchBuf, 0, static_cast<size_t>(bw) * bh * sizeof(uint16_t));

      for (uint8_t s = 0; s < numSegs; ++s) {
        const uint8_t drawIdx = (style == 4 && ch == 0) ? (numSegs - 1 - s) : s;
        const float ratio = static_cast<float>(drawIdx) / numSegs;
        const uint16_t onCol = (ratio >= 0.82f) ? colHigh : (ratio >= 0.65f ? colMid : colLow);
        const bool isLit = (drawIdx < activeSeg) || (peakSeg > 0 && drawIdx == peakSeg - 1);
        const uint16_t c = isLit ? onCol : colOff;

        const int16_t sx = static_cast<int16_t>(s * segStep);
        for (int16_t y = 0; y < bh; ++y) {
          uint16_t* row = _patchBuf + static_cast<size_t>(y) * bw;
          for (int16_t x = sx; x < min<int16_t>(bw, sx + segW); ++x) row[x] = c;
        }
      }
      g_display.drawRGBBitmap(bx, by[ch], _patchBuf, bw, bh, -1);
    }
  } else {
    const int16_t bx = 24, by = 106, bw = 192, bh = 28;
    if (!_ensurePatchBuf(static_cast<size_t>(bw) * bh)) return;

    const float segStep = static_cast<float>(bw) / numSegs;
    const int16_t segW = max<int16_t>(1, static_cast<int16_t>(segStep) - gapPx);

    for (uint8_t ch = 0; ch < 2; ++ch) {
      const uint8_t activeSeg = lroundf(lvls[ch] * numSegs);
      const uint8_t peakSeg   = lroundf(pks[ch] * numSegs);
      memset(_patchBuf, 0, static_cast<size_t>(bw) * bh * sizeof(uint16_t));

      for (uint8_t s = 0; s < numSegs; ++s) {
        const uint8_t drawIdx = (style == 4 && ch == 0) ? (numSegs - 1 - s) : s;
        const float ratio = static_cast<float>(drawIdx) / numSegs;
        const uint16_t onCol = (ratio >= 0.82f) ? colHigh : (ratio >= 0.65f ? colMid : colLow);
        const bool isLit = (drawIdx < activeSeg) || (peakSeg > 0 && drawIdx == peakSeg - 1);
        const uint16_t c = isLit ? onCol : colOff;

        const int16_t sx = static_cast<int16_t>(s * segStep);
        for (int16_t y = 0; y < bh; ++y) {
          uint16_t* row = _patchBuf + static_cast<size_t>(y) * bw;
          for (int16_t x = sx; x < min<int16_t>(bw, sx + segW); ++x) row[x] = c;
        }
      }
      g_display.drawRGBBitmap(bx, by, _patchBuf, bw, bh, static_cast<int8_t>(ch));
    }
  }
}


void VuRenderer::render(float lvlL, float lvlR, float peakL, float peakR) {
  if (g_settings.viewMode == VIEW_ANALOG_NEEDLE) {
    constexpr float threshold = 0.0025f;
    if (!_needleDrawn[0] || fabsf(lvlL - _drawnLevel[0]) >= threshold) {
      _renderNeedleChannel(0, lvlL);
    }
    if (!_needleDrawn[1] || fabsf(lvlR - _drawnLevel[1]) >= threshold) {
      _renderNeedleChannel(1, lvlR);
    }
  } else {
    _renderBarsFrame(lvlL, lvlR, peakL, peakR);
  }
}
