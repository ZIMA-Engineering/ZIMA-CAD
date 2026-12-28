// SPDX-License-Identifier: MIT
// Copyright (c) 2026 openswx contributors
#ifndef OPENSWX_MATES_H_
#define OPENSWX_MATES_H_

/// @file
/// @brief Reads the mates of an assembly.
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "openswx/container.h"

namespace openswx {

/// Kind of a mate. Mates with limits have the kind of the plain mate.
enum class MateType {
  kUnknown,
  kCoincident,
  kConcentric,
  kParallel,
  kPerpendicular,
  kTangent,
  kDistance,
  kAngle,
  kSymmetric,
  kWidth,
  kSlot,
  kPath,
  kLock,
  /// Coincident origins or coordinate systems with aligned axes.
  kCoordinate,
  /// Made by SolidWorks for a part that was created within the assembly.
  kInPlace,
};

/// Relative direction of the two sides of a mate.
enum class MateAlignment {
  /// The file gives no direction, for example because the sides are points.
  kNone,
  kAligned,
  kAntiAligned,
};

/// One mate as stored for one configuration.
struct Mate {
  /// Feature number, unique within the configuration.
  uint32_t id = 0;
  std::string name;
  MateType type = MateType::kUnknown;
  /// Class name used by SolidWorks. Empty, with an unknown type, if the file
  /// does not show it unambiguously.
  std::string class_name;
  /// A distance or an angle that can vary between minimum and maximum.
  bool has_limits = false;
  /// Absent, like the following values, if it is not at its known place.
  std::optional<bool> suppressed;
  std::optional<MateAlignment> alignment;
  /// Distance in metres or angle in radians.
  std::optional<double> value;
  /// Limits in the unit of the value. Both or none are present.
  std::optional<double> minimum;
  std::optional<double> maximum;
  /// Components of the mate without repetitions, each as the names on the way
  /// from the assembly, see Component::name. Stored since model version 12000;
  /// a side without a component belongs to the assembly itself. The names
  /// can be outdated if a component was renamed.
  std::vector<std::vector<std::string>> components;
};

/// Reads the mates of a configuration in the order of the file. An assembly
/// without mates has an empty list.
///
/// @param inspection Complete result of InspectContainer().
/// @param configuration_index Configuration::index of the configuration.
/// @return The mates, or an error if there is no such list or if it cannot be
/// read completely. Parts, files of model version 4400 and earlier and
/// configurations that were never active have no list.
[[nodiscard]] Result<std::vector<Mate>> ReadMates(
    const ContainerInspection& inspection, int configuration_index);

/// Reads the decoded stream `Contents/Config-N-MatesList`.
[[nodiscard]] Result<std::vector<Mate>> ParseMates(
    std::span<const uint8_t> stream);

[[nodiscard]] const char* ToString(MateType type) noexcept;

}  // namespace openswx
#endif  // OPENSWX_MATES_H_
