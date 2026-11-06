# Classic Emoji

The emoji in `ClassicEmoji.r` are drawn from [Noto Emoji](https://github.com/googlefonts/noto-emoji)
(commit 99701e0, `2D/png/32`), shrunk to 16x16 and mapped to Apple's 8-bit colour
table by `Tools/make-classic-emoji.swift`.

Noto Emoji's README says its fonts are under the SIL Open Font License 1.1 and
"tools and most image resources" under the Apache License 2.0; flag images are in
the public domain. Its repository's `LICENSE` file, copied here as `LICENSE`, is
the SIL Open Font License 1.1. Both licences allow redistributing the images with
this notice.

Skin tone variants are left out; the library draws the base emoji for them.

To rebuild after updating Noto Emoji:

    swift Tools/make-classic-emoji.swift <noto-emoji>/2D/png/32 Apps/Emoji/ClassicEmoji.r

To build the extension file in a project's build folder:

    cmake --build <build folder> --target ClassicEmojiExtension

That writes `Classic Emoji` (and `.bin` and AppleDouble copies). Put it in the
Extensions folder, or next to an app to try it.
