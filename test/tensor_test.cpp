#include "tensor.hpp"

#include <cassert>
#include <complex>
#include <memory>

using scl2::matrix;

template<class T>
concept has_inverse = requires(const matrix<T>& m) { m.inverse(); };

template<class T>
concept has_product = requires(const matrix<T>& m) { m * m; };

// An expression value with no ordering, default constructor, division or +=.
struct expression {
    int value;
    explicit expression(int v) : value(v) {}
    expression(expression&&) = default;
    expression& operator=(expression&&) = default;
    friend expression operator+(const expression& a, const expression& b) {
        return expression(a.value + b.value);
    }
    friend expression operator*(const expression& a, const expression& b) {
        return expression(a.value * b.value);
    }
};

static_assert(has_product<expression> && !has_inverse<expression>);
static_assert(!has_product<std::string>);
static_assert(!has_inverse<int> && has_inverse<double>);
static_assert(has_inverse<std::complex<double>>);

int main() {
    matrix<int> m(2, 3, [](size_t i, size_t j) { return int(3 * i + j + 1); });
    auto scaled = m * 2;
    scaled *= scaled(0, 0);
    assert(scaled == m * 4);
    auto t = m.transpose();
    auto product = scl2::matmul(m, t);
    assert(product(0, 0) == 14 && product(1, 0) == 32 && product(1, 1) == 77);
    assert(t.transpose() == m && m + m == m * 2);
    assert(m - m == matrix<int>::zero(2, 3));
    assert(m.all([](int x) { return x > 0; }) && m.any([](int x) { return x == 6; }));
    assert(m.slice_rows()[1].as_matrix() == m.submatrix(1, 0, 1, 3));
    assert(m.slice_columns()[2].as_matrix() == m.submatrix(0, 2, 2, 1));
    size_t count = 0;
    for (auto&& [pos, value] : m.elems()) {
        assert(&value == &m[pos]);
        ++count;
    }
    assert(count == 6);
    try { auto rows = m.row_elems(2); (void)rows.begin(); assert(false); }
    catch (const std::out_of_range&) {}
    m.resize(3, 2);
    assert(m(1, 1) == 5 && m(2, 1) == 0);
    m.resize(1, 4);
    assert(m(0, 1) == 2 && m(0, 2) == 0);
    auto moved = std::move(m);
    assert(m.empty() && moved.cols() == 4);
    assert(matrix<int>(2, 0) * matrix<int>(0, 3) == matrix<int>::zero(2, 3));
    try { (void)(t * t); assert(false); } catch (const std::runtime_error&) {}
    try { matrix<int> huge(SIZE_MAX, 2); assert(false); } catch (const std::length_error&) {}
    try { (void)t.submatrix(1, 0, SIZE_MAX, 1); assert(false); } catch (const std::out_of_range&) {}

    auto a = matrix<double>::identity(2);
    a(0, 0) = 0;
    a(0, 1) = a(1, 0) = 1;
    assert(a * a.inverse() == matrix<double>::identity(2));
    try { (void)matrix<double>::zero(2, 2).inverse(); assert(false); }
    catch (const std::runtime_error&) {}
    using C = std::complex<double>;
    matrix<C> c(1, 1, C(0, 1));
    assert(c.inverse()(0, 0) == C(0, -1));

    matrix<expression> e(1, 2, [v = std::make_unique<int>(3)](size_t, size_t) {
        return expression(*v);
    });
    auto sum = e + e;
    assert((sum * matrix<expression>::identity(2))(0, 1).value == 6);

    scl2::vector<double> v{3, 4};
    scl2::vector<int> small{1, 2}, large{2, 4}, zero{0, 0};
    assert(small.is_parallel(large) && large.is_parallel(zero));
    assert(v.length() == 5 && scl2::dot(v, v) == 25);
    assert(v.horizontal() + v.horizontal() == (v * 2).horizontal());
    assert((v.vector_projection(v) - v).length() < 1e-12);
    scl2::tensor<3, int> cube({2, 3, 4});
    cube(1, 2, 3) = 42;
    assert(std::as_const(cube)(1, 2, 3) == 42 && cube(0, 0, 0) == 0);
}
