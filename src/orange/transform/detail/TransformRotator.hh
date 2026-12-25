//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file orange/transform/detail/TransformRotator.hh
//---------------------------------------------------------------------------//
#pragma once

#include "corecel/math/ArrayOperators.hh"
#include "geocel/Types.hh"
#include "orange/MatrixUtils.hh"

#include "../NoTransformation.hh"
#include "../Rotation.hh"
#include "../Transformation.hh"
#include "../Translation.hh"

namespace celeritas
{
namespace detail
{
//---------------------------------------------------------------------------//
/*!
 * Apply a rotation to a transform to get another transform.
 *
 * An instance of this class applies a daughter-to-parent rotation to another
 * transform. Given a rotation operator \f$\mathbf{R}_A\f$ (the constructor
 * argument) and a transform \f$\mathbf{T}_B x = \mathbf{R}_B x + t_B\f$ (the
 * call argument), the result is the transform with rotation
 * \f[
   \mathbf{R}' = \mathbf{R}_A\mathbf{R}_B
 * \f]
 * and translation
 * \f[
   \mathbf{t}' = \mathbf{R}_A\mathbf{t}_B \:.
 * \f]
 * Applying a rotation to a rotation (or to an identity) yields a rotation.
 */
class TransformRotator
{
  public:
    //! Construct with the new reference frame of the rotation
    explicit TransformRotator(Rotation const& rot) : rot_{rot} {}

    //! Transform an identity
    Rotation const& operator()(NoTransformation const&) const
    {
        return rot_;
    }

    //! Transform a rotation
    Rotation operator()(Rotation const& other) const
    {
        return Rotation{gemm(rot_.rotation(), other.rotation())};
    }

    //! Transform a translation
    Transformation operator()(Translation const& other) const
    {
        return Transformation{rot_.rotation(),
                                 rot_.rotate_up(other.translation())};
    }

    //! Transform a transformation
    Transformation operator()(Transformation const& other) const
    {
        return Transformation{gemm(rot_.rotation(), other.rotation()),
                                 rot_.rotate_up(other.translation())};
    }

  private:
    Rotation rot_;
};

//---------------------------------------------------------------------------//
}  // namespace detail
}  // namespace celeritas
