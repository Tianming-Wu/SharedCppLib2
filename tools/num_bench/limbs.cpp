// Standalone experiment. See doc/zh_CN/number-performance.md.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <vector>
#include <type_traits>
#include "../../include/rational.hpp"

namespace {
using Words = std::vector<uint32_t>;
using Digits = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;
volatile uint64_t sink;

// Little endian, including decimal digits. Convert outside the timed region.
Digits decimal(const Words& w) {
    Digits out;
    for (auto it = w.rbegin(); it != w.rend(); ++it) {
        uint64_t carry = *it;
        for (auto& d : out) {
            carry += uint64_t(d) << 32;
            d = uint8_t(carry % 10);
            carry /= 10;
        }
        while (carry) {
            out.push_back(uint8_t(carry % 10));
            carry /= 10;
        }
    }
    return out;
}

// Both kernels include zeroing and carry propagation. Inputs and output do not alias.
template<class V>
void multiply(const V& a, const V& b, V& out) {
    out.assign(a.size() + b.size(), 0);
    for (size_t i = 0; i < a.size(); ++i) {
        using Wide = std::conditional_t<sizeof(typename V::value_type) == 1, uint32_t, uint64_t>;
        Wide carry = 0;
        for (size_t j = 0; j < b.size(); ++j) {
            const Wide t = Wide(a[i]) * b[j] + out[i+j] + carry;
            if constexpr (sizeof(typename V::value_type) == 1) {
                out[i+j] = uint8_t(t % 10);
                carry = t / 10;
            } else {
                out[i+j] = uint32_t(t);
                carry = t >> 32;
            }
        }
        out[i+b.size()] = static_cast<typename V::value_type>(carry);
    }
    while (!out.empty() && out.back() == 0) out.pop_back();
}

template<class F>
double median_ns(int n, F work) {
    std::array<double, 7> times{};
    for (int sample = -1; sample < int(times.size()); ++sample) {
        uint64_t checksum = 0;
        const auto start = Clock::now();
        for (int i = 0; i < n; ++i) checksum += work(unsigned(i) & 15);
        const auto stop = Clock::now();
        sink = checksum;
        if (sample >= 0)
            times[sample] = std::chrono::duration<double, std::nano>(stop-start).count() / n;
    }
    std::sort(times.begin(), times.end());
    return times[3];
}

template<class V>
double bench(const std::array<V, 16>& a, int n, bool reuse) {
    V scratch;
    return median_ns(n, [&](unsigned i) {
        V fresh;
        auto& out = reuse ? scratch : fresh;
        multiply(a[i], a[(i+1)&15], out);
        return uint64_t(out.front()) + out.back();
    });
}
} // namespace

int main() {
#ifdef _MSC_VER
    std::printf("MSVC %d\n", _MSC_FULL_VER);
#endif
    std::mt19937 rng(812);
    // Same positive inputs. The product fits in a signed 64-bit integer.
    std::array<int64_t, 16> small;
    std::array<Words, 16> one;
    std::mt19937 small_rng(813);
    for (unsigned i = 0; i < small.size(); ++i) {
        small[i] = (small_rng() >> 2) | (1 << 29);
        one[i] = {uint32_t(small[i])};
    }
    constexpr int count = 2000000;
    auto native = median_ns(count, [&](unsigned i) { return small[i] * small[(i+1)&15]; });
    using Q = scl2::num::rational64;
    auto checked = median_ns(count, [&](unsigned i) {
        return (Q(small[i]) * Q(small[(i+1)&15])).numerator();
    });
    auto fresh_one = bench(one, count, false);
    auto reused_one = bench(one, count, true);
    std::printf("30-bit: int64 %.2f, rational64 %.2f, word-fresh %.2f, word-reuse %.2f ns/product\n",
                native, checked, fresh_one, reused_one);
    std::puts("bits  digit-fresh  word-fresh  word-reuse (ns/product)");
    for (unsigned bits : {64, 256, 1024, 4096}) {
        std::array<Words, 16> w;
        std::array<Digits, 16> d;
        for (size_t i = 0; i < w.size(); ++i) {
            w[i].resize(bits / 32);
            for (auto& limb : w[i]) limb = rng();
            w[i].back() |= uint32_t(1) << 31;
            d[i] = decimal(w[i]);
        }
        for (size_t i = 0; i < w.size(); ++i) {
            Words product;
            Digits reference;
            multiply(w[i], w[(i+1)&15], product);
            multiply(d[i], d[(i+1)&15], reference);
            if (decimal(product) != reference) throw std::logic_error("product mismatch");
        }
        int n = std::max(16, 160000000 / int(bits*bits));
        auto digits = bench(d, n, false);
        auto fresh = bench(w, std::max(4000, n), false);
        auto reuse = bench(w, std::max(4000, n), true);
        std::printf("%4u %12.1f %11.1f %11.1f\n", bits, digits, fresh, reuse);
    }
}
