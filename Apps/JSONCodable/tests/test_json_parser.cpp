#include "TestFramework.h"
#include "JSONParser.h"
#include "JSONSerializer.h"
#include <cmath>
#include <cstring>

// ============================================================================
// Null/Bool Tests
// ============================================================================

void test_parse_null() {
    auto result = JSON::parse("null");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNull());
}

void test_parse_true() {
    auto result = JSON::parse("true");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isBool());
    EXPECT_TRUE(result.value.boolValue);
}

void test_parse_false() {
    auto result = JSON::parse("false");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isBool());
    EXPECT_FALSE(result.value.boolValue);
}

// ============================================================================
// Number Tests
// ============================================================================

void test_parse_integer() {
    auto result = JSON::parse("42");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    EXPECT_EQ(42.0, result.value.numberValue);
}

void test_parse_negative() {
    auto result = JSON::parse("-17");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    EXPECT_EQ(-17.0, result.value.numberValue);
}

void test_parse_zero() {
    auto result = JSON::parse("0");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    EXPECT_EQ(0.0, result.value.numberValue);
}

void test_parse_decimal() {
    auto result = JSON::parse("3.14159");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    // Check within tolerance
    double diff = std::fabs(result.value.numberValue - 3.14159);
    EXPECT_TRUE(diff < 0.00001);
}

void test_parse_exponent() {
    auto result = JSON::parse("1e10");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    EXPECT_EQ(1e10, result.value.numberValue);
}

void test_parse_negative_exponent() {
    auto result = JSON::parse("5e-3");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    double diff = std::fabs(result.value.numberValue - 0.005);
    EXPECT_TRUE(diff < 0.0001);
}

void test_parse_full_number() {
    auto result = JSON::parse("-123.456e+2");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isNumber());
    double diff = std::fabs(result.value.numberValue - (-12345.6));
    EXPECT_TRUE(diff < 0.01);
}

// ============================================================================
// String Tests
// ============================================================================

void test_parse_empty_string() {
    auto result = JSON::parse("\"\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("", result.value.stringValue);
}

void test_parse_simple_string() {
    auto result = JSON::parse("\"hello world\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("hello world", result.value.stringValue);
}

void test_parse_escape_quotes() {
    auto result = JSON::parse("\"say \\\"hello\\\"\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("say \"hello\"", result.value.stringValue);
}

void test_parse_escape_backslash() {
    auto result = JSON::parse("\"path\\\\to\\\\file\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("path\\to\\file", result.value.stringValue);
}

void test_parse_escape_newline() {
    auto result = JSON::parse("\"line1\\nline2\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("line1\nline2", result.value.stringValue);
}

void test_parse_escape_tab() {
    auto result = JSON::parse("\"col1\\tcol2\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("col1\tcol2", result.value.stringValue);
}

void test_parse_all_escapes() {
    auto result = JSON::parse("\"\\b\\f\\n\\r\\t\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("\b\f\n\r\t", result.value.stringValue);
}

void test_parse_unicode_escape() {
    // \u0041 = 'A'
    auto result = JSON::parse("\"\\u0041\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("A", result.value.stringValue);
}

void test_parse_unicode_multibyte() {
    // \u00E9 = e with acute accent, 0x8E in Mac OS Roman
    auto result = JSON::parse("\"caf\\u00e9\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("caf\x8E", result.value.stringValue);
}

void test_parse_utf8_to_mac_roman() {
    // Raw UTF-8 \u201C \u2014 \u2026 \u201D become Mac OS Roman bytes.
    auto result = JSON::parse("\"\xE2\x80\x9CHi\xE2\x80\x94there\xE2\x80\xA6\xE2\x80\x9D\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_STR_EQ("\xD2Hi\xD1there\xC9\xD3", result.value.stringValue);
}

void test_parse_unicode_surrogate_pair() {
    // \uD83D\uDE00 = U+1F600 (grinning face emoji), which Mac OS Roman can't show
    auto result = JSON::parse("\"\\uD83D\\uDE00\"");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isString());
    EXPECT_STR_EQ("?", result.value.stringValue);
}

void test_serialize_mac_roman_as_utf8() {
    JSON::Value value = JSON::Value::string("caf\x8E \xD2ok\xD3");
    std::string json = JSON::serialize(value);
    EXPECT_STR_EQ("\"caf\xC3\xA9 \xE2\x80\x9Cok\xE2\x80\x9D\"", json.c_str());
}

// ============================================================================
// Array Tests
// ============================================================================

void test_parse_empty_array() {
    auto result = JSON::parse("[]");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isArray());
    EXPECT_EQ(0u, result.value.size());
}

void test_parse_number_array() {
    auto result = JSON::parse("[1, 2, 3]");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isArray());
    EXPECT_EQ(3u, result.value.size());
    EXPECT_EQ(1.0, result.value.at(0)->numberValue);
    EXPECT_EQ(2.0, result.value.at(1)->numberValue);
    EXPECT_EQ(3.0, result.value.at(2)->numberValue);
}

void test_parse_mixed_array() {
    auto result = JSON::parse("[1, \"two\", true, null]");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isArray());
    EXPECT_EQ(4u, result.value.size());
    EXPECT_TRUE(result.value.at(0)->isNumber());
    EXPECT_TRUE(result.value.at(1)->isString());
    EXPECT_TRUE(result.value.at(2)->isBool());
    EXPECT_TRUE(result.value.at(3)->isNull());
}

void test_parse_nested_array() {
    auto result = JSON::parse("[[1, 2], [3, 4]]");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isArray());
    EXPECT_EQ(2u, result.value.size());
    EXPECT_TRUE(result.value.at(0)->isArray());
    EXPECT_EQ(2u, result.value.at(0)->size());
}

// ============================================================================
// Object Tests
// ============================================================================

void test_parse_empty_object() {
    auto result = JSON::parse("{}");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());
    EXPECT_EQ(0u, result.value.size());
}

void test_parse_simple_object() {
    auto result = JSON::parse("{\"name\": \"Alice\", \"age\": 30}");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());
    EXPECT_EQ(2u, result.value.size());

    auto* name = result.value.get("name");
    EXPECT_TRUE(name != nullptr);
    EXPECT_STR_EQ("Alice", name->stringValue);

    auto* age = result.value.get("age");
    EXPECT_TRUE(age != nullptr);
    EXPECT_EQ(30.0, age->numberValue);
}

void test_parse_nested_object() {
    auto result = JSON::parse("{\"person\": {\"name\": \"Bob\"}}");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());

    auto* person = result.value.get("person");
    EXPECT_TRUE(person != nullptr);
    EXPECT_TRUE(person->isObject());

    auto* name = person->get("name");
    EXPECT_TRUE(name != nullptr);
    EXPECT_STR_EQ("Bob", name->stringValue);
}

void test_parse_object_with_array() {
    auto result = JSON::parse("{\"items\": [1, 2, 3]}");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());

    auto* items = result.value.get("items");
    EXPECT_TRUE(items != nullptr);
    EXPECT_TRUE(items->isArray());
    EXPECT_EQ(3u, items->size());
}

// ============================================================================
// Whitespace Tests
// ============================================================================

void test_parse_with_whitespace() {
    auto result = JSON::parse("  {  \"a\"  :  1  }  ");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());
    auto* a = result.value.get("a");
    EXPECT_TRUE(a != nullptr);
    EXPECT_EQ(1.0, a->numberValue);
}

void test_parse_with_newlines() {
    auto result = JSON::parse("{\n  \"a\": 1,\n  \"b\": 2\n}");
    EXPECT_FALSE(result.hasError());
    EXPECT_TRUE(result.value.isObject());
    EXPECT_EQ(2u, result.value.size());
}

// ============================================================================
// Error Tests
// ============================================================================

void test_error_empty_input() {
    auto result = JSON::parse("");
    EXPECT_TRUE(result.hasError());
}

void test_error_invalid_value() {
    auto result = JSON::parse("xyz");
    EXPECT_TRUE(result.hasError());
}

void test_error_unterminated_string() {
    auto result = JSON::parse("\"hello");
    EXPECT_TRUE(result.hasError());
}

void test_error_invalid_escape() {
    auto result = JSON::parse("\"\\x\"");
    EXPECT_TRUE(result.hasError());
}

void test_error_trailing_comma_array() {
    auto result = JSON::parse("[1, 2,]");
    EXPECT_TRUE(result.hasError());
}

void test_error_trailing_comma_object() {
    auto result = JSON::parse("{\"a\": 1,}");
    EXPECT_TRUE(result.hasError());
}

void test_error_missing_colon() {
    auto result = JSON::parse("{\"a\" 1}");
    EXPECT_TRUE(result.hasError());
}

void test_error_trailing_content() {
    auto result = JSON::parse("123 456");
    EXPECT_TRUE(result.hasError());
}

// ============================================================================
// Serializer Tests
// ============================================================================

void test_serialize_null() {
    auto json = JSON::serialize(JSON::Value::null());
    EXPECT_STR_EQ("null", json.c_str());
}

void test_serialize_bool() {
    auto jsonTrue = JSON::serialize(JSON::Value::boolean(true));
    EXPECT_STR_EQ("true", jsonTrue.c_str());

    auto jsonFalse = JSON::serialize(JSON::Value::boolean(false));
    EXPECT_STR_EQ("false", jsonFalse.c_str());
}

void test_serialize_number() {
    auto json = JSON::serialize(JSON::Value::number(42));
    EXPECT_STR_EQ("42", json.c_str());
}

void test_serialize_decimal() {
    auto json = JSON::serialize(JSON::Value::number(3.14));
    // Should contain "3.14"
    EXPECT_TRUE(json.find("3.14") != std::string::npos);
}

void test_serialize_string() {
    auto json = JSON::serialize(JSON::Value::string("hello"));
    EXPECT_STR_EQ("\"hello\"", json.c_str());
}

void test_serialize_string_escapes() {
    auto json = JSON::serialize(JSON::Value::string("line1\nline2"));
    EXPECT_STR_EQ("\"line1\\nline2\"", json.c_str());
}

void test_serialize_array() {
    auto arr = JSON::Value::array();
    arr.push(new JSON::Value(JSON::Value::number(1)));
    arr.push(new JSON::Value(JSON::Value::number(2)));
    arr.push(new JSON::Value(JSON::Value::number(3)));

    auto json = JSON::serialize(arr);
    EXPECT_STR_EQ("[1,2,3]", json.c_str());
}

void test_serialize_object() {
    auto obj = JSON::Value::object();
    obj.set("a", new JSON::Value(JSON::Value::number(1)));

    auto json = JSON::serialize(obj);
    EXPECT_STR_EQ("{\"a\":1}", json.c_str());
}

// ============================================================================
// Round-Trip Tests
// ============================================================================

void test_roundtrip_complex() {
    const char* original = "{\"name\":\"test\",\"values\":[1,2,3],\"nested\":{\"flag\":true}}";

    auto parsed = JSON::parse(original);
    EXPECT_FALSE(parsed.hasError());

    auto serialized = JSON::serialize(parsed.value);
    // Note: order may differ due to linked list insertion order
    // Just verify it parses back correctly
    auto reparsed = JSON::parse(serialized);
    EXPECT_FALSE(reparsed.hasError());

    // Verify the values are correct
    auto* name = reparsed.value.get("name");
    EXPECT_TRUE(name != nullptr);
    EXPECT_STR_EQ("test", name->stringValue);

    auto* nested = reparsed.value.get("nested");
    EXPECT_TRUE(nested != nullptr);
    EXPECT_TRUE(nested->isObject());
}

// ============================================================================
// Run All Tests
// ============================================================================

void runParserTests() {
    // Null/Bool
    RUN_TEST(test_parse_null, "parse: null");
    RUN_TEST(test_parse_true, "parse: true");
    RUN_TEST(test_parse_false, "parse: false");

    // Numbers
    RUN_TEST(test_parse_integer, "parse: integer");
    RUN_TEST(test_parse_negative, "parse: negative number");
    RUN_TEST(test_parse_zero, "parse: zero");
    RUN_TEST(test_parse_decimal, "parse: decimal");
    RUN_TEST(test_parse_exponent, "parse: exponent");
    RUN_TEST(test_parse_negative_exponent, "parse: negative exponent");
    RUN_TEST(test_parse_full_number, "parse: full number format");

    // Strings
    RUN_TEST(test_parse_empty_string, "parse: empty string");
    RUN_TEST(test_parse_simple_string, "parse: simple string");
    RUN_TEST(test_parse_escape_quotes, "parse: escape quotes");
    RUN_TEST(test_parse_escape_backslash, "parse: escape backslash");
    RUN_TEST(test_parse_escape_newline, "parse: escape newline");
    RUN_TEST(test_parse_escape_tab, "parse: escape tab");
    RUN_TEST(test_parse_all_escapes, "parse: all escape sequences");
    RUN_TEST(test_parse_unicode_escape, "parse: unicode escape");
    RUN_TEST(test_parse_unicode_multibyte, "parse: unicode multibyte");
    RUN_TEST(test_parse_unicode_surrogate_pair, "parse: unicode surrogate pair");
    RUN_TEST(test_parse_utf8_to_mac_roman, "parse: UTF-8 to Mac OS Roman");
    RUN_TEST(test_serialize_mac_roman_as_utf8, "serialize: Mac OS Roman as UTF-8");

    // Arrays
    RUN_TEST(test_parse_empty_array, "parse: empty array");
    RUN_TEST(test_parse_number_array, "parse: number array");
    RUN_TEST(test_parse_mixed_array, "parse: mixed array");
    RUN_TEST(test_parse_nested_array, "parse: nested array");

    // Objects
    RUN_TEST(test_parse_empty_object, "parse: empty object");
    RUN_TEST(test_parse_simple_object, "parse: simple object");
    RUN_TEST(test_parse_nested_object, "parse: nested object");
    RUN_TEST(test_parse_object_with_array, "parse: object with array");

    // Whitespace
    RUN_TEST(test_parse_with_whitespace, "parse: with whitespace");
    RUN_TEST(test_parse_with_newlines, "parse: with newlines");

    // Errors
    RUN_TEST(test_error_empty_input, "error: empty input");
    RUN_TEST(test_error_invalid_value, "error: invalid value");
    RUN_TEST(test_error_unterminated_string, "error: unterminated string");
    RUN_TEST(test_error_invalid_escape, "error: invalid escape");
    RUN_TEST(test_error_trailing_comma_array, "error: trailing comma array");
    RUN_TEST(test_error_trailing_comma_object, "error: trailing comma object");
    RUN_TEST(test_error_missing_colon, "error: missing colon");
    RUN_TEST(test_error_trailing_content, "error: trailing content");

    // Serializer
    RUN_TEST(test_serialize_null, "serialize: null");
    RUN_TEST(test_serialize_bool, "serialize: bool");
    RUN_TEST(test_serialize_number, "serialize: number");
    RUN_TEST(test_serialize_decimal, "serialize: decimal");
    RUN_TEST(test_serialize_string, "serialize: string");
    RUN_TEST(test_serialize_string_escapes, "serialize: string escapes");
    RUN_TEST(test_serialize_array, "serialize: array");
    RUN_TEST(test_serialize_object, "serialize: object");

    // Round-trip
    RUN_TEST(test_roundtrip_complex, "roundtrip: complex");
}
