//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/math/detail/Alg1010Impl.hh
//! \brief Complex number and constants helpers for Alg1010Solver
//!
//! The solver (corecel/math/Alg1010Solver.hh) is a port of an existing
//! implementation which uses complex arithmetic internally. The minimal
//! \c Complex type here replaces \c std::complex, which is not usable in
//! device code, and implements only the operations the solver needs.
//---------------------------------------------------------------------------//
#pragma once

#include <cmath>
#include <type_traits>

#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/math/Algorithms.hh"

namespace celeritas
{
namespace detail
{
// pow(DBL_MAX,1.0/3.0)/1.618034;
static constexpr real_type cubic_rescale_fact_
    = std::is_same_v<real_type, double> ? 3.488062113727083e+102
                                        : 4.3147817163436147e+12;
// pow(DBL_MAX,1.0/4.0)/1.618034;
static constexpr real_type quart_rescale_fact_
    = std::is_same_v<real_type, double> ? 7.156344627944542e+76
                                        : 2.654435711486902e+9;
static constexpr real_type macheps_
    = celeritas::numeric_limits<real_type>::epsilon();

inline CELER_FUNCTION real_type copysignr(real_type x, real_type y)
{
#if (CELERITAS_REAL_TYPE == CELERITAS_REAL_TYPE_FLOAT)
    return std::copysignf(x, y);
#else
    return std::copysign(x, y);
#endif
}

struct Complex
{
    real_type real;
    real_type imag;

    CELER_CEF Complex(real_type r, real_type i) : real{r}, imag{i} {}

    CELER_CEF Complex(real_type r) : Complex(r, 0) {}

    CELER_CEF Complex() : Complex(0, 0) {}

    CELER_FUNCTION friend Complex sqrt(Complex const& c)
    {
        using namespace celeritas::literals;
        real_type a = c.real;
        real_type b = c.imag;
        real_type absv = abs(c);
        return Complex{std::sqrt(0.5_r * (absv + a)),
                       copysignr(std::sqrt(0.5_r * (absv - a)), b)};
    }

    CELER_FUNCTION friend real_type abs(Complex const& c)
    {
        return hypot<real_type>(c.real, c.imag);
    }

    CELER_FUNCTION friend Complex conj(Complex const& c)
    {
        return Complex{c.real, -c.imag};
    }

    CELER_CEF Complex operator+(Complex const& other) const
    {
        return Complex{this->real + other.real, this->imag + other.imag};
    }

    CELER_CEF Complex operator-(Complex const& other) const
    {
        return Complex{this->real - other.real, this->imag - other.imag};
    }

    CELER_CEF Complex operator+(real_type other) const
    {
        return Complex{this->real + other, this->imag};
    }

    CELER_CEF Complex operator-(real_type other) const
    {
        return (*this) + (-other);
    }

    CELER_CEF Complex operator*(real_type factor_real) const
    {
        return Complex{this->real * factor_real, this->imag * factor_real};
    }

    CELER_CEF Complex operator/(real_type divisor_real) const
    {
        return Complex{this->real / divisor_real, this->imag / divisor_real};
    }

    CELER_FUNCTION Complex operator/(Complex divisor_complex) const
    {
        Complex d = divisor_complex;
        real_type d2 = d.real * d.real + d.imag * d.imag;
        Complex c = conj(d);
        return ((*this) * c) / d2;
    }

    CELER_CEF Complex operator*(Complex const& other) const
    {
        real_type r1 = this->real, i1 = this->imag, r2 = other.real,
                  i2 = other.imag;
        return Complex{r1 * r2 - i1 * i2, i1 * r2 + r1 * i2};
    }

    CELER_CEF Complex& operator=(real_type right)
    {
        real = right;
        imag = 0;
        return *this;
    }

    CELER_CEF Complex& operator*=(real_type right)
    {
        real *= right;
        imag *= right;
        return *this;
    }
};

CELER_CEF Complex operator-(real_type left, Complex const& right)
{
    return Complex{left - right.real, -right.imag};
}

CELER_CEF Complex operator+(real_type left, Complex const& right)
{
    return right + left;
}

CELER_CEF Complex operator*(real_type left, Complex const& right)
{
    return right * left;
}

}  // namespace detail
}  // namespace celeritas
