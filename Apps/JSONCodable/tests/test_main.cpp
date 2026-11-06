/*
 * JSONCodable Test Suite
 *
 * Run this in BasiliskII to verify 68k compatibility.
 * Results are written to Unix:test_json.log
 */

#if defined(__APPLE__) && !defined(RETRO68)
// Native macOS build (for development/debugging)
#include <cstdio>
#else
// Classic Mac OS build
#include <Quickdraw.h>
#include <Fonts.h>
#include <Windows.h>
#include <Menus.h>
#include <TextEdit.h>
#include <Dialogs.h>
#endif

#include "TestFramework.h"

// Forward declarations
void runParserTests();
void runCodableTests();

int main() {
#if defined(__APPLE__) && !defined(RETRO68)
    // Native build - no toolbox init needed
#else
    // Classic Mac OS - initialize toolbox
    InitGraf(&qd.thePort);
    InitFonts();
    InitWindows();
    InitMenus();
    TEInit();
    InitDialogs(nil);
    InitCursor();
#endif

    // Initialize test framework
    if (!Test::init("Unix:test_json.log")) {
        // Fallback if Unix path doesn't work
        Test::init("test_json.log");
    }

    // Run all tests
    runParserTests();
    runCodableTests();

    // Finish and return exit code
    return Test::finish();
}
