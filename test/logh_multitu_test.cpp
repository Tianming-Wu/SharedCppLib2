// logh 是 header-only 的，所以每个包含它的编译单元都会得到一份 logh。
// 这个测试验证两件事：
//   1. 多个 TU 一起链接时没有重复定义 / 未定义符号（p_out 必须是 inline static）
//   2. 所有 TU 共享同一个输出通道状态（在一个 TU 里关掉控制台，另一个 TU 也静音）

#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <logh.hpp>

// 由 logh_multitu_other.cpp 提供
void other_tu_log();
void other_tu_set_console(bool enable);
void other_tu_set_file(const std::string& path);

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

const std::string kLogFile = "logh_multitu_output.log";

} // namespace

int main()
{
    std::remove(kLogFile.c_str());

    // 1) 两个 TU 都写控制台
    {
        std::string out;
        {
            ConsoleCapture cap;
            logh_info("from main TU");
            other_tu_log();
            out = cap.str();
        }
        check(contains(out, "from main TU"), "multitu / main TU logs", out);
        check(contains(out, "from other TU"), "multitu / other TU logs", out);
    }

    // 2) 在另一个 TU 里关掉控制台，主 TU 也跟着静音
    {
        other_tu_set_console(false);
        std::string out;
        {
            ConsoleCapture cap;
            logh_info("should be hidden");
            other_tu_log();
            out = cap.str();
        }
        check(out.empty(), "multitu / console switch is shared", "got: " + out);
    }

    // 3) 文件通道同样共享：主 TU 打开，另一个 TU 写入
    {
        logh::setFileOutput(kLogFile);
        other_tu_log();
        other_tu_set_file("");       // 关掉文件输出
        other_tu_set_console(true);  // 打开控制台

        const std::string content = readAll(kLogFile);
        check(contains(content, "from other TU"), "multitu / file channel is shared", content);
    }

    std::remove(kLogFile.c_str());
    logh::setFileOutput("");
    logh::setConsoleOutput(true);

    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
