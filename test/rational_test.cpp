#include "rational.hpp"

#include <cassert>
#include <random>
#include <type_traits>

using Q = scl2::num::rational64;
static_assert(std::is_trivially_copyable_v<Q>);
static_assert(!std::is_constructible_v<Q, double>);
static_assert(Q(INT64_MIN, 3) < Q(INT64_MIN, 5));
static_assert(Q(INT64_MAX - 1, INT64_MAX) > Q(INT64_MAX - 2, INT64_MAX - 1));
static_assert(Q(INT64_MIN) < Q(-1, INT64_MAX));
static_assert(Q(2, 4) <= Q(1, 2) && Q(1, 2) < 1 && -1 < Q(-1, 2));
static_assert(Q(0, INT64_MIN) == 0);
static_assert(Q(INT64_MIN, INT64_MIN) == 1);
static_assert(Q(6, -8) == Q(-3, 4));
static_assert(Q(1, 6) + Q(1, 3) == Q(1, 2));
static_assert(Q(INT64_MIN) - Q(INT64_MIN) == 0);
static_assert(Q(INT64_MAX, 2) + Q(INT64_MAX, 2) == INT64_MAX);
static_assert(Q(INT64_MAX, 3) * Q(3, INT64_MAX) == 1);
static_assert(Q(INT64_MIN) / Q(INT64_MIN) == 1);
static_assert(Q(2, 3).pow(-3) == Q(27, 8));
static_assert(Q(-1).pow(INT64_MIN) == 1);
static_assert(1 - Q(2, 3) == Q(1, 3));

template<class E, class F>
static void fails(F f) {
    try { f(); assert(false); } catch (const E&) {}
}

int main() {
    fails<std::domain_error>([] { Q(1, 0); });
    fails<std::domain_error>([] { (void)(Q(0) / Q(0)); });
    fails<std::overflow_error>([] { Q{UINT64_MAX}; });
    fails<std::overflow_error>([] { Q(1, INT64_MIN); });
    fails<std::overflow_error>([] { (void)-Q(INT64_MIN); });
    fails<std::overflow_error>([] { (void)(Q(INT64_MIN) - 1); });
    fails<std::overflow_error>([] { (void)(Q(INT64_MIN) + Q(INT64_MIN)); });
    fails<std::overflow_error>([] { (void)(Q(INT64_MAX) * 2); });

    // Independently form unreduced fractions in a safe range.
    std::mt19937 gen(83);
    std::uniform_int_distribution<int64_t> value(-1000000, 1000000);
    for (int i = 0; i < 10000; ++i) {
        const int64_t a = value(gen), b = value(gen), c = value(gen), d = value(gen);
        if (!b || !d) continue;
        const Q x(a, b), y(c, d);
        assert(x.denominator() > 0);
        assert(std::gcd(x.numerator(), x.denominator()) == 1);
        assert((x <=> y) == (x.numerator() * y.denominator() <=> y.numerator() * x.denominator()));
        assert(x + y == Q(a*d + b*c, b*d));
        assert(x - y == Q(a*d - b*c, b*d));
        assert(x * y == Q(a*c, b*d));
        if (c) assert(x / y == Q(a*d, b*c));
    }
}
