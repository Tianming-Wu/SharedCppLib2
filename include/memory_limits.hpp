#pragma once

#if defined(__cpp_concepts)
#include <concepts>
#endif
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace scl2 {

// Logical sizes per operation. Zero is a real limit, including for empty containers.
struct memory_limits {
    static constexpr std::size_t unlimited = static_cast<std::size_t>(-1);
    std::size_t max_input_bytes = unlimited;
    std::size_t max_output_bytes = unlimited;
    std::size_t max_depth = unlimited; // root at depth zero
    std::size_t max_nodes = unlimited;
    std::size_t max_pixels = unlimited;
    std::size_t max_array_growth = unlimited;
    std::size_t max_string_bytes = unlimited;

    static constexpr memory_limits compatible() noexcept { return {}; }

    static constexpr memory_limits untrusted() noexcept {
        return {16u << 20, 64u << 20, 128, 250000, 1u << 24, 65536, 4u << 20};
    }
};

enum class limit_kind { input_bytes, output_bytes, depth, nodes, pixels, array_growth, frame_bytes, string_bytes };

struct resource_limit_exceeded : std::runtime_error {
    limit_kind kind;
    std::size_t limit;
    resource_limit_exceeded(limit_kind k, std::size_t n)
        : std::runtime_error("scl2: resource limit exceeded"), kind(k), limit(n) {}
};

inline void check_limit(limit_kind kind, std::size_t limit, std::size_t used,
                        std::size_t extra = 0) {
    if (used > limit || extra > limit - used)
        throw resource_limit_exceeded(kind, limit);
}

namespace detail {
struct parse_budget {
    memory_limits limits;
    std::size_t nodes = 0;
    std::size_t depth = 0;

    void node(std::size_t level, std::size_t amount = 1) {
        check_limit(limit_kind::depth, limits.max_depth, level);
        check_limit(limit_kind::nodes, limits.max_nodes, nodes, amount);
        nodes += amount;
    }

    void string_bytes(std::size_t used, std::size_t extra = 0) const {
        check_limit(limit_kind::string_bytes, limits.max_string_bytes, used, extra);
    }

    struct scope {
        parse_budget& budget;
        std::size_t previous;
        explicit scope(parse_budget& b, std::size_t extra = 1)
            : budget(b), previous(b.depth) {
            check_limit(limit_kind::depth, b.limits.max_depth, previous, extra);
            b.depth += extra;
        }
        ~scope() { budget.depth = previous; }
    };
};
} // namespace detail

#if defined(__cpp_concepts)
// Test the actual operation, including all arguments preceding the limits.
template<class Operation, class... Args>
concept accepts_memory_limits = std::invocable<Operation, Args..., const memory_limits&>;

// Explicit module opt-in. Check an operation-specific concept before dispatch.
template<class T>
concept has_memory_limit_setter = requires(T& instance, const memory_limits& limits) {
    { instance.set_memory_limits(limits) } -> std::same_as<void>;
};

template<class T>
concept has_memory_limits = has_memory_limit_setter<T> || requires {
    typename T::memory_limits_type;
    requires std::same_as<typename T::memory_limits_type, memory_limits>;
};

#endif

} // namespace scl2
