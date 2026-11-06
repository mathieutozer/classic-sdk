#pragma once

/*
 * JSONValue - 68k-Safe JSON value representation
 *
 * Key optimizations for 68k:
 * - Union-based storage (only one value type allocated at a time)
 * - Reduced struct size (~40 bytes vs ~96 bytes)
 * - Explicit alignment for 68k compatibility
 * - Heap-allocated children to reduce stack pressure
 */

#include <string>
#include <cstring>

// DR engine stability trap (see JSONParser.cpp for explanation)
#if defined(__m68k__) || defined(__MC68K__)
#include <Memory.h>
#define JSON_DR_TRAP() (void)FreeMem()
#else
#define JSON_DR_TRAP() ((void)0)
#endif

namespace JSON {

enum class ValueType : int {
    Null = 0,
    Bool,
    Number,
    String,
    Array,
    Object
};

// Forward declaration
struct Value;

// Linked list node for array elements (like cJSON)
struct ArrayNode {
    Value* value;
    ArrayNode* next;

    ArrayNode() : value(nullptr), next(nullptr) {}
};

// Linked list node for object key-value pairs (like cJSON)
struct ObjectNode {
    char* key;        // Heap-allocated key string
    Value* value;
    ObjectNode* next;

    ObjectNode() : key(nullptr), value(nullptr), next(nullptr) {}
};

// Main Value struct - optimized for 68k
// Uses union to keep size small (~40 bytes)
struct Value {
    ValueType type;

    // Union ensures only one value type uses memory at a time
    union {
        bool boolValue;
        double numberValue;
        char* stringValue;      // Heap-allocated string
        ArrayNode* arrayHead;   // Linked list of array elements
        ObjectNode* objectHead; // Linked list of object fields
    };

    // Size tracking for arrays/objects (avoids traversal for size())
    int childCount;

    // Constructor - initializes to null
    Value() : type(ValueType::Null), stringValue(nullptr), childCount(0) {}

    // Destructor - frees heap memory
    ~Value() {
        clear();
    }

    // Move constructor
    Value(Value&& other) noexcept : type(other.type), childCount(other.childCount) {
        // Copy union data - use numberValue since it's the largest member (8 bytes)
        // This ensures we copy the full union regardless of active type
        numberValue = other.numberValue;
        // Clear other to prevent double-free
        other.type = ValueType::Null;
        other.stringValue = nullptr;
        other.childCount = 0;
    }

    // Move assignment
    Value& operator=(Value&& other) noexcept {
        if (this != &other) {
            clear();
            type = other.type;
            // Copy union data - use numberValue since it's the largest member (8 bytes)
            numberValue = other.numberValue;
            childCount = other.childCount;
            other.type = ValueType::Null;
            other.stringValue = nullptr;
            other.childCount = 0;
        }
        return *this;
    }

    // No copy (use move semantics)
    Value(const Value&) = delete;
    Value& operator=(const Value&) = delete;

    // Free all heap memory
    void clear() {
        switch (type) {
            case ValueType::String:
                if (stringValue) {
                    delete[] stringValue;
                    stringValue = nullptr;
                }
                break;
            case ValueType::Array:
                clearArray();
                break;
            case ValueType::Object:
                clearObject();
                break;
            default:
                break;
        }
        type = ValueType::Null;
        childCount = 0;
    }

    void clearArray() {
        ArrayNode* node = arrayHead;
        while (node) {
            ArrayNode* next = node->next;
            if (node->value) {
                delete node->value;
            }
            delete node;
            node = next;
        }
        arrayHead = nullptr;
    }

    void clearObject() {
        ObjectNode* node = objectHead;
        while (node) {
            ObjectNode* next = node->next;
            if (node->key) {
                delete[] node->key;
            }
            if (node->value) {
                delete node->value;
            }
            delete node;
            node = next;
        }
        objectHead = nullptr;
    }

    // Factory methods
    static Value null() {
        return Value();
    }

    static Value boolean(bool v) {
        Value val;
        val.type = ValueType::Bool;
        val.boolValue = v;
        return val;
    }

    static Value number(double v) {
        Value val;
        val.type = ValueType::Number;
        val.numberValue = v;
        return val;
    }

    static Value string(const char* str, size_t len) {
        Value val;
        val.type = ValueType::String;
        val.stringValue = new char[len + 1];
        std::memcpy(val.stringValue, str, len);
        val.stringValue[len] = '\0';
        return val;
    }

    static Value string(const std::string& str) {
        return string(str.c_str(), str.length());
    }

    // A string with its original UTF-8 kept after the Mac OS Roman text, in
    // the same allocation; childCount (unused by strings) holds its offset.
    // For text Mac OS Roman can't hold, such as emoji.
    static Value string(const char* str, size_t len, const char* utf8, size_t utf8Len) {
        Value val;
        val.type = ValueType::String;
        val.stringValue = new char[len + 1 + utf8Len + 1];
        std::memcpy(val.stringValue, str, len);
        val.stringValue[len] = '\0';
        std::memcpy(val.stringValue + len + 1, utf8, utf8Len);
        val.stringValue[len + 1 + utf8Len] = '\0';
        val.childCount = static_cast<int>(len + 1);
        return val;
    }

    static Value array() {
        Value val;
        val.type = ValueType::Array;
        val.arrayHead = nullptr;
        val.childCount = 0;
        return val;
    }

    static Value object() {
        Value val;
        val.type = ValueType::Object;
        val.objectHead = nullptr;
        val.childCount = 0;
        return val;
    }

    // Type checks
    bool isNull() const { return type == ValueType::Null; }
    bool isBool() const { return type == ValueType::Bool; }
    bool isNumber() const { return type == ValueType::Number; }
    bool isString() const { return type == ValueType::String; }
    bool isArray() const { return type == ValueType::Array; }
    bool isObject() const { return type == ValueType::Object; }

    // Get string value as std::string (convenience)
    std::string getString() const {
        if (type == ValueType::String && stringValue) {
            return std::string(stringValue);
        }
        return std::string();
    }

    // The string as the JSON had it, in UTF-8. getString() is Mac OS Roman,
    // with '?' for characters it can't hold; this keeps them, e.g. emoji.
    std::string getUTF8String() const {
        if (type != ValueType::String || !stringValue) return std::string();
        return std::string(childCount > 0 ? stringValue + childCount : stringValue);
    }

    // Object field access - returns nullptr if not found
    const Value* get(const char* key) const {
        if (type != ValueType::Object) return nullptr;
        ObjectNode* node = objectHead;
        while (node) {
            if (node->key && std::strcmp(node->key, key) == 0) {
                return node->value;
            }
            node = node->next;
        }
        return nullptr;
    }

    Value* get(const char* key) {
        if (type != ValueType::Object) return nullptr;
        ObjectNode* node = objectHead;
        while (node) {
            if (node->key && std::strcmp(node->key, key) == 0) {
                return node->value;
            }
            node = node->next;
        }
        return nullptr;
    }

    // Array element access by index
    const Value* at(size_t index) const {
        if (type != ValueType::Array) return nullptr;
        ArrayNode* node = arrayHead;
        size_t i = 0;
        while (node && i < index) {
            node = node->next;
            i++;
        }
        return node ? node->value : nullptr;
    }

    Value* at(size_t index) {
        if (type != ValueType::Array) return nullptr;
        ArrayNode* node = arrayHead;
        size_t i = 0;
        while (node && i < index) {
            node = node->next;
            i++;
        }
        return node ? node->value : nullptr;
    }

    // Get size of array or object
    size_t size() const {
        return static_cast<size_t>(childCount);
    }

    // Add value to array (takes ownership)
    void push(Value* v) {
        if (type != ValueType::Array) return;

        ArrayNode* newNode = new ArrayNode();
        newNode->value = v;
        newNode->next = nullptr;

        if (!arrayHead) {
            arrayHead = newNode;
        } else {
            // Find tail
            ArrayNode* tail = arrayHead;
            while (tail->next) {
                tail = tail->next;
            }
            tail->next = newNode;
        }
        childCount++;
    }

    // Add key-value to object (takes ownership of value)
    void set(const char* key, Value* v) {
        if (type != ValueType::Object) return;

        // Check if key exists
        ObjectNode* node = objectHead;
        while (node) {
            if (node->key && std::strcmp(node->key, key) == 0) {
                // Replace existing value
                if (node->value) {
                    delete node->value;
                }
                node->value = v;
                return;
            }
            node = node->next;
        }

        // Add new node
        ObjectNode* newNode = new ObjectNode();
        size_t keyLen = std::strlen(key);
        newNode->key = new char[keyLen + 1];
        std::memcpy(newNode->key, key, keyLen + 1);
        newNode->value = v;
        newNode->next = objectHead;  // Prepend for O(1) insert
        objectHead = newNode;
        childCount++;
    }

    // Iterator helpers for arrays
    ArrayNode* arrayBegin() const {
        return (type == ValueType::Array) ? arrayHead : nullptr;
    }

    // Iterator helpers for objects
    ObjectNode* objectBegin() const {
        return (type == ValueType::Object) ? objectHead : nullptr;
    }

    // Deep copy into destination - avoids returning Value by value
    // which can be miscompiled by GCC 68k codegen with -O1 (NRVO/move bugs).
    // All child values are heap-allocated via new + recursive deepCopyInto.
    void deepCopyInto(Value& dest) const {
        JSON_DR_TRAP();
        dest.clear();
        JSON_DR_TRAP();
        switch (type) {
            case ValueType::Null:
                break; // already null after clear
            case ValueType::Bool:
                dest.type = ValueType::Bool;
                dest.boolValue = boolValue;
                break;
            case ValueType::Number:
                dest.type = ValueType::Number;
                dest.numberValue = numberValue;
                break;
            case ValueType::String:
                if (stringValue) {
                    JSON_DR_TRAP();
                    // With the UTF-8 copy after it, when there is one.
                    size_t len = childCount > 0
                        ? childCount + std::strlen(stringValue + childCount)
                        : std::strlen(stringValue);
                    dest.type = ValueType::String;
                    dest.stringValue = new char[len + 1];
                    std::memcpy(dest.stringValue, stringValue, len + 1);
                    dest.childCount = childCount;
                }
                break;
            case ValueType::Array: {
                dest.type = ValueType::Array;
                dest.arrayHead = nullptr;
                dest.childCount = 0;
                ArrayNode* node = arrayHead;
                while (node) {
                    JSON_DR_TRAP();
                    if (node->value) {
                        Value* child = new Value();
                        node->value->deepCopyInto(*child);
                        dest.push(child);
                    }
                    node = node->next;
                }
                break;
            }
            case ValueType::Object: {
                dest.type = ValueType::Object;
                dest.objectHead = nullptr;
                dest.childCount = 0;
                ObjectNode* node = objectHead;
                while (node) {
                    JSON_DR_TRAP();
                    if (node->key && node->value) {
                        Value* child = new Value();
                        node->value->deepCopyInto(*child);
                        dest.set(node->key, child);
                    }
                    node = node->next;
                }
                break;
            }
        }
    }

    // Deep copy - returns a new independent Value tree
    Value deepCopy() const {
        Value result;
        deepCopyInto(result);
        return result;
    }
};

} // namespace JSON
