# Third-Party Notices

The Classic SDK is MIT licensed (see [LICENSE](LICENSE)). It bundles and builds on
the following third-party work.

## Yoga

`Apps/yoga/` is Meta's [Yoga](https://github.com/facebook/yoga) flexbox layout
engine, vendored and configured for the 68k toolchain. Yoga is **MIT licensed**; its
license is preserved at `Apps/yoga/LICENSE`.

`Apps/yoga/LICENSE-examples` covers Yoga's example code.

## Noto Emoji

`Apps/Emoji/` uses glyphs from Google's [Noto Emoji](https://github.com/googlefonts/noto-emoji),
under the **SIL Open Font License 1.1**. Its license and notice are in `Apps/Emoji/LICENSE` and
`Apps/Emoji/NOTICE.md`.

## The Composable Architecture (C++ port)

`Apps/ComposableArchitecture/` is a C++ port of Point-Free's
[The Composable Architecture](https://github.com/pointfreeco/swift-composable-architecture),
itself inspired by the [Elm Architecture](https://guide.elm-lang.org/architecture/).
The port is an independent reimplementation in C++; the name and the architecture
are credited to Point-Free (Brandon Williams & Stephen Celis).

## Toolchain and interfaces (not bundled)

Builds use [Retro68](https://github.com/autc04/Retro68) and, with
`CLASSIC_SDK_MULTIVERSAL=ON`, its open
[Multiversal interfaces](https://github.com/autc04/multiversal). Neither is
included in this repository. The headers under `Runtime/MultiversalHeaders/` are
thin forwarding shims written for this SDK.

Apple's ROMs, System software and original interface libraries are not
distributed here.
