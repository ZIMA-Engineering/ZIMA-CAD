#include "component_regeneration.hpp"
#include <zima/workspace/component_inputs.hpp>
#include <zima/workspace/component_source_operations.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/document/precision.hpp>
#include <algorithm>
#include <ranges>

namespace zima::workspace {
namespace {
using namespace component_inputs;
using Program=document::RelationProgram;

bool drives_components(const Program& program) {
    return std::ranges::any_of(program.component_relations(),[](const auto& link){return !link.occurrence.empty();});
}

void collect(DraftInputs& pending,const assembly::AssemblyDocument& doc,const Program& program,bool competing=false) {
    std::map<std::string,document::RelationValue> drivers;
    const auto degrees=doc.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.;
    for(const auto& link:program.component_relations()) {
        if(link.occurrence.empty())continue;
        if(competing) {
            const auto* c=doc.find_occurrence(link.occurrence);
            if(!c||c->suppressed||!pending.requested({c->source_document_id,link.input}))continue;
        }
        if(drivers.empty())drivers=program.component_drivers(relation_inputs(doc,{}),
            static_cast<int>(document::precision_value(doc.document_precision,"decimal_places",3)),degrees);
        auto value=drivers.at(link.driver);
        std::get<double>(value.data)*=link.units==angle?degrees:document::length_unit_mm(doc.document_units.at("Length"));
        pending.add({doc,link.occurrence,link.input,{value},link.line});
    }
}

template<class Doc> void check_source(const Doc& doc) {
    if(!doc.family.parent_id.empty()||!document::parse_family_table(doc.family_table).instances.empty())
        throw document::RelationError(1,1,"Component inputs require an independent source document.",doc.name);
}
}

bool regenerate_component_inputs(Workspace& live,const kernel::OcctKernel& kernel,const std::string& root,
        const PartCalculationPolicy& policy,const std::function<void(Workspace&,const std::string&)>& calculate) {
    using namespace component_inputs;
    const Program top(live.open_assembly(root)->session.document().relations);
    if(!drives_components(top))return false;
    // Opening a source can relocate Workspace entries. Retain only stable IDs
    // and copied programs across reads. Failed work publishes no new tabs.
    auto staged=live;
    std::vector<std::string> queue{root};
    Dependencies graph;
    std::map<std::string,Program> programs{{root,top}};
    std::map<Port,Units> exposed;
    for(std::size_t n=0;n<queue.size();++n) {
        const auto id=queue[n];
        auto& edges=graph[id];
        const auto* part=staged.open_part(id);
        if(part) {
            check_source(part->session.document());
            if(drives_components(programs.at(id)))throw document::RelationError(1,1,"Select an original immediate component.",id);
        } else check_source(staged.open_assembly(id)->session.document());
        for(const auto& link:programs.at(id).component_relations()) {
            if(link.occurrence.empty()) {exposed[{id,link.input}]=link.units;continue;}
            const auto& doc=staged.open_assembly(id)->session.document();
            const auto* c=doc.find_occurrence(link.occurrence);
            if(!c||c->derived_copy||c->suppressed||c->source_missing||
               c->source_kind==assembly::ComponentSourceKind::Pattern||c->source_document_id.empty())
                throw document::RelationError(link.line,1,"Select an original immediate component.",link.occurrence);
            const auto child=c->source_document_id;
            edges.insert(child);
            if(programs.contains(child))continue;
            if(child.find(":family:")!=std::string::npos)
                throw document::RelationError(link.line,1,"Component inputs require an independent source document.",child);
            const auto opened=open_component_source(staged,id,assembly::InstancePath{{link.occurrence}});
            if(opened.document_id!=child)throw document::RelationError(link.line,1,"Select an original immediate component.",link.occurrence);
            staged.require_part_write(child,opened.path);
            const auto* source=staged.open_part(child);
            programs.try_emplace(child,source?source->session.document().relations:
                staged.open_assembly(child)->session.document().relations);
            queue.push_back(child);
        }
    }
    const auto order=check_order(graph);
    DraftInputs pending(std::move(exposed),{},{});
    std::map<std::string,assembly::AssemblySession> assemblies;
    std::map<std::string,document::DocumentSession> parts;
    // Forward only independent values, merging all parents before the first
    // solve of a shared target. Dependency geometry is calculated bottom up.
    for(const auto& id:order) {
        if(auto* part=staged.open_part(id)) {
            parts.emplace(id,part->session.workspace_copy());
            auto draft=pending.prepare(part->session.document(),false);
            if(draft.user_parameters!=part->session.document().user_parameters)
                part->session.commit_metadata(std::move(draft));
        } else {
            auto& session=staged.open_assembly(id)->session;
            assemblies.emplace(id,session);
            auto draft=pending.prepare(session.document(),false);
            collect(pending,draft,programs.at(id));
            apply_relation_dimensions(draft,assembly::physical_values(draft));
            session.commit(std::move(draft));
        }
    }
    // Other open owners of the same source must agree. Their own geometry
    // and history are never refreshed as a side effect of this command.
    for(const auto& state:staged.documents())if(const auto* owner=std::get_if<AssemblyState>(&state)) {
        const auto& doc=owner->session.document();
        if(!graph.contains(doc.document_id)&&doc.relations.find("drive")!=std::string::npos&&
           std::ranges::any_of(doc.components,[&](const auto& c){return graph.contains(c.source_document_id);}))
            collect(pending,doc,Program(doc.relations),true);
    }
    for(const auto& [id,original]:parts) {
        auto strict=policy;strict.reject_errors=true;
        static_cast<void>(regenerate_part(staged,kernel,id,strict));
        const auto& results=staged.open_part(id)->session.calculated_boundaries();
        if(!results.empty()&&!results.back().calculation_errors.empty())
            throw document::RelationError(1,1,"The component could not be regenerated.",original.document().name);
    }
    for(const auto& id:std::views::reverse(order))if(assemblies.contains(id)) {
        calculate(staged,id);
        auto& session=staged.open_assembly(id)->session;
        auto result=session.document();
        if(std::ranges::any_of(result.components,[](const auto& c){return !c.suppressed&&(!c.placement_valid||c.source_missing);}))
            throw document::RelationError(1,1,"The component could not be regenerated.",result.name);
        apply_relation_parameters(result,assembly::physical_values(result));
        session.commit(std::move(result));
    }
    // Collapse intermediate solves into one native history step per changed
    // document. Use the same identity/revision guards as source appearance.
    AssemblyState::SourceAppearanceHistory group;
    for(auto& [id,original]:parts) {
        auto* part=staged.open_part(id);
        if(part->session.revision()==original.revision())continue;
        const auto before=original.revision();
        auto result=part->session.document();
        auto boundaries=part->session.calculated_boundaries();
        part->session=std::move(original);
        part->session.commit(std::move(result),std::move(boundaries));
        part->source_geometry.reset();
        group.sources.push_back({id,part->runtime_identity,before,part->session.revision()});
    }
    for(const auto& id:std::views::reverse(order))if(assemblies.contains(id)) {
        auto* owner=staged.open_assembly(id);
        auto result=owner->session.document();
        owner->session=std::move(assemblies.at(id));
        auto& session=owner->session;
        const auto before=session.revision();
        if((id!=root||group.sources.empty())&&result.serialized()==session.document().serialized()&&
           result.occurrence_snapshot()==session.document().occurrence_snapshot()) {
            session.update_dependency_snapshots(std::move(result));
            continue;
        }
        session.commit(std::move(result));
        if(id!=root)group.sources.push_back({id,owner->runtime_identity,before,session.revision()});
        else if(!group.sources.empty()) {
            group.before=before;group.after=session.revision();
            owner->source_appearance_history.push_back(std::move(group));
        }
    }
    live=std::move(staged);
    return true;
}
}
