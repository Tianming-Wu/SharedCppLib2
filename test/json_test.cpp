/*
    JSON module tests for SharedCppLib2.
*/

#include <iostream>
#include <string>
#include <vector>
#include <cmath>

#include <json.hpp>

static int g_failed = 0;
static int g_total = 0;

static void check(const char* name, bool cond, const std::string& detail = "")
{
    ++g_total;
    if (cond) {
        std::cout << "[PASS] " << name << std::endl;
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << name;
        if (!detail.empty()) std::cerr << " — " << detail;
        std::cerr << std::endl;
    }
}

#define EXPECT_TRUE(cond)  check(#cond, (cond))
#define EXPECT_FALSE(cond) check(#cond, !(cond))
#define EXPECT_EQ(a, b)    check(#a " == " #b, (a) == (b), std::to_string(a) + " != " + std::to_string(b))
#define EXPECT_STREQ(a, b) check(#a " == " #b, (a) == (b), std::string(a) + " != " + std::string(b))

// ============================================================
//  Basic type parsing
// ============================================================
void test_parse_null()
{
    auto j = scl2::json::fromString("null");
    EXPECT_TRUE(j.is_null());
}

void test_parse_bool_true()
{
    auto j = scl2::json::fromString("true");
    EXPECT_TRUE(j.is_bool());
    EXPECT_TRUE(j.as_bool());
}

void test_parse_bool_false()
{
    auto j = scl2::json::fromString("false");
    EXPECT_TRUE(j.is_bool());
    EXPECT_FALSE(j.as_bool());
}

void test_parse_integer()
{
    auto j = scl2::json::fromString("42");
    EXPECT_TRUE(j.is_int());
    EXPECT_EQ(j.as_int(), 42);
}

void test_parse_negative_integer()
{
    auto j = scl2::json::fromString("-17");
    EXPECT_TRUE(j.is_int());
    EXPECT_EQ(j.as_int(), -17);
}

void test_parse_zero()
{
    auto j = scl2::json::fromString("0");
    EXPECT_TRUE(j.is_int());
    EXPECT_EQ(j.as_int(), 0);
}

void test_parse_double()
{
    auto j = scl2::json::fromString("3.14");
    EXPECT_TRUE(j.is_double());
    EXPECT_TRUE(std::fabs(j.as_double() - 3.14) < 0.001);
}

void test_parse_exponent()
{
    auto j = scl2::json::fromString("1.5e3");
    EXPECT_TRUE(j.is_double());
    EXPECT_TRUE(std::fabs(j.as_double() - 1500.0) < 0.001);
}

void test_parse_negative_exponent()
{
    auto j = scl2::json::fromString("2e-2");
    EXPECT_TRUE(j.is_double());
    EXPECT_TRUE(std::fabs(j.as_double() - 0.02) < 0.001);
}

void test_parse_string_simple()
{
    auto j = scl2::json::fromString("\"hello\"");
    EXPECT_TRUE(j.is_string());
    EXPECT_STREQ(j.as_string(), "hello");
}

void test_parse_string_escaped()
{
    auto j = scl2::json::fromString("\"line1\\nline2\\tindented\"");
    EXPECT_TRUE(j.is_string());
    EXPECT_STREQ(j.as_string(), "line1\nline2\tindented");
}

void test_parse_string_with_spaces()
{
    auto j = scl2::json::fromString("\"hello world\"");
    EXPECT_TRUE(j.is_string());
    EXPECT_STREQ(j.as_string(), "hello world");
}

void test_parse_string_unicode()
{
    auto j = scl2::json::fromString("\"\\u0041\\u0042\"");
    EXPECT_TRUE(j.is_string());
    EXPECT_STREQ(j.as_string(), "AB");
}

// ============================================================
//  Array parsing
// ============================================================
void test_parse_empty_array()
{
    auto j = scl2::json::fromString("[]");
    EXPECT_TRUE(j.is_array());
    EXPECT_EQ(j.array_size(), 0);
}

void test_parse_simple_array()
{
    auto j = scl2::json::fromString("[1, 2, 3]");
    EXPECT_TRUE(j.is_array());
    EXPECT_EQ(j.array_size(), 3);
    EXPECT_TRUE(j[0].is_int() && j[0].as_int() == 1);
    EXPECT_TRUE(j[1].is_int() && j[1].as_int() == 2);
    EXPECT_TRUE(j[2].is_int() && j[2].as_int() == 3);
}

void test_parse_mixed_array()
{
    auto j = scl2::json::fromString("[1, true, null, \"hi\"]");
    EXPECT_TRUE(j.is_array());
    EXPECT_EQ(j.array_size(), 4);
    EXPECT_TRUE(j[0].is_int());
    EXPECT_TRUE(j[1].is_bool());
    EXPECT_TRUE(j[2].is_null());
    EXPECT_TRUE(j[3].is_string());
}

void test_parse_nested_array()
{
    auto j = scl2::json::fromString("[[1, 2], [3, 4]]");
    EXPECT_TRUE(j.is_array());
    EXPECT_EQ(j.array_size(), 2);
    EXPECT_TRUE(j[0].is_array());
    EXPECT_EQ(j[0].array_size(), 2);
    EXPECT_EQ(j[1].array_size(), 2);
}

// ============================================================
//  Object parsing
// ============================================================
void test_parse_empty_object()
{
    auto j = scl2::json::fromString("{}");
    EXPECT_TRUE(j.is_object());
    EXPECT_EQ(j.object_size(), 0);
}

void test_parse_simple_object()
{
    auto j = scl2::json::fromString("{\"name\": \"Alice\", \"age\": 30}");
    EXPECT_TRUE(j.is_object());
    EXPECT_EQ(j.object_size(), 2);
    EXPECT_TRUE(j.has_key("name"));
    EXPECT_TRUE(j.has_key("age"));
    EXPECT_STREQ(j["name"].as_string(), "Alice");
    EXPECT_EQ(j["age"].as_int(), 30);
}

void test_parse_nested_object()
{
    auto j = scl2::json::fromString(
        "{\"person\": {\"name\": \"Bob\", \"scores\": [95, 87, 92]}}"
    );
    EXPECT_TRUE(j.is_object());
    EXPECT_TRUE(j["person"].is_object());
    EXPECT_STREQ(j["person"]["name"].as_string(), "Bob");
    EXPECT_TRUE(j["person"]["scores"].is_array());
    EXPECT_EQ(j["person"]["scores"][0].as_int(), 95);
}

// ============================================================
//  Error cases — should throw
// ============================================================
void test_reject_leading_zero()
{
    bool threw = false;
    try { scl2::json::fromString("007"); }
    catch (...) { threw = true; }
    EXPECT_TRUE(threw);
}

void test_reject_empty()
{
    bool threw = false;
    try { scl2::json::fromString(""); }
    catch (...) { threw = true; }
    EXPECT_TRUE(threw);
}

// ============================================================
//  Export / round-trip
// ============================================================
void test_roundtrip_simple()
{
    std::string input = "{\"key\": \"value\"}";
    auto j = scl2::json::fromString(input);
    std::string output = j.toCompactString();
    auto j2 = scl2::json::fromString(output);
    EXPECT_TRUE(j2.is_object());
    EXPECT_STREQ(j2["key"].as_string(), "value");
}

void test_roundtrip_numbers()
{
    auto j = scl2::json::fromString("[1, 2.5, -3, 1e10]");
    std::string output = j.toCompactString();
    auto j2 = scl2::json::fromString(output);
    EXPECT_EQ(j2.array_size(), 4);
}

// ============================================================
//  Extensions (only when SCL2_JSON_ENABLE_EXTENSIONS is defined)
// ============================================================
#ifdef SCL2_JSON_ENABLE_EXTENSIONS
void test_extension_base64()
{
    auto j = scl2::json::fromString("\"base64:SGVsbG8=\"");
    EXPECT_TRUE(j.is_bytearray());
    // Compare hex to avoid null-terminator issues in toStdString()
    EXPECT_STREQ(j.as_bytearray().toHex(), "48656c6c6f");
}

void test_extension_data_uri()
{
    auto j = scl2::json::fromString("\"data:;base64,SGVsbG8=\"");
    EXPECT_TRUE(j.is_data_uri());
    EXPECT_STREQ(j.as_data_uri().data().toHex(), "48656c6c6f");
}

void test_extension_roundtrip()
{
    std::string input = "{\"binary\": \"base64:SGVsbG8=\"}";
    auto j = scl2::json::fromString(input);
    EXPECT_TRUE(j["binary"].is_bytearray());
    std::string output = j.toCompactString();
    auto j2 = scl2::json::fromString(output);
    EXPECT_TRUE(j2["binary"].is_bytearray());
}
#endif

// ============================================================
//  JSON Pointer
// ============================================================
void test_pointer_root()
{
    scl2::json_value doc = scl2::json::fromString("42");
    scl2::json_pointer ptr("");
    EXPECT_EQ(ptr.apply(doc).as_int(), 42);
}

void test_pointer_navigate_object()
{
    auto doc = scl2::json::fromString("{\"a\":{\"b\": 99}}");
    scl2::json_pointer ptr("/a/b");
    EXPECT_EQ(ptr.apply(doc).as_int(), 99);
}

void test_pointer_navigate_array()
{
    auto doc = scl2::json::fromString("[10, 20, 30]");
    scl2::json_pointer ptr("/1");
    EXPECT_EQ(ptr.apply(doc).as_int(), 20);
}

void test_pointer_auto_create_from_null_root_object()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/key");
    ptr.apply(doc) = scl2::json_value(42);
    EXPECT_TRUE(doc.is_object());
    EXPECT_EQ(doc["key"].as_int(), 42);
}

void test_pointer_auto_create_from_null_root_array()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/0");
    ptr.apply(doc) = scl2::json_value(99);
    EXPECT_TRUE(doc.is_array());
    EXPECT_EQ(doc[0].as_int(), 99);
}

void test_pointer_auto_create_intermediate_objects()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/a/b/c");
    ptr.apply(doc) = scl2::json_value("hello");
    EXPECT_TRUE(doc.is_object());
    EXPECT_TRUE(doc["a"].is_object());
    EXPECT_TRUE(doc["a"]["b"].is_object());
    EXPECT_STREQ(doc["a"]["b"]["c"].as_string(), "hello");
}

void test_pointer_auto_create_array_indices()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/0/1/2");
    ptr.apply(doc) = scl2::json_value(7);
    EXPECT_TRUE(doc.is_array());
    EXPECT_EQ(doc.array_size(), (size_t)1);
    EXPECT_TRUE(doc[0].is_array());
    EXPECT_EQ(doc[0].array_size(), (size_t)2);
    EXPECT_TRUE(doc[0][1].is_array());
    EXPECT_EQ(doc[0][1][2].as_int(), 7);
}

void test_pointer_auto_create_mixed()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/items/0/name");
    ptr.apply(doc) = scl2::json_value("Alice");
    EXPECT_TRUE(doc.is_object());
    EXPECT_TRUE(doc["items"].is_array());
    EXPECT_EQ(doc["items"].array_size(), (size_t)1);
    EXPECT_TRUE(doc["items"][0].is_object());
    EXPECT_STREQ(doc["items"][0]["name"].as_string(), "Alice");
}

void test_pointer_auto_create_existing_null()
{
    auto doc = scl2::json::fromString("{\"a\": null}");
    scl2::json_pointer ptr("/a/b");
    ptr.apply(doc) = scl2::json_value(true);
    EXPECT_TRUE(doc["a"].is_object());
    EXPECT_TRUE(doc["a"]["b"].as_bool());
}

void test_pointer_auto_create_array_expand()
{
    scl2::json_value doc(nullptr);
    scl2::json_pointer ptr("/3");
    ptr.apply(doc) = scl2::json_value(100);
    EXPECT_EQ(doc.array_size(), (size_t)4);
    EXPECT_TRUE(doc[0].is_null());
    EXPECT_TRUE(doc[1].is_null());
    EXPECT_TRUE(doc[2].is_null());
    EXPECT_EQ(doc[3].as_int(), 100);
}

void test_pointer_at_auto_create()
{
    scl2::json_value doc(nullptr);
    doc.at_path(scl2::json_pointer("/x/y")) = scl2::json_value(3.14);
    EXPECT_TRUE(doc["x"].is_object());
    EXPECT_TRUE(doc["x"]["y"].is_double());
}

void test_pointer_contains_root()
{
    auto doc = scl2::json::fromString("42");
    scl2::json_pointer ptr("");
    EXPECT_TRUE(ptr.contains(doc));
}

void test_pointer_contains_true()
{
    auto doc = scl2::json::fromString("{\"a\":{\"b\": 99}}");
    scl2::json_pointer ptr("/a/b");
    EXPECT_TRUE(ptr.contains(doc));
}

void test_pointer_contains_false_missing_key()
{
    auto doc = scl2::json::fromString("{\"a\":{}}");
    scl2::json_pointer ptr("/a/b");
    EXPECT_FALSE(ptr.contains(doc));
}

void test_pointer_contains_false_oob()
{
    auto doc = scl2::json::fromString("[1, 2]");
    scl2::json_pointer ptr("/5");
    EXPECT_FALSE(ptr.contains(doc));
}

void test_pointer_contains_false_scalar()
{
    auto doc = scl2::json::fromString("42");
    scl2::json_pointer ptr("/key");
    EXPECT_FALSE(ptr.contains(doc));
}

void test_pointer_contains_array()
{
    auto doc = scl2::json::fromString("[10, 20, 30]");
    scl2::json_pointer ptr("/1");
    EXPECT_TRUE(ptr.contains(doc));
}

// ============================================================
//  Main
// ============================================================
int main()
{
    test_parse_null();
    test_parse_bool_true();
    test_parse_bool_false();
    test_parse_integer();
    test_parse_negative_integer();
    test_parse_zero();
    test_parse_double();
    test_parse_exponent();
    test_parse_negative_exponent();
    test_parse_string_simple();
    test_parse_string_escaped();
    test_parse_string_with_spaces();
    test_parse_string_unicode();
    test_parse_empty_array();
    test_parse_simple_array();
    test_parse_mixed_array();
    test_parse_nested_array();
    test_parse_empty_object();
    test_parse_simple_object();
    test_parse_nested_object();
    test_reject_leading_zero();
    test_reject_empty();
    test_roundtrip_simple();
    test_roundtrip_numbers();

    // JSON Pointer
    test_pointer_root();
    test_pointer_navigate_object();
    test_pointer_navigate_array();
    test_pointer_auto_create_from_null_root_object();
    test_pointer_auto_create_from_null_root_array();
    test_pointer_auto_create_intermediate_objects();
    test_pointer_auto_create_array_indices();
    test_pointer_auto_create_mixed();
    test_pointer_auto_create_existing_null();
    test_pointer_auto_create_array_expand();
    test_pointer_at_auto_create();
    test_pointer_contains_root();
    test_pointer_contains_true();
    test_pointer_contains_false_missing_key();
    test_pointer_contains_false_oob();
    test_pointer_contains_false_scalar();
    test_pointer_contains_array();

#ifdef SCL2_JSON_ENABLE_EXTENSIONS
    test_extension_base64();
    test_extension_data_uri();
    test_extension_roundtrip();
#endif

    std::cout << "\nResults: " << (g_total - g_failed) << "/" << g_total << " passed";
    if (g_failed > 0) std::cout << " (" << g_failed << " failed)";
    std::cout << std::endl;

    return g_failed == 0 ? 0 : 1;
}
