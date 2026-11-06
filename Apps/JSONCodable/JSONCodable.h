#pragma once

/*
 * JSONCodable - Swift Codable-inspired JSON serialization for C++
 *
 * This library provides a simple, type-safe way to serialize C++ structs
 * to and from JSON, inspired by Swift's Codable protocol.
 *
 * Usage:
 *   struct Person {
 *       std::string name;
 *       int age;
 *       JSON_CODABLE(name, age)
 *   };
 *
 *   Person p{"Alice", 30};
 *   std::string json = JSON::encode(p);            // {"name":"Alice","age":30}
 *
 *   Person p2;
 *   JSON::DecodeError err = JSON::decode(json, p2);
 *   if (!err) { // use p2 }
 *
 * 68k Optimizations:
 * - Uses linked lists instead of std::vector for arrays/objects
 * - Heap-allocated values to reduce stack pressure
 * - Recursion depth limits in parser
 */

#include "JSONValue.h"
#include "JSONParser.h"
#include "JSONSerializer.h"
#include <string>
#include <vector>
#include <optional>
#include <type_traits>

namespace JSON {

// ============================================================================
// Error Handling
// ============================================================================

struct DecodeError {
    enum Code {
        None = 0,
        ParseFailed,
        TypeMismatch,
        MissingKey,
        InvalidValue
    };

    Code code = None;
    std::string key;
    std::string message;

    operator bool() const { return code != None; }

    static DecodeError none() { return DecodeError{}; }

    static DecodeError parseFailed(const std::string& msg) {
        return DecodeError{ParseFailed, "", msg};
    }

    static DecodeError typeMismatch(const std::string& key, const std::string& expected) {
        return DecodeError{TypeMismatch, key, "Expected " + expected + " for key '" + key + "'"};
    }

    static DecodeError missingKey(const std::string& key) {
        return DecodeError{MissingKey, key, "Missing required key: " + key};
    }
};

// ============================================================================
// Decoder - Reads values from a JSON Value
// ============================================================================

class Decoder {
public:
    explicit Decoder(const Value* json) : mJSON(json), mError(DecodeError::none()) {}

    // Primitive decoders
    bool decode(const char* key, std::string& out);
    bool decode(const char* key, int& out);
    bool decode(const char* key, double& out);
    bool decode(const char* key, bool& out);

    // Optional field decoders
    template<typename T>
    bool decodeOptional(const char* key, std::optional<T>& out);

    template<typename T>
    bool decodeOptional(const char* key, T& out, const T& defaultValue);

    // Nested object decoder (for Codable types)
    template<typename T>
    bool decode(const char* key, T& out);

    // Array decoders
    template<typename T>
    bool decode(const char* key, std::vector<T>& out);

    // Error state
    const DecodeError& error() const { return mError; }
    bool hasError() const { return mError.code != DecodeError::None; }

private:
    const Value* mJSON;
    DecodeError mError;

    const Value* getField(const char* key);
};

// ============================================================================
// Encoder - Builds a JSON Value
// ============================================================================

class Encoder {
public:
    Encoder() : mValue(Value::object()) {}

    // Primitive encoders
    void encode(const char* key, const std::string& value);
    void encode(const char* key, int value);
    void encode(const char* key, double value);
    void encode(const char* key, bool value);

    // Optional field encoders (skip if nullopt)
    template<typename T>
    void encodeOptional(const char* key, const std::optional<T>& value);

    // Nested object encoder (for Codable types)
    template<typename T>
    void encode(const char* key, const T& value);

    // Array encoders
    template<typename T>
    void encode(const char* key, const std::vector<T>& value);

    // Get the built value
    Value& value() { return mValue; }
    const Value& value() const { return mValue; }

private:
    Value mValue;
};

// ============================================================================
// Type Traits for Codable Detection
// ============================================================================

template<typename T, typename = void>
struct is_decodable : std::false_type {};

template<typename T>
struct is_decodable<T, std::void_t<decltype(std::declval<T>().decode(std::declval<Decoder&>()))>>
    : std::true_type {};

template<typename T>
inline constexpr bool is_decodable_v = is_decodable<T>::value;

template<typename T, typename = void>
struct is_encodable : std::false_type {};

template<typename T>
struct is_encodable<T, std::void_t<decltype(std::declval<const T>().encode(std::declval<Encoder&>()))>>
    : std::true_type {};

template<typename T>
inline constexpr bool is_encodable_v = is_encodable<T>::value;

// ============================================================================
// Top-Level Decode/Encode Functions
// ============================================================================

template<typename T>
DecodeError decode(const std::string& jsonStr, T& out) {
    auto result = parse(jsonStr);
    if (result.hasError()) {
        return DecodeError::parseFailed(result.error.message);
    }

    Decoder decoder(&result.value);
    out.decode(decoder);
    return decoder.error();
}

template<typename T>
std::string encode(const T& value, bool formatted = false) {
    Encoder encoder;
    value.encode(encoder);
    return serialize(encoder.value(), formatted);
}

// ============================================================================
// Decoder Template Implementations
// ============================================================================

inline const Value* Decoder::getField(const char* key) {
    if (!mJSON || mJSON->type != ValueType::Object) {
        return nullptr;
    }
    return mJSON->get(key);
}

inline bool Decoder::decode(const char* key, std::string& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field) {
        mError = DecodeError::missingKey(key);
        return false;
    }
    if (!field->isString()) {
        mError = DecodeError::typeMismatch(key, "string");
        return false;
    }
    out = field->stringValue;
    return true;
}

inline bool Decoder::decode(const char* key, int& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field) {
        mError = DecodeError::missingKey(key);
        return false;
    }
    if (!field->isNumber()) {
        mError = DecodeError::typeMismatch(key, "number");
        return false;
    }
    out = static_cast<int>(field->numberValue);
    return true;
}

inline bool Decoder::decode(const char* key, double& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field) {
        mError = DecodeError::missingKey(key);
        return false;
    }
    if (!field->isNumber()) {
        mError = DecodeError::typeMismatch(key, "number");
        return false;
    }
    out = field->numberValue;
    return true;
}

inline bool Decoder::decode(const char* key, bool& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field) {
        mError = DecodeError::missingKey(key);
        return false;
    }
    if (!field->isBool()) {
        mError = DecodeError::typeMismatch(key, "boolean");
        return false;
    }
    out = field->boolValue;
    return true;
}

template<typename T>
bool Decoder::decodeOptional(const char* key, std::optional<T>& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field || field->isNull()) {
        out = std::nullopt;
        return true;
    }

    T value{};
    if constexpr (is_decodable_v<T>) {
        Decoder nested(field);
        value.decode(nested);
        if (nested.hasError()) {
            mError = nested.error();
            return false;
        }
    } else if constexpr (std::is_same_v<T, std::string>) {
        if (!field->isString()) {
            mError = DecodeError::typeMismatch(key, "string");
            return false;
        }
        value = field->stringValue;
    } else if constexpr (std::is_same_v<T, int>) {
        if (!field->isNumber()) {
            mError = DecodeError::typeMismatch(key, "number");
            return false;
        }
        value = static_cast<int>(field->numberValue);
    } else if constexpr (std::is_same_v<T, double>) {
        if (!field->isNumber()) {
            mError = DecodeError::typeMismatch(key, "number");
            return false;
        }
        value = field->numberValue;
    } else if constexpr (std::is_same_v<T, bool>) {
        if (!field->isBool()) {
            mError = DecodeError::typeMismatch(key, "boolean");
            return false;
        }
        value = field->boolValue;
    }

    out = value;
    return true;
}

template<typename T>
bool Decoder::decodeOptional(const char* key, T& out, const T& defaultValue) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field || field->isNull()) {
        out = defaultValue;
        return true;
    }

    // Use existing decode for the type
    return decode(key, out);
}

template<typename T>
bool Decoder::decode(const char* key, T& out) {
    if (hasError()) return false;

    if constexpr (is_decodable_v<T>) {
        const Value* field = getField(key);
        if (!field) {
            mError = DecodeError::missingKey(key);
            return false;
        }
        if (!field->isObject()) {
            mError = DecodeError::typeMismatch(key, "object");
            return false;
        }

        Decoder nested(field);
        out.decode(nested);
        if (nested.hasError()) {
            mError = nested.error();
            return false;
        }
        return true;
    } else {
        // For primitives, this should be handled by the non-template overloads
        static_assert(is_decodable_v<T>, "Type must be Codable or a primitive");
        return false;
    }
}

template<typename T>
bool Decoder::decode(const char* key, std::vector<T>& out) {
    if (hasError()) return false;

    const Value* field = getField(key);
    if (!field) {
        mError = DecodeError::missingKey(key);
        return false;
    }
    if (!field->isArray()) {
        mError = DecodeError::typeMismatch(key, "array");
        return false;
    }

    out.clear();
    out.reserve(field->size());

    // Iterate through linked list of array elements
    ArrayNode* node = field->arrayBegin();
    while (node) {
        const Value* elem = node->value;
        if (!elem) {
            node = node->next;
            continue;
        }

        T value{};

        if constexpr (is_decodable_v<T>) {
            if (!elem->isObject()) {
                mError = DecodeError::typeMismatch(key, "object[]");
                return false;
            }
            Decoder elemDecoder(elem);
            value.decode(elemDecoder);
            if (elemDecoder.hasError()) {
                mError = elemDecoder.error();
                return false;
            }
        } else if constexpr (std::is_same_v<T, std::string>) {
            if (!elem->isString()) {
                mError = DecodeError::typeMismatch(key, "string[]");
                return false;
            }
            value = elem->stringValue;
        } else if constexpr (std::is_same_v<T, int>) {
            if (!elem->isNumber()) {
                mError = DecodeError::typeMismatch(key, "int[]");
                return false;
            }
            value = static_cast<int>(elem->numberValue);
        } else if constexpr (std::is_same_v<T, double>) {
            if (!elem->isNumber()) {
                mError = DecodeError::typeMismatch(key, "double[]");
                return false;
            }
            value = elem->numberValue;
        } else if constexpr (std::is_same_v<T, bool>) {
            if (!elem->isBool()) {
                mError = DecodeError::typeMismatch(key, "bool[]");
                return false;
            }
            value = elem->boolValue;
        }

        out.push_back(std::move(value));
        node = node->next;
    }

    return true;
}

// ============================================================================
// Encoder Implementations
// ============================================================================

inline void Encoder::encode(const char* key, const std::string& value) {
    mValue.set(key, new Value(Value::string(value)));
}

inline void Encoder::encode(const char* key, int value) {
    mValue.set(key, new Value(Value::number(static_cast<double>(value))));
}

inline void Encoder::encode(const char* key, double value) {
    mValue.set(key, new Value(Value::number(value)));
}

inline void Encoder::encode(const char* key, bool value) {
    mValue.set(key, new Value(Value::boolean(value)));
}

template<typename T>
void Encoder::encodeOptional(const char* key, const std::optional<T>& value) {
    if (value.has_value()) {
        encode(key, *value);
    }
}

template<typename T>
void Encoder::encode(const char* key, const T& value) {
    if constexpr (is_encodable_v<T>) {
        Encoder nested;
        value.encode(nested);
        mValue.set(key, new Value(std::move(nested.mValue)));
    } else {
        static_assert(is_encodable_v<T>, "Type must be Codable or a primitive");
    }
}

template<typename T>
void Encoder::encode(const char* key, const std::vector<T>& value) {
    Value arr = Value::array();

    for (const auto& item : value) {
        if constexpr (is_encodable_v<T>) {
            Encoder elemEncoder;
            item.encode(elemEncoder);
            arr.push(new Value(std::move(elemEncoder.mValue)));
        } else if constexpr (std::is_same_v<T, std::string>) {
            arr.push(new Value(Value::string(item)));
        } else if constexpr (std::is_same_v<T, int>) {
            arr.push(new Value(Value::number(static_cast<double>(item))));
        } else if constexpr (std::is_same_v<T, double>) {
            arr.push(new Value(Value::number(item)));
        } else if constexpr (std::is_same_v<T, bool>) {
            arr.push(new Value(Value::boolean(item)));
        }
    }

    mValue.set(key, new Value(std::move(arr)));
}

} // namespace JSON

// ============================================================================
// MACROS FOR DECLARING CODABLE TYPES
// ============================================================================

// Variadic macro helpers
#define _JSON_EXPAND(x) x
#define _JSON_FOR_EACH_1(macro, x) macro(x)
#define _JSON_FOR_EACH_2(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_1(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_3(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_2(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_4(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_3(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_5(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_4(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_6(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_5(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_7(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_6(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_8(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_7(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_9(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_8(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_10(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_9(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_11(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_10(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_12(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_11(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_13(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_12(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_14(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_13(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_15(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_14(macro, __VA_ARGS__))
#define _JSON_FOR_EACH_16(macro, x, ...) macro(x) _JSON_EXPAND(_JSON_FOR_EACH_15(macro, __VA_ARGS__))

#define _JSON_GET_MACRO(_1,_2,_3,_4,_5,_6,_7,_8,_9,_10,_11,_12,_13,_14,_15,_16,NAME,...) NAME
#define _JSON_FOR_EACH(macro, ...) \
    _JSON_EXPAND(_JSON_GET_MACRO(__VA_ARGS__, \
        _JSON_FOR_EACH_16, _JSON_FOR_EACH_15, _JSON_FOR_EACH_14, _JSON_FOR_EACH_13, \
        _JSON_FOR_EACH_12, _JSON_FOR_EACH_11, _JSON_FOR_EACH_10, _JSON_FOR_EACH_9, \
        _JSON_FOR_EACH_8, _JSON_FOR_EACH_7, _JSON_FOR_EACH_6, _JSON_FOR_EACH_5, \
        _JSON_FOR_EACH_4, _JSON_FOR_EACH_3, _JSON_FOR_EACH_2, _JSON_FOR_EACH_1 \
    )(macro, __VA_ARGS__))

// Field decode/encode macros
#define _JSON_DECODE_FIELD(field) decoder.decode(#field, field);
#define _JSON_ENCODE_FIELD(field) encoder.encode(#field, field);

// Main macro to define Codable methods for a struct
// Usage: JSON_CODABLE(field1, field2, field3)
#define JSON_CODABLE(...) \
    void decode(JSON::Decoder& decoder) { \
        _JSON_FOR_EACH(_JSON_DECODE_FIELD, __VA_ARGS__) \
    } \
    void encode(JSON::Encoder& encoder) const { \
        _JSON_FOR_EACH(_JSON_ENCODE_FIELD, __VA_ARGS__) \
    }
