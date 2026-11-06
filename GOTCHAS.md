# Classic Mac / Retro68 Development Gotchas

A list of pitfalls and issues encountered when developing for Classic Mac OS with the Retro68 toolchain.

## std::vector with Brace Initialization in Struct Default Members

**Problem:** Using `std::vector` with brace initialization as a default member initializer causes the app to hang on launch.

```cpp
// BAD - causes hang on startup
struct AppState {
    std::vector<ComponentId> expandedIds = {
        ComponentId::Controls,
        ComponentId::Text,
        ComponentId::Layout
    };
};
```

**Solution:** Initialize the vector explicitly in code rather than in the struct definition.

```cpp
// GOOD - initialize explicitly
struct AppState {
    std::vector<ComponentId> expandedIds;  // Leave uninitialized
};

// In main() or wherever you create the initial state:
AppState initialState;
initialState.expandedIds.push_back(ComponentId::Controls);
initialState.expandedIds.push_back(ComponentId::Text);
initialState.expandedIds.push_back(ComponentId::Layout);
```

**Why:** Complex static/default member initialization with STL containers can cause issues with the 68k runtime initialization sequence.

---

## Global Data Isn't Limited to 32KB

Earlier versions of this file said an app hangs before `main()` once its global data (the below-A5 area) passes 32,766 bytes. That's wrong for Retro68: its code reaches globals through absolute addresses that are relocated when the app loads, not through 16-bit `(displacement,A5)` offsets. Secure Fetch launches with 154 KB of globals, and Claude68 ships with 179 KB and runs on real SE/30s. The jump table above A5 is still limited to 32 KB, because calls go through `JSR offset(A5)`.

Apps that hung while their globals were large had some other cause that was never pinned down. If one hangs before `main()`, look at static constructors first (see `RELEASE_BUILD` and the `std::vector` default member gotcha).

Globals still come out of the app's memory partition, so they're worth keeping small. Turning off C++ runtime types (`-fno-rtti`, the Enable C++ Runtime Types build setting) and avoiding `<iostream>` each save around 18 KB. `Tools/analyze-68k-binary.py` reports the size without flagging it.

---

## vsnprintf Crashes on 68k

**Problem:** Using `vsnprintf` (including via `printf`-style wrappers) can crash the app immediately on 68k. `SerialDebug::log()` uses `vsnprintf` internally, so `DEBUG_LOG(...)` calls can cause instant exit with no visible error.

```cpp
// BAD - uses vsnprintf internally, crashes on 68k
DEBUG_LOG("main: start");
SerialDebug::log("value: %d", 42);
```

**Solution:** Use `SerialDebug::detail::logTagged()` which writes directly via `fputs` without any `printf`-family formatting.

```cpp
// GOOD - direct file write, no vsnprintf
SerialDebug::detail::logTagged("main: start");
```

**Why:** The Retro68 GCC runtime's `vsnprintf` implementation appears to be unreliable. The crash happens silently — no error dialog, the app simply exits. Use `logTagged()` for all debug tracing. If you need formatted values, use `snprintf` into a local buffer and pass it to `logTagged()`.

---

## dynamic_cast Requires RTTI (Use viewAs Instead)

**Problem:** Using `dynamic_cast` in ClassicUI code requires `-frtti`, which adds to global data (see above). With `-fno-rtti`, `dynamic_cast` causes a compile error.

```cpp
// BAD - requires RTTI, won't compile with -fno-rtti
auto* button = dynamic_cast<ButtonView*>(view.get());
```

**Solution:** Use the `viewAs<T>()` helper defined in `View.h`, which uses `viewTypeName()` + `static_cast` instead of RTTI.

```cpp
// GOOD - works with -fno-rtti
auto* button = viewAs<ButtonView>(view.get(), "Button");
auto* text = viewAs<TextView>(view.get(), "Text");
auto* checkbox = viewAs<CheckboxView>(view.get(), "Checkbox");
auto* textField = viewAs<TextFieldView>(view.get(), "TextField");
```

The second argument must match the string returned by the target class's `viewTypeName()` override. Every `View` subclass must implement `viewTypeName()`:

```cpp
class MyView : public View {
    const char* viewTypeName() const override { return "MyView"; }
};
```

**Why:** Every ClassicUI view subclass already overrides `viewTypeName()` to return a unique string. The `viewAs` template compares this string and performs a `static_cast`, achieving the same runtime dispatch as `dynamic_cast` without any RTTI overhead.

---

## Unused `#include <iostream>` Adds ~18KB of Global Data

**Problem:** Including `<iostream>` anywhere in your source (even if unused) pulls in libstdc++'s entire locale initialization system via `std::ios_base::Init`. On 68k, this adds ~18KB of global data, which comes out of the app's memory partition.

The Yoga layout engine's `yoga/node/Node.cpp` included `<iostream>` without using it, contributing `locale_init.o` (3,570 bytes), `globals_io.o` (2,052 bytes), plus cascading locale/wlocale/iostream instantiations — **18,556 bytes total**.

**Symptoms:**
- The binary analyzer shows much more global data than expected despite `-fno-rtti`
- Removing the include drops below-A5 dramatically (e.g. 36,268 → 17,712)

**Solution:** Audit all compiled `.cpp` files for `#include <iostream>` and remove it if unused. Grep for `cout`, `cerr`, `clog`, `cin` to check if it's actually needed.

```bash
# Find iostream includes in compiled sources
grep -rn '#include <iostream>' Apps/yoga/yoga/ Apps/ClassicUI/ path/to/YourApp/
```

**Why:** `<iostream>` declares the global `std::ios_base::Init` object, whose constructor initializes `std::cout`/`std::cerr`/`std::cin`. This pulls in the full locale facet system (ctype, numpunct, moneypunct, codecvt for both `char` and `wchar_t`), stream buffers, and filebuf — none of which are needed on Classic Mac. Even with `-Wl,-gc-sections`, the static initializer keeps the entire chain alive.

---

## Always Define `RELEASE_BUILD=1` for 68k Apps

**Problem:** Many source files (especially vendored Yoga) contain `__attribute__((constructor))` functions guarded by `#ifndef RELEASE_BUILD`. Without this define, these constructors run before `main()` and attempt file I/O (`fopen`/`fprintf`) before the Mac Toolbox is initialized, which can hang or crash the app.

**Symptoms:**
- App hangs on launch
- Binary is larger than expected (debug constructor code included)

**Solution:** Add `RELEASE_BUILD=1` to compile definitions in your CMakeLists.txt:

```cmake
target_compile_definitions(MyApp PRIVATE
    RELEASE_BUILD=1
    # ... other defines
)
```

This suppresses all `#ifndef RELEASE_BUILD` debug code, including Yoga's 12 constructor functions. It also reduces code size (e.g. 1,047KB → 630KB for Reminders2).

**Why:** `__attribute__((constructor))` functions run during C++ static initialization, before `main()` and before `InitGraf`/`InitFonts`/etc. File I/O at this stage is unreliable on 68k. The preview build already sets `RELEASE_BUILD=1` — the 68k build should too.

---

## MaxApplZone() Required for Classic Environment (Mac OS 9/X)

**Problem:** The app crashes with an OOM (out of memory) when performing heap-intensive operations (e.g. caching 14+ GraphQL entities), even though the SIZE resource allocates 4–8 MB of memory. On Classic Environment (Tiger 10.4's DR engine / Mac OS 9), the application heap zone starts at only ~19 KB and does not grow automatically when Retro68's C++ `malloc`/`new` allocates memory.

**Symptoms:**
- Crash after several heap allocations (e.g. JSON parsing + deepCopy into a cache)
- `FreeMem()` reports only a few hundred bytes free, while `MaxMem()` shows megabytes available for growth
- Adding `FreeMem()` calls (A-line traps) sometimes masks the crash by incidentally triggering heap zone growth
- The same binary works fine on real 68k hardware (System 7) where heap management differs

**Solution:** Call `MaxApplZone()` as the very first thing in `initToolbox()`, before any C++ allocations occur:

```cpp
void initToolbox() {
    // Expand the application heap to its maximum size immediately.
    // Without this, the heap starts at ~19KB and Retro68's malloc
    // doesn't trigger automatic heap growth, causing OOM crashes.
    MaxApplZone();

    InitGraf(&qd.thePort);
    InitFonts();
    // ...
}
```

**Why:** On Classic Mac OS, an application's heap zone starts small and can grow up to the partition size set by the SIZE resource. Native Mac apps call `MaxApplZone()` at startup to expand the heap immediately. Retro68's C++ runtime (`malloc`/`operator new`) does not issue the `_SetApplLimit` / `_MoreMasters` traps needed to grow the zone on demand, so it only ever sees the initial ~19 KB. `MaxApplZone()` expands the heap to its full partition size (4–8 MB) in one call.

This only affects **Classic Environment** (Mac OS 9 / Mac OS X's Classic compatibility layer). On real 68k hardware running System 7, the Memory Manager handles heap growth differently and the app works without this call.

---

## 68k Binary Layout Sensitivity (Code Changes Cause Hangs)

**Problem:** Adding code to certain translation units — even a single function or a few lines inside a lambda — can shift the binary layout of the 641KB CODE segment enough to cause the emulator to hang on launch. The hang is non-deterministic with respect to *what* code you add; it depends on *where* the linker places the generated instructions relative to other code in the segment.

**Symptoms:**
- App hangs (emulator freezes) after adding seemingly innocuous code
- Removing the new code fixes the hang
- The same amount of code added to a *different* file may work fine
- Adding code to separate `.cpp` files (different TUs) is generally safe; the problem is concentrated in large TUs like `main.cpp` that `#include` many headers

**Observed triggers (Notion2):**
- Adding 2 extra `bool` captures to the `onIdle` lambda → hang
- Adding ~25 lines of code to the `onIdle` lambda body (same captures) → hang
- Extracting the lambda body to a `__attribute__((noinline))` function in the same header → hang (the function's code still lands in the same CODE segment)
- Adding code to separate `.cpp` files (PagesReducer.cpp, Preferences.cpp) → works fine

**Solution:** When you need to trigger behavior from `onIdle` (or any code in a sensitive TU), avoid adding code to that TU. Instead, use an indirect signaling mechanism through a different TU:

```cpp
// In PagesReducer.cpp (separate TU — safe to modify):
ON(ToggleSidebar) {
  state.sidebarVisible = !state.sidebarVisible;
  // Bump cache version to trigger UI rebuild via existing onIdle check.
  // Adding rebuild code directly to the onIdle lambda causes 68k hangs.
  if (state.cache) state.cache->touch();
  NONE;
},

// In GraphQLCache.h:
void touch() { ++version_; }

// The existing onIdle lambda (UNCHANGED) already rebuilds on cache version change:
// if (currentCacheVersion != lastCacheVersion) { ctx.rebuildContent(); }
```

**Why:** The Retro68 linker places all code into a single CODE segment (641KB for Notion2). The 68k processor uses relative branch offsets and A5-relative addressing. When code is added to a TU, the linker repositions functions within the segment, which can move a critical function or jump table entry across an alignment boundary. This doesn't corrupt data — it likely causes an infinite loop in the event dispatch or a branch to a wrong offset. The effect is specific to the total binary layout, so the same change may work or fail depending on what other code exists.

**General pattern:** Keep hot-path lambdas (especially `onIdle`, `content`, `menuBar`) frozen. Route new behavior through reducers in separate `.cpp` files, using `cache->touch()` or state flags that existing onIdle code already checks.

---

---

## Views Must Not Draw Into a Disposed Window

**Problem:** Views can outlive their window (the app still holds its content
`ViewPtr`), and `setNeedsRedraw()` invalidates through the current window. On
quit, an animating view (progress bar, chasing arrows) stopped in its
destructor and invalidated the already-disposed window. That writes into freed
heap memory and the Memory Manager spins forever: the whole Mac hangs.

**Solution:** `~ClassicWindow` clears the current window before
`DisposeWindow`. Code that keeps its own `WindowPtr` must stop using it once
the window is gone.

---

## TextEdit Breaks Lines at Carriage Returns

**Problem:** Text from the network uses `\n`. TextEdit only breaks lines at
`\r`, so line feeds show as boxes and paragraphs run together.

**Solution:** Replace `\n` with `\r` before `setText` on a `TextEditorView`.

---

## Text Is Mac OS Roman; JSON Is UTF-8

**Problem:** The Toolbox draws text as Mac OS Roman, so UTF-8 from a server
shows curly quotes, dashes and accents as garbage.

**Solution:** `JSON::parse` converts strings to Mac OS Roman (characters it
has no glyph for become `?`) and `JSON::serialize` converts them back to
UTF-8, so apps only handle Mac text. Text that doesn't come through JSON needs
`JSONCodable/MacRoman.h`.

---

## Networking Blocks the App

**Problem:** `URLSession::dataTask` runs synchronously: the app can't draw or
handle events until the response arrives, so slow requests freeze it.

**Solution:** Keep requests short. For slow work (such as a reply from a
language model), have the server answer at once and poll while the work runs,
as `Samples/Chat` in Code Beige does. Change the UI one event-loop pass before
the request so it's drawn first.

---

*Add new gotchas below as they are discovered.*
