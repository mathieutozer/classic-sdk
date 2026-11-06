#!/usr/bin/env python3
"""Exercise the same dynamically loaded preview API Code Beige uses, without opening a UI."""
import argparse
import ctypes as c
import os
import pathlib
import struct
import zlib


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=pathlib.Path)
    parser.add_argument("font", type=pathlib.Path)
    parser.add_argument("--png", type=pathlib.Path)
    args = parser.parse_args()
    if not args.font.is_file():
        parser.error("font must be an existing font file")
    library_path = args.library.resolve()
    font_path = args.font.resolve()
    png_path = args.png.resolve() if args.png else None
    # Legacy runtime diagnostics write relative files during library initialization.
    # Keep these in the application's build directory, not the caller's checkout.
    os.chdir(library_path.parent)
    library = c.CDLL(str(library_path))
    signatures = {
        "cp_create": ([c.c_int, c.c_int, c.c_char_p], c.c_void_p),
        "cp_destroy": ([c.c_void_p], None),
        "cp_render": ([c.c_void_p], c.c_void_p),
        "cp_get_width": ([c.c_void_p], c.c_int),
        "cp_get_height": ([c.c_void_p], c.c_int),
        "cp_resize": ([c.c_void_p, c.c_int, c.c_int], None),
        "cp_mouse_down": ([c.c_void_p, c.c_int, c.c_int], None),
        "cp_mouse_up": ([c.c_void_p, c.c_int, c.c_int], None),
        "cp_key_down": ([c.c_void_p, c.c_int, c.c_int], None),
    }
    for name, (arguments, result) in signatures.items():
        fn = getattr(library, name)
        fn.argtypes, fn.restype = arguments, result
    session = library.cp_create(400, 300, str(font_path).encode())
    if not session:
        raise RuntimeError("Preview session could not be created")
    try:
        def render(width, height):
            if library.cp_get_width(session) != width or library.cp_get_height(session) != height:
                raise RuntimeError("Preview dimensions did not match")
            pointer = library.cp_render(session)
            if not pointer:
                raise RuntimeError("Preview did not return a framebuffer")
            pixels = c.string_at(pointer, width * height * 4)
            colored = sum(pixels[i:i + 3] != b"\xff\xff\xff" for i in range(0, len(pixels), 4))
            if colored < 100:
                raise RuntimeError("Preview rendered no meaningful content")
            return pixels
        pixels = render(400, 300)
        if png_path:
            def chunk(kind, data):
                return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
            rows = b"".join(b"\0" + pixels[y * 1600:(y + 1) * 1600] for y in range(300))
            png_path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 400, 300, 8, 6, 0, 0, 0))
                                 + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
        library.cp_mouse_down(session, 20, 20)
        library.cp_mouse_up(session, 20, 20)
        library.cp_key_down(session, ord("a"), 0)
        library.cp_resize(session, 500, 350)
        render(500, 350)
        print("PASS: preview loads, renders content, accepts input, and resizes")
    finally:
        library.cp_destroy(session)


if __name__ == "__main__":
    main()
