#include "TestFramework.h"
#include "JSONCodable.h"

// ============================================================================
// Test Structs
// ============================================================================

struct SimpleStruct {
    std::string name;
    int count;

    JSON_CODABLE(name, count)

    bool operator==(const SimpleStruct& other) const {
        return name == other.name && count == other.count;
    }
};

struct NestedStruct {
    std::string id;
    SimpleStruct inner;

    JSON_CODABLE(id, inner)

    bool operator==(const NestedStruct& other) const {
        return id == other.id && inner == other.inner;
    }
};

struct ArrayStruct {
    std::vector<std::string> tags;
    std::vector<int> numbers;
    std::vector<SimpleStruct> items;

    JSON_CODABLE(tags, numbers, items)
};

struct OptionalStruct {
    std::string required;
    std::optional<std::string> optionalString;
    int withDefault;

    void decode(JSON::Decoder& decoder) {
        decoder.decode("required", required);
        decoder.decodeOptional("optionalString", optionalString);
        decoder.decodeOptional("withDefault", withDefault, 100);
    }

    void encode(JSON::Encoder& encoder) const {
        encoder.encode("required", required);
        encoder.encodeOptional("optionalString", optionalString);
        encoder.encode("withDefault", withDefault);
    }
};

struct AllPrimitives {
    std::string str;
    int integer;
    double floating;
    bool flag;

    JSON_CODABLE(str, integer, floating, flag)

    bool operator==(const AllPrimitives& other) const {
        return str == other.str && integer == other.integer &&
               floating == other.floating && flag == other.flag;
    }
};

// ============================================================================
// Decode Tests
// ============================================================================

void test_decode_simple() {
    const char* json = "{\"name\":\"test\",\"count\":42}";
    SimpleStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ("test", s.name.c_str());
    EXPECT_EQ(42, s.count);
}

void test_decode_all_primitives() {
    const char* json = "{\"str\":\"hello\",\"integer\":123,\"floating\":3.14,\"flag\":true}";
    AllPrimitives p;
    auto error = JSON::decode(json, p);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ("hello", p.str.c_str());
    EXPECT_EQ(123, p.integer);
    EXPECT_TRUE(p.floating > 3.13 && p.floating < 3.15);
    EXPECT_TRUE(p.flag);
}

void test_decode_nested() {
    const char* json = "{\"id\":\"outer\",\"inner\":{\"name\":\"inner\",\"count\":10}}";
    NestedStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ("outer", s.id.c_str());
    EXPECT_STR_EQ("inner", s.inner.name.c_str());
    EXPECT_EQ(10, s.inner.count);
}

void test_decode_string_array() {
    const char* json = "{\"tags\":[\"a\",\"b\",\"c\"],\"numbers\":[],\"items\":[]}";
    ArrayStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_EQ(3u, s.tags.size());
    EXPECT_STR_EQ("a", s.tags[0].c_str());
    EXPECT_STR_EQ("b", s.tags[1].c_str());
    EXPECT_STR_EQ("c", s.tags[2].c_str());
}

void test_decode_int_array() {
    const char* json = "{\"tags\":[],\"numbers\":[1,2,3],\"items\":[]}";
    ArrayStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_EQ(3u, s.numbers.size());
    EXPECT_EQ(1, s.numbers[0]);
    EXPECT_EQ(2, s.numbers[1]);
    EXPECT_EQ(3, s.numbers[2]);
}

void test_decode_struct_array() {
    const char* json = "{\"tags\":[],\"numbers\":[],\"items\":[{\"name\":\"first\",\"count\":1},{\"name\":\"second\",\"count\":2}]}";
    ArrayStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_EQ(2u, s.items.size());
    EXPECT_STR_EQ("first", s.items[0].name.c_str());
    EXPECT_EQ(1, s.items[0].count);
    EXPECT_STR_EQ("second", s.items[1].name.c_str());
    EXPECT_EQ(2, s.items[1].count);
}

void test_decode_optional_present() {
    const char* json = "{\"required\":\"yes\",\"optionalString\":\"also\",\"withDefault\":50}";
    OptionalStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ("yes", s.required.c_str());
    EXPECT_TRUE(s.optionalString.has_value());
    EXPECT_STR_EQ("also", s.optionalString->c_str());
    EXPECT_EQ(50, s.withDefault);
}

void test_decode_optional_missing() {
    const char* json = "{\"required\":\"yes\"}";
    OptionalStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ("yes", s.required.c_str());
    EXPECT_FALSE(s.optionalString.has_value());
    EXPECT_EQ(100, s.withDefault);  // Uses default
}

// ============================================================================
// Error Tests
// ============================================================================

void test_error_missing_field() {
    const char* json = "{\"name\":\"test\"}";  // Missing "count"
    SimpleStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_TRUE(error);
    EXPECT_EQ(JSON::DecodeError::MissingKey, error.code);
    EXPECT_STR_EQ("count", error.key.c_str());
}

void test_error_type_mismatch() {
    const char* json = "{\"name\":123,\"count\":42}";  // name should be string
    SimpleStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_TRUE(error);
    EXPECT_EQ(JSON::DecodeError::TypeMismatch, error.code);
}

void test_error_invalid_json() {
    const char* json = "not valid json";
    SimpleStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_TRUE(error);
    EXPECT_EQ(JSON::DecodeError::ParseFailed, error.code);
}

void test_error_nested_missing() {
    const char* json = "{\"id\":\"outer\",\"inner\":{\"name\":\"inner\"}}";  // inner missing count
    NestedStruct s;
    auto error = JSON::decode(json, s);

    EXPECT_TRUE(error);
    EXPECT_EQ(JSON::DecodeError::MissingKey, error.code);
}

// ============================================================================
// Encode Tests
// ============================================================================

void test_encode_simple() {
    SimpleStruct s{"hello", 99};
    std::string json = JSON::encode(s);

    // Parse back and verify
    SimpleStruct parsed;
    auto error = JSON::decode(json, parsed);
    EXPECT_FALSE(error);
    EXPECT_STR_EQ("hello", parsed.name.c_str());
    EXPECT_EQ(99, parsed.count);
}

void test_encode_nested() {
    NestedStruct s{"parent", {"child", 5}};
    std::string json = JSON::encode(s);

    NestedStruct parsed;
    auto error = JSON::decode(json, parsed);
    EXPECT_FALSE(error);
    EXPECT_STR_EQ("parent", parsed.id.c_str());
    EXPECT_STR_EQ("child", parsed.inner.name.c_str());
    EXPECT_EQ(5, parsed.inner.count);
}

void test_encode_arrays() {
    ArrayStruct s;
    s.tags = {"x", "y"};
    s.numbers = {10, 20};
    s.items = {{"a", 1}, {"b", 2}};

    std::string json = JSON::encode(s);

    ArrayStruct parsed;
    auto error = JSON::decode(json, parsed);
    EXPECT_FALSE(error);
    EXPECT_EQ(2u, parsed.tags.size());
    EXPECT_EQ(2u, parsed.numbers.size());
    EXPECT_EQ(2u, parsed.items.size());
}

void test_encode_optional() {
    OptionalStruct s;
    s.required = "yes";
    s.optionalString = "present";
    s.withDefault = 42;

    std::string json = JSON::encode(s);

    // Verify optionalString is in the JSON
    EXPECT_TRUE(json.find("optionalString") != std::string::npos);

    // Parse back
    OptionalStruct parsed;
    auto error = JSON::decode(json, parsed);
    EXPECT_FALSE(error);
    EXPECT_TRUE(parsed.optionalString.has_value());
    EXPECT_STR_EQ("present", parsed.optionalString->c_str());
}

void test_encode_optional_missing() {
    OptionalStruct s;
    s.required = "yes";
    s.optionalString = std::nullopt;
    s.withDefault = 42;

    std::string json = JSON::encode(s);

    // optionalString should NOT be in the JSON
    EXPECT_TRUE(json.find("optionalString") == std::string::npos);
}

// ============================================================================
// Round-Trip Tests
// ============================================================================

void test_roundtrip_simple() {
    SimpleStruct original{"roundtrip test", 12345};
    std::string json = JSON::encode(original);

    SimpleStruct decoded;
    auto error = JSON::decode(json, decoded);

    EXPECT_FALSE(error);
    EXPECT_TRUE(original == decoded);
}

void test_roundtrip_nested() {
    NestedStruct original{"outer-id", {"inner-name", 999}};
    std::string json = JSON::encode(original);

    NestedStruct decoded;
    auto error = JSON::decode(json, decoded);

    EXPECT_FALSE(error);
    EXPECT_TRUE(original == decoded);
}

void test_roundtrip_all_primitives() {
    AllPrimitives original{"text", 42, 2.718281828, false};
    std::string json = JSON::encode(original);

    AllPrimitives decoded;
    auto error = JSON::decode(json, decoded);

    EXPECT_FALSE(error);
    EXPECT_STR_EQ(original.str.c_str(), decoded.str.c_str());
    EXPECT_EQ(original.integer, decoded.integer);
    EXPECT_EQ(original.flag, decoded.flag);
    // Floating point comparison with tolerance
    double diff = original.floating - decoded.floating;
    EXPECT_TRUE(diff < 0.0001 && diff > -0.0001);
}

// ============================================================================
// Real-World API Response Tests (page list)
// ============================================================================

// Mirror the structs from NetworkingClient.h for testing
struct TestPageParent {
    std::string kind;
    std::string id;

    JSON_CODABLE(kind, id)
};

struct TestPageListItem {
    std::string id;
    std::string title;
    std::string emoji;  // Optional - some pages don't have emoji
    TestPageParent parent;

    void decode(JSON::Decoder& decoder) {
        decoder.decode("id", id);
        decoder.decodeOptional("title", title, std::string(""));
        decoder.decodeOptional("emoji", emoji, std::string(""));
        decoder.decode("parent", parent);
    }

    void encode(JSON::Encoder& encoder) const {
        encoder.encode("id", id);
        encoder.encode("title", title);
        if (!emoji.empty()) {
            encoder.encode("emoji", emoji);
        }
        encoder.encode("parent", parent);
    }
};

struct TestPageListResponse {
    std::vector<TestPageListItem> items;

    JSON_CODABLE(items)
};

void test_real_pagelist_single_item() {
    const char* json = R"({
        "items": [{
            "emoji": "/classic-emoji?path=test.pict",
            "id": "2f4c4190-65d7-81df-8d2c-c21646f11712",
            "parent": {
                "id": "4f263970-7534-4c08-bb21-0f90fb80ae2d",
                "kind": "page"
            },
            "title": "Test Page"
        }]
    })";

    TestPageListResponse resp;
    auto error = JSON::decode(json, resp);

    EXPECT_FALSE(error);
    EXPECT_EQ(1u, resp.items.size());
    EXPECT_STR_EQ("2f4c4190-65d7-81df-8d2c-c21646f11712", resp.items[0].id.c_str());
    EXPECT_STR_EQ("Test Page", resp.items[0].title.c_str());
    EXPECT_STR_EQ("/classic-emoji?path=test.pict", resp.items[0].emoji.c_str());
    EXPECT_STR_EQ("page", resp.items[0].parent.kind.c_str());
    EXPECT_STR_EQ("4f263970-7534-4c08-bb21-0f90fb80ae2d", resp.items[0].parent.id.c_str());
}

void test_real_pagelist_no_emoji() {
    // Some pages don't have an emoji field at all
    const char* json = R"({
        "items": [{
            "id": "1b2c4190-65d7-808e-a65f-c053a7af05e6",
            "parent": {
                "id": "4f263970-7534-4c08-bb21-0f90fb80ae2d",
                "kind": "page"
            },
            "title": "No Emoji Page"
        }]
    })";

    TestPageListResponse resp;
    auto error = JSON::decode(json, resp);

    EXPECT_FALSE(error);
    EXPECT_EQ(1u, resp.items.size());
    EXPECT_STR_EQ("1b2c4190-65d7-808e-a65f-c053a7af05e6", resp.items[0].id.c_str());
    EXPECT_STR_EQ("No Emoji Page", resp.items[0].title.c_str());
    EXPECT_TRUE(resp.items[0].emoji.empty());
}

void test_real_pagelist_no_title() {
    // Database entries sometimes don't have a title
    const char* json = R"({
        "items": [{
            "id": "1b2c4190-65d7-8063-9f96-e6850618f5d7",
            "parent": {
                "id": "1b2c4190-65d7-80e9-b812-c75287aed534",
                "kind": "database"
            }
        }]
    })";

    TestPageListResponse resp;
    auto error = JSON::decode(json, resp);

    EXPECT_FALSE(error);
    EXPECT_EQ(1u, resp.items.size());
    EXPECT_STR_EQ("1b2c4190-65d7-8063-9f96-e6850618f5d7", resp.items[0].id.c_str());
    EXPECT_TRUE(resp.items[0].title.empty());
    EXPECT_STR_EQ("database", resp.items[0].parent.kind.c_str());
}

void test_real_pagelist_multiple_items() {
    const char* json = R"({
        "hasMore": false,
        "items": [
            {
                "emoji": "/emoji1.pict",
                "id": "id-1",
                "parent": {"id": "parent-1", "kind": "page"},
                "title": "First"
            },
            {
                "id": "id-2",
                "parent": {"id": "parent-1", "kind": "page"},
                "title": "Second"
            },
            {
                "emoji": "/emoji3.pict",
                "id": "id-3",
                "parent": {"id": "parent-2", "kind": "database"},
                "title": "Third"
            }
        ],
        "totalCount": 3
    })";

    TestPageListResponse resp;
    auto error = JSON::decode(json, resp);

    EXPECT_FALSE(error);
    EXPECT_EQ(3u, resp.items.size());

    EXPECT_STR_EQ("id-1", resp.items[0].id.c_str());
    EXPECT_STR_EQ("First", resp.items[0].title.c_str());
    EXPECT_STR_EQ("/emoji1.pict", resp.items[0].emoji.c_str());

    EXPECT_STR_EQ("id-2", resp.items[1].id.c_str());
    EXPECT_STR_EQ("Second", resp.items[1].title.c_str());
    EXPECT_TRUE(resp.items[1].emoji.empty());

    EXPECT_STR_EQ("id-3", resp.items[2].id.c_str());
    EXPECT_STR_EQ("Third", resp.items[2].title.c_str());
    EXPECT_STR_EQ("database", resp.items[2].parent.kind.c_str());
}

void test_real_pagelist_escaped_chars() {
    // Test that escaped forward slashes work (server sends \/)
    const char* json = "{\"items\":[{\"emoji\":\"\\/classic-emoji?path=16x16\\/test.pict\",\"id\":\"test-id\",\"parent\":{\"id\":\"p-id\",\"kind\":\"page\"},\"title\":\"Test\"}]}";

    TestPageListResponse resp;
    auto error = JSON::decode(json, resp);

    EXPECT_FALSE(error);
    EXPECT_EQ(1u, resp.items.size());
    // After unescaping, \/ should become /
    EXPECT_STR_EQ("/classic-emoji?path=16x16/test.pict", resp.items[0].emoji.c_str());
}

// ============================================================================
// Run All Tests
// ============================================================================

void runCodableTests() {
    // Decode tests
    RUN_TEST(test_decode_simple, "codable: decode simple");
    RUN_TEST(test_decode_all_primitives, "codable: decode all primitives");
    RUN_TEST(test_decode_nested, "codable: decode nested");
    RUN_TEST(test_decode_string_array, "codable: decode string array");
    RUN_TEST(test_decode_int_array, "codable: decode int array");
    RUN_TEST(test_decode_struct_array, "codable: decode struct array");
    RUN_TEST(test_decode_optional_present, "codable: optional present");
    RUN_TEST(test_decode_optional_missing, "codable: optional missing");

    // Error tests
    RUN_TEST(test_error_missing_field, "codable: error missing field");
    RUN_TEST(test_error_type_mismatch, "codable: error type mismatch");
    RUN_TEST(test_error_invalid_json, "codable: error invalid JSON");
    RUN_TEST(test_error_nested_missing, "codable: error nested missing");

    // Encode tests
    RUN_TEST(test_encode_simple, "codable: encode simple");
    RUN_TEST(test_encode_nested, "codable: encode nested");
    RUN_TEST(test_encode_arrays, "codable: encode arrays");
    RUN_TEST(test_encode_optional, "codable: encode optional");
    RUN_TEST(test_encode_optional_missing, "codable: encode optional missing");

    // Round-trip tests
    RUN_TEST(test_roundtrip_simple, "codable: roundtrip simple");
    RUN_TEST(test_roundtrip_nested, "codable: roundtrip nested");
    RUN_TEST(test_roundtrip_all_primitives, "codable: roundtrip all primitives");

    // Real-world API response tests
    RUN_TEST(test_real_pagelist_single_item, "api: pagelist single item");
    RUN_TEST(test_real_pagelist_no_emoji, "api: pagelist no emoji");
    RUN_TEST(test_real_pagelist_no_title, "api: pagelist no title");
    RUN_TEST(test_real_pagelist_multiple_items, "api: pagelist multiple items");
    RUN_TEST(test_real_pagelist_escaped_chars, "api: pagelist escaped chars");
}
