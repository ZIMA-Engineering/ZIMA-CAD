#pragma once
#include <zima/document/gear_pair.hpp>
#include <initializer_list>

namespace zima::document::gear_geometry {
enum class PairPitchIssue {
    None, InvalidParameters, UnsupportedKind, ModuleMismatch, PressureAngleMismatch,
    HelixMismatch, InvalidInternalPair, InvalidCenterDistance, NumericalRange
};

struct ParallelPairPitch {
    PairPitchIssue issue{PairPitchIssue::InvalidParameters};
    double first_working_radius{},second_working_radius{};
    double operating_pressure_degrees{},transverse_backlash{};
    // Signed second/first rate about the SAME positive spatial axis. The caller
    // must resolve the actual bearing directions and a shared rigid carrier.
    double same_axis_rate_ratio{};
};

// Pitch algebra only, without mutation, display geometry or OCCT. The successful
// path uses no heap storage; this is preparation, not a per-frame calculation.
// Both gears must declare the same normal module/pressure angle exactly: these
// are authored nominal parameters, not measured/rounded mesh dimensions.
// Negative backlash is returned unchanged. Success does NOT certify usable
// flanks, tip/root clearance, continuous contact, mounting, phase or strength.
// Those require the actual generated geometry and the exact occurrence frames.
[[nodiscard]] inline ParallelPairPitch parallel_pair_pitch(const Parameters& first,
        const Parameters& second,double center_distance) {
    const auto failure=[](PairPitchIssue issue) { ParallelPairPitch result;result.issue=issue;return result; };
    const auto supported=[](Kind kind) {return kind==Kind::External||kind==Kind::Internal;};
    if(!supported(first.kind)||!supported(second.kind))return failure(PairPitchIssue::UnsupportedKind);
    const auto valid=[](const Parameters& p) {
        return std::isfinite(p.module)&&p.module>0&&p.teeth>=2&&p.teeth<=1000&&
            std::isfinite(p.pressure_degrees)&&p.pressure_degrees>0&&p.pressure_degrees<90&&
            std::isfinite(p.helix_degrees)&&std::abs(p.helix_degrees)<90&&
            std::isfinite(p.shift)&&std::isfinite(p.thickness_reduction)&&p.thickness_reduction>=0;
    };
    if(!valid(first)||!valid(second))return failure(PairPitchIssue::InvalidParameters);
    if(!std::isfinite(center_distance)||center_distance<=0)return failure(PairPitchIssue::InvalidCenterDistance);
    if(first.module!=second.module)return failure(PairPitchIssue::ModuleMismatch);
    if(first.pressure_degrees!=second.pressure_degrees)return failure(PairPitchIssue::PressureAngleMismatch);
    const bool internal=first.kind==Kind::Internal||second.kind==Kind::Internal;
    if(first.kind==Kind::Internal&&second.kind==Kind::Internal)return failure(PairPitchIssue::InvalidInternalPair);
    const auto& primary=second.kind==Kind::Internal?second:first;
    const auto& mate=second.kind==Kind::Internal?first:second;
    if(internal&&primary.teeth<=mate.teeth)return failure(PairPitchIssue::InvalidInternalPair);
    if(internal?(first.helix_degrees!=0||second.helix_degrees!=0):
            first.helix_degrees!=-second.helix_degrees)return failure(PairPitchIssue::HelixMismatch);
    const double count=internal?double(primary.teeth-mate.teeth):double(first.teeth+second.teeth);
    const double normal_alpha=primary.pressure_degrees*std::numbers::pi/180.;
    const double cos_beta=std::cos(primary.helix_degrees*std::numbers::pi/180.);
    const double alpha=std::atan(std::tan(normal_alpha)/cos_beta);
    const double base=primary.module*(count*.5)*std::cos(alpha)/cos_beta;
    if(!std::isfinite(base)||base<=0)return failure(PairPitchIssue::NumericalRange);
    if(center_distance<=base)return failure(PairPitchIssue::InvalidCenterDistance);
    FixedCenterPair inverse;
    try {inverse=fixed_center_pair(primary,mate.teeth,mate.shift,center_distance);}
    catch(const std::invalid_argument&) {return failure(PairPitchIssue::NumericalRange);}
    const double radius_per_tooth=center_distance/count;
    ParallelPairPitch result;
    result.first_working_radius=radius_per_tooth*first.teeth;
    result.second_working_radius=radius_per_tooth*second.teeth;
    result.operating_pressure_degrees=inverse.operating_pressure_degrees;
    // The verified inverse-shift residual has opposite signs for internal and
    // external gearing. Reductions are normal reference-circle arc lengths.
    result.transverse_backlash=(internal?-1.:1.)*4*radius_per_tooth*std::tan(normal_alpha)*
        (inverse.shift-primary.shift)+2*(radius_per_tooth/primary.module)*
        (primary.thickness_reduction+mate.thickness_reduction);
    result.same_axis_rate_ratio=(internal?1.:-1.)*double(first.teeth)/second.teeth;
    for(double value:{result.first_working_radius,result.second_working_radius,
            result.operating_pressure_degrees,result.transverse_backlash,result.same_axis_rate_ratio})
        if(!std::isfinite(value))return failure(PairPitchIssue::NumericalRange);
    result.issue=PairPitchIssue::None;
    return result;
}
}
