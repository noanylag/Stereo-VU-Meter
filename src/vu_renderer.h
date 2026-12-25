#pragma once
#include <Arduino.h>
#include <vector>
#include "config.h"

class VuRenderer {
public:
  void begin();
  void showBootLogo();          // Чистый логотип NoanyLag с плавным появлением
  void scanSkins();             // Сканирование /skins/round, /skins/stereo и /skins/bars
  void applyCurrentMode();      // Переключение «на лету» Стрелки <-> Дорожки
  void nextSkin();              // Перебор скинов внутри активного режима
  void render(float lvlL, float lvlR, float peakL, float peakR);

  size_t roundSkinCount()  const { return _roundSkins.size(); }
  size_t stereoSkinCount() const { return _stereoSkins.size(); }
  size_t barSkinCount()    const { return _barSkins.size(); }

private:
  std::vector<String> _roundSkins;
  std::vector<String> _stereoSkins;
  std::vector<String> _barSkins;

  uint16_t* _bgPixels = nullptr;
  size_t    _bgCap    = 0;
  bool      _bgLoaded = false;

  uint16_t* _patchBuf = nullptr;
  size_t    _patchCap = 0;

  SkinConfig _skinCfg;
  float      _drawnLevel[2] = {-1.0f, -1.0f};
  bool       _needleDrawn[2] = {false, false};
  bool       _barsInitialized = false;
  bool       _eyeInitialized  = false;
  bool       _specInitialized = false;
  uint32_t   _eyeWarmupStartMs = 0;

  bool _ensurePatchBuf(size_t pixels);
  bool _loadSkinAsset(const String& rgbPath);
  void _loadSkinConfig(const String& cfgPath);
  void _drawFallbackDial();

  void _renderNeedleChannel(uint8_t channel, float level);
  void _initBarsStatic();
  void _renderBarsFrame(float lvlL, float lvlR, float peakL, float peakR);
  void _renderMagicEye(float lvlL, float lvlR, bool fullRedraw);
  void _renderSpectrum(bool fullRedraw);
};




extern VuRenderer g_renderer;

