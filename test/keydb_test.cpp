/*
    KeyDB test for SharedCppLib2.
*/

#include <keydb.hpp>

#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

namespace {

bool expect_true(bool cond, const std::string& message)
{
    if(cond) {
        std::cout << "[PASS] " << message << '\n';
        return true;
    }

    std::cerr << "[FAIL] " << message << '\n';
    return false;
}

bool expect_code_eq(kdb::error_code actual, kdb::error_code expected, const std::string& message)
{
    if(actual == expected) {
        std::cout << "[PASS] " << message << '\n';
        return true;
    }

    std::cerr << "[FAIL] " << message
              << " (actual=" << kdb::db::translate_error(actual)
              << ", expected=" << kdb::db::translate_error(expected) << ")\n";
    return false;
}

template<typename T>
bool expect_eq(const T& actual, const T& expected, const std::string& message)
{
    if(actual == expected) {
        std::cout << "[PASS] " << message << '\n';
        return true;
    }

    std::cerr << "[FAIL] " << message << '\n';
    return false;
}

bool expect_value_string(const kdb::value_t& value, const std::string& expected, const std::string& message)
{
    try {
        if(value.asString() == expected) {
            std::cout << "[PASS] " << message << '\n';
            return true;
        }
    } catch(...) {
    }

    std::cerr << "[FAIL] " << message << '\n';
    return false;
}

} // namespace

int main()
{
    int failed = 0;

    const fs::path dbfile = fs::current_path() / "keydb_test_main.db";
    const fs::path fastsave_dbfile = fs::current_path() / "keydb_test_fastsave.db";
    std::error_code remove_ec;
    fs::remove(dbfile, remove_ec);
    fs::remove(fastsave_dbfile, remove_ec);

    {
        kdb::db db(dbfile);

        failed += !expect_code_eq(db.addKey("name", kdb::value_t("alice")), kdb::error_code::Success, "add key: name");
        failed += !expect_code_eq(db.addKey("lang", kdb::value_t("cpp")), kdb::error_code::Success, "add key: lang");
        failed += !expect_code_eq(db.addKey("", kdb::value_t("")), kdb::error_code::Success, "add empty key with empty value");
        failed += !expect_code_eq(db.deleteKey("missing"), kdb::error_code::Success, "delete missing key is a no-op");

        failed += !expect_true(db.hasKey("name"), "hasKey(name) after add");
        failed += !expect_true(db.getValue("name").type == kdb::value_type::String, "getValue(name) returns string type");
        failed += !expect_value_string(db.getValue("name", kdb::value_t("<missing>")), "alice", "getValue(name) after add");
        failed += !expect_true(db.hasKey(""), "hasKey(empty key) after add");
        failed += !expect_value_string(db.getValue("", kdb::value_t("<missing>")), std::string(), "getValue(empty key) after add");

        failed += !expect_code_eq(db.save(), kdb::error_code::Success, "explicit save after initial insert");
    }

    {
        try {
        kdb::db db2(dbfile);

        failed += !expect_true(db2.hasKey("name"), "reload hasKey(name)");
        failed += !expect_value_string(db2.getValue("name", kdb::value_t("<missing>")), "alice", "reload getValue(name)");
        failed += !expect_value_string(db2.getValue("lang", kdb::value_t("<missing>")), "cpp", "reload getValue(lang)");
        failed += !expect_true(db2.hasKey(""), "reload hasKey(empty key)");
        failed += !expect_value_string(db2.getValue("", kdb::value_t("<missing>")), std::string(), "reload getValue(empty key)");

        failed += !expect_code_eq(db2.addKey("name", kdb::value_t("bob")), kdb::error_code::Success, "overwrite existing key");
        failed += !expect_code_eq(db2.deleteKey("lang"), kdb::error_code::Success, "delete existing key");
        failed += !expect_code_eq(db2.save(), kdb::error_code::Success, "save after overwrite/delete");
        } catch (const std::exception& e) {
            std::cerr << "[ERR] Exception occurred during database operations: " << e.what() << '\n';
            return 1;
        }
    }

    {
        kdb::db db3(dbfile);

        failed += !expect_value_string(db3.getValue("name", kdb::value_t("<missing>")), "bob", "reload overwritten key");
        failed += !expect_true(!db3.hasKey("lang"), "deleted key should not exist after reload");
        failed += !expect_value_string(db3.getValue("lang", kdb::value_t("<missing>")), "<missing>", "deleted key should return default value");
        failed += !expect_true(db3.hasKey(""), "empty key should still exist after reload");
        failed += !expect_value_string(db3.getValue("", kdb::value_t("<missing>")), std::string(), "empty value should persist after reload");

        failed += !expect_true(db3.getValue("missing").type == kdb::value_type::Null, "missing key without default returns Null type");
        failed += !expect_value_string(db3.getValue("missing", kdb::value_t("default-value")), "default-value", "missing key with value_t default returns default");
    }

    {
        kdb::db readonly_db(dbfile, kdb::policy::ReadOnly);

        failed += !expect_true(readonly_db.hasKey("name"), "readonly db can read existing key");
        failed += !expect_value_string(readonly_db.getValue("name", kdb::value_t("<missing>")), "bob", "readonly db getValue(name)");
        failed += !expect_code_eq(readonly_db.addKey("blocked", kdb::value_t("value")), kdb::error_code::IsReadOnly, "readonly db rejects addKey");
        failed += !expect_code_eq(readonly_db.deleteKey("name"), kdb::error_code::IsReadOnly, "readonly db rejects deleteKey");
    }

    {
        kdb::db db(dbfile);
        const std::string oversized_key(static_cast<size_t>(kdb::max_key_value_size) + 1, 'k');
        const std::string oversized_value(static_cast<size_t>(kdb::max_key_value_size) + 1, 'v');

        failed += !expect_code_eq(db.addKey(oversized_key, kdb::value_t("value")), kdb::error_code::KeyToLarge, "reject oversized key");
        failed += !expect_code_eq(db.addKey("value-key", kdb::value_t(oversized_value)), kdb::error_code::DataTooLarge, "reject oversized value");
        failed += !expect_true(!db.hasKey(oversized_key), "oversized key should not be inserted");
        failed += !expect_value_string(db.getValue("value-key", kdb::value_t("<missing>")), "<missing>", "oversized value should not create key");
    }

    {
        const kdb::policy fastsave_policy = kdb::policy::AutoSave | kdb::policy::FastSave;
        kdb::db fast_db(fastsave_dbfile, fastsave_policy);

        failed += !expect_code_eq(fast_db.addKey("alpha", kdb::value_t("one")), kdb::error_code::Success, "fastsave add alpha on fresh db");
        failed += !expect_code_eq(fast_db.addKey("beta", kdb::value_t("two")), kdb::error_code::Success, "fastsave add beta on fresh db");
    }

    {
        kdb::db fast_reload(fastsave_dbfile);

        failed += !expect_value_string(fast_reload.getValue("alpha", kdb::value_t("<missing>")), "one", "fastsave reload alpha after initial autosave");
        failed += !expect_value_string(fast_reload.getValue("beta", kdb::value_t("<missing>")), "two", "fastsave reload beta after initial autosave");
    }

    {
        const kdb::policy fastsave_policy = kdb::policy::AutoSave | kdb::policy::FastSave;
        kdb::db fast_db2(fastsave_dbfile, fastsave_policy);

        failed += !expect_code_eq(fast_db2.addKey("alpha", "uno"), kdb::error_code::Success, "fastsave overwrite existing key on reopened db");
        failed += !expect_code_eq(fast_db2.deleteKey("beta"), kdb::error_code::Success, "fastsave delete existing key on reopened db");
        failed += !expect_code_eq(fast_db2.addKey("gamma", "three"), kdb::error_code::Success, "fastsave add new key on reopened db");
    }

    {
        kdb::db fast_reload2(fastsave_dbfile);

        failed += !expect_value_string(fast_reload2.getValue("alpha", kdb::value_t("<missing>")), "uno", "fastsave persisted overwritten key");
        failed += !expect_true(!fast_reload2.hasKey("beta"), "fastsave persisted deleted key");
        failed += !expect_value_string(fast_reload2.getValue("gamma", kdb::value_t("<missing>")), "three", "fastsave persisted appended key");

        bool throws_on_type_mismatch = false;
        try {
            (void)fast_reload2.getValue("gamma").asWString();
        } catch(...) {
            throws_on_type_mismatch = true;
        }
        failed += !expect_true(throws_on_type_mismatch, "asWString throws on string value");
    }

    fs::remove(dbfile, remove_ec);
    fs::remove(fastsave_dbfile, remove_ec);

    if(failed == 0) {
        std::cout << "[OK] keydb_test passed." << std::endl;
        return 0;
    }

    std::cerr << "[ERR] keydb_test failed, total failed checks: " << failed << std::endl;
    return 1;
}
