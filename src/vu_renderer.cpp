#include "vu_renderer.h"
#include "display_mgr.h"
#include "audio_input.h"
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

struct EyeParams {
  uint8_t style;
  float topCos, topSin;
  bool topOverlap;
  float botCos, botSin;
  bool botOverlap;
  float ringOuterRadius;
  float peakRimDepth;
  float heaterFactor;
  float phosphorFactor;
};

inline uint16_t cathodeGlowColor(float radial, int16_t dx, int16_t dy,
                                 int16_t innerGlow, int16_t outerGlow, float heaterFactor) {
  const float startR = innerGlow * 0.85f;
  const float spanR  = (outerGlow * 0.92f) - startR;
  if (spanR <= 1.0f || heaterFactor <= 0.001f) return 0x0000;

  const float normDist = constrain((radial - startR) / spanR, 0.0f, 1.0f);
  const float inv = 1.0f - normDist;
  const float falloff = inv * inv * inv;

  constexpr float bayer2x2[2][2] = {{0.125f, 0.625f}, {0.875f, 0.375f}};
  const float dither = bayer2x2[dy & 1][dx & 1];

  const uint8_t red = min<int>(31, static_cast<int>(5.5f * falloff * heaterFactor + dither));
  uint8_t green = 0;
  const float rimDist = radial - static_cast<float>(innerGlow);
  if (rimDist >= -1.0f && rimDist < 4.0f) {
    const float rimT = 1.0f - constrain(rimDist / 4.0f, 0.0f, 1.0f);
    green = static_cast<uint8_t>(2.0f * rimT * rimT * heaterFactor);
  }
  return (red << 11) | (green << 5);
}

uint16_t eyeRingColor(const EyeParams& p, int16_t dx, int16_t dy,
                      int16_t innerGlow, int16_t outerGlow) {
  const float edgeFadePixels = (p.style == 0) ? 10.0f : 6.0f;
  const float radial = sqrtf(static_cast<float>(dx * dx + dy * dy));

  const float innerCov = constrain((radial - innerGlow) / edgeFadePixels, 0.0f, 1.0f);
  const float innerSmooth = innerCov * innerCov * (3.0f - 2.0f * innerCov);

  const float effectiveOuter = (p.style == 2)
      ? min(static_cast<float>(outerGlow), p.ringOuterRadius)
      : static_cast<float>(outerGlow);
  const float outerCov = constrain((effectiveOuter - radial) / edgeFadePixels, 0.0f, 1.0f);
  const float outerSmooth = outerCov * outerCov * (3.0f - 2.0f * outerCov);
  const float radialSmooth = min(innerSmooth, outerSmooth);

  const uint16_t glowBg = cathodeGlowColor(radial, dx, dy, innerGlow, outerGlow, p.heaterFactor);
  if (radialSmooth <= 0.001f) return glowBg;

  const float absDx = fabsf(static_cast<float>(dx));
  const float absDy = fabsf(static_cast<float>(dy));
  float sectorSmooth = 1.0f;
  float overlapFactor = 0.0f;
  float wireShadow = 1.0f;

  if (p.style == 0) {
    const bool isBottom = (dy > 0);
    const float gapCos = isBottom ? p.botCos : p.topCos;
    const float gapSin = isBottom ? p.botSin : p.topSin;
    const bool overlap = isBottom ? p.botOverlap : p.topOverlap;
    if (!overlap) {
      const float cov = constrain((absDx * gapCos - absDy * gapSin) / edgeFadePixels, 0.0f, 1.0f);
      sectorSmooth = cov * cov * (3.0f - 2.0f * cov);
    } else {
      const float edge = absDy * gapSin - absDx * gapCos;
      if (edge > 0.0f) {
        const float cov = constrain(edge / 3.0f, 0.0f, 1.0f);
        overlapFactor = cov * cov * (3.0f - 2.0f * cov);
      }
    }
    if (absDx > absDy && absDy < 3.0f) {
      const float t = absDy / 3.0f;
      wireShadow = 0.58f + 0.42f * (t * t * (3.0f - 2.0f * t));
    }
  } else if (p.style == 1) {
    const float u = max(absDx, absDy);
    const float v = min(absDx, absDy);
    if (!p.topOverlap) {
      const float cov = constrain((v * p.topCos - u * p.topSin) / edgeFadePixels, 0.0f, 1.0f);
      sectorSmooth = cov * cov * (3.0f - 2.0f * cov);
    } else {
      const float edge = u * p.topSin - v * p.topCos;
      if (edge > -1.5f) {
        const float cov = constrain((edge + 1.5f) / 3.0f, 0.0f, 1.0f);
        overlapFactor = sqrtf(cov);
      }
    }
  } else {
    if (p.peakRimDepth > 0.0f) {
      const float distFromRim = static_cast<float>(outerGlow) - radial;
      if (distFromRim < p.peakRimDepth) {
        const float cov = constrain((p.peakRimDepth - distFromRim) / 4.0f, 0.0f, 1.0f);
        overlapFactor = sqrtf(cov);
      }
    }
  }

  const float coverage = min(radialSmooth, sectorSmooth);
  if (coverage <= 0.001f) return glowBg;

  const float activeGlow = coverage * wireShadow * p.phosphorFactor;
  constexpr float bayer2x2[2][2] = {{0.125f, 0.625f}, {0.875f, 0.375f}};
  const float dither = bayer2x2[dy & 1][dx & 1];

  const uint8_t bgRed = (glowBg >> 11) & 0x1F;
  const uint8_t green = min(63, static_cast<int>((36.0f + 27.0f * overlapFactor) * activeGlow + dither));
  const uint8_t red   = min(31, static_cast<int>((2.0f + 24.0f * overlapFactor) * activeGlow + bgRed * (1.0f - activeGlow) + dither));
  const uint8_t blue  = min(31, static_cast<int>((2.0f + 4.0f * overlapFactor) * activeGlow + dither));
  return (red << 11) | (green << 5) | blue;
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
  _eyeInitialized = false;
  _specInitialized = false;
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
  } else if (g_settings.viewMode == VIEW_SEGMENT_BARS) {
    _barsInitialized = false;
  } else if (g_settings.viewMode == VIEW_MAGIC_EYE) {
    _eyeWarmupStartMs = millis();
    _renderMagicEye(0.0f, 0.0f, true);
  } else {
    _renderSpectrum(true);
  }

}

void VuRenderer::nextSkin() {
  if (g_settings.viewMode == VIEW_ANALOG_NEEDLE) {
    if (g_display.type() == DISP_SINGLE_NV3007) {
      if (!_stereoSkins.empty()) g_settings.stereoSkinIdx = (g_settings.stereoSkinIdx + 1) % _stereoSkins.size();
    } else {
      if (!_roundSkins.empty()) g_settings.roundSkinIdx = (g_settings.roundSkinIdx + 1) % _roundSkins.size();
    }
  } else if (g_settings.viewMode == VIEW_SEGMENT_BARS) {
    const uint8_t totalBarModes = 7 + static_cast<uint8_t>(_barSkins.size());
    g_settings.barStyleIdx = (g_settings.barStyleIdx + 1) % totalBarModes;
  } else if (g_settings.viewMode == VIEW_MAGIC_EYE) {
    g_settings.eyeStyleIdx = (g_settings.eyeStyleIdx + 1) % 3;
  } else {
    g_settings.specStyleIdx = (g_settings.specStyleIdx + 1) % 3;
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
  if (style >= 7 && (style - 7) < _barSkins.size()) {
    if (_loadSkinAsset(_barSkins[style - 7])) {
      _bgLoaded = true;
      g_display.drawRGBBitmap(0, 0, _bgPixels, g_display.width(), g_display.height(), -1);
      _barsInitialized = true;
      return;
    }
  }

  const uint16_t bgCol = (style == 1) ? 0x0122 : (style == 2 ? 0x1040 : (style == 6 ? 0x00C2 : 0x0000));
  g_display.fillScreen(bgCol);


  if (g_display.type() == DISP_SINGLE_NV3007) {
    Adafruit_GFX* gfx = g_display.getGfx(0);
    if (gfx) {
      gfx->setFont();
      gfx->setTextSize(1);

      if (style == 5) {
        // Стиль 5: Классическая студийная VFD-шкала (как на фото)
        constexpr uint16_t cGreen  = 0x2F48;
        constexpr uint16_t cCream  = 0xFF73;
        constexpr uint16_t cOrange = 0xFD20;
        constexpr uint16_t cRed    = 0xF986;
        constexpr uint16_t cPink   = 0xFC10;

        gfx->setTextColor(cGreen);
        gfx->setCursor(14, 44); gfx->print("L");
        gfx->setCursor(14, 88); gfx->print("R");

        // Зелёные базовые линии и вертикальные риски (-30 .. -1)
        const int16_t ticks[] = {42, 82, 122, 162, 196, 226};
        gfx->drawFastHLine(32, 54, 212, cGreen);
        gfx->drawFastHLine(32, 85, 212, cGreen);
        for (int16_t tx : ticks) {
          gfx->drawFastVLine(tx, 46, 8, cGreen);
          gfx->drawFastVLine(tx, 86, 8, cGreen);
        }

        // Светящиеся блоки справа от 0 дБ (0, +1, +2, +4, +8)
        auto drawOverBlocks = [&](int16_t yTop) {
          gfx->fillRect(248, yTop, 5,  11, cCream);  // 0
          gfx->fillRect(256, yTop, 32, 11, cCream);  // +1
          gfx->fillRect(291, yTop, 32, 11, cCream);  // +2
          gfx->fillRect(326, yTop, 11, 11, cPink);   // +4 (1)
          gfx->fillRect(339, yTop, 11, 11, cRed);    // +4 (2)
          gfx->fillRect(353, yTop, 6,  11, cRed);    // +8 (1)
          gfx->fillRect(361, yTop, 6,  11, cRed);    // +8 (2)
          gfx->fillRect(369, yTop, 6,  11, cRed);    // +8 (3)
          gfx->fillRect(378, yTop, 36, 11, cPink);   // +8 (финал)
        };
        drawOverBlocks(43);
        drawOverBlocks(86);

        // Цветная шкала цифр в децибелах по всей ширине (от X=32 до X=414)
        gfx->setTextColor(cGreen);
        gfx->setCursor(34,  66); gfx->print("-30");
        gfx->setCursor(74,  66); gfx->print("-20");
        gfx->setCursor(114, 66); gfx->print("-10");
        gfx->setCursor(156, 66); gfx->print("-5");
        gfx->setCursor(190, 66); gfx->print("-3");
        gfx->setCursor(220, 66); gfx->print("-1");
        gfx->setTextColor(cCream);
        gfx->setCursor(248, 66); gfx->print("0");
        gfx->setTextColor(cOrange);
        gfx->setCursor(266, 66); gfx->print("+1");
        gfx->setCursor(301, 66); gfx->print("+2");
        gfx->setTextColor(cRed);
        gfx->setCursor(334, 66); gfx->print("+4");
        gfx->setCursor(374, 66); gfx->print("+8 dB");
      } else {
        const uint16_t txtCol  = (style == 6) ? 0x27FB : 0x9CD3;
        const uint16_t tickCol = (style == 6) ? 0x1555 : 0x52AA;
        if (style == 6) {
          // Тонкая рамка вакуумной колбы VFD вокруг дорожек
          gfx->drawRoundRect(28, 16, 390, 36, 4, 0x1492);
          gfx->drawRoundRect(28, 90, 390, 36, 4, 0x1492);
        }
        gfx->setTextColor(txtCol);
        gfx->setCursor(14, 22);  gfx->print("L");
        gfx->setCursor(14, 112); gfx->print("R");

        const char* labels[] = {"-40", "-30", "-20", "-15", "-10", "-6", "-3", "0", "+3", "+6 dB"};
        const int16_t posX[] = {32, 74, 116, 158, 200, 244, 282, 320, 352, 384};
        for (uint8_t i = 0; i < 10; ++i) {
          gfx->setCursor(posX[i], 67);
          gfx->print(labels[i]);
          gfx->drawFastVLine(posX[i] + 4, 56, 5, tickCol);
          gfx->drawFastVLine(posX[i] + 4, 81, 5, tickCol);
        }
      }
    }
  } else {
    for (uint8_t ch = 0; ch < 2; ++ch) {
      Adafruit_GFX* gfx = g_display.getGfx(ch);
      if (!gfx) continue;
      gfx->setFont();
      gfx->setTextSize(2);
      gfx->setTextColor(style == 5 ? 0x2F48 : 0x9CD3);
      gfx->setCursor(114, 68);
      gfx->print(ch == 0 ? "L" : "R");
      gfx->setTextSize(1);
      gfx->setCursor(24, 150);
      gfx->print("-30  -20  -10  -5  0  +3 +6dB");
    }
  }
  _barsInitialized = true;
}


void VuRenderer::_renderBarsFrame(float lvlL, float lvlR, float peakL, float peakR) {
  static uint16_t prevSegCol[2][48];
  static uint8_t  prevStyle = 255;

  const uint8_t style = g_settings.barStyleIdx % 7;
  bool fullBarPass = false;
  if (!_barsInitialized || prevStyle != style) {
    _initBarsStatic();
    prevStyle = style;
    fullBarPass = true;
  }

  uint16_t colLow = 0x07E0, colMid = 0xFFE0, colHigh = 0xF800, colOff = 0x10A2;

  if (style == 1) {
    colLow = 0x07FF; colMid = 0x57FF; colHigh = 0xF810; colOff = 0x0244;
  } else if (style == 2) {
    colLow = 0xFD20; colMid = 0xFEA0; colHigh = 0xF800; colOff = 0x20C0;
  } else if (style == 3) {
    colLow = 0x27E8; colMid = 0xFDE0; colHigh = 0xF800; colOff = 0x0841;
  } else if (style == 4) {
    colLow = 0x3DDF; colMid = 0x867F; colHigh = 0xF800; colOff = 0x10C4;
  } else if (style == 5) {
    colLow = 0x2F48; colMid = 0xFD20; colHigh = 0xFD20; colOff = 0x2104;
  } else if (style == 6) {
    // Настоящий VFD: бирюзово-мятный люминофор и кораллово-красная перегрузка (> 0 дБ)
    colLow = 0x27FB; colMid = 0x27FB; colHigh = 0xF9C7; colOff = 0x01C4;
  }


  const uint8_t numSegs = (style == 3) ? 48 : (style == 5 ? 44 : 28);
  const uint8_t gapPx   = (style == 3 || style == 5) ? 1 : 2;
  const float lvls[2]   = {lvlL, lvlR};
  const float pks[2]    = {peakL, peakR};

  const bool isStereo = (g_display.type() == DISP_SINGLE_NV3007);
  const int16_t bx    = isStereo ? 32  : 24;
  const int16_t bw    = isStereo ? 382 : 192;
  const int16_t bh    = (isStereo && style == 5) ? 21 : 28;
  const int16_t by[2] = { static_cast<int16_t>(isStereo ? (style == 5 ? 12 : 20) : 106),
                          static_cast<int16_t>(isStereo ? (style == 5 ? 108 : 94) : 106) };


  const float segStep = static_cast<float>(bw) / numSegs;
  const int16_t segW  = max<int16_t>(1, static_cast<int16_t>(segStep) - gapPx);
  if (!_ensurePatchBuf(static_cast<size_t>(bw) * bh)) return;

  // Плавный «ламповый» накал дежурного 1-го сегмента (остывает и разгорается за ~350 мс)
  static float idleGlow = 1.0f;
  static uint32_t lastGlowMs = 0;
  const uint32_t nowMs = millis();
  const float dtGlow = (lastGlowMs == 0) ? 0.016f : constrain((nowMs - lastGlowMs) / 1000.0f, 0.001f, 0.1f);
  lastGlowMs = nowMs;

  const float targetGlow = (g_settings.barIdleDot && !g_audio.isMuted()) ? 1.0f : 0.0f;
  const float glowStep = dtGlow / 0.35f; // 350 мс на полный розжиг/остывание
  if (idleGlow < targetGlow) idleGlow = min(targetGlow, idleGlow + glowStep);
  else if (idleGlow > targetGlow) idleGlow = max(targetGlow, idleGlow - glowStep);

  // Нелинейная кривая остывания нити накала (квадратичная гамма)
  const float filamentCurve = idleGlow * idleGlow;

  for (uint8_t ch = 0; ch < 2; ++ch) {
    const uint8_t sigSeg  = static_cast<uint8_t>(lroundf(lvls[ch] * numSegs));
    const uint8_t peakSeg = static_cast<uint8_t>(lroundf(pks[ch] * numSegs));
    const int8_t target   = isStereo ? -1 : static_cast<int8_t>(ch);

    auto getSegColor = [&](uint8_t s) -> uint16_t {
      const uint8_t drawIdx = (style == 4 && ch == 0) ? (numSegs - 1 - s) : s;
      const float ratio = static_cast<float>(drawIdx) / numSegs;
      const uint16_t onCol = (ratio >= 0.82f) ? colHigh : (ratio >= 0.65f ? colMid : colLow);

      if (drawIdx < sigSeg || (peakSeg > 0 && drawIdx == peakSeg - 1)) {
        return onCol; // Активный сигнал или пиковый маркер
      }
      if (drawIdx == 0 && filamentCurve > 0.01f) {
        return blendRGB565(colOff, onCol, filamentCurve); // Остывающий/горящий дежурный сегмент
      }
      return colOff;
    };

    if (fullBarPass) {
      memset(_patchBuf, 0, static_cast<size_t>(bw) * bh * sizeof(uint16_t));
      for (uint8_t s = 0; s < numSegs; ++s) {
        const uint16_t c = getSegColor(s);
        prevSegCol[ch][s] = c;
        const int16_t sx = static_cast<int16_t>(s * segStep);
        for (int16_t y = 0; y < bh; ++y) {
          uint16_t* row = _patchBuf + static_cast<size_t>(y) * bw;
          for (int16_t x = sx; x < min<int16_t>(bw, sx + segW); ++x) row[x] = c;
        }
      }
      g_display.drawRGBBitmap(bx, by[ch], _patchBuf, bw, bh, target);
    } else {
      for (uint8_t s = 0; s < numSegs; ++s) {
        const uint16_t c = getSegColor(s);
        if (prevSegCol[ch][s] == c) continue;
        prevSegCol[ch][s] = c;

        if (style == 6) {
          const uint16_t meshCol = blendRGB565(0x00C2, c, 0.72f);
          const uint16_t wireCol = blendRGB565(0x00C2, c, 0.55f);
          for (int16_t y = 0; y < bh; ++y) {
            uint16_t* row = _patchBuf + static_cast<size_t>(y) * segW;
            const bool isWire = (y == 7 || y == bh - 8);
            for (int16_t x = 0; x < segW; ++x) {
              if (isWire) row[x] = wireCol;
              else if (((x + y) & 1) == 0) row[x] = meshCol;
              else row[x] = c;
            }
          }
        } else {
          const size_t totalPix = static_cast<size_t>(segW) * bh;
          for (size_t i = 0; i < totalPix; ++i) _patchBuf[i] = c;
        }

        const int16_t sx = bx + static_cast<int16_t>(s * segStep);
        g_display.drawRGBBitmap(sx, by[ch], _patchBuf, segW, bh, target);

      }
    }
  }
}

void VuRenderer::_renderMagicEye(float lvlL, float lvlR, bool fullRedraw) {
  constexpr float pi = 3.14159265f;
  const uint32_t warmElapsed = millis() - _eyeWarmupStartMs;
  const bool warmingUp = warmElapsed < 4500;

  // Двухступенчатый прогрев нити накала (0..1.5 с) и люминофора (1.8..4.5 с)
  float heater = constrain(static_cast<float>(warmElapsed) / 1500.0f, 0.0f, 1.0f);
  heater = heater * heater * (3.0f - 2.0f * heater);
  float phosphor = 0.0f;
  if (warmElapsed > 1800) {
    const float rawP = constrain(static_cast<float>(warmElapsed - 1800) / 2700.0f, 0.0f, 1.0f);
    phosphor = powf(rawP, 2.8f);
  }

  if (fullRedraw || !_eyeInitialized) {
    g_display.fillScreen(0x0000);
    _eyeInitialized = true;
  }

  const bool isStereo = (g_display.type() == DISP_SINGLE_NV3007);
  const int16_t radius = isStereo ? 66 : 114;
  const int16_t cx[2] = { static_cast<int16_t>(isStereo ? 112 : 120), static_cast<int16_t>(isStereo ? 316 : 120) };
  const int16_t cy    = isStereo ? 71 : 120;
  const float lvls[2] = { warmingUp ? 0.0f : powf(constrain(lvlL * 1.15f, 0.0f, 1.25f), 1.35f),
                          warmingUp ? 0.0f : powf(constrain(lvlR * 1.15f, 0.0f, 1.25f), 1.35f) };

  const int16_t innerGlow = radius * 36 / 100;
  const int16_t outerGlow = radius * 86 / 100;
  const int16_t hubRadius = radius * 34 / 100;
  const int16_t rimRadius = radius - 2;
  const int16_t boxSize   = radius * 2 + 1;
  if (!_ensurePatchBuf(static_cast<size_t>(boxSize) * boxSize)) return;

  for (uint8_t ch = 0; ch < 2; ++ch) {
    const float lvl = lvls[ch];
    EyeParams p{};
    p.style = g_settings.eyeStyleIdx % 3;
    p.heaterFactor = heater;
    p.phosphorFactor = phosphor;

    if (p.style == 0) {
      const float topGap = (69.0f - 69.0f * (lvl * 0.92f)) * pi / 180.0f;
      p.topOverlap = topGap < 0.0f;
      p.topCos = cosf(fabsf(topGap));
      p.topSin = sinf(fabsf(topGap));
      const float botGap = (69.0f - 69.0f * (powf(lvl, 1.35f) * 0.58f)) * pi / 180.0f;
      p.botOverlap = botGap < 0.0f;
      p.botCos = cosf(fabsf(botGap));
      p.botSin = sinf(fabsf(botGap));
    } else if (p.style == 1) {
      const float crossAng = (42.0f - 42.0f * (lvl * 0.94f)) * pi / 180.0f;
      p.topOverlap = crossAng < 0.0f;
      p.topCos = cosf(fabsf(crossAng));
      p.topSin = sinf(fabsf(crossAng));
    } else {
      const float minR = static_cast<float>(innerGlow + (isStereo ? 6 : 10));
      p.ringOuterRadius = minR + (static_cast<float>(outerGlow) - minR) * min(1.0f, lvl);
      p.peakRimDepth = (lvl > 1.01f) ? min(16.0f, (lvl - 1.01f) * 32.0f) : 0.0f;
    }

    const int32_t rSq    = static_cast<int32_t>(radius) * radius;
    const int32_t inSq   = static_cast<int32_t>(innerGlow) * innerGlow;
    const int32_t outSq  = static_cast<int32_t>(outerGlow) * outerGlow;
    const int32_t hubSq  = static_cast<int32_t>(hubRadius) * hubRadius;
    const int32_t rimSq  = static_cast<int32_t>(rimRadius) * rimRadius;
    const int16_t dotRad = max<int16_t>(3, hubRadius / 4);

    size_t idx = 0;
    for (int16_t dy = -radius; dy <= radius; ++dy) {
      const int32_t dySq = static_cast<int32_t>(dy) * dy;
      for (int16_t dx = -radius; dx <= radius; ++dx) {
        const int32_t dSq = static_cast<int32_t>(dx) * dx + dySq;
        uint16_t color = 0x0000;
        if (dSq <= rSq) {
          const float dist = sqrtf(static_cast<float>(dSq));
          if (dSq >= rimSq) {
            color = 0x4208;
          } else if (dSq <= hubSq) {
            if (dx < -hubRadius / 3 && dy < -hubRadius / 3 && dist < hubRadius - 4) color = 0x2104;
            if (dist <= dotRad) {
              const float t = 1.0f - dist / (dotRad + 1);
              color = (static_cast<uint8_t>(30.0f * t * t * heater) << 11) |
                      (static_cast<uint8_t>(6.0f * t * t * heater) << 5);
            }
          } else if (dSq >= inSq && dSq <= outSq) {
            color = eyeRingColor(p, dx, dy, innerGlow, outerGlow);
          } else {
            color = cathodeGlowColor(dist, dx, dy, innerGlow, outerGlow, heater);
          }
        }
        _patchBuf[idx++] = color;
      }
    }

    const int8_t target = isStereo ? -1 : static_cast<int8_t>(ch);
    g_display.drawRGBBitmap(cx[ch] - radius, cy - radius, _patchBuf, boxSize, boxSize, target);
  }
}

void VuRenderer::_renderSpectrum(bool fullRedraw) {
  static uint8_t prevLit[28];
  static int8_t  prevPk[28];
  static uint8_t prevStyle = 255;

  const uint8_t style = g_settings.specStyleIdx % 3;
  const bool isStereo = (g_display.type() == DISP_SINGLE_NV3007);

  // Палитры: 0 = VFD бирюза (как на фото), 1 = Classic LED, 2 = Warm Amber VFD
  uint16_t bgCol   = (style == 0) ? 0x00A2 : (style == 2 ? 0x1020 : 0x0000);
  uint16_t colLow  = (style == 0) ? 0x27FB : (style == 2 ? 0xFEA0 : 0x07E0);
  uint16_t colHigh = (style == 0) ? 0x27FB : (style == 2 ? 0xFD20 : 0xF800);
  uint16_t colOff  = (style == 0) ? 0x0244 : (style == 2 ? 0x28A0 : 0x10A2);
  uint16_t colBase = (style == 0) ? 0xF986 : (style == 2 ? 0xF800 : 0x05E0); // Красная/зелёная база снизу
  uint16_t colTop  = (style == 0) ? 0xDEFB : (style == 2 ? 0xFF73 : 0xFFE0); // Верхний маркер / пик

  if (fullRedraw || !_specInitialized || prevStyle != style) {
    g_display.fillScreen(bgCol);
    memset(prevLit, 255, sizeof(prevLit));
    memset(prevPk, -2, sizeof(prevPk));
    prevStyle = style;
    _specInitialized = true;

    if (isStereo) {
      Adafruit_GFX* gfx = g_display.getGfx(0);
      if (gfx) {
        // Рамка стеклянной колбы VFD
        gfx->drawRoundRect(8, 6, 412, 130, 5, (style == 0) ? 0x1492 : 0x39E7);
        // Верхний ряд белых/янтарных маркерных точек над каждой из 28 полос (как на фото)
          // Верхний ряд белых/янтарных маркерных точек над каждой из 28 полос
          for (uint8_t b = 0; b < 28; ++b) {
            const int16_t bx = 20 + b * 14;
            gfx->fillRect(bx + 2, 12, 6, 3, colTop);
          }
      }
    }
  }

  const float* bL = g_audio.specBandsL();
  const float* bR = g_audio.specBandsR();
  const float* pL = g_audio.specPeaksL();
  const float* pR = g_audio.specPeaksR();

  if (isStereo) {
    // Широкий NV3007: единый 28-полосный матричный VFD-анализатор (24 точки по высоте в каждом столбце)
    constexpr uint8_t rows = 24;
    constexpr int16_t cellW = 10, cellH = 3, stepY = 4, colH = rows * stepY + 6;
    if (!_ensurePatchBuf(static_cast<size_t>(cellW) * colH)) return;

    for (uint8_t b = 0; b < 28; ++b) {
      const float val = max(bL[b], bR[b]);
      const float pk  = max(pL[b], pR[b]);
      const uint8_t litRows = static_cast<uint8_t>(lroundf(val * rows));
      const int8_t  pkRow   = (pk > 0.03f) ? min<int8_t>(rows - 1, static_cast<int8_t>(lroundf(pk * rows) - 1)) : -1;

      if (prevLit[b] == litRows && prevPk[b] == pkRow) continue;
      prevLit[b] = litRows;
      prevPk[b]  = pkRow;

      // Заполняем буфер одного столбца (10 x 102 px)
      for (size_t i = 0; i < static_cast<size_t>(cellW) * colH; ++i) _patchBuf[i] = bgCol;

      // Рисуем 24 матричных сегмента снизу вверх (с эффектом сетки VFD)
      for (uint8_t r = 0; r < rows; ++r) {
        const int16_t ry = (rows - 1 - r) * stepY;
        const bool isOn = (r < litRows);
        const bool isPk = (static_cast<int8_t>(r) == pkRow);
        uint16_t c = colOff;
        if (isPk) c = colTop;
        else if (isOn) c = (r >= 19) ? colHigh : colLow;

        for (int16_t dy = 0; dy < cellH; ++dy) {
          uint16_t* rowPtr = _patchBuf + static_cast<size_t>(ry + dy) * cellW;
          for (int16_t dx = 0; dx < cellW; ++dx) {
            // Внутри VFD-точки делаем лёгкую пиксельную структуру (через 1 пиксель)
            rowPtr[dx] = ((dx & 1) == 0) ? c : blendRGB565(bgCol, c, 0.65f);
          }
        }
      }
      // Красная/цветная базовая полоска в самом низу столбца (как на фото)
      const int16_t baseY = rows * stepY + 2;
      for (int16_t dy = 0; dy < 3; ++dy) {
        uint16_t* rowPtr = _patchBuf + static_cast<size_t>(baseY + dy) * cellW;
        for (int16_t dx = 0; dx < cellW; ++dx) rowPtr[dx] = colBase;
      }

        g_display.drawRGBBitmap(20 + b * 14, 22, _patchBuf, cellW, colH, -1);
      }
    } else {
    // Пара круглых GC9A01A: 14 полос левого канала на левом экране и 14 полос правого на правом
    constexpr uint8_t rows = 20;
    constexpr int16_t cellW = 9, cellH = 4, stepY = 6, colH = rows * stepY + 6;
    if (!_ensurePatchBuf(static_cast<size_t>(cellW) * colH)) return;

    for (uint8_t ch = 0; ch < 2; ++ch) {
      const float* bArr = (ch == 0) ? bL : bR;
      const float* pArr = (ch == 0) ? pL : pR;
      for (uint8_t b = 0; b < 14; ++b) {
        const uint8_t srcIdx = b * 2;
        const uint8_t cacheIdx = ch * 14 + b;
        const float val = max(bArr[srcIdx], bArr[srcIdx + 1]);
        const float pk  = max(pArr[srcIdx], pArr[srcIdx + 1]);
        const uint8_t litRows = static_cast<uint8_t>(lroundf(val * rows));
        const int8_t  pkRow   = (pk > 0.03f) ? min<int8_t>(rows - 1, static_cast<int8_t>(lroundf(pk * rows) - 1)) : -1;

        if (prevLit[cacheIdx] == litRows && prevPk[cacheIdx] == pkRow) continue;
        prevLit[cacheIdx] = litRows;
        prevPk[cacheIdx]  = pkRow;

        for (size_t i = 0; i < static_cast<size_t>(cellW) * colH; ++i) _patchBuf[i] = bgCol;
        for (uint8_t r = 0; r < rows; ++r) {
          const int16_t ry = (rows - 1 - r) * stepY;
          const bool isOn = (r < litRows);
          const bool isPk = (static_cast<int8_t>(r) == pkRow);
          uint16_t c = isPk ? colTop : (isOn ? (r >= 16 ? colHigh : colLow) : colOff);
          for (int16_t dy = 0; dy < cellH; ++dy) {
            uint16_t* rowPtr = _patchBuf + static_cast<size_t>(ry + dy) * cellW;
            for (int16_t dx = 0; dx < cellW; ++dx) rowPtr[dx] = c;
          }
        }
        const int16_t baseY = rows * stepY + 2;
        for (int16_t dy = 0; dy < 3; ++dy) {
          uint16_t* rowPtr = _patchBuf + static_cast<size_t>(baseY + dy) * cellW;
          for (int16_t dx = 0; dx < cellW; ++dx) rowPtr[dx] = colBase;
        }
        g_display.drawRGBBitmap(38 + b * 12, 58, _patchBuf, cellW, colH, static_cast<int8_t>(ch));
      }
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
  } else if (g_settings.viewMode == VIEW_SEGMENT_BARS) {
    _renderBarsFrame(lvlL, lvlR, peakL, peakR);
  } else if (g_settings.viewMode == VIEW_MAGIC_EYE) {
    _renderMagicEye(lvlL, lvlR, false);
  } else {
    _renderSpectrum(false);
  }
}


