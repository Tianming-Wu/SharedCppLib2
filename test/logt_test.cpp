/*
    Testing logt, with api version 12.
*/

#include <logt.hpp>
#include <logc.hpp>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

class testClass {
    LOGT_PUBLIC_DECLARE

public:
    void hello() {
        logt.info() << "Hello from test";
    }

};

LOGT_DEFINE(testClass, "testClass");

LOGT_MODULE("main.cpp");

int main(int argc, char** argv) {

    // Setup channels
    int file1 = logt::addfile("log_all.txt");     // channel for all logs
    int file2 = logt::addfile("log_worker.txt", false);  // channel for worker only (not default)
    logt::stdcout(true, true);  // channel 0: stdout
    logt::claim("Main");

    logt::enableSuperTimestamp(true);

    // logt::setFilterLevel(LogLevel::Debug);

    logt::install_preprocessor(logc::logPreprocessor);

    // Test channel configuration - main logs go to stdout and file1
    if (!logt.setChannels({0, file1})) {
        logt.error() << "Failed to set channels!";
    }

    logt.info() << "This is an info message (stdout + file1).";
    logt.warn() << "This is a warning message (stdout + file1).";

    int v = 100;
    std::string con = "cmd.exe";

    std::thread worker([file1, file2](){
        logt::claim("Worker");

        LOGT_LOCAL("worker");

        // Worker logs go to both files but not stdout
        if (!logt.setChannels({file1, file2})) {
            logt.error() << "Failed to set worker channels!";
        }

        for(int i = 0; i < 10; i++) {
            logt.info() << "Worker thread logging " << i << " (only in files)";
        }
    });

    logt.info() << "Started " << v << " times of " << con;

    worker.join();

    // Test channel switching for testClass
    testClass myClass;

    // Test invalid channel
    LOGT_TEMP("temp_test").setChannel(99, true);  // should fail silently
    LOGT_TEMP("temp_test").info() << "Testing invalid channel (should use default)";

    // Test single channel enable/disable
    if (testClass::logt.setChannel(file2, true)) {
        testClass::logt.info() << "Added file2 channel to testClass";
    }

    myClass.hello();

    logt.info() << "Test completed - check log_all.txt and log_worker.txt";

    // ---- filter checks ----
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) { ++failed; std::fprintf(stderr, "[FAIL] logt: %s\n", what); }
    };

    const std::string filter_file = "logt_test_filter.txt";
    std::remove(filter_file.c_str());
    const int ch_filter = logt::addfile(filter_file);
    logt.setChannels({ch_filter});

    auto log_one_of_each = [](const std::string& marker) {
        logt.debug() << marker + " D";
        logt.info()  << marker + " I";
        logt.warn()  << marker + " W";
        logt.error() << marker + " E";
        logt.fatal() << marker + " F";
    };
    auto count_in_file = [&](const std::string& needle) {
        std::ifstream in(filter_file, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
        size_t n = 0, pos = 0;
        while ((pos = text.find(needle, pos)) != std::string::npos) { ++n; pos += needle.size(); }
        return n;
    };

    // Debug is the lowest level, so a filter of Info drops it and keeps the rest.
    logt::setFilterLevel(LogLevel::Info);
    log_one_of_each("Q1");
    logt::flush();
    check(count_in_file("Q1 D") == 0, "setFilterLevel(Info) drops Debug");
    check(count_in_file("Q1 I") == 1 && count_in_file("Q1 W") == 1
              && count_in_file("Q1 E") == 1 && count_in_file("Q1 F") == 1,
          "setFilterLevel(Info) keeps Info and above");

    // Quiet sits above every level: a filter of Quiet drops all five.
    logt::setFilterLevel(LogLevel::Quiet);
    log_one_of_each("Q2");
    logt::flush();
    check(count_in_file("Q2") == 0, "setFilterLevel(Quiet) logs nothing");

    logt::setFilterLevel(LogLevel::Debug);
    check(count_in_file("Q1 I") == 1, "what the file already had is still there");

    if (failed == 0) std::printf("logt: filter checks passed\n");
    else std::fprintf(stderr, "logt: %d filter check(s) failed\n", failed);

    logt::shutdown();
    return failed == 0 ? 0 : 1;
}
