#pragma once

#include <compare>
#include <concepts>
#include <cstdint>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace scl2::num {

// Reduced n/d with d > 0. Checked fixed-width arithmetic, no heap storage.
// Throws overflow_error if an intermediate cannot be represented.
class rational64 {
    using I = std::int64_t;
    using U = std::uint64_t;
    I n_ = 0;
    I d_ = 1;

    [[noreturn]] static void overflow() {
        throw std::overflow_error("rational64: exact intermediate out of range");
    }

    static constexpr I checked(std::integral auto v) {
        if constexpr (std::numeric_limits<decltype(v)>::digits > 63) {
            if (v > INT64_MAX) overflow();
        }
        return static_cast<I>(v);
    }

    static constexpr U magnitude(I n) { return n < 0 ? U(0) - U(n) : U(n); }

    static constexpr I signed_value(U n, bool negative) {
        if (n <= U(INT64_MAX)) return negative ? -I(n) : I(n);
        if (negative && n == U(INT64_MAX) + 1) return INT64_MIN;
        overflow();
    }

    static constexpr I mul(I a, I b) {
        if (b == 1) return a;
        if (a == 1) return b;
        if (b && magnitude(a) > UINT64_MAX / magnitude(b)) overflow();
        return signed_value(magnitude(a) * magnitude(b), (a < 0) != (b < 0));
    }

    constexpr rational64 combine(rational64 b, bool subtract) const {
        const I g = d_ == b.d_ ? d_ : std::gcd(d_, b.d_);
        const I left = mul(n_, b.d_ / g), right = mul(b.n_, d_ / g);
        // Do not negate INT64_MIN to subtract. Reduce before building the denominator.
        const bool neg = left < 0;
        const bool rhs_neg = (right < 0) != subtract;
        const U x = magnitude(left), y = magnitude(right);
        if (neg == rhs_neg && x > UINT64_MAX - y) overflow();
        const U sum = neg == rhs_neg ? x + y : (x >= y ? x - y : y - x);
        const I h = g == 1 ? 1 : I(std::gcd(sum, U(g)));
        rational64 result;
        result.n_ = signed_value(sum / h, x >= y ? neg : rhs_neg);
        result.d_ = mul(d_ / g, b.d_ / h);
        return result;
    }

public:
    constexpr rational64() = default;
    constexpr rational64(std::integral auto n) : n_(checked(n)) {}
    constexpr rational64(std::integral auto numerator, std::integral auto denominator) {
        const I n = checked(numerator), d = checked(denominator);
        if (!d) throw std::domain_error("rational64: division by zero");
        if (d == 1) { n_ = n; return; }
        const U g = std::gcd(magnitude(n), magnitude(d));
        n_ = signed_value(magnitude(n) / g, (n < 0) != (d < 0));
        d_ = signed_value(magnitude(d) / g, false);
    }

    constexpr I numerator() const noexcept { return n_; }
    constexpr I denominator() const noexcept { return d_; }
    constexpr bool is_integer() const noexcept { return d_ == 1; }

    friend constexpr bool operator==(rational64, rational64) = default;
    // Compare continued fractions. Taking reciprocals reverses the ordering.
    friend constexpr std::strong_ordering operator<=>(rational64 a, rational64 b) {
        if (a.d_ == b.d_ || (a.n_ < 0) != (b.n_ < 0)) return a.n_ <=> b.n_;
        U x = magnitude(a.n_), y = magnitude(b.n_), u = U(a.d_), v = U(b.d_);
        bool reverse = a.n_ < 0;
        for (;;) {
            const U m = x / u, n = y / v;
            if (m != n) return reverse ? n <=> m : m <=> n;
            const U r = x % u, s = y % v;
            if (!r || !s) return reverse ? s <=> r : r <=> s;
            x = u; u = r;
            y = v; v = s;
            reverse = !reverse;
        }
    }

    constexpr rational64 operator-() const {
        return rational64(signed_value(magnitude(n_), n_ >= 0), d_);
    }

    friend constexpr rational64 operator+(rational64 a, rational64 b) {
        return a.combine(b, false);
    }
    friend constexpr rational64 operator-(rational64 a, rational64 b) {
        return a.combine(b, true);
    }
    friend constexpr rational64 operator*(rational64 a, rational64 b) {
        if (a.d_ == 1 && b.d_ == 1) return mul(a.n_, b.n_);
        const I g = I(std::gcd(magnitude(a.n_), U(b.d_)));
        const I h = I(std::gcd(magnitude(b.n_), U(a.d_)));
        rational64 result;
        result.n_ = mul(a.n_ / g, b.n_ / h);
        result.d_ = mul(a.d_ / h, b.d_ / g);
        return result;
    }
    friend constexpr rational64 operator/(rational64 a, rational64 b) {
        if (!b.n_) throw std::domain_error("rational64: division by zero");
        return rational64(a.n_, b.n_) * rational64(b.d_, a.d_);
    }

    constexpr rational64 pow(I exponent) const {
        rational64 base = exponent < 0 ? rational64(d_, n_) : *this;
        rational64 result(1);
        for (U k = magnitude(exponent); k; k >>= 1) {
            if (k & 1) result = result * base;
            if (k > 1) base = base * base;
        }
        return result;
    }
};

} // namespace scl2::num
