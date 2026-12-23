#include "language.hpp"
#include "i18n.hpp"
#include "thread.hpp"

#include <system_error>
#include <stdexcept>

#ifdef _WIN32
#include "pipe_reader.hpp"
#include "pipe.hpp"
#include <windows.h>
#endif

#include "diagnostics.hpp"
namespace se = scl2::event;
using namespace std::chrono_literals;

void languageTest()
{
    se::application app;
    ::i18n translations;
    se::language_source languages(translations);
    struct listener : se::object {
        int count = 0;
        void onEvent(se::event* e) override {
            auto* change = dynamic_cast<se::language_change*>(e);
            CHECK(change && change->language == L"sample");
            CHECK(static_cast<std::wstring>(::i18n::tr(L"hello")) == L"world");
            ++count;
        }
    } local;
    se::thread worker;
    auto* remote = new se::object;
    CHECK(remote->moveToThread(&worker));
    CHECK(worker.onFinishing([remote] { remote->destroyLater(); }));
    int received = 0;
    se::object::connect(&languages, &se::language_source::languageChanged, remote,
        [&](const std::wstring& code) {
            CHECK(worker.isCurrentThread() && code == L"sample");
            ++received;
        });
    ::i18n::set_lang_folder(std::filesystem::path(__FILE__).parent_path());
    CHECK(!languages.load(L"missing"));
    CHECK(languages.load(L"sample"));
    CHECK(local.count == 1);
    worker.start();
    worker.quit();
    worker.join();
    CHECK(received == 1);
}

#ifdef _WIN32
void pipeTest()
{
    se::application app;
    auto name = R"(\\.\pipe\scl2event-)" + std::to_string(GetCurrentProcessId());
    scl2::pipe::server server(name, scl2::pipe::permission_preset::SameSID);
    server.setLocalOnly(true);
    server.setPipeMode(scl2::pipe::mode::Message);
    CHECK(server.start());
    scl2::pipe::client client(name);
    if (!client.connect(2s)) {
        const auto error = GetLastError();
        throw std::system_error(error, std::system_category(), "client.connect");
    }
    CHECK(server.waitForNextConnection(2s));
    auto accepted = server.queryNextConnection();
    CHECK(accepted.valid());
    se::pipe_reader reader;
    se::thread unused;
    int step = 0;
    se::object::connect(&reader, &se::pipe_reader::readyRead, &reader, [&] {
        CHECK(!reader.active());
        if (++step == 1) {
            CHECK(accepted.readAll().toStdString() == "ping");
            CHECK(accepted.write(scl2::bytearray("pong")) == 4);
            CHECK(reader.start(client));
        } else {
            CHECK(step == 2);
            CHECK(client.readAll().toStdString() == "pong");
            CHECK(reader.start(accepted));
            accepted.cancel();
        }
    });
    se::object::connect(&reader, &se::pipe_reader::failed, &reader, [&](unsigned long error) {
        CHECK(error == ERROR_OPERATION_ABORTED && step == 2);
        ++step;
        se::application::exit();
    });
    CHECK(reader.start(accepted));
    CHECK(!reader.start(client));
    CHECK(!reader.moveToThread(&unused));
    reader.stop();
    CHECK(reader.start(accepted));
    CHECK(client.write(scl2::bytearray("ping")) == 4);
    CHECK(step == 0);
    app.run();
    CHECK(step == 3);
}
#endif

int main()
{
    testDiagnostics();
    const char* stage = "startup";
    try {
        RUN_TEST(languageTest);
#ifdef _WIN32
        RUN_TEST(pipeTest);
#endif
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: %s\n", stage, e.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "%s: unknown exception\n", stage);
        return 1;
    }
}
