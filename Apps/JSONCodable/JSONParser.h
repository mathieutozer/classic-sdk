#pragma once

/*
 * JSONParser - Recursive descent JSON parser
 *
 * Parses JSON strings into Value trees. Supports the full JSON spec
 * including Unicode escape sequences and surrogate pairs.
 */

#include "JSONValue.h"
#include <string>

namespace JSON {

struct ParseError {
    std::string message;
    size_t position = 0;

    explicit operator bool() const { return !message.empty(); }

    static ParseError none() { return ParseError{}; }
    static ParseError at(size_t pos, const std::string& msg) {
        return ParseError{msg, pos};
    }
};

struct ParseResult {
    Value value;
    ParseError error;

    bool hasError() const { return static_cast<bool>(error); }

    static ParseResult success(Value&& v) {
        return ParseResult{std::move(v), ParseError::none()};
    }

    static ParseResult failure(size_t pos, const std::string& msg) {
        return ParseResult{Value::null(), ParseError::at(pos, msg)};
    }
};

// Parse a JSON string into a Value
ParseResult parse(const std::string& json);

// Parse with explicit length (for non-null-terminated strings)
ParseResult parse(const char* json, size_t length);

} // namespace JSON
