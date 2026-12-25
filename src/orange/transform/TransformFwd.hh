//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file orange/transform/TransformFwd.hh
//! \brief Forward declaration of transform classes
//---------------------------------------------------------------------------//
#pragma once

#include "corecel/Types.hh"

namespace celeritas
{
//---------------------------------------------------------------------------//
template<class T, Ownership W>
class BasicTranslation;
template<class T, Ownership W>
class BasicRotation;

template<class T, Ownership W>
class BasicTransformation;
class NoTransformation;
class SignedPermutation;

//
// As with \c std::string and \c std::basic_string , the unprefixed names are
// aliases for the common owning, default-precision instantiation of the
// \c Basic template.
//! Setup-time (owning) translation
using Translation = BasicTranslation<real_type, Ownership::value>;
//! Setup-time (owning) rotation plus translation
using Rotation = BasicRotation<real_type, Ownership::value>;
using Transformation = BasicTransformation<real_type, Ownership::value>;

//! Runtime translation that references a record in params data
template<class T>
using TranslationCref = BasicTranslation<T, Ownership::const_reference>;
//! Runtime rotation plus translation that references a record
template<class T>
using RotationCref = BasicRotation<T, Ownership::const_reference>;

template<class T>
using TransformationCref = BasicTransformation<T, Ownership::const_reference>;

//---------------------------------------------------------------------------//
}  // namespace celeritas
