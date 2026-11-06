// The hooks Claude68's app provides to the engine. They're weak, so an app
// that wants the engine's log lines can define its own.
#include "Settings.h"

__attribute__((weak)) AppSettings gSettings;

__attribute__((weak)) void DebugLog(const char*, const char*) {}

extern "C" __attribute__((weak)) void fast_alloc_log(const char*, const char*) {}
extern "C" __attribute__((weak)) void uecc_con_log(const char*, const char*) {}
