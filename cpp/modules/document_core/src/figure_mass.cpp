#include <zima/document/physical_properties.hpp>
#include <openssl/evp.h>
#include <nlohmann/json.hpp>
#include <array>
#include <cstdint>

namespace zima::document {
namespace {
// Read only the GLB header and JSON chunk. Physical analysis never needs the
// embedded buffers, textures, skinning, or a Qt/Blender runtime.
double payload_kg(std::string_view uri) {
    uri.remove_prefix(kernel::figure::glbPrefix.size());
    if(uri.size()<40 || uri.size()%4)return 0;
    const auto decode=[&](unsigned char* dest,int chars){
        return EVP_DecodeBlock(dest,reinterpret_cast<const unsigned char*>(uri.data()),chars);
    };
    std::array<unsigned char,21> header{};
    if(decode(header.data(),28)!=21)return 0;
    const auto word=[&](int i){
        return std::uint32_t(header[i]) | (std::uint32_t(header[i+1])<<8) |
               (std::uint32_t(header[i+2])<<16) | (std::uint32_t(header[i+3])<<24);
    };
    const auto length=word(12);
    if(word(0)!=0x46546c67 || word(4)!=2 || word(16)!=0x4e4f534a ||
       length%4 || length>16*1024*1024 || length+28>word(8) ||
       (std::uint64_t(word(8))+2)/3*4!=uri.size())return 0;
    const int groups=int((20+length+2)/3);
    std::string bytes(groups*3,'\0');
    if(decode(reinterpret_cast<unsigned char*>(bytes.data()),groups*4)!=groups*3)return 0;
    const auto root=nlohmann::json::parse(bytes.data()+20,bytes.data()+20+length,nullptr,false);
    const nlohmann::json::json_pointer key("/asset/extras/zcFigure");
    if(!root.contains(key))return 0;
    const auto& meta=root.at(key);
    if(!meta.contains("version") || meta.at("version")!=1 ||
       !meta.contains("includeMass") || meta.at("includeMass")!=true ||
       !meta.contains("massKg") || !meta.at("massKg").is_number())return 0;
    const auto kg=meta.at("massKg").get<double>();
    return std::isfinite(kg) && kg>0 && kg<=1.e9 ? kg : 0.;
}
}

double figure_mass_kg(const PartDocument& doc) {
    double total=0;
    for(const auto& item:doc.history) {
        if(item.feature_kind!=FeatureKind::ImportedStep || item.suppressed ||
           !item.imported_step.source_path.starts_with(kernel::figure::glbPrefix))continue;
        const auto* body=doc.body_owner_for_object(item.id);
        if(!body || body->suppressed)continue;
        const auto& graph=doc.body_history;
        const auto end=graph.order().begin()+graph.insertion_cursor();
        if(std::find(graph.order().begin(),end,body->scope.id)==end)continue;
        const auto cursor=body->entries.begin()+body->cursor;
        if(std::find_if(body->entries.begin(),cursor,[&](const auto& entry){return entry.id==item.id;})==cursor)continue;
        total+=payload_kg(item.imported_step.source_path);
    }
    return total;
}
} // namespace zima::document
