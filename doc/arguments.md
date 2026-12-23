# arguments — declarative command-line parsing

[中文](zh_CN/arguments.md)

Declare options, flags and positional arguments before calling `parse`. Requires C++23.

```cmake
find_package(SharedCppLib2 REQUIRED)
target_link_libraries(converter PRIVATE SharedCppLib2::arguments)
```

```cpp
#include <arguments.hpp>
#include <iostream>

int main(int argc, char** argv) {
    scl2::arguments args("Image converter");
    std::string output;
    auto input = args.addPositional("input");
    args.addParameter({"-o", "--output"}, output).required().metavar("FILE");
    auto quality = args.addParameter<int>({"-q", "--quality"}).defaultValue(90).range(1, 100);
    auto verbose = args.addFlag({"-v", "--verbose"});

    if (auto result = args.parse(argc, argv); !result)
        return result.exitCode();

    if (*verbose)
        std::cout << *input << " -> " << output << " (" << *quality << ")\n";
}
```

```console
$ converter input.png -o output.jpg -v
input.png -> output.jpg (90)
```

## Migrating from the old API

Construct the parser with an optional description. Move `argc, argv` to the final
`parse` call. Replace the third default argument with `.defaultValue(...)` and
check `.provided()` after parsing. Replace `addEnum` with `.choices(...)` and
primary/secondary commands with nested `addCommand` calls. Rebuild consumers.
The old query API and parse policies have been removed.

## Values and ownership

`addParameter<int>("port")` owns its value. With an external `int port`,
`addParameter("port", port)` binds to that variable. Both return a copyable
`scl2::argument_handle<int>`. The parser owns the declaration. Keep it and
external targets alive while using handles. Adding declarations preserves handles.

- `value()`, `*` and `->` access the target directly, with const overloads.
  `provided()` and `count()` report explicit occurrences in the last successful parse.
- Missing external values keep their current contents. Initialize them before reading.
  Missing owned values are value-initialized. Flags reset to false, counters to zero
  and optional values to nullopt. Explicit defaults override these rules on each parse.
  A flag with a true default switches to false when supplied.
- Only the selected command chain writes values. Inactive handles have zero occurrences.
  Help, version and input errors preserve previous values, counts and command path.
  Conversion and validation finish before assignment. User callbacks with side effects
  or throwing assignment operators cannot be rolled back.

## Grammar

```cpp
scl2::arguments args;
args.requireCommand();
auto verbosity = args.addCount("-v").global();
auto& build = args.addCommand({"build", "b"});
auto includes = build.addParameter<std::vector<std::string>>("-I").append();
auto files = build.addPositional<std::vector<std::string>>("files")
                  .nargs(scl2::nargs::oneOrMore);

auto result = args.tryParse({"tool", "b", "-vv", "-Iinc", "-I", "sdk", "--", "-main.cpp"});
// args.command() == "build", *verbosity == 2, includes.count() == 2
// *includes == {"inc", "sdk"}, files->front() == "-main.cpp"
```

- Bare option names expand to `--name`. Register short aliases explicitly.
  `--key=value`, `--key value`, `-kvalue` and clustered flags work. The first
  value-taking short option consumes the rest of its cluster. Set
  `args.setStyle(scl2::argument_style::windows)` before registration to also
  allow explicit slash names such as `/out:file`.
- Flags never consume the next word. Signed numeric values can follow a space.
  For option-like strings use `--key=--text`. An empty string is a value.
  `--` ends option and command recognition. `addRemainder("tail")` captures
  the first remaining positional and all subsequent tokens verbatim.
- Scalar positionals are mandatory unless optional. Use `.required()` for options.
  `std::array<T,N>` consumes N values. A vector or matching SCL2 string list
  takes one value per option or one or more as a positional. Set `.nargs(n)` or
  `.nargs(scl2::nargs::optional)`, `zeroOrMore`, `oneOrMore` explicitly.
  Variable-length options greedily consume ordinary words. Use `--` before trailing positionals.
- Repetition replaces earlier values. Use `.append()` for lists or
  `.rejectDuplicates()` to reject repetition. `addCount` counts occurrences.
  `.conflictsWith("--other")` and `.requiresParameter("--other")` check explicit presence.
- Commands nest. Parent options must precede a command unless declared `.global()`.
  `commandPath()` returns canonical names. Use `requireCommand()` on each mandatory level.

## Cross-argument rules

```cpp
scl2::arguments args;
auto file = args.addParameter({"-f", "--file"});
auto stdio = args.addFlag("--stdio");
auto type = args.addParameter("--type");
args.atMostOne(file, stdio).message("Choose one input source");
type.requiresParameter(file).message("--type requires --file");
```

Here no input is required. Replace `atMostOne` with `exactlyOne` to require a source.
`file.conflictsWith(stdio)` is equivalent to the two-member exclusion.
Use `atLeastOne` or `allOrNone` for other groups, and `requiresAny` or
`requiresAll` for dependencies. A handle can participate in multiple groups.
Count each explicitly supplied handle once, even with repeated options or aliases.

```cpp
using namespace scl2::arg_rules;
auto mode = args.addParameter("--mode").choices({"file", "stream"});
args.when(mode.equals("file")).require(file).forbid(stdio);
args.require(implies(mode.equals("stream"), present(stdio) && !present(file)));
```

Compose predicates with `!`, `&&`, `||` and `implies`. `present` checks explicit
presence. `equals` compares the converted input or an explicit default.
It returns false for omitted arguments without a declared default, even if
the external variable retains a matching value. Handle rules run in registration
order after conversion, before assignment. The first failure stops parsing.
Use handles from this command or global handles inherited from ancestors.
Register rules involving inherited options on the child and parse through the root.

## Conversion and validation

Use matching standard or SCL2 strings, filesystem paths, integers, floating-point
numbers or booleans (`true/false`, `yes/no`, `on/off`, `1/0`). For custom types use
`.converter(fn)` on a scalar or list element, specialize `scl2::argument_converter<T>::parse`,
or implement `deserialize` or `deserialise`. Report conversion failure by throwing
a standard exception. Targets should be default-constructible, copyable and assignable.

Use `.choices({"red", "green"})` for a string whitelist, or
`.choices({{"low", Level::low}, {"high", Level::high}})` for an enum.
An existing `scl2::strenum` mapping is also accepted. Use `.range(low, high)` for
inclusive bounds and `.validate(predicate, message)` to check the final typed value.

## Input and diagnostics

All input forms include the executable at index zero. Pass argc/argv, a span of
strings, a string list or a braced list. Use `scl2::warguments` for wide input.
On Windows `parseProcessArguments()` reads the Unicode process command line
and converts it to UTF-8 for the narrow parser. Explicit argv is used as supplied.

`parse` prints help/version to stdout and errors to stderr. `tryParse` is silent.
`parseKnown` is silent and returns unmatched tokens in `remaining` in input order.
The parser never exits. The result converts to true only on success. Help and
version return exit code 0, input errors 2. Inspect `status`, `code`, `parameter`,
`value`, `index` (option or positional index, npos if absent) and `message`.
Invalid declarations can throw standard exceptions.

Use `.help(text)` and `.metavar(text)` on handles. Call `usage()` or `help()`
on the parser to format text. The names `-h`, `--help` and `--version` are reserved.
Call `setVersion(text)` to enable version output.
