/*
 * JSONParser - 68k-Safe JSON Parser
 *
 * Key optimizations:
 * - Recursion depth limit (configurable, default 64)
 * - Minimal stack allocation per recursion level
 * - Heap-allocated Value nodes to reduce stack pressure
 * - Iterative string parsing
 */

#include "JSONParser.h"
#include "MacRoman.h"
#include <cstdlib>
#include <cstring>
#include <cmath>

// On Classic Environment (Tiger's DR engine), tight loops without A-line traps
// can cause crashes. FreeMem() is a cheap A-line trap that forces a transition
// between emulated 68k and native PPC code, keeping the DR engine stable.
#if !defined(SERIALDEBUG_DISABLE) || defined(__m68k__) || defined(__MC68K__)
#include <Memory.h>
#define JSON_DR_TRAP() (void)FreeMem()
#else
#define JSON_DR_TRAP() ((void)0)
#endif

namespace JSON {

// Maximum nesting depth - prevents stack overflow on 68k
// 64 levels * ~40 bytes per level = ~2.5KB max stack for recursion
#ifndef JSON_MAX_DEPTH
#define JSON_MAX_DEPTH 64
#endif

// Parser state - kept minimal to reduce stack usage
struct Parser {
    const char* data;
    size_t length;
    size_t pos;
    int depth;  // Current nesting depth

    Parser(const char* d, size_t len) : data(d), length(len), pos(0), depth(0) {}

    char peek() const {
        if (pos >= length) return '\0';
        return data[pos];
    }

    char advance() {
        if (pos >= length) return '\0';
        return data[pos++];
    }

    bool atEnd() const {
        return pos >= length;
    }

    void skipWhitespace() {
        while (pos < length) {
            char c = data[pos];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                pos++;
            } else {
                break;
            }
        }
    }

    bool match(const char* str) {
        size_t len = std::strlen(str);
        if (pos + len > length) return false;
        if (std::memcmp(data + pos, str, len) == 0) {
            pos += len;
            return true;
        }
        return false;
    }

    ParseResult error(const char* msg) {
        return ParseResult::failure(pos, msg);
    }

    // Check and increment depth - returns false if too deep
    bool enterNesting() {
        if (depth >= JSON_MAX_DEPTH) {
            return false;
        }
        depth++;
        return true;
    }

    void exitNesting() {
        depth--;
    }

    // Parse methods - return heap-allocated Value* for containers
    ParseResult parseValue();
    ParseResult parseNull();
    ParseResult parseBool();
    ParseResult parseNumber();
    ParseResult parseString();
    ParseResult parseArray();
    ParseResult parseObject();

    // String helpers
    bool parseHexDigit(char c, int& out);
    bool parseUnicodeEscape(char* out, size_t& outLen, size_t maxLen);
    Value stringWithUTF8(const char* macRoman, size_t length, size_t start, size_t end);
};

bool Parser::parseHexDigit(char c, int& out) {
    if (c >= '0' && c <= '9') {
        out = c - '0';
        return true;
    }
    if (c >= 'a' && c <= 'f') {
        out = 10 + (c - 'a');
        return true;
    }
    if (c >= 'A' && c <= 'F') {
        out = 10 + (c - 'A');
        return true;
    }
    return false;
}

// The Mac OS Roman string plus the UTF-8 of the JSON text from `start` to
// `end` (between the quotes), with escapes decoded.
Value Parser::stringWithUTF8(const char* macRoman, size_t macRomanLength, size_t start, size_t end) {
    std::string utf8;
    utf8.reserve(end - start);
    char encoded[4];
    size_t i = start;
    while (i < end) {
        unsigned char c = static_cast<unsigned char>(data[i]);
        if (c != '\\') {
            uint32_t codePoint = 0;
            size_t used = c < 0x80 ? 0 : MacRoman::decodeUTF8(reinterpret_cast<const unsigned char*>(data + i), end - i, codePoint);
            if (c >= 0x80 && used == 0) {
                // Not UTF-8: a Mac OS Roman byte.
                utf8.append(encoded, MacRoman::encodeUTF8(MacRoman::toCodePoint(c), encoded));
                i++;
            } else {
                size_t n = used ? used : 1;
                utf8.append(data + i, n);
                i += n;
            }
            continue;
        }
        char escaped = i + 1 < end ? data[i + 1] : '\\';
        i += 2;
        switch (escaped) {
            case 'b': utf8 += '\b'; break;
            case 'f': utf8 += '\f'; break;
            case 'n': utf8 += '\n'; break;
            case 'r': utf8 += '\r'; break;
            case 't': utf8 += '\t'; break;
            case 'u': {
                auto hex = [&](size_t at) -> uint32_t {
                    uint32_t value = 0;
                    for (size_t k = at; k < at + 4 && k < end; k++) {
                        int digit = 0;
                        if (!parseHexDigit(data[k], digit)) return 0u;
                        value = (value << 4) | static_cast<uint32_t>(digit);
                    }
                    return value;
                };
                uint32_t codePoint = hex(i);
                i += 4;
                if (codePoint >= 0xD800 && codePoint <= 0xDBFF && i + 6 <= end && data[i] == '\\' && data[i + 1] == 'u') {
                    uint32_t low = hex(i + 2);
                    codePoint = ((codePoint - 0xD800) << 10) + (low - 0xDC00) + 0x10000;
                    i += 6;
                }
                utf8.append(encoded, MacRoman::encodeUTF8(codePoint, encoded));
                break;
            }
            default: utf8 += escaped; break;
        }
    }
    return Value::string(macRoman, macRomanLength, utf8.data(), utf8.size());
}

bool Parser::parseUnicodeEscape(char* out, size_t& outLen, size_t maxLen) {
    if (pos + 4 > length) return false;
    if (outLen + 1 >= maxLen) return false;

    int codepoint = 0;
    for (int i = 0; i < 4; i++) {
        int digit;
        if (!parseHexDigit(data[pos], digit)) return false;
        codepoint = (codepoint << 4) | digit;
        pos++;
    }

    // Check for surrogate pair (high surrogate: D800-DBFF)
    if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
        if (pos + 6 > length) return false;
        if (data[pos] != '\\' || data[pos + 1] != 'u') return false;
        pos += 2;

        int lowSurrogate = 0;
        for (int i = 0; i < 4; i++) {
            int digit;
            if (!parseHexDigit(data[pos], digit)) return false;
            lowSurrogate = (lowSurrogate << 4) | digit;
            pos++;
        }

        if (lowSurrogate < 0xDC00 || lowSurrogate > 0xDFFF) return false;
        codepoint = ((codepoint - 0xD800) << 10) + (lowSurrogate - 0xDC00) + 0x10000;
    }

    out[outLen++] = static_cast<char>(MacRoman::fromCodePoint(static_cast<uint32_t>(codepoint)));
    return true;
}

ParseResult Parser::parseValue() {
    // Periodic A-line trap for Classic Environment DR engine stability
    JSON_DR_TRAP();

    skipWhitespace();

    if (atEnd()) {
        return error("Unexpected end of input");
    }

    char c = peek();

    if (c == 'n') return parseNull();
    if (c == 't' || c == 'f') return parseBool();
    if (c == '"') return parseString();
    if (c == '[') return parseArray();
    if (c == '{') return parseObject();
    if (c == '-' || (c >= '0' && c <= '9')) return parseNumber();

    return error("Unexpected character");
}

ParseResult Parser::parseNull() {
    if (match("null")) {
        return ParseResult::success(Value::null());
    }
    return error("Expected 'null'");
}

ParseResult Parser::parseBool() {
    if (match("true")) {
        return ParseResult::success(Value::boolean(true));
    }
    if (match("false")) {
        return ParseResult::success(Value::boolean(false));
    }
    return error("Expected 'true' or 'false'");
}

ParseResult Parser::parseNumber() {
    size_t start = pos;

    // Optional minus
    if (peek() == '-') {
        advance();
    }

    // Integer part
    if (peek() == '0') {
        advance();
    } else if (peek() >= '1' && peek() <= '9') {
        while (peek() >= '0' && peek() <= '9') {
            advance();
        }
    } else {
        return error("Invalid number");
    }

    // Optional decimal part
    if (peek() == '.') {
        advance();
        if (peek() < '0' || peek() > '9') {
            return error("Invalid number: expected digit after decimal point");
        }
        while (peek() >= '0' && peek() <= '9') {
            advance();
        }
    }

    // Optional exponent
    if (peek() == 'e' || peek() == 'E') {
        advance();
        if (peek() == '+' || peek() == '-') {
            advance();
        }
        if (peek() < '0' || peek() > '9') {
            return error("Invalid number: expected digit in exponent");
        }
        while (peek() >= '0' && peek() <= '9') {
            advance();
        }
    }

    // Convert to double - use stack buffer to avoid heap allocation
    size_t numLen = pos - start;
    if (numLen > 63) numLen = 63;  // Safety limit
    char numBuf[64];
    std::memcpy(numBuf, data + start, numLen);
    numBuf[numLen] = '\0';

    char* endPtr = nullptr;
    double value = std::strtod(numBuf, &endPtr);

    if (endPtr != numBuf + numLen) {
        return error("Invalid number format");
    }

    return ParseResult::success(Value::number(value));
}

ParseResult Parser::parseString() {
    if (advance() != '"') {
        return error("Expected '\"'");
    }

    // Where the string's text starts in the JSON, for its UTF-8 copy.
    size_t start = pos;
    bool nonASCII = false;

    // Use heap buffer for string building - avoids stack growth
    size_t capacity = 64;
    size_t len = 0;
    char* buffer = new char[capacity];

    while (!atEnd()) {
        // Grow buffer if needed
        if (len + 8 >= capacity) {  // +8 for potential UTF-8 escape
            size_t newCapacity = capacity * 2;
            char* newBuffer = new char[newCapacity];
            std::memcpy(newBuffer, buffer, len);
            delete[] buffer;
            buffer = newBuffer;
            capacity = newCapacity;
        }

        char c = advance();

        if (c == '"') {
            // Success - create string value. Text beyond ASCII also keeps
            // its UTF-8, since Mac OS Roman loses some of it.
            Value result = nonASCII ? stringWithUTF8(buffer, len, start, pos - 1) : Value::string(buffer, len);
            delete[] buffer;
            return ParseResult::success(std::move(result));
        }

        if (c == '\\') {
            if (atEnd()) {
                delete[] buffer;
                return error("Unexpected end of string");
            }

            char escaped = advance();
            switch (escaped) {
                case '"':  buffer[len++] = '"'; break;
                case '\\': buffer[len++] = '\\'; break;
                case '/':  buffer[len++] = '/'; break;
                case 'b':  buffer[len++] = '\b'; break;
                case 'f':  buffer[len++] = '\f'; break;
                case 'n':  buffer[len++] = '\n'; break;
                case 'r':  buffer[len++] = '\r'; break;
                case 't':  buffer[len++] = '\t'; break;
                case 'u':
                    nonASCII = true;
                    if (!parseUnicodeEscape(buffer, len, capacity)) {
                        delete[] buffer;
                        return error("Invalid unicode escape sequence");
                    }
                    break;
                default:
                    delete[] buffer;
                    return error("Invalid escape sequence");
            }
        } else if (static_cast<unsigned char>(c) < 0x20) {
            delete[] buffer;
            return error("Unescaped control character in string");
        } else if (static_cast<unsigned char>(c) >= 0x80) {
            nonASCII = true;
            // UTF-8 becomes the Mac OS Roman character, or '?' if it has none.
            // Bytes that aren't UTF-8 are taken to be Mac OS Roman already.
            uint32_t codePoint = 0;
            size_t used = MacRoman::decodeUTF8(
                reinterpret_cast<const unsigned char*>(data + pos - 1), length - pos + 1, codePoint);
            if (used == 0) {
                buffer[len++] = c;
            } else {
                buffer[len++] = static_cast<char>(MacRoman::fromCodePoint(codePoint));
                pos += used - 1;
            }
        } else {
            buffer[len++] = c;
        }
    }

    delete[] buffer;
    return error("Unterminated string");
}

ParseResult Parser::parseArray() {
    if (advance() != '[') {
        return error("Expected '['");
    }

    // Check depth limit before recursing
    if (!enterNesting()) {
        return error("JSON nesting too deep");
    }

    Value arr = Value::array();

    skipWhitespace();

    // Empty array
    if (peek() == ']') {
        advance();
        exitNesting();
        return ParseResult::success(std::move(arr));
    }

    while (true) {
        auto result = parseValue();
        if (result.hasError()) {
            exitNesting();
            return result;
        }

        // Allocate on heap and add to array
        Value* heapValue = new Value(std::move(result.value));
        arr.push(heapValue);

        skipWhitespace();

        if (peek() == ']') {
            advance();
            exitNesting();
            return ParseResult::success(std::move(arr));
        }

        if (peek() != ',') {
            exitNesting();
            return error("Expected ',' or ']'");
        }
        advance();
    }
}

ParseResult Parser::parseObject() {
    if (advance() != '{') {
        return error("Expected '{'");
    }

    // Check depth limit before recursing
    if (!enterNesting()) {
        return error("JSON nesting too deep");
    }

    Value obj = Value::object();

    skipWhitespace();

    // Empty object
    if (peek() == '}') {
        advance();
        exitNesting();
        return ParseResult::success(std::move(obj));
    }

    while (true) {
        skipWhitespace();

        // Parse key
        if (peek() != '"') {
            exitNesting();
            return error("Expected string key");
        }

        auto keyResult = parseString();
        if (keyResult.hasError()) {
            exitNesting();
            return keyResult;
        }

        // Extract key string
        const char* keyStr = keyResult.value.stringValue;

        skipWhitespace();

        // Expect colon
        if (advance() != ':') {
            exitNesting();
            return error("Expected ':'");
        }

        // Parse value
        auto valueResult = parseValue();
        if (valueResult.hasError()) {
            exitNesting();
            return valueResult;
        }

        // Allocate value on heap and add to object
        Value* heapValue = new Value(std::move(valueResult.value));
        obj.set(keyStr, heapValue);

        skipWhitespace();

        if (peek() == '}') {
            advance();
            exitNesting();
            return ParseResult::success(std::move(obj));
        }

        if (peek() != ',') {
            exitNesting();
            return error("Expected ',' or '}'");
        }
        advance();
    }
}

// Public API
ParseResult parse(const std::string& json) {
    return parse(json.c_str(), json.size());
}

ParseResult parse(const char* json, size_t length) {
    Parser parser(json, length);

    auto result = parser.parseValue();
    if (result.hasError()) {
        return result;
    }

    // Check for trailing content
    parser.skipWhitespace();
    if (!parser.atEnd()) {
        return parser.error("Unexpected content after JSON value");
    }

    return result;
}

} // namespace JSON
