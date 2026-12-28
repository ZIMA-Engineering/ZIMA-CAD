#include "model_tree.hpp"
#include "assembly_workspace_window.hpp"
#include "derived_copy_dialog.hpp"
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/assembly_scene.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/transition_edge_display.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/document/pattern_path.hpp>
#include <QTreeWidget>
#include <QLabel>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <cstdio>
#include "resource_icon.hpp"
#include "authored_feature_wire.hpp"
#include "reference_display.hpp"
#include "retire_reference_geometry.hpp"
#include "assembly_activation_scene.hpp"
#include "assembly_scene_reference.hpp"

namespace zima::app {
namespace {
template<class Geometry> void append_derived_copy_references(Geometry& target,const Geometry& source) {
    const auto offset=static_cast<std::uint32_t>(target.vertices.size());
    target.vertices.insert(target.vertices.end(),source.vertices.begin(),source.vertices.end());
    for(auto i:source.triangles)target.triangles.push_back(offset+i);
    target.triangle_references.insert(target.triangle_references.end(),source.triangle_references.begin(),source.triangle_references.end());
    target.edges.insert(target.edges.end(),source.edges.begin(),source.edges.end());target.points.insert(target.points.end(),source.points.begin(),source.points.end());
    target.axes.insert(target.axes.end(),source.axes.begin(),source.axes.end());
}
kernel::ViewerMesh mirror_origin(const document::HistoryContainer& c) {
    document::PartDocument carrier;document::ConstructionObject origin;
    origin.id=c.id;origin.entity_id=c.feature_id;origin.container_origin=c.container_origin;origin.kind=document::ConstructionKind::Point;
    origin.origin={c.placement.x,c.placement.y,c.placement.z};origin.rotation={c.placement.rotation_x,c.placement.rotation_y,c.placement.rotation_z};origin.reference_valid=false;
    carrier.constructions.push_back(origin);return carrier.construction_viewer_mesh(c.id);
}
struct MirrorSource {
    QString name;
    mutable kernel::ViewerMesh mesh;
    bool whole_body{};
    mutable std::function<kernel::ViewerMesh()> prepare;
    const kernel::ViewerMesh& geometry() const {
        if(prepare) {
            // Publish only a complete result; a failed preparation remains
            // available for the command's ordinary retry/error handling.
            mesh=prepare();
            prepare={};
        }
        return mesh;
    }
};
bool has_copy_source_offers(const kernel::ViewerMesh& mesh) {
    return std::ranges::any_of(mesh.original_references.triangle_references,[](const auto& ref){return ref.semantic_key=="container:display";});
}
struct PatternPreview {
    struct Copy {std::string id;kernel::ViewerPoint point;std::vector<kernel::ViewerEdge> edges;};
    std::vector<Copy> copies;
    std::vector<kernel::ViewerEdge> fixed_edges;
    bool ready{};
};
// This is an interaction grip, never a native reference point. In particular,
// edge treatments need no invented authored Origin to disable their copies.
kernel::Vec3 pattern_grip(const kernel::ViewerMesh& source) {
    std::optional<kernel::Vec3> minimum,maximum;
    const auto include=[&](kernel::Vec3 p) {
        if(!minimum){minimum=p;maximum=p;return;}
        minimum=kernel::Vec3{std::min(minimum->x,p.x),std::min(minimum->y,p.y),std::min(minimum->z,p.z)};
        maximum=kernel::Vec3{std::max(maximum->x,p.x),std::max(maximum->y,p.y),std::max(maximum->z,p.z)};
    };
    for(const auto& edge:source.edges)for(const auto& point:edge.points)include(point);
    if(!minimum)for(const auto& point:source.vertices)include(point);
    if(!minimum)for(const auto& point:source.points)include(point.position);
    if(!minimum)throw std::invalid_argument("Pattern source has no preview geometry.");
    return {(minimum->x+maximum->x)*.5,(minimum->y+maximum->y)*.5,(minimum->z+maximum->z)*.5};
}
template<class Place> void prepare_pattern_preview(PatternPreview& result,
        const kernel::ViewerMesh& source,const kernel::PatternRequest& parameters,
        const std::string& owner,Place place) {
    const auto pattern=kernel::validated_pattern(parameters);
    auto transform=pattern;transform.excluded_copies.clear();
    // Preview only the authored wire and one grip. Transforming the complete
    // source's triangles/exact surfaces would produce unused work here.
    kernel::ViewerMesh wire;wire.edges=source.edges;
    wire.points.push_back({pattern_grip(source)});
    for(unsigned index=1;index<pattern.count;++index) {
        // A rigid transform does not consume exclusions. Avoid copying and
        // revalidating their entire set once for every preview grip.
        auto copy=place(kernel::pattern_copy_mesh(wire,transform,index));
        const auto id=kernel::pattern_copy_id(pattern,index);
        copy.points.front().reference={owner,"pattern:occurrence:"+id,{}};
        result.copies.push_back({id,std::move(copy.points.front()),std::move(copy.edges)});
    }
}
}

void AssemblyWorkspaceWindow::show_derived_copy_properties(const std::string& id,bool pattern) {
    QElapsedTimer profile_timer;profile_timer.start();
    const auto profile_phase=[&](const char* phase) {
        if(qEnvironmentVariableIsSet("ZIMA_CPP_PROFILE_COMMAND"))
            std::fprintf(stderr,"Derived copy command %s: %.3f ms\n",phase,profile_timer.nsecsElapsed()/1e6);
        profile_timer.restart();
    };
    if(properties_dialog_){properties_dialog_->raise();return;}
    const auto document_id=workspace_.active_document_id();auto* part=workspace_.open_part(document_id);auto* assembly=workspace_.open_assembly(document_id);
    if(!part&&!assembly)return;
    const auto selected=viewer_->confirmed_candidate();
    const auto input_generation=assembly?assembly->session.data_generation():0;
    std::shared_ptr<workspace::DerivedCopyEdit> edit;
    try {edit=std::make_shared<workspace::DerivedCopyEdit>(workspace::prepare_derived_copy_edit(workspace_,document_id,id,pattern,
        [this,document_id]() -> const kernel::ViewerReferenceGeometry* {
            return prepared_active_assembly_references(workspace_,*viewer_,document_id);
        }));}
    catch(const std::exception& error){state_->setText(tr(error.what()));return;}
    profile_phase("input preparation");
    const auto retain_pattern_input_key=std::make_shared<std::string>();
    const auto restore_edit_scene=assembly&&!id.empty()
        ?retain_assembly_command_scene(workspace_,*viewer_,document_id,
            [retain_pattern_input_key]{return *retain_pattern_input_key;})
        :std::function<bool()>{};
    std::function<bool()> retain_creation_scene;
    const bool complete_input=assembly
        ? assembly->session.data_generation()==input_generation&&assembly->session.document().effective_history_cursor()==assembly->session.document().complete_history_order().size()
        : part->session.document().effective_history_cursor()==part->session.document().history_order.size()&&
            std::ranges::all_of(part->session.document().body_history.bodies(),[](const auto& body){return body.visible&&!body.suppressed;});
    // A new feature at the end of the active Body can use the same material
    // as activation. Whole-Body copies and rollback still need their own input.
    const bool nested_body_input=id.empty() && part && !edit->sources.body_id.empty() &&
        !workspace_.active_occurrence_path().empty() && visible_occurrence_origin_paths_.empty() &&
        !section_dialog_ && !active_cam_body() && !active_render_body() && !active_fem_body() &&
        activation_uses_published_material(workspace_,assembly::InstancePath::decode(workspace_.active_occurrence_path()));
    if(id.empty() && complete_input && (assembly || workspace_.active_occurrence_path().empty() || nested_body_input) &&
            active_sketch_id_.empty() && visible_local_origin_ids_.empty() &&
            construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_) && !assembly_cut_rollback_ && !part_rollback_ &&
            !construction_parameter_preview_) {
        retain_creation_scene=retain_active_assembly_input(workspace_,*viewer_);
    }
    // Existing Pattern parameters change only its transient copy preview.
    // Publish the real rollback input once, then retain it within this dialog
    // while every source and presentation input remains unchanged.
    const bool retain_pattern_input=assembly && edit->initial.parameters.pattern.has_value() && !id.empty() &&
        assembly->session.data_generation()==input_generation &&
        workspace_.active_document_id()==workspace_.displayed_document_id() &&
        workspace_.active_occurrence_path().empty() && active_sketch_id_.empty() &&
        construction_dimension_object_id_.empty()&&has_only_native_assembly_dimensions(*viewer_) && !assembly_cut_rollback_ && !part_rollback_ &&
        assembly->session.document().effective_history_cursor()==assembly->session.document().complete_history_order().size();
    const auto pattern_input_identity=assembly?assembly->runtime_identity:std::shared_ptr<const int>{};
    const auto retained_pattern_input=std::make_shared<std::function<bool()>>();
    const auto reused_pattern_input=std::make_shared<std::optional<PreparedPropertiesInput>>();
    if(prepared_properties_input_) {
        auto& cached=*prepared_properties_input_;
        if(cached.kind==PreparedPropertiesInput::Kind::Pattern&&retain_pattern_input&&
                restore_edit_scene&&cached.container_id==id&&cached.view==viewer_&&
                cached.normal_scene_current()&&viewer_->has_retained_scene(cached.scene_key))
            *reused_pattern_input=std::move(prepared_properties_input_);
        else {
            if(cached.view)cached.view->discard_retained_scene(cached.scene_key);
            retire_reference_geometry(std::move(cached.references));
        }
        prepared_properties_input_.reset();
    }
    document::HistoryContainer initial;initial.id=edit->initial.id;
    initial.feature_id=initial.id+":entity";initial.container_origin=document::create_container_origin(initial.id);
    if (id.empty()) edit->initial.name=workspace::next_derived_copy_name(
        workspace_,document_id,tr(pattern?"Pole":"Zrcadlo").toStdString());
    initial.name=edit->initial.name;initial.placement=edit->initial.placement;
    auto parameters=edit->initial.parameters;
    if(!edit->sources.body_id.empty()){initial.feature_kind=document::FeatureKind::DerivedCopy;initial.derived_copy=parameters;}
    const auto& choices=edit->sources;
    document::BodyHistoryGraph graph;
    // Every callback belongs to this one private command snapshot. Capturing
    // the map by value duplicated every source's complete mesh on entry and
    // again whenever a reference field was armed.
    const auto source_store=std::make_shared<std::map<std::string,MirrorSource>>();
    auto& sources=*source_store;
    std::vector<std::string> available;
    if(part) {
        const auto& document=part->session.document();graph=document.body_history;
        if(id.empty())graph.set_insertion_cursor(choices.boundary);
        available=choices.context_bodies;
        for(const auto& source:choices.items) {
            auto mesh=workspace::derived_copy_source_mesh(part->session,source);
            if(source.kind==workspace::CopySourceKind::Solid)mesh.edges=authored_feature_wire(part->session,source.id);
            sources.emplace(source.id,MirrorSource{QString::fromStdString(source.name),std::move(mesh),source.kind!=workspace::CopySourceKind::Solid});
        }
    } else {
        const auto& document=assembly->session.document();
        auto preview=document;bool downstream=false;
        for(auto& component:preview.components){if(component.occurrence_id==id)downstream=true;if(downstream)component.visible=false;}
        if(!retain_creation_scene)derived_copy_assembly_preview_=std::move(preview);
        const auto source_document=std::make_shared<assembly::AssemblyDocument>(document);
        for(const auto& choice:choices.items) {
            if(choice.kind==workspace::CopySourceKind::Frame) {
                const auto frame=std::ranges::find(document.frames,choice.id,&assembly::FrameDefinition::id);
                const auto label=(frame->route?tr("Route %1"):tr("Frame structure %1")).arg(int(frame-document.frames.begin())+1);
                sources.emplace(choice.id,MirrorSource{label,{},false,[source_document,frame_id=choice.id] {
                    auto isolated=*source_document;
                    const auto group=std::ranges::find(isolated.frames,frame_id,&assembly::FrameDefinition::id);
                    std::set<std::string> ids;
                    for(const auto& position:group->positions)ids.insert(position.occurrence);
                    std::erase_if(isolated.components,[&](const auto& c){return !ids.contains(c.occurrence_id);});
                    for(auto& c:isolated.components)c.visible=true;
                    isolated.dependencies.clear();isolated.constructions.clear();
                    return isolated.build_scene();
                }});
                continue;
            }
            const auto& source=*document.find_occurrence(choice.id);
            sources.emplace(source.occurrence_id,MirrorSource{QString::fromStdString(source.name),{},false,
                [source_document,occurrence=source.occurrence_id] {
                    // Labels and picking need no isolated geometry. Prepare
                    // the same private input snapshot only when this source
                    // participates in a preview or explicit inspection.
                    auto isolated=*source_document;
                    isolated.components={*source_document->find_occurrence(occurrence)};
                    isolated.dependencies.clear();isolated.constructions.clear();
                    return isolated.build_scene();
                }});
        }
    }
    if(sources.empty()){derived_copy_assembly_preview_.reset();state_->setText(tr("Nejprve vytvořte zdrojový solid, těleso nebo vložte komponentu."));return;}
    profile_phase("source preparation");
    const auto prefix=workspace_.active_occurrence_path();
    const auto source_id=[this,document_id,prefix,source_store](const viewer::ViewerCandidate& candidate)->std::string {
        const auto& sources=*source_store;
        if(const auto* part=workspace_.open_part(document_id)) {
            if(candidate.instance_path!=prefix)return {};
            // View hits the generated cutter; Tree already supplies its
            // authored mechanics parent. Both select the same complete source,
            // subject to this command's existing history/Body availability.
            const auto* feature=part->session.document().find_container(candidate.owner_id);
            const auto& owner=feature&&!feature->mechanics_binding().parent_id.empty()
                ?feature->mechanics_binding().parent_id:candidate.owner_id;
            if(sources.contains(owner))return owner;
            return {};
        }
        if(candidate.instance_path==prefix&&candidate.kind==viewer::CandidateKind::Container&&
           sources.contains(candidate.owner_id)) {
            const auto* owner=workspace_.open_assembly(document_id);
            if(owner&&std::ranges::any_of(owner->session.document().frames,[&](const auto& frame) {
                return frame.id==candidate.owner_id;
            }))return candidate.owner_id;
        }
        const auto path=assembly::InstancePath::decode(candidate.instance_path),parent=assembly::InstancePath::decode(prefix);
        if(path.occurrence_ids.size()!=parent.occurrence_ids.size()+1||!std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),path.occurrence_ids.begin()))return {};
        const auto& source=path.occurrence_ids.back();return sources.contains(source)?source:std::string{};
    };
    if(id.empty()&&selected) {
        const auto source=source_id(*selected);
        if(!source.empty())parameters.source_ids={source};
    }
    auto* dialog=new DerivedCopyDialog(initial,parameters,[this,edit](auto value,auto parameters) {
        auto copy=edit->initial;copy.id=value.id;copy.name=value.name;
        copy.placement=value.placement;copy.parameters=std::move(parameters);
        try {static_cast<void>(workspace::commit_derived_copy(workspace_,kernel_,*edit,std::move(copy),primitive_reference_geometry_));}
        catch(const std::exception& error){throw std::runtime_error(tr(error.what()).toStdString());}
    },this);
    dialog->path_plane_label=[this](const auto& reference) {
        return reference_display_label(reference,primitive_reference_geometry_).value_or(QObject::tr("Rovina"));
    };
    for(const auto& source:parameters.source_ids)
        if(sources.contains(source))
            dialog->set_source_label(source,sources.at(source).name);
    properties_dialog_=dialog;properties_dialog_instance_path_=prefix;primitive_parameter_owner_id_=initial.id;
    profile_phase("dialog creation");
    const auto pattern_preview=std::make_shared<PatternPreview>();
    dialog->occurrences_changed=[this,dialog,pattern_preview] {
        if(!pattern_preview->ready||!dialog->derived_copy.pattern)return;
        std::vector<kernel::ViewerEdge> edges=pattern_preview->fixed_edges;
        std::vector<kernel::ViewerPoint> points;
        std::map<viewer::EdgeKey,QColor> colors;
        const bool picking=dialog->active_input()<0&&!pending_primitive_reference_index_;
        for(const auto& copy:pattern_preview->copies) {
            const bool enabled=!dialog->derived_copy.pattern->excluded_copies.contains(copy.id);
            if(enabled)edges.insert(edges.end(),copy.edges.begin(),copy.edges.end());
            if(picking) {
                points.push_back(copy.point);
                const auto& ref=copy.point.reference;
                colors[{ref.owner_id,ref.semantic_key,ref.instance_path}]=enabled?QColor("#D05CFF"):QColor(Qt::white);
            }
        }
        viewer_->set_transient_edges(std::move(edges));
        viewer_->set_command_snap_points(std::move(points),picking,std::move(colors));
    };
    dialog->placement_entry_finished=[this,dialog,pattern_preview,prefix] {
        if(dialog->active_input()>=0||pending_primitive_reference_index_||!pattern_preview->ready)return;
        set_primitive_properties_dimension_selection();
        const auto dimension_filter=viewer_->candidate_filter();
        const auto accepts=[pattern_preview,owner=dialog->pending.id,prefix](const viewer::ViewerCandidate& candidate) {
            return candidate.kind==viewer::CandidateKind::Vertex&&candidate.owner_id==owner&&candidate.instance_path==prefix&&
                std::ranges::any_of(pattern_preview->copies,[&](const auto& copy){return copy.point.reference.semantic_key==candidate.semantic_key;});
        };
        viewer_->set_selection_contract({viewer::CandidateKind::Dimension,viewer::CandidateKind::Vertex});
        viewer_->set_candidate_filter([dimension_filter,accepts](const auto& candidate){return accepts(candidate)||(dimension_filter&&dimension_filter(candidate));},false);
        feature_reference_pick_=[this,dialog,accepts](const auto& candidate) {
            if(!accepts(candidate))return;
            dialog->toggle_occurrence(candidate.semantic_key.substr(std::string_view("pattern:occurrence:").size()));
            viewer_->clear_selection();
        };
        dialog->occurrences_changed();
    };
    // The live preview owns this Origin; revealing the stored one as context
    // would also draw its old position while editing an existing feature.
    // Assembly selection additionally requires the exact occurrence's Origin
    // to be explicitly offered by its temporary visibility policy.
    if(assembly||!prefix.empty())visible_local_origin_ids_.insert(initial.container_origin.id);
    viewer_->set_editing_origin_visible(true);
    primitive_reference_dialog_=dialog;
    set_primitive_reference_geometry(std::move(edit->references));
    profile_phase("placement references");
    if(part){
        if(choices.body_id.empty()){body_dialog_context_=available;body_dialog_step_id_=initial.id;}
        else if(!id.empty()) {
            const auto boundary=part_history_rollback_boundary(id);
            if(!boundary){dialog->deleteLater();properties_dialog_=nullptr;primitive_reference_dialog_=nullptr;return;}
            part_rollback_=PartRollbackContext{document_id,prefix,boundary->history_index,boundary->input_body};
        }
    }

    dialog->request_placement=[this,dialog](std::size_t index){
        viewer_->set_original_container_selection(false);
        dialog->end_input();dialog->changed();feature_reference_pick_={};feature_reference_end_={};start_primitive_reference_selection(index);
        viewer_->set_command_snap_points({});
    };
    dialog->request_input=[this,dialog,source_id,prefix,source_store,document_id,edit,retain_creation_scene,retained_pattern_input](int row) {
        const auto& sources=*source_store;
        viewer_->set_command_snap_points({});
        pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;set_local_origin_selection_mode(false);dialog->arm(row);
        // Offer whole Bodies alongside leaf solids through the same picker.
        // These temporary container-display markers never become topology
        // references and are discarded when reference input changes/ends.
        const bool source_input=dialog->is_source_input(row);
        if(!source_input && ((retain_creation_scene&&retain_creation_scene()) ||
                (*retained_pattern_input&&(*retained_pattern_input)()))) {
            // Explicit axis/plane entry can pick the command's own Origin.
            // Publish that input before installing its candidate contract;
            // ordinary source entry only needs the existing component scene.
            primitive_origin_preview_in_overlay_=false;
            viewer_->set_transient_context_mesh({});
            preserve_view_on_refresh_=true;refresh_scene();
        }
        // Whole-source picking uses the same cached authored preview as
        // ordinary feature inspection, including all mechanics children.
        viewer_->set_geometry_editing_presentation(!source_input);
        if(!source_input&&has_copy_source_offers(viewer_->mesh())){dialog->changed();return;}
        if(source_input && std::ranges::any_of(sources,[](const auto& entry){return entry.second.whole_body;}) &&
                !has_copy_source_offers(viewer_->mesh())) {
            auto mesh=viewer_->mesh();
            for(const auto& [id,source]:sources)if(source.whole_body) {
                const auto& source_mesh=source.geometry();
                kernel::ViewerMesh offer;offer.vertices=source_mesh.vertices;offer.triangles=source_mesh.triangles;offer.edges=source_mesh.edges;
                offer.triangle_references.resize(offer.triangles.size()/3,kernel::FaceReference{id,"container:display",prefix});
                for(auto& edge:offer.edges){edge.reference={id,"container:display",prefix};edge.display_owner_id=id;}
                if(!prefix.empty()) {
                    const auto path=assembly::InstancePath::decode(prefix);
                    for(auto& p:offer.vertices)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
                    for(auto& edge:offer.edges)for(auto& p:edge.points)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,p);
                }
                kernel::ViewerReferenceGeometry references{offer.vertices,offer.triangles,offer.triangle_references,offer.edges,{},{}};
                append_derived_copy_references(mesh.original_references,references);
            }
            viewer_->set_mesh(std::move(mesh),false);
        }
        const bool assembly_copy=workspace_.open_assembly(document_id)!=nullptr;
        const auto accepts=[this,dialog,source_id,prefix,row,assembly_copy](const viewer::ViewerCandidate& candidate) {
            if(dialog->is_source_input(row))return (candidate.kind==viewer::CandidateKind::Occurrence||candidate.kind==viewer::CandidateKind::Container)&&!source_id(candidate).empty();
            if(row==DerivedCopyDialog::path_field) {
                if(candidate.kind!=viewer::CandidateKind::Edge||candidate.geometry!=viewer::CandidateGeometry::OriginalReference||
                        !kernel::is_placement_route_member(candidate.semantic_key)||kernel::placement_route_key(candidate.semantic_key)=="placement-route:3d")return false;
                const auto parent=assembly::InstancePath::decode(prefix),path=assembly::InstancePath::decode(candidate.instance_path);
                if(path.occurrence_ids.size()<parent.occurrence_ids.size()||!std::equal(parent.occurrence_ids.begin(),parent.occurrence_ids.end(),path.occurrence_ids.begin()))return false;
                if(!dialog->derived_copy.path_sketch.empty())return candidate.instance_path==prefix&&
                    candidate.owner_id==sketcher::Sketch::from_serialized(dialog->derived_copy.path_sketch).id;
                auto relative=path;relative.occurrence_ids.erase(relative.occurrence_ids.begin(),relative.occurrence_ids.begin()+parent.occurrence_ids.size());
                return std::ranges::any_of(primitive_reference_geometry_.edges,[&](const auto& edge){return edge.reference.owner_id==candidate.owner_id&&
                    edge.reference.instance_path==relative.encoded()&&edge.reference.semantic_key==candidate.semantic_key&&kernel::has_exact_placement_route_geometry(edge);})&&
                    std::ranges::any_of(primitive_reference_geometry_.axes,[&](const auto& axis){return axis.reference.owner_id==candidate.owner_id&&
                        axis.reference.instance_path==relative.encoded()&&axis.reference.semantic_key=="sketch_axis:x";});
            }
            const bool pattern=dialog->derived_copy.pattern.has_value()&&row!=DerivedCopyDialog::path_plane_field;
            if(candidate.kind!=(pattern?viewer::CandidateKind::Axis:viewer::CandidateKind::Plane)||
                    candidate.geometry!=viewer::CandidateGeometry::OriginalReference)
                return false;
            if(dialog->is_axis_input(row)) {
                if(candidate.instance_path!=prefix||
                        !document::is_derived_copy_origin_reference(
                            {{},candidate.owner_id,candidate.semantic_key},
                            dialog->pending.id,true))
                    return false;
                const auto key=candidate.semantic_key;
                const int axis=static_cast<int>(std::string("xyz").find(key.back()));
                for(int i=0;i<3;++i)
                    if(i!=dialog->axis_row(row)&&
                            dialog->derived_copy.pattern->linear[i].local_axis==axis)
                        return false;
            } else {
                if(candidate.owner_id==dialog->pending.container_origin.id)
                    return candidate.instance_path==prefix&&
                        document::is_derived_copy_origin_reference(
                            {{},candidate.owner_id,candidate.semantic_key},
                            dialog->pending.id,pattern);
                const auto candidate_path=assembly::InstancePath::decode(
                    candidate.instance_path);
                const auto owner_path=assembly::InstancePath::decode(prefix);
                if(!assembly_copy&&candidate.instance_path!=prefix)
                    return false;
                if(assembly_copy&&(candidate_path.occurrence_ids.size()<
                        owner_path.occurrence_ids.size()||
                        !std::equal(owner_path.occurrence_ids.begin(),
                            owner_path.occurrence_ids.end(),
                            candidate_path.occurrence_ids.begin())))
                    return false;
                auto relative_path=candidate_path;
                relative_path.occurrence_ids.erase(
                    relative_path.occurrence_ids.begin(),
                    relative_path.occurrence_ids.begin()+
                        owner_path.occurrence_ids.size());
                const document::ConstructionReference reference{
                    relative_path.encoded(),candidate.owner_id,
                    candidate.semantic_key};
                const auto matches=[&](const auto& value) {
                    return value.owner_id==reference.owner_id&&
                        value.semantic_key==reference.semantic_key&&
                        value.instance_path==reference.instance_path;
                };
                const auto& references=primitive_reference_geometry_;
                if(pattern)
                    return std::ranges::any_of(references.axes,
                        [&](const auto& axis){return matches(axis.reference);});
                return std::ranges::any_of(references.triangle_references,
                    matches);
            }
            return true;
        };
        tree_->setProperty("commandSelectionActive",true);
        viewer_->set_selection_contract(source_input?std::vector<viewer::CandidateKind>{viewer::CandidateKind::Occurrence,viewer::CandidateKind::Container}:
            row==DerivedCopyDialog::path_field?std::vector<viewer::CandidateKind>{viewer::CandidateKind::Edge}:
            dialog->derived_copy.pattern&&row!=DerivedCopyDialog::path_plane_field ? std::vector<viewer::CandidateKind>{viewer::CandidateKind::Axis} :
            std::vector<viewer::CandidateKind>{viewer::CandidateKind::Plane});
        viewer_->set_original_container_selection(source_input);
        std::function<int(const viewer::ViewerCandidate&)> candidate_priority;
        if(source_input)
            candidate_priority=[source_id,source_store](const auto& candidate) {
                const auto& sources=*source_store;
                const auto id=source_id(candidate);
                return sources.contains(id)&&sources.at(id).whole_body?1:0;
            };
        else
            candidate_priority=[owner=dialog->pending.container_origin.id,
                prefix](const auto& candidate) {
                // Preserve the established direct pick of the command's own
                // Origin where several selectable Origins overlap. External
                // planes/axes remain immediately available through candidate
                // cycling and everywhere they do not share that hit point.
                return candidate.owner_id==owner&&
                    candidate.instance_path==prefix?0:1;
            };
        viewer_->set_candidate_priority(std::move(candidate_priority));
        // set_selection_contract clears any previous filter.
        viewer_->set_candidate_filter(accepts);
        feature_reference_pick_=[this,dialog,source_id,prefix,row,accepts,source_store](const auto& candidate){if(!accepts(candidate))return;
            const auto& sources=*source_store;
            feature_reference_pick_={};feature_reference_end_={};
            if(dialog->is_source_input(row)){const auto id=source_id(candidate);dialog->set_source(id,sources.at(id).name);}
            else if(dialog->is_axis_input(row))dialog->set_linear_axis(dialog->axis_row(row),static_cast<int>(std::string("xyz").find(candidate.semantic_key.back())));
            else {auto path=assembly::InstancePath::decode(candidate.instance_path);const auto parent=assembly::InstancePath::decode(prefix);
                path.occurrence_ids.erase(path.occurrence_ids.begin(),path.occurrence_ids.begin()+parent.occurrence_ids.size());
                if(row==DerivedCopyDialog::path_plane_field)dialog->set_path_plane({path.encoded(),candidate.owner_id,candidate.semantic_key});
                else dialog->set_plane({path.encoded(),candidate.owner_id,row==DerivedCopyDialog::path_field?kernel::placement_route_key(candidate.semantic_key):candidate.semantic_key},QString::fromStdString(candidate.semantic_key));}
            viewer_->clear_selection();tree_->clearSelection();};
        feature_reference_end_=[this,dialog]{feature_reference_pick_={};feature_reference_end_={};dialog->end_input();dialog->clear_reference_highlights();dialog->changed();};
        state_->setText(source_input?
            tr("Vyberte zdrojový prvek, těleso nebo komponentu."):
            dialog->is_axis_input(row)?
                tr("Vyberte osu X, Y nebo Z vlastního počátku Pole."):
            row==DerivedCopyDialog::path_field?tr("Select a planar Sketch path…"):
            row==DerivedCopyDialog::path_plane_field?tr("Rovina a skica dráhy"):
            dialog->derived_copy.pattern?tr("Vyberte osu Pole."):
                tr("Vyberte rovinu zrcadlení."));
    };
    dialog->changed=[this,dialog,edit,source_store,prefix,document_id,graph,id,available,pattern_preview,retain_creation_scene,
            retain_pattern_input,pattern_input_identity,input_generation,retained_pattern_input,reused_pattern_input,
            body_id=choices.body_id,body_cursor=choices.body_cursor]{
        const auto& geometry=primitive_placement_geometry();
        const auto& sources=*source_store;
        if(!dialog->isVisible())return;
        *pattern_preview={};viewer_->set_command_snap_points({});
        dialog->pending.derived_copy=dialog->derived_copy;
        const bool valid=dialog->resolve_pending_placement(geometry);
        auto origin=mirror_origin(dialog->pending);
        if(dialog->path_mode()&&!dialog->derived_copy.path_sketch.empty())try {
            const auto sketch=document::reframe_pattern_path_sketch(dialog->derived_copy,dialog->pending.id,dialog->pending.placement,geometry);
            dialog->refresh_path_reference_fields();
            const auto references=document::pattern_sketch_reference_geometry(sketch);
            kernel::ViewerMesh path;path.edges=references.edges;path.points=references.points;path.axes=references.axes;
            append_derived_copy_references(origin,path);
            append_derived_copy_references(origin.original_references,references);
        }catch(const std::exception&) { /* Resolution below reports the pending error. */ }
        // Offer an external selected Origin through the command's established
        // temporary visibility policy, so its plane exists in the scene.
        const auto& plane=dialog->derived_copy.reference;
        if(!dialog->derived_copy.pattern&&plane.owner_id!=dialog->pending.container_origin.id&&
                plane.semantic_key.starts_with("origin:plane:")) {
            visible_local_origin_ids_.insert(plane.owner_id);
            if(!plane.instance_path.empty()) {
                auto path=assembly::InstancePath::decode(prefix);
                for(const auto& occurrence:assembly::InstancePath::decode(plane.instance_path).occurrence_ids)
                    path=path.child(occurrence);
                visible_occurrence_origin_paths_.insert(path.encoded());
            }
        }
        // Keep the draft in the existing scene-preview channel. Reference
        // confirmation refreshes the scene again after this callback returns.
        // A one-shot append to MeshView would lose the Origin on that refresh.
        primitive_origin_preview_mesh_=origin;
        if(!body_id.empty())origin=workspace_.open_part(document_id)->session.document().place_body_mesh(std::move(origin),body_id);
        // Root Part scenes apply the owning Body frame themselves. Nested
        // Part overrides consume document-space preview geometry instead.
        if(!prefix.empty())primitive_origin_preview_mesh_=origin;
        std::vector<kernel::ViewerEdge> edges;
        try {
            if(!valid)throw std::invalid_argument("Chybí reference umístění kontejneru.");
            document::PartDocument::resolve_copy_reference(dialog->derived_copy,dialog->pending.id,dialog->pending.placement,geometry);
            if(dialog->derived_copy.source_ids.empty()||
                    std::ranges::any_of(dialog->derived_copy.source_ids,
                        [&](const auto& source){return !sources.contains(source);}))
                throw std::invalid_argument(
                    "Vyberte alespoň jeden dostupný zdrojový prvek, těleso nebo komponentu.");
            const auto combined_source_mesh=[&] {
                kernel::ViewerMesh result;
                for(const auto& source:dialog->derived_copy.source_ids)
                    append_derived_copy_references(result,sources.at(source).geometry());
                return result;
            };
            if(const auto* part=workspace_.open_part(document_id);part&&body_id.empty()) {
                dialog->derived_copy.subtract_source=
                    !dialog->derived_copy.source_ids.empty()&&
                    std::ranges::all_of(dialog->derived_copy.source_ids,
                        [&](const auto& source_id) {
                            const auto* source=part->session.document().find_container(source_id);
                            return source&&source->combine_mode==
                                document::CombineMode::Subtract;
                        });
                auto preview=part->session.document();auto updated=graph;document::BodyHistory body;
                if(!id.empty())body=*updated.find(id);
                body.scope.id=dialog->pending.id;body.name=dialog->pending.name;body.scope.placement=dialog->pending.placement;body.derived_copy=dialog->derived_copy;
                if(id.empty())static_cast<void>(updated.create_derived_copy(body));else updated.update_body(body);
                preview.set_body_history(std::move(updated));body_dialog_preview_=std::move(preview);
            }
            auto preview_parameters=dialog->derived_copy;
            if(!body_id.empty()) {
                // The command parameters are Body-local; source meshes are in document coordinates.
                document::PartDocument::resolve_copy_reference(preview_parameters,dialog->pending.id,dialog->pending.placement,{});
                auto source_mesh=combined_source_mesh();
                const auto& part_document=workspace_.open_part(document_id)->session.document();
                const auto local=part_document.construction_reference_geometry_for(body_id,
                    {source_mesh.vertices,source_mesh.triangles,source_mesh.triangle_references,source_mesh.edges,source_mesh.points,source_mesh.axes});
                source_mesh.vertices=local.vertices;source_mesh.triangles=local.triangles;source_mesh.triangle_references=local.triangle_references;
                source_mesh.edges=local.edges;source_mesh.points=local.points;source_mesh.axes=local.axes;source_mesh.original_references=local;
                kernel::ViewerMesh preview;
                if(preview_parameters.pattern) {
                    prepare_pattern_preview(*pattern_preview,source_mesh,*preview_parameters.pattern,
                        dialog->pending.id,[&](auto copy){return part_document.place_body_mesh(std::move(copy),body_id);});
                }else preview=kernel::mirrored_viewer_mesh(source_mesh,preview_parameters.resolved_plane);
                edges=part_document.place_body_mesh(std::move(preview),body_id).edges;
            } else if(dialog->derived_copy.pattern) {
                const auto p=kernel::validated_pattern(*dialog->derived_copy.pattern);
                prepare_pattern_preview(*pattern_preview,combined_source_mesh(),p,
                    dialog->pending.id,[](auto copy){return copy;});
                if(p.circular){kernel::ViewerEdge axis;axis.overlay=true;axis.dash_dot=true;
                    axis.points={{p.origin.x-p.axis.x*50,p.origin.y-p.axis.y*50,p.origin.z-p.axis.z*50},{p.origin.x+p.axis.x*50,p.origin.y+p.axis.y*50,p.origin.z+p.axis.z*50}};edges.push_back(std::move(axis));}
            } else for(const auto& source:dialog->derived_copy.source_ids) {
                auto copy=kernel::mirrored_viewer_mesh(sources.at(source).geometry(),
                    dialog->derived_copy.resolved_plane);
                edges.insert(edges.end(),std::make_move_iterator(copy.edges.begin()),
                    std::make_move_iterator(copy.edges.end()));
            }
            pattern_preview->ready=dialog->derived_copy.pattern.has_value();
            dialog->set_status(tr("Náhled je připraven. OK vypočítá a uloží výsledek."));
        }catch(const std::exception& e){*pattern_preview={};dialog->set_status(tr(e.what()));}
        const auto nested_scene=[&]() -> kernel::ViewerMesh {
            if(workspace_.open_part(document_id)) {
                kernel::BodyResult input;
                const auto* part=workspace_.open_part(document_id);
                if(!body_id.empty()) {
                    auto context=part->session.document().body_history;
                    context.activate(body_id);context.set_history_cursor(body_id,body_cursor);
                    input.mesh=part->session.body_context_mesh(&context);
                } else if(!part->session.calculated_boundaries().empty())for(const auto& id:available) {
                    const auto& outputs=part->session.calculated_boundaries().back().body_outputs;const auto found=outputs.find(id);
                    if(found!=outputs.end()){append_derived_copy_references(input.mesh,found->second->mesh);append_derived_copy_references(input.mesh.original_references,found->second->mesh.original_references);}
                }
                append_derived_copy_references(input.mesh,origin);append_derived_copy_references(input.mesh.original_references,origin.original_references);
                return workspace_.build_scene_with_part_override(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),std::move(input));
            } else if(derived_copy_assembly_preview_) {
                const auto& preview=*derived_copy_assembly_preview_;
                auto display=preview.build_scene();
                append_derived_copy_references(display,origin);
                append_derived_copy_references(display.original_references,origin.original_references);
                return workspace::build_scene_with_assembly_override(workspace_,workspace_.displayed_document_id(),
                    assembly::InstancePath::decode(prefix),preview,&display);
            }
            return {};
        };
        preserve_view_on_refresh_=true;
        const auto current_pattern_input=[this,dialog,document_id,retain_pattern_input,pattern_input_identity,input_generation] {
            const auto* source=workspace_.open_assembly(document_id);
            return retain_pattern_input && source && source->runtime_identity==pattern_input_identity &&
                source->session.data_generation()==input_generation &&
                dialog->derived_copy.pattern && !dialog->derived_copy.pattern->path &&
                workspace_.active_document_id()==document_id && workspace_.displayed_document_id()==document_id &&
                workspace_.active_occurrence_path().empty() && active_sketch_id_.empty() &&
                !assembly_cut_rollback_ && !part_rollback_;
        };
        const bool pattern_overlay=current_pattern_input();
        const bool nested_part=!prefix.empty() && workspace_.open_part(document_id);
        const bool draft_origin_only=!nested_part || (visible_occurrence_origin_paths_.empty() &&
            std::ranges::all_of(visible_local_origin_ids_,[&](const auto& owner){return owner==dialog->pending.container_origin.id;}));
        const bool overlay=(draft_origin_only && retain_creation_scene && retain_creation_scene()) || pattern_overlay;
        primitive_origin_preview_in_overlay_=overlay;
        if(!overlay)viewer_->set_transient_context_mesh({});
        if(!overlay&&!prefix.empty()&&workspace_.open_part(document_id))refresh_scene(nested_scene);
        else {
            const auto retain_input=[this,retained_pattern_input,reused_pattern_input,current_pattern_input,document_id] {
                if(*retained_pattern_input&&(*retained_pattern_input)())return true;
                if(!current_pattern_input()||!*reused_pattern_input||
                        !(*reused_pattern_input)->presentation_current())return false;
                if(!viewer_->restore_retained_scene((*reused_pattern_input)->scene_key,document_id+":properties"))return false;
                viewer_->setProperty("patternPropertiesInputRestoreCount",
                    viewer_->property("patternPropertiesInputRestoreCount").toULongLong()+1);
                return true;
            };
            refresh_scene({},true,retain_creation_scene?retain_creation_scene:retain_input);
            // Keep the established nested-Assembly path: measured gains were
            // not consistent there. Part-owned copies use the single publish.
            if(!prefix.empty()&&derived_copy_assembly_preview_)viewer_->set_mesh(nested_scene(),false);
        }
        if(pattern_overlay&&!current_pattern_input()) {
            // Source refresh can invalidate the stamp during publication.
            // Restore the ordinary Origin path for that transition as well.
            primitive_origin_preview_in_overlay_=false;
            viewer_->set_transient_context_mesh({});*retained_pattern_input={};
            refresh_scene();
        }
        if(current_pattern_input()) {
            *retained_pattern_input=[this,current_pattern_input,publication=viewer_->base_mesh_revision(),
                    origins=visible_local_origin_ids_,occurrences=visible_occurrence_origin_paths_,
                    inspection=construction_dimension_object_id_] {
                return current_pattern_input() && viewer_->base_mesh_revision()==publication &&
                    visible_local_origin_ids_==origins && visible_occurrence_origin_paths_==occurrences &&
                    construction_dimension_object_id_==inspection;
            };
        }
        const bool retained=overlay && ((retain_creation_scene&&retain_creation_scene()) ||
            (*retained_pattern_input&&(*retained_pattern_input)()));
        if(nested_part&&overlay&&!retained) {
            // A source refresh can invalidate the occurrence during publication.
            primitive_origin_preview_in_overlay_=false;
            viewer_->set_transient_context_mesh({});
            refresh_scene(nested_scene);
        }
        if(retained) {
            // refresh_scene installs the occurrence transform for transient
            // Part and Assembly geometry. Supply the identity separately.
            if(!prefix.empty()) {
                for(auto& axis:origin.axes)axis.reference.instance_path=prefix;
                for(auto& point:origin.points)point.reference.instance_path=prefix;
                for(auto& edge:origin.edges)edge.reference.instance_path=prefix;
                for(auto& face:origin.triangle_references)face.instance_path=prefix;
            }
            viewer_->set_transient_context_mesh(origin);
        }
        if(prefix.empty()&&workspace_.open_part(document_id)&&std::ranges::none_of(viewer_->mesh().original_references.axes,[&](const auto& axis) {
            return axis.reference.owner_id==dialog->pending.container_origin.id;
        })) {
            auto mesh=viewer_->mesh();append_derived_copy_references(mesh,origin);
            append_derived_copy_references(mesh.original_references,origin.original_references);viewer_->set_mesh(std::move(mesh),false);
        }
        // Preview the same visible edges as the ordinary View. Turning the
        // source into an overlay must not expose surface parameter seams or
        // smooth transition joints that set_mesh deliberately hides.
        std::erase_if(edges,[](const auto& edge){return edge.parameter_seam||kernel::smooth_transition_junction(edge);});
        // Transient wires receive the same transform as the Origin. Only a
        // nested Assembly using a full preview needs explicit wire placement.
        // Command snap points below always require world coordinates.
        const bool place_wire=!prefix.empty()&&!nested_part&&!retained;
        for(auto& edge:edges){edge.overlay=true;if(place_wire)for(auto& p:edge.points)p=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),p);}
        if(pattern_preview->ready) {
            pattern_preview->fixed_edges=edges;
            for(auto& copy:pattern_preview->copies) {
                std::erase_if(copy.edges,[](const auto& edge){return edge.parameter_seam||kernel::smooth_transition_junction(edge);});
                for(auto& edge:copy.edges) {
                    edge.overlay=true;
                    if(place_wire)for(auto& point:edge.points)
                        point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),point);
                }
                copy.point.reference.instance_path=prefix;
                if(!prefix.empty())copy.point.position=workspace_.occurrence_point_to_scene(
                    workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),copy.point.position);
            }
        }
        viewer_->set_transient_edges(std::move(edges));
        if(id.empty()&&workspace_.open_assembly(document_id)) {
            auto* parent=model_tree_root(tree_);
            if(!prefix.empty())for(QTreeWidgetItemIterator i(tree_);*i;++i)
                if((*i)->data(0,Qt::UserRole+1).toString().toStdString()==prefix){parent=*i;break;}
            if(parent){auto* row=new QTreeWidgetItem(parent,{QString::fromStdString(dialog->pending.name)});
                row->setData(0,Qt::UserRole,QString::fromStdString(dialog->pending.id));row->setData(0,Qt::UserRole+3,"copy-draft");
                row->setIcon(0,resource_tree_icon(dialog->derived_copy.pattern?"pattern":"mirror"));row->setBackground(0,QBrush(QColor("#4DD811")));row->setForeground(0,QBrush(QColor("#102027")));}
        }
        std::set<viewer::EdgeKey> highlights;
        // The Mirror plane has no inspection eye: it is the command's always
        // visible reference, including before the first source is selected.
        // Reuse the exact reference-wire overlay and occurrence identity.
        if(!dialog->derived_copy.pattern&&!dialog->derived_copy.reference.owner_id.empty()) {
            const auto& ref=dialog->derived_copy.reference;
            auto path=assembly::InstancePath::decode(prefix);
            for(const auto& occurrence:assembly::InstancePath::decode(ref.instance_path).occurrence_ids)
                path=path.child(occurrence);
            highlights.insert({ref.owner_id,ref.semantic_key,path.encoded()});
            if(ref.semantic_key=="plane")highlights.insert({ref.owner_id,"border",path.encoded()});
        }
        bool inspecting=false;
        for(const int field:dialog->input_fields())
            if(!dialog->is_source_input(field)&&dialog->inspected(field)&&
                    !dialog->input_reference(field).owner_id.empty()) {
            inspecting=true;const auto ref=dialog->input_reference(field);auto path=assembly::InstancePath::decode(prefix);
            const auto local=assembly::InstancePath::decode(ref.instance_path);for(const auto& p:local.occurrence_ids)path=path.child(p);
            highlights.insert({ref.owner_id,ref.semantic_key,path.encoded()});if(ref.semantic_key=="plane")highlights.insert({ref.owner_id,"border",path.encoded()});
            if(field==DerivedCopyDialog::path_field)
                for(const auto& piece:kernel::placement_route_pieces(viewer_->mesh().original_references.edges,
                        ref.owner_id,ref.semantic_key,path.encoded()))
                    highlights.insert({piece.edge->reference.owner_id,piece.edge->reference.semantic_key,piece.edge->reference.instance_path});
        }
        std::vector<kernel::ViewerEdge> source_inspection;
        bool inspecting_source=false;
        for(int row=0;row<static_cast<int>(dialog->derived_copy.source_ids.size());++row) {
            const int field=DerivedCopyDialog::first_source_field+row;
            const auto& source=dialog->derived_copy.source_ids[row];
            if(!dialog->inspected(field)||!sources.contains(source))continue;
            inspecting_source=true;
            const auto& source_edges=sources.at(source).geometry().edges;
            source_inspection.insert(source_inspection.end(),source_edges.begin(),
                source_edges.end());
        }
        if(inspecting_source) {
            std::erase_if(source_inspection,[](const auto& edge){return edge.parameter_seam||kernel::smooth_transition_junction(edge);});
            if(!prefix.empty())for(auto& edge:source_inspection)for(auto& point:edge.points)
                point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),assembly::InstancePath::decode(prefix),point);
        }
        // Authored preview keys intentionally differ from calculated topology.
        // Inspect that complete wire directly, rather than trying to find its
        // preview-only keys among later Boolean result fragments.
        if(dialog->active_input()>=0)dialog->request_input(dialog->active_input());
        else if(!pending_primitive_reference_index_) {
            feature_reference_pick_={};set_primitive_properties_dimension_selection();
            dialog->placement_entry_finished();
        }
        dialog->occurrences_changed();
        viewer_->set_container_inspection_wire(std::move(source_inspection));
        viewer_->set_constraint_reference_highlights({},std::move(highlights));
        if(inspecting||inspecting_source)feature_reference_end_=[this,dialog]{feature_reference_pick_={};feature_reference_end_={};dialog->end_input();dialog->changed();};
        // Placement confirmation consumes this completed overlay. Rebuilding
        // the unchanged base afterward would also invalidate fast Cancel.
        if(retained && ((retain_creation_scene&&retain_creation_scene()) ||
                (*retained_pattern_input&&(*retained_pattern_input)())))
            ++primitive_retained_preview_generation_;
    };
    // Release the Tree transaction before the final scene/Tree publication.
    // Otherwise that refresh still treats the closed dialog as an active edit
    // and omits Insert Here until the next unrelated refresh/regeneration.
    if(!choices.body_id.empty())track_tree_edit(dialog);
    connect(dialog,&QDialog::finished,this,[this,edit,retain_creation_scene,restore_edit_scene,
            retain_pattern_input,retained_pattern_input,retain_pattern_input_key,document_id,id]{
        const bool keep_pattern_input=retain_pattern_input&&restore_edit_scene&&
            *retained_pattern_input&&(*retained_pattern_input)();
        const auto input_presentation_current=[this,origins=visible_local_origin_ids_,
                occurrences=visible_occurrence_origin_paths_,inspection=construction_dimension_object_id_] {
            return visible_local_origin_ids_==origins&&visible_occurrence_origin_paths_==occurrences&&
                construction_dimension_object_id_==inspection;
        };
        if(keep_pattern_input)*retain_pattern_input_key=document_id+":pattern-input:"+id;
        auto retired_references=std::move(primitive_reference_geometry_);set_primitive_reference_geometry({});
        feature_reference_pick_={};feature_reference_end_={};pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
        primitive_reference_dialog_=nullptr;set_primitive_reference_geometry({});primitive_origin_preview_mesh_.reset();
        primitive_origin_preview_in_overlay_=false;viewer_->set_transient_context_mesh({});
        properties_dialog_=nullptr;properties_dialog_instance_path_.clear();primitive_parameter_owner_id_.clear();
        part_rollback_.reset();body_dialog_preview_.reset();body_dialog_context_.reset();body_dialog_step_id_.clear();derived_copy_assembly_preview_.reset();
        local_origin_selection_dialog_=nullptr;local_origin_selection_active_=false;visible_local_origin_ids_.clear();visible_occurrence_origin_paths_.clear();selectable_local_origin_container_ids_.clear();
        viewer_->set_transient_edges({});viewer_->set_container_inspection_wire({});viewer_->set_constraint_reference_highlights({},{});viewer_->set_candidate_filter({});viewer_->set_selection_contract({});viewer_->clear_selection();
        viewer_->set_command_snap_points({});
        viewer_->set_candidate_priority({});
        viewer_->set_original_container_selection(false);
        viewer_->set_editing_origin_visible(false);
        tree_->setProperty("commandSelectionActive",false);preserve_view_on_refresh_=true;refresh_tabs();
        refresh_scene({},true,restore_edit_scene?restore_edit_scene:retain_creation_scene);
        if(keep_pattern_input&&viewer_->has_retained_scene(*retain_pattern_input_key)&&
                current_assembly_reference_scene(workspace_,*viewer_,document_id)) {
            const auto* source=workspace_.open_assembly(document_id);
            const auto normal_scene_current=[this,document_id,identity=source->runtime_identity,
                    generation=source->session.data_generation(),publication=viewer_->base_mesh_revision(),
                    origins=visible_local_origin_ids_,occurrences=visible_occurrence_origin_paths_] {
                const auto* source=workspace_.open_assembly(document_id);
                return source&&source->runtime_identity==identity&&source->session.data_generation()==generation&&
                    current_assembly_reference_scene(workspace_,*viewer_,document_id)&&
                    viewer_->base_mesh_revision()==publication&&visible_local_origin_ids_==origins&&
                    visible_occurrence_origin_paths_==occurrences;
            };
            prepared_properties_input_=PreparedPropertiesInput{id,*retain_pattern_input_key,viewer_,
                normal_scene_current,input_presentation_current,{},PreparedPropertiesInput::Kind::Pattern};
        }
        retire_reference_geometry(std::move(retired_references));
    });
    dialog->edit_sketch=[this,dialog,edit](unsigned stage) {
        const auto& geometry=primitive_reference_geometry_;
        try {
            if(!dialog->path_mode()||dialog->derived_copy.path_sketch.empty())return;
            auto sketch=document::reframe_pattern_path_sketch(dialog->derived_copy,dialog->pending.id,dialog->pending.placement,geometry);
            sweep_profile_sketch_draft_=std::move(sketch);
            embedded_sketch_finished_=[this,dialog,stage](auto sketch) {
                viewer_->set_read_only_profile_context({});helical_sketch_context_.reset();
                properties_dialog_=dialog;primitive_reference_dialog_=dialog;dialog->set_sketch(stage,sketch);dialog->show();dialog->raise();
                preserve_view_on_refresh_=true;refresh_scene();dialog->changed();
            };
            feature_reference_pick_={};feature_reference_end_={};pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
            dialog->end_input();dialog->set_active_reference_index(std::nullopt);dialog->clear_reference_highlights();
            set_local_origin_selection_mode(false);local_origin_selection_dialog_=nullptr;primitive_reference_dialog_=nullptr;
            viewer_->set_constraint_reference_highlights({},{});primitive_origin_preview_mesh_.reset();parameter_dimension_preview_.reset();
            dialog->hide();properties_dialog_=nullptr;viewer_->set_command_snap_points({});viewer_->set_transient_edges({});viewer_->set_transient_labels({});viewer_->set_transient_points({});
            active_sketch_id_=sweep_profile_sketch_draft_->id;selected_sketch_id_=active_sketch_id_;
            clear_selected_sketch_geometry();viewer_->clear_selection();tree_->clearSelection();
            preserve_view_on_refresh_=true;refresh_scene();align_active_sketch_view();
            state_->setText(tr("Nakreslete geometrii a potom zvolte Dokončit skicu."));
        }catch(const std::exception& error){dialog->set_status(tr(error.what()));}
    };
    bind_local_origin_selection(dialog);dialog->show();
    profile_phase("callbacks and show");
    dialog->changed();
    profile_phase("initial preview");
    if(id.empty())start_primitive_reference_selection(0,true);
    profile_phase("selection setup");
}

bool AssemblyWorkspaceWindow::accept_derived_copy_tree_reference(QTreeWidgetItem* item) {
    auto* dialog=dynamic_cast<DerivedCopyDialog*>(properties_dialog_);if(!dialog||dialog->active_input()<0||!feature_reference_pick_)return false;
    viewer::ViewerCandidate candidate;candidate.instance_path=item->data(0,Qt::UserRole+1).toString().toStdString();
    candidate.owner_id=item->data(0,Qt::UserRole).toString().toStdString();const auto kind=item->data(0,Qt::UserRole+3).toString();
    if(kind=="assembly-frame"&&dialog->is_source_input(dialog->active_input())) {
        if(item->data(0,Qt::UserRole+2).toString().toStdString()!=workspace_.active_document_id()||
           candidate.instance_path!=workspace_.active_occurrence_path())return true;
        candidate.kind=viewer::CandidateKind::Container;
    } else if(dialog->is_source_input(dialog->active_input()))
        candidate.kind=candidate.instance_path.empty()?
            viewer::CandidateKind::Container:viewer::CandidateKind::Occurrence;
    else if(dialog->active_input()==DerivedCopyDialog::path_field) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());const auto* assembly=workspace_.open_assembly(workspace_.active_document_id());
        const auto* sketches=part?&part->session.document().sketches:assembly?&assembly->session.document().sketches:nullptr;
        if(!sketches)return true;
        const auto sketch=std::ranges::find_if(*sketches,[&](const auto& value){return value.id==candidate.owner_id||value.owner_container_id==candidate.owner_id;});
        if(sketch==sketches->end())return true;
        const auto found=std::ranges::find_if(primitive_reference_geometry_.edges,[&](const auto& edge){return edge.reference.owner_id==sketch->id&&!edge.construction&&kernel::is_placement_route_member(edge.reference.semantic_key);});
        if(found==primitive_reference_geometry_.edges.end())return true;
        candidate.kind=viewer::CandidateKind::Edge;candidate.geometry=viewer::CandidateGeometry::OriginalReference;
        candidate.owner_id=sketch->id;candidate.semantic_key=found->reference.semantic_key;
    }
    else {
        const bool axis=dialog->derived_copy.pattern&&dialog->active_input()!=DerivedCopyDialog::path_plane_field;
        candidate.kind=axis?viewer::CandidateKind::Axis:viewer::CandidateKind::Plane;candidate.geometry=viewer::CandidateGeometry::OriginalReference;
        if(kind=="origin-reference") {
            if(item->data(0,Qt::UserRole+6).isValid())candidate.owner_id=item->data(0,Qt::UserRole+6).toString().toStdString();
            candidate.semantic_key=item->data(0,Qt::UserRole+5).toString().toStdString();
        } else if(kind=="part-construction"||kind=="assembly-construction") {
            const auto* part=workspace_.open_part(workspace_.active_document_id());const auto* assembly=workspace_.open_assembly(workspace_.active_document_id());
            const auto* object=part?part->session.document().find_construction(candidate.owner_id):assembly?assembly->session.document().find_construction(candidate.owner_id):nullptr;
            if(object&&object->kind==(axis?document::ConstructionKind::Axis:document::ConstructionKind::Plane)){
                candidate.owner_id=object->entity_id;candidate.semantic_key=axis?"axis":"plane";}
        }
    }
    auto pick=feature_reference_pick_;pick(candidate);return true;
}

void AssemblyWorkspaceWindow::show_derived_source(const std::string& id,bool properties) {
    if(properties_dialog_)return;
    if(const auto* part=workspace_.open_part(workspace_.active_document_id())) {
        const auto& graph=part->session.document().body_history;auto source_id=id;const auto* body=graph.find(source_id);std::set<std::string> seen;
        while(body&&body->derived_copy&&seen.insert(body->scope.id).second) {
            source_id=document::primary_derived_copy_source(
                *body->derived_copy);body=graph.find(source_id);
        }
        while(const auto* feature=part->session.document().find_container(source_id)) {
            if(feature->feature_kind!=document::FeatureKind::DerivedCopy||!seen.insert(source_id).second)break;
            source_id=document::primary_derived_copy_source(
                feature->derived_copy);
        }
        if(const auto* feature=part->session.document().find_container(source_id)) {
            show_parameter_dimensions(feature->id);if(properties)show_primitive_properties(feature->feature_kind,feature->id);return;
        }
        if(graph.find_boolean(source_id)){if(properties)show_body_boolean_properties(source_id);return;}
        if(body) {
            for(auto entry=body->entries.rbegin();entry!=body->entries.rend();++entry)
                if(const auto* feature=part->session.document().find_container(entry->id);feature&&feature->feature_kind!=document::FeatureKind::Sketch) {
                    show_parameter_dimensions(feature->id);if(properties)show_primitive_properties(feature->feature_kind,feature->id);return;
                }
            if(properties)show_body_properties(body->scope.id);
        }
    } else if(const auto* assembly=workspace_.open_assembly(workspace_.active_document_id())) {
        if(const auto* source=assembly->session.document().derived_source(id)) {
            auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path()).child(source->occurrence_id);
            if(properties)show_component_properties(path.encoded());
            else {assembly_dimension_path_=path.encoded();update_assembly_dimension_visibility();}
        }
    }
}
} // namespace zima::app
