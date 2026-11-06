# Classic SDK

A C++ SDK for building Classic Macintosh (System 7-era, 68k) applications with
[Retro68](https://github.com/autc04/Retro68). It is the runtime behind
[Code Beige](https://github.com/mathieutozer/codebeige), a macOS editor for designing
Classic Mac menus, windows and views.

- **ClassicUI**: a SwiftUI-inspired declarative view framework with
  [Yoga](https://github.com/facebook/yoga) flexbox layout. It can build view trees
  from Code Beige's `CUIv` resources at runtime.
- **ComposableArchitecture**: a header-only C++ port of Point-Free's
  [The Composable Architecture](https://github.com/pointfreeco/swift-composable-architecture).
- **GraphQL, JSONCodable and Networking**: optional libraries for JSON, GraphQL
  and MacTCP networking, plus `graphql-codegen`, which turns a schema and
  `.graphql` operations into typed C++ models and query strings
  ([Tools/GraphQLCodegen](Tools/GraphQLCodegen/README.md)).
- **Native preview**: builds the same UI code with the macOS host compiler against
  an emulated Toolbox, so designs render without an emulator.

## Using the SDK in a project

Set `CLASSIC_SDK_ROOT` to a checkout of this repository and add it as a
subdirectory. `classic_sdk_add_application` turns a `.beige` document into Rez
resources and links `ClassicSDK::UI`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(MyApp LANGUAGES C CXX)
set(CLASSIC_SDK_ROOT "" CACHE PATH "Classic SDK checkout")
add_subdirectory("${CLASSIC_SDK_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/classic-sdk")
classic_sdk_add_application(MyApp
  CREATOR "MYAP" DOCUMENT MyApp.beige SOURCES main.cpp)
```

Projects that need data or networking also link `ClassicSDK::GraphQL` or
`ClassicSDK::Networking`. These are excluded from UI-only builds so that
those builds never start a network stack. Networking uses MacTCP, which Open
Transport also provides, and looks up host names with the system's resolver.

Apps built on `TCAApp` (`ClassicApp.h`) link `ClassicSDK::Threading` for
cooperative threads on the Thread Manager. `ClassicSDK::AsyncGraphQL` runs
GraphQL requests on a worker thread so the UI keeps responding; it brings in
GraphQL, Networking and Threading.

Configure with `-DCLASSIC_SDK_DEBUG_LOG=ON` to keep `SerialDebug` logging,
which writes to `Unix:serial_debug.log` in the emulator's shared folder.

`classic_sdk_add_application` also reads the document's `buildSettings`
(edited in Code Beige's Build Settings tab, or with its `set_build_settings` MCP
tool) and applies them to the app and every SDK library: `optimization`
(`{"debug": "O1", "release": "Os"}`), `cppExceptions`, `cppRuntimeTypes` and
per-configuration `debugLogging`. Unset values keep the defaults: Release at
`-Os`, exceptions and RTTI on, logging off. Editing the document reconfigures
the next build. Flags a project adds after `classic_sdk_add_application` still win.

### Packages

A document's `packages` list brings in other people's Classic code:
`{"name", "url", "revision" (a full commit hash), "recipe", "products"}`.
`classic_sdk_add_application` fetches each one into `~/.codebeige/packages`
(or `CODE_BEIGE_PACKAGE_CACHE`), builds it with `Packages/<recipe>/recipe.cmake`
from this SDK or the package's own `codebeige-package.cmake`, and links its
products. Upstream sources are never modified. `Packages/MacHTTPS` provides
`MacHTTPS::Client`, Lin van der Slikke's TLS 1.2 engine from Claude68; `Samples/SecureFetch`
in Code Beige uses it. Code Beige lists the recipes here and adds packages from the
General tab or its `add_package` MCP tool.

Code Beige's **New Project** template produces exactly this layout.

## Building for 68k

With absolute paths to the SDK, your app and the Retro68 toolchain file:

```bash
SDK=/path/to/classic-sdk
APP=/path/to/MyApp
TOOLCHAIN=/path/to/toolchain/m68k-apple-macos/cmake/retro68.toolchain.cmake
cmake -S "$APP" -B "$APP/build-68k" \
  -DCLASSIC_SDK_ROOT="$SDK" -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DCLASSIC_SDK_MULTIVERSAL=ON
cmake --build "$APP/build-68k" --parallel 4
```

`CLASSIC_SDK_MULTIVERSAL=ON` builds against the open
[Multiversal interfaces](https://github.com/autc04/multiversal) that ship with
Retro68. The SDK supplies the small amount of Toolbox glue needed to link without
Apple's original interface libraries. Leave the option off to use Apple's Universal
Interfaces instead.

Build outputs stay in your project's build directory. Nothing is installed or
copied into a shared folder. CMake compiles the SDK sources directly, so edits to
an SDK checkout are picked up on the next build. Use a fresh build directory when
you switch toolchains or between native and 68k targets.

## Native preview

Native preview uses the macOS compiler and the Multiversal headers. It needs no ROM,
system disk or emulator. Code Beige generates `preview_main.cpp` and
`Generated/ResourceData.cpp` next to the document.

```bash
CINCLUDES=/path/to/toolchain/multiversal/CIncludes
FONT=/path/to/ChicagoFLF.ttf
cmake -S "$APP" -B "$APP/build-preview" \
  -DCLASSIC_SDK_ROOT="$SDK" -DCLASSIC_SDK_NATIVE=ON \
  -DRETRO68_CINCLUDES="$CINCLUDES"
cmake --build "$APP/build-preview" --parallel 4
python3 "$SDK/Tools/check-preview.py" \
  "$APP/build-preview/libclassicpreview.dylib" "$FONT" --png "$APP/preview.png"
```

`check-preview.py` loads the preview's C API and checks rendering, input and resizing.
It can also write the first rendered frame to a PNG. The font path is passed
explicitly, so the SDK has no dependency on a Code Beige checkout. Images use an
offline runtime by default. Remote images need a networking implementation.

For an existing app, the `Preview/` CMake project takes `PREVIEW_APP_DIR`,
`RETRO68_CINCLUDES` and optional `PREVIEW_EXTRA_SOURCES`.

## Source layout

| Path | Contents |
| --- | --- |
| `Apps/ClassicUI` | Views, layout, windows, menus and the `CUIv` resource loader. |
| `Apps/ComposableArchitecture` | The C++ TCA port. |
| `Apps/GraphQL`, `Apps/JSONCodable`, `Apps/Networking` | Optional data and networking libraries. |
| `Apps/yoga` | Vendored Yoga layout engine. |
| `Runtime` | SDK-owned adapters: Multiversal compatibility and offline images. |
| `Preview`, `Tests/ToolboxShim` | Native preview engine and the emulated Toolbox API. |
| `cmake` | The shared source list and the application/preview build functions. |
| `Tools` | `classicui2rez.swift` (document → Rez), the preview checker and `GraphQLCodegen`. |

Native preview and 68k builds share `cmake/ClassicSources.cmake`. Add new
ClassicUI sources there so that both builds pick them up.

## Status

The SDK has been checked end to end on Apple Silicon. A Code Beige-generated project
built with Retro68 GCC 16.1.0 and the Multiversal interfaces, then ran in headless
BasiliskII. The native preview passed its render, input and resize checks. Intel
hosts and the optional networking/threading modules have had less testing.

Limits to know about: MacTCP networking takes IP addresses only (no DNS lookup yet) and plain
HTTP; use a proxy for HTTPS. Programs built with Retro68 link its runtime libraries, so the
licence of an app you ship depends on Retro68's runtime terms (GCC Runtime Library Exception)
and not on this SDK, which is MIT.

## License

MIT — see [LICENSE](LICENSE). Third-party components are listed in
[THIRD-PARTY.md](THIRD-PARTY.md).
