#pragma once
#include <zima/kernel/appearance.hpp>
namespace zima::document {
std::string serialize_surface_style(const kernel::SurfaceStyle& value);
kernel::SurfaceStyle deserialize_surface_style(const std::string& value);
std::shared_ptr<const kernel::SurfaceImage> make_surface_image(unsigned width,
    unsigned height, std::vector<std::uint8_t> rgb);
using SurfaceImages = std::map<std::string,std::shared_ptr<const kernel::SurfaceImage>>;
std::string serialize_surface_images(const SurfaceImages& images);
SurfaceImages deserialize_surface_images(const std::string& value);
std::string serialize_appearance(const kernel::Appearance &value,SurfaceImages* shared_images=nullptr);
kernel::Appearance deserialize_appearance(const std::string &value,const SurfaceImages* shared_images=nullptr);
void validate_appearance(const kernel::Appearance &value);
std::vector<kernel::NamedStyle> default_surface_palette();
std::string serialize_palette(const std::vector<kernel::NamedStyle> &value);
std::vector<kernel::NamedStyle> deserialize_palette(const std::string &value);
} // namespace zima::document
