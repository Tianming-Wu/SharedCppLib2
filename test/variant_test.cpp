#include <iostream>

#include <variant.hpp>

static int failed = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { std::cerr << "[FAIL] " << msg << std::endl; ++failed; } \
    else { std::cout << "[PASS] " << msg << std::endl; } \
} while(0)

int main() {
    // ─── the reason the factories exist ──────────────────────────────
    {
        scl2::variant v;
        CHECK(v.is_null(), "a default variant is null");
    }

    // ─── make_array ─────────────────────────────────────────────────
    {
        auto v = scl2::variant::make_array();
        CHECK(v.is_array(), "make_array() is an array");
        CHECK(v.array_size() == 0, "make_array() is empty");
        CHECK(v.array_empty(), "make_array() reports empty");

        v.push_back(1);
        v.push_back("two");
        CHECK(v.array_size() == 2, "push_back grows the array");
        CHECK(v[0].as_int() == 1, "array element 0 is the int 1");
        CHECK(v[1].as_string() == scl2::string("two"), "array element 1 is the string");
        CHECK(v.size() == 2, "size() counts the elements");
    }

    {
        auto v = scl2::variant::make_array({1, "x", true});
        CHECK(v.array_size() == 3, "make_array({...}) keeps every item");
        CHECK(v[0].as_int() == 1, "item 0 kept its type");
        CHECK(v[1].as_string() == scl2::string("x"), "item 1 kept its type");
        CHECK(v[2].is_bool() && v[2].as_bool(), "item 2 is the bool true");
    }

    // ─── make_object ────────────────────────────────────────────────
    {
        auto v = scl2::variant::make_object();
        CHECK(v.is_object(), "make_object() is an object");
        CHECK(v.object_size() == 0, "make_object() is empty");
        CHECK(v.object_empty(), "make_object() reports empty");

        v["name"] = "x";
        v.insert("count", 7);
        CHECK(v.object_size() == 2, "members can be added after creation");
        CHECK(v["name"].as_string() == scl2::string("x"), "member name holds its value");
        CHECK(v["count"].as_int() == 7, "member count holds its value");
    }

    {
        auto v = scl2::variant::make_object({{"a", 1}, {"b", 2}, {"a", 3}});
        CHECK(v.object_size() == 2, "a repeated key collapses to one member");
        CHECK(v["a"].as_int() == 3, "a repeated key keeps its last value");
        CHECK(v["b"].as_int() == 2, "the other members are untouched");
    }

    // ─── nested containers ──────────────────────────────────────────
    {
        auto v = scl2::variant::make_object({
            {"items", scl2::variant::make_array({1, 2})},
            {"empty", scl2::variant::make_object()},
        });
        CHECK(v["items"].is_array() && v["items"].array_size() == 2, "an array nested in an object");
        CHECK(v["empty"].is_object() && v["empty"].object_size() == 0, "an empty object nested in an object");
    }

    // ─── something created empty still survives a round trip ────────
    {
        auto v = scl2::variant::make_array();
        v.push_back(1);

        auto back = scl2::variant::load(v.dump());
        CHECK(back.is_array() && back.array_size() == 1, "an array made this way survives dump/load");

        auto obj = scl2::variant::make_object();
        auto back2 = scl2::variant::load(obj.dump());
        CHECK(back2.is_object() && back2.object_size() == 0, "an empty object survives dump/load");
    }

    std::cout << (failed ? "FAILED" : "ALL PASSED") << " (" << failed << " failures)" << std::endl;
    return failed ? 1 : 0;
}
