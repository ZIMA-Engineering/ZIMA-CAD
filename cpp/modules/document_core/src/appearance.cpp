#include <cmath>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <utility>
#include <mutex>
#include <openssl/evp.h>
#include <zlib.h>
#include <zima/document/appearance.hpp>
namespace zima::document {
using nlohmann::json;
namespace {
constexpr std::size_t max_image_bytes=2048u*2048u*3u;
std::mutex image_mutex;
std::map<std::string,std::weak_ptr<const kernel::SurfaceImage>> image_pool;
std::string image_digest(unsigned width,unsigned height,const std::vector<std::uint8_t>& rgb) {
  const auto prefix=std::to_string(width)+"x"+std::to_string(height)+":rgb8:";
  auto* context=EVP_MD_CTX_new();
  if(!context)throw std::runtime_error("Cannot hash surface image");
  unsigned char digest[EVP_MAX_MD_SIZE];unsigned length{};
  const bool ok=EVP_DigestInit_ex(context,EVP_sha256(),nullptr)==1&&
      EVP_DigestUpdate(context,prefix.data(),prefix.size())==1&&
      EVP_DigestUpdate(context,rgb.data(),rgb.size())==1&&
      EVP_DigestFinal_ex(context,digest,&length)==1;
  EVP_MD_CTX_free(context);
  if(!ok)throw std::runtime_error("Cannot hash surface image");
  std::string result;result.reserve(length*2);
  for(unsigned i=0;i<length;++i){result.push_back("0123456789abcdef"[digest[i]>>4]);result.push_back("0123456789abcdef"[digest[i]&15]);}
  return result;
}
void validate_size(unsigned width,unsigned height,std::size_t size) {
  if(!width||!height||width>2048||height>2048||size!=std::size_t(width)*height*3)
    throw std::invalid_argument("Invalid surface image dimensions");
}
std::shared_ptr<const kernel::SurfaceImage> intern(kernel::SurfaceImage image) {
  std::lock_guard lock(image_mutex);
  if(auto existing=image_pool[image.digest].lock())return existing;
  std::erase_if(image_pool,[](const auto& entry){return entry.second.expired();});
  auto result=std::make_shared<const kernel::SurfaceImage>(std::move(image));
  image_pool[result->digest]=result;return result;
}
json encode_image(const kernel::SurfaceImage& image) {
  return {{"width",image.width},{"height",image.height},{"sha256",image.digest},{"rgb_zlib_base64",image.rgb_zlib_base64}};
}
std::shared_ptr<const kernel::SurfaceImage> decode_image(const json& j) {
  kernel::SurfaceImage image;image.width=j.at("width");image.height=j.at("height");
  const auto bytes=std::size_t(image.width)*image.height*3;
  validate_size(image.width,image.height,bytes);
  image.digest=j.at("sha256");image.rgb_zlib_base64=j.at("rgb_zlib_base64");
  const auto& encoded=image.rgb_zlib_base64;
  if(encoded.empty()||encoded.size()%4||encoded.size()>2*max_image_bytes||
      encoded.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")!=std::string::npos)
    throw std::invalid_argument("Invalid embedded surface image");
  // Reopening shared source files must not repeatedly decompress the same
  // verified payload. Match the payload as well as its claimed digest.
  {
    std::lock_guard lock(image_mutex);
    const auto found=image_pool.find(image.digest);
    if(found!=image_pool.end())if(auto old=found->second.lock();old&&old->width==image.width&&old->height==image.height&&old->rgb_zlib_base64==encoded)return old;
  }
  std::vector<unsigned char> packed(encoded.size()/4*3);
  const int decoded=EVP_DecodeBlock(packed.data(),reinterpret_cast<const unsigned char*>(encoded.data()),static_cast<int>(encoded.size()));
  if(decoded<0)throw std::invalid_argument("Invalid embedded surface image");
  const auto padding=(encoded.back()=='=')+(encoded[encoded.size()-2]=='=');
  packed.resize(decoded-padding);
  image.rgb.resize(bytes);uLongf output=static_cast<uLongf>(bytes);uLong input=static_cast<uLong>(packed.size());
  if(uncompress2(image.rgb.data(),&output,packed.data(),&input)!=Z_OK||output!=bytes||input!=packed.size()||
      image_digest(image.width,image.height,image.rgb)!=image.digest)
    throw std::invalid_argument("Invalid embedded surface image");
  return intern(std::move(image));
}
void validate(const kernel::SurfaceStyle &s) {
  if ((s.color.size() != 7 && s.color.size() != 9) || s.color.front() != '#' ||
      s.color.find_first_not_of("0123456789abcdefABCDEF", 1) !=
          std::string::npos ||
      !std::isfinite(s.roughness) || s.roughness < 0.04 || s.roughness > 1 ||
      !std::isfinite(s.metallic) || s.metallic < 0 || s.metallic > 1)
    throw std::invalid_argument("Invalid surface appearance");
  if(s.texture) {
    const auto& t=*s.texture;
    if(!t.image||t.plane>2||!std::isfinite(t.rotation_degrees))throw std::invalid_argument("Invalid surface texture");
    validate_size(t.image->width,t.image->height,t.image->rgb.size());
    if(t.image->digest.size()!=64||t.image->rgb_zlib_base64.empty())throw std::invalid_argument("Invalid surface texture image");
    for(auto size:t.size_mm)if(!std::isfinite(size)||size<.001||size>1e9)throw std::invalid_argument("Invalid surface texture size");
    for(auto offset:t.offset_mm)if(!std::isfinite(offset))throw std::invalid_argument("Invalid surface texture offset");
    for(auto coefficient:t.frame)if(!std::isfinite(coefficient))throw std::invalid_argument("Invalid surface texture frame");
    const auto& m=t.frame;
    const double determinant=m[0]*(m[5]*m[10]-m[6]*m[9])-m[1]*(m[4]*m[10]-m[6]*m[8])+m[2]*(m[4]*m[9]-m[5]*m[8]);
    if(!std::isfinite(determinant)||std::abs(determinant)<1e-18)throw std::invalid_argument("Invalid surface texture frame");
  }
}
json encode(const kernel::SurfaceStyle &s,SurfaceImages* images=nullptr) {
  validate(s);
  json result{
      {"color", s.color}, {"roughness", s.roughness}, {"metallic", s.metallic}};
  if(s.texture) {
    const auto& t=*s.texture;
    json image;
    if(images){images->try_emplace(t.image->digest,t.image);image=t.image->digest;}
    else image=encode_image(*t.image);
    result["texture"]={{"image",std::move(image)},{"size_mm",t.size_mm},{"offset_mm",t.offset_mm},
        {"rotation_degrees",t.rotation_degrees},{"plane",t.plane},{"frame",t.frame}};
  }
  return result;
}
kernel::SurfaceStyle decode(const json &j,const std::map<std::string,std::shared_ptr<const kernel::SurfaceImage>>* images=nullptr) {
  kernel::SurfaceStyle s{j.at("color"), j.at("roughness"), j.at("metallic")};
  if(j.contains("texture")) {
    const auto& value=j.at("texture");kernel::SurfaceTexture t;
    t.image=images?images->at(value.at("image").get<std::string>()):decode_image(value.at("image"));
    t.size_mm=value.at("size_mm");t.offset_mm=value.at("offset_mm");
    t.rotation_degrees=value.at("rotation_degrees");t.plane=value.at("plane");t.frame=value.at("frame");s.texture=std::move(t);
  }
  validate(s);
  return s;
}
} // namespace
std::string serialize_surface_style(const kernel::SurfaceStyle& value){return encode(value).dump();}
kernel::SurfaceStyle deserialize_surface_style(const std::string& value){return decode(json::parse(value));}
std::shared_ptr<const kernel::SurfaceImage> make_surface_image(unsigned width,unsigned height,std::vector<std::uint8_t> rgb) {
  validate_size(width,height,rgb.size());kernel::SurfaceImage image;
  image.width=width;image.height=height;image.digest=image_digest(width,height,rgb);
  {
    std::lock_guard lock(image_mutex);const auto found=image_pool.find(image.digest);
    if(found!=image_pool.end())if(auto old=found->second.lock())return old;
  }
  uLongf length=compressBound(static_cast<uLong>(rgb.size()));std::vector<unsigned char> packed(length);
  if(compress2(packed.data(),&length,rgb.data(),static_cast<uLong>(rgb.size()),Z_BEST_SPEED)!=Z_OK)throw std::runtime_error("Cannot encode surface image");
  image.rgb_zlib_base64.resize(4*((length+2)/3)+1);
  const int count=EVP_EncodeBlock(reinterpret_cast<unsigned char*>(image.rgb_zlib_base64.data()),packed.data(),static_cast<int>(length));
  image.rgb_zlib_base64.resize(count);image.rgb=std::move(rgb);return intern(std::move(image));
}
void validate_appearance(const kernel::Appearance &a) {
  std::set<std::string> images;std::size_t total{};
  const auto image_budget=[&](const kernel::SurfaceStyle& style) {
    if(style.texture&&style.texture->image&&images.insert(style.texture->image->digest).second) {
      total+=style.texture->image->rgb.size();
      if(images.size()>64||total>128u*1024u*1024u)throw std::invalid_argument("Surface images exceed the document budget");
    }
  };
  validate(a.body);
  image_budget(a.body);
  for (const auto &[id, s] : a.bodies) {
    if (id.empty())
      throw std::invalid_argument("Empty body ID");
    validate(s);
    image_budget(s);
  }
  std::set<std::string> ids, faces;
  for (const auto &g : a.groups) {
    validate(g.style);
    image_budget(g.style);
    if (g.id.empty() || g.name.empty() || !ids.insert(g.id).second)
      throw std::invalid_argument("Invalid appearance group");
    for (const auto &f : g.faces)
      if (f.find("::") == std::string::npos || !faces.insert(f).second)
        throw std::invalid_argument(
            "A face belongs to exactly one appearance group");
  }
}
namespace {
json encode_images(const SurfaceImages& images) {
  json result=json::object();std::size_t total{};
  if(images.size()>64)throw std::invalid_argument("Too many surface images");
  for(const auto& [id,image]:images) {
    if(!image||id!=image->digest)throw std::invalid_argument("Invalid surface image identity");
    total+=image->rgb.size();
    if(total>128u*1024u*1024u)throw std::invalid_argument("Surface images exceed the document budget");
    result[id]=encode_image(*image);
  }
  return result;
}
SurfaceImages decode_images(const json& json_images) {
  SurfaceImages images;std::size_t total{};
  if(!json_images.is_object()||json_images.size()>64)throw std::invalid_argument("Too many surface images");
  for(const auto& [id,data]:json_images.items()) {
    const auto width=data.at("width").get<unsigned>(),height=data.at("height").get<unsigned>();
    validate_size(width,height,std::size_t(width)*height*3);total+=std::size_t(width)*height*3;
    if(total>128u*1024u*1024u)throw std::invalid_argument("Surface images exceed the document budget");
    auto image=decode_image(data);if(image->digest!=id)throw std::invalid_argument("Invalid surface image identity");images.emplace(id,std::move(image));
  }
  return images;
}
} // namespace
std::string serialize_surface_images(const SurfaceImages& images){return encode_images(images).dump();}
SurfaceImages deserialize_surface_images(const std::string& value){return decode_images(json::parse(value));}
std::string serialize_appearance(const kernel::Appearance &a,SurfaceImages* shared_images) {
  validate_appearance(a);
  SurfaceImages local_images;auto* images=shared_images?shared_images:&local_images;
  json j{{"body", encode(a.body,images)},
         {"bodies", json::object()},
         {"owners", a.owner_bodies},
         {"groups", json::array()}};
  for (const auto &[id, s] : a.bodies)
    j["bodies"][id] = encode(s,images);
  for (const auto &g : a.groups)
    j["groups"].push_back({{"id", g.id},
                           {"name", g.name},
                           {"body_id", g.body_id},
                           {"style", encode(g.style,images)},
                           {"faces", g.faces}});
  if(!local_images.empty())j["images"]=encode_images(local_images);
  return j.dump();
}
kernel::Appearance deserialize_appearance(const std::string &value,const SurfaceImages* shared_images) {
  const auto j = json::parse(value);
  kernel::Appearance a;
  if (j.empty())
    return a;
  const auto local_images=shared_images||!j.contains("images")?SurfaceImages{}:decode_images(j.at("images"));
  const auto* images=shared_images?shared_images:&local_images;
  a.body = decode(j.at("body"),images);
  for (const auto &[id, s] : j.at("bodies").items())
    a.bodies[id] = decode(s,images);
  a.owner_bodies = j.at("owners").get<std::map<std::string, std::string>>();
  for (const auto &g : j.at("groups"))
    a.groups.push_back({g.at("id"), g.at("name"), g.at("body_id"),
                        decode(g.at("style"),images), g.at("faces")});
  validate_appearance(a);
  return a;
}
std::string serialize_palette(const std::vector<kernel::NamedStyle> &palette) {
  json j = json::array();
  for (const auto &p : palette)
    j.push_back({{"id", p.id},
                 {"name", p.name},
                 {"category", p.category},
                 {"style", encode(p.style)}});
  return j.dump();
}
std::vector<kernel::NamedStyle> deserialize_palette(const std::string &value) {
  std::vector<kernel::NamedStyle> result;
  std::set<std::string> ids;
  for (const auto &p : json::parse(value)) {
    kernel::NamedStyle s{p.at("id"), p.at("name"), p.at("category"),
                         decode(p.at("style"))};
    if (s.id.empty() || s.name.empty() || s.category.empty() ||
        !ids.insert(s.id).second)
      throw std::invalid_argument("Invalid palette item");
    result.push_back(std::move(s));
  }
  return result;
}
std::vector<kernel::NamedStyle> default_surface_palette() {
  std::vector<kernel::NamedStyle> p;
  const auto add = [&](std::string id, std::string name, std::string category,
                       const char *color, double roughness, double metal) {
    p.push_back({id, name, category, {color, roughness, metal}});
  };
  add("white", "Bílá", "Základní barvy", "#ECEFF1", .55, 0);
  add("graphite", "Grafitová", "Základní barvy", "#30343B", .55, 0);
  add("silver", "Stříbrná", "Základní barvy", "#B9C2CC", .55, 0);
  add("blue", "Modrá", "Základní barvy", "#3F6F9F", .55, 0);
  add("green", "Zelená", "Základní barvy", "#3F7652", .55, 0);
  add("violet", "Fialová", "Základní barvy", "#6B5A8E", .55, 0);
  add("skeleton", "Skeleton", "Základní barvy", "#4D8C78AE", .55, 0);
  add("burgundy", "Vínová", "Základní barvy", "#7A4654", .55, 0);
  add("sand", "Písková", "Základní barvy", "#B59A68", .55, 0);
  add("red", "Červená", "Základní barvy", "#E53935", .55, 0);
  add("orange", "Oranžová", "Základní barvy", "#FB8C00", .55, 0);
  add("yellow", "Žlutá", "Základní barvy", "#FDD835", .55, 0);
  add("bright-green", "Jasná zelená", "Základní barvy", "#43A047", .55, 0);
  add("bright-blue", "Jasná modrá", "Základní barvy", "#1E88E5", .55, 0);
  add("purple", "Purpurová", "Základní barvy", "#8E24AA", .55, 0);
  add("plastic-matte", "Matný plast", "Plasty", "#D7DBE0", .8, 0);
  add("plastic-gloss", "Lesklý plast", "Plasty", "#34495E", .17, 0);
  add("plastic-clear", "Čirý", "Plasty", "#33FFFFFF", .12, 0);
  add("plastic-smoked", "Kouřový", "Plasty", "#80000000", .17, 0);
  add("paint-blue", "Modrý lak", "Laky", "#225FC2", .18, 0);
  add("paint-red", "Červený lak", "Laky", "#B62520", .2, 0);
  add("steel", "Ocel", "Kovy", "#9BA1A6", .35, 1);
  add("stainless-matte", "Nerez matná", "Kovy", "#C1C5C8", .48, 1);
  add("stainless-polished", "Nerez leštěná", "Kovy", "#C1C5C8", .1, 1);
  add("aluminium", "Hliník", "Kovy", "#D5D8DC", .32, 1);
  add("bronze", "Bronz matný", "Kovy", "#AD7945", .42, 1);
  add("bronze-polished", "Bronz leštěný", "Kovy", "#AD7945", .12, 1);
  add("brass", "Mosaz", "Kovy", "#C6A55F", .23, 1);
  add("copper", "Měď", "Kovy", "#C57D5C", .24, 1);
  // Indicative screen swatches, not licensed RAL Digital colorimetry. See
  // doc/RAL_APPEARANCE_PALETTE.md for sources and the selected industrial set.
  for(const auto& [code,color]:std::initializer_list<std::pair<const char*,const char*>>{
      {"1015","#E6D2B5"},{"1016","#F1DD38"},{"1021","#F6B600"},{"1023","#F7B500"},
      {"2004","#E75B12"},{"3000","#AB2524"},{"3001","#A02128"},{"3024","#F70000"},
      {"5002","#2B2C7C"},{"5005","#154889"},{"5010","#13447C"},{"5015","#2874B2"},
      {"6011","#68825B"},{"6013","#797C5A"},{"6019","#B7D9B1"},
      {"7016","#373F43"},{"7032","#B9B9A8"},{"7035","#CBD0CC"},{"7040","#9DA3A6"},
      {"9003","#F4F8F4"},{"9005","#0A0A0D"},{"9010","#F7F9EF"},{"9016","#F7FBF5"}})
    add(std::string("ral-")+code,std::string("RAL ")+code,"RAL",color,.35,0);
  return p;
}
} // namespace zima::document
