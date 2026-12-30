// SPDX-License-Identifier: GPL-3.0-or-later
#include <zima/workspace/catalogue_copy.hpp>
#include "catalogue_copy_tree.hpp"
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/document_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/document_copy_json.hpp>
#include <algorithm>
#include <set>

namespace zima::workspace {
namespace {
namespace fs=std::filesystem;
using detail::PublishedSource;
struct CatalogueTree {
    Workspace& sources;
    fs::path root;
    std::map<std::string,PublishedSource> published;
    std::set<std::string> visiting;
    unsigned serial{};
    detail::CatalogueTarget local_target;

    std::string load(const fs::path& file,const std::string& expected) {
        const auto row=expected.find(":family:");
        const auto owner=expected.substr(0,row);
        const auto present=sources.document_id_for_path(file);
        // File identity matters even when two directories contain copies with
        // the same document ID. Never borrow another project's open document.
        if(present&&family_owner(sources,*present)!=owner)
            throw std::invalid_argument("Invalid component source.");
        if(!present&&(sources.find(expected)||sources.find(owner)))
            throw std::invalid_argument("Invalid component source.");
        if(!sources.find(expected)) {
            if(row!=std::string::npos) {
                if(native_document_type(file)==NativeDocumentType::Part) {
                    std::vector<kernel::BodyResult> cache;
                    auto member=read_family_part(&sources,file,expected,cache);
                    sources.add_part(std::move(member),std::move(cache),file);
                } else sources.add_assembly(read_family_assembly(&sources,file,expected),file);
            } else {
                const auto doc=insert_native_document(sources,read_native_document(file,native_source_resolver(sources)));
                if(doc!=expected)throw std::invalid_argument("Family variant no longer exists.");
            }
        }
        if(!sources.open_part(expected)&&!sources.open_assembly(expected))
            throw std::invalid_argument("Invalid component source.");
        return expected;
    }
    PublishedSource stage(const std::string& id,const fs::path& source,fs::path target={}) {
        if(const auto i=published.find(id);i!=published.end())return i->second;
        if(!visiting.insert(id).second)throw std::invalid_argument("Cyclic document dependency.");
        if(target.empty()&&local_target)target=local_target(sources,source,id);
        if(target.empty()) {
            target=root/"components"/std::to_string(++serial)/source.filename();
            sources.require_part_write({},target);
            fs::create_directories(target.parent_path());
        }
        PublishedSource result{target,{}};
        if(sources.open_part(id)) {
            copy_component_part(sources,id,target);
            result.id=document::PartDocument::load(target).document_id;
        } else {
            // Keep a private definition. Opening a dependency can relocate
            // the workspace states, so never hold a borrowed session here.
            auto doc=sources.open_assembly(id)->session.document();
            std::map<std::string,PublishedSource> children;
            for(const auto& occurrence:doc.components) {
                if(occurrence.source_kind==assembly::ComponentSourceKind::Pattern||occurrence.derived_copy)continue;
                if(occurrence.source_missing||occurrence.source_document_id.empty()||occurrence.source_path.empty())
                    throw std::invalid_argument("Missing component source.");
                const auto file=(source.parent_path()/occurrence.source_path).lexically_normal();
                const auto& child=occurrence.source_document_id;
                if(!children.contains(child))children.emplace(child,stage(load(file,child),file));
                else if(local_target) {
                    // A reused ID from a different source folder is ambiguous.
                    const auto& original=std::visit([](const auto& s)->const fs::path&{return s.path;},*sources.find(child));
                    if(file!=original&&!fs::equivalent(file,original))
                        throw std::invalid_argument("Invalid component source.");
                }
            }
            result.id=document::PartDocument::create_default().document_id;
            for(auto& occurrence:doc.components) {
                const auto found=children.find(occurrence.source_document_id);
                if(found==children.end())continue;
                occurrence.source_path=found->second.file;
                if(!occurrence.derived_copy)
                    occurrence.source_name=document::path_to_utf8(found->second.file.filename());
            }
            auto data=doc.serialized({result.id,source,target});
            for(const auto& [old,child]:children)
                document::remap_document_identity(data,old,child.id);
            auto copy=assembly::AssemblyDocument::from_serialized(data);
            copy.native_source_path=target;
            copy.save(target);
            const auto check=assembly::AssemblyDocument::load(target);
            for(const auto& c:check.components)if(c.source_missing)
                throw std::invalid_argument("Missing component source.");
        }
        visiting.erase(id);
        published.emplace(id,result);
        return result;
    }
};
}

detail::CatalogueFiles detail::stage_local_tree(Workspace sources,const fs::path& file,
        const std::string& id,const CatalogueTarget& allocate) {
    sources.file_reservation={};
    CatalogueTree tree{sources,{}};
    tree.local_target=allocate;
    tree.stage(tree.load(file,id),file);
    return std::move(tree.published);
}

void stage_catalogue_copy(Workspace sources,const kernel::OcctKernel& kernel,
        const fs::path& source,const CatalogueSelection& choice,const fs::path& target) {
    if(source.empty()||target.empty()||choice.source_id.empty()||fs::exists(target)||
       !fs::is_directory(target.parent_path())||!fs::is_empty(target.parent_path()))
        throw std::invalid_argument("Invalid component source.");
    sources.file_reservation={};
    sources.require_part_write({},target);
    CatalogueTree tree{sources,target.parent_path()};
    auto id=tree.load(source,choice.source_id);
    if(!choice.row_id.empty()) {
        const auto table=family_table(sources,id);
        const auto row=std::ranges::find(table.instances,choice.row_id,&document::FamilyInstance::id);
        if(row==table.instances.end())throw std::invalid_argument("Family variant no longer exists.");
        id=open_family_instance(sources,kernel,id,row->name,false);
    }
    const auto copy=tree.stage(id,source,target);
    if(choice.inputs.empty())return;
    // Drive only the detached documents. This also isolates two different
    // configurations of the same original in one top-level assembly.
    Workspace local;
    local.part_write_error=[root=fs::canonical(target.parent_path())](const fs::path& path)->std::string {
        const auto relative=fs::weakly_canonical(path).lexically_relative(root);
        return relative.empty()||*relative.begin()==".."?"The destination is read-only or protected.":"";
    };
    const auto root=insert_native_document(local,read_native_document(copy.file));
    if(root!=copy.id)throw std::invalid_argument("Invalid component source.");
    const auto* part=local.open_part(root);
    const bool isPart=part!=nullptr;
    const auto inputs=document::catalogue_inputs(part?part->session.document().relations:
        local.open_assembly(root)->session.document().relations);
    auto values=user_parameters(local,root);
    // After overriding a Family dimension the row name can describe the old
    // size. Restore the authored generic description in this private copy.
    if(isPart&&!choice.row_id.empty()&&std::ranges::any_of(inputs,[&](const auto& input) {
        return !input.default_dimension.empty()&&choice.inputs.contains(input.name)&&
            values.flat.contains(input.name)&&values.flat.at(input.name)!=choice.inputs.at(input.name);
    })) {
        const auto generic=user_parameters(sources,choice.source_id);
        if(generic.values.contains("name")) {
            values.values["name"]=generic.values.at("name");
            values.flat.erase("name");
            if(generic.flat.contains("name"))values.flat["name"]=generic.flat.at("name");
        }
    }
    for(const auto& [key,value]:choice.inputs) {
        if(std::ranges::find(inputs,key,&document::CatalogueInput::name)==inputs.end()||
           !values.flat.contains(key))throw std::invalid_argument("Invalid component source.");
        values.values[key][""]=value;
    }
    static_cast<void>(set_user_parameters(local,root,std::move(values)));
    PartCalculationPolicy strict;
    strict.reject_errors=true;
    if(isPart)static_cast<void>(regenerate_part(local,kernel,root,strict));
    else regenerate_assembly(local,kernel,root,strict);
    for(const auto& [old,model]:tree.published)if(local.find(model.id)) {
        const auto saved=prepare_document_save(local,model.id,model.file).write();
        if(!complete_document_save(local,saved))throw std::runtime_error("Invalid component source.");
    }
    const auto check=read_native_document(target);
    if(check.id()!=root)throw std::invalid_argument("Invalid component source.");
}
}
