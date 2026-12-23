/*
    Maths module for SharedCppLib2.

    Tensors are implemented as a generalization of vectors and matrices.
    A tensor is a multi-dimensional array of values, where the number of dimensions
    is called the order of the tensor. A vector is a first-order tensor, and a matrix
    is a second-order tensor. A scalar is a zero-order tensor.

    standard: cxx23
*/
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <cstdint>
#include <cstddef>
#include <concepts>
#include <type_traits>
#include <generator>
#include <utility>
#include <initializer_list>
#include <vector>
#include <array>
#include <tuple>
#include <stdexcept>

// On C++23 I do whatever I like. This is template anyway.
#include <functional>

#include "scldefs.hpp"

namespace scl2 {

// Legacy ordered arithmetic check. Tensor storage does not require ordering.
// For general algorithms to check whether the template argument
// support everything needed for operations.
template<typename T>
concept is_mathematical =
    requires(T a, T b) {
        { a + b } -> std::convertible_to<T>;
        { a - b } -> std::convertible_to<T>;
        { a * b } -> std::convertible_to<T>;
        { a / b } -> std::convertible_to<T>;
        { a > b } -> std::convertible_to<bool>;
        { a < b } -> std::convertible_to<bool>;
        { a == b } -> std::convertible_to<bool>;
    };

/*
    Vector is first-order tensor, and matrix is second-order tensor.
    Scalar is zero-order tensor. Higher orders support storage and indexing only.
*/
template<unsigned int N, typename T>
class tensor;

/*
    Basis is a set of tensors that span a space. Not only for vector, higher-order tensors can also have basis.
    The basis is used to represent the coordinates of a tensor in a different space. It is also used for change of basis.
*/
template<unsigned int N, typename T>
class basis;

using std::size_t;

template<unsigned int N>
using pos_t = std::array<std::size_t, N>;

// 便捷别名：scalar / vector / matrix = 0 / 1 / 2 阶张量。
// 必须在各特化被引用前声明，因此放在主模板前向声明之后。
template<typename T>
using scalar = tensor<0, T>;
template<typename T>
using vector = tensor<1, T>;
template<typename T>
using matrix = tensor<2, T>;

template<typename T>
class tensor<0, T> {
private:
    T data_;
public:
    using pos_type = pos_t<0>;
    using dim_type = pos_type;

    tensor(const T& val = T{}) : data_(val) {}

    operator T&() { return data_; }
    operator const T&() const { return data_; }

    tensor& operator=(const T& val) { data_ = val; return *this; }

public:
    constexpr unsigned int order() const { return 0; }
    constexpr dim_type dimensions() const noexcept { return {}; }

};


/*
    Vector
*/
template<typename T>
class tensor<1, T> : private std::vector<T>
{
public:
    using std::vector<T>::size;
    using std::vector<T>::operator[];
    using pos_type = pos_t<1>;
    using dim_type = pos_type;

    tensor() : std::vector<T>(), m_direction(scl2::Direction::Vertical) {}
    tensor(size_t size) : std::vector<T>(size), m_direction(scl2::Direction::Vertical) {}
    tensor(size_t size, const T& value) : std::vector<T>(size, value), m_direction(scl2::Direction::Vertical) {}

    tensor(scl2::Direction direction) : std::vector<T>(), m_direction(direction) {}
    tensor(scl2::Direction direction, size_t size) : std::vector<T>(size), m_direction(direction) {}
    tensor(scl2::Direction direction, size_t size, const T& value) : std::vector<T>(size, value), m_direction(direction) {}
    tensor(scl2::Direction direction, const std::vector<T>& vec) : std::vector<T>(vec), m_direction(direction) {}

    tensor(std::initializer_list<T> list) : m_direction(scl2::Direction::Vertical) {
        for(const auto& item : list) this->push_back(item);
    }

    // operators
    bool operator==(const tensor<1, T>& other) const {
        return m_direction == other.m_direction
            && static_cast<const std::vector<T>&>(*this) == static_cast<const std::vector<T>&>(other);
    }

    tensor<1, T> operator+(const tensor<1, T>& other) const {
        if (this->direction() != other.direction()) throw std::runtime_error("vector: direction mismatch for addition");
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for addition");
        tensor<1, T> result(m_direction, this->size());
        for (size_t i = 0; i < this->size(); ++i) {
            result[i] = this->operator[](i) + other[i];
        }
        return result;
    }

    tensor<1, T> operator-(const tensor<1, T>& other) const {
        if (this->direction() != other.direction()) throw std::runtime_error("vector: direction mismatch for subtraction");
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for subtraction");
        tensor<1, T> result(m_direction, this->size());
        for (size_t i = 0; i < this->size(); ++i) {
            result[i] = this->operator[](i) - other[i];
        }
        return result;
    }

    tensor<1, T> operator-() const {
        tensor<1, T> result(m_direction, this->size());
        for (size_t i = 0; i < this->size(); ++i) {
            result[i] = -this->operator[](i);
        }
        return result;
    }

    tensor<1, T> operator*(const T& scalar) const {
        tensor<1, T> result(m_direction, this->size());
        for (size_t i = 0; i < this->size(); ++i) {
            result[i] = this->operator[](i) * scalar;
        }
        return result;
    }

    tensor<1, T> negate() const {
        return -(*this);
    }

    // mathematical properties

    bool is_zero() const {
        for (const auto& elem : *this) {
            if (elem != T(0)) return false;
        }
        return true;
    }

    bool is_unit() const {
        for (const auto& elem : *this) {
            if (elem != T(1)) return false;
        }
        return true;
    }

    // Note: in this implementation, zero vector is considered parallel to any vector, including itself.
    bool is_parallel(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for parallel check");
        size_t pivot = 0;
        while (pivot < size() && other[pivot] == T(0)) ++pivot;
        if (pivot == size()) return true;
        for (size_t i = 0; i < size(); ++i)
            if ((*this)[i] * other[pivot] != (*this)[pivot] * other[i]) return false;
        return true;
    }

    bool is_parrallel(const tensor& other) const { return is_parallel(other); }

    bool is_linear_independent(const tensor<1, T>& other) const {
        return !is_parallel(other);
    }

    bool is_orthogonal(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for orthogonal check");
        T dot_product = T(0);
        for (size_t i = 0; i < this->size(); ++i) {
            dot_product += this->operator[](i) * other[i];
        }
        return dot_product == T(0);
    }

    T length_squared() const {
        T length_squared = T(0);
        for (const auto& elem : *this) {
            length_squared += elem * elem;
        }
        return length_squared;
    }

    T length() const {
        return std::sqrt(length_squared());
    }

    bool is_normalized() const {
        return length_squared() == T(1);
    }

    // L^1 norm is the sum of absolute values of the elements.
    // Also called Manhattan norm, taxicab norm, or L1 norm.
    T L1_norm() const {
        T sum = T(0);
        for (const auto& elem : *this) {
            sum += std::abs(elem);
        }
        return sum;
    }

    // L^2 norm is the Euclidean norm, or the square root of the sum of squares of the elements.
    // Also called the magnitude or length of the vector.
    T L2_norm() const {
        return length();
    }

    // L^infinity norm is the maximum absolute value of the elements.
    // Also called the maximum norm, uniform norm, or Chebyshev norm.
    T L_infinity_norm() const {
        T max = T(0);
        for (const auto& elem : *this) {
            T abs_elem = std::abs(elem);
            if (abs_elem > max) max = abs_elem;
        }
        return max;
    }

    T Lp_norm(size_t p) const {
        if (p == 0) throw std::invalid_argument("vector: L^0 norm is not defined");
        if (p == 1) return L1_norm();
        if (p == 2) return L2_norm();
        if (p == std::numeric_limits<size_t>::max()) return L_infinity_norm();

        T sum = T(0);
        for (const auto& elem : *this) {
            sum += std::pow(std::abs(elem), p);
        }
        return std::pow(sum, 1.0 / p);
    }

    scl2::Direction direction() const {
        return m_direction;
    }

    // other operations

    tensor<1, T> normalize() const {
        T len = length();
        if (len == T(0)) throw std::invalid_argument("vector: cannot normalize zero-length vector");
        return (*this) * (T(1) / len);
    }

    T scalar_projection(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for scalar projection");
        const T len = other.length();
        if (len == T(0)) throw std::invalid_argument("vector: projection onto zero vector");
        return dot(*this, other) / len;
    }

    tensor<1, T> vector_projection(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for vector projection");
        T scalar_proj = scalar_projection(other);
        return other.normalize() * scalar_proj;
    }

    T operator>>(const tensor<1, T>& other) const {
        return scalar_projection(other);
    }

    // also called orthogonal remainder, or perpendicular component, normal component.
    // adding alias in C++ is hard. I won't do that.
    tensor<1, T> orthogonal_rejection(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for orthogonal projection");
        return (*this) - vector_projection(other);
    }

    T angle(const tensor<1, T>& other) const {
        if (this->size() != other.size()) throw std::runtime_error("vector: dimension mismatch for angle calculation");
        T dot_product = dot(*this, other);
        T lengths_product = this->length() * other.length();
        if (lengths_product == T(0)) throw std::invalid_argument("vector: cannot calculate angle with zero-length vector");
        return std::acos(std::clamp(dot_product / lengths_product, T(-1), T(1)));
    }

    const tensor<1, T> transpose() const {
        tensor<1, T> result(m_direction == scl2::Direction::Horizontal ? scl2::Direction::Vertical : scl2::Direction::Horizontal, this->size());
        for (size_t i = 0; i < this->size(); ++i) {
            result[i] = this->operator[](i);
        }
        return result;
    }

    tensor<1, T> vertical() const {
        if (m_direction == scl2::Direction::Vertical) return *this;
        return tensor<1, T>(scl2::Direction::Vertical, *this);
    }

    tensor<1, T> horizontal() const {
        if (m_direction == scl2::Direction::Horizontal) return *this;
        return tensor<1, T>(scl2::Direction::Horizontal, *this);
    }

    matrix<T> as_matrix() const;

private:
    scl2::Direction m_direction;

public: // tensor API
    constexpr unsigned int order() const { return 1; }
    constexpr std::array<size_t, 1> dimensions() const noexcept {
        return { this->size() };
    }

    T& operator[](pos_type idx) { return this->operator[](idx[0]); }
    const T& operator[](pos_type idx) const { return this->operator[](idx[0]); }

    template<typename... Args>
        requires (sizeof...(Args) == 1)
    T& operator()(Args... args) {
        return operator[](pos_type{static_cast<size_t>(args)...});
    }

    const T& operator()(size_t i) const { return (*this)[i]; }

};


/*
    Matrix
*/
namespace tensor_detail {
template<class T>
concept addable = requires(const T& a, const T& b) { { a + b } -> std::convertible_to<T>; };
template<class T>
concept subtractable = requires(const T& a, const T& b) { { a - b } -> std::convertible_to<T>; };
template<class T>
concept negatable = requires(const T& a) { { -a } -> std::convertible_to<T>; };
template<class T>
concept scalable = requires(const T& a, const T& b) { { a * b } -> std::convertible_to<T>; };
template<class T>
concept dot_element = scalable<T> && requires(T& sum, const T& a, const T& b) {
    T(0);
    sum = sum + a * b;
};

// Partial pivoting needs comparable magnitudes and non-truncating division.
template<class T>
concept pivot_element = !std::integral<T> && std::copyable<T> && requires(T& a, const T& b) {
    T(0);
    T(1);
    { std::abs(a) > std::abs(b) } -> std::convertible_to<bool>;
    { a == T(0) } -> std::convertible_to<bool>;
    a /= b;
    a -= b * b;
};

inline size_t checked_product(size_t a, size_t b) {
    if (b && a > (std::numeric_limits<size_t>::max)() / b)
        throw std::length_error("tensor: dimension product overflow");
    return a * b;
}
} // namespace tensor_detail

template<typename T>
class tensor<2, T> : private std::vector<T>
{
public:
    using pos_type = pos_t<2>;
    using dim_type = pos_type;

    typedef std::tuple<pos_t<2>, T&> pos_ref_t;
    typedef std::tuple<pos_t<2>, const T&> pos_const_ref_t;

    // The default matrix has shape 0 x 0.
    tensor() = default;

    tensor(size_t rows, size_t cols) : std::vector<T>(tensor_detail::checked_product(rows, cols)), m_rows(rows), m_cols(cols) {}
    tensor(size_t rows, size_t cols, const T& value) : std::vector<T>(tensor_detail::checked_product(rows, cols), value), m_rows(rows), m_cols(cols) {}

    // matrix mathematical constructors

    static tensor<2, T> zero(size_t rows, size_t cols) requires std::constructible_from<T, int>;
    static tensor<2, T> identity(size_t size) requires std::constructible_from<T, int>;
    static tensor<2, T> diagonal(size_t size, const T& value);

    // Construct each element directly, including move-only expression values.
    template<class F>
        requires std::invocable<F&, size_t, size_t>
              && std::constructible_from<T, std::invoke_result_t<F&, size_t, size_t>>
              && (!std::same_as<std::remove_cvref_t<F>, T>)
    tensor(size_t rows, size_t cols, F&& init) : m_rows(rows), m_cols(cols) {
        this->reserve(tensor_detail::checked_product(rows, cols));
        if (!cols) return;
        for (size_t i = 0; i < rows; ++i)
            for (size_t j = 0; j < cols; ++j)
                this->emplace_back(std::invoke(init, size_t(i), size_t(j)));
    }

    tensor(const tensor&) requires std::copy_constructible<T> = default;
    tensor(tensor&& other) noexcept
        : std::vector<T>(std::move(other)),
          m_rows(std::exchange(other.m_rows, 0)), m_cols(std::exchange(other.m_cols, 0)) {}

    tensor& operator=(tensor other) noexcept {
        std::vector<T>::swap(other);
        std::swap(m_rows, other.m_rows);
        std::swap(m_cols, other.m_cols);
        return *this;
    }

    // column based access
    // (not that useful, but is here anyway)

    class column_view {
    public:
        column_view(tensor<2, T>& mat, size_t col) : m_mat(mat), m_col(col) {
            if (col >= mat.m_cols) throw std::out_of_range("matrix: column index out of range");
        }

        T& operator[](size_t row) {
            return m_mat(row, m_col);
        }

        const T& operator[](size_t row) const {
            return m_mat(row, m_col);
        }

    private:
        tensor<2, T>& m_mat;
        size_t m_col = 0;
    };

    column_view col(size_t col) {
        return column_view(*this, col);
    }

    // iterators
    // generator based, so only works with C++23 and above.

private:
    template<typename ElemRef_Type, typename MatRef_Type>
    struct element_generator {
        enum type { elems, diagonal, row, column };
        static std::generator<ElemRef_Type> run(MatRef_Type& mat, type t, size_t arg = 0) {
            if ((t == type::row && arg >= mat.m_rows) ||
                (t == type::column && arg >= mat.m_cols))
                throw std::out_of_range("matrix: slice index out of range");
            switch (t) {
            case type::elems:
                for (size_t i = 0; i < mat.m_rows; ++i) {
                    for (size_t j = 0; j < mat.m_cols; ++j) {
                        const pos_t<2> idx{ i, j };
                        co_yield ElemRef_Type(idx, mat(i, j));
                    }
                }
                break;
            case type::diagonal:
                for (size_t min_dim = std::min(mat.m_rows, mat.m_cols), i = 0; i < min_dim; ++i) {
                    const pos_t<2> idx{ i, i };
                    co_yield ElemRef_Type(idx, mat(i, i));
                }
                break;
            case type::row:
                for (size_t j = 0; j < mat.m_cols; ++j) {
                    const pos_t<2> idx{ arg, j };
                    co_yield ElemRef_Type(idx, mat(arg, j));
                }
                break;
            case type::column:
                for (size_t i = 0; i < mat.m_rows; ++i) {
                    const pos_t<2> idx{ i, arg };
                    co_yield ElemRef_Type(idx, mat(i, arg));
                }
                break;
            }
        }
    };

public:
    std::generator<pos_ref_t> elems() { return element_generator<pos_ref_t, tensor<2, T>>::run(*this, element_generator<pos_ref_t, tensor<2, T>>::type::elems); }
    std::generator<pos_const_ref_t> elems() const { return element_generator<pos_const_ref_t, const tensor<2, T>>::run(*this, element_generator<pos_const_ref_t, const tensor<2, T>>::type::elems); }

    std::generator<pos_ref_t> diagonal_elems() { return element_generator<pos_ref_t, tensor<2, T>>::run(*this, element_generator<pos_ref_t, tensor<2, T>>::type::diagonal); }
    std::generator<pos_const_ref_t> diagonal_elems() const { return element_generator<pos_const_ref_t, const tensor<2, T>>::run(*this, element_generator<pos_const_ref_t, const tensor<2, T>>::type::diagonal); }

    std::generator<pos_ref_t> row_elems(size_t row) { return element_generator<pos_ref_t, tensor<2, T>>::run(*this, element_generator<pos_ref_t, tensor<2, T>>::type::row, row); }
    std::generator<pos_const_ref_t> row_elems(size_t row) const { return element_generator<pos_const_ref_t, const tensor<2, T>>::run(*this, element_generator<pos_const_ref_t, const tensor<2, T>>::type::row, row); }

    std::generator<pos_ref_t> column_elems(size_t col) { return element_generator<pos_ref_t, tensor<2, T>>::run(*this, element_generator<pos_ref_t, tensor<2, T>>::type::column, col); }
    std::generator<pos_const_ref_t> column_elems(size_t col) const { return element_generator<pos_const_ref_t, const tensor<2, T>>::run(*this, element_generator<pos_const_ref_t, const tensor<2, T>>::type::column, col); }

    // assertions (over elements)

    bool all(std::predicate<const T&> auto pred) const;
    bool any(std::predicate<const T&> auto pred) const;

    // operators (over each elements)

    void foreach(std::function<void(T&, size_t, size_t)> func);

    bool operator==(const tensor<2, T>& other) const requires std::equality_comparable<T>;

    bool operator!=(const tensor<2, T>& other) const requires std::equality_comparable<T> { return !(*this == other); }

    tensor<2, T> operator+(const tensor<2, T>& other) const requires tensor_detail::addable<T>;
    tensor<2, T> operator-(const tensor<2, T>& other) const requires tensor_detail::subtractable<T>;

    tensor<2, T>& operator+=(const tensor<2, T>& other) requires tensor_detail::addable<T> && std::is_assignable_v<T&, T>;
    tensor<2, T>& operator-=(const tensor<2, T>& other) requires tensor_detail::subtractable<T> && std::is_assignable_v<T&, T>;

    tensor<2, T> operator*(const tensor<2, T>& other) const requires tensor_detail::dot_element<T>;
    tensor<2, T> operator*(const T& scalar) const requires tensor_detail::scalable<T>;
    tensor<2, T>& operator*=(const T& scalar) requires tensor_detail::scalable<T> && std::is_assignable_v<T&, T>;

    tensor<2, T> operator-() const requires tensor_detail::negatable<T>;

    void fill(const T& value);

    // special comparisons

    static bool has_same_dimensions(const tensor<2, T>& a, const tensor<2, T>& b) {
        return a.m_rows == b.m_rows && a.m_cols == b.m_cols;
    }

    // Shape transformations

    tensor<2, T> transpose() const requires std::copy_constructible<T>;
    tensor<2, T> submatrix(size_t row_start, size_t col_start, size_t rows, size_t cols) const requires std::copy_constructible<T>;

    std::vector<tensor<1, T>> slice_rows() const;
    std::vector<tensor<1, T>> slice_columns() const;

    std::vector<T> diagonal_elements() const requires std::copy_constructible<T>;

    // utilities

    tensor<2, T> inverse() const requires tensor_detail::pivot_element<T>;

    // dimensions

    size_t rows() const { return m_rows; }
    size_t cols() const { return m_cols; }

    void resize(size_t nrow, size_t ncol);

    bool empty() const { return m_rows == 0 || m_cols == 0; }

    void reset() {
        m_rows = 0; m_cols = 0;
        std::vector<T>::clear();
    }

protected:
    size_t index(size_t row, size_t col) const { return row * m_cols + col; }

private:
    size_t m_rows = 0, m_cols = 0;

public: // tensor API
    constexpr unsigned int order() const { return 2; }
    constexpr std::array<size_t, 2> dimensions() const noexcept { return { m_rows, m_cols }; }

    T& operator[](pos_type idx) { return std::vector<T>::operator[](index(idx[0], idx[1])); }
    const T& operator[](pos_type idx) const { return std::vector<T>::operator[](index(idx[0], idx[1])); }

    template<typename... Args>
        requires (sizeof...(Args) == 2)
    T& operator()(Args... args) {
        return operator[]({static_cast<size_t>(args)...});
    }

    template<typename... Args>
        requires (sizeof...(Args) == 2)
    const T& operator()(Args... args) const {
        return operator[](pos_type{ static_cast<size_t>(args)... });
    }

};


/*
    Tensor (For degree 3 and above)
    Only basic access and dimension are implemented yet.
*/
template<unsigned int N, typename T>
requires (N >= 3)
class tensor<N, T> : private std::vector<T>
{
public:
    using pos_type = pos_t<N>;
    using dim_type = pos_type;

protected:
    std::array<size_t, N> m_dims{};          // 各维长度（N>=3 高阶张量，尚未完整实现）
    size_t index(const pos_type& idx) const;

public:
    tensor() = default;
    explicit tensor(dim_type dims) : m_dims(dims) {
        size_t count = 1;
        for (size_t d : dims) count = tensor_detail::checked_product(count, d);
        this->resize(count);
    }

    constexpr unsigned int order() const { return N; }
    constexpr std::array<size_t, N> dimensions() const noexcept { return m_dims; }

    T& operator[](pos_type idx) { return std::vector<T>::operator[](index(idx)); }
    const T& operator[](pos_type idx) const { return std::vector<T>::operator[](index(idx)); }

    template<typename... Args>
        requires (sizeof...(Args) == N)
    T& operator()(Args... args) {
        return operator[](pos_type{static_cast<size_t>(args)...});
    }

    template<typename... Args>
        requires (sizeof...(Args) == N)
    const T& operator()(Args... args) const {
        return operator[](pos_type{static_cast<size_t>(args)...});
    }
};


/*
    Basis
*/
template<typename T>
class basis<1, T> {
public:
    using tensor_type = tensor<1, T>;
    using pos_type = typename tensor_type::pos_type;
    using dim_type = typename tensor_type::dim_type;

    /// @brief Construct the standard basis for the given dimension.
    /// @param dimension The dimension of the space.
    static basis standard_basis(size_t dimension);

    /// @brief Check whether t is within the span
    bool contains(const tensor_type& t);

    /// @brief Compute the projection matrix from one basis to another.
    friend tensor<2, T> projection_matrix(const basis& orig, const basis& target);

    /// @brief Change the basis of a tensor.
    friend tensor_type change_basis(const tensor_type& t, const basis& orig, const basis& target);


private:
    std::vector<tensor_type> m_vectors;

};



// ----- Implementation -----

template <typename T>
inline T span(std::initializer_list<tensor<1, T>> vectors) {
    if (!vectors.size()) throw std::runtime_error("vector: no vectors provided for span");
    size_t size = vectors.begin()->size();
    for (const auto& v : vectors) {
        if (v.size() != size) throw std::runtime_error("vector: dimension mismatch for span");
    }
    T result = T(0);
    for (size_t i = 0; i < size; ++i) {
        T product = T(1);
        for (const auto& v : vectors) {
            product *= v[i];
        }
        result += product;
    }
    return result;
}

template <typename T>
inline T dot(const tensor<1, T>& a, const tensor<1, T>& b) {
    if (a.size() != b.size()) throw std::runtime_error("vector: dimension mismatch for dot");
    T sum(0);
    for (size_t i = 0; i < a.size(); ++i) sum = sum + a[i] * b[i];
    return sum;
}

template <typename T>
inline tensor<2, T> tensor<2, T>::zero(size_t rows, size_t cols) requires std::constructible_from<T, int>
{
    return tensor<2, T>(rows, cols, [](size_t, size_t) { return T(0); });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::identity(size_t size) requires std::constructible_from<T, int>
{
    return tensor<2, T>(size, size, [](size_t i, size_t j) { return T(i == j ? 1 : 0); });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::diagonal(size_t size, const T &value)
{
    tensor<2, T> result(size, size, T(0));
    for (size_t i = 0; i < size; ++i)
        result(i, i) = value;
    return result;
}

template <typename T>
inline bool tensor<2, T>::all(std::predicate<const T &> auto pred) const
{
    for (const auto& v : *this)
        if (!pred(v)) return false;
    return true;
}

template <typename T>
inline bool tensor<2, T>::any(std::predicate<const T &> auto pred) const
{
    for (const auto& v : *this)
        if (pred(v)) return true;
    return false;
}

template <typename T>
inline void tensor<2, T>::foreach (std::function<void(T &, size_t, size_t)> func)
{
    for (size_t i = 0; i < m_rows; ++i) {
        for (size_t j = 0; j < m_cols; ++j) {
            func(operator()(i, j), i, j);
        }
    }
}

template <typename T>
inline bool tensor<2, T>::operator==(const tensor<2, T> &other) const requires std::equality_comparable<T>
{
    return has_same_dimensions(*this, other)
        && static_cast<const std::vector<T>&>(*this) == static_cast<const std::vector<T>&>(other);
}

template <typename T>
inline tensor<2, T> tensor<2, T>::operator+(const tensor<2, T> &other) const requires tensor_detail::addable<T>
{
    if (!has_same_dimensions(*this, other))
        throw std::runtime_error("tensor: dimension mismatch for addition");
    return tensor<2, T>(m_rows, m_cols, [this, &other](size_t i, size_t j) {
        return operator()(i, j) + other(i, j);
    });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::operator-(const tensor<2, T> &other) const requires tensor_detail::subtractable<T>
{
    if (!has_same_dimensions(*this, other))
        throw std::runtime_error("tensor: dimension mismatch for subtraction");
    return tensor<2, T>(m_rows, m_cols, [this, &other](size_t i, size_t j) {
        return operator()(i, j) - other(i, j);
    });
}

template <typename T>
inline tensor<2, T> &tensor<2, T>::operator+=(const tensor<2, T> &other) requires tensor_detail::addable<T> && std::is_assignable_v<T&, T>
{
    if (!has_same_dimensions(*this, other))
        throw std::runtime_error("tensor: dimension mismatch for addition");
    foreach([&other](T& value, size_t i, size_t j) {
        value = value + other(i, j);
    });
    return *this;
}

template <typename T>
inline tensor<2, T> &tensor<2, T>::operator-=(const tensor<2, T> &other) requires tensor_detail::subtractable<T> && std::is_assignable_v<T&, T>
{
    if (!has_same_dimensions(*this, other))
        throw std::runtime_error("tensor: dimension mismatch for subtraction");
    foreach([&other](T& value, size_t i, size_t j) {
        value = value - other(i, j);
    });
    return *this;
}

template <typename T>
inline tensor<2, T> tensor<2, T>::operator*(const tensor<2, T> &other) const requires tensor_detail::dot_element<T>
{
    if (m_cols != other.m_rows)
        throw std::runtime_error("tensor: dimension mismatch for multiplication");
    return tensor<2, T>(m_rows, other.m_cols, [this, &other](size_t i, size_t j) {
        T sum = T(0);
        for (size_t k = 0; k < m_cols; ++k) {
            sum = sum + operator()(i, k) * other(k, j);
        }
        return sum;
    });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::operator*(const T &scalar) const requires tensor_detail::scalable<T>
{
    return tensor<2, T>(m_rows, m_cols, [this, &scalar](size_t i, size_t j) {
        return operator()(i, j) * scalar;
    });
}

template <typename T>
inline tensor<2, T> &tensor<2, T>::operator*=(const T &scalar) requires tensor_detail::scalable<T> && std::is_assignable_v<T&, T>
{
    // The scalar can alias an element of this matrix.
    return *this = *this * scalar;
}

template <typename T>
inline tensor<2, T> tensor<2, T>::operator-() const requires tensor_detail::negatable<T>
{
    return tensor<2, T>(m_rows, m_cols, [this](size_t i, size_t j) {
        return -operator()(i, j);
    });
}

template <typename T>
inline void tensor<2, T>::fill(const T &value)
{
    foreach([&value](T& elem, size_t, size_t) {
        elem = value;
    });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::transpose() const requires std::copy_constructible<T>
{
    return tensor<2, T>(m_cols, m_rows, [this](size_t r, size_t c) {
        return operator()(c, r);
    });
}

template <typename T>
inline tensor<2, T> tensor<2, T>::submatrix(size_t row_start, size_t col_start, size_t rows, size_t cols) const requires std::copy_constructible<T>
{
    if (row_start > m_rows || col_start > m_cols || rows > m_rows - row_start || cols > m_cols - col_start) {
        throw std::out_of_range("tensor: invalid submatrix range");
    }
    return tensor<2, T>(rows, cols, [this, row_start, col_start](size_t i, size_t j) {
        return operator()(i + row_start, j + col_start);
    });
}

template <typename T>
inline std::vector<tensor<1, T>> tensor<2, T>::slice_rows() const
{
    std::vector<tensor<1, T>> result;
    for (size_t i = 0; i < m_rows; ++i) {
        tensor<1, T> row_vec(scl2::Direction::Horizontal, m_cols);
        for (size_t j = 0; j < m_cols; ++j) {
            row_vec[j] = operator()(i, j);
        }
        result.push_back(std::move(row_vec));
    }
    return result;
}

template <typename T>
inline std::vector<tensor<1, T>> tensor<2, T>::slice_columns() const
{
    std::vector<tensor<1, T>> result;
    for (size_t j = 0; j < m_cols; ++j) {
        tensor<1, T> col_vec(scl2::Direction::Vertical, m_rows);
        for (size_t i = 0; i < m_rows; ++i) {
            col_vec[i] = operator()(i, j);
        }
        result.push_back(std::move(col_vec));
    }
    return result;
}

template <typename T>
inline std::vector<T> tensor<2, T>::diagonal_elements() const requires std::copy_constructible<T>
{
    std::vector<T> diag;
    size_t min_dim = std::min(m_rows, m_cols);
    for (size_t i = 0; i < min_dim; ++i) {
        diag.push_back(operator()(i, i));
    }
    return diag;
}

template <typename T>
inline tensor<2, T> tensor<2, T>::inverse() const requires tensor_detail::pivot_element<T>
{
    size_t n = m_rows;
    if (n != m_cols) throw std::runtime_error("matrix::inverse: matrix is not square");

    // Build augmented matrix [A | I]
    auto aug = tensor<2, T>(n, 2 * n, [this, n](size_t i, size_t j) -> T {
        if (j < n) return operator()(i, j);        // 左半 = 原矩阵 A
        else return (i == (j - n)) ? T(1) : T(0);  // 右半 = 单位阵 I
    });

    // Gauss-Jordan elimination with partial pivoting
    for (size_t col = 0; col < n; ++col) {
        size_t pivot_row = col;
        for (size_t row = col + 1; row < n; ++row) {
            if (std::abs(aug[{row, col}]) > std::abs(aug[{pivot_row, col}])) {
                pivot_row = row;
            }
        }
        if (aug[{pivot_row, col}] == T(0)) throw std::runtime_error("matrix::inverse: matrix is singular");

        if (pivot_row != col) {
            for (size_t j = 0; j < 2 * n; ++j) {
                std::swap(aug[{col, j}], aug[{pivot_row, j}]);
            }
        }

        T pivot_value = aug[{col, col}];
        for (size_t j = 0; j < 2 * n; ++j) {
            aug[{col, j}] /= pivot_value;
        }

        // Eliminate all other entries in this column
        for (size_t row = 0; row < n; ++row) {
            if (row != col) {
                T factor = aug[{row, col}];
                if (factor != T(0)) {
                    for (size_t j = 0; j < 2 * n; ++j) {
                        aug[{row, j}] -= factor * aug[{col, j}];
                    }
                }
            }
        }
    }

    // Extract the inverse matrix from the augmented matrix
    return tensor<2, T>(n, n, [&aug, n](size_t i, size_t j) {
        return aug[{i, j + n}]; // extract the right half of the augmented matrix
    });
}

template <typename T>
inline void tensor<2, T>::resize(size_t nrow, size_t ncol)
{
    if (nrow == m_rows && ncol == m_cols) return;
    tensor result(nrow, ncol);
    for (size_t i = 0; i < (std::min)(nrow, m_rows); ++i)
        for (size_t j = 0; j < (std::min)(ncol, m_cols); ++j)
            result(i, j) = std::move_if_noexcept((*this)(i, j));
    *this = std::move(result);
}

template <typename T>
inline tensor<2, T> tensor<1, T>::as_matrix() const
{
    if (m_direction == scl2::Direction::Vertical) {
        return tensor<2, T>(this->size(), 1, [this](size_t i, size_t) {
            return this->operator[](i);
        });
    } else {
        return tensor<2, T>(1, this->size(), [this](size_t, size_t j) {
            return this->operator[](j);
        });
    }
}

template <typename T>
inline tensor<2, T> matmul(const tensor<2, T>& op_a, const tensor<2, T>& op_b) requires tensor_detail::dot_element<T>
{
    return op_a * op_b;
}


template <unsigned int N, typename T>
requires (N >= 3)
inline size_t tensor<N, T>::index(const pos_type &idx) const
{
    size_t flat_index = 0;
    size_t multiplier = 1;
    for (int i = N - 1; i >= 0; --i) {
        flat_index += idx[i] * multiplier;
        multiplier *= m_dims[i];
    }
    return flat_index;
}



template <typename T>
inline basis<1, T> basis<1, T>::standard_basis(size_t dimension)
{
    basis<1, T> b;

    for (size_t i = 0; i < dimension; ++i) {
        tensor<1, T> t(scl2::Direction::Vertical, dimension);
        t[i] = T(1);
        b.m_vectors.push_back(std::move(t));
    }
    return b;
}

template <typename T>
inline bool basis<1, T>::contains(const tensor<1, T> &t)
{
    // This is more complex. we need to verify if a certain vector is within the span.


}

template <typename T>
inline tensor<2, T> projection_matrix(const basis<1, T> &orig, const basis<1, T> &target)
{
    if (orig.m_vectors.size() != target.m_vectors.size()) {
        throw std::runtime_error("tensor: dimension mismatch for projection matrix");
    }

    size_t dim = orig.m_vectors.size();
    tensor<2, T> proj_matrix(dim, dim, T(0));

    for (size_t i = 0; i < dim; ++i) {
        for (size_t j = 0; j < dim; ++j) {
            proj_matrix(i, j) = dot(orig.m_vectors[i], target.m_vectors[j]);
        }
    }

    return proj_matrix;
}

template <typename T>
inline tensor<1, T> change_basis(const tensor<1, T> &t, const basis<1, T> &orig, const basis<1, T> &target)
{
    if (t.dimensions() != orig.dimensions() || t.dimensions() != target.dimensions()) {
        throw std::runtime_error("tensor: dimension mismatch for projection");
    }

    tensor<2, T> proj_matrix = projection_matrix(orig, target);
    return proj_matrix * t.vertical().as_matrix();
}


template <unsigned int N, typename T>
inline tensor<2, T> unfold(const tensor<N, T>& t /*, enum Mode mode */)
{

}



} // namespace scl2
