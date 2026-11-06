/*
 * MacRoman - Mac OS Roman, the text encoding of Classic Mac OS
 *
 * JSON is UTF-8, but the Toolbox draws, edits and sorts text as Mac OS Roman.
 * The JSON parser converts strings to Mac OS Roman and the serializer converts
 * them back, so apps only ever handle the text the Mac can show.
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace JSON {
namespace MacRoman {

// Unicode code points of the Mac OS Roman bytes 0x80-0xFF.
inline constexpr uint16_t kHighHalf[128] = {
    0x00C4, 0x00C5, 0x00C7, 0x00C9, 0x00D1, 0x00D6, 0x00DC, 0x00E1,  // 80
    0x00E0, 0x00E2, 0x00E4, 0x00E3, 0x00E5, 0x00E7, 0x00E9, 0x00E8,  // 88
    0x00EA, 0x00EB, 0x00ED, 0x00EC, 0x00EE, 0x00EF, 0x00F1, 0x00F3,  // 90
    0x00F2, 0x00F4, 0x00F6, 0x00F5, 0x00FA, 0x00F9, 0x00FB, 0x00FC,  // 98
    0x2020, 0x00B0, 0x00A2, 0x00A3, 0x00A7, 0x2022, 0x00B6, 0x00DF,  // A0
    0x00AE, 0x00A9, 0x2122, 0x00B4, 0x00A8, 0x2260, 0x00C6, 0x00D8,  // A8
    0x221E, 0x00B1, 0x2264, 0x2265, 0x00A5, 0x00B5, 0x2202, 0x2211,  // B0
    0x220F, 0x03C0, 0x222B, 0x00AA, 0x00BA, 0x03A9, 0x00E6, 0x00F8,  // B8
    0x00BF, 0x00A1, 0x00AC, 0x221A, 0x0192, 0x2248, 0x2206, 0x00AB,  // C0
    0x00BB, 0x2026, 0x00A0, 0x00C0, 0x00C3, 0x00D5, 0x0152, 0x0153,  // C8
    0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0x00F7, 0x25CA,  // D0
    0x00FF, 0x0178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,  // D8
    0x2021, 0x00B7, 0x201A, 0x201E, 0x2030, 0x00C2, 0x00CA, 0x00C1,  // E0
    0x00CB, 0x00C8, 0x00CD, 0x00CE, 0x00CF, 0x00CC, 0x00D3, 0x00D4,  // E8
    0xF8FF, 0x00D2, 0x00DA, 0x00DB, 0x00D9, 0x0131, 0x02C6, 0x02DC,  // F0
    0x00AF, 0x02D8, 0x02D9, 0x02DA, 0x00B8, 0x02DD, 0x02DB, 0x02C7,  // F8
};

// The Mac OS Roman byte for a code point, or '?' when it has none.
inline unsigned char fromCodePoint(uint32_t codePoint) {
    if (codePoint < 0x80) return static_cast<unsigned char>(codePoint);
    for (int i = 0; i < 128; i++) {
        if (kHighHalf[i] == codePoint) return static_cast<unsigned char>(0x80 + i);
    }
    return '?';
}

inline uint32_t toCodePoint(unsigned char byte) {
    return byte < 0x80 ? byte : kHighHalf[byte - 0x80];
}

// Decodes one UTF-8 sequence starting at `bytes`, which holds `length` bytes.
// Returns the number of bytes used, or 0 if they aren't valid UTF-8.
inline size_t decodeUTF8(const unsigned char* bytes, size_t length, uint32_t& codePoint) {
    unsigned char lead = bytes[0];
    size_t count = lead < 0x80 ? 1 : (lead >> 5) == 0x06 ? 2 : (lead >> 4) == 0x0E ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
    if (count == 0 || count > length) return 0;
    codePoint = count == 1 ? lead : lead & (0x7F >> count);
    for (size_t i = 1; i < count; i++) {
        if ((bytes[i] & 0xC0) != 0x80) return 0;
        codePoint = (codePoint << 6) | (bytes[i] & 0x3F);
    }
    return count;
}

// Writes the UTF-8 for a code point to `out` (room for 4 bytes); returns its length.
inline size_t encodeUTF8(uint32_t codePoint, char* out) {
    if (codePoint < 0x80) {
        out[0] = static_cast<char>(codePoint);
        return 1;
    }
    if (codePoint < 0x800) {
        out[0] = static_cast<char>(0xC0 | (codePoint >> 6));
        out[1] = static_cast<char>(0x80 | (codePoint & 0x3F));
        return 2;
    }
    if (codePoint < 0x10000) {
        out[0] = static_cast<char>(0xE0 | (codePoint >> 12));
        out[1] = static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (codePoint & 0x3F));
        return 3;
    }
    out[0] = static_cast<char>(0xF0 | (codePoint >> 18));
    out[1] = static_cast<char>(0x80 | ((codePoint >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((codePoint >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (codePoint & 0x3F));
    return 4;
}

// A Mac OS Roman string, such as text typed in TextEdit, as UTF-8.
inline std::string toUTF8(const std::string& macRoman) {
    std::string out;
    out.reserve(macRoman.size());
    char bytes[4];
    for (unsigned char c : macRoman) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else {
            out.append(bytes, encodeUTF8(toCodePoint(c), bytes));
        }
    }
    return out;
}

} // namespace MacRoman

} // namespace JSON
