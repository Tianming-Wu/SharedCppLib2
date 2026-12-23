/*
    YAML module tests for SharedCppLib2.
*/

#include <iostream>
#include <string>
#include <vector>
#include <sstream>

#include <yaml.hpp>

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
        if (!detail.empty()) std::cerr << " -- " << detail;
        std::cerr << std::endl;
    }
}

// ============================================================
//  Basic scalar parsing
// ============================================================
void test_parse_null()
{
    auto doc = scl2::yaml::document::fromString("null");
    check("null", doc.is_null());
}

void test_parse_bool()
{
    auto doc = scl2::yaml::document::fromString("true");
    check("bool true", doc.is_bool() && doc.as_bool());
}

void test_parse_integer()
{
    auto doc = scl2::yaml::document::fromString("42");
    check("int 42", doc.is_int() && doc.as_int() == 42);
}

void test_parse_double()
{
    auto doc = scl2::yaml::document::fromString("3.14");
    check("double 3.14", doc.is_double());
}

void test_parse_string_unquoted()
{
    auto doc = scl2::yaml::document::fromString("hello");
    check("string hello", doc.is_string() && doc.as_string() == "hello");
}

void test_parse_string_quoted()
{
    auto doc = scl2::yaml::document::fromString("\"hello world\"");
    check("quoted string", doc.is_string() && doc.as_string() == "hello world");
}

void test_parse_quoted_force_string()
{
    auto doc = scl2::yaml::document::fromString("\"42\"");
    check("quoted '42' = string", doc.is_string() && doc.as_string() == "42");
}

// ============================================================
//  Simple mapping
// ============================================================
void test_parse_simple_map()
{
    auto doc = scl2::yaml::document::fromString(
        "name: Alice\n"
        "age: 30\n"
    );
    check("map is object", doc.is_object());
    check("map has name", doc.has_key("name") && doc["name"].as_string() == "Alice");
    check("map has age", doc.has_key("age") && doc["age"].as_int() == 30);
}

// ============================================================
//  Simple sequence
// ============================================================
void test_parse_simple_seq()
{
    auto doc = scl2::yaml::document::fromString(
        "- Alice\n"
        "- Bob\n"
        "- Carol\n"
    );
    check("seq is array", doc.is_array());
    check("seq size 3", doc.array_size() == 3);
    check("seq[0] = Alice", doc[0].as_string() == "Alice");
    check("seq[2] = Carol", doc[2].as_string() == "Carol");
}

// ============================================================
//  Nested structures
// ============================================================
void test_parse_nested()
{
    auto doc = scl2::yaml::document::fromString(
        "person:\n"
        "  name: Bob\n"
        "  scores:\n"
        "    - 95\n"
        "    - 87\n"
        "    - 92\n"
    );
    check("root is object", doc.is_object());
    auto& person = doc["person"];
    check("person is object", person.is_object());
    check("person.name = Bob", person["name"].as_string() == "Bob");
    auto& scores = person["scores"];
    check("scores is array", scores.is_array());
    check("scores size 3", scores.array_size() == 3);
    check("scores[1] = 87", scores[1].as_int() == 87);
}

// ============================================================
//  Compact syntax: - key: value
// ============================================================
void test_parse_compact_seq_map()
{
    auto doc = scl2::yaml::document::fromString(
        "people:\n"
        "  - name: Alice\n"
        "    age: 25\n"
        "  - name: Bob\n"
        "    age: 30\n"
    );
    check("people is array", doc["people"].is_array());
    check("people[0].name = Alice", doc["people"][0]["name"].as_string() == "Alice");
    check("people[1].age = 30", doc["people"][1]["age"].as_int() == 30);
}

// ============================================================
//  Comments
// ============================================================
void test_comments()
{
    auto doc = scl2::yaml::document::fromString(
        "# comment line\n"
        "key: value  # inline comment\n"
    );
    check("comment ignored", doc.is_object() && doc["key"].as_string() == "value");
}

// ============================================================
//  YAML-specific bool forms
// ============================================================
void test_yaml_bool_forms()
{
    auto yes_doc = scl2::yaml::document::fromString("yes");
    auto no_doc  = scl2::yaml::document::fromString("no");
    auto on_doc  = scl2::yaml::document::fromString("on");
    auto off_doc = scl2::yaml::document::fromString("off");
    check("yes = true", yes_doc.as_bool());
    check("no = false", !no_doc.as_bool());
    check("on = true", on_doc.as_bool());
    check("off = false", !off_doc.as_bool());
}

// ============================================================
//  Export tests
// ============================================================
void test_export_scalars()
{
    auto doc = scl2::yaml::document::fromString("null");
    std::string yaml = doc.toString();
    check("export null", yaml == "null", yaml);

    doc["key"] = true;
    yaml = doc.toString();
    check("export bool", yaml.find("key: true") != std::string::npos, yaml);
}

void test_export_simple_map()
{
    auto doc = scl2::yaml::document::fromString("name: Alice\nage: 30\n");
    std::string yaml = doc.toString();
    check("export map name", yaml.find("name: Alice") != std::string::npos, yaml);
    check("export map age", yaml.find("age: 30") != std::string::npos, yaml);
}

void test_export_simple_seq()
{
    auto doc = scl2::yaml::document::fromString("- Alice\n- Bob\n- Carol\n");
    std::string yaml = doc.toString();
    check("export seq - Alice", yaml.find("- Alice") != std::string::npos, yaml);
    check("export seq - Carol", yaml.find("- Carol") != std::string::npos, yaml);
}

void test_export_nested()
{
    auto doc = scl2::yaml::document::fromString(
        "person:\n"
        "  name: Bob\n"
        "  scores:\n"
        "    - 95\n"
        "    - 87\n"
    );
    std::string yaml = doc.toString();
    check("export nested person", yaml.find("person:") != std::string::npos, yaml);
    check("export nested name", yaml.find("  name: Bob") != std::string::npos, yaml);
    check("export nested scores", yaml.find("  scores:") != std::string::npos, yaml);
    check("export nested - 95", yaml.find("    - 95") != std::string::npos, yaml);
}

void test_export_roundtrip()
{
    std::string input =
        "name: Alice\n"
        "age: 30\n"
        "scores:\n"
        "  - 95\n"
        "  - 87\n";
    auto doc = scl2::yaml::document::fromString(input);
    std::string yaml = doc.toString();
    auto doc2 = scl2::yaml::document::fromString(yaml);
    check("roundtrip name", doc2["name"].as_string() == "Alice");
    check("roundtrip age", doc2["age"].as_int() == 30);
    check("roundtrip scores[0]", doc2["scores"][0].as_int() == 95);
}

void test_export_custom_indent()
{
    auto doc = scl2::yaml::document::fromString("person:\n  name: Bob\n");
    scl2::yaml::yaml_exporter::config cfg;
    cfg.indent = 4;
    std::string yaml = scl2::yaml::yaml_exporter().toString(doc, cfg);
    check("export indent 4", yaml.find("    name: Bob") != std::string::npos, yaml);
}

// ============================================================
//  Anchor tests
// ============================================================
void test_parse_anchor()
{
    scl2::yaml::features feat;
    feat.anchors = true;
    auto doc = scl2::yaml::document::fromString(
        "a: &val 42\n"
        "b: *val\n",
        feat
    );
    check("anchor scalar resolved", doc["b"].as_int() == 42);
}

void test_parse_anchor_scalar()
{
    scl2::yaml::features feat;
    feat.anchors = true;
    auto doc = scl2::yaml::document::fromString(
        "a: &val 42\n"
        "b: *val\n",
        feat
    );
    check("anchor scalar", doc["b"].as_int() == 42);
}

void test_export_alias()
{
    scl2::yaml::features feat;
    feat.anchors = true;
    auto doc = scl2::yaml::document::fromString(
        "defaults: &def\n"
        "  port: 8080\n"
        "other: *def\n",
        feat
    );
    std::string yaml = doc.toString();
    check("export alias *", yaml.find("*def") != std::string::npos, yaml);
}

void test_value_compare()
{
    auto a = scl2::yaml::document::fromString("[1, true, null]");
    auto b = scl2::yaml::document::fromString("[1, true, null]");
    auto c = scl2::yaml::document::fromString("[1, false, null]");
    check("eq same", a == b);
    check("ne diff", a != c);
}

// ============================================================
int main()
{
    test_parse_null();
    test_parse_bool();
    test_parse_integer();
    test_parse_double();
    test_parse_string_unquoted();
    test_parse_string_quoted();
    test_parse_quoted_force_string();
    test_parse_simple_map();
    test_parse_simple_seq();
    test_parse_nested();
    test_parse_compact_seq_map();
    test_comments();
    test_yaml_bool_forms();
    test_value_compare();
    test_export_scalars();
    test_export_simple_map();
    test_export_simple_seq();
    test_export_nested();
    test_export_roundtrip();
    test_export_custom_indent();
    test_parse_anchor();
    test_parse_anchor_scalar();
    test_export_alias();

    std::cout << "\nResults: " << (g_total - g_failed) << "/" << g_total << " passed";
    if (g_failed > 0) std::cout << " (" << g_failed << " failed)";
    std::cout << std::endl;
    return g_failed == 0 ? 0 : 1;
}
