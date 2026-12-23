// logh 默认配置（既没有 LOGH_AUTOSIGNATURE 也没有 LOGH_DISABLE）的功能测试。
//
// 覆盖：
//   - 五个级别宏 + 直接调用 logh::xxx 的跨 TU 共享状态
//   - 时间戳格式
//   - 控制台 / 文件两个通道的开关、追加、互相独立
//   - 格式串错误的两种表现（logh::log 的 catch 路径，与级别宏的 <format error> 路径）
//   - 文件打不开：返回 false、报告给错误回调（默认 stderr），并且旧文件继续可用
//
// 这个可执行文件与 logh_autosig_test / logh_disabled_test 分开，
// 是因为它们的行为由编译期宏决定，必须在独立的编译单元里测。

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <logh.hpp>

namespace {

int g_failed = 0;
int g_passed = 0;

void check(bool ok, const std::string& name, const std::string& detail = {})
{
    if (ok) {
        ++g_passed;
        std::printf("[PASS] %s\n", name.c_str());
    } else {
        ++g_failed;
        std::printf("[FAIL] %s%s%s\n", name.c_str(),
            detail.empty() ? "" : "\n  ", detail.c_str());
    }
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

std::string readAll(const std::string& path)
{
    std::ifstream ifs(path, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::vector<std::string> readLines(const std::string& path)
{
    std::vector<std::string> lines;
    std::ifstream ifs(path, std::ios::binary);
    std::string line;
    while (std::getline(ifs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::size_t fileSize(const std::string& path)
{
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    return ifs ? static_cast<std::size_t>(ifs.tellg()) : 0;
}

// 把 std::cout 临时接到 stringstream 上，用来断言控制台通道的输出。
struct ConsoleCapture
{
    std::ostringstream oss;
    std::streambuf* old = nullptr;

    ConsoleCapture() { old = std::cout.rdbuf(oss.rdbuf()); }
    ~ConsoleCapture() { std::cout.rdbuf(old); }

    std::string str()
    {
        std::cout.flush();
        return oss.str();
    }
};

const std::string kLogFile = "logh_test_output.log";

void removeLogFile() { std::remove(kLogFile.c_str()); }

// 错误回调是普通函数指针，所以用一个文件级容器接住它说的话。
std::vector<std::string> g_reported;
void captureError(const std::string& message) { g_reported.push_back(message); }

// 回到"只有控制台"的初始状态，避免一个用例污染下一个。
void resetChannels()
{
    logh::setFileOutput("");
    logh::setConsoleOutput(true);
}

// 从 "[INFO] [2026-10-21 16:00:00] msg" 里取出 19 字符的时间戳并检查形状。
bool timestampLooksValid(const std::string& line, std::string& stamp)
{
    const std::size_t open = line.find("] [");
    if (open == std::string::npos) return false;
    const std::size_t begin = open + 3;
    if (line.size() < begin + 19) return false;
    stamp = line.substr(begin, 19);
    if (stamp.size() != 19) return false;
    const char* expected = "dddd-dd-dd dd:dd:dd";
    for (std::size_t i = 0; i < stamp.size(); ++i) {
        const char c = stamp[i];
        if (expected[i] == 'd') { if (c < '0' || c > '9') return false; }
        else if (c != expected[i]) return false;
    }
    return true;
}

void testConsoleLevels()
{
    resetChannels();
    std::string out;
    {
        ConsoleCapture cap;
        logh_debug("d{}", 1);
        logh_info("i{}", 2);
        logh_warn("w{}", 3);
        logh_error("e{}", 4);
        logh_fatal("f{}", 5);
        out = cap.str();
    }

    const std::vector<std::string> lines = [&out] {
        std::vector<std::string> v;
        std::istringstream iss(out);
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            v.push_back(line);
        }
        return v;
    }();

    check(lines.size() == 5, "console_levels / line count",
        "expected 5 lines, got " + std::to_string(lines.size()));

    const char* levels[] = { "DEBUG", "INFO", "WARN", "ERROR", "FATAL" };
    const char* bodies[] = { "d1", "i2", "w3", "e4", "f5" };
    for (std::size_t i = 0; i < lines.size() && i < 5; ++i) {
        const std::string prefix = std::string("[") + levels[i] + "] ";
        bool ok = lines[i].rfind(prefix, 0) == 0 && contains(lines[i], bodies[i]);
        std::string stamp;
        ok = ok && timestampLooksValid(lines[i], stamp);
        check(ok, std::string("console_levels / ") + levels[i], "line: " + lines[i]);
    }
}

void testRawLog()
{
    resetChannels();
    std::string out;
    {
        ConsoleCapture cap;
        logh::log("a={} b={}", 1, 2.5);
        out = cap.str();
    }
    check(out == "a=1 b=2.5\n", "raw_log / no prefix", "got: " + out);
}

void testFormatting()
{
    resetChannels();
    std::string out;
    {
        ConsoleCapture cap;
        logh_info("ints {} {} {}", -1, 0, 42);
        logh_info("bool {} {}", true, false);
        logh_info("str {} sv {}", std::string("s"), std::string_view("v"));
        logh_info("escaped {{}} {}", 7);
        logh_info("no args at all");
        const std::string runtime_format = "runtime {}";
        logh_info(runtime_format, 9); // 非字面量格式串也要能走
        out = cap.str();
    }

    check(contains(out, "ints -1 0 42"), "format / integers", out);
    check(contains(out, "bool true false"), "format / bool", out);
    check(contains(out, "str s sv v"), "format / string & string_view", out);
    check(contains(out, "escaped {} 7"), "format / escaped braces", out);
    check(contains(out, "no args at all"), "format / no args", out);
    check(contains(out, "runtime 9"), "format / runtime format string", out);
}

void testFormatErrors()
{
    resetChannels();

    // 1) logh::log 没有前缀，错误说明整行都在
    std::string out;
    {
        ConsoleCapture cap;
        logh::log("{:d}", std::string("not an int"));
        out = cap.str();
    }
    check(contains(out, "<format error:"), "format_error / raw log reports", out);
    check(contains(out, "{:d}"), "format_error / raw log keeps format string", out);
    check(out.rfind("[INFO]", 0) != 0, "format_error / raw log has no level prefix", out);

    // 2) 级别宏先经过 f()，现在会返回 <format error: ...> 而不是空串
    {
        ConsoleCapture cap;
        logh_info("unmatched {");
        out = cap.str();
    }
    check(contains(out, "<format error:"), "format_error / level macro reports", out);
    check(contains(out, "unmatched {"), "format_error / level macro keeps format string", out);
    check(out.find("[INFO] ") != std::string::npos, "format_error / level prefix still there", out);
}

void testFileOutput()
{
    removeLogFile();
    logh::setConsoleOutput(false);
    logh::setFileOutput(kLogFile);

    logh_info("file line {}", 1);
    logh_warn("file line {}", 2);

    const std::vector<std::string> lines = readLines(kLogFile);
    check(lines.size() == 2, "file / two lines", "got " + std::to_string(lines.size()));
    if (lines.size() == 2) {
        check(contains(lines[0], "[INFO] ") && contains(lines[0], "file line 1"),
            "file / line 1", lines[0]);
        check(contains(lines[1], "[WARN] ") && contains(lines[1], "file line 2"),
            "file / line 2", lines[1]);
    }

    // 控制台关着，文件开着：控制台不该有输出
    std::string out;
    {
        ConsoleCapture cap;
        logh_info("while console off");
        out = cap.str();
    }
    check(out.empty(), "file / console stays silent", "got: " + out);
    check(contains(readAll(kLogFile), "while console off"), "file / got the line");

    resetChannels();
}

void testFileAppend()
{
    removeLogFile();

    logh::setConsoleOutput(false);
    logh::setFileOutput(kLogFile);
    logh_info("first run");
    logh::setFileOutput("");   // 关闭文件输出
    resetChannels();

    // 重新打开同一个文件：应该是追加而不是截断
    logh::setConsoleOutput(false);
    logh::setFileOutput(kLogFile);
    logh_info("second run");

    const std::string all = readAll(kLogFile);
    check(contains(all, "first run"), "file / append keeps old content", all);
    check(contains(all, "second run"), "file / append writes new content", all);

    resetChannels();
}

void testFileDisable()
{
    removeLogFile();

    logh::setConsoleOutput(false);
    logh::setFileOutput(kLogFile);
    logh_info("before disable");
    const std::size_t size_before = fileSize(kLogFile);

    logh::setFileOutput("");   // 空名字 = 关闭文件输出
    logh_info("after disable");
    const std::size_t size_after = fileSize(kLogFile);

    check(size_after == size_before, "file / disabled stops writing",
        std::to_string(size_before) + " -> " + std::to_string(size_after));
    check(!contains(readAll(kLogFile), "after disable"), "file / nothing new in file");

    resetChannels();
}

void testBothChannels()
{
    removeLogFile();
    logh::setConsoleOutput(true);
    logh::setFileOutput(kLogFile);

    std::string out;
    {
        ConsoleCapture cap;
        logh_info("both channels");
        out = cap.str();
    }

    check(contains(out, "both channels"), "channels / console got it", out);
    check(contains(readAll(kLogFile), "both channels"), "channels / file got it");

    resetChannels();
}

void testNoChannel()
{
    logh::setConsoleOutput(false);
    logh::setFileOutput("");

    std::string out;
    {
        ConsoleCapture cap;
        logh_info("into the void {}", 1);
        logh::log("{}", 2);
        out = cap.str();
    }
    check(out.empty(), "channels / both off prints nothing", "got: " + out);

    resetChannels();
}

void testFileOpenFailure()
{
    removeLogFile();
    resetChannels();

    // 先打开一个正常的文件：新的打开失败时它必须继续可用
    logh::setConsoleOutput(false);
    check(logh::setFileOutput(kLogFile), "file / setFileOutput answers true on success");

    g_reported.clear();
    logh::setErrorHandler(&captureError);
    const bool bad = logh::setFileOutput("Z:/logh-no-such-dir/log.txt");
    check(!bad, "file / setFileOutput answers false when it cannot open");
    check(g_reported.size() == 1 && contains(g_reported[0], "logh-no-such-dir"),
        "file / the failure reaches the error handler",
        g_reported.empty() ? "nothing was reported" : g_reported[0]);

    logh_info("still writing to the old file");
    check(contains(readAll(kLogFile), "still writing to the old file"),
        "file / a failed switch keeps the previous file working");

    // 默认 handler：stderr 上要有且只有一行
    logh::setErrorHandler(nullptr);
    std::ostringstream cerr_buffer;
    std::streambuf* old_cerr = std::cerr.rdbuf(cerr_buffer.rdbuf());
    const bool bad2 = logh::setFileOutput("Z:/logh-no-such-dir/other.txt");
    std::cerr.rdbuf(old_cerr);
    check(!bad2 && contains(cerr_buffer.str(), "[logh]")
            && contains(cerr_buffer.str(), "other.txt"),
        "file / default handler writes one line to stderr", cerr_buffer.str());

    // 空名字仍然表示"关闭文件输出"，而且算作成功
    check(logh::setFileOutput(""), "file / disabling the file output answers true");

    resetChannels();
}

} // namespace

int main()
{
    testConsoleLevels();
    testRawLog();
    testFormatting();
    testFormatErrors();
    testFileOutput();
    testFileAppend();
    testFileDisable();
    testBothChannels();
    testNoChannel();
    testFileOpenFailure();

    removeLogFile();
    resetChannels();

    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
