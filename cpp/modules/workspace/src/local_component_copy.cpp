// SPDX-License-Identifier: GPL-3.0-or-later
#include <zima/workspace/local_component_copy.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include "catalogue_copy_tree.hpp"
#include <algorithm>
#include <set>
#include <cwctype>
#include <tuple>

namespace zima::workspace {
namespace {
namespace fs=std::filesystem;
using document::native_file_io_path;
using Path=assembly::InstancePath;
using Kind=assembly::ComponentSourceKind;

bool same_file(const fs::path& a,const fs::path& b) {
    if(a==b)return true;
    std::error_code ec;
    return fs::equivalent(native_file_io_path(a),native_file_io_path(b),ec);
}
struct Staging {
    fs::path root;
    explicit Staging(const fs::path& directory):root(directory/(".zc-local-"+kernel::make_stable_id())) {
        if(!fs::create_directory(native_file_io_path(root)))
            throw std::runtime_error("The destination is read-only or protected.");
    }
    ~Staging(){std::error_code ec;fs::remove_all(native_file_io_path(root),ec);}
    Staging(const Staging&)=delete;
};

// Keep occurrence paths stable. The same document can still occur outside the
// copied branch, so an unscoped document-wide substitution would be incorrect.
void rebind_references(assembly::AssemblyDocument& doc,const std::set<std::string>& roots,
        const detail::CatalogueFiles& copies) {
    const auto update=[&](const Path& path,std::string& id) {
        if(path.occurrence_ids.empty()||!roots.contains(path.occurrence_ids.front()))return;
        const bool origin=id.ends_with(":origin");
        const auto found=copies.find(origin?id.substr(0,id.size()-7):id);
        if(found!=copies.end())id=found->second.id+(origin?":origin":"");
    };
    const auto mate=[&](auto& ref){update(ref.instance_path,ref.owner_id);};
    const auto support=[&](auto& ref) {
        if(!ref.instance_path.empty())update(Path::decode(ref.instance_path),ref.owner_id);
    };
    const auto rows=[&](auto& references) {
        for(auto& row:references){mate(row.component_reference);mate(row.target_reference);}
    };
    for(auto& item:doc.components) {
        rows(item.placement_references);
        for(auto& position:item.positions)rows(position.references);
    }
    for(auto& object:doc.constructions)document::placement_reference_visit_detail::construction(object,support);
    for(auto& item:doc.sketch_containers)document::placement_reference_visit_detail::feature(item,support);
    for(auto& cut:doc.cuts)document::placement_reference_visit_detail::feature(cut.definition,support);
    for(auto& section:doc.sections)for(auto& ref:section.placement.references)support(ref);
    for(auto& sketch:doc.sketches)for(auto& ref:sketch.external_references) {
        if(ref.source_instance_path.empty()||(!ref.context_assembly_document_id.empty()&&
                ref.context_assembly_document_id!=doc.document_id))continue;
        const auto path=Path::decode(ref.source_instance_path);
        update(path,ref.source_document_id);update(path,ref.source_owner_id);
    }
    for(auto& measurement:doc.measurements)for(auto& ref:measurement.references)support(ref);
    for(auto& study:doc.tolerance_studies) {
        for(auto& ref:study.references)support(ref);
        for(auto& term:study.terms) {
            for(auto& ref:term.supports)support(ref);
            if(!term.path.empty())update(Path::decode(term.path),term.owner);
        }
    }
    for(auto& mechanism:doc.mechanisms) {
        if(mechanism.plane_reference)mate(*mechanism.plane_reference);
        for(auto& joint:mechanism.joints)if(joint.references) {
            mate(joint.references->first);mate(joint.references->second);
        }
        for(auto& coupling:mechanism.couplings)if(auto& pitch=coupling.pitch_transmission)
            for(auto* item:{&pitch->first,&pitch->second}) {
                const auto path=Path::decode(item->reference.instance_path);
                update(path,item->source_document_id);update(path,item->reference.owner_id);
            }
    }
}

fs::path unique_file(const Workspace& live,const fs::path& directory,const fs::path& source,
        const std::string& id,std::set<fs::path>& reserved) {
    auto base=source.stem();
    // Use the evaluated row's name if it is a plain portable filename.
    if(id.find(":family:")!=std::string::npos) {
        const auto* part=live.open_part(id);
        const auto& name=part?part->session.document().name:live.open_assembly(id)->session.document().name;
        if(!name.empty()&&name.size()<=120&&name.find_first_of("<>:\"/\\|?*\r\n")==std::string::npos&&
                name.back()!='.'&&name.back()!=' ')base=fs::u8path(name);
    }
    const auto skeleton=assembly::is_skeleton_file(source);
    if(skeleton) {
        auto stem=document::path_to_utf8(source.stem());
        stem.resize(stem.size()-std::string_view("_skeleton").size());
        base=fs::u8path(stem);
    }
    for(unsigned index=1;;++index) {
        auto filename=base;
        if(index>1)filename+="_"+std::to_string(index);
        if(skeleton)filename+="_skeleton";
        filename+=source.extension();
        const auto target=directory/filename;
        auto key=filename.native();
#ifdef _WIN32
        std::ranges::transform(key,key.begin(),[](auto c){return std::towlower(c);});
#endif
        if(!reserved.insert(key).second||fs::exists(fs::symlink_status(native_file_io_path(target)))||
                live.document_id_for_path(target))continue;
        return filename;
    }
}
}

std::optional<LocalCopyTarget> local_copy_target(const Workspace& live,const Path& selected,
        const fs::path& working_directory) {
    auto owner=live.displayed_document_id();
    const auto* state=live.open_assembly(owner);
    if(!state||selected.occurrence_ids.empty())return {};
    const auto base=state->path.empty()?working_directory:fs::absolute(state->path).parent_path();
    if(base.empty())return {};
    const auto directory=fs::absolute(base).lexically_normal();
    Path prefix;
    const auto* definition=&state->session.document();
    for(const auto& occurrence:selected.occurrence_ids) {
        if(!definition||live.part_read_only(owner)||!definition->family.parent_id.empty())return {};
        const auto* item=definition->find_occurrence(occurrence);
        if(!item||item->derived_copy||item->source_kind==Kind::Pattern||item->source_missing||
                item->source_document_id.empty()||item->source_path.empty())return {};
        prefix.occurrence_ids.push_back(occurrence);
        const auto file=(directory/item->source_path).lexically_normal();
        // Stop BEFORE looking inside an external owner, even if it is open
        // and editable in another window. Follow file symlinks for this test.
        std::error_code ec;
        const auto resolved=fs::weakly_canonical(file,ec);
        if(ec)return {};
        if(!same_file(resolved.parent_path(),directory))
            return LocalCopyTarget{prefix,owner,item->source_document_id,directory,file};
        if(item->source_kind!=Kind::Assembly)return {};
        owner=item->source_document_id;
        state=live.open_assembly(owner);
        if(state) {
            if(state->path.empty()||!same_file(fs::absolute(state->path).lexically_normal(),file))return {};
            definition=&state->session.document();
        } else {
            // A closed local parent can be present in the displayed tree.
            // Recheck its open session after explicit activation on click.
            if(live.part_write_error&&!live.part_write_error(file).empty())return {};
            try {definition=live.cached_assembly_source_document(file,owner);}
            catch(const fs::filesystem_error&){return {};}
        }
    }
    return {};
}

fs::path copy_and_relink_component(Workspace& live,const LocalCopyTarget& target,
        const fs::path& working_directory,const std::function<void(std::function<void()>)>& runner) {
    const auto top=live.displayed_document_id();
    const auto active=live.active_occurrence_path();
    const auto valid=[&] {
        return live.displayed_document_id()==top&&live.active_document_id()==target.owner&&
            live.active_occurrence_path()==active&&target.path.parent().value_or(Path{}).encoded()==active&&
            local_copy_target(live,target.path,working_directory)==target;
    };
    if(!valid())throw ComponentOperationError("inactive_owner","Activate the owning Assembly before changing a source file.");
    live.require_part_write(target.owner);
    // Snapshot generations of the open inputs, including the owning family
    // of an evaluated member. Opening/closing a source during the worker also
    // changes which document is authoritative.
    using Stamp=std::tuple<std::shared_ptr<const int>,std::uint64_t,fs::path>;
    const auto stamp=[](const Workspace& w,const std::string& id)->Stamp {
        if(const auto* part=w.open_part(id))return {part->runtime_identity,part->session.data_generation(),part->path};
        if(const auto* group=w.open_assembly(id))return {group->runtime_identity,group->session.data_generation(),group->path};
        return {};
    };
    std::map<std::string,Stamp> before;
    for(const auto& state:live.documents())std::visit([&](const auto& model) {
        if constexpr(requires{model.session;}) {
            const auto& id=model.session.document().document_id;
            before.emplace(id,stamp(live,id));
        }
    },state);
    Staging staging(target.directory);
    auto snapshot=live;
    auto next=snapshot.open_assembly(target.owner)->session.document();
    const auto owner_file=snapshot.open_assembly(target.owner)->path;
    detail::CatalogueFiles copies;
    fs::path result;
    const auto prepare=[&] {
        std::set<fs::path> names;
        copies=detail::stage_local_tree(std::move(snapshot),target.file,target.source_id,
            [&](const Workspace& sources,const fs::path& source,const std::string& id) {
                return staging.root/unique_file(sources,target.directory,source,id,names);
            });
        const auto& copied=copies.at(target.source_id);
        result=target.directory/copied.file.filename();
        std::set<std::string> roots;
        // Hydrate only this copy, once per source. Keep all other components,
        // placement rows, positions and Assembly-owned material in place.
        assembly::AssemblyDocument inputs=assembly::AssemblyDocument::create_default();
        std::vector<std::size_t> indices;
        for(std::size_t i=0;i<next.components.size();++i) {
            auto& item=next.components[i];
            if(item.source_document_id!=target.source_id||item.source_path.empty()||
                !same_file((target.directory/item.source_path).lexically_normal(),target.file))continue;
            roots.insert(item.occurrence_id);
            item.source_document_id=copied.id;item.source_path=result;
            if(item.derived_copy)continue;
            item.source_appearance_generation.reset();
            indices.push_back(i);
            inputs.components.push_back(item);
            inputs.components.back().source_path=copied.file;
        }
        if(indices.empty())throw std::invalid_argument("Invalid component source.");
        inputs.hydrate_sources(owner_file.empty()?target.directory/"owner.asmz":owner_file,{});
        for(std::size_t i=0;i<indices.size();++i) {
            auto& item=next.components[indices[i]];
            auto& loaded=inputs.components[i];
            if(loaded.source_missing)throw std::invalid_argument("Missing component source.");
            if(next.owns_component_result(item.occurrence_id)) {
                item.source_name=loaded.source_name;
                item.nested_snapshot=std::move(loaded.nested_snapshot);
            } else {
                item=std::move(loaded);
                item.source_path=result;
                for(auto& cut:next.cuts)
                    if(auto input=cut.input_component_bodies.find(item.occurrence_id);input!=cut.input_component_bodies.end())
                        input->second=item.calculated_source;
            }
        }
        rebind_references(next,roots,copies);
    };
    if(runner)runner(prepare);else prepare();
    const auto unchanged=[&](const std::string& id){return before[id]==stamp(live,id);};
    if(result.empty()||!valid()||!unchanged(target.owner)||!std::ranges::all_of(copies,[&](const auto& entry) {
        return unchanged(entry.first)&&unchanged(entry.first.substr(0,entry.first.find(":family:")));
    }))throw ComponentOperationError("document_changed","The owning Assembly changed while locating its source file.");

    std::vector<std::pair<fs::path,fs::path>> files;
    for(const auto& [id,model]:copies) {
        const auto file=target.directory/model.file.filename();
        live.require_part_write({},file);
        if(live.document_id_for_path(file)||fs::exists(fs::symlink_status(native_file_io_path(file))))
            throw std::invalid_argument("The destination is read-only or protected.");
        live.reserve_file(file);
        files.emplace_back(native_file_io_path(model.file),native_file_io_path(file));
    }
    // A hard link publishes a complete new file without overwriting a raced
    // destination. The private link disappears with the staging directory.
    std::size_t published=0;
    try {
        for(const auto& [from,to]:files) {
            std::error_code ec;
            fs::create_hard_link(from,to,ec);
            if(ec)fs::copy_file(from,to);
            ++published;
        }
        live.open_assembly(target.owner)->session.commit(std::move(next));
    } catch(...) {
        while(published){std::error_code ec;fs::remove(files[--published].second,ec);}
        throw;
    }
    return result;
}
}
