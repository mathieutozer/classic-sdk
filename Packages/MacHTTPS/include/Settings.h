#pragma once
/* Stands in for Claude68's ui/Settings.h: the engine's prefs file keeps these
   settings beside its TLS caches. Code Beige apps keep their own settings, so
   only the layout matters here. */

struct AppSettings {
    char apiKey[255];
    char debugMode;
};

bool LoadSettings(AppSettings &settings);
void SaveSettings(const AppSettings &settings);

extern AppSettings gSettings;

#include "tls_cache.h"
