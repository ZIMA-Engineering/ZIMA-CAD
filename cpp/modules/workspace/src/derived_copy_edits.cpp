#include <zima/assembly/frame_copy_sources.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/assembly_history_operations.hpp>
#include <zima/workspace/feature_reference_input.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/document/metadata.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cctype>
#include <set>
#include <unordered_set>
#include <unordered_map>
namespace zima::workspace {
namespace {
std::uint64_t revision(const Workspace& live,const std::string& id) {
    if(const auto* part=live.open_part(id))return part->session.revision();
    if(const auto* assembly=live.open_assembly(id))return assembly->session.revision();
    throw DerivedCopyError("unsupported_document","Derived copies require an open Part or Assembly.");
}
kernel::ViewerReferenceGeometry references(const Workspace& live,const std::string& id,const CopySources& sources,
        const kernel::ViewerReferenceGeometry* prepared_assembly_references=nullptr) {
    kernel::ViewerReferenceGeometry geometry;
    std::unordered_set<std::string> available_owners(sources.context_bodies.begin(),sources.context_bodies.end());
    for(const auto& item:sources.items)available_owners.insert(item.id);
    const auto available=[&](const std::string& owner){return available_owners.contains(owner);};
    const auto* part=live.open_part(id);
    if(part) {
        const auto& document=part->session.document();
        if(!part->session.calculated_boundaries().empty())geometry=part->session.calculated_boundaries().back().mesh.original_references;
        append_reference_geometry(geometry,document.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry,document.body_origin_reference_geometry());
        append_reference_geometry(geometry,document.construction_viewer_mesh().original_references);
        append_reference_geometry(geometry,document.history_origin_reference_geometry_before({}));
        append_reference_geometry(geometry,document.sketch_placement_reference_geometry({}));
    }else {
        const auto& document=live.open_assembly(id)->session.document();
        if(!prepared_assembly_references)geometry=document.build_scene().original_references;
        append_reference_geometry(geometry,document.origin_viewer_mesh().original_references);
        append_reference_geometry(geometry,document.construction_viewer_mesh().original_references);
        append_reference_geometry(geometry,document.feature_document().sketch_placement_reference_geometry({}));
        if(prepared_assembly_references) {
            // Reserve the complete packet once. Appending a handful of Origin
            // references to a copied large scene otherwise relocates its full
            // reference arrays repeatedly. Preserve the existing packet order.
            auto supplements=std::move(geometry);
            geometry={};
            const auto& prepared=*prepared_assembly_references;
            geometry.vertices.reserve(prepared.vertices.size()+supplements.vertices.size());
            geometry.triangles.reserve(prepared.triangles.size()+supplements.triangles.size());
            geometry.triangle_references.reserve(prepared.triangle_references.size()+supplements.triangle_references.size());
            geometry.edges.reserve(prepared.edges.size()+supplements.edges.size());
            geometry.points.reserve(prepared.points.size()+supplements.points.size());
            geometry.axes.reserve(prepared.axes.size()+supplements.axes.size());
            // The general append helper takes its source by value. Assign the
            // prefix directly into the reserved vectors to copy it only once.
            geometry.vertices=prepared.vertices;
            geometry.triangles=prepared.triangles;
            geometry.triangle_references=prepared.triangle_references;
            geometry.edges=prepared.edges;
            geometry.points=prepared.points;
            geometry.axes=prepared.axes;
            append_reference_geometry(geometry,std::move(supplements));
        }
    }
    std::unordered_map<std::string,bool> unavailable_occurrences;
    const auto unavailable=[&](const auto& reference) {
        if(part) {
            const auto* owner=part->session.document().body_owner_for_object(reference.owner_id);
            return owner&&!available(owner->scope.id)&&std::ranges::none_of(sources.items,[&](const auto& source) {
                return part->session.document().body_owner_for_object(source.id)==owner;
            });
        }
        const auto found=unavailable_occurrences.find(reference.instance_path);
        if(found!=unavailable_occurrences.end())return found->second;
        const auto path=assembly::InstancePath::decode(reference.instance_path);
        const bool missing=!path.occurrence_ids.empty()&&!available(path.occurrence_ids.front());
        unavailable_occurrences.emplace(reference.instance_path,missing);
        return missing;
    };
    for(auto& ref:geometry.triangle_references)if(unavailable(ref))ref={};
    std::erase_if(geometry.edges,[&](const auto& edge){return unavailable(edge.reference);});
    std::erase_if(geometry.points,[&](const auto& point){return unavailable(point.reference);});
    std::erase_if(geometry.axes,[&](const auto& axis){return unavailable(axis.reference);});
    if(part&&!sources.body_id.empty())
        geometry=part->session.document().construction_reference_geometry_for(sources.body_id,std::move(geometry));
    return geometry;
}
void validate(const DerivedCopyEdit& edit,const DerivedCopyDefinition& value) {
    if(value.id!=edit.initial.id||value.parameters.pattern.has_value()!=edit.initial.parameters.pattern.has_value())
        throw DerivedCopyError("identity_changed","Editing must preserve the copy identity and operation type.");
    document::validate_native_metadata_text(value.name);
    if(value.name.empty()||std::ranges::all_of(value.name,[](unsigned char c){return std::isspace(c)!=0;}))
        throw DerivedCopyError("invalid_arguments","Specify a nonempty object name.");
    if(value.parameters.source_ids.empty()||
            std::set<std::string>(value.parameters.source_ids.begin(),
                value.parameters.source_ids.end()).size()!=
                value.parameters.source_ids.size()||
            std::ranges::any_of(value.parameters.source_ids,
                [&](const auto& id) {
                    return std::ranges::none_of(edit.sources.items,
                        [&](const auto& source){return source.id==id;});
                }))
        throw DerivedCopyError("invalid_source","Select an available source before this copy in its owning document.");
    const auto& placement=value.placement;
    for(double number:{placement.x,placement.y,placement.z,placement.rotation_x,placement.rotation_y,placement.rotation_z,
        placement.absolute_rotation_x,placement.absolute_rotation_y,placement.absolute_rotation_z,
        placement.rotation_offset_x,placement.rotation_offset_y,placement.rotation_offset_z})
        if(!std::isfinite(number))throw DerivedCopyError("invalid_arguments","Placement value must be finite.");
    for(const auto& ref:placement.references)if(!std::isfinite(ref.offset))throw DerivedCopyError("invalid_arguments","Placement value must be finite.");
    if(!std::isfinite(value.parameters.reference.offset))throw DerivedCopyError("invalid_arguments","Placement value must be finite.");
    if(!value.parameters.pattern)return;
    const auto& pattern=*value.parameters.pattern;
    if(pattern.path&&(!std::isfinite(pattern.path->start)||pattern.path->start<0||
            !std::isfinite(pattern.path->spacing)||pattern.path->spacing<=0||
            (value.parameters.path_plane&&!std::isfinite(value.parameters.path_plane->offset))))
        throw DerivedCopyError("invalid_arguments","Invalid Pattern path distribution.");
    try{kernel::validate_pattern_increments(pattern);}
    catch(const std::invalid_argument& e){throw DerivedCopyError("invalid_arguments",e.what());}
    if(pattern.count<2||pattern.count>1000||!std::isfinite(pattern.angle_degrees)||std::abs(pattern.angle_degrees)>360.)
        throw DerivedCopyError("invalid_arguments","Pattern count or angle is outside the supported range.");
    for(const auto& direction:pattern.linear) {
        if(direction.local_axis< -1||direction.local_axis>2||direction.count<2||direction.count>1000||direction.reverse_count<1||direction.reverse_count>999||
            !std::isfinite(direction.spacing)||direction.spacing<.001||direction.spacing>1e6)
            throw DerivedCopyError("invalid_arguments","Pattern direction parameters are outside the supported range.");
        if(direction.distribution!=kernel::PatternDistribution::Forward&&direction.distribution!=kernel::PatternDistribution::Reverse&&
            direction.distribution!=kernel::PatternDistribution::Both&&direction.distribution!=kernel::PatternDistribution::Symmetric)
            throw DerivedCopyError("invalid_arguments","Unknown Pattern distribution.");
    }
    if(!edit.creating) {
        const auto& before=*edit.initial.parameters.pattern;
        const auto locked=[&](const std::string& key,double old_value,double new_value) {
            if(edit.initial.parameters.value_locks.contains(key)&&value.parameters.value_locks.contains(key)&&old_value!=new_value)
                throw DerivedCopyError("value_locked","Unlock the dimension before changing it.");
        };
        if(!before.path&&!pattern.path)locked("pattern:angle",before.full_circle?360.0/before.count:before.angle_degrees,
            pattern.full_circle?360.0/pattern.count:pattern.angle_degrees);
        locked("pattern:angle",before.angle_degrees,pattern.angle_degrees);
        locked("pattern:axial_step",before.axial_step,pattern.axial_step);
        for(std::size_t i=0;i<pattern.linear.size();++i)
            locked("pattern:twist:"+std::to_string(i),before.linear[i].twist_degrees,pattern.linear[i].twist_degrees);
        if(before.path&&pattern.path) {
            locked("pattern:path:start",before.path->start,pattern.path->start);
            locked("pattern:path:spacing",before.path->spacing,pattern.path->spacing);
        }
        for(std::size_t i=0;i<pattern.linear.size();++i)locked("pattern:spacing:"+std::to_string(i),before.linear[i].spacing,pattern.linear[i].spacing);
    }
}
}
std::string next_derived_copy_name(const Workspace& live,const std::string& id,
        const std::string& prefix,const std::string& excluded_id) {
    if(const auto* part=live.open_part(id))
        return part->session.document().next_numbered_name(prefix,excluded_id);
    const auto* assembly=live.open_assembly(id);
    if(!assembly)throw DerivedCopyError("unsupported_document","Derived copies require an open Part or Assembly.");
    const auto& document=assembly->session.document();
    const auto has_number=[&](const std::string& name,std::size_t number) {
        if(!name.starts_with(prefix)||name.size()<=prefix.size()+1||name[prefix.size()]!=' ')return false;
        const auto suffix=std::string_view(name).substr(prefix.size()+1);std::size_t parsed{};
        const auto [end,error]=std::from_chars(suffix.data(),suffix.data()+suffix.size(),parsed);
        return error==std::errc{}&&end==suffix.data()+suffix.size()&&parsed==number;
    };
    const auto used=[&](const std::string& candidate,std::size_t number) {
        return std::ranges::any_of(document.components,[&](const auto& item) {
                   return item.occurrence_id!=excluded_id&&(item.name==candidate||has_number(item.name,number));
               })||
            std::ranges::any_of(document.sketch_containers,[&](const auto& item) {
                return item.id!=excluded_id&&(item.name==candidate||has_number(item.name,number));
            })||
            std::ranges::any_of(document.cuts,[&](const auto& item) {
                return item.definition.id!=excluded_id&&(item.definition.name==candidate||has_number(item.definition.name,number));
            })||
            std::ranges::any_of(document.constructions,[&](const auto& item) {
                return item.id!=excluded_id&&(item.name==candidate||has_number(item.name,number));
            });
    };
    for(std::size_t number=1;;++number) {
        auto suffix=std::to_string(number);
        if(suffix.size()<2)suffix.insert(0,2-suffix.size(),'0');
        const auto candidate=prefix+" "+suffix;
        if(!used(candidate,number))return candidate;
    }
}
DerivedCopyEdit prepare_derived_copy_edit(Workspace& live,const std::string& id,const std::string& object,bool pattern,
        const std::function<const kernel::ViewerReferenceGeometry*()>& prepared_assembly_references) {
    // CLI has no scene refresh. Use the same current-source sharing that GUI
    // already performs before opening Properties; never regenerate a source.
    // This keeps Undo from restoring an obsolete source packet with the copy.
    if(live.open_assembly(id))live.refresh_source_geometry();
    DerivedCopyEdit edit;edit.document_id=id;edit.revision=revision(live,id);edit.creating=object.empty();
    edit.sources=derived_copy_sources(live,id,object);
    if(edit.creating) {
        edit.initial.id=kernel::make_stable_id();edit.initial.name=pattern?"Pole":"Zrcadlo";
        if(pattern) {
            edit.initial.parameters.pattern=kernel::PatternRequest{};
            edit.initial.parameters.reference={{},edit.initial.id+":origin","origin:axis:z"};
        } else edit.initial.parameters.reference={{},edit.initial.id+":origin","origin:plane:xy"};
    }else edit.initial=derived_copy_definition(live,id,object);
    // Both creation and editing filter the complete source packet against the
    // same preceding-occurrence set above. A validated current publication is
    // therefore also an exact input for an existing Mirror/Pattern editor.
    const auto* prepared=live.open_assembly(id)&&prepared_assembly_references
        ?prepared_assembly_references():nullptr;
    edit.references=references(live,id,edit.sources,prepared);return edit;
}
bool commit_derived_copy(Workspace& live,const kernel::OcctKernel& kernel,const DerivedCopyEdit& edit,DerivedCopyDefinition value) {
    return commit_derived_copy(live,kernel,edit,std::move(value),edit.references);
}
bool commit_derived_copy(Workspace& live,const kernel::OcctKernel& kernel,const DerivedCopyEdit& edit,
        DerivedCopyDefinition value,const kernel::ViewerReferenceGeometry& input_references) {
    if(revision(live,edit.document_id)!=edit.revision)
        throw DerivedCopyError("document_changed","The document changed while copy properties were open.");
    if(const auto* part=live.open_part(edit.document_id)) {
        value.parameters.subtract_source=!value.parameters.source_ids.empty()&&
            std::ranges::all_of(value.parameters.source_ids,
                [&](const auto& id) {
                    const auto* source=part->session.document().find_container(id);
                    return source&&source->combine_mode==
                        document::CombineMode::Subtract;
                });
    }
    validate(edit,value);
    const bool interactive_path=value.parameters.pattern&&value.parameters.pattern->path&&ModelingConfirmationAttempt::current();
    std::string preparation_error;
    try {
        if(!document::resolve_placement(value.placement,input_references))
            throw DerivedCopyError("missing_reference","Chybí reference umístění kontejneru.");
        document::PartDocument::resolve_copy_reference(value.parameters,value.id,value.placement,input_references);
    }catch(const std::exception& error) {
        if(!interactive_path||dynamic_cast<const std::bad_alloc*>(&error))throw;
        value.parameters.reference_valid=false;preparation_error=error.what();
    }
    if(!edit.creating&&value==edit.initial)return false;
    if(auto* part=live.open_part(edit.document_id)) {
        auto next=part->session.document();auto graph=next.body_history;document::BodyHistory body;
        if(!preparation_error.empty())next.reference_errors[value.id]=preparation_error;
        if(!edit.sources.body_id.empty()) {
            auto feature=edit.creating?document::HistoryContainer{}:*next.find_container(value.id);
            feature.id=value.id;feature.feature_id=value.id+":entity";feature.feature_parent_id=value.id;
            feature.container_origin=document::create_container_origin(value.id);
            feature.feature_kind=document::FeatureKind::DerivedCopy;feature.name=value.name;
            feature.placement=value.placement;feature.derived_copy=value.parameters;feature.suppressed=!value.visible;
            feature.combine_mode=value.parameters.subtract_source?document::CombineMode::Subtract:document::CombineMode::Add;
            if(edit.creating) {
                graph.activate(edit.sources.body_id);graph.set_history_cursor(edit.sources.body_id,edit.sources.body_cursor);
                graph.insert({document::PartHistoryKind::Feature,value.id});next.history.push_back(std::move(feature));
            }else *next.find_container(value.id)=std::move(feature);
            next.set_body_history(std::move(graph));
            if(value.parameters.pattern&&value.parameters.pattern->path) {
                if(value.parameters.path_sketch.empty())validate_part_feature_reference_source(next,value.id,value.parameters.reference);
                if(value.parameters.path_plane&&value.parameters.path_plane->owner_id!=value.id+":origin")
                    validate_part_feature_reference_source(next,value.id,*value.parameters.path_plane);
                if(!value.parameters.path_sketch.empty())for(const auto& ref:sketcher::Sketch::from_serialized(value.parameters.path_sketch).external_references)
                    validate_part_feature_reference_source(next,value.id,{ref.source_instance_path,ref.source_owner_id,ref.source_semantic_key});
            }
            auto calculated=calculate_part_with_resolved_references(kernel,next,&part->session.calculated_boundaries());
            if(!calculated.empty())if(const auto error=calculated.back().calculation_errors.find(value.id);
                error!=calculated.back().calculation_errors.end()&&!confirmed_unresolved_modeling_definition(value.id))throw std::runtime_error(error->second);
            if(calculated.empty())
                throw DerivedCopyError("calculation_failed","The in-Body copy could not be calculated.");
            part->session.commit(std::move(next),std::move(calculated));return true;
        }
        if(edit.creating)graph.set_insertion_cursor(edit.sources.boundary);else body=*graph.find(value.id);
        body.scope.id=value.id;body.scope.placement=value.placement;body.name=value.name;body.derived_copy=value.parameters;body.visible=value.visible;
        if(edit.creating)static_cast<void>(graph.create_derived_copy(std::move(body)));else graph.update_body(std::move(body));
        graph.activate({});next.set_body_history(std::move(graph));
        auto calculated=calculate_part_with_resolved_references(kernel,next,&part->session.calculated_boundaries());
        if(calculated.empty()||!calculated.back().body_outputs.contains(value.id))
            throw DerivedCopyError("calculation_failed","The derived copy has no calculated result.");
        const auto& result=calculated.back().body_outputs.at(value.id).get();
        if(!result.calculation_errors.empty()&&!confirmed_unresolved_modeling_definition(value.id))throw std::runtime_error(result.calculation_errors.begin()->second);
        part->session.commit(std::move(next),std::move(calculated));return true;
    }
    auto* assembly=live.open_assembly(edit.document_id);auto next=assembly->session.document();
    if(assembly::follows_frame(next,value.parameters.source_ids)) {
        next.frame_copy_sources[value.id]=value.parameters.source_ids;
        try {value.parameters.source_ids=assembly::expand_frame_sources(next,value.parameters.source_ids);}
        catch(const std::invalid_argument&){throw DerivedCopyError("invalid_source","Select an available source before this copy in its owning document.");}
    } else next.frame_copy_sources.erase(value.id);
    const auto* source=next.find_occurrence(
        document::primary_derived_copy_source(value.parameters));
    if(!source)throw DerivedCopyError("invalid_source",
        "Select an available source before this copy in its owning document.");
    auto result=edit.creating?*source:*next.find_occurrence(value.id);
    result.occurrence_id=value.id;result.name=value.name;result.derived_copy=value.parameters;result.copy_placement=value.placement;
    if(!edit.creating)result.visible=value.visible;
    result.placement={};result.placement_references.clear();result.positions.clear();result.active_position_id.clear();result.grounded=true;
    if(edit.creating) {
        next.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,result.occurrence_id);
        next.components.push_back(std::move(result));
    } else *next.find_occurrence(value.id)=std::move(result);
    next.synchronize_history();
    validate_assembly_history_order(next);
    if(interactive_path)ModelingConfirmationAttempt::current()->calculate(next,[&](auto& candidate,bool) {
        try {
            if(!preparation_error.empty())throw std::runtime_error(preparation_error);
            candidate.calculate_derived_copies(kernel);
        }catch(const std::exception& error) {
            if(dynamic_cast<const std::bad_alloc*>(&error))throw;
            auto* failed=candidate.find_occurrence(value.id);
            auto retained=edit.creating?kernel::BodyResult{}:assembly->session.document().find_occurrence(value.id)->calculated_source.get();
            retained.calculation_errors[value.id]=error.what();failed->calculated_source=std::move(retained);
            failed->derived_copy->reference_valid=false;
        }
    });
    else next.calculate_derived_copies(kernel);
    assembly->session.commit(std::move(next));return true;
}
} // namespace zima::workspace
