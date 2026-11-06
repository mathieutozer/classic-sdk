# Classic SDK

C++ runtime for Classic Macintosh (68k) applications built with the Retro68 toolchain
and run in BasiliskII. It is the runtime target for the
[Code Beige](https://github.com/mathieutozer/codebeige) visual resource editor.

Use the root CMake targets and the project workflow in README.md. Native preview
and 68k builds must share `cmake/ClassicSources.cmake`. Keep build output in each
consuming project's build directory, never in this checkout. Local SDK checkouts are
developer-owned and must never be rewritten by an automatic managed-SDK update.

## Project structure

- `Apps/ClassicUI/` - SwiftUI-inspired declarative UI framework (C++) with Yoga flexbox layout
- `Apps/ComposableArchitecture/` - C++ port of TCA for Classic Mac
- `Apps/GraphQL/`, `Apps/JSONCodable/`, `Apps/Networking/` - optional data and MacTCP networking libraries
- `Apps/yoga/` - Facebook Yoga flexbox layout engine (C++)
- `Runtime/` - Multiversal compatibility glue and the offline image runtime
- `Preview/`, `Tests/ToolboxShim/` - native macOS preview and the emulated Toolbox
- `Tools/classicui2rez.swift` - converts Code Beige documents to Rez source (CUIw/CUIv/MBAR/MENU resources, and icon families with their BNDL)
- `Tools/set-bundle-bit.py` - sets the Finder's hasBundle flag on built apps that have a BNDL
- `Tools/GraphQLCodegen/` - Swift CLI generating C++ models and query strings from GraphQL

## Resource pipeline

1. A `.beige` JSON document is designed in Code Beige
2. `classicui2rez.swift` converts it to `.r` Rez source at CMake build time
3. Rez compiles it into the resource fork
4. The C++ `ResourceView` module loads CUIv resources and builds ClassicUI view trees at runtime

## Versions

`VERSION` holds the SDK's version, and `CHANGELOG.md` says what each one changed. A
project pins the version it works with in its document (`"sdk": "0.2.0"`), and
`cmake/ClassicVersion.cmake` stops the build when this SDK doesn't satisfy the pin.

- While the SDK is 0.x, bump the minor version for any change an app could notice
  (an API or a behaviour), and the patch version for anything compatible. From 1.0,
  bump the major version for an incompatible change.
- Each release gets a CHANGELOG.md section and a tag `vX.Y.Z`.
- After a bump, re-pin Code Beige's Samples to the new version (and fix them).

## Troubleshooting builds

**Missing header:** check `target_include_directories` and that the dependency
directory exists under `Apps/`.

**Stale CMake cache:** delete the build directory and reconfigure. Use separate
build directories for native preview and 68k builds.

## Gotchas

The full list, with causes and fixes, is in [GOTCHAS.md](GOTCHAS.md). Read it before
changing startup code, globals or a large translation unit.

### std::vector with Brace Initialization in Struct Default Members

Using `std::vector` with brace initialization as a default member initializer causes the app to hang on launch. Initialize vectors explicitly in code instead.

```cpp
// BAD - causes hang on startup
struct AppState {
    std::vector<ComponentId> expandedIds = { ComponentId::Controls };
};

// GOOD - initialize explicitly
struct AppState {
    std::vector<ComponentId> expandedIds;
};
// Then in main(): state.expandedIds.push_back(ComponentId::Controls);
```

### Don't Link OpenTransport Unless Actively Used

Linking `OpenTransport`, `OpenTransportExtn`, `OpenTptInet`, or `ToolLibs.far` causes apps to hang on launch even if no networking code is called. The libraries have static initialization that hangs the 68k cooperative scheduler. Only link them in apps that actually use `Networking.cpp`.

### Avoid Heavy C++ Template Machinery

Classes with many `std::map<std::string, std::function<...>>` members generate too much code for 68k and hang during static initialization. Instead of generic template-based binding systems, wire views to state manually using simple helper functions:

```cpp
// BAD - too much template bloat for 68k
ResourceBindingContext<AppState, AppAction> ctx(store);  // 7 std::maps of std::functions
ctx.bindText("id", selector);
ctx.wire(root);

// GOOD - lightweight manual wiring (FindView avoids RTTI; see GOTCHAS.md)
if (auto* btn = FindView<ButtonView>(root, "increment", "Button")) {
    btn->setAction([&store]() { store.send(Increment{}); });
}
```
