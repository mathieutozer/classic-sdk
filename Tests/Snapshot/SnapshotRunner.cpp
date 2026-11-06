/*
 * SnapshotRunner.cpp - classic-snapshot: snapshot tests over the native preview.
 *
 * Loads an app's preview library (the one Code Beige's preview pane loads), plays
 * a scene script against it through the same C API, and compares the screens
 * it asks for with reference PNGs.
 *
 *   classic-snapshot run <preview.dylib> <scene> --font <ttf>
 *                        --references <dir> --output <dir>
 *                        [--mac-fonts <file>] [--record]
 *
 * --mac-fonts draws text with the Mac's own bitmap fonts (cp_set_mac_fonts),
 * as the Mac would; sizes they don't have use the TrueType --font.
 *   classic-snapshot compare <a.png> <b.png> [--rect x,y,w,h] [--at x,y [--search n]]
 *                            [--diff out.png]
 *
 * A scene is a text file of commands, one per line (# starts a comment):
 *
 *   size W H            screen size; before anything else (default 512 342)
 *   wait SECONDS        let the app run: idle, rendering whenever it asks
 *   settle [SECONDS]    run until nothing has asked to draw for a quarter
 *                       second, or SECONDS (default 5) have passed
 *
 * Time is the preview's virtual clock (cp_set_ticks): each turn of the idle
 * loop is one tick, a sixtieth of a second, so a second is 60 turns however
 * fast the machine is, and animations land on the same frame every run.
 *   click X Y           mouse down and up at X,Y
 *   down X Y / drag X Y / up X Y
 *   key NAME            a key: a letter, or return, tab, delete, escape,
 *                       left, right, up, down, space; prefix cmd+, shift+,
 *                       option+ or ctrl+ for modifiers (cmd+shift+z)
 *   type TEXT           the rest of the line, a key at a time
 *   resize W H
 *   origin X Y          ignored here: where the window's content is on a
 *                       Mac's screen, for scripts/emulator-scene.py in Code Beige
 *   ignore X Y W H      leave this area out of the snapshots that follow:
 *                       something that changes on its own on a real Mac (an
 *                       animation, a clock), which emulator scores skip
 *   snapshot NAME [N]   compare the screen with <references>/<scene>/NAME.png,
 *                       allowing up to N differing pixels (default 0)
 *
 * With --record (or CLASSIC_SNAPSHOT_RECORD=1) snapshots write the reference
 * instead. A missing reference is recorded, and the run fails so it is noticed.
 * On a mismatch the actual screen and a diff image go to <output>/<scene>/.
 *
 * compare prints how much of two images match, for measuring the preview
 * against the emulator: "match 97.31% (1234 of 45900 pixels differ)". --rect
 * picks an area of the first image; --at puts it at x,y in the second (an
 * emulator screenshot, with the window's content wherever the Mac drew it),
 * and --search tries offsets up to n pixels from there and keeps the best.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>

#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

// --- Images -----------------------------------------------------------------

struct Image {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> rgba;  // width * height * 4
  bool empty() const { return rgba.empty(); }
};

CFURLRef fileURL(const std::string& path) {
  return CFURLCreateFromFileSystemRepresentation(
      nullptr, reinterpret_cast<const UInt8*>(path.c_str()), path.size(), false);
}

bool writePNG(const Image& image, const std::string& path) {
  CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGDataProviderRef data = CGDataProviderCreateWithData(nullptr, image.rgba.data(), image.rgba.size(), nullptr);
  CGImageRef cg = CGImageCreate(image.width, image.height, 8, 32, image.width * 4, space,
                                kCGBitmapByteOrderDefault | kCGImageAlphaLast, data, nullptr, false,
                                kCGRenderingIntentDefault);
  CFURLRef url = fileURL(path);
  CGImageDestinationRef dest = CGImageDestinationCreateWithURL(url, CFSTR("public.png"), 1, nullptr);
  bool ok = false;
  if (dest) {
    CGImageDestinationAddImage(dest, cg, nullptr);
    ok = CGImageDestinationFinalize(dest);
    CFRelease(dest);
  }
  CFRelease(url);
  CGImageRelease(cg);
  CGDataProviderRelease(data);
  CGColorSpaceRelease(space);
  return ok;
}

Image readPNG(const std::string& path) {
  Image image;
  CFURLRef url = fileURL(path);
  CGImageSourceRef source = CGImageSourceCreateWithURL(url, nullptr);
  CFRelease(url);
  if (!source) return image;
  CGImageRef cg = CGImageSourceCreateImageAtIndex(source, 0, nullptr);
  CFRelease(source);
  if (!cg) return image;
  image.width = static_cast<int>(CGImageGetWidth(cg));
  image.height = static_cast<int>(CGImageGetHeight(cg));
  image.rgba.assign(static_cast<size_t>(image.width) * image.height * 4, 0);
  CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGContextRef ctx = CGBitmapContextCreate(image.rgba.data(), image.width, image.height, 8, image.width * 4,
                                           space, kCGBitmapByteOrderDefault | kCGImageAlphaPremultipliedLast);
  CGContextDrawImage(ctx, CGRectMake(0, 0, image.width, image.height), cg);
  CGContextRelease(ctx);
  CGColorSpaceRelease(space);
  CGImageRelease(cg);
  return image;
}

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;
};

bool contains(const std::vector<Rect>& rects, int x, int y) {
  for (const auto& r : rects)
    if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return true;
  return false;
}

// Pixels that differ in colour (alpha ignored) between `area` of a and the
// same-sized area of b at (bx, by), leaving out `ignored` (in a's
// coordinates: an animation, say). `compared` gets how many were looked at.
long countDifferences(const Image& a, const Image& b, const Rect& area, Image* diff, int bx, int by,
                      const std::vector<Rect>& ignored = {}, long* compared = nullptr) {
  if (diff) {
    diff->width = area.w;
    diff->height = area.h;
    diff->rgba.assign(static_cast<size_t>(area.w) * area.h * 4, 255);
  }
  long count = 0;
  long looked = 0;
  for (int y = 0; y < area.h; ++y) {
    for (int x = 0; x < area.w; ++x) {
      if (!ignored.empty() && contains(ignored, area.x + x, area.y + y)) {
        if (diff) {
          uint8_t* pd = &diff->rgba[(y * area.w + x) * 4];
          pd[0] = 200;  // left out: pale blue
          pd[1] = 220;
          pd[2] = 255;
        }
        continue;
      }
      ++looked;
      const uint8_t* pa = &a.rgba[((area.y + y) * a.width + area.x + x) * 4];
      const uint8_t* pb = &b.rgba[((by + y) * b.width + bx + x) * 4];
      bool same = pa[0] == pb[0] && pa[1] == pb[1] && pa[2] == pb[2];
      if (!same) ++count;
      if (diff) {
        uint8_t* pd = &diff->rgba[(y * area.w + x) * 4];
        if (same) {
          // The expected image, faded, so the differences stand out.
          uint8_t grey = static_cast<uint8_t>(192 + (pa[0] + pa[1] + pa[2]) / 12);
          pd[0] = pd[1] = pd[2] = grey;
        } else {
          pd[0] = 255;
          pd[1] = 0;
          pd[2] = 0;
        }
        pd[3] = 255;
      }
    }
  }
  if (compared) *compared = looked;
  return count;
}

bool fileExists(const std::string& path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0;
}

void makeDirectories(const std::string& path) {
  std::string partial;
  std::stringstream parts(path);
  std::string part;
  if (!path.empty() && path[0] == '/') partial = "/";
  while (std::getline(parts, part, '/')) {
    if (part.empty()) continue;
    partial += part + "/";
    mkdir(partial.c_str(), 0755);
  }
}

std::string baseName(const std::string& path) {
  size_t slash = path.find_last_of('/');
  std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
  size_t dot = name.find_last_of('.');
  return dot == std::string::npos ? name : name.substr(0, dot);
}

// --- The preview library ----------------------------------------------------

struct Preview {
  using Handle = void*;
  Handle (*create)(int, int, const char*) = nullptr;
  void (*destroy)(Handle) = nullptr;
  const uint8_t* (*render)(Handle) = nullptr;
  void (*mouseDown)(Handle, int, int) = nullptr;
  void (*mouseDragged)(Handle, int, int) = nullptr;
  void (*mouseUp)(Handle, int, int) = nullptr;
  void (*keyDown)(Handle, int, int) = nullptr;
  void (*resize)(Handle, int, int) = nullptr;
  int (*needsDisplay)(Handle) = nullptr;
  void (*setTicks)(long long) = nullptr;  // optional: older previews lack it
  int (*setMacFonts)(const char*) = nullptr;  // optional too

  bool load(const std::string& path, std::string& error) {
    void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
      error = dlerror();
      return false;
    }
#define CP_BIND(field, symbol)                                         \
  field = reinterpret_cast<decltype(field)>(dlsym(lib, symbol));       \
  if (!field) {                                                        \
    error = std::string("missing ") + symbol;                          \
    return false;                                                      \
  }
    CP_BIND(create, "cp_create");
    CP_BIND(destroy, "cp_destroy");
    CP_BIND(render, "cp_render");
    CP_BIND(mouseDown, "cp_mouse_down");
    CP_BIND(mouseDragged, "cp_mouse_dragged");
    CP_BIND(mouseUp, "cp_mouse_up");
    CP_BIND(keyDown, "cp_key_down");
    CP_BIND(resize, "cp_resize");
    CP_BIND(needsDisplay, "cp_needs_display");
#undef CP_BIND
    setTicks = reinterpret_cast<decltype(setTicks)>(dlsym(lib, "cp_set_ticks"));
    setMacFonts = reinterpret_cast<decltype(setMacFonts)>(dlsym(lib, "cp_set_mac_fonts"));
    return true;
  }
};

// --- Running a scene --------------------------------------------------------

struct Run {
  Preview preview;
  Preview::Handle session = nullptr;
  int width = 512;
  int height = 342;
  std::string font;
  std::string macFonts;  // the Mac's bitmap fonts, if given
  std::string sceneName;
  std::string references;
  std::string output;
  bool record = false;
  int failures = 0;
  std::vector<Rect> ignored;  // left out of every comparison (the scene's ignore lines)
  long long ticks = 600;  // the virtual clock, when the preview has one
  Image screen;

  void capture(const uint8_t* pixels) {
    if (!pixels) return;
    screen.width = width;
    screen.height = height;
    screen.rgba.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
  }

  // One turn of the host's loop, as Code Beige's preview pane runs it: let the
  // app's threads have the Mac for a moment, then draw if it asked to. Each
  // turn is a tick on the virtual clock, so time moves with the scene, not
  // with how fast the machine is.
  bool idleOnce() {
    if (preview.setTicks) preview.setTicks(++ticks);
    usleep(16000);
    if (preview.needsDisplay(session)) {
      capture(preview.render(session));
      return true;
    }
    return false;
  }

  void wait(double seconds) {
    for (long turn = 0, turns = std::lround(seconds * 60); turn < turns; ++turn) idleOnce();
  }

  // Counted in turns, so an app that never stops drawing (an animation)
  // still stops at the same moment.
  void settle(double maxSeconds) {
    long quiet = 0;
    for (long turn = 0, turns = std::lround(maxSeconds * 60); turn < turns; ++turn) {
      quiet = idleOnce() ? 0 : quiet + 1;
      if (quiet >= 15) return;
    }
    fprintf(stderr, "classic-snapshot: %s still drawing after %.1fs\n", sceneName.c_str(), maxSeconds);
  }

  void snapshot(const std::string& name, long tolerance) {
    capture(preview.render(session));
    std::string refDir = references + "/" + sceneName;
    std::string refPath = refDir + "/" + name + ".png";
    if (record || !fileExists(refPath)) {
      makeDirectories(refDir);
      if (!writePNG(screen, refPath)) {
        fprintf(stderr, "FAIL %s/%s: can't write %s\n", sceneName.c_str(), name.c_str(), refPath.c_str());
        ++failures;
        return;
      }
      if (record) {
        printf("recorded %s\n", refPath.c_str());
      } else {
        printf("FAIL %s/%s: no reference, recorded %s\n", sceneName.c_str(), name.c_str(), refPath.c_str());
        ++failures;
      }
      return;
    }
    Image expected = readPNG(refPath);
    std::string outDir = output + "/" + sceneName;
    if (expected.width != screen.width || expected.height != screen.height) {
      makeDirectories(outDir);
      writePNG(screen, outDir + "/" + name + ".actual.png");
      printf("FAIL %s/%s: reference is %dx%d, screen is %dx%d\n", sceneName.c_str(), name.c_str(),
             expected.width, expected.height, screen.width, screen.height);
      ++failures;
      return;
    }
    Image diff;
    long differing = countDifferences(expected, screen, {0, 0, width, height}, &diff, 0, 0, ignored);
    if (differing <= tolerance) {
      printf("ok   %s/%s%s\n", sceneName.c_str(), name.c_str(),
             differing ? (" (" + std::to_string(differing) + " pixels within tolerance)").c_str() : "");
      return;
    }
    makeDirectories(outDir);
    std::string actualPath = outDir + "/" + name + ".actual.png";
    std::string diffPath = outDir + "/" + name + ".diff.png";
    writePNG(screen, actualPath);
    writePNG(diff, diffPath);
    printf("FAIL %s/%s: %ld pixels differ\n     expected %s\n     actual   %s\n     diff     %s\n",
           sceneName.c_str(), name.c_str(), differing, refPath.c_str(), actualPath.c_str(), diffPath.c_str());
    ++failures;
  }

  void key(const std::string& spec) {
    int modifiers = 0;
    std::string rest = spec;
    struct Mod {
      const char* name;
      int bits;
    } mods[] = {{"cmd+", 256}, {"shift+", 512}, {"option+", 2048}, {"ctrl+", 4096}};
    for (bool found = true; found;) {
      found = false;
      for (const auto& m : mods) {
        size_t n = strlen(m.name);
        if (rest.size() > n && rest.compare(0, n, m.name) == 0) {
          modifiers |= m.bits;
          rest = rest.substr(n);
          found = true;
        }
      }
    }
    struct Named {
      const char* name;
      int code;
    } named[] = {{"return", 13}, {"enter", 3},  {"tab", 9},   {"delete", 8}, {"escape", 27},
                 {"left", 28},   {"right", 29}, {"up", 30},   {"down", 31},  {"space", 32}};
    int code = -1;
    for (const auto& k : named)
      if (rest == k.name) code = k.code;
    if (code < 0 && rest.size() == 1) code = static_cast<unsigned char>(rest[0]);
    if (code < 0) {
      fprintf(stderr, "classic-snapshot: unknown key '%s'\n", spec.c_str());
      ++failures;
      return;
    }
    preview.keyDown(session, code, modifiers);
    idleOnce();
  }

  bool start() {
    if (!macFonts.empty()) {
      if (!preview.setMacFonts || !preview.setMacFonts(macFonts.c_str())) {
        fprintf(stderr, "classic-snapshot: no Mac fonts from %s\n", macFonts.c_str());
        return false;
      }
    }
    if (preview.setTicks) preview.setTicks(ticks);
    else fprintf(stderr, "classic-snapshot: this preview has no virtual clock; animations will vary\n");
    session = preview.create(width, height, font.c_str());
    if (!session) {
      fprintf(stderr, "classic-snapshot: the preview didn't start\n");
      return false;
    }
    capture(preview.render(session));
    return true;
  }

  int play(const std::string& scenePath) {
    std::ifstream file(scenePath);
    if (!file) {
      fprintf(stderr, "classic-snapshot: can't read %s\n", scenePath.c_str());
      return 2;
    }
    std::string line;
    int lineNo = 0;
    while (std::getline(file, line)) {
      ++lineNo;
      size_t hash = line.find('#');
      std::string text = hash == std::string::npos ? line : line.substr(0, hash);
      std::istringstream words(text);
      std::string command;
      if (!(words >> command)) continue;
      if (command == "size" && !session) {
        words >> width >> height;
        continue;
      }
      if (command == "origin") continue;  // where the window is on a Mac's screen (emulator-scene.py)
      if (command == "ignore") {
        Rect r;
        words >> r.x >> r.y >> r.w >> r.h;
        ignored.push_back(r);
        continue;
      }
      if (!session && !start()) return 2;
      int x = 0, y = 0;
      if (command == "wait") {
        double s = 0;
        words >> s;
        wait(s);
      } else if (command == "settle") {
        double s = 5;
        words >> s;
        settle(s);
      } else if (command == "click") {
        words >> x >> y;
        preview.mouseDown(session, x, y);
        idleOnce();
        preview.mouseUp(session, x, y);
        idleOnce();
      } else if (command == "down") {
        words >> x >> y;
        preview.mouseDown(session, x, y);
        idleOnce();
      } else if (command == "drag") {
        words >> x >> y;
        preview.mouseDragged(session, x, y);
        idleOnce();
      } else if (command == "up") {
        words >> x >> y;
        preview.mouseUp(session, x, y);
        idleOnce();
      } else if (command == "key") {
        std::string spec;
        words >> spec;
        key(spec);
      } else if (command == "type") {
        std::string rest;
        std::getline(words, rest);
        size_t first = rest.find_first_not_of(' ');
        if (first != std::string::npos) rest = rest.substr(first);
        for (char c : rest) {
          preview.keyDown(session, static_cast<unsigned char>(c), 0);
          idleOnce();
        }
      } else if (command == "resize") {
        words >> width >> height;
        preview.resize(session, width, height);
        capture(preview.render(session));
      } else if (command == "snapshot") {
        std::string name;
        long tolerance = 0;
        words >> name >> tolerance;
        snapshot(name, tolerance);
      } else {
        fprintf(stderr, "%s:%d: unknown command '%s'\n", scenePath.c_str(), lineNo, command.c_str());
        return 2;
      }
    }
    if (!session && !start()) return 2;
    preview.destroy(session);
    return failures ? 1 : 0;
  }
};

const char* optionValue(int argc, char** argv, const char* name) {
  for (int i = 0; i < argc - 1; ++i)
    if (strcmp(argv[i], name) == 0) return argv[i + 1];
  return nullptr;
}

bool hasFlag(int argc, char** argv, const char* name) {
  for (int i = 0; i < argc; ++i)
    if (strcmp(argv[i], name) == 0) return true;
  return false;
}

int usage() {
  fprintf(stderr,
          "usage: classic-snapshot run <preview.dylib> <scene> --font <ttf> --references <dir> --output <dir> "
          "[--mac-fonts <file>] [--record]\n"
          "       classic-snapshot compare <a.png> <b.png> [--rect x,y,w,h] [--at x,y [--search n]]\n"
          "                                [--ignore x,y,w,h ...] [--diff out.png]\n");
  return 2;
}

int runCommand(int argc, char** argv) {
  if (argc < 4) return usage();
  Run run;
  const char* font = optionValue(argc, argv, "--font");
  const char* references = optionValue(argc, argv, "--references");
  const char* output = optionValue(argc, argv, "--output");
  if (!font || !references || !output) return usage();
  if (!fileExists(font)) {
    fprintf(stderr, "classic-snapshot: no font at %s\n", font);
    return 2;
  }
  run.font = font;
  if (const char* macFonts = optionValue(argc, argv, "--mac-fonts")) run.macFonts = macFonts;
  run.references = references;
  run.output = output;
  const char* recordEnv = getenv("CLASSIC_SNAPSHOT_RECORD");
  run.record = hasFlag(argc, argv, "--record") || (recordEnv && *recordEnv && strcmp(recordEnv, "0") != 0);
  run.sceneName = baseName(argv[3]);
  std::string error;
  if (!run.preview.load(argv[2], error)) {
    fprintf(stderr, "classic-snapshot: can't load %s: %s\n", argv[2], error.c_str());
    return 2;
  }
  return run.play(argv[3]);
}

int compareCommand(int argc, char** argv) {
  if (argc < 4) return usage();
  Image a = readPNG(argv[2]);
  Image b = readPNG(argv[3]);
  if (a.empty() || b.empty()) {
    fprintf(stderr, "classic-snapshot: can't read %s\n", a.empty() ? argv[2] : argv[3]);
    return 2;
  }
  Rect area{0, 0, a.width, a.height};
  if (!optionValue(argc, argv, "--at")) area = {0, 0, std::min(a.width, b.width), std::min(a.height, b.height)};
  if (const char* rect = optionValue(argc, argv, "--rect")) {
    if (sscanf(rect, "%d,%d,%d,%d", &area.x, &area.y, &area.w, &area.h) != 4) return usage();
  }
  // Where the area falls in b: the same place, or --at, or the best match
  // within --search pixels of it (an emulator screenshot, say, with the
  // window wherever the Mac put it).
  int bx = area.x, by = area.y, search = 0;
  if (const char* at = optionValue(argc, argv, "--at")) {
    if (sscanf(at, "%d,%d", &bx, &by) != 2) return usage();
  }
  if (const char* n = optionValue(argc, argv, "--search")) search = atoi(n);
  std::vector<Rect> ignored;  // in a's coordinates
  for (int i = 0; i < argc - 1; ++i) {
    if (strcmp(argv[i], "--ignore") != 0) continue;
    Rect r;
    if (sscanf(argv[i + 1], "%d,%d,%d,%d", &r.x, &r.y, &r.w, &r.h) != 4) return usage();
    ignored.push_back(r);
  }
  auto inside = [&](int x, int y) {
    return area.x >= 0 && area.y >= 0 && area.x + area.w <= a.width && area.y + area.h <= a.height && x >= 0 &&
           y >= 0 && x + area.w <= b.width && y + area.h <= b.height;
  };
  long best = -1;
  int bestX = bx, bestY = by;
  for (int dy = -search; dy <= search; ++dy) {
    for (int dx = -search; dx <= search; ++dx) {
      if (!inside(bx + dx, by + dy)) continue;
      long d = countDifferences(a, b, area, nullptr, bx + dx, by + dy, ignored);
      if (best < 0 || d < best) {
        best = d;
        bestX = bx + dx;
        bestY = by + dy;
      }
    }
  }
  if (best < 0) {
    fprintf(stderr, "classic-snapshot: the area isn't inside both images\n");
    return 2;
  }
  Image diff;
  long total = 0;
  long differing = countDifferences(a, b, area, &diff, bestX, bestY, ignored, &total);
  printf("match %.2f%% (%ld of %ld pixels differ)", total ? 100.0 * (total - differing) / total : 100.0,
         differing, total);
  if (search) printf(" at %d,%d", bestX, bestY);
  printf("\n");
  if (const char* diffPath = optionValue(argc, argv, "--diff")) writePNG(diff, diffPath);
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage();
  if (strcmp(argv[1], "run") == 0) return runCommand(argc, argv);
  if (strcmp(argv[1], "compare") == 0) return compareCommand(argc, argv);
  return usage();
}
