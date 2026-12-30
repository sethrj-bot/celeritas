//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file celeritas/ext/detail/GeantScintillationLoader.cc
//---------------------------------------------------------------------------//
#include "GeantScintillationLoader.hh"

#include <variant>
#include <vector>

#include "corecel/Assert.hh"
#include "corecel/cont/Range.hh"
#include "corecel/io/Logger.hh"
#include "corecel/math/SoftEqual.hh"
#include "celeritas/io/ImportUnits.hh"

#include "GeantMaterialPropertyGetter.hh"
#include "GeantOpticalMatHelper.hh"

namespace celeritas
{
namespace detail
{
namespace
{
//---------------------------------------------------------------------------//
//! Names of all scalar/vector properties removed in Geant4 11
constexpr char const* legacy_names[] = {"FASTCOMPONENT",
                                        "SLOWCOMPONENT",
                                        "FASTTIMECONSTANT",
                                        "SLOWTIMECONSTANT",
                                        "FASTSCINTILLATIONRISETIME",
                                        "SLOWSCINTILLATIONRISETIME",
                                        "YIELDRATIO"};

//---------------------------------------------------------------------------//
/*!
 * Whether any legacy property is present (even if not usable).
 */
bool has_legacy_property(GeantMaterialPropertyGetter const& get)
{
    double dummy{};
    inp::Grid grid;
    for (auto name : legacy_names)
    {
        if (get(dummy, name, ImportUnits::unitless)
            || get(grid, name, {ImportUnits::mev, ImportUnits::unitless}))
        {
            return true;
        }
    }
    return false;
}

//---------------------------------------------------------------------------//
/*!
 * Load legacy (Geant4 10 and earlier) fast/slow scintillation components.
 *
 * Fast and slow map to components 1 and 2 with relative yields
 * \c YIELDRATIO and \c 1-YIELDRATIO (the ratio defaults to 1). Components
 * that have no properties or zero yield are omitted, so the result is empty if
 * there are no usable legacy components.
 */
std::vector<inp::ScintillationSpectrum> load_legacy(
    GeantMaterialPropertyGetter const& get)
{
    using IU = ImportUnits;

    double ratio{1};
    get(ratio, "YIELDRATIO", IU::unitless);

    std::vector<inp::ScintillationSpectrum> result;
    for (std::string const prefix : {"FAST", "SLOW"})
    {
        inp::ScintillationSpectrum s;
        s.yield = (prefix == "FAST" ? ratio : 1 - ratio);

        bool has = get(s.fall_time, prefix + "TIMECONSTANT", IU::time);
        has = get(s.rise_time, prefix + "SCINTILLATIONRISETIME", IU::time)
              || has;
        inp::Grid grid;
        if (get(grid, prefix + "COMPONENT", {IU::mev, IU::unitless}))
        {
            s.spectrum_distribution = std::move(grid);
            s.spectrum_argument = inp::SpectrumArgument::energy;
            has = true;
        }
        if (has && s.yield > 0)
        {
            result.push_back(std::move(s));
        }
    }
    return result;
}

//---------------------------------------------------------------------------//
/*!
 * Whether the legacy components are equivalent to the new components.
 *
 * The new component yields are relative weights that sum to \c total_yield .
 * Spectra are only compared if the legacy component has a grid.
 */
bool matches_legacy(std::vector<inp::ScintillationSpectrum> const& current,
                    double total_yield,
                    std::vector<inp::ScintillationSpectrum> const& legacy)
{
    if (current.size() != legacy.size())
    {
        return false;
    }
    for (auto i : range(current.size()))
    {
        auto const& c = current[i];
        auto const& l = legacy[i];
        if (!soft_equal(l.yield, c.yield / total_yield)
            || !soft_equal(l.fall_time, c.fall_time)
            || !soft_equal(l.rise_time, c.rise_time))
        {
            return false;
        }
        if (auto const* lg = std::get_if<inp::Grid>(&l.spectrum_distribution))
        {
            auto const* cg = std::get_if<inp::Grid>(&c.spectrum_distribution);
            if (!cg || cg->x != lg->x || cg->y != lg->y)
            {
                return false;
            }
        }
    }
    return true;
}

//---------------------------------------------------------------------------//
}  // namespace

//---------------------------------------------------------------------------//
/*!
 * Construct with a reference to the scintillation process to populate.
 */
GeantScintillationLoader::GeantScintillationLoader(
    inp::ScintillationProcess& process)
    : process_{process}
{
}

//---------------------------------------------------------------------------//
/*!
 * Load scintillation data for one optical material, printing context on error.
 */
void GeantScintillationLoader::operator()(GeantOpticalMatHelper const& helper)
{
    try
    {
        this->load_one(helper);
    }
    catch (std::exception const&)
    {
        CELER_LOG(error) << "Failed to load scintillation for " << helper;
        throw;
    }
}

//---------------------------------------------------------------------------//
/*!
 * Load scintillation data for one optical material.
 *
 * If the material has no scintillation yield the method returns without
 * modifying \c process_ .
 */
void GeantScintillationLoader::load_one(GeantOpticalMatHelper const& helper)
{
    auto const& get_property = helper.property_getter();

    // Load material-wide properties
    double total_yield{0};
    if (!get_property(total_yield, "SCINTILLATIONYIELD", ImportUnits::inv_mev))
    {
        // No scintillation in this material
        return;
    }
    CELER_VALIDATE(total_yield > 0,
                   << "invalid scintillation yield " << total_yield
                   << " [1/MeV]");

    inp::ScintillationMaterial scint_mat;
    get_property(
        scint_mat.resolution_scale, "RESOLUTIONSCALE", ImportUnits::unitless);

    // Loop over scintillation components (up to 3), saving their
    // yields to renormalize based on total yield. As in Geant4, a missing
    // component yield defaults to 1 for the first component and 0 otherwise.
    double renorm_yield{0};
    for (int comp_idx : range(1, 4))
    {
        double const default_yield = (comp_idx == 1 ? 1 : 0);
        auto s = load_spectrum(get_property,
                               "SCINTILLATION",
                               std::to_string(comp_idx),
                               default_yield);
        if (!s)
        {
            continue;
        }
        CELER_VALIDATE(s->yield >= 0,
                       << "invalid yield " << s->yield
                       << " for scintillation component " << comp_idx);
        if (s->yield == 0)
        {
            // Component emits no photons
            continue;
        }
        renorm_yield += s->yield;
        scint_mat.components.push_back(std::move(*s));
    }

    // Check for legacy (Geant4 10 and earlier) fast/slow properties, which
    // are an error if they are not equivalent to the new properties
    if (has_legacy_property(get_property))
    {
        auto const legacy = load_legacy(get_property);
        CELER_VALIDATE(!scint_mat.components.empty(),
                       << "legacy Geant4 fast/slow scintillation properties "
                          "(FAST*, SLOW*, YIELDRATIO) were found but no "
                          "numbered scintillation components "
                          "(SCINTILLATION*{1,2,3}) are present: update the "
                          "problem setup");
        CELER_VALIDATE(
            matches_legacy(scint_mat.components, renorm_yield, legacy),
            << "legacy Geant4 fast/slow scintillation properties "
               "(FAST*, SLOW*, YIELDRATIO) differ from the numbered "
               "scintillation component properties: remove the legacy "
               "properties or make them consistent");
        // Consistent with the new properties: just encourage upgrading
        CELER_LOG(warning)
            << "Ignoring deprecated Geant4 fast/slow scintillation "
               "properties (FAST*, SLOW*, YIELDRATIO): upgrade to numbered "
               "components SCINTILLATION*{1,2,3}";
    }

    // Normalize component yields
    for (auto& s : scint_mat.components)
    {
        s.yield *= total_yield / renorm_yield;
    }
    process_.materials.emplace(helper.opt_mat_id(), std::move(scint_mat));
}

//---------------------------------------------------------------------------//
/*!
 * Load a Gaussian wavelength spectrum approximation for a scintillation
 * component.
 *
 * Returns nullopt if neither the deprecated nor the CELER_-prefixed variant of
 * the property is present.
 */
std::optional<inp::NormalDistribution> GeantScintillationLoader::load_gaussian(
    GeantMaterialPropertyGetter const& get,
    std::string const& prefix,
    std::string const& suffix)
{
    inp::NormalDistribution gaussian;
    auto load_gaussian_impl = [&](std::string const& newprefix) {
        auto mean_name = newprefix + "LAMBDAMEAN" + suffix;
        auto sigma_name = newprefix + "LAMBDASIGMA" + suffix;

        bool has_mean = get(gaussian.mean, mean_name, ImportUnits::len);
        bool has_sigma = get(gaussian.stddev, sigma_name, ImportUnits::len);

        CELER_VALIDATE(has_mean == has_sigma,
                       << "incomplete Gaussian spectrum for " << newprefix
                       << suffix << ": both mean and sigma must be present");
        return has_mean;
    };
    // Load, preferring new variable name
    bool has_depr_gaussian = load_gaussian_impl(prefix);
    bool has_gaussian = load_gaussian_impl("CELER_" + prefix);
    if (!has_gaussian && !has_depr_gaussian)
    {
        // Neither is provided
        return std::nullopt;
    }

    if (has_depr_gaussian)
    {
        if (has_gaussian)
        {
            CELER_LOG(warning) << "Ignoring deprecated optical property "
                                  "(missing CELER_ prefix): "
                               << prefix << suffix;
        }
        else
        {
            CELER_LOG(warning) << "Omitting CELER_ prefix is deprecated: "
                                  "rename optical property to 'CELER_"
                               << prefix << suffix << '\'';
        }
    }
    return gaussian;
}

//---------------------------------------------------------------------------//
/*!
 * Load a single scintillation component spectrum.
 *
 * Returns an optional spectrum. If no spectrum data is found, returns nullopt.
 * If the spectrum is present but its yield is not, the yield is set to the
 * given default, with a warning if a numbered component defaults to zero.
 */
std::optional<inp::ScintillationSpectrum>
GeantScintillationLoader::load_spectrum(GeantMaterialPropertyGetter const& get,
                                        std::string const& prefix,
                                        std::string const& suffix,
                                        double default_yield)
{
    CELER_EXPECT(get);

    using IU = ImportUnits;

    auto prop = [&prefix, &suffix](char const* base) {
        std::string result = prefix;
        result += base;
        result += suffix;
        return result;
    };

    inp::ScintillationSpectrum s;
    s.yield = default_yield;

    // Component yields are dimensionless relative weights
    bool const has_yield = get(s.yield, prop("YIELD"), IU::unitless);
    bool has_props = has_yield;
    has_props = get(s.rise_time, prop("RISETIME"), IU::time) || has_props;
    has_props = get(s.fall_time, prop("TIMECONSTANT"), IU::time) || has_props;

    // Load spectrum: explicit grid or Gaussian approximation
    inp::Grid grid;
    bool has_grid = get(grid, prop("COMPONENT"), {IU::mev, IU::unitless});

    auto gaussian = load_gaussian(get, prefix, suffix);
    if (has_grid && gaussian)
    {
        CELER_LOG(warning)
            << "Ignoring scintillation grid spectrum definition (" << prefix
            << "COMPONENT" << suffix << "): using gaussian lambda/sigma";
    }

    CELER_VALIDATE(has_props == (has_grid || gaussian),
                   << "incomplete spectrum parameters provided");

    if (gaussian)
    {
        s.spectrum_distribution = std::move(*gaussian);
        s.spectrum_argument = inp::SpectrumArgument::wavelength;
    }
    else if (has_grid)
    {
        s.spectrum_distribution = std::move(grid);
        s.spectrum_argument = inp::SpectrumArgument::energy;
    }
    else
    {
        return std::nullopt;
    }

    if (!has_yield && default_yield == 0 && !suffix.empty())
    {
        // Geant4 silently gives components 2 and 3 a zero default yield
        CELER_LOG(warning) << "Scintillation component " << suffix
                           << " has a spectrum but no " << prop("YIELD")
                           << ": it will emit no photons";
    }

    return s;
}

//---------------------------------------------------------------------------//
}  // namespace detail
}  // namespace celeritas
