#include <arguments.hpp>
#include <enum.hpp>

#include <cassert>
#include <utility>

using namespace scl2;
using err = argument_errc;
using strings = std::vector<std::string>;

static void process(int argc, char** argv) {
    arguments args;
    string name;
    int count = 10;
    bool verbose = false;
    enum class Level { low, high };
    auto n = args.addParameter("--name", name);
    args.addParameter("count", count);
    args.addFlag("--verbose", verbose);
    auto level = args.addParameter<Level>("--level").choices({{"low", Level::low}, {"high", Level::high}});
    assert(args.parse(argc, argv));
    assert(name == "Alice" && count == 42 && verbose && *level == Level::high);
    assert(&*n == &name && n->size() == 5);
#ifdef _WIN32
    assert(args.parseProcessArguments());
    warguments wide;
    wide.addParameter(L"--name");
    wide.addParameter<int>(L"--count");
    wide.addFlag(L"--verbose");
    wide.addParameter(L"--level");
    assert(wide.parseProcessArguments());
#endif
}

static void bindings() {
    arguments args("Server");
    int port = 1234;
    bool verbose = true;
    std::optional<int> limit = 10;
    auto p = args.addParameter({"-p", "--port"}, port).range(1, 65535);
    auto threads = args.addParameter<int>("threads").defaultValue(4);
    static_assert(std::same_as<decltype(p), decltype(threads)>);
    static_assert(std::same_as<decltype(*std::as_const(p)), const int&>);
    static_assert(!std::convertible_to<decltype(p), bool>);
    auto v = args.addFlag({"-v", "--verbose"}, verbose);
    auto l = args.addParameter("--limit", limit);
    auto title = args.addParameter("--title").defaultValue("original");
    for (int i = 0; i < 50; ++i) args.addFlag("extra" + std::to_string(i));
    assert(args.tryParse({"app"}));
    assert(port == 1234 && *threads == 4 && !verbose && !limit && !p.provided());
    *p = 9000;
    assert(port == 9000 && &p.value() == &port);
    assert(args.tryParse({"app", "-vp42", "--limit", "-5", "--threads=4", "--port", "43", "--title="}));
    assert(port == 43 && p.count() == 2 && verbose && v.provided() && threads.provided());
    assert(limit == -5 && l.provided() && title->empty());
    auto r = args.tryParse({"app", "-p50", "--threads", "4x"});
    assert(!r && r.exitCode() == 2 && r.code == err::invalid_value && r.parameter == "--threads");
    assert(port == 43 && p.count() == 2 && verbose && limit == -5);
    assert(args.tryParse({"app", "--title", ""}) && title->empty());
    assert(port == 43 && !verbose && !limit && !threads.provided() && !p.count());
    assert(args.tryParse({"app", "--title"}).code == err::missing_value);
    assert(args.tryParse({"app", "--title", "--verbose"}).code == err::missing_value);
    assert(args.tryParse({"app", "--title=--verbose"}) && *title == "--verbose");
    assert(args.tryParse({"app", "-p0"}).code == err::value_out_of_range);
    assert(args.tryParse({"app", "-p999999999999999999999"}).code == err::value_out_of_range);
    assert(args.tryParse({"app", "--unknown"}).code == err::unknown_option);
    assert(args.tryParse({"app", "--verbose=false"}).code == err::invalid_value);
    assert(args.help().find("default: 4") != std::string::npos);
    bool duplicate = false;
    try { args.addFlag("-p"); } catch (const std::invalid_argument&) { duplicate = true; }
    assert(duplicate);
}

static void sequences() {
    arguments args;
    auto verbosity = args.addCount("-v");
    auto size = args.addParameter<std::array<int, 2>>("--size").nargs(2);
    auto includes = args.addParameter<stringlist>("-I").append();
    auto files = args.addPositional<strings>("files").nargs(nargs::oneOrMore);
    auto dest = args.addPositional("out");
    assert(args.tryParse({"app", "-vvv", "-Iinc", "foo", "--size", "1", "2", "-I", "lib", "--", "-x", "dir"}));
    assert(*verbosity == 3 && includes.count() == 2 && includes->at(1) == "lib");
    assert((*size)[1] == 2 && *files == strings({"foo", "-x"}) && *dest == "dir");
    assert(args.tryParse({"app", "--size", "1"}).code == err::too_few_values);
    assert(args.tryParse({"app", "foo"}).code == err::missing_required);
    assert(args.tryParse(stringlist{"app", "foo", "bar"}));
    assert(!*verbosity && includes->empty());

    arguments wrapper;
    auto tail = wrapper.addRemainder("tail");
    assert(wrapper.tryParse({"app", "compiler", "-O2", "--", "file"}));
    assert(*tail == strings({"compiler", "-O2", "--", "file"}));
    arguments forward;
    auto a = forward.addFlag("-a");
    auto r = forward.parseKnown({"app", "first", "-ax", "--other", "foo"});
    assert(r && !*a && r.remaining == strings({"first", "-ax", "--other", "foo"}));
}

static void commands() {
    arguments args;
    args.setVersion("1.2");
    args.requireCommand();
    auto verbose = args.addFlag("-v").global();
    auto& remote = args.addCommand("remote");
    remote.requireCommand();
    auto& add = remote.addCommand({"add", "a"});
    auto name = add.addPositional("name");
    auto url = add.addParameter("--url").required().rejectDuplicates();
    add.addFlag("--quiet").conflictsWith("-v");
    add.addFlag("--force").requiresParameter("-v");
    assert(args.tryParse({"app", "remote", "a", "upstream", "--url=x", "-v"}));
    assert(args.commandPath() == strings({"remote", "add"}) && remote.command() == "add");
    assert(*name == "upstream" && *url == "x" && *verbose);
    assert(args.tryParse({"app", "remote", "add", "test", "--url=x", "-v", "--quiet"}).code == err::conflicting_options);
    assert(args.tryParse({"app", "remote", "add", "test", "--url=x", "--force"}).code == err::missing_required);
    assert(args.tryParse({"app", "remote", "add", "test", "--url=x", "--url=y"}).code == err::duplicate_option);
    assert(args.tryParse({"app", "bad"}).code == err::unknown_command);
    assert(args.tryParse({"app", "remote", "add", "test"}).code == err::missing_required);
    auto help = args.tryParse({"app", "remote", "add", "--help"});
    assert(!help && !help.exitCode() && help.status == parse_status::help);
    assert(help.message.find("app remote add") != std::string::npos);
    auto version = args.tryParse({"app", "--version"});
    assert(!version && !version.exitCode() && version.message == "1.2");
    assert(*name == "upstream" && *url == "x" && *verbose && args.command() == "remote");
}

static void conversions() {
    warguments args;
    args.setStyle(argument_style::windows);
    auto name = args.addParameter(L"/name");
    auto x = args.addParameter<double>(L"--x");
    assert(args.tryParse({L"app", L"/name:测试", L"--x", L"-3.5"}));
    assert(*name == L"测试" && *x == -3.5);
    assert(args.tryParse({L"app", L"--x=３"}).code == err::invalid_value);
    arguments custom;
    enum class Mode { a, b };
    strenum<Mode> modes{{Mode::a, "a"}, {Mode::b, "b"}};
    auto mode = custom.addParameter<Mode>("mode").choices(modes);
    auto retries = custom.addParameter<int>("retries").range(1, 3);
    auto color = custom.addParameter("color").choices({"red", "green"});
    assert(custom.tryParse({"app", "--mode=b", "--color=red"}));
    assert(*mode == Mode::b && !retries.provided() && *color == "red");
    assert(!custom.tryParse({"app", "--color=blue"}));
    assert(!custom.tryParse({"app", "--mode=c"}));
    auto n = custom.addParameter<int>("--hex").converter([](std::string_view s) {
        return std::stoi(std::string(s), nullptr, 16);
    });
    assert(custom.tryParse({"app", "--hex=ff"}) && *n == 255);
}

static void example() {
    arguments args("Image converter");
    std::string output;
    auto input = args.addPositional("input");
    args.addParameter({"-o", "--output"}, output).required().metavar("FILE");
    auto quality = args.addParameter<int>({"-q", "--quality"}).defaultValue(90).range(1, 100);
    auto verbose = args.addFlag({"-v", "--verbose"});
    assert(args.parse({"converter", "input.png", "-o", "output.jpg", "-v"}));
    assert(*input == "input.png" && output == "output.jpg" && *quality == 90 && *verbose);
    assert(!args.tryParse({"converter", "new.png", "-o", "bad.jpg", "-q101"}));
    assert(output == "output.jpg" && *input == "input.png" && *quality == 90 && *verbose);
}

static void inputRules() {
    arguments args;
    auto file = args.addParameter({"-f", "--file"});
    auto stdio = args.addFlag("--stdio");
    auto type = args.addParameter("--type");
    file.conflictsWith(stdio).message("choose one input");
    type.requiresParameter(file).message("--type requires --file");

    for (unsigned mask = 0; mask < 8; ++mask) {
        strings argv{"app"};
        if (mask & 4) argv.push_back("--type=png");
        if (mask & 2) argv.push_back("--stdio");
        if (mask & 1) argv.push_back("-fimage");
        auto result = args.tryParse(argv);
        const bool valid = mask == 0 || mask == 1 || mask == 2 || mask == 5;
        assert(bool(result) == valid);
        if (valid) {
            assert(file.provided() == bool(mask & 1) && *stdio == bool(mask & 2));
            assert(type.provided() == bool(mask & 4));
        } else if ((mask & 3) == 3) {
            assert(result.code == err::conflicting_options && result.message == "choose one input");
        } else {
            assert(result.code == err::missing_required && result.message == "--type requires --file");
        }
    }
    assert(*file == "image" && *type == "png" && !*stdio);
}

static void groupRules() {
    arguments args;
    auto a = args.addFlag("-a");
    auto b = args.addFlag("-b");
    auto c = args.addFlag("-c");
    auto d = args.addFlag("-d");
    args.exactlyOne(a, b).message("pick a or b");
    args.allOrNone(c, d);
    assert(args.tryParse({"app"}).message == "pick a or b");
    assert(args.tryParse({"app", "-ab"}).code == err::conflicting_options);
    assert(args.tryParse({"app", "-ac"}).code == err::missing_required);
    assert(args.tryParse({"app", "-aacd"}) && a.count() == 2);
    b.requiresAll(c, d);
    assert(!args.tryParse({"app", "-b"}));
    assert(args.tryParse({"app", "-bcd"}));
    auto e = args.addFlag("-e");
    e.requiresAny(a, c);
    arguments any;
    auto target = any.addFlag("--target");
    target.requiresAny(any.addFlag("-a"), any.addFlag("-b"));
    auto missing = any.tryParse({"app", "--target"});
    assert(missing.code == err::missing_required && missing.parameter == "--target" && missing.index == 1);
    assert(missing.message.find("--target -> -a, -b") != std::string::npos);
    assert(any.tryParse({"app", "--target", "-b"}));
    args.atLeastOne(d, e);
    assert(!args.tryParse({"app", "-a"}));
    assert(args.tryParse({"app", "-ae"}));

    arguments other;
    bool invalid = false;
    try { args.atMostOne(a, other.addFlag("-x")); }
    catch (const std::invalid_argument&) { invalid = true; }
    assert(invalid);
    invalid = false;
    try { args.atLeastOne(a, a); }
    catch (const std::invalid_argument&) { invalid = true; }
    assert(invalid);
}

static void conditionalRules() {
    using namespace scl2::arg_rules;
    arguments args;
    std::string mode = "file";
    auto m = args.addParameter("--mode", mode);
    auto file = args.addParameter("--path");
    auto host = args.addParameter("--host");
    auto port = args.addParameter<int>("--port");
    args.when(m.equals("file")).require(file).forbid(host, port);
    args.when(m.equals("network")).require(host, port).forbid(file);
    assert(args.tryParse({"app"})); // retained external values do not activate conditions
    assert(args.tryParse({"app", "--mode=network", "--host=x", "--port=80"}));
    assert(!args.tryParse({"app", "--mode=file", "--path=x", "--host=x"}));
    assert(mode == "network" && *port == 80 && *host == "x" && !file.provided());
    assert(args.tryParse({"app", "--mode=file", "--path=f"}));
    m.defaultValue("network");
    assert(!args.tryParse({"app"}));
    assert(args.tryParse({"app", "--host=x", "--port=22"}) && !m.provided());

    arguments nested;
    auto encrypt = nested.addFlag("--encrypt").global();
    auto& send = nested.addCommand("send");
    auto password = send.addParameter("--password");
    auto local = nested.addFlag("--local");
    bool rejected = false;
    try { send.atMostOne(local, password); }
    catch (const std::invalid_argument&) { rejected = true; }
    assert(rejected);
    auto key = send.addParameter("--key");
    auto cert = send.addParameter("--cert");
    send.require(implies(present(encrypt), present(password) || (present(key) && present(cert))))
        .message("missing credentials");
    assert(nested.tryParse({"app", "--encrypt"}));
    assert(nested.tryParse({"app", "send", "--encrypt", "--password=p"}));
    assert(nested.tryParse({"app", "send", "--encrypt", "--key=k"}).message == "missing credentials");
    assert(nested.tryParse({"app", "--encrypt", "send", "--key=k", "--cert=c"}));
    assert(nested.tryParse({"app", "send"}));
    warguments wide;
    auto first = wide.addFlag(L"--first");
    auto second = wide.addFlag(L"--second");
    wide.require(!present(first) || present(second)).message(L"缺少参数");
    assert(wide.tryParse({L"app", L"--first"}).message == L"缺少参数");
}

int main(int argc, char** argv) {
    inputRules();
    groupRules();
    conditionalRules();
    example();
    process(argc, argv);
    bindings();
    sequences();
    commands();
    conversions();
}
