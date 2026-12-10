#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/document/linked_sketch_visit.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/family_operations.hpp>
#include <nlohmann/json.hpp>
#include <map>
#include <set>
#include <cctype>

namespace zima::workspace {
bool refresh_linked_sketch_profiles(const Workspace& live,document::PartDocument& part,const std::string& only_feature) {
    using Key=std::pair<std::string,std::filesystem::path>;
    std::map<Key,std::optional<document::PartDocument>> loaded;
    std::set<Key> checked;
    return document::refresh_linked_sketch_profiles(part,[&](const auto& source)->const document::PartDocument* {
        auto path=source.source_file;
        if(path.is_relative()) {
            if(const auto* owner=live.open_part(part.document_id))path=owner->path.parent_path()/path;
            else if(const auto* owner=live.open_assembly(part.document_id))path=owner->path.parent_path()/path;
        }
        const Key key{source.document_id,path};
        try {
            if(!checked.contains(key)) {
                require_acyclic_document_dependency(live,part.document_id,source.document_id,path);
                checked.insert(key);
            }
            if(const auto* open=live.open_part(source.document_id))return &open->session.document();
            if(const auto* cached=live.cached_part_source_document(path,source.document_id))return cached;
            auto [entry,fresh]=loaded.try_emplace(key);
            if(fresh) {
                auto extension=path.extension().string();
                std::ranges::transform(extension,extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
                if(const auto* open=live.open_assembly(source.document_id))entry->second=open->session.document().feature_document();
                else if(const auto* cached=live.cached_assembly_source_document(path,source.document_id))entry->second=cached->feature_document();
                else if(extension==".asmz")entry->second=read_family_assembly(&live,path,source.document_id,false).feature_document();
                else if(source.document_id.find(":family:")==std::string::npos)
                    entry->second=document::PartDocument::load(path);
                else {
                    std::vector<kernel::BodyResult> calculated;
                    entry->second=read_family_part(&live,path,source.document_id,calculated);
                }
            }
            return entry->second?&*entry->second:nullptr;
        } catch(const DocumentDependencyError& error) {
            if(std::string_view(error.code)!="dependency_unavailable"&&std::string_view(error.code)!="dependency_identity")throw;
        } catch(const std::invalid_argument&) {} catch(const std::runtime_error&) {}
        catch(const nlohmann::json::exception&) {}
        return nullptr;
    },only_feature);
}
bool refresh_linked_sketch_profiles(const Workspace& live,assembly::AssemblyDocument& assembly,const std::string& only_feature) {
    if(std::ranges::none_of(assembly.cuts,[&](const auto& cut) {
        if(!only_feature.empty()&&cut.definition.id!=only_feature)return false;
        bool linked=false;document::visit_linked_sketch_definitions(cut.definition,[&](const auto&,auto*){linked=true;});
        return linked;
    }))return false;
    auto carrier=assembly.feature_document();
    if(!refresh_linked_sketch_profiles(live,carrier,only_feature))return false;
    assembly.sketches=std::move(carrier.sketches);
    for(auto& cut:assembly.cuts)if(const auto* feature=carrier.find_container(cut.definition.id))
        cut.definition=*feature;
    return true;
}
}
