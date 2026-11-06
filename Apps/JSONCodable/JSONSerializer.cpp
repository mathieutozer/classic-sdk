/*
 * JSONSerializer - 68k-Safe JSON Serialization
 *
 * Converts Value objects to JSON strings.
 * Uses linked list iteration for arrays and objects.
 */

#include "JSONSerializer.h"
#include "MacRoman.h"
#include <cstdio>
#include <cmath>
#include <cstring>

namespace JSON {

struct Serializer {
    std::string output;
    std::string indent;
    int depth;
    bool formatted;

    Serializer(bool fmt, const std::string& ind)
        : depth(0), formatted(fmt), indent(ind) {
        output.reserve(256);
    }

    void write(char c) {
        output += c;
    }

    void write(const char* s) {
        output += s;
    }

    void write(const std::string& s) {
        output += s;
    }

    void newline() {
        if (formatted) {
            output += '\n';
            for (int i = 0; i < depth; i++) {
                output += indent;
            }
        }
    }

    void space() {
        if (formatted) {
            output += ' ';
        }
    }

    void serializeValue(const Value& value);
    void serializeString(const char* s, bool utf8 = false);
    void serializeNumber(double n);
    void serializeArray(const Value& arr);
    void serializeObject(const Value& obj);
};

// Mac OS Roman strings are converted to UTF-8; with utf8, the string is
// UTF-8 already (as parsed, emoji included) and its bytes are kept.
void Serializer::serializeString(const char* s, bool utf8) {
    write('"');
    if (s) {
        while (*s) {
            unsigned char c = static_cast<unsigned char>(*s);

            switch (c) {
                case '"':  write("\\\""); break;
                case '\\': write("\\\\"); break;
                case '\b': write("\\b"); break;
                case '\f': write("\\f"); break;
                case '\n': write("\\n"); break;
                case '\r': write("\\r"); break;
                case '\t': write("\\t"); break;
                default:
                    if (c < 0x20) {
                        // Control character - use \uXXXX
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        write(buf);
                    } else if (c >= 0x80 && !utf8) {
                        // Strings are Mac OS Roman; JSON is UTF-8.
                        char bytes[4];
                        size_t count = MacRoman::encodeUTF8(MacRoman::toCodePoint(c), bytes);
                        for (size_t i = 0; i < count; i++) write(bytes[i]);
                    } else {
                        write(static_cast<char>(c));
                    }
                    break;
            }
            s++;
        }
    }
    write('"');
}

void Serializer::serializeNumber(double n) {
    // Handle special cases
    if (std::isnan(n) || std::isinf(n)) {
        write("null");
        return;
    }

    char buf[32];

    // Check if it's an integer
    double intPart;
    if (std::modf(n, &intPart) == 0.0 && n >= -9007199254740992.0 && n <= 9007199254740992.0) {
        // Safe integer range (2^53)
        std::snprintf(buf, sizeof(buf), "%.0f", n);
    } else {
        // Use enough precision to round-trip
        std::snprintf(buf, sizeof(buf), "%.15g", n);

        // If that doesn't round-trip, use more precision
        double parsed = std::strtod(buf, nullptr);
        if (parsed != n) {
            std::snprintf(buf, sizeof(buf), "%.17g", n);
        }
    }

    write(buf);
}

void Serializer::serializeArray(const Value& arr) {
    write('[');

    ArrayNode* node = arr.arrayBegin();
    if (!node) {
        write(']');
        return;
    }

    depth++;
    newline();

    bool first = true;
    while (node) {
        if (!first) {
            write(',');
            newline();
        }
        first = false;

        if (node->value) {
            serializeValue(*node->value);
        } else {
            write("null");
        }
        node = node->next;
    }

    depth--;
    newline();
    write(']');
}

void Serializer::serializeObject(const Value& obj) {
    write('{');

    ObjectNode* node = obj.objectBegin();
    if (!node) {
        write('}');
        return;
    }

    depth++;
    newline();

    bool first = true;
    while (node) {
        if (!first) {
            write(',');
            newline();
        }
        first = false;

        serializeString(node->key ? node->key : "");
        write(':');
        space();
        if (node->value) {
            serializeValue(*node->value);
        } else {
            write("null");
        }
        node = node->next;
    }

    depth--;
    newline();
    write('}');
}

void Serializer::serializeValue(const Value& value) {
    switch (value.type) {
        case ValueType::Null:
            write("null");
            break;
        case ValueType::Bool:
            write(value.boolValue ? "true" : "false");
            break;
        case ValueType::Number:
            serializeNumber(value.numberValue);
            break;
        case ValueType::String:
            // A parsed string keeps the JSON's UTF-8 after its Mac OS Roman
            // form; write that, so what came in goes back out unchanged.
            if (value.stringValue && value.childCount > 0) {
                serializeString(value.stringValue + value.childCount, true);
            } else {
                serializeString(value.stringValue);
            }
            break;
        case ValueType::Array:
            serializeArray(value);
            break;
        case ValueType::Object:
            serializeObject(value);
            break;
    }
}

// Public API
std::string serialize(const Value& value, bool formatted) {
    Serializer s(formatted, formatted ? "  " : "");
    s.serializeValue(value);
    return std::move(s.output);
}

std::string serialize(const Value& value, const std::string& indent) {
    Serializer s(!indent.empty(), indent);
    s.serializeValue(value);
    return std::move(s.output);
}

} // namespace JSON
