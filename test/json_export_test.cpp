/*
    JSON exporter layout and round-trip checks.
*/

#include <cassert>
#include <string>
#include <map>
#include <vector>

#include <json.hpp>

scl2::json build_sample()
{
    using namespace scl2;

    std::map<std::string, json_value> inner;
    inner["name"]   = json_value(std::string("Bob"));
    inner["age"]    = json_value(static_cast<int64_t>(25));
    inner["active"] = json_value(true);
    inner["note"]   = json_value(nullptr);
    inner["ratio"]  = json_value(0.75);

    std::vector<json_value> scores;
    scores.push_back(json_value(static_cast<int64_t>(95)));
    scores.push_back(json_value(static_cast<int64_t>(87)));
    scores.push_back(json_value(static_cast<int64_t>(92)));
    inner["scores"] = json_value(std::move(scores));

    std::vector<json_value> rules;
    {
        std::map<std::string, json_value> r;
        r["description"] = json_value(std::string("tooltip"));
        r["key"]         = json_value(std::string("class"));
        r["pattern"]     = json_value(std::string("^tooltips_class32$"));
        rules.push_back(json_value(std::move(r)));
    }
    {
        std::map<std::string, json_value> r;
        r["description"] = json_value(std::string("IME"));
        r["key"]         = json_value(std::string("class"));
        r["pattern"]     = json_value(std::string("^(MSCTF)?IME( UI)?$"));
        rules.push_back(json_value(std::move(r)));
    }

    std::map<std::string, json_value> root;
    root["version"]   = json_value(static_cast<int64_t>(1));
    root["debug"]     = json_value(false);
    root["metadata"]  = json_value(std::string(""));
    root["person"]    = json_value(std::move(inner));
    root["empty_arr"] = json_value(std::vector<json_value>{});
    root["empty_obj"] = json_value(std::map<std::string, json_value>{});
    root["ruleset"]   = json_value(std::move(rules));

    return json(std::move(root));
}

int main()
{
    using exporter = scl2::json_exporter;
    const auto sample = build_sample();

    exporter compact;
    compact.isCompact = true;
    const auto expected = compact.exportToString(sample);

    auto check = [&](exporter format, const std::string& prefix) {
        const auto text = format.exportToString(sample);
        assert(text.starts_with(prefix));
        scl2::json_parser parser;
        parser.parseFromString(text);
        assert(compact.exportToString(parser.getResult()) == expected);
    };

    exporter format;
    check(format, "{\n    \"debug\": false");
    format.indentStyle = exporter::indent_style::space2;
    check(format, "{\n  \"debug\": false");
    format.indentStyle = exporter::indent_style::tab;
    check(format, "{\n\t\"debug\": false");
    format.indentStyle = exporter::indent_style::none;
    check(format, "{\n\"debug\": false");
    format.isInline = true;
    check(format, "{ \"debug\": false");
    check(compact, "{\"debug\":false");
}
