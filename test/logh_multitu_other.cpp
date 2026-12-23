// logh 多 TU 测试的第二个编译单元。
// 这里只做两件事：写日志，以及转发通道开关（用来证明状态是共享的）。

#include <string>

#include <logh.hpp>

void other_tu_log()
{
    logh_info("from other TU");
}

void other_tu_set_console(bool enable)
{
    logh::setConsoleOutput(enable);
}

void other_tu_set_file(const std::string& path)
{
    logh::setFileOutput(path);
}
