# Testing plan for the Classic SDK and its apps

Agreed with Mathieu on 2026-11-03. Everything runs on macOS through the native
preview (the real app and SDK code compiled against the Toolbox stand-in in
`Tests/ToolboxShim`), so it is fast and needs no emulator, except layer 3.

## Where things stand

- Code Beige's Swift code has test targets (BeigeKit, ClassicRendering,
  GraphQLEditor, ViewEditor).
- The SDK has no suite: only the hand-run `Preview/test_preview.cpp`, an engine
  test over the `cp_*` C API with `countNonWhitePixels`/`countChangedPixels`.
- The apps (Notion SE in ~/code/NotionSE, Chonky in ~/code/Chonky) have none.
- The first harness was a throwaway `previewshot.swift`; `classic-snapshot`
  (below) replaces it.

## Layers

1. **SDK logic tests**: JSON parser, GraphQL cache, the C++ TCA store,
   Mac Roman conversion, view layout (frames land where expected), Link message
   encoding. Plain C++ against the Toolbox stand-in, run with `ctest`.
2. **Component snapshots**: render every ClassicUI component in each state
   (the Gallery sample is the catalogue) through the preview engine, compare
   with reference PNGs; a record mode refreshes references after a deliberate
   change. Adding a component to the Gallery gives it a test.
3. **Emulator fidelity**: render the same Gallery scenes in BasiliskII (via
   Code Beige's MCP `emulator_screenshot`) and in the preview at the same size,
   diff pixel by pixel, keep a match percentage per component. Fails if a
   score drops. Needs the emulator and the user's ROM, so it runs on demand.
   This is the measuring stick for the pixel-perfect preview work.
4. **App tests**: reducer tests (Notion SE's `reduce()`, its edit queue) with
   no Mac; scripted flows (clicks and keys through the preview, e.g. open a
   page, tick a step, switch to Calendar) compared with references. A replay
   mode in the preview's networking (`Preview/NetworkingFoundation.mm`,
   `Packages/MacHTTPS/preview/HttpClient.mm`) records Notion's and the Chonky
   server's replies once and serves them from files afterwards, so flows are
   offline and repeatable. Never record the Notion token into fixtures.

Later: on-device smoke tests through Code Beige's MCP (build, run, screenshot on
the emulator or the Chonky kit, compare).

## Order

1. Plumbing: a `classic_sdk_add_test` CMake helper, PNG compare with a
   threshold and a diff image, record mode (env var), `ctest` wiring.
2. Gallery snapshots and the emulator diff together (they share the plumbing).
3. Fidelity work measured against that diff: real NFNT bitmap fonts read from
   the user's own System file (never shipped), QuickDraw patterns/modes/regions,
   TextEdit, window frames and the menu bar.
4. SDK logic tests and app reducer tests, added alongside.
5. Network replay and scripted app flows.

## Status

- [x] 1. Plumbing (2026-11-03)
  - `Tests/Snapshot/SnapshotRunner.cpp` builds `classic-snapshot`: `run`
    plays a scene (size, wait, settle, click, down/drag/up, key, type,
    resize, snapshot) against a preview dylib; `compare` reports a match
    percentage, with `--rect`, `--at`, `--search` to line an area up with an
    emulator screenshot, and `--diff`.
  - `classic_sdk_add_snapshot_tests(<preview> SCENES ...)` in
    `cmake/ClassicApplications.cmake` (a macro, so enable_testing() lands in
    the caller). References go in `<app>/Tests/References/<scene>/NAME.png`;
    `CLASSIC_SNAPSHOT_RECORD=1 ctest` rewrites them; a missing one is recorded
    and fails. Failures write `.actual.png` and `.diff.png` under the build's
    `Snapshots/`.
  - Virtual clock: `cp_set_ticks` (engine) → `ClassicPreviewSetTicks`
    (ToolboxStubs `TickCount`). The runner steps it one tick per idle turn,
    so animations are identical every run (verified 3/3 on Gallery).
  - Font: `CLASSIC_SDK_PREVIEW_FONT` cache var, defaulting to Code Beige's
    `Package/BeigeKit/Sources/ClassicRendering/Resources/ChicagoFLF.ttf`.
- [x] 2. Gallery snapshots + emulator diff (2026-11-03)
  - `Samples/Gallery/Tests/gallery.scene` (initial, checkbox-off, typed)
    passes under ctest.
  - The test emulator (Code Beige's `scripts/emulator-scene.py`): a second,
    windowless BasiliskII in `~/.codebeige/test-machine` at 1024×768, booting
    from an APFS clone (`cp -c`) of a golden clone of the system disk (booted
    once and shut down cleanly, so no improper-shutdown alert). It keeps
    running between runs (a warm run is ~25s); `--fresh` reboots, `--stop`
    shuts down. It plays the same scene files (window content centred by
    ClassicWindow's formula, or `origin X Y`), launches the app by keyboard
    from its own "Unix" shared folder, and scores each snapshot against the
    preview's reference with `classic-snapshot compare`.
  - Scores may only go up: `Tests/References/<scene>/fidelity.json` holds
    the baseline; a drop of more than 0.05 points fails; `--update-baseline`
    keeps new scores. `ignore X Y W H` in a scene leaves out areas that
    animate on their own on the Mac (both runners honour it).
  - One command: `scripts/fidelity.sh` (builds Gallery both ways, runs the
    preview tests, then the emulator scene). Outputs go to
    `Samples/Gallery/build-beige-preview/Fidelity/gallery/`.
  - Baseline: **initial 87.53%, checkbox-off 87.49%, typed 87.43%**.
    The earlier 84% was at 480×270, where ClassicWindow clamps the window
    to 448×202, so the layouts differed.
  - Gaps, from the diffs: every text run (TTF Chicago vs the Mac's bitmap
    Chicago and Geneva); radio buttons, popup menu and text field missing in
    the preview; list rows (the Mac's ColumnListView shows sample rows, the
    preview's is empty); scroll bars and the grow box; typing (TextEdit is a
    stub: TENew returns null).
  - Later: per-component scores from the preview's view frames.
- [ ] 3. Fidelity work (in progress)
  - Radio buttons drawn by the SDK (Platinum pixels taken from the Mac, the
    System 7 B&W one on 1-bit screens): same code on the Mac and preview.
  - Previews whose root view has no window get one (popup menu and text
    field draw); ovals; text clipped; Gallery's preview runs its main.cpp.
  - The Mac's fonts: Code Beige's `scripts/extract-mac-fonts.py` reads the HFS
    system disk (Apple partition map, catalog and extents-overflow B-trees)
    and the ROM's resource list, and writes every FOND/NFNT/FONT and the
    TrueType fonts that fit to `~/.codebeige/fonts/Mac Fonts.rsrc` (never
    shipped). Fonts-folder suitcases win over the System file, the ROM is
    last. `Tests/ToolboxShim/MacFonts.cpp` draws QuickDraw text from those
    bitmap strikes (offset/width tables, bold smear, underline) and measures
    with them; `cp_set_mac_fonts`, `classic-snapshot --mac-fonts`, and
    `CLASSIC_SDK_PREVIEW_MAC_FONTS` (defaults to that file) turn it on.
  - TrueType: this Mac's system font is **Charcoal** (the Appearance
    extension), TrueType only. With Mathieu's go-ahead the native preview
    fetches a pinned FreeType (VER-2-13-3, TrueType only, no zlib/png;
    `CLASSIC_SDK_PREVIEW_TRUETYPE`) and MacFonts renders a family's sfnt at
    sizes with no bitmap: v35 (classic) hinting, monochrome, Mac Roman cmap.
    Pixel-identical to the emulator's Charcoal. The extractor writes the
    system font's name as a `sysf` resource (Charcoal when the Appearance
    Extension is installed and Charcoal exists; `--system-font` overrides).
  - Style widths come from each FOND: flag bit 13 means the classic whole
    pixels (bold +1, extend +1, condense -1), else the style-property table
    in 4.12 fractions of the size (Charcoal: 0; Times/Helvetica bold: 1/12).
  - Code Beige's preview pane calls `cp_set_mac_fonts` with
    `~/.codebeige/fonts/Mac Fonts.rsrc` when it exists.
  - Scores: 87.5% → 89.9% (controls, window) → 92.5% (bitmap fonts) →
    98.7% (TrueType, style widths).
  - Interactivity (Mathieu: buttons didn't register, no typing):
    - Clicks run on a cooperative thread of their own (the session's
      dispatchClick), as a Mac's event loop runs them, and the stand-in's
      Button()/StillDown() report the host's real mouse button, StillDown
      yielding: tracking loops work (buttons show pressed until released,
      TextEdit drag-selects, scroll bars track). YieldToAnyThread now
      parks a thread whose session ended while it waited.
    - Drawing outside a frame (no buffer attached) marks the screen
      changed (QDRaster::noteOffscreenDrawing); the session redraws.
    - TextEdit in the stand-in (Tests/ToolboxShim/TextEditStandIn.cpp):
      TERec with lineStarts, TE's word wrap, drawing a pixel in from
      destRect (as the Mac does), caret and blink (the views' idleTick,
      called from the session's idle like ClassicWindow's null events),
      inverted selection (this Mac's highlight is black and white),
      keys, clicks with drag and double-click, cut/copy/paste through
      TE's scrap and the desk scrap, scrolling, auto-view.
    - The session's keys go through ClassicWindow's chain (BlockEditor
      included; Return/Escape press the default/Cancel button); text
      views get windowActivated when the session sees their window.
    - Code Beige's preview view maps macOS keys to the Mac's: Delete is
      backspace (8), fn-Delete 0x7F, arrows 0x1C-0x1F, Home/End/Page
      keys, Mac OS Roman for the rest.
    - Gallery's scene presses a button and types into the text field;
      every screen scores 99.1-99.4% against the Mac. Fidelity drops of
      up to 0.25 points are allowed (caret blink, pointer on the Mac).
  - Star Wars redesign (2026-11-03): built from Classic.pen's design with a
    container backdrop/background (children erase to it) and TextView::color;
    fidelity of the redesigned app vs its preview: 99.9% (after a click).
    Found on the way: classicui2rez and Code Beige's CUIvEncoder dropped a
    list's rowHeight (fixed: it rides in the spacing slot); the GraphQL
    codegen treated a connection's scalar totalCount as a cache-key list and
    declared [String] as vector<optional<string>> (both fixed, in Code Beige
    and Tools/GraphQLCodegen). Pending: re-baseline Gallery once Code Beige is
    rebuilt (its 68k list now gets the document's 20 px rows; the preview's
    ResourceData.cpp comes from Code Beige's own encoder). The 68k
    ColumnListView's first paint is offset 1 px right and down until its
    first redraw (seen in Star Wars on the emulator).
  - Still to do: move TextEditor's and ListView's scroll bars onto
    PlatinumScrollBar (the native one ignores SetControlValue under the
    Appearance extension, per PlatinumScrollBar.h; also give it the
    Appearance inactive look: Gray1 track, Gray7 arrows, no boxes, when it
    has nothing to scroll); TextEditor's preview-only text fallback
    (now unused: TENew works) can go; the grow box; the text field's grey placeholder;
    a popup menu edge.
- [ ] 4. Logic and reducer tests
- [ ] 5. Replay and app flows
