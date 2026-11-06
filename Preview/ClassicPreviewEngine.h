/*
 * ClassicPreviewEngine.h - C API for the Classic Mac preview engine
 *
 * Pure C interface with opaque handle. The Swift side calls these functions
 * via dlopen/@_silgen_name without needing any C++ headers or bridging.
 *
 * Usage:
 *   CPSessionHandle s = cp_create(400, 500, "/path/to/ChicagoFLF.ttf");
 *   const uint8_t* pixels = cp_render(s);
 *   // pixels is RGBA, width*height*4 bytes, valid until next render/destroy
 *   cp_mouse_down(s, 100, 200);
 *   cp_mouse_up(s, 100, 200);
 *   pixels = cp_render(s);
 *   cp_destroy(s);
 */

#ifndef CLASSIC_PREVIEW_ENGINE_H
#define CLASSIC_PREVIEW_ENGINE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mark symbols for export even when -fvisibility=hidden is set. */
#define CP_EXPORT __attribute__((visibility("default")))

/* Opaque session handle */
typedef void* CPSessionHandle;

/* Create a preview session. Initializes font renderer on first call.
 * Returns NULL on failure. */
CP_EXPORT CPSessionHandle cp_create(int width, int height, const char* fontPath);

/* Destroy a preview session and free all resources. */
CP_EXPORT void cp_destroy(CPSessionHandle handle);

/* Render the current state. Returns pointer to RGBA pixel data
 * (width * height * 4 bytes). The pointer is valid until the next
 * cp_render() or cp_destroy() call on this handle. */
CP_EXPORT const uint8_t* cp_render(CPSessionHandle handle);

/* Get dimensions of the session's framebuffer. */
CP_EXPORT int cp_get_width(CPSessionHandle handle);
CP_EXPORT int cp_get_height(CPSessionHandle handle);

/* Mouse events. Coordinates are in framebuffer space (top-left origin). */
CP_EXPORT void cp_mouse_down(CPSessionHandle handle, int x, int y);
CP_EXPORT void cp_mouse_dragged(CPSessionHandle handle, int x, int y);
CP_EXPORT void cp_mouse_up(CPSessionHandle handle, int x, int y);

/* Keyboard event. charCode is the ASCII character, modifiers is a
 * bitmask (cmdKey=256, shiftKey=512, optionKey=2048, controlKey=4096). */
CP_EXPORT void cp_key_down(CPSessionHandle handle, int charCode, int modifiers);

/* Resize the framebuffer. Triggers re-layout on next render. */
CP_EXPORT void cp_resize(CPSessionHandle handle, int width, int height);

/* Check if the display needs updating (state changed since last render). */
CP_EXPORT int cp_needs_display(CPSessionHandle handle);

/* Draw text with the Mac's own bitmap fonts: a resource file of FOND, NFNT
 * and FONT resources (Code Beige's scripts/extract-mac-fonts.py makes one from
 * the user's system disk). Sizes it has no bitmap for still use the TrueType
 * font cp_create was given. Returns 1 if it held fonts. */
CP_EXPORT int cp_set_mac_fonts(const char* path);

/* Stop the Toolbox clock at `ticks` (sixtieths of a second); TickCount
 * returns it until the next call. Negative goes back to the real clock.
 * Snapshot tests step it so animations draw the same every run. */
CP_EXPORT void cp_set_ticks(long long ticks);

#ifdef __cplusplus
}
#endif

#endif /* CLASSIC_PREVIEW_ENGINE_H */
