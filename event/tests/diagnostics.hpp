#pragma once

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <initializer_list>
#include <stdexcept>
#include <string>

#ifdef _MSC_VER
#include <crtdbg.h>
#endif

inline void testDiagnostics()
{
#ifdef _MSC_VER
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifdef _DEBUG
    for (int kind : {_CRT_ASSERT, _CRT_ERROR}) {
        _CrtSetReportMode(kind, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(kind, _CRTDBG_FILE_STDERR);
    }
#endif
#endif
    std::set_terminate([] {
        if (auto error = std::current_exception()) {
            try { std::rethrow_exception(error); }
            catch (const std::exception& e) { std::fprintf(stderr, "Unhandled exception: %s\n", e.what()); }
            catch (...) { std::fputs("Unknown exception\n", stderr); }
        } else std::fputs("Unexpected termination\n", stderr);
        std::fflush(stderr);
        std::_Exit(1);
    });
}

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error( \
    std::string(__FILE__) + "(" + std::to_string(__LINE__) + "): " #expr " failed"); \
} while (false)

#define RUN_TEST(fn) do { stage = #fn; fn(); } while (false)
