#include <fileio.hpp>
#include <iostream>
#include <cassert>
#include <fstream>

#define TEST(name) std::cout << "[TEST] " << name << " ... "

int main() {
    using namespace scl2;
    namespace fs = std::filesystem;
    int passed = 0;

    fs::path tmp = fs::temp_directory_path() / "scl2_fileio_test.bin";
    fs::path tmp_txt = fs::temp_directory_path() / "scl2_fileio_test.txt";

    // write bytearray to file
    TEST("writeFile/readFile bytearray");
    {
        bytearray ba = bytearray(std::string("hello fileio"));
        writeFile(tmp, ba);
        bytearray loaded = readFile(tmp);
        assert(loaded.toStdString() == "hello fileio");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // readAs<int>
    TEST("readAs<int>");
    {
        int val = 42;
        std::ofstream ofs(tmp, std::ios::binary);
        ofs.write(reinterpret_cast<const char*>(&val), sizeof(val));
        ofs.close();

        int loaded = readAs<int>(tmp);
        assert(loaded == 42);
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // readAs<double>
    TEST("readAs<double>");
    {
        double val = 3.14159;
        std::ofstream ofs(tmp, std::ios::binary);
        ofs.write(reinterpret_cast<const char*>(&val), sizeof(val));
        ofs.close();

        double loaded = readAs<double>(tmp);
        assert(loaded == 3.14159);
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // readAllLines / foreachLine
    TEST("readAllLines / foreachLine");
    {
        // Write lines manually
        std::ofstream ofs(tmp_txt);
        ofs << "line1\nline2\nline3\n";
        ofs.close();

        stringlist loaded = readAllLines(tmp_txt);
        assert(loaded.size() == 3);
        assert(loaded[0] == "line1");
        assert(loaded[2] == "line3");
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // foreachLine
    TEST("foreachLine");
    {
        int count = 0;
        foreachLine(tmp_txt, [&](unsigned int, const std::string&) {
            ++count;
            return true;
        });
        assert(count == 3);
    }
    std::cout << "PASSED" << std::endl; ++passed;

    // cleanup
    fs::remove(tmp);
    fs::remove(tmp_txt);

    std::cout << "\n=== " << passed << " tests passed ===" << std::endl;
    return 0;
}
