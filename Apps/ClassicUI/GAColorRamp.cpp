/*
 * GAColorRamp - Implementation
 *
 * Color values match PowerPlant's UGAColorRamp exactly.
 */

#include "GAColorRamp.h"
#include "SerialDebug.h"

#include <Gestalt.h>

namespace ClassicUI { namespace GA {

// The 23-level color ramp (16-bit RGB values matching PowerPlant)
static const RGBColor sColorRamp[23] = {
  { 65535, 65535, 65535 },  // 0  White
  { 61166, 61166, 61166 },  // 1  Gray1  (~94%)
  { 56797, 56797, 56797 },  // 2  Gray2  (~87%)
  { 52428, 52428, 52428 },  // 3  Gray3  (~80%)
  { 48059, 48059, 48059 },  // 4  Gray4  (~73%)
  { 43690, 43690, 43690 },  // 5  Gray5  (~67%)
  { 39321, 39321, 39321 },  // 6  Gray6  (~60%)
  { 34952, 34952, 34952 },  // 7  Gray7  (~53%)
  { 30583, 30583, 30583 },  // 8  Gray8  (~47%)
  { 26214, 26214, 26214 },  // 9  Gray9  (~40%)
  { 21845, 21845, 21845 },  // 10 Gray10 (~33%)
  { 17476, 17476, 17476 },  // 11 Gray11 (~27%)
  {  8738,  8738,  8738 },  // 12 Gray12 (~13%)
  {     0,     0,     0 },  // 13 Black
  { 13107, 13107, 13107 },  // 14 GrayA1 (~20%)
  {  4369,  4369,  4369 },  // 15 GrayA2 (~7%, nearly black)
  { 52428, 52428, 65535 },  // 16 Purple1 (light purple)
  { 39321, 39321, 65535 },  // 17 Purple2 (medium purple)
  { 26214, 26214, 52428 },  // 18 Purple3 (dark purple)
  { 13107, 13107, 39321 },  // 19 Purple4 (darkest purple)
  { 13107, 13107, 26214 },  // 20 ScrollOutline (51,51,102)
  { 41891, 41891, 55255 },  // 21 ScrollArrowFill (163,163,215)
  { 26214, 26214, 39321 },  // 22 ScrollGrooveDark (102,102,153)
};

RGBColor GetColor(short index) {
  if (index < 0) index = 0;
  if (index > 22) index = 22;
  return sColorRamp[index];
}

void SetForeColor(short index) {
  ForeRGB(GetColor(index));
}

void SetBackColor(short index) {
  BackRGB(GetColor(index));
}

namespace {

bool hasColorQuickDraw() {
#ifdef CLASSIC_PREVIEW
  return true;
#else
  static long version = -1;
  if (version < 0 && Gestalt(gestaltQuickdrawVersion, &version) != noErr) version = 0;
  return version >= gestalt8BitQD;
#endif
}

bool isLight(const RGBColor& color) {
  long luma = (long(color.red) * 77 + long(color.green) * 150 + long(color.blue) * 29) >> 8;
  return luma >= 0x8000;
}

}  // namespace

bool IsMonochrome() {
#ifdef CLASSIC_PREVIEW
  return false;
#else
  if (!hasColorQuickDraw()) return true;
  GDHandle device = GetMainDevice();
  return device && (**(**device).gdPMap).pixelSize == 1;
#endif
}

void ForeRGB(const RGBColor& color) {
  if (!IsMonochrome()) {
    RGBForeColor(&color);
  } else if (hasColorQuickDraw()) {
    RGBColor bw = isLight(color) ? GetColor(kWhite) : GetColor(kBlack);
    RGBForeColor(&bw);
  } else {
    ForeColor(isLight(color) ? whiteColor : blackColor);
  }
}

void BackRGB(const RGBColor& color) {
  if (!IsMonochrome()) {
    RGBBackColor(&color);
  } else if (hasColorQuickDraw()) {
    RGBColor bw = isLight(color) ? GetColor(kWhite) : GetColor(kBlack);
    RGBBackColor(&bw);
  } else {
    BackColor(isLight(color) ? whiteColor : blackColor);
  }
}

}} // namespace ClassicUI::GA
