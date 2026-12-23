#include <filesystem.hpp>

#include <cassert>
#include <filesystem>
#include <fstream>
#include <set>

int main()
{
#ifdef __cpp_lib_generator
    namespace fs = std::filesystem;
    const fs::path file = "filesystem-fixture.txt";
    const fs::path directory = "filesystem-fixture-dir";
    fs::create_directory(directory);
    std::ofstream(file) << "fixture";
    std::ofstream(directory / "nested.txt") << "nested";

    std::set<fs::path> entries;
    for (const auto& path : scl2::filesystem::fast_directory_iterator()) {
        entries.insert(path.filename());
    }
    assert(entries.contains(file));
    assert(entries.contains(directory));
    assert(!entries.contains("nested.txt"));
    fs::remove(directory / "nested.txt");
    fs::remove(directory);
    fs::remove(file);
#else
    return 77;
#endif
}
