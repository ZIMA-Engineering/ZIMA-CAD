#include <zima/document/feature_rotation_axis.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/assembly_history_operations.hpp>
#include <zima/workspace/linked_sketch_profiles.hpp>
#include <zima/document/profile_targets.hpp>
#include <zima/document/feature_up_to.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include "projected_cuts.hpp"
#include <zima/workspace/component_source_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/imported_brep.hpp>
#include <zima/kernel/inertia.hpp>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace zima::workspace {
namespace {
[[noreturn]] void projection_error() {
    throw ProfileOperationError("invalid_cut_target",
        "Cannot update the source Parts. Check the target Bodies and their dependencies.");
}

// The Part stores one self-contained tool with all placements for this source.
// Identity comes from the authoring Assembly and cutter, never a file name.
kernel::FrozenStepComponent frozen_tool(const assembly::AssemblyCut& cut,
        const std::vector<const assembly::PartOccurrence*>& placements) {
    if(!cut.calculated_tool)projection_error();
    const auto shape=kernel::read_calculated_body_shape(cut.calculated_tool->get());
    TopoDS_Shape combined;
    std::set<std::array<double,6>> seen;
    for(const auto* occurrence:placements) {
        const auto& p=occurrence->placement;
        if(!seen.insert({p.x,p.y,p.z,p.rotation_x,p.rotation_y,p.rotation_z}).second)continue;
        const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
        gp_Trsf transform;
        transform.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
        const auto local=BRepBuilderAPI_Transform(shape,transform.Inverted(),true).Shape();
        if(combined.IsNull()){combined=local;continue;}
        BRepAlgoAPI_Fuse joined(combined,local);
        if(!joined.IsDone()||joined.HasErrors())projection_error();
        combined=joined.Shape();
    }
    if(combined.IsNull()||!BRepCheck_Analyzer(combined).IsValid())projection_error();
    std::map<std::string,TopoDS_Shape> bindings;
    for(auto type:{TopAbs_FACE,TopAbs_EDGE,TopAbs_VERTEX}){
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> members;TopExp::MapShapes(combined,type,members);
        for(int i=1;i<=members.Extent();++i)
            bindings.emplace("cut:"+std::to_string(int(type))+":"+std::to_string(i),members(i));
    }
    return kernel::freeze_imported_brep(combined,bindings);
}

}

void commit_projected_cuts(Workspace& live,const kernel::OcctKernel& kernel,assembly::AssemblyDocument next) try {
    const auto owner=next.document_id;
    const auto& prior=live.open_assembly(owner)->session.document();
    using Placements=std::vector<const assembly::PartOccurrence*>;
    std::map<std::string,std::map<std::string,Placements>> groups;
    std::map<std::string,std::string> paths;
    for(const auto* doc:{&prior,static_cast<const assembly::AssemblyDocument*>(&next)})
        for(const auto& cut:doc->cuts)if(cut.project_to_parts)
            for(const auto& key:cut.target_occurrence_ids)if(const auto* item=doc->find_occurrence(key)){
                paths.emplace(item->source_document_id,key);
                auto& occurrences=groups[item->source_document_id][cut.definition.id];
                if(doc==&next&&!cut.definition.suppressed&&!item->suppressed)occurrences.push_back(item);
            }
    if(paths.empty()){
        live.open_assembly(owner)->session.commit(std::move(next));
        return;
    }
    // Stage edits, including source opening, so a failed second source leaves
    // both the first source and the visible Assembly at their previous state.
    Workspace staged=live;
    AssemblyState::SourceAppearanceHistory transaction;
    transaction.before=staged.open_assembly(owner)->session.revision();
    for(const auto& [source,path]:paths) {
        if(!staged.open_part(source))
            static_cast<void>(open_component_source(staged,owner,assembly::InstancePath{}.child(path)));
        auto* state=staged.open_part(source);
        if(!state||staged.part_read_only(source))projection_error();
        auto part=state->session.document();
        if(!part.family.parent_id.empty()||part.body_history.bodies().size()!=1)projection_error();
        const auto before=state->session.revision();
        bool changed=false;
        for(const auto& [id,placements]:groups.at(source)){
            auto row=std::ranges::find_if(part.history,[&](const auto& op){
                return op.imported_step.cut_assembly_id==owner&&op.imported_step.cut_feature_id==id;
            });
            if(placements.empty()) {
                if(row==part.history.end()||row->suppressed)continue;
                row->suppressed=true;
            }else{
                const auto& cut=*next.find_cut(id);
                auto frozen=frozen_tool(cut,placements);
                if(row!=part.history.end()&&!row->suppressed&&row->imported_step.frozen_brep&&
                    *row->imported_step.frozen_brep==*frozen.brep)continue;
                if(row==part.history.end()){
                    const auto active=part.body_history.active_body_id();
                    part.body_history.activate(part.body_history.bodies().front().scope.id);
                    auto feature=document::PartDocument::create_imported_step_container(
                        owner+".asmz",id,cut.definition.name.empty()?"CUT-"+id.substr(id.size()>6?id.size()-6:0):cut.definition.name);
                    feature.combine_mode=document::CombineMode::Subtract;
                    feature.imported_step.cut_assembly_id=owner;
                    feature.imported_step.cut_feature_id=id;
                    part.history.push_back(std::move(feature));
                    part.insert_history_entry(document::PartHistoryKind::Feature,part.history.back().id);
                    part.body_history.activate(active);
                    row=std::prev(part.history.end());
                }
                row->suppressed=false;
                row->imported_step.frozen_brep=std::move(frozen.brep);
                row->imported_step.topology=std::move(frozen.topology);
            }
            changed=true;
        }
        if(!changed)continue;
        PartCalculationPolicy policy;policy.reject_errors=true;
        auto calculated=calculate_part_with_resolved_references(kernel,part,&state->session.calculated_boundaries(),policy);
        commit_part_document(staged,source,std::move(part),std::move(calculated));
        state=staged.open_part(source);
        transaction.sources.push_back({source,state->runtime_identity,before,state->session.revision()});
    }
    if(!transaction.sources.empty()){
        const auto refreshed=staged.prepare_assembly_calculation(owner);
        for(auto& c:next.components)if(!c.derived_copy){
            const auto* fresh=refreshed.find_occurrence(c.occurrence_id);
            if(!fresh||fresh->source_missing)projection_error();
            c.calculated_source=fresh->calculated_source;
        }
        calculate_resolved_assembly_cuts(kernel,next,false,&staged);
    }
    auto& target=*staged.open_assembly(owner);
    target.session.commit(std::move(next));
    transaction.after=target.session.revision();
    if(!transaction.sources.empty())target.source_appearance_history.push_back(std::move(transaction));
    live=std::move(staged);
} catch(...){projection_error();}

document::HistoryContainer profile_from_sketch(const assembly::AssemblyDocument& doc,
    const std::string& sketch_id, document::FeatureKind kind) {
    if (kind != document::FeatureKind::Extrusion && kind != document::FeatureKind::Revolution && kind != document::FeatureKind::Feature)
        throw ProfileOperationError("wrong_feature", "The requested profile type does not match the container.");
    const auto sketch = std::ranges::find(doc.sketches, sketch_id, &sketcher::Sketch::id);
    if (sketch == doc.sketches.end())
        throw ProfileOperationError("sketch_not_found", "The requested Sketch does not exist.");
    const auto* owner = doc.find_sketch_container(sketch->owner_container_id);
    if (!owner) throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
    auto value = kind == document::FeatureKind::Feature?document::PartDocument::create_feature_container(sketch_id):kind == document::FeatureKind::Extrusion
        ? document::PartDocument::create_extrusion_container(sketch_id)
        : document::PartDocument::create_revolution_container(sketch_id);
    value.id = owner->id; value.feature_parent_id = owner->id;
    value.container_origin = owner->container_origin; value.placement = owner->placement;
    value.suppressed = owner->suppressed;
    value.combine_mode = document::CombineMode::Subtract;
    if (value.placement.value_locks.erase("profile_offset")) value.value_locks.insert("profile_offset");
    if(kind==document::FeatureKind::Feature)value.feature.profile_plane_offset=sketch->plane_offset;
    else if (kind == document::FeatureKind::Extrusion) value.extrusion.profile_plane_offset = sketch->plane_offset;
    else value.revolution.profile_plane_offset = sketch->plane_offset;
    return value;
}
void commit_assembly_profile(Workspace& live, const kernel::OcctKernel& kernel,
    const std::string& id, document::HistoryContainer value,
    std::vector<std::string> targets, ProfileEditMode mode,
    const std::optional<sketcher::Sketch>& owned_sketch,std::optional<bool> project_to_parts) {
    const bool profiling=std::getenv("ZIMA_CPP_PROFILE_COMMAND")!=nullptr;
    auto phase_start=profiling?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
    const auto phase=[&](const char* name) {
        if(!profiling)return;
        const auto now=std::chrono::steady_clock::now();
        std::fprintf(stderr,"Assembly profile commit %s: %.3f ms\n",name,
            std::chrono::duration<double,std::milli>(now-phase_start).count());
        phase_start=now;
    };
    auto* state = live.open_assembly(id);
    if (!state) throw ProfileOperationError("unsupported_document", "Cut operations require an open Assembly.");
    if (value.feature_kind!=document::FeatureKind::Extrusion && value.feature_kind!=document::FeatureKind::Revolution && value.feature_kind!=document::FeatureKind::Feature)
        throw ProfileOperationError("wrong_feature", "The requested profile type does not match the container.");
    validate_profile_definition(value);
    if(value.feature_kind==document::FeatureKind::Extrusion&&value.extrusion.sheet_cut)
        throw ProfileOperationError("unsupported_document", "Sheet Cut belongs to a Part. Activate its source Part before cutting sheet material.");
    if (!assembly::is_reference_curve_feature(value) && value.combine_mode != document::CombineMode::Subtract)
        throw ProfileOperationError("invalid_arguments", "An Assembly profile must subtract material.");
    const auto& before = state->session.document();
    const auto* existing = before.find_cut(value.id);
    const auto material_profile=[](const auto& definition) {
        if(assembly::is_reference_curve_feature(definition))return false;
        return definition.feature_kind!=document::FeatureKind::Feature||
            definition.feature.type>=document::FeatureType::Modeling;
    };
    const auto linear_cut=[](const auto& definition) {
        if(definition.feature_kind==document::FeatureKind::Extrusion)return true;
        if(definition.feature_kind!=document::FeatureKind::Feature||
           definition.feature.type!=document::FeatureType::Modeling)return false;
        using Op=document::FeatureSideOperation;
        bool extrudes=false;
        for(int i=0;i<(definition.feature.symmetric?1:2);++i) {
            const auto operation=definition.feature.effective_side(i).operation;
            if(operation!=Op::None&&operation!=Op::Extrusion)return false;
            extrudes|=operation==Op::Extrusion;
        }
        return extrudes;
    };
    // Preserve legacy material definitions. Newly authored cuts are linear,
    // including both sides, and cannot replace a reference-only feature.
    const bool legacy=mode==ProfileEditMode::Replace&&existing&&material_profile(existing->definition)&&
        !linear_cut(existing->definition);
    if(material_profile(value)&&!legacy&&(!linear_cut(value)||(existing&&!linear_cut(existing->definition))))
        throw ProfileOperationError("unsupported_document", "Create Extrusion and Revolution in a Part. Assemblies support reference geometry.");
    if (mode == ProfileEditMode::Create) {
        if (existing || before.find_sketch_container(value.id) || value.id.empty() || value.feature_id.empty())
            throw ProfileOperationError("identity_changed", "A new container must have a new nonempty identity.");
    } else if (mode == ProfileEditMode::TransformSketch) {
        const auto* owner = before.find_sketch_container(value.id);
        if (!owner || existing)
            throw ProfileOperationError("container_not_found", "The requested container does not exist.");
        if (value.feature_parent_id != value.id || value.container_origin != owner->container_origin ||
            value.feature_id.empty() || value.feature_id == owner->feature_id)
            throw ProfileOperationError("identity_changed", "Editing must preserve the container identity.");
    } else {
        if (mode != ProfileEditMode::Replace || !existing)
            throw ProfileOperationError("container_not_found", "The requested container does not exist.");
        if (existing->definition.feature_kind != value.feature_kind)
            throw ProfileOperationError("wrong_feature", "The requested profile type does not match the container.");
        if (existing->definition.feature_id != value.feature_id ||
            existing->definition.container_origin != value.container_origin || value.feature_parent_id != value.id)
            throw ProfileOperationError("identity_changed", "Editing must preserve the container identity.");
    }
    if(assembly::is_reference_curve_feature(value)&&!targets.empty())
        throw ProfileOperationError("invalid_arguments", "Reference curves cannot modify component bodies.");
    std::set<std::string> seen;
    for (const auto& target : targets) {
        const auto* occurrence = before.find_occurrence(target);
        const auto weld=std::ranges::find(before.welds,target,&assembly::Weld::id);
        if(weld!=before.welds.end()&&!weld->definition.is_seam()&&!weld->interface_only) {
            if(!seen.insert(target).second)
                throw ProfileOperationError("duplicate_target", "A cut target cannot be assigned twice.");
            continue;
        }
        if (!occurrence || occurrence->source_kind != assembly::ComponentSourceKind::Part || occurrence->derived_copy)
            throw ProfileOperationError("invalid_cut_target", "A cut target must be an immediate editable Part occurrence.");
        if (!seen.insert(target).second)
            throw ProfileOperationError("duplicate_target", "A cut target cannot be assigned twice.");
    }
    const bool extrusion = value.feature_kind == document::FeatureKind::Extrusion;
    const bool feature=value.feature_kind==document::FeatureKind::Feature;
    if(feature&&existing)for(std::size_t side=0;side<2;++side) {
        auto& current=value.feature.sides[side];const auto& old=existing->definition.feature.sides[side];
        if(current.targets.size()<2)continue;
        const auto primary=old.targets.size()==1?std::optional<kernel::FaceReference>{old.targets.front().reference}:old.up_to.primary_cap_source;
        if(primary) {
            if(current.up_to.primary_cap_source&&current.up_to.primary_cap_source!=primary)
                throw ProfileOperationError("identity_changed","Editing must preserve the container identity.");
            current.up_to.primary_cap_source=primary;
        }
    }
    const auto sketch_id = feature?value.feature.sketch_id:extrusion ? value.extrusion.sketch_id : value.revolution.sketch_id;
    auto sketches = before.sketches;
    if (owned_sketch) {
        if (owned_sketch->id != sketch_id)
            throw ProfileOperationError("identity_changed", "The profile Sketch identity does not match its feature.");
        const auto found = std::ranges::find(sketches, sketch_id, &sketcher::Sketch::id);
        if (found != sketches.end()) {
            if (!found->owner_container_id.empty() && found->owner_container_id != value.id)
                throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
            *found = *owned_sketch;
        } else sketches.push_back(*owned_sketch);
    }
    const auto profile = std::ranges::find(sketches, sketch_id, &sketcher::Sketch::id);
    if (profile == sketches.end()) throw ProfileOperationError("sketch_not_found", "Internal profile Sketch no longer exists");
    if (!profile->owner_container_id.empty() && profile->owner_container_id != value.id)
        throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
    if (mode == ProfileEditMode::TransformSketch && profile->owner_container_id != value.id)
        throw ProfileOperationError("profile_owned", "The Sketch already belongs to another container.");
    profile->validate();
    const auto source=feature?value.feature.profile_source:
        extrusion?value.extrusion.profile_source:value.revolution.profile_source;
    if(feature) {
        if(document::feature_requires_sketch_rotation_axis(value.feature)) {
            const bool newly_selected=!existing ||
                existing->definition.feature_kind!=document::FeatureKind::Feature ||
                !document::feature_requires_sketch_rotation_axis(existing->definition.feature) ||
                (existing->definition.feature.effective_side(0).operation!=document::FeatureSideOperation::Revolution &&
                 existing->definition.feature.effective_side(1).operation!=document::FeatureSideOperation::Revolution) ||
                existing->definition.feature.axis_segment_id!=value.feature.axis_segment_id;
            value.feature.axis_segment_id=prepare_revolution_axis(*profile,
                value.feature.axis_segment_id,
                source==document::ProfileSource::Internal&&newly_selected);
        }
    } else if (!extrusion) {
        const bool newly_selected=!existing ||
            existing->definition.feature_kind!=document::FeatureKind::Revolution ||
            existing->definition.revolution.axis_segment_id!=value.revolution.axis_segment_id;
        value.revolution.axis_segment_id=prepare_revolution_axis(*profile,
            value.revolution.axis_segment_id,
            source==document::ProfileSource::Internal&&newly_selected);
    }
    profile->owner_container_id = value.id;
    profile->plane_offset = feature?value.feature.profile_plane_offset:extrusion ? value.extrusion.profile_plane_offset : value.revolution.profile_plane_offset;
    normalize_owned_profile_front_references(value);
    const bool project=project_to_parts.value_or(existing&&existing->project_to_parts);
    if(project&&!linear_cut(value))throw ProfileOperationError("invalid_arguments","An Assembly profile must subtract material.");
    if(mode==ProfileEditMode::Replace && existing && existing->project_to_parts==project && existing->definition==value &&
            existing->target_occurrence_ids==targets) {
        const auto original=std::ranges::find(before.sketches,sketch_id,&sketcher::Sketch::id);
        if(original!=before.sketches.end()&&original->serialized()==profile->serialized())return;
    }

    // Resolve dependencies into a private document. A rejected cutter must not
    // publish an intermediate refresh or alter the source Part or its history.
    const auto datum=[](const auto& definition) {
        return definition.feature_kind==document::FeatureKind::Feature &&
            (definition.feature.type==document::FeatureType::Point ||
             definition.feature.type==document::FeatureType::Axis ||
             definition.feature.type==document::FeatureType::Plane ||
             definition.feature.type==document::FeatureType::Sketch);
    };
    const bool reference_only=datum(value)&&std::ranges::all_of(before.cuts,
        [&](const auto& cut){return datum(cut.definition);});
    phase("definition preparation");
    auto next = [&] {
        if(!reference_only)return live.prepare_assembly_calculation(id);
        // A reference-only edit consumes current calculated source geometry.
        // Re-solving every nested Assembly (including its material operations)
        // belongs to explicit Regenerate, not to creating a datum or Sketch here. Keep
        // the refresh private so a rejected definition changes no live state.
        return live.prepare_assembly_reference_input(id);
    }();
    phase("source preparation");
    next.sketches = std::move(sketches);
    if(feature) {
        std::optional<kernel::ViewerReferenceGeometry> geometry;
        for(std::size_t index=0;index<(value.feature.symmetric?1u:2u);++index) {
            auto& side=value.feature.sides[index];const auto effective=value.feature.effective_side(index);
            const bool up_to=(effective.operation==document::FeatureSideOperation::Extrusion&&effective.extrusion_extent==document::EndCondition::UpTo) ||
                (effective.operation==document::FeatureSideOperation::Revolution&&effective.rotation_extent==document::FeatureRotationExtent::UpTo);
            if(!up_to ||
                (value.feature.type==document::FeatureType::Axis&&!side.axis_enabled))continue;
            if(side.targets.empty())throw ProfileOperationError("missing_reference","Select at least one Feature end reference.");
            if(value.feature.type==document::FeatureType::Axis&&side.targets.size()!=1)
                throw ProfileOperationError("missing_reference","Select exactly one extrusion end reference.");
            if(!geometry) {
                geometry=next.build_drawing_scene().original_references;
                append_reference_geometry(*geometry,next.origin_viewer_mesh().original_references);
                append_reference_geometry(*geometry,next.construction_viewer_mesh().original_references);
            }
            for(std::size_t row=0;row<side.targets.size();++row) {
                auto& target=side.targets[row];
                const auto resolved=document::resolve_profile_target(target,*geometry);
                if(!resolved) {
                    if(document::feature_uses_extended_up_to(value.feature))
                        throw kernel::OrderedUpToError(kernel::OrderedUpToFailure::InvalidInput,row,row);
                    throw ProfileOperationError("missing_reference","The original extrusion target is unavailable.");
                }
                target=*resolved;
            }
        }
    }
    if (extrusion) {
        auto geometry = next.build_scene().original_references;
        append_reference_geometry(geometry, next.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry, next.construction_viewer_mesh().original_references);
        const auto prepare = [&](document::EndCondition condition, auto& references) {
            if (condition != document::EndCondition::UpTo) return;
            if (references.size() != 1 || references.front().kind == document::EndTargetKind::Point)
                throw ProfileOperationError("missing_reference", "Select exactly one extrusion end reference.");
            const auto resolved = document::resolve_profile_target(references.front(), geometry);
            if (!resolved) throw ProfileOperationError("missing_reference", "The original extrusion target is unavailable.");
            references.front() = *resolved;
        };
        prepare(value.extrusion.end_condition_forward, value.extrusion.end_targets_forward);
        if (value.extrusion.extent_mode == document::ProfileExtentMode::TwoSides)
            prepare(value.extrusion.end_condition_reverse, value.extrusion.end_targets_reverse);
    }
    if (mode == ProfileEditMode::TransformSketch) {
        std::erase_if(next.sketch_containers, [&](const auto& container) { return container.id == value.id; });
        for(auto& entry:next.history_order)if(entry.id==value.id)entry.kind=assembly::AssemblyDocument::HistoryKind::Cut;
    } else if(!existing)next.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Cut,value.id);
    const auto edited_id=value.id;
    assembly::AssemblyCut cut{std::move(value), std::move(targets)};
    cut.project_to_parts=project;
    if (existing) *next.find_cut(cut.definition.id) = std::move(cut);
    else next.cuts.push_back(std::move(cut));
    next.synchronize_history();
    refresh_linked_sketch_profiles(live,next,edited_id);
    validate_assembly_history_order(next);
    next.validate_sketch_containers();
    phase("history validation");
    calculate_resolved_assembly_cuts(kernel, next,false,&live);
    phase("calculation");
    const auto affects_weld=[&](const assembly::AssemblyCut& operation){
        return std::ranges::any_of(operation.target_occurrence_ids,[&](const auto& key){
            return std::ranges::find(next.welds,key,&assembly::Weld::id)!=next.welds.end();
        });
    };
    if(affects_weld(*next.find_cut(edited_id))||(existing&&affects_weld(*existing)))
        regenerate_welds(next);
    if(project||(existing&&existing->project_to_parts)){
        commit_projected_cuts(live,kernel,std::move(next));
    }else state->session.commit(std::move(next));
    phase("transaction");
}
} // namespace zima::workspace
