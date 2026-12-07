#pragma once
#include <map>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace zima::kernel {
// Created/validated by document::make_surface_image. Immutable pixel storage is
// shared by document snapshots, styles and repeated Assembly occurrences.
struct SurfaceImage {
  unsigned width{}, height{};
  std::string digest, rgb_zlib_base64;
  std::vector<std::uint8_t> rgb;
};
struct SurfaceTexture {
  std::shared_ptr<const SurfaceImage> image;
  std::array<double, 2> size_mm{300, 300}, offset_mm{};
  double rotation_degrees{};
  // Explicit planar projection: 0=XY, 1=XZ, 2=YZ. Curved faces receive the
  // same planar projection; this is appearance, never reference geometry.
  unsigned plane{};
  // Row-major affine map from displayed coordinates into the authored local
  // millimetre frame. Occurrence presentation composes its inverse placement.
  std::array<double, 12> frame{1,0,0,0, 0,1,0,0, 0,0,1,0};
  bool operator==(const SurfaceTexture &other) const {
    return (image == other.image || (image && other.image && image->digest == other.image->digest)) &&
        size_mm == other.size_mm && offset_mm == other.offset_mm &&
        rotation_degrees == other.rotation_degrees && plane == other.plane && frame == other.frame;
  }
};
struct SurfaceStyle {
  std::string color{"#B9C2CC"};
  double roughness{0.55};
  double metallic{};
  std::optional<SurfaceTexture> texture;
  bool operator==(const SurfaceStyle &) const = default;
};
struct SurfaceGroup {
  std::string id;
  std::string name;
  std::string body_id;
  SurfaceStyle style;
  std::vector<std::string>
      faces; // persisted result-face owner ID :: semantic key (appearance only)
  bool operator==(const SurfaceGroup &) const = default;
};
struct Appearance {
  SurfaceStyle body;
  std::map<std::string, SurfaceStyle> bodies;
  std::map<std::string, std::string> owner_bodies;
  std::vector<SurfaceGroup> groups;
  bool operator==(const Appearance &) const = default;
};
struct NamedStyle {
  std::string id, name, category;
  SurfaceStyle style;
  bool operator==(const NamedStyle &) const = default;
};
} // namespace zima::kernel
