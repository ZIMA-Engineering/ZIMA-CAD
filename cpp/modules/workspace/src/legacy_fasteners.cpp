#include "legacy_fasteners.hpp"
#include <zima/document/document_copy_json.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/stock_measurements.hpp>
#include <zima/document/file_path.hpp>
#include <openssl/evp.h>
#include <zlib.h>
#include <fstream>
#include <algorithm>
#include <list>
#include <map>
#include <mutex>
#include <string_view>

namespace zima::workspace::legacy_fasteners {
namespace {
namespace fs=std::filesystem;
using Json=nlohmann::json;
struct Link {
    const char *legacy, *old_path, *family_path, *variant;
    const char *file_hash, *definition_hash, *recipe;
    bool resolve_first;
};
// Sorted by the retired Part ID. Each compressed recipe contains only the
// historical identifier substitutions and JSON patch to the authored row.
// Both the Family bytes and the reconstructed definition are pinned.
constexpr Link links[] = {
#include "legacy_fasteners.inc"
};
static_assert(std::size(links)==1819);
void require(bool valid) {
    if(!valid)throw std::runtime_error("Invalid legacy factory Part");
}
std::string digest(std::string_view input) {
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned size{};
    require(EVP_Digest(input.data(),input.size(),hash,&size,EVP_sha256(),nullptr)==1);
    constexpr char hex[]="0123456789abcdef";
    std::string result;
    result.reserve(size*2);
    for(unsigned i=0;i<size;++i) {
        result.push_back(hex[hash[i]>>4]);
        result.push_back(hex[hash[i]&15]);
    }
    return result;
}
bool verified(const fs::path& file,const Link& entry) {
    if(!fs::is_regular_file(fs::symlink_status(file)))return false;
    std::ifstream input(document::native_file_io_path(file),std::ios::binary|std::ios::ate);
    const auto size=input.tellg();
    if(size<=0||size>16*1024*1024)return false;
    std::string bytes(static_cast<std::size_t>(size),'\0');
    if(!input.seekg(0).read(bytes.data(),size))return false;
    const auto hash=digest(bytes);
    if(hash==entry.file_hash)return true;
    // Accept only the independently verified successor of this exact family.
    static constexpr std::pair<std::string_view,std::string_view> classified[]={
#include "classified_fasteners.inc"
    };
    return std::ranges::any_of(classified,[&](auto& p){return p.first==entry.file_hash&&p.second==hash;});
}
Json decode_recipe(std::string_view text) {
    // The compiled recipes use base64 and a length-prefixed zlib stream.
    std::vector<unsigned char> data(text.size());
    const int count=EVP_DecodeBlock(data.data(),reinterpret_cast<const unsigned char*>(text.data()),static_cast<int>(text.size()));
    require(count>4);
    uLongf size{};
    for(int i=0;i<4;++i)size=(size<<8)|data[i];
    require(size>0&&size<1024*1024);
    std::vector<unsigned char> output(size);
    require(uncompress(output.data(),&size,data.data()+4,count-4)==Z_OK&&size==output.size());
    return Json::parse(output);
}
document::PartDocument historical_part(const fs::path& file,const Link& entry) {
    std::vector<kernel::BodyResult> bodies;
    auto parent=document::PartDocument::load(file,&bodies);
    // Retired files predate component classification. Restore their original
    // metadata before evaluating the historical patches and definition digest.
    parent.user_parameters.erase("part.type");
    parent.user_parameter_values.erase("part.type");
    parent.user_parameter_labels.erase("part.type");
    std::erase(parent.user_parameter_order,"part.type");
    const std::string variant=entry.variant;
    require(variant.starts_with(parent.document_id+":family:"));
    const auto row_id=variant.substr(parent.document_id.size()+8);
    auto table=document::parse_family_table(parent.family_table);
    require(std::ranges::count(table.instances,row_id,&document::FamilyInstance::id)==1);
    auto member=[&] {
        // Projected sketch points in these rows need their authored references
        // evaluated before the original IDs and numeric corrections are applied.
        if(entry.resolve_first) {
            auto result=family_part_source(parent,bodies,variant);
            require(result.document_id==variant&&result.family.parent_id==parent.document_id&&result.family.row_id==row_id);
            require(!bodies.empty()&&bodies.back().calculation_errors.empty()&&bodies.back().volume>0);
            return result;
        }
        // Other rows only need one solid calculation, under their historical ID.
        require(parent.family.evaluated.empty());
        const auto row=std::ranges::find(table.instances,row_id,&document::FamilyInstance::id);
        parent.family={};
        auto seed=parent.serialized();
        document::remap_document_identity(seed,parent.document_id,variant);
        auto result=document::PartDocument::from_serialized(seed);
        apply_family_variant(result,table,*row);
        result.family.parent_id=parent.document_id;
        result.family.row_id=row_id;
        if(!result.relations.empty())apply_relation_dimensions(result,document::physical_values(result,{}));
        return result;
    }();
    member.family={};
    auto packet=member.serialized();
    document::remap_document_identity(packet,member.document_id,entry.legacy);
    const auto recipe=decode_recipe(entry.recipe);
    const auto ids=recipe.at("ids").get<std::map<std::string,std::string>>();
    // These IDs can also occur inside compound reference keys and expressions.
    // Substitute in a single pass so a destination is never remapped again.
    std::string text=packet.dump();
    for(std::size_t i=0;(i=text.find("01a",i))!=std::string::npos;) {
        const auto found=ids.find(text.substr(i,32));
        if(found==ids.end()){++i;continue;}
        require(found->second.size()==32);
        text.replace(i,32,found->second);
        i+=32;
    }
    auto part=document::PartDocument::from_serialized(Json::parse(text).patch(recipe.at("patch")));
    require(part.document_id==entry.legacy&&part.family.parent_id.empty()&&document::parse_family_table(part.family_table).instances.empty());
    return part;
}
std::shared_ptr<const Source> build(const fs::path& file,const Link& entry) {
    auto part=historical_part(file,entry);
    kernel::OcctKernel kernel;
    PartCalculationPolicy policy;
    policy.reject_errors=true;
    auto bodies=calculate_part_with_resolved_references(kernel,part,nullptr,policy);
    require(!bodies.empty()&&bodies.back().calculation_errors.empty());
    if(!bodies.back().physical_properties_current)(void)complete_part_physical_analysis(kernel,part,bodies,true);
    require(bodies.back().physical_properties_current&&bodies.back().volume>0);
    if(!part.relations.empty())apply_relation_parameters(part,part_relation_values(part,bodies));
    auto authored=part.serialized();
    authored.erase("calculation_definition_fingerprint");
    // The historical digest was computed on the payload-99 definition.
    // Back-project only the empty additive inspection extension.
    require(authored.at("format_version")==100&&part.tolerance_studies.empty()&&
            part.manufacturing_tolerance==document::ManufacturingTolerance{});
    authored.erase("tolerances");authored["format_version"]=99;
    require(digest(authored.dump())==entry.definition_hash&&verified(file,entry));
    return std::make_shared<Source>(Source{std::move(part),std::move(bodies)});
}
}

std::shared_ptr<const Source> recover(const std::filesystem::path& path,const std::string& expected) {
    if(expected.size()!=32||path.empty())return {};
    const auto it=std::lower_bound(std::begin(links),std::end(links),expected,
        [](const Link& link,const std::string& id){return std::string_view(link.legacy)<id;});
    if(it==std::end(links)||it->legacy!=expected)return {};
    try {
        const auto old=fs::absolute(path).lexically_normal();
        auto root=old;
        for(const auto& segment:fs::path(it->old_path))root=root.parent_path();
        if(root.filename()!="02-ENGINEERING-TABLES"||root.parent_path().filename()!="lib"||
           root.parent_path().parent_path().filename()!="config"||old!=root/it->old_path)return {};
        document::NativeReadCapture::observe(old);
        if(fs::symlink_status(old).type()!=fs::file_type::not_found)return {};
        const auto file=root/it->family_path;
        document::NativeReadCapture::observe(file);
        if(!verified(file,*it))return {};

        // Reuse across assembly open, regeneration and BOM reads. Every lookup
        // verified the complete Family bytes, so equal IDs imply equal inputs.
        static std::mutex mutex;
        static std::list<std::pair<const Link*,std::shared_ptr<const Source>>> recent;
        {
            std::lock_guard lock(mutex);
            auto found=std::ranges::find(recent,it,[](const auto& pair){return pair.first;});
            if(found!=recent.end()) {
                recent.splice(recent.begin(),recent,found);
                return recent.front().second;
            }
        }
        auto source=build(file,*it);
        if(fs::symlink_status(old).type()!=fs::file_type::not_found)return {};
        std::lock_guard lock(mutex);
        recent.emplace_front(it,source);
        if(recent.size()>32)recent.pop_back();
        return source;
    } catch(const std::exception&) {
        // Preserve the usual unresolved-source behavior, including the last frame.
        return {};
    }
}
}
