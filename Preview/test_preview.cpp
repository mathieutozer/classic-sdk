/*
 * test_preview.cpp - Standalone verification of the Classic preview engine
 *
 * Tests the full pipeline: create session → render → click → re-render.
 * Uses the C API exclusively (same interface Swift will use).
 */

#include "ClassicPreviewEngine.h"
#include "FrameBuffer.h"

#include <cassert>
#include <cstdio>
#include <cstring>

// Count non-white pixels in an RGBA buffer
static int countNonWhitePixels(const uint8_t* pixels, int width, int height) {
  int count = 0;
  for (int i = 0; i < width * height; i++) {
    int offset = i * 4;
    if (pixels[offset] != 255 || pixels[offset + 1] != 255 ||
        pixels[offset + 2] != 255) {
      count++;
    }
  }
  return count;
}

// Compare two RGBA buffers and count differing pixels
static int countChangedPixels(const uint8_t* a, const uint8_t* b,
                              int width, int height) {
  int count = 0;
  for (int i = 0; i < width * height * 4; i += 4) {
    if (a[i] != b[i] || a[i + 1] != b[i + 1] ||
        a[i + 2] != b[i + 2] || a[i + 3] != b[i + 3]) {
      count++;
    }
  }
  return count;
}

int main() {
  printf("=== Classic Preview Engine Test ===\n\n");

  int W = 400;
  int H = 500;

  // --- Test 1: Create session ---
  printf("Test 1: Create session... ");
  CPSessionHandle session = cp_create(W, H, CHICAGO_FONT_PATH);
  assert(session != nullptr);
  assert(cp_get_width(session) == W);
  assert(cp_get_height(session) == H);
  printf("PASS\n");

  // --- Test 2: Initial render ---
  printf("Test 2: Initial render... ");
  const uint8_t* pixels = cp_render(session);
  assert(pixels != nullptr);
  int nonWhite = countNonWhitePixels(pixels, W, H);
  printf("(%d non-white pixels) ", nonWhite);
  assert(nonWhite > 100);  // Should have text, buttons, etc.
  printf("PASS\n");

  // --- Test 3: Needs display after click ---
  printf("Test 3: Needs display tracking... ");
  assert(cp_needs_display(session) == 0);  // Just rendered
  // Save a copy of current pixels for comparison
  size_t bufSize = W * H * 4;
  auto* prevPixels = new uint8_t[bufSize];
  memcpy(prevPixels, pixels, bufSize);

  // Click in the center area where the "+" button likely is.
  // The exact position doesn't matter much — what matters is that
  // the engine processes the click without crashing.
  // The "+" button is in the HStack after "Count: 0" text.
  // At 400x500, the center area ~(220, 120) should be near "+" button.
  cp_mouse_down(session, 220, 120);
  cp_mouse_up(session, 220, 120);
  assert(cp_needs_display(session) == 1);
  printf("PASS\n");

  // --- Test 4: Re-render after click ---
  printf("Test 4: Re-render after click... ");
  pixels = cp_render(session);
  assert(pixels != nullptr);
  assert(cp_needs_display(session) == 0);
  printf("PASS\n");

  // --- Test 5: Resize ---
  printf("Test 5: Resize... ");
  cp_resize(session, 500, 600);
  assert(cp_get_width(session) == 500);
  assert(cp_get_height(session) == 600);
  assert(cp_needs_display(session) == 1);
  pixels = cp_render(session);
  assert(pixels != nullptr);
  int nonWhiteResized = countNonWhitePixels(pixels, 500, 600);
  printf("(%d non-white pixels) ", nonWhiteResized);
  assert(nonWhiteResized > 100);
  printf("PASS\n");

  // --- Test 6: Key event (no crash) ---
  printf("Test 6: Key event... ");
  cp_key_down(session, 'a', 0);  // Should not crash
  cp_key_down(session, 'b', 256);  // Cmd+B, should not crash
  printf("PASS\n");

  // --- Test 7: Null handle safety ---
  printf("Test 7: Null handle safety... ");
  cp_render(nullptr);
  cp_mouse_down(nullptr, 0, 0);
  cp_mouse_up(nullptr, 0, 0);
  cp_key_down(nullptr, 0, 0);
  cp_resize(nullptr, 100, 100);
  assert(cp_needs_display(nullptr) == 0);
  assert(cp_get_width(nullptr) == 0);
  assert(cp_get_height(nullptr) == 0);
  printf("PASS\n");

  // --- Cleanup ---
  delete[] prevPixels;
  cp_destroy(session);

  printf("\n=== All tests passed! ===\n");
  return 0;
}
