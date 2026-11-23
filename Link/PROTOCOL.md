# Beige Link protocol

Beige Link listens on TCP port 6800 and serves one connection at a time.
Every message, in both directions, is:

| Bytes | Field |
|---|---|
| 4 | Type, four ASCII characters |
| 4 | Payload length, big-endian |
| n | Payload |

Integers are big-endian. Text is Mac OS Roman. Names are a length byte
followed by up to 31 characters.

Code Beige sends one request at a time and waits for its reply. The exceptions
are `DATA`, `RSRC` and `MOUS`, which get no reply. While it waits, Beige Link may
also send `LOGL`, `FRAM` and `EXIT`, which aren't replies.

## Requests

| Type | Payload | Reply |
|---|---|---|
| `HELO` | u16 protocol version (1) | `INFO`: `key=value` lines: `agent`, `version`, `build` (its compile date), `system` (9.2.2), `machine`, `machineType`, `arch` (68k or PPC), `classic` (1 in Mac OS X's Classic), `ram`, `name`, `screen` (WxHxDepth), `folder` |
| `PROC` | — | `PROC`: one line per process: name, creator, type, partition size and `front`, separated by tabs |
| `FILE` | type, creator, u16 Finder flags, u32 data fork length, u32 resource fork length, name, optional u8 destination (version 9: 0 Beige Builds, 1 Extensions, 2 Control Panels; version 12: 3, followed by a folder's full path, where an item of the same name is never replaced) | `OKAY`, or `FAIL` with a reason, such as the old copy still being open |
| `DATA` | Next piece of the data fork | none |
| `RSRC` | Next piece of the resource fork | none |
| `DONE` | — | `OKAY` once the file is complete on disk, or `FAIL` |
| `LNCH` | name | `OKAY` or `FAIL` |
| `QUIT` | creator | `OKAY` with `quit` or `not running`, or `FAIL` after 20 seconds. The app is brought to the front first, since apps that can't run in the background get no events behind others |
| `LOGS` | u8 on | `OKAY`; then `LOGL` messages while on |
| `SHOT` | optional u8 black and white | `SCRN`: a whole frame, laid out like `FRAM` |
| `WTCH` | u8 on, u16 interval in ticks, optional u8 black and white | `OKAY`; then `FRAM` messages while on |
| `CLIK` | i16 x, i16 y, u8 clicks (0 only moves the pointer), u16 modifiers | `OKAY` once the clicks have been posted |
| `KEYS` | u16 modifiers, then the characters | `OKAY` once the keys have been posted |
| `MOUS` | i16 x, i16 y, u8 button down, u16 modifiers | none (version 8 and later) |
| `PSTE` | text, Mac Roman with return line endings (version 11) | `OKAY` once it's the Mac's clipboard, so ⌘V pastes it, or `FAIL` |
| `COPY` | — (version 11) | `CLIP`: the text on the Mac's clipboard, empty when there's none |
| `LIST` | a folder's full path, or nothing for the disks (version 12) | `LIST`: one line per item, tab-separated: kind (`V` disk, `D` folder, `F` file), name, type, creator, size (a file's data fork, a folder's item count, a disk's free bytes), resource fork size (a disk's capacity), modified (seconds since 1904, local time), Finder flags in hex, attributes (`locked`; for disks `startup`) |
| `MKDR` | the new folder's full path (version 12) | `OKAY` or `FAIL` |
| `RNAM` | u16 length and an item's full path, then its new name (version 12) | `OKAY` or `FAIL` |
| `MOVE` | u16 length and an item's full path, then the full path of a folder on the same disk (version 12) | `OKAY` or `FAIL` |
| `DUPL` | u16 length and an item's full path, then the full path of a folder on any disk (version 12) | `OKAY` once the copy (both forks and Finder info; folders with everything in them) is made, or `FAIL` if something there has its name |
| `TRSH` | an item's full path (version 12) | `OKAY` with its name in its disk's Trash (numbered if the Trash had that name already), or `FAIL` |
| `READ` | u8 fork (0 data, 1 resource), u32 offset, u32 count, then a file's full path (version 12) | `BYTE`: u32 the fork's length, then up to 32 KB from the offset (version 20 caps responses at 4 KiB) |
| `CSUM` | u8 fork (0 data, 1 resource), then a full file path (version 20) | `CSUM`: u32 fork length, u32 CRC32 (zlib/IEEE). Streams through a 1 KiB buffer; files up to 16 MiB |
| `RSTR` | — (version 9) | `OKAY`; then Beige Link asks the Finder to restart the Mac, which asks each app to quit first |
| `STRT` | u8 on (version 10) | `OKAY` once an alias to Beige Link is in the Startup Items folder (or gone, with 0), so it opens whenever the Mac starts; `FAIL` with a reason. `INFO` reports `startsAtBoot` |
| `UPDT` | name of a new Beige Link in Beige Builds | `OKAY`, then Beige Link replaces itself with it and quits about three seconds later; reconnect after a few seconds. If the new copy's process has gone by then (version 7 and later), the old copy puts itself back and carries on, so reconnecting finds the old version. `FAIL` keeps the running copy |

Files go in the Beige Builds folder beside Beige Link, or with a destination in the System Folder's Extensions or Control Panels folder, for projects that build those. `FILE` deletes
any older copy first. `LNCH` also clears that folder's `serial_debug.log`,
which `DEBUG_LOG` in a Classic SDK app writes beside the app.

Full paths are Mac OS's own, colon-separated from the disk's name:
`Macintosh HD:System Folder:Extensions`, at most 255 characters. Nothing
deletes: `TRSH` is as far as an item goes. The System Folder, Beige Link
and its Beige Builds folder can't be renamed, moved or put in the Trash.

`QUIT` sends the app a Quit Apple event. Apps built with a Classic SDK that
handles Apple events (anything with Beige Link support) take it. Older
builds have to be quit on the Mac.

`MOUS` is the mouse as it moves, for dragging and for menus: Code Beige sends
one when the button goes down, as the pointer moves, and when it comes up.
Beige Link applies each the moment it arrives, at interrupt time, since
an app tracking a press (a menu, a drag) doesn't yield until the button
comes up. While the button is down Code Beige repeats the last `MOUS` every
second; after five seconds without one, Beige Link lets the button go.

While another app keeps the Mac from yielding, Beige Link sends `FRAM`s
and answers `SHOT` at interrupt time, so the open menu or the drag shows.

Modifiers use the Event Manager's bits: command 0x0100, shift 0x0200,
option 0x0800, control 0x1000.

## Unsolicited messages

| Type | Payload |
|---|---|
| `LOGL` | New text from the app's `serial_debug.log` |
| `EXIT` | — (the last app launched has quit or crashed) |
| `FRAM` | A screen update, below |

## Frames

Black and white (version 5 and later) sends depth 1 whatever the screen's
depth: each pixel's brightness against a 4×4 ordered dither, so greys and
colours still read, in an eighth of the bytes of 8-bit colour. The Mac's
own screen is untouched.

| Field | |
|---|---|
| u16 width, u16 height, u16 depth | The main screen: depth 1, 2, 4, 8, 16 or 32 |
| u16 flags | 1: whole frame (start over). 2: a colour table follows. 4: rows are planar RGB |
| colours (flag 2) | u16 count, then count × (u8 red, green, blue) |
| u16 band count | |
| bands | u16 top row, u16 row count, then for each row: u16 length and a PackBits-compressed row |

A row is `(width × depth + 7) / 8` bytes. The exception is depth 32, where a
row is `width × 3` bytes: a plane of red, then green, then blue. That way,
areas of flat colour pack into runs.

After a `WTCH`, the first frame is whole. Later frames carry only the bands
of rows that changed, and Beige Link sends none while nothing changes. It
also holds back frames and logs while it still has more than 16 KB to send,
so a slow Mac sends fewer frames rather than falling behind.
