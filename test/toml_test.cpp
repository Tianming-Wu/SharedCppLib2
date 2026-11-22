/*
    toml: the fidelity of a parse -> edit -> serialize cycle.

    What is checked here is the text that comes out, not whether it compiles:
      - a file with comments, blank lines and its own member order comes back byte for byte
      - changing one value rewrites one line and leaves that line's comment alone
      - adding a member puts it inside its own section, adding a table makes a [header] block
      - pushing to and erasing from an array keeps the array's style and stays valid
      - fidelity::semantic drops the source text but keeps the member order
      - keys that need quoting are quoted, dotted keys stay one line
      - set_raw / set_comment / set_lead and the dirty flag
      - CRLF, a byte order mark, a trailing comma, a last line without a line ending
      - a toml_value can still be built from a std::map, and assign_to still fills one
*/

#include <toml.hpp>

#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

static int g_checks = 0;
static int g_failed = 0;

static void check(bool ok, const std::string& what)
{
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::fprintf(stderr, "[FAIL] %s\n", what.c_str());
    }
}

static std::vector<std::string> split_lines(const std::string& text)
{
    std::vector<std::string> lines;
    std::string cur;
    for (const char c : text) {
        cur += c;
        if (c == '\n') { lines.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

static const char* k_doc =
    "# the name shown in the window\n"
    "title    = \"My App\"        # keep this comment\n"
    "mask     = 0x1F\n"
    "big      = 1_000_000\n"
    "path     = 'C:\\Temp\\no\\escapes'\n"
    "points = [{ x = 1 }, { y = 2 }]\n"
    "a.b.c = \"dotted\"\n"
    "\n"
    "# the database\n"
    "[database]\n"
    "host = \"localhost\"\n"
    "tags = [\n"
    "  \"a\",   # first\n"
    "  \"b\",\n"
    "]\n"
    "\n"
    "[[servers]]\n"
    "name = \"alpha\"\n"
    "# the end\n";

int main()
{
    try
    {
        // --- round trip ---
        {
            const scl2::toml doc = scl2::toml::fromString(k_doc);
            check(doc.toString() == k_doc, "a file with comments comes back byte for byte");
            check(doc.mode() == scl2::fidelity::raw, "raw is the default fidelity");
        }

        // --- the order of the members, and their source text ---
        {
            const scl2::toml doc = scl2::toml::fromString(k_doc);
            std::vector<std::string> keys;
            for (const auto& [k, v] : doc.table()) keys.push_back(k);
            const std::vector<std::string> expected = {
                "title", "mask", "big", "path", "points", "a", "database", "servers"};
            check(keys == expected, "the members come back in the order of the file");

            check(doc["mask"].raw() == "0x1F" && doc["mask"].as_int() == 0x1F,
                  "a hex integer keeps its spelling");
            check(doc["big"].raw() == "1_000_000", "the underscores stay");
            check(doc["path"].raw() == "'C:\\Temp\\no\\escapes'", "a literal string stays literal");
            check(doc["title"].trail().find("# keep this comment") != std::string::npos,
                  "the comment at the end of a line is kept");
            check(doc["database"].lead() == "\n# the database\n",
                  "the blank line and the comment in front of a table are kept");
        }

        // --- changing one value ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            doc["database"]["host"] = std::string("db.local");
            const std::string out = doc.toString();

            const auto before = split_lines(k_doc);
            const auto after = split_lines(out);
            size_t differing = 0;
            for (size_t i = 0; i < before.size() && i < after.size(); ++i)
                if (before[i] != after[i]) ++differing;
            check(before.size() == after.size() && differing == 1,
                  "changing a value rewrites exactly one line");
            check(scl2::toml::fromString(out)["database"]["host"].as_string() == "db.local",
                  "and the result parses back");
        }

        // --- a changed value keeps the comment on its line ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            doc["title"] = std::string("Other App");
            const std::string out = doc.toString();
            check(out.find("# keep this comment") != std::string::npos,
                  "the comment of the changed line survives");
            check(scl2::toml::fromString(out)["title"].as_string() == "Other App",
                  "and the new value is what parses");
        }

        // --- adding ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            doc["database"]["timeout"] = 30;
            const std::string out = doc.toString();
            check(out.find("timeout = 30") < out.find("[[servers]]"),
                  "a new member stays inside the section it was added to");
            check(scl2::toml::fromString(out)["database"]["timeout"].as_int() == 30,
                  "the new member parses back");
            check(scl2::toml::fromString(out).toString() == out, "and the result is stable");
        }
        {
            scl2::toml doc;
            scl2::toml_table t;
            t.insert("x", scl2::toml_value(int64_t(1)));
            doc["new"] = t;
            const std::string out = doc.toString();
            check(out == "[new]\nx = 1\n", "a new table is written as a [header] block");
            check(scl2::toml::fromString(out)["new"]["x"].as_int() == 1, "and it parses back");
        }

        // --- arrays ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            doc["database"]["tags"].push_back(std::string("c"));
            const std::string out = doc.toString();
            check(scl2::toml::fromString(out)["database"]["tags"].array_size() == 3,
                  "a pushed element is there");
            check(scl2::toml::fromString(out)["database"]["tags"][2].as_string() == "c",
                  "at the end");
            check(out.find("# first") != std::string::npos, "the comment inside the array survives");
        }
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            check(doc["database"]["tags"].erase(size_t(0)), "erasing the first element");
            const std::string out = doc.toString();
            check(scl2::toml::fromString(out)["database"]["tags"].array_size() == 1,
                  "one element left, and it parses");
            check(scl2::toml::fromString(out).toString() == out, "and the result is stable");
        }

        // --- erasing a member ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            check(doc["database"].erase("host"), "the member was there");
            const std::string out = doc.toString();
            check(out.find("host") == std::string::npos, "it is gone, its line with it");
            check(scl2::toml::fromString(out)["database"]["tags"].array_size() == 2,
                  "the rest of the table is still there");
        }

        // --- keys ---
        {
            const scl2::toml doc = scl2::toml::fromString(k_doc);
            check(doc["a"]["b"]["c"].as_string() == "dotted", "a dotted key builds the nested tables");
            check(doc.toString().find("a.b.c = \"dotted\"") != std::string::npos,
                  "and it stays one line");
            check(doc.toString().find("points = [{ x = 1 }, { y = 2 }]") != std::string::npos,
                  "an array of inline tables stays on its line");
        }
        {
            scl2::toml doc;
            scl2::toml_table t;
            t.insert("a.b", scl2::toml_value(int64_t(1)));
            doc["x"] = t;
            const std::string out = doc.toString();
            check(out.find("\"a.b\" = 1") != std::string::npos,
                  "a generated key that needs quoting is quoted");
            check(scl2::toml::fromString(out)["x"]["a.b"].as_int() == 1,
                  "and it comes back as the one key it was");
        }

        // --- semantic mode ---
        {
            const scl2::toml doc = scl2::toml::fromString(k_doc, scl2::fidelity::semantic);
            const std::string out = doc.toString();
            check(out.find('#') == std::string::npos, "no comments are written");
            check(out.find("0x1F") == std::string::npos && out.find("mask = 31") != std::string::npos,
                  "the values are written from what they hold");
            check(out.find("title") < out.find("[database]"), "the members keep the order of the file");
            check(scl2::toml_value(scl2::toml::fromString(out).table()) == scl2::toml_value(doc.table()),
                  "the regenerated text holds the same values");
        }

        // --- layout ---
        {
            const std::string crlf = "a = 1\r\n[b]\r\nc = 2\r\n";
            check(scl2::toml::fromString(crlf).toString() == crlf, "CRLF comes back as CRLF");

            const std::string no_eol = "a = 1";
            check(scl2::toml::fromString(no_eol).toString() == no_eol,
                  "a last line without a line ending");

            const std::string bom = std::string("\xEF\xBB\xBF", 3) + "a = 1\n";
            check(scl2::toml::fromString(bom).toString() == bom,
                  "a byte order mark is layout, not text");

            const std::string commas = "a = [\n  \"x\",\n]\nb = { p = 1, }\n";
            check(scl2::toml::fromString(commas).toString() == commas, "a trailing comma comes back");

            const std::string indented = "[t]\n    a    =    1\n";
            check(scl2::toml::fromString(indented).toString() == indented,
                  "odd indentation and spacing around the key are kept");
        }

        // --- source text that is written by hand ---
        {
            scl2::toml doc = scl2::toml::fromString(k_doc);
            check(doc["mask"].has_source() && !doc["mask"].dirty(),
                  "a parsed value knows where it came from");
            doc["mask"] = 63;
            check(doc["mask"].dirty() && doc["mask"].raw().empty(),
                  "an assigned value is written again");
            check(scl2::toml::fromString(doc.toString())["mask"].as_int() == 63,
                  "and the new value is what comes out");
            doc["mask"].set_raw("0b111111");
            const std::string out = doc.toString();
            check(out.find("0b111111") != std::string::npos, "set_raw states the spelling to write");
        }
        {
            scl2::toml doc = scl2::toml::fromString("a = 1\n");
            doc["a"].set_comment("why");
            check(doc.toString() == "a = 1 # why\n", "set_comment writes a comment");
            doc["a"].set_comment("");
            check(doc.toString() == "a = 1\n", "an empty one takes it away");
            doc["b"] = 2;
            doc["b"].set_lead("# new settings\n");
            check(doc.toString() == "a = 1\n# new settings\nb = 2\n",
                  "set_lead puts a comment line in front of a new member");
            doc.set_epilog("\n# written by the app\n");
            check(doc.toString() == "a = 1\n# new settings\nb = 2\n\n# written by the app\n",
                  "set_epilog writes a comment at the end of the file");
        }

        // --- the std::map shape ---
        {
            std::map<std::string, scl2::toml_value> m;
            m["a"] = scl2::toml_value(int64_t(1));
            const scl2::toml_value v(m);
            check(v.is_table() && v.table_size() == 1, "a toml_value can be built from a std::map");
            scl2::toml_table t;
            v.assign_to(t);
            check(t.size() == 1 && t.at("a").as_int() == 1, "assign_to fills a toml_table");
            std::map<std::string, scl2::toml_value> back;
            v.assign_to(back);
            check(back.size() == 1, "assign_to fills a std::map");
        }

        // --- errors ---
        {
            int caught = 0;
            const char* bad[] = {"a = ", "[a", "a = 1\nb", "a = [1 2]\n", "a = \"unterminated\n"};
            for (const char* text : bad) {
                try { (void)scl2::toml::fromString(text); }
                catch (const std::runtime_error&) { ++caught; }
            }
            check(caught == 5, "a broken document still throws");
        }
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "[FAIL] exception after %d checks: %s\n", g_checks, e.what());
        ++g_failed;
    }

    if (g_failed == 0)
        std::printf("toml: %d checks passed\n", g_checks);
    else
        std::fprintf(stderr, "toml: %d of %d checks failed\n", g_failed, g_checks);

    return g_failed == 0 ? 0 : 1;
}
