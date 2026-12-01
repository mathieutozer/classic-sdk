# Classic SDK changes

Versions follow the rules in AGENTS.md › Versions. A project pins the version it
works with in its document (`"sdk": "0.2.0"`), and builds only with an SDK that
satisfies it.

## 0.4.2 (2026-12-01)

- DatePicker's "today" is now this year on a Mac. `DateTimeRec.year` holds the
  full year (1904-2040), but the picker added 1904 to it, so a picker the
  document leaves undated opened on a year near 3930 and never marked today.
  The preview's `GetTime` stub had the same mistake, which hid it there.

## 0.4.1 (2026-11-30)

- `ClassicUI::quit()`, new in ClassicUI, asks the app to quit from its own
  code, as File > Quit would: `ClassicWindow::processEvent` returns false from
  its next pass, so the app's event loop ends and the app exits to the shell.
- `ClassicWindow::close()`, new, closes a window as its close box would: it
  fires the window's `onClose` handler and marks it `shouldClose()`. With
  `windowForView` and `ClassicWindow::lookup`, the window showing a given view
  can now close itself.

## 0.4.0 (2026-11-29)

- **TabBar**, a new ClassicUI view: classic Mac folder tabs over one panel,
  SDK-drawn in the grayscale Platinum look. Its children are `TabItem`s, each
  with a title and the content it shows when selected; clicking a tab switches
  panes and fires `setOnTabChange`. Only the selected pane is in the layout, and
  a pane that was hidden gets its native controls when it first appears.
- **DatePicker** joins the resource pipeline: a `datePicker` view in a document
  becomes the SDK-drawn calendar (added in ClassicUI with 0.3.x sources), with
  the initial date in its `year`, `month` and `day` properties (or today, when
  the document leaves them out).
- CUIv learns three type tags: `tabView` (0x0033), `tabItem` (0x0034) and
  `datePicker` (0x0035). Older SDKs still read newer documents: the new
  properties ride at the end of the properties block, which readers that don't
  know them skip.
- `windowForView(View*)`, new in ClassicUI, tells a view which window shows it
  (its root's window, or the current one).

## 0.3.1 (2026-11-10)

- Beige Link 20 caps READ responses at 4 KiB and adds CSUM: a bounded,
  streaming CRC32 of either fork. File verification can now return eight bytes
  rather than transferring the file again. Existing clients' read loops remain
  compatible. No application runtime API or companion-asset format changes.

## 0.3.0 (2026-11-06)

- Only Code Beige's names now; the Chicago ones are gone. A project names its
  document with `CODE_BEIGE_DOCUMENT`; packages are cached in
  `~/.codebeige/packages` (or `CODE_BEIGE_PACKAGE_CACHE`) and bring a
  `codebeige-package.cmake` recipe; the preview's Mac fonts come from
  `~/.codebeige/fonts`, and its apps' settings live in
  `~/Library/Application Support/Code Beige/Preview`.
- Link's CMake target is `BeigeLink`, so it builds `BeigeLink.APPL`, `.bin` and
  `.dsk`. Link itself is unchanged (still version 19).

## 0.2.3 (2026-11-06)

- Code Beige's names throughout, each old one still honoured: a project names its
  document with `CODE_BEIGE_DOCUMENT` (or `CHICAGO_DOCUMENT`); packages are cached
  in `~/.codebeige/packages` (`CODE_BEIGE_PACKAGE_CACHE`, or `CHICAGO_PACKAGE_CACHE`)
  and bring a `codebeige-package.cmake` recipe (or `chicago-package.cmake`); the
  preview's Mac fonts come from `~/.codebeige/fonts`, else `~/.chicago/fonts`.
- Beige Link 19 keeps builds in a **Beige Builds** folder beside it (a Mac's old
  Chicago Builds folder stays as it was), and its INFO says `agent=Beige Link`.

## 0.2.2 (2026-11-06)

- Documents are `.beige` now, as Code Beige makes them: Link's is
  `Link/Beige Link.beige` and the Classic Emoji extension's is
  `Classic Emoji.beige`. Nothing about building changed: `DOCUMENT` and
  `CHICAGO_DOCUMENT` take whatever file a project names, `.chicago` included.

## 0.2.1 (2026-11-06)

- Link is now **Beige Link** (version 18), and it calls the app that drives it
  Code Beige: its window, About item, startup and update messages, and errors.
  Nothing an app builds against changed. A copy already on a Mac keeps its file
  name through updates, and tidies up a "Chicago Link (old)" an earlier update
  left behind. Its INFO reply still says `agent=Chicago Link`, and builds still
  go in the Chicago Builds folder.

## 0.2.0 (2026-11-04)

The first release with a version. A project pins it with `"sdk": "0.2.0"` in its
document; the SDK stops the build when the pin asks for a version it doesn't
satisfy, and Chicago builds each project with an installed SDK that does.

Since the SDK was last bundled with Chicago:

- GraphQL: `AsyncGraphQLClient::initialize(endpoint, responseCapacity, workerStack)`
  and `initializeSyncOnly(endpoint, responseCapacity)` take the reply buffer and the
  worker thread's stack sizes (128 KB and 64 KB unless an app asks for less).
- GraphQL: generated operations work in apps without a store:
  `Operations::<Name>::send(variables, action)`, then
  `AsyncGraphQLClient::processCompletions(cache, callback)`.
- ClassicUI: container backdrops, coloured text (`TextView::color`), list row
  heights from the document, `Canvas` (a view the app draws), full-screen and
  maximized windows on small screens, SDK-drawn radio buttons.
- Preview: the app's own code runs in Chicago's live preview, with clicks and
  typing, the Mac's bitmap and TrueType fonts, and snapshot tests
  (`classic_sdk_add_snapshot_tests`).
- Chicago Link 15 to 17.
