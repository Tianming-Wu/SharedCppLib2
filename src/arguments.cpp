#include "arguments.hpp"
#ifdef _WIN32
#include "platform.hpp"
#endif
#include <iostream>
#include <set>

namespace scl2 {
using arg_detail::ascii;

namespace {
template<class C>
std::vector<std::basic_string<C>> copyArgs(int argc, const C* const* argv) {
    if (argc < 0 || (argc && !argv)) throw std::invalid_argument("invalid argv");
    std::vector<std::basic_string<C>> result;
    for (int i = 0; i < argc; ++i) {
        if (!argv[i]) throw std::invalid_argument("null argument");
        result.emplace_back(argv[i]);
    }
    return result;
}

template<class C>
bool positional(const arg_detail::spec<C>& s) {
    return s.type == arg_detail::kind::positional || s.type == arg_detail::kind::remainder;
}

template<class C>
bool negativeNumber(const std::basic_string<C>& text) {
    if (text.size() < 2 || text.front() != '-') return false;
    std::string bytes;
    for (C c : text) {
        if (static_cast<unsigned>(c) > 127) return false;
        bytes.push_back(static_cast<char>(c));
    }
    double d;
    auto end = bytes.data() + bytes.size();
    auto [p, ec] = std::from_chars(bytes.data(), end, d);
    return p == end && ec != std::errc::invalid_argument;
}
} // namespace

template<class C>
void basic_arguments<C>::setStyle(argument_style style) {
    if (parent_ || !specs_.empty() || !commands_.empty())
        throw std::logic_error("set style on root before registering arguments");
    style_ = style;
}

template<class C>
auto basic_arguments<C>::normalize(string_type name) const -> string_type {
    if (name.empty()) throw std::invalid_argument("empty option name");
    if (name.front() != '-' && !(style_ == argument_style::windows && name.front() == '/'))
        name = ascii<C>("--") + name;
    return name;
}

template<class C>
void basic_arguments<C>::registerSpec(std::unique_ptr<spec> item) {
    if (item->aliases.empty()) throw std::invalid_argument("missing argument name");
    std::set<string_type> used;
    for (auto& other : specs_) {
        if (positional(*item) && other->type == kind::remainder)
            throw std::invalid_argument("remainder must be last");
        used.insert(other->aliases.begin(), other->aliases.end());
    }
    for (auto& name : item->aliases) {
        if (!positional(*item)) {
            name = normalize(name);
            if (name == ascii<C>("-") || name == ascii<C>("--") || name == ascii<C>("/") ||
                name == ascii<C>("-h") || name == ascii<C>("--help") || name == ascii<C>("--version") ||
                (name[0] == '-' && name[1] != '-' && name.size() != 2) ||
                name.find_first_of(ascii<C>("=:")) != string_type::npos)
                throw std::invalid_argument("invalid or reserved option name");
        }
        if (name.empty() || name.find_first_of(ascii<C>(" \t\n")) != string_type::npos ||
            !used.insert(name).second) throw std::invalid_argument("invalid or duplicate argument name");
    }
    specs_.push_back(std::move(item));
}

template<class C>
auto basic_arguments<C>::addCommand(names n, string_type description) -> basic_arguments& {
    std::set<string_type> used;
    for (const auto& child : commands_) used.insert(child->aliases_.begin(), child->aliases_.end());
    if (n.list.empty()) throw std::invalid_argument("missing command name");
    for (const auto& a : n.list)
        if (a.empty() || a[0] == '-' || !used.insert(a).second)
            throw std::invalid_argument("invalid or duplicate command");
    auto child = std::make_unique<basic_arguments>(std::move(description));
    child->parent_ = this;
    child->style_ = style_;
    child->aliases_ = std::move(n.list);
    commands_.push_back(std::move(child));
    return *commands_.back();
}

template<class C>
auto basic_arguments<C>::usage() const -> string_type {
    string_type out = ascii<C>("Usage: ") + program_ + ascii<C>(" [options]");
    for (auto& p : specs_) {
        if (!positional(*p)) continue;
        bool optional = !p->required && !p->minimum;
        out += optional ? ascii<C>(" [") : ascii<C>(" <");
        out += p->metavar.empty() ? p->aliases.front() : p->metavar;
        if (p->maximum > 1) out += ascii<C>("...");
        out += optional ? ']' : '>';
    }
    if (!commands_.empty()) out += ascii<C>(requireCommand_ ? " <command>" : " [command]");
    return out;
}

template<class C>
auto basic_arguments<C>::help() const -> string_type {
    auto out = usage() + C('\n');
    if (!description_.empty()) out += C('\n') + description_ + C('\n');
    auto row = [&](const tokens& names, const string_type& desc, const spec* p = nullptr) {
        out += ascii<C>("  ");
        for (size_t i = 0; i < names.size(); ++i) {
            if (i) out += ascii<C>(", ");
            out += names[i];
        }
        if (p && p->maximum && !positional(*p)) {
            out += C(' ');
            if (!p->choiceText.empty()) out += C('{') + p->choiceText + C('}');
            else out += p->metavar.empty() ? ascii<C>("VALUE") : p->metavar;
            if (p->maximum > 1) out += ascii<C>("...");
        }
        if (!desc.empty()) out += C('\t') + desc;
        if (p && p->required) out += ascii<C>(" (required)");
        if (p && !p->defaultText.empty()) out += ascii<C>(" (default: ") + p->defaultText + C(')');
        out += C('\n');
    };
    if (std::any_of(specs_.begin(), specs_.end(), [](auto& p) { return positional(*p); })) {
        out += ascii<C>("\nPositional arguments:\n");
        for (auto& p : specs_) if (positional(*p)) row(p->aliases, p->description, p.get());
    }
    out += ascii<C>("\nOptions:\n  -h, --help\tShow this help message\n");
    if (!version_.empty()) out += ascii<C>("  --version\tShow version\n");
    for (auto scope = this; scope; scope = scope->parent_)
        for (auto& p : scope->specs_)
            if (!positional(*p) && (scope == this || p->global)) row(p->aliases, p->description, p.get());
    if (!commands_.empty()) {
        out += ascii<C>("\nCommands:\n");
        for (auto& child : commands_) row(child->aliases_, child->description_);
    }
    return out;
}

template<class C>
auto basic_arguments<C>::group(relation mode, std::optional<expression> condition,
                               std::vector<const spec*> members) -> rule& {
    auto visible = [&](const spec* p) {
        if (p->owner == this) return;
        if (p->global) {
            for (auto scope = parent_; scope; scope = scope->parent_)
                if (scope == p->owner) return;
        }
        throw std::invalid_argument("argument is outside this command's scope");
    };
    if (condition) {
        for (auto p : condition->refs) visible(p);
    } else if (members.empty()) {
        throw std::invalid_argument("empty argument group");
    }
    std::set<const spec*> unique;
    for (auto p : members) {
        visible(p);
        if (!unique.insert(p).second) throw std::invalid_argument("duplicate group member");
    }
    auto item = std::make_unique<rule>();
    item->relation = mode;
    item->condition = std::move(condition);
    item->members = std::move(members);
    rules_.push_back(std::move(item));
    return *rules_.back();
}

template<class C>
bool basic_arguments<C>::checkRules(const arg_detail::snapshot<C>& state, result_type& result) const {
    for (const auto& item : rules_) {
        const auto& members = item->members;
        // A standalone predicate must hold. A guarded group only applies when it holds.
        if (parent_) {
            auto available = [&](const spec* p) { return state.contains(p); };
            if (!std::all_of(members.begin(), members.end(), available) ||
                (item->condition && !std::all_of(item->condition->refs.begin(), item->condition->refs.end(), available)))
                throw std::logic_error("parse through the parent command for inherited rules");
        }
        if (item->relation == relation::predicate) {
            if (item->condition->test(state)) continue;
        } else if (item->condition && !item->condition->test(state)) {
            continue;
        }

        const auto n = static_cast<size_t>(std::count_if(members.begin(), members.end(),
            [&](const spec* p) { return state.at(p).provided(); }));
        auto code = argument_errc::missing_required;
        std::string_view message;
        switch (item->relation) {
            case relation::predicate:
                code = argument_errc::conflicting_options;
                message = "unsatisfied argument rule";
                break;
            case relation::exactlyOne:
                if (!n) { message = "expected exactly one of"; break; }
                [[fallthrough]];
            case relation::atMostOne:
                if (n <= 1) continue;
                code = argument_errc::conflicting_options;
                message = "mutually exclusive arguments";
                break;
            case relation::atLeastOne:
                if (n) continue;
                message = "expected at least one of";
                break;
            case relation::allOrNone:
                if (!n) continue;
                [[fallthrough]];
            case relation::all:
                if (n == members.size()) continue;
                message = "required together";
                break;
            case relation::none:
                if (!n) continue;
                code = argument_errc::conflicting_options;
                message = "forbidden arguments";
                break;
        }

        result.status = parse_status::error;
        result.code = code;
        string_type labels;
        bool first = true;
        auto describe = [&](const spec* p) {
            if (!first) labels += ascii<C>(", ");
            first = false;
            labels += p->aliases.front();
            const auto pos = state.at(p).index;
            if (result.parameter.empty() || pos < result.index) {
                result.parameter = p->aliases.front();
                result.index = pos;
            }
        };
        if (item->condition) {
            for (auto p : item->condition->refs) describe(p);
            if (!members.empty()) labels += ascii<C>(" -> ");
            first = true;
        }
        for (auto p : members) describe(p);
        result.message = item->text.empty() ? ascii<C>(message) + ascii<C>(": ") + labels : item->text;
        return false;
    }
    return true;
}

template<class C>
auto basic_arguments<C>::run(std::span<const string_type> argv, bool allowUnknown) -> result_type {
    using error = argument_errc;
    using occurrence = arg_detail::occurrence<C>;
    using index = std::map<string_type, spec*>;
    result_type result;
    auto fail = [&](error code, size_t pos, const string_type& name, std::string_view reason) {
        result.status = parse_status::error;
        result.code = code;
        result.index = pos;
        result.parameter = name;
        if (pos < argv.size()) result.value = argv[pos];
        result.message = ascii<C>(reason) + ascii<C>(": ") + name;
        return result;
    };

    std::map<spec*, typename spec::occurrences> seen;
    std::vector<size_t> unclaimed;
    std::vector<basic_arguments*> active;
    std::map<basic_arguments*, index> lookup;
    index globals;
    bool options = true;
    size_t i = 1;
    program_ = argv.empty() ? ascii<C>("program") : argv.front();
    for (auto scope = this; scope;) {
        active.push_back(scope);
        auto& table = lookup[scope];
        table = globals;
        std::vector<spec*> positions;
        std::vector<size_t> plain;
        for (auto& p : scope->specs_) {
            if (positional(*p)) {
                if (p->global) throw std::invalid_argument("positional argument cannot be global");
                positions.push_back(p.get());
                continue;
            }
            for (const auto& alias : p->aliases) {
                if (!table.emplace(alias, p.get()).second)
                    throw std::invalid_argument("argument shadows a global option");
                if (p->global) globals.emplace(alias, p.get());
            }
        }
        const bool windows = style_ == argument_style::windows;
        auto isOption = [&](const string_type& word) {
            return word.size() > 1 && (word.front() == '-' || (windows && word.front() == '/'));
        };
        basic_arguments* child = nullptr;
        size_t requiredPlain = 0;
        for (auto p : positions) requiredPlain += p->minimum;
        while (i < argv.size()) {
            const auto& word = argv[i];
            if (options && word == ascii<C>("--")) { options = false; ++i; continue; }
            if (options && (word == ascii<C>("--help") || word == ascii<C>("-h"))) {
                result.status = parse_status::help;
                result.message = scope->help();
                return result;
            }
            if (options && word == ascii<C>("--version") && !scope->version_.empty()) {
                result.status = parse_status::version;
                result.message = scope->version_;
                return result;
            }
            if (!options || !isOption(word) ||
                (!table.contains(word) && negativeNumber(word) && !positions.empty())) {
                if (options && plain.size() >= requiredPlain && !scope->commands_.empty()) {
                    for (auto& cmd : scope->commands_)
                        if (std::find(cmd->aliases_.begin(), cmd->aliases_.end(), word) != cmd->aliases_.end())
                            child = cmd.get();
                    if (child) {
                        child->program_ = scope->program_ + C(' ') + word;
                        ++i;
                        break;
                    }
                    if (scope->requireCommand_) return fail(error::unknown_command, i, word, "unknown command");
                }
                if (!positions.empty() && positions.back()->type == kind::remainder &&
                    plain.size() >= requiredPlain) options = false;
                plain.push_back(i++);
                continue;
            }

            // Resolve a short cluster before recording any flags, so parseKnown
            // can forward a partially unknown token intact.
            const size_t pos = i++;
            std::vector<spec*> matched;
            std::optional<string_type> attached;
            if (word[0] == '-' && word[1] != '-') {
                for (size_t j = 1; j < word.size(); ++j) {
                    auto it = table.find(string_type{C('-'), word[j]});
                    if (it == table.end()) { matched.clear(); break; }
                    matched.push_back(it->second);
                    if (it->second->maximum) {
                        if (j + 1 < word.size()) attached = word.substr(j + 1);
                        break;
                    }
                }
            } else {
                const size_t eq = word.find_first_of(ascii<C>(word[0] == '/' ? "=:" : "="));
                auto it = table.find(word.substr(0, eq));
                if (it != table.end()) matched.push_back(it->second);
                if (eq != string_type::npos) attached = word.substr(eq + 1);
            }
            if (matched.empty()) {
                if (!allowUnknown) return fail(error::unknown_option, pos, word, "unknown option");
                unclaimed.push_back(pos);
                continue;
            }
            for (auto p : matched) {
                auto& items = seen[p];
                const auto& name = p->aliases.front();
                if (!items.empty() && p->repetition == arg_detail::repeat::reject)
                    return fail(error::duplicate_option, pos, name, "duplicate option");
                occurrence item{pos, {}};
                if (p == matched.back() && attached) {
                    if (!p->maximum) return fail(error::invalid_value, pos, name, "flag takes no value");
                    item.values.push_back(*attached);
                }
                while (item.values.size() < p->maximum && i < argv.size()) {
                    const auto& value = argv[i];
                    if (isOption(value) && !(p->numeric && !table.contains(value) && negativeNumber(value))) break;
                    item.values.push_back(value);
                    ++i;
                }
                if (item.values.size() < p->minimum)
                    return fail(item.values.empty() ? error::missing_value : error::too_few_values,
                                pos, name, "missing value");
                items.push_back(std::move(item));
            }
        }

        // Leave enough tokens for later mandatory positional arguments.
        size_t cursor = 0;
        for (auto p : positions) {
            requiredPlain -= p->minimum;
            const auto available = plain.size() - cursor;
            const auto n = (std::min)(p->maximum, available > requiredPlain ? available - requiredPlain : 0);
            if (n < p->minimum)
                return fail(error::missing_required, string_type::npos, p->aliases.front(), "missing positional");
            if (n) {
                occurrence item{plain[cursor], {}};
                for (size_t j = 0; j < n; ++j) item.values.push_back(argv[plain[cursor++]]);
                seen[p].push_back(std::move(item));
            }
        }
        for (; cursor < plain.size(); ++cursor) {
            auto pos = plain[cursor];
            if (!allowUnknown) return fail(error::unexpected_positional, pos, argv[pos], "unexpected argument");
            unclaimed.push_back(pos);
        }
        if (!child && scope->requireCommand_)
            return fail(error::missing_required, string_type::npos, ascii<C>("command"), "missing command");
        scope = child;
    }

    arg_detail::snapshot<C> state;
    for (auto scope : active) {
        auto& table = lookup.at(scope);
        for (auto& p : scope->specs_) {
            const auto& items = seen[p.get()];
            const auto& name = p->aliases.front();
            if (items.empty() && p->required)
                return fail(error::missing_required, string_type::npos, name, "missing required argument");
            auto check = [&](const tokens& names, bool dependency) {
                for (const auto& other : names) {
                    auto it = table.find(normalize(other));
                    if (it == table.end() || it->second == p.get())
                        throw std::invalid_argument("invalid argument constraint");
                    const bool provided = !seen[it->second].empty();
                    if (!items.empty() && provided != dependency) return false;
                }
                return true;
            };
            if (!check(p->conflicts, false))
                return fail(error::conflicting_options, items.front().index, name, "conflicting options");
            if (!check(p->dependencies, true))
                return fail(error::missing_required, items.front().index, name, "missing dependency");
            auto& staged = state[p.get()];
            staged.index = items.empty() ? string_type::npos : items.front().index;
            staged.value = p->prepare(items, result);
            if (!result) return result;
        }
    }
    for (auto scope : active)
        if (!scope->checkRules(state, result)) return result;

    std::sort(unclaimed.begin(), unclaimed.end());
    for (auto pos : unclaimed) result.remaining.push_back(argv[pos]);
    for (auto scope : active) {
        for (auto& p : scope->specs_) {
            auto& value = state.at(p.get()).value;
            if (value.has_value()) p->commit(value);
        }
    }
    auto reset = [&](auto& self, basic_arguments& scope) -> void {
        scope.path_.clear();
        for (auto& p : scope.specs_) p->count = 0;
        for (auto& child : scope.commands_) self(self, *child);
    };
    reset(reset, *this);
    for (auto& [p, items] : seen) p->count = items.size();
    for (size_t j = 0; j < active.size(); ++j)
        for (size_t k = j + 1; k < active.size(); ++k)
            active[j]->path_.push_back(active[k]->aliases_.front());
    return result;
}

template<class C>
auto basic_arguments<C>::tryParse(std::span<const string_type> argv) -> result_type {
    return run(argv, false);
}
template<class C>
auto basic_arguments<C>::parseKnown(std::span<const string_type> argv) -> result_type {
    return run(argv, true);
}
template<class C>
auto basic_arguments<C>::parse(std::span<const string_type> argv) -> result_type {
    auto result = tryParse(argv);
    if (!result) {
        bool error = result.status == parse_status::error;
        auto print = [&](auto& stream) {
            stream << result.message;
            if (!result.message.ends_with(C('\n'))) stream << C('\n');
        };
        if constexpr (std::same_as<C, char>) print(error ? std::cerr : std::cout);
        else print(error ? std::wcerr : std::wcout);
    }
    return result;
}
template<class C>
auto basic_arguments<C>::tryParse(int argc, const C* const* argv) -> result_type {
    return tryParse(copyArgs(argc, argv));
}
template<class C>
auto basic_arguments<C>::parse(int argc, const C* const* argv) -> result_type {
    return parse(copyArgs(argc, argv));
}
template<class C>
auto basic_arguments<C>::parseKnown(int argc, const C* const* argv) -> result_type {
    return parseKnown(copyArgs(argc, argv));
}
#ifdef _WIN32
template<class C>
auto basic_arguments<C>::parseProcessArguments() -> result_type {
    platform::windows::wargProvider args;
    if (!args.argv) throw std::runtime_error("CommandLineToArgvW failed");
    if constexpr (std::same_as<C, wchar_t>) return parse(args.argc, args.argv);
    else {
        tokens utf8;
        for (int i = 0; i < args.argc; ++i) utf8.push_back(wstr_to_str(args.argv[i]));
        return parse(utf8);
    }
}
#endif

template class basic_arguments<char>;
template class basic_arguments<wchar_t>;
} // namespace scl2
