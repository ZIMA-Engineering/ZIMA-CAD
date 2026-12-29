#include "workspace_internal.hpp"
#include <zima/assembly/gear_alignment.hpp>
#include "../fem_condition_dialog.hpp"
#include "../confirmed_face_hit.hpp"
#include "../work_plane_selection.hpp"
#include "../construction_constraint_inputs.hpp"
#include "../visible_reference_selection.hpp"
#include "../derived_copy_dialog.hpp"
#include "../external_placement_entry.hpp"
#include "../feature_axis_input.hpp"
#include <zima/document/placement_surface.hpp>
#include <zima/document/placement_exact_surface.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/ui/equal_button_row.hpp>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <cstdio>

namespace zima::app {
using namespace workspace_detail;

namespace {
// Only choose a companion for the matching planar skin. Validation and
// confirmation still resolve the selected identity as an ordinary axis.
void choose_development_skin(document::ConstructionReference& axis,
        const std::vector<document::ConstructionReference>& previous,
        const kernel::ViewerReferenceGeometry& geometry) {
    if(!axis.semantic_key.starts_with("sheet-bend-line:from:")||axis.external_source||previous.empty())return;
    const auto key="sheet-opposite:"+axis.semantic_key;
    const auto opposite=std::ranges::find_if(geometry.axes,[&](const auto& a) {
        return a.reference.owner_id==axis.owner_id&&a.reference.instance_path==axis.instance_path&&
            a.reference.semantic_key==key;
    });
    if(opposite==geometry.axes.end())return;
    for(const auto& plane:previous) {
        if(plane.orientation_only||plane.offset!=0||plane.owner_id!=axis.owner_id||
                plane.instance_path!=axis.instance_path)continue;
        const auto face=std::ranges::find_if(geometry.triangle_references,[&](const auto& f) {
            return f.owner_id==plane.owner_id&&f.instance_path==plane.instance_path&&
                f.semantic_key==plane.semantic_key&&f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
        });
        if(face==geometry.triangle_references.end())continue;
        const auto& s=*face->surface;
        const auto p=opposite->point,d=opposite->direction,n=s.axis;
        const double gap=(p.x-s.origin.x)*n.x+(p.y-s.origin.y)*n.y+(p.z-s.origin.z)*n.z;
        if(std::abs(gap)<=1e-7&&std::abs(d.x*n.x+d.y*n.y+d.z*n.z)<=1e-9)
            axis.semantic_key=key;
        return;
    }
}

bool placement_reference_path_allowed(const assembly::InstancePath& path,
        const assembly::InstancePath& active,bool part) {
    // Reference entry consumes geometry without positioning its owner. An
    // Assembly may therefore reference any descendant while retaining its
    // complete occurrence path. Part-local entry stays within that exact Part;
    // explicit external-reference entry owns its separate dependency rules.
    return part ? path==active : path.occurrence_ids.size()>=active.occurrence_ids.size() &&
        std::equal(active.occurrence_ids.begin(),active.occurrence_ids.end(),path.occurrence_ids.begin());
}

std::string primitive_entry_frame_owner(const document::PartDocument* part,
        const PlacementReferenceDialog* dialog,const std::string& owner,const std::string& sketch_body) {
    if(!part||dynamic_cast<const BodyPropertiesDialog*>(dialog))return {};
    // Analysis scenes and their condition/object frames are already in Part
    // coordinates. An active analysis Body does not add a material Body frame.
    if(const auto* active=part->body_history.find(part->body_history.active_body_id());
            active&&active->kind()!=document::BodyKind::Material)return {};
    if(const auto* body=part->body_owner_for_object(owner))return body->scope.id;
    return sketch_body.empty()?part->body_history.active_body_id():sketch_body;
}

void order_whole_origin_rows(PlacementReferenceDialog* reference_dialog) {
    if(auto* dialog=dynamic_cast<QWidget*>(reference_dialog))
        for(auto* child:dialog->findChildren<QObject*>())
            if(auto* section=dynamic_cast<ui::ContainerPlacementSection*>(child))section->order_whole_origin_rows();
}
auto whole_origin_placement_scope(PlacementReferenceDialog* reference_dialog) {
    QPointer<QObject> placement;
    if (auto* dialog = dynamic_cast<QWidget*>(reference_dialog)) {
        for (auto* child : dialog->findChildren<QObject*>()) {
            if (!dynamic_cast<ui::ContainerPlacementSection*>(child)) continue;
            placement = child;
            break;
        }
    }
    const auto previous_entry = placement ? placement->property("wholeOriginEntry") : QVariant{};
    if (placement) placement->setProperty("wholeOriginEntry", true);
    return qScopeGuard([placement, previous_entry] {
        if (placement) placement->setProperty("wholeOriginEntry", previous_entry);
    });
}

class ReferencePickProfile {
    bool enabled_=qEnvironmentVariableIsSet("ZIMA_PROFILE_REFERENCE_PICK");
    QElapsedTimer timer_;
public:
    ReferencePickProfile(){if(enabled_)timer_.start();}
    void phase(const char* name) {
        if(!enabled_)return;
        const auto ns=timer_.nsecsElapsed();timer_.restart();
        if(ns>1000000)std::fprintf(stderr,"Reference pick %s: %.3f ms\n",name,ns/1.e6);
    }
};
document::ConstructionReference prepare_placement_pick(PlacementReferenceDialog* dialog,
        std::size_t index,document::ConstructionReference ref,
        const kernel::ViewerReferenceGeometry& geometry,const kernel::Vec3& origin,
        const std::optional<double>* cached_measurement=nullptr) {
    if(const auto* form=dynamic_cast<const PrimitivePropertiesDialog*>(dialog);form&&form->is_sheet_form())return ref;
    ref=dialog->prepare_reference_candidate(index,std::move(ref));
    const auto measured=cached_measurement?*cached_measurement:
        document::measure_placement_reference_offset(ref,geometry,origin);
    ref.measured_offset=measured;
    if(auto* widget=dynamic_cast<QWidget*>(dialog))
        for(auto* object:widget->findChildren<QObject*>())
            if(auto* section=dynamic_cast<ui::ContainerPlacementSection*>(object)) {
                ref=section->prepare_reference(index,std::move(ref));break;
            }
    if (!ref.use_angle) ref.measured_offset=measured;
    if (index==1 && !ref.orientation_only && !ref.use_angle) {
        const auto references=dialog->references_without(index);
        const auto anchor=std::ranges::find_if(geometry.points,[&](const auto& p) {
            return p.reference.owner_id==ref.owner_id && p.reference.semantic_key==ref.semantic_key &&
                p.reference.instance_path==ref.instance_path;
        });
        if (!references.empty() && anchor!=geometry.points.end()) {
            const auto& route=references.front();
            const auto pieces=document::placement_route_for_reference(route,geometry);
            if (const auto start=kernel::placement_route_span(pieces,anchor->position)) {
                ref.station_mode=document::PlacementStationMode::Distance;
                const auto current=kernel::placement_route_span(pieces,origin);
                const double delta=current ? current->start-start->start : 0.;
                ref.offset=start->closed && delta<0. ? delta+start->total : std::max(0.,delta);
                ref.supports_offset=true;
                ref.offset_locked=false;
                ref.orientation_role="position_only";
                ref.orientation_drives_rotation=false;
            }
        }
    }
    return ref;
}

std::optional<kernel::Vec3> picked_route_origin(const viewer::MeshView& view,
        const viewer::ViewerCandidate& offered, const document::ConstructionReference& reference,
        const kernel::ViewerReferenceGeometry& local_geometry) {
    const auto ray=view.ray_at(view.last_pointer_position());
    if (!ray) return {};
    const auto world=kernel::Vec3{ray->first.x+ray->second.x*offered.distance,
        ray->first.y+ray->second.y*offered.distance,ray->first.z+ray->second.z*offered.distance};
    const auto& edges=offered.geometry==viewer::CandidateGeometry::OriginalReference
        ? view.mesh().original_references.edges : view.mesh().edges;
    const auto scene=kernel::placement_route_pieces(edges,reference.owner_id,reference.semantic_key,offered.instance_path);
    const auto local=document::placement_route_for_reference(reference,local_geometry);
    double distance=std::numeric_limits<double>::infinity();
    std::optional<kernel::Vec3> hit;
    for (const auto& piece:scene) {
        const auto projected=piece.project(world);
        if (projected.squared_distance>=distance) continue;
        const auto normalized_key=[](const kernel::ViewerEdge& edge) {
            std::string_view key=edge.reference.semantic_key;
            if (key.starts_with(kernel::placement_evaluated_prefix))
                key.remove_prefix(kernel::placement_evaluated_prefix.size());
            return key;
        };
        const auto matching=std::ranges::find_if(local,[&](const auto& value) {
            return normalized_key(*value.edge)==normalized_key(*piece.edge);
        });
        if (matching==local.end()) continue;
        hit=matching->point(matching->reversed==piece.reversed ? projected.parameter : 1.-projected.parameter);
        distance=projected.squared_distance;
    }
    return hit;
}

bool sheet_reference_owner_available(
        const document::PartDocument& document,
        const PlacementReferenceDialog* dialog,std::size_t index,
        const std::string& candidate_owner) {
    const auto* sheet=dynamic_cast<const SketchPropertiesDialog*>(dialog);
    const auto* primitive=dynamic_cast<const PrimitivePropertiesDialog*>(dialog);
    const bool sheet_edge=(sheet&&sheet->is_sheet_edge_feature())||
        (primitive&&primitive->is_sheet_edge_feature());
    if(index!=0||!sheet_edge)return true;
    const auto* body=document.body_history.find(
        document.body_history.active_body_id());
    if(!body)return true;
    std::size_t insertion=std::min(body->cursor,body->entries.size());
    for(std::size_t row=0;row<body->entries.size();++row)
        if(dialog->owns_reference_owner(body->entries[row].id)) {
            insertion=row;break;
        }
    std::optional<std::size_t> conversion;
    for(std::size_t row=0;row<insertion;++row)
        if(const auto* feature=document.find_container(
                body->entries[row].id);feature&&
                feature->feature_kind==
                    document::FeatureKind::SheetFromBody)
            conversion=row;
    if(!conversion)return true;
    const auto* candidate_body=document.body_owner_for_object(
        candidate_owner);
    if(candidate_body!=body)return false;
    const auto candidate=std::ranges::find(body->entries,candidate_owner,
        &document::PartHistoryEntry::id);
    return candidate!=body->entries.end()&&
        static_cast<std::size_t>(candidate-body->entries.begin())>
            *conversion;
}
}

zima::assembly::MateReferenceKind AssemblyWorkspaceWindow::component_reference_kind(
    const zima::viewer::ViewerCandidate& candidate) const {
    // set_mesh advances this revision even when only source metadata changes.
    // Reuse the lookup across hover/entry and rebuild for the actual new packet.
    const auto revision=viewer_->base_mesh_revision();
    if(component_reference_kind_revision_!=revision) {
        component_reference_kind_index_.rebuild(viewer_->mesh().original_references);
        component_reference_kind_revision_=revision;
    }
    return component_reference_kind_index_.kind(placement_reference_source_candidate(candidate));
}

QString AssemblyWorkspaceWindow::placement_reference_hover_label(
    const zima::viewer::ViewerCandidate& offered) const {
    const auto candidate = placement_reference_source_candidate(offered);
    const auto& geometry = pending_component_placement_index_ ? viewer_->mesh().original_references : pending_construction_reference_index_
        ? construction_reference_geometry_ : primitive_reference_geometry_;
    const bool first_row = pending_construction_reference_index_==0 ||
        pending_primitive_reference_index_==0;
    const auto short_label = candidate.semantic_key.starts_with(kernel::placement_route_prefix)
        ? std::optional{tr("Celá dráha")}
        : first_row && kernel::is_placement_route_member(candidate.semantic_key)
            ? std::optional{tr("Dráha")}
            : reference_display_label(zima::kernel::EdgeReference{candidate.owner_id,
                  candidate.semantic_key, candidate.instance_path}, geometry);
    if (!short_label) return {};

    if(pending_component_placement_index_) {
        const auto* top=workspace_.open_assembly(workspace_.displayed_document_id());
        if(!top)return *short_label;
        auto source_id=top->session.document().document_id;
        auto source_file=top->path;
        QString name=QString::fromStdString(top->session.document().name);
        const auto path=assembly::InstancePath::decode(candidate.instance_path);
        const std::vector<assembly::OccurrenceSnapshot>* children=nullptr;
        for(const auto& id:path.occurrence_ids) {
            if(!children) {
                const auto* component=top->session.document().find_occurrence(id);
                if(!component)break;
                source_id=component->source_document_id;
                source_file=component->source_path.is_absolute()?component->source_path:source_file.parent_path()/component->source_path;
                name=QString::fromStdString(component->source_path.empty()?component->name:document::path_to_utf8(component->source_path.filename()));
                children=&component->nested_snapshot;
            } else {
                const auto child=std::ranges::find(*children,id,&assembly::OccurrenceSnapshot::occurrence_id);
                if(child==children->end())break;
                name=QString::fromStdString(child->name);source_id=child->source_document_id;
                source_file.clear();children=&child->children;
            }
        }
        const auto* open=workspace_.open_part(source_id);
        const auto* part=open?&open->session.document():source_file.empty()?nullptr:
            workspace_.cached_part_source_document(source_file,source_id);
        QString entity_name;
        if(part) {
            if(const auto* feature=part->find_container(candidate.owner_id))entity_name=QString::fromStdString(feature->name);
            else if(const auto* construction=part->find_construction(candidate.owner_id))entity_name=QString::fromStdString(construction->name);
        }
        QString entity=*short_label;
        if(candidate.semantic_key.starts_with("origin:plane:"))
            entity=tr("Rovina")+QStringLiteral(" (")+QString::fromStdString(candidate.semantic_key.substr(13)).toUpper()+')';
        else if(candidate.semantic_key.starts_with("origin:axis:"))
            entity=tr("Osa")+QStringLiteral(" (")+QString::fromStdString(candidate.semantic_key.substr(12)).toUpper()+')';
        else if(!entity_name.isEmpty())entity+=QStringLiteral(" (")+entity_name+')';
        return name+QStringLiteral(" — ")+entity;
    }

    std::string source_document_id = workspace_.active_document_id();
    QString document_label;
    if (!candidate.instance_path.empty() &&
        workspace_.open_assembly(workspace_.displayed_document_id())) {
        try {
            if (const auto address = workspace_.resolve_occurrence(
                    workspace_.displayed_document_id(),
                    zima::assembly::InstancePath::decode(
                        candidate.instance_path))) {
                source_document_id = address->source_document_id;
                if (const auto* owner = workspace_.open_assembly(
                        address->owner_assembly_document_id)) {
                    if (const auto* occurrence =
                            owner->session.document().find_occurrence(
                                address->occurrence_id)) {
                        document_label = QString::fromStdString(
                            occurrence->name);
                    }
                }
            }
        } catch (const std::invalid_argument&) {
            // The picker remains usable while a stale transient occurrence
            // path is being replaced; the stable geometry label is enough.
        }
    }

    QString feature_label;
    if (const auto* part = workspace_.open_part(source_document_id)) {
        if (document_label.isEmpty())
            document_label = QString::fromStdString(
                part->session.document().name);
        if (const auto* feature =
                part->session.document().find_container(candidate.owner_id)) {
            feature_label = QString::fromStdString(feature->name);
        } else if (const auto* construction =
                       part->session.document().find_construction(
                           candidate.owner_id)) {
            feature_label = QString::fromStdString(construction->name);
        } else if (const auto sketch = std::ranges::find(
                       part->session.document().sketches,
                       candidate.owner_id, &zima::sketcher::Sketch::id);
                   sketch != part->session.document().sketches.end()) {
            feature_label = QString::fromStdString(sketch->name);
        }
    } else if (const auto* assembly =
                   workspace_.open_assembly(source_document_id)) {
        if (document_label.isEmpty())
            document_label = QString::fromStdString(
                assembly->session.document().name);
        if (const auto* construction =
                assembly->session.document().find_construction(
                    candidate.owner_id)) {
            feature_label = QString::fromStdString(construction->name);
        } else if (const auto* feature =
                       assembly->session.document().find_cut(
                           candidate.owner_id)) {
            feature_label = QString::fromStdString(feature->definition.name);
        }
    }

    QStringList parts;
    if (!document_label.isEmpty()) parts.push_back(document_label);
    if (!feature_label.isEmpty() && feature_label != document_label)
        parts.push_back(feature_label);
    parts.push_back(*short_label);
    return parts.join(QStringLiteral(" — "));
}

void AssemblyWorkspaceWindow::end_placement_branch_selection() {
    if(!placement_branch_section_)return;
    placement_branch_section_->end_branch_entry();placement_branch_section_.clear();
    placement_branch_choices_.clear();placement_branch_picking_=false;
    viewer_->set_command_snap_points({});viewer_->clear_selection();
    if(primitive_reference_dialog_)set_primitive_properties_dimension_selection();
    else if(construction_reference_dialog_)set_construction_properties_dimension_selection();
}

void AssemblyWorkspaceWindow::show_placement_branches(zima::ui::ContainerPlacementSection* section,
        QDialog* dialog,bool picking) {
    const bool inspected=section->branch_inspected();
    if(placement_branch_section_!=section || placement_branch_picking_)end_placement_branch_selection();
    else {placement_branch_section_.clear();viewer_->set_command_snap_points({});}
    if(!picking && !inspected)return;
    if(!picking)section->set_branch_inspected(true);
    if(picking) {
        static_cast<void>(finish_active_reference_selection());
        section->set_branch_entry_active(true);
    }
    placement_branch_section_=section;placement_branch_picking_=picking;
    placement_branch_choices_=section->solution_branches();
    std::vector<kernel::ViewerPoint> points;
    const auto current=section->references();
    const auto current_placement=section->numeric_placement();
    for(std::size_t i=0;i<placement_branch_choices_.size();++i) {
        const auto& p=placement_branch_choices_[i];
        const bool selected=(std::ranges::none_of(p.references,[](const auto& ref){return ref.solution_branch!=0;}) &&
            std::hypot(p.x-current_placement.x,p.y-current_placement.y,p.z-current_placement.z)<1e-6) || std::ranges::any_of(p.references,[&](const auto& ref) {
            return ref.solution_branch && std::ranges::any_of(current,[&](const auto& stored) {
                return stored.owner_id==ref.owner_id && stored.semantic_key==ref.semantic_key &&
                    stored.instance_path==ref.instance_path && stored.solution_branch==ref.solution_branch;
            });
        });
        if(!picking && !selected)continue;
        kernel::Vec3 point{p.x,p.y,p.z};
        if(dialog==dynamic_cast<QDialog*>(primitive_reference_dialog_)) {
            if(const auto* part=workspace_.open_part(workspace_.active_document_id());part && body_dialog_step_id_.empty()) {
                const auto& doc=part->session.document();
                const auto* body=doc.body_owner_for_object(primitive_parameter_owner_id_);
                if(!body)body=doc.body_history.find(sketch_properties_body_id_.empty()?doc.body_history.active_body_id():sketch_properties_body_id_);
                if(body)point=container_dimension_frame(body->scope.placement).point(point);
            }
        }
        const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
        if(!path.occurrence_ids.empty())point=workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,point);
        kernel::ViewerPoint marker{point,{"placement-solution-branch",std::to_string(i),{}}};
        marker.construction=selected;points.push_back(std::move(marker));
    }
    viewer_->set_command_snap_points(std::move(points),true);
    if(picking) {
        tree_->setProperty("commandSelectionActive",true);
        viewer_->set_selection_contract({viewer::CandidateKind::Vertex});
        viewer_->set_candidate_filter([](const auto& c){return c.owner_id=="placement-solution-branch";});
    }
}

bool AssemblyWorkspaceWindow::accept_placement_branch(const viewer::ViewerCandidate& candidate) {
    if(!placement_branch_picking_ || !placement_branch_section_)return false;
    if(candidate.owner_id!="placement-solution-branch")return true;
    std::size_t index=0;
    while(index<placement_branch_choices_.size() && candidate.semantic_key!=std::to_string(index))++index;
    if(index==placement_branch_choices_.size())return true;
    auto* section=placement_branch_section_.data();const auto chosen=placement_branch_choices_[index];
    end_placement_branch_selection();section->select_solution_branch(chosen);
    if(primitive_reference_dialog_)set_primitive_properties_dimension_selection();
    else if(construction_reference_dialog_)set_construction_properties_dimension_selection();
    return true;
}

bool AssemblyWorkspaceWindow::finish_active_reference_selection() {
    if(component_placement_dialog_&&local_origin_selection_active_)set_local_origin_selection_mode(false);
    end_placement_branch_selection();
    if(feature_reference_end_&&properties_dialog_){auto end=feature_reference_end_;end();return true;}
    if (shaft_thread_dialog_ != nullptr) { shaft_thread_dialog_->end_reference_entry();return true; }
    if (finish_drill_point_face_selection()) return true;
    if (finish_shell_face_selection()) return true;
    const bool handled = extrusion_target_dialog_ != nullptr ||
        sheet_profile_target_dialog_ != nullptr ||
        primitive_reference_dialog_ != nullptr ||
        construction_reference_dialog_ != nullptr ||
        component_placement_dialog_ != nullptr || curve_axis_dialog_ != nullptr;
    if (!handled) return false;

    if (extrusion_target_dialog_ != nullptr)
        extrusion_target_dialog_->finish_extrusion_target_entry(true);
    extrusion_target_dialog_ = nullptr;
    extrusion_target_assembly_cut_ = false;
    if(sheet_profile_target_dialog_!=nullptr)
        sheet_profile_target_dialog_->finish_sheet_profile_target_entry();
    sheet_profile_target_dialog_=nullptr;
    sheet_profile_target_frame_.reset();

    pending_primitive_reference_index_.reset();
    primitive_reference_auto_advance_ = false;
    if (primitive_reference_dialog_ != nullptr) {
        primitive_reference_dialog_->set_active_reference_index(std::nullopt);
        primitive_reference_dialog_->clear_reference_highlights();
    }

    pending_construction_reference_index_.reset();
    construction_reference_auto_advance_ = false;
    if (construction_reference_dialog_ != nullptr) {
        construction_reference_dialog_->set_active_reference_index(std::nullopt);
        construction_reference_dialog_->clear_reference_highlights();
    }
    if (curve_axis_dialog_ != nullptr) {
        curve_axis_dialog_->set_curve_axis_active(std::nullopt);
    }
    pending_curve_axis_index_.reset();
    curve_axis_dialog_ = nullptr;

    pending_component_placement_index_.reset();
    component_placement_auto_advance_ = false;
    if (component_placement_dialog_ != nullptr) {
        component_placement_dialog_->set_active_reference_cell(std::nullopt);
        component_placement_dialog_->clear_reference_highlights();
    }

    if (primitive_reference_dialog_ != nullptr) {
        set_primitive_properties_dimension_selection();
    } else if (construction_reference_dialog_ != nullptr) {
        set_construction_properties_dimension_selection();
    } else {
        tree_->setProperty("commandSelectionActive", false);
        viewer_->clear_selection();
        viewer_->set_selection_contract({});
        viewer_->set_candidate_filter([](const auto&) { return false; });
    }
    viewer_->set_constraint_reference_highlights({}, {});
    state_->setText(tr("Zadávání referencí ukončeno."));
    return true;
}

void AssemblyWorkspaceWindow::set_construction_properties_dimension_selection() {
    tree_->setProperty("commandSelectionActive", false);
    viewer_->clear_selection();
    // All construction parameter dimensions edit the corresponding live field.
    // This contract offers annotations only, never placement references.
    viewer_->set_selection_contract({zima::viewer::CandidateKind::Dimension});
    viewer_->set_candidate_filter([this](const auto& candidate) {
        return construction_reference_dialog_ != nullptr &&
            candidate.kind == zima::viewer::CandidateKind::Dimension &&
            ((candidate.semantic_key.starts_with("parameter:") &&
              construction_reference_dialog_->owns_reference_owner(candidate.owner_id)) ||
             ((candidate.semantic_key.starts_with("dimension:")||candidate.semantic_key.starts_with("corner_dimension:")) &&
              std::ranges::any_of(viewer_->mesh().dimensions,[&](const auto& dimension){return dimension.reference.owner_id==candidate.owner_id&&dimension.reference.semantic_key==candidate.semantic_key;})));
    });
}

void AssemblyWorkspaceWindow::set_primitive_properties_dimension_selection() {
    tree_->setProperty("commandSelectionActive", false);
    viewer_->set_original_face_selection(false);
    viewer_->clear_selection();
    if (primitive_reference_dialog_ == nullptr ||
        primitive_parameter_owner_id_.empty()) {
        viewer_->set_selection_contract({});
        viewer_->set_candidate_filter([](const auto&) { return false; });
        return;
    }
    const auto owner_id = primitive_parameter_owner_id_;
    std::set<std::pair<std::string,std::string>> sketches;
    for(const auto& dimension:viewer_->mesh().dimensions)if(dimension.reference.semantic_key.starts_with("dimension:")||dimension.reference.semantic_key.starts_with("corner_dimension:"))
        sketches.emplace(dimension.reference.owner_id,dimension.reference.semantic_key);
    viewer_->set_selection_contract(
        {zima::viewer::CandidateKind::Dimension});
    // A confirmed annotation stays selected while the pointer travels to its
    // grips. Advancing on hover belongs to reference entry, not dimension editing.
    viewer_->set_candidate_filter(
        [owner_id,sketches](const zima::viewer::ViewerCandidate& candidate) {
            return candidate.kind ==
                    zima::viewer::CandidateKind::Dimension &&
                ((candidate.owner_id == owner_id &&
                 (candidate.semantic_key.starts_with("parameter:") ||
                  candidate.semantic_key.starts_with("measurement:"))) ||
                 sketches.contains({candidate.owner_id,candidate.semantic_key}));
        }, false);
}

bool AssemblyWorkspaceWindow::placement_origin_allowed(const std::string& owner_id) const {
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    if (!part || section_dialog_ || dynamic_cast<BodyPropertiesDialog*>(primitive_reference_dialog_) ||
            dynamic_cast<FemConditionDialog*>(primitive_reference_dialog_)) return true;
    const auto& document = part->session.document();
    const bool body_feature = !document.body_history.active_body_id().empty() ||
        document.body_owner_for_object(primitive_parameter_owner_id_) ||
        document.body_owner_for_object(construction_dimension_object_id_);
    return !body_feature || owner_id != document.document_id + ":origin";
}

zima::kernel::ViewerMesh AssemblyWorkspaceWindow::active_part_origins(
        const zima::document::PartDocument& document) const {
    zima::kernel::ViewerMesh result;
    const auto& active = document.body_history.active_body_id();
    const auto* sketch = active_sketch();
    const bool owned_sketch = sketch && !sketch->owner_container_id.empty();
    const auto* editing_body = owned_sketch ? sketch_body(*sketch) : nullptr;
    const zima::document::HistoryContainer* sketch_owner = owned_sketch
        ? document.find_container(sketch->owner_container_id) : nullptr;
    const bool draft_origin = owned_sketch && sweep_profile_sketch_draft_ &&
        sweep_profile_sketch_draft_->id == sketch->id && tree_edit_dialog_ &&
        tree_edit_sketch_container_ && tree_edit_sketch_container_->id == sketch->owner_container_id &&
        tree_edit_sketch_container_->feature_kind == zima::document::FeatureKind::Sketch;
    const bool pending_origin = !sketch_owner && owned_sketch && pending_profile_feature_ &&
        pending_profile_feature_->id == sketch->owner_container_id;
    if (draft_origin) sketch_owner = &*tree_edit_sketch_container_;
    else if (pending_origin) sketch_owner = &*pending_profile_feature_;
    const bool placed_sketch = sketch_owner &&
        !sketch_owner->placement.references.empty();
    if (owned_sketch) {
        const auto& owner_id = sketch->owner_container_id;
        if (draft_origin || pending_origin) {
            zima::document::PartDocument carrier;
            carrier.history.push_back(*sketch_owner);
            auto pending = local_origin_display_mesh(
                carrier.history_origin_reference_geometry_before({}), {owner_id + ":origin"});
            if (const auto* body = sketch_body(*sketch))
                pending = document.place_body_mesh(std::move(pending), body->scope.id);
            append_mesh(result, std::move(pending));
        } else {
            append_mesh(result, local_origin_display_mesh(
                document.history_origin_reference_geometry_before({}), {owner_id + ":origin"}));
        }
    }
    if (!owned_sketch && (active.empty() || section_dialog_ || dynamic_cast<BodyPropertiesDialog*>(primitive_reference_dialog_))) {
        auto origin = document.origin_viewer_mesh();
        // Presentation extents only. Frame coordinates and persisted identities
        // remain unchanged; Body and container origins keep their existing size.
        const auto scale = [](auto& point) { point.x *= 1.25; point.y *= 1.25; point.z *= 1.25; };
        for (auto& edge : origin.edges) for (auto& point : edge.points) scale(point);
        for (auto& axis : origin.axes) axis.display_length *= 1.25;
        for (auto& point : origin.original_references.vertices) scale(point);
        for (auto& axis : origin.original_references.axes) axis.display_length *= 1.25;
        append_mesh(result, std::move(origin));
    }
    const auto& source = body_dialog_preview_ ? *body_dialog_preview_ : document;
    for (const auto& body : source.body_history.bodies()) {
        const auto& id = body.scope.id;
        // A standalone Sketch uses its owning Body frame. Once its container
        // has placement references, the container Origin is the actual work
        // frame and must not be obscured by a coincident Body Origin.
        const bool owns_active_unplaced_sketch = !placed_sketch && editing_body &&
            id == editing_body->scope.id;
        if (((owned_sketch && !owns_active_unplaced_sketch) ||
             (!owned_sketch && id != active && id != body_dialog_step_id_)) &&
            !visible_local_origin_ids_.contains(id + ":origin")) continue;
        append_mesh(result, source.place_body_mesh(
            source.body_document(id).origin_viewer_mesh(), id));
    }
    return result;
}

zima::kernel::ViewerMesh AssemblyWorkspaceWindow::selected_container_origins(
    const zima::document::PartDocument& document) const {
    return local_origin_display_mesh(
        document.history_origin_reference_geometry_before({}), visible_local_origin_ids_);
}

void AssemblyWorkspaceWindow::bind_local_origin_selection(QDialog* dialog) {
    if(auto* profile=dynamic_cast<PrimitivePropertiesDialog*>(dialog);profile&&profile->rotation_axis_input(0)&&
            !profile->property("rotationAxisBound").toBool()) {
        profile->setProperty("rotationAxisBound",true);
        const QPointer<PrimitivePropertiesDialog> guard(profile);
        profile->resolve_rotation_axis_preview=[this,guard](document::HistoryContainer& pending) {
            if(!guard)return;
            std::vector<document::ConstructionReference> refs;
            for(const auto& side:pending.feature.sides)if(side.rotation_axis)refs.push_back(side.rotation_axis->reference);
            if(refs.empty())return;
            const auto* open=workspace_.open_part(workspace_.active_document_id());
            const auto* part=open?&open->session.document():nullptr;
            const auto frame_owner=primitive_entry_frame_owner(part,guard.data(),primitive_parameter_owner_id_,sketch_properties_body_id_);
            const auto geometry=select_placement_entry_geometry(*primitive_reference_index(),refs,part,frame_owner,
                external_placement_entry_frame(guard.data()));
            document::PartDocument::resolve_feature_rotation_axes(pending,geometry);
        };
        for(std::size_t side=0;side<2;++side) {
            auto* input=profile->rotation_axis_input(side);
            input->on_pick([this,guard,input,side] {
                if(!guard||properties_dialog_!=guard.data())return;
                static_cast<void>(finish_active_reference_selection());
                input->begin_entry(false);tree_->setProperty("commandSelectionActive",true);
                enable_visible_reference_selection(*viewer_);viewer_->set_original_face_selection(true);
                viewer_->set_selection_contract({viewer::CandidateKind::Axis,viewer::CandidateKind::SketchAxis,
                    viewer::CandidateKind::Edge,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve,viewer::CandidateKind::Face});
                const auto resolve=[this,guard,side](const viewer::ViewerCandidate& offered)->std::optional<document::FeatureRotationAxis> {
                    if(!guard)return {};
                    const auto candidate=placement_reference_source_candidate(offered);
                    if(candidate.instance_path==properties_dialog_instance_path_&&guard->owns_reference_owner(candidate.owner_id))return {};
                    try {
                        const auto ref=placement_entry_reference(workspace_,guard.data(),viewer_->base_mesh_revision(),
                            {candidate.instance_path,candidate.owner_id,candidate.semantic_key});
                        if(!ref)return {};
                        auto pending=guard->pending_value();
                        pending.feature.sides[side].rotation_axis=document::FeatureRotationAxis{*ref};
                        guard->resolve_rotation_axis_preview(pending);
                        const auto& axis=pending.feature.sides[side].rotation_axis;
                        return axis&&axis->available?axis:std::nullopt;
                    }catch(const std::exception&){return {};}
                };
                viewer_->set_candidate_filter([resolve](const auto& candidate){return resolve(candidate).has_value();});
                const auto finish=[this,guard,input] {
                    feature_reference_pick_={};feature_reference_end_={};
                    if(!guard)return;
                    input->finish_entry();set_primitive_properties_dimension_selection();
                };
                feature_reference_end_=finish;
                feature_reference_pick_=[this,guard,input,resolve,finish](const auto& candidate) {
                    if(!guard)return;
                    if(auto axis=resolve(candidate)) {
                        const auto label=placement_reference_hover_label(candidate);
                        finish();input->assign(std::move(*axis),label);viewer_->clear_selection();
                    }
                };
            });
            connect(dialog,&QDialog::finished,input,[this,input] {
                if(input->active()){feature_reference_pick_={};feature_reference_end_={};input->finish_entry(true);}
            });
        }
    }
    // Picking an owned datum selects the same local plane as XY/XZ/YZ.
    // It must never create a self-referencing placement constraint. External
    // supports continue through the command's established validation/solver.
    if(auto* reference_dialog=dynamic_cast<PlacementReferenceDialog*>(dialog))
        for(auto* widget:dialog->findChildren<QWidget*>()) {
            auto* selector=dynamic_cast<WorkPlaneSelector*>(widget);
            if(!selector||(selector->combo->findText(QStringLiteral("XY"))<0&&
                    selector->combo->findData(QStringLiteral("xy"))<0)||
                    selector->property("localPlaneBound").toBool())continue;
            selector->setProperty("localPlaneBound",true);
            const auto request=selector->request;
            const QPointer<QDialog> guard(dialog);
            selector->request=[this,guard,selector,reference_dialog,request] {
                if(!guard||properties_dialog_!=guard.data())return;
                static_cast<void>(finish_active_reference_selection());
                if(request)request();
                const auto previous_filter=viewer_->candidate_filter();
                const auto previous_pick=feature_reference_pick_;
                const auto previous_end=feature_reference_end_;
                auto* profile=dynamic_cast<PrimitivePropertiesDialog*>(guard.data());
                const bool sketch_input=profile&&profile->profile_source_candidate&&
                    profile->pending_value().feature.uses_sketch();
                const auto accepts_sketch=[guard,profile,sketch_input](const auto& candidate) {
                    return guard&&sketch_input&&profile->profile_source_candidate(candidate,false);
                };
                const auto construction_index=pending_construction_reference_index_;
                // Construction entry normally precedes feature callbacks in the
                // dispatcher. Preserve its index for the external-support route.
                pending_construction_reference_index_.reset();
                reference_dialog->set_active_reference_index(std::nullopt);
                const auto local_index=[guard,selector,reference_dialog,path=properties_dialog_instance_path_](const viewer::ViewerCandidate& candidate) {
                    if(!guard||candidate.instance_path!=path||candidate.kind!=viewer::CandidateKind::Plane||
                            !candidate.semantic_key.starts_with("origin:plane:"))return -1;
                    auto owner=candidate.owner_id;
                    const bool owned=reference_dialog->owns_reference_owner(owner)||
                        (owner.ends_with(":origin")&&reference_dialog->owns_reference_owner(owner.substr(0,owner.size()-7)));
                    if(!owned)return -1;
                    const auto key=QString::fromStdString(candidate.semantic_key.substr(13));
                    // Construction Plane uses semantic item data and localized
                    // labels; profile dialogs use the short literal XY/XZ/YZ.
                    const int by_key=selector->combo->findData(key);
                    return by_key>=0?by_key:selector->combo->findText(key.toUpper(),Qt::MatchExactly);
                };
                const auto finish=[this,guard,selector,previous_end,sketch_input] {
                    selector->set_entry_active(false);
                    if(sketch_input)viewer_->set_original_container_selection(false);
                    feature_reference_pick_={};feature_reference_end_={};
                    if(!guard)return;
                    if(previous_end)previous_end();
                    else static_cast<void>(finish_active_reference_selection());
                };
                selector->set_entry_active(true);tree_->setProperty("commandSelectionActive",true);
                auto kinds=std::vector{viewer::CandidateKind::Plane,viewer::CandidateKind::Face};
                if(sketch_input) {
                    kinds.insert(kinds.end(),{viewer::CandidateKind::Container,viewer::CandidateKind::SketchSegment,viewer::CandidateKind::SketchCurve});
                    viewer_->set_original_container_selection(true);
                }
                viewer_->set_selection_contract(std::move(kinds));
                viewer_->set_candidate_filter([local_index,previous_filter,accepts_sketch](const auto& candidate) {
                    return accepts_sketch(candidate)||local_index(candidate)>=0||(previous_filter&&previous_filter(candidate));
                });
                feature_reference_end_=finish;
                feature_reference_pick_=[this,guard,selector,local_index,previous_filter,previous_pick,previous_end,construction_index,finish,accepts_sketch,profile,sketch_input](const auto& candidate) {
                    if(!guard)return;
                    if(accepts_sketch(candidate)) {
                        if(profile->profile_source_candidate(candidate,true)){finish();viewer_->clear_selection();}
                        return;
                    }
                    if(const int index=local_index(candidate);index>=0) {
                        finish();selector->combo->setCurrentIndex(index);viewer_->clear_selection();return;
                    }
                    if(!previous_filter||!previous_filter(candidate))return;
                    selector->set_entry_active(false);
                    if(sketch_input)viewer_->set_original_container_selection(false);
                    feature_reference_pick_=previous_pick;feature_reference_end_=previous_end;
                    pending_construction_reference_index_=construction_index;
                    if(previous_pick)previous_pick(candidate);
                    else if(construction_index)accept_construction_reference(candidate,true);
                    else accept_primitive_reference(candidate,true);
                };
            };
            connect(selector->combo,&QComboBox::currentIndexChanged,selector,[this,selector] {
                if(selector->entry_active)static_cast<void>(finish_active_reference_selection());
            });
            connect(dialog,&QDialog::finished,selector,[this,selector] {
                if(selector->entry_active) {
                    selector->set_entry_active(false);feature_reference_pick_={};feature_reference_end_={};
                }
            });
        }
    for (auto* object : dialog->findChildren<QObject*>()) {
        if (auto* section = dynamic_cast<zima::ui::ContainerPlacementSection*>(object)) {
            section->set_branch_geometry_resolver([this,dialog]() -> const kernel::ViewerReferenceGeometry& {
                if(const auto inputs=dialog->property("constructionConstraintInputs")
                        .value<std::shared_ptr<const ConstructionConstraintInputs>>())return inputs->geometry;
                return dialog==dynamic_cast<QDialog*>(construction_reference_dialog_)
                    ? construction_reference_geometry_:primitive_placement_geometry();
            });
            if(workspace_.open_part(workspace_.active_document_id()) &&
                    !dialog->property("placementOriginDragBound").toBool()) {
                dialog->setProperty("placementOriginDragBound",true);
                const QPointer<QDialog> guarded_dialog(dialog);
                const QPointer<ui::ContainerPlacementSection> guarded_section(section);
                const auto frame=[this,dialog] {
                    auto placement=document::Placement{};
                    if(const auto* part=workspace_.open_part(workspace_.active_document_id());part&&body_dialog_step_id_.empty()) {
                        const auto& doc=part->session.document();
                        const auto* construction=dynamic_cast<const ConstructionPropertiesDialog*>(dialog);
                        const auto owner=construction?construction->construction_id():primitive_parameter_owner_id_;
                        const auto* body=doc.body_owner_for_object(owner);
                        if(!body)body=doc.body_history.find(sketch_properties_body_id_.empty()?doc.body_history.active_body_id():sketch_properties_body_id_);
                        if(body)placement=body->scope.placement;
                    }
                    return container_dimension_frame(placement);
                };
                const auto scene_point=[this,frame](kernel::Vec3 point) {
                    point=frame().point(point);
                    const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
                    return path.occurrence_ids.empty()?point:workspace_.occurrence_point_to_scene(workspace_.displayed_document_id(),path,point);
                };
                const auto local_ray=[this,frame](kernel::Vec3 origin,kernel::Vec3 direction) {
                    const auto ray=active_part_local_ray(origin,direction);const auto basis=frame();
                    return std::pair{basis.inverse_point(ray.first),basis.inverse_vector(ray.second)};
                };
                struct DragPlane {kernel::Vec3 origin,normal,hit;};
                const auto drag=std::make_shared<DragPlane>();
                const auto hit=[](kernel::Vec3 origin,kernel::Vec3 direction,const DragPlane& plane)->std::optional<kernel::Vec3> {
                    const auto& n=plane.normal;const double d=n.x*direction.x+n.y*direction.y+n.z*direction.z;
                    if(std::abs(d)<1e-12)return {};
                    const double t=((plane.origin.x-origin.x)*n.x+(plane.origin.y-origin.y)*n.y+(plane.origin.z-origin.z)*n.z)/d;
                    return kernel::Vec3{origin.x+t*direction.x,origin.y+t*direction.y,origin.z+t*direction.z};
                };
                viewer_->set_placement_origin_callbacks(
                    [this,guarded_dialog,guarded_section,scene_point]()->std::optional<kernel::Vec3> {
                        if(!guarded_dialog||!guarded_dialog->isVisible()||!guarded_section||properties_dialog_!=guarded_dialog.data()||!active_sketch_id_.empty())return {};
                        return scene_point(guarded_section->resolved_origin());
                    },
                    [this,guarded_section,local_ray,drag,hit](kernel::Vec3 origin,kernel::Vec3 direction) {
                        if(!guarded_section)return false;
                        const auto ray=local_ray(origin,direction);drag->origin=guarded_section->resolved_origin();drag->normal=ray.second;
                        const auto start=hit(ray.first,ray.second,*drag);if(!start||!guarded_section->begin_origin_drag())return false;
                        drag->hit=*start;static_cast<void>(finish_active_reference_selection());return true;
                    },
                    [guarded_section,local_ray,drag,hit](kernel::Vec3 origin,kernel::Vec3 direction) {
                        if(!guarded_section)return;const auto ray=local_ray(origin,direction);
                        if(const auto point=hit(ray.first,ray.second,*drag))guarded_section->update_origin_drag({
                            drag->origin.x+point->x-drag->hit.x,drag->origin.y+point->y-drag->hit.y,drag->origin.z+point->z-drag->hit.z});
                    },
                    [guarded_section](bool cancel){if(guarded_section)guarded_section->end_origin_drag(cancel);});
                connect(dialog,&QDialog::finished,this,[this]{viewer_->set_placement_origin_callbacks({},{},{},{});});
                // QPointer guards make destruction safe. Do not let a deferred
                // deletion clear callbacks already installed by the next dialog.
            }
            section->set_branch_request_callback([this,section,dialog](bool picking) {
                show_placement_branches(section,dialog,picking);
            });
            connect(dialog,&QDialog::finished,this,[this,section] {
                if(placement_branch_section_==section)end_placement_branch_selection();
            });
            section->set_surface_resolver([this,dialog](const auto& reference) {
                return zima::document::placement_surface(reference,
                    dialog==dynamic_cast<QDialog*>(construction_reference_dialog_)
                        ? construction_reference_geometry_:primitive_placement_geometry());
            });
            section->set_reference_label_resolver([this, dialog](const auto& reference) {
                ReferencePickProfile profile;
                auto result=reference_display_label(reference,
                    dialog == dynamic_cast<QDialog*>(construction_reference_dialog_)
                        ? construction_reference_geometry_ : primitive_reference_geometry_);
                profile.phase("reference display label");
                return result;
            });
        }
    }
    auto* properties = dynamic_cast<zima::ui::PropertiesSubWindow*>(dialog);
    if (!properties || dialog->property("originSelectionBound").toBool()) return;
    dialog->setProperty("originSelectionBound", true);
    auto* button = properties->ensure_origin_selection_button();
    if (dynamic_cast<PlacementReferenceDialog*>(dialog)) {
        auto* default_button = new QPushButton(tr("Default Origin"), dialog);
        default_button->setObjectName("containerDefaultOriginButton");
        default_button->setAutoDefault(false);
        default_button->setToolTip(tr("Použít celý Počátek nadřazeného kontejneru nebo tělesa"));
        const auto insert = [&](const auto& self, QLayout* layout) -> bool {
            if (auto* row = dynamic_cast<QHBoxLayout*>(layout)) {
                const int index = row->indexOf(button);
                if (index >= 0) {
                    row->insertWidget(index, default_button);
                    if(row->objectName()=="containerPlacementActionRow")zima::ui::equalize_button_row(row);
                    return true;
                }
            }
            for (int i = 0; i < layout->count(); ++i)
                if (auto* child = layout->itemAt(i)->layout(); child && self(self, child)) return true;
            return false;
        };
        insert(insert, properties->content_layout());
        // Presentation and activation consume the same existing parent lookup.
        const auto default_origin = [this, dialog]() -> QTreeWidgetItem* {
            std::string edited_id = primitive_parameter_owner_id_;
            std::string parent_id;
            if (auto* construction = dynamic_cast<ConstructionPropertiesDialog*>(dialog)) {
                if (construction->is_sweep()) edited_id = construction->pending_sweep_value().id;
                else {
                    edited_id = construction->construction_id();
                    parent_id = construction->pending_value().parent_construction_id;
                }
            } else if (auto* sketch = dynamic_cast<SketchPropertiesDialog*>(dialog)) {
                const auto pending=sketch->pending_value().first;
                // Placement belongs to the owning history container. Starting
                // at its Sketch row would select that same container's own
                // Origin rather than the parent frame (also true for Flat).
                edited_id=pending.owner_container_id.empty()?pending.id:pending.owner_container_id;
            }
            const auto path = workspace_.active_occurrence_path();
            const auto origin_child = [&](QTreeWidgetItem* row) -> QTreeWidgetItem* {
                for (int i = 0; i < row->childCount(); ++i) {
                    auto* child = row->child(i);
                    const auto kind = child->data(0, Qt::UserRole + 3).toString();
                    if (kind == "document-origin" || kind == "construction-origin") return child;
                }
                return nullptr;
            };
            QTreeWidgetItem* origin = nullptr;
            // The Tree already owns the actual nested editing hierarchy and
            // complete Origin data, including pending parent containers.
            for (QTreeWidgetItemIterator it(tree_); *it && !origin; ++it) {
                auto* row = *it;
                if (row->data(0, Qt::UserRole + 1).toString().toStdString() != path) continue;
                const auto id = row->data(0, Qt::UserRole).toString().toStdString();
                if (!parent_id.empty() && id == parent_id) origin = origin_child(row);
                if (parent_id.empty() && id == edited_id)
                    for (auto* parent = row->parent(); parent && !origin; parent = parent->parent())
                        origin = origin_child(parent);
            }
            if (!origin && !parent_id.empty()) return nullptr;
            if (!origin) {
                std::string origin_id;
                if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
                    const auto& doc = part->session.document();
                    const auto* body = doc.body_owner_for_object(edited_id);
                    if (!body) body = doc.body_history.find(sketch_properties_body_id_.empty()
                        ? doc.body_history.active_body_id() : sketch_properties_body_id_);
                    origin_id = dynamic_cast<BodyPropertiesDialog*>(dialog) || !body
                        ? doc.document_id + ":origin" : body->origin().id;
                } else if (const auto* assembly = workspace_.open_assembly(workspace_.active_document_id()))
                    origin_id = assembly->session.document().document_id + ":origin";
                for (QTreeWidgetItemIterator it(tree_); *it; ++it)
                    if ((*it)->data(0, Qt::UserRole).toString().toStdString() == origin_id &&
                        (*it)->data(0, Qt::UserRole + 1).toString().toStdString() == path) { origin = *it; break; }
            }
            return origin;
        };
        default_button->setIcon(resource_icon("origin-document"));
        default_button->setIconSize(QSize(18,18));
        const auto update_default_icon=[default_button,default_origin] {
            if(const auto* origin=default_origin())default_button->setIcon(origin->icon(0));
        };
        update_default_icon();
        // New/owned containers publish their pending Tree rows later in setup.
        QTimer::singleShot(0,dialog,update_default_icon);
        connect(default_button, &QPushButton::clicked, this, [this, dialog, default_origin] {
            auto* placement = dynamic_cast<PlacementReferenceDialog*>(dialog);
            if (!placement) return;
            auto* origin=default_origin();
            if (!origin || !placement_origin_allowed(origin->data(0, Qt::UserRole).toString().toStdString())) return;
            set_local_origin_selection_mode(false);
            if(auto* sketch=dynamic_cast<SketchPropertiesDialog*>(dialog))sketch->prepare_flat_default_origin();
            const auto index = placement->first_empty_position_index();
            if (index >= 3) return;
            if (dialog == dynamic_cast<QDialog*>(construction_reference_dialog_)) {
                start_construction_reference_selection(index);
                static_cast<void>(accept_construction_tree_reference(origin));
            } else if (dialog == dynamic_cast<QDialog*>(primitive_reference_dialog_)) {
                start_primitive_reference_selection(index);
                static_cast<void>(accept_primitive_tree_reference(origin));
            }
        });
    }
    connect(button, &QPushButton::toggled, this, [this, dialog, button](bool active) {
        local_origin_selection_button_ = button;
        local_origin_selection_owner_ = dialog;
        local_origin_selection_dialog_ = dynamic_cast<PlacementReferenceDialog*>(dialog);
        set_local_origin_selection_mode(active);
    });
    connect(dialog, &QDialog::finished, this, [this, dialog] {
        if (local_origin_selection_owner_ != dialog) return;
        set_local_origin_selection_mode(false);
        local_origin_selection_button_.clear();
        local_origin_selection_owner_ = nullptr;
        local_origin_selection_dialog_ = nullptr;
        visible_local_origin_ids_.clear();visible_occurrence_origin_paths_.clear();
        selectable_local_origin_container_ids_.clear();
        origin_suspended_candidate_filter_ = {};
        origin_suspended_selection_contract_.clear();
    });
    connect(dialog, &QObject::destroyed, this, [this, dialog] {
        if (local_origin_selection_owner_ != dialog) return;
        // Direct parent-window destruction need not emit QDialog::finished.
        // Retire the owner without calling its now-destroyed interface.
        local_origin_selection_active_ = false;
        local_origin_selection_owner_ = nullptr;
        local_origin_selection_dialog_ = nullptr;
        local_origin_selection_button_.clear();
        visible_local_origin_ids_.clear();visible_occurrence_origin_paths_.clear();
        selectable_local_origin_container_ids_.clear();
        suspended_primitive_reference_index_.reset();
        suspended_construction_reference_index_.reset();
        suspended_component_reference_index_.reset();
        origin_suspended_candidate_filter_ = {};
        origin_suspended_selection_contract_.clear();
    });
}

void AssemblyWorkspaceWindow::set_local_origin_selection_mode(bool active) {
    if (local_origin_selection_active_ == active) return;
    local_origin_selection_active_ = active;
    if (local_origin_selection_button_) {
        const QSignalBlocker blocked(local_origin_selection_button_);
        local_origin_selection_button_->setChecked(active);
    }
    if (local_origin_selection_dialog_)
        local_origin_selection_dialog_->set_origin_selection_mode_active(active);
    if (active) {
        origin_suspended_selection_contract_ = viewer_->selection_contract();
        origin_suspended_candidate_filter_ = viewer_->candidate_filter();
        origin_suspended_advance_on_hover_ = viewer_->advances_selection_on_hover();
        origin_suspended_tree_command_ = tree_->property("commandSelectionActive").toBool();
        suspended_primitive_reference_index_ = pending_primitive_reference_index_;
        suspended_primitive_reference_auto_advance_ = primitive_reference_auto_advance_;
        suspended_construction_reference_index_ = pending_construction_reference_index_;
        suspended_construction_reference_auto_advance_ = construction_reference_auto_advance_;
        suspended_component_reference_index_ = pending_component_placement_index_;
        suspended_component_reference_side_ = pending_component_placement_component_side_;
        suspended_component_reference_auto_advance_ = component_placement_auto_advance_;
        pending_primitive_reference_index_.reset();
        pending_construction_reference_index_.reset();
        pending_component_placement_index_.reset();
        if (primitive_reference_dialog_)
            primitive_reference_dialog_->set_active_reference_index(std::nullopt);
        if (construction_reference_dialog_)
            construction_reference_dialog_->set_active_reference_index(std::nullopt);
        if (component_placement_dialog_)
            component_placement_dialog_->set_active_reference_cell(std::nullopt);
        selectable_local_origin_container_ids_.clear();
        for(const auto& [id,origin]:owned_sketch_origin_ids_)
            selectable_local_origin_container_ids_.insert(id);
        if (const auto* part = workspace_.open_part(workspace_.active_document_id())) {
            for (const auto& container : part->session.document().history)
                selectable_local_origin_container_ids_.insert(container.id);
            for (const auto& body : part->session.document().body_history.bodies())
                selectable_local_origin_container_ids_.insert(body.scope.id);
        }
        tree_->setProperty("commandSelectionActive", true);
        std::vector kinds{zima::viewer::CandidateKind::Container};
        const auto* assembly = workspace_.open_assembly(workspace_.displayed_document_id());
        if (assembly && !assembly->session.document().components.empty())
            kinds.push_back(zima::viewer::CandidateKind::Occurrence);
        viewer_->set_selection_contract(std::move(kinds));
        viewer_->set_candidate_filter([this](const auto& candidate) {
            return (candidate.kind == zima::viewer::CandidateKind::Occurrence &&
                    !candidate.instance_path.empty()) ||
                (candidate.instance_path == workspace_.active_occurrence_path() &&
                 selectable_local_origin_container_ids_.contains(candidate.owner_id));
        });
        state_->setText(tr("Počátek: kliknutím zobrazte nebo skryjte počátek dílu, podsestavy či kontejneru."));
        return;
    }
    tree_->setProperty("commandSelectionActive", false);
    viewer_->clear_selection();
    if (suspended_primitive_reference_index_ && primitive_reference_dialog_) {
        const auto index = *suspended_primitive_reference_index_;
        const bool automatic = suspended_primitive_reference_auto_advance_;
        suspended_primitive_reference_index_.reset();
        start_primitive_reference_selection(index, automatic);
    } else if (suspended_construction_reference_index_ && construction_reference_dialog_) {
        const auto index = *suspended_construction_reference_index_;
        const bool automatic = suspended_construction_reference_auto_advance_;
        suspended_construction_reference_index_.reset();
        start_construction_reference_selection(index, automatic);
    } else if (suspended_component_reference_index_ && component_placement_dialog_) {
        const auto index = *suspended_component_reference_index_;
        suspended_component_reference_index_.reset();
        start_component_placement_reference_selection(index,
            suspended_component_reference_side_, suspended_component_reference_auto_advance_);
    } else {
        viewer_->set_selection_contract(origin_suspended_selection_contract_);
        viewer_->set_candidate_filter(origin_suspended_candidate_filter_, origin_suspended_advance_on_hover_);
        tree_->setProperty("commandSelectionActive", origin_suspended_tree_command_);
    }
}

void AssemblyWorkspaceWindow::toggle_local_origin_visibility(
        const zima::viewer::ViewerCandidate& candidate) {
    if (!local_origin_selection_active_) return;
    const auto reveal_origin_row=[this](const std::string& id,const std::string& path) {
        // Revealing an Origin is inspection, not confirmation of a placement.
        // Block selection callbacks; a subsequent actual click enters it.
        const QSignalBlocker blocked(tree_);
        for(QTreeWidgetItemIterator it(tree_);*it;++it) {
            auto* row=*it;
            const auto kind=row->data(0,Qt::UserRole+3).toString();
            if(row->data(0,Qt::UserRole).toString().toStdString()!=id ||
                row->data(0,Qt::UserRole+1).toString().toStdString()!=path ||
                (kind!="document-origin"&&kind!="construction-origin"))continue;
            for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
            tree_->clearSelection();tree_->setCurrentItem(row);row->setSelected(true);
            tree_->scrollToItem(row,QAbstractItemView::EnsureVisible);
            break;
        }
    };
    if (candidate.kind == zima::viewer::CandidateKind::Occurrence &&
        !candidate.instance_path.empty()) {
        const auto address = workspace_.resolve_occurrence(workspace_.displayed_document_id(),
            zima::assembly::InstancePath::decode(candidate.instance_path));
        if (!address) return;
        if (!visible_occurrence_origin_paths_.erase(candidate.instance_path))
            visible_occurrence_origin_paths_.insert(candidate.instance_path);
        // Whole-Origin entry is a one-shot chooser.  Restore the placement
        // row that was active before the button was pressed so the revealed
        // Origin can immediately supply an individual point/axis/plane.
        set_local_origin_selection_mode(false);
        preserve_view_on_refresh_ = true;
        refresh_scene();
        if(visible_occurrence_origin_paths_.contains(candidate.instance_path))
            reveal_origin_row(address->source_document_id+":origin",candidate.instance_path);
        return;
    }
    if (!selectable_local_origin_container_ids_.contains(candidate.owner_id)) return;
    const auto* part = workspace_.open_part(workspace_.active_document_id());
    if (part == nullptr) return;
    const auto& document = part->session.document();
    const auto* container = document.find_container(candidate.owner_id);
    const auto* body = document.body_history.find(candidate.owner_id);
    const auto owned=owned_sketch_origin_ids_.find(candidate.owner_id);
    if (!container && !body && owned==owned_sketch_origin_ids_.end()) return;
    const auto id = body ? body->origin().id : container ? container->container_origin.id : owned->second;
    if (!visible_local_origin_ids_.erase(id)) visible_local_origin_ids_.insert(id);
    if(container&&container->feature_kind==zima::document::FeatureKind::SheetTransition){
        if(visible_local_origin_ids_.contains(id))visible_local_origin_ids_.insert(container->sheet_transition.end_origin_id);
        else visible_local_origin_ids_.erase(container->sheet_transition.end_origin_id);
    }
    set_local_origin_selection_mode(false);
    preserve_view_on_refresh_ = true;
    if(owned!=owned_sketch_origin_ids_.end()) {
        if(auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(primitive_reference_dialog_))dialog->refresh_sketch_preview();
    }else refresh_scene();
    if(visible_local_origin_ids_.contains(id))reveal_origin_row(id,candidate.instance_path);
}


void AssemblyWorkspaceWindow::start_construction_reference_selection(
    std::size_t index, bool auto_advance) {
    if(properties_dialog_)for(auto* widget:properties_dialog_->findChildren<QWidget*>())
        if(auto* selector=dynamic_cast<WorkPlaneSelector*>(widget);selector&&selector->entry_active) {
            static_cast<void>(finish_active_reference_selection());break;
        }
    if (construction_reference_dialog_ == nullptr) return;
    end_placement_branch_selection();
    // A construction placement field and a Curve Point direction field share
    // one Viewer candidate stream. Switching to a placement/reference field
    // must retire the old axis mode first; otherwise hover follows the new
    // contract while LMB is intercepted by accept_curve_axis_reference().
    if (curve_axis_dialog_ != nullptr) {
        curve_axis_dialog_->set_curve_axis_active(std::nullopt);
        curve_axis_dialog_ = nullptr;
        pending_curve_axis_index_.reset();
    }
    construction_reference_auto_advance_ = auto_advance;
    construction_reference_dialog_->set_active_reference_index(index);
    const bool orientation_reference = index >= 3;
    const auto baseline_references =
        construction_reference_dialog_->references_without(index);
    const auto geometry_index=std::make_shared<document::PlacementReferenceGeometryIndex>(construction_reference_geometry_);
    const auto geometry_revision=std::make_shared<std::size_t>(viewer_->base_mesh_revision());
    const auto* active_part_document=workspace_.open_part(workspace_.active_document_id());
    const auto* part_document=active_part_document?&active_part_document->session.document():nullptr;
    const auto frame_owner=primitive_entry_frame_owner(part_document,construction_reference_dialog_,
        construction_reference_dialog_->construction_id(),{});
    const auto baseline_geometry=select_placement_entry_geometry(*geometry_index,baseline_references,
        part_document,frame_owner,curve_point_reference_from_document_);
    const zima::kernel::Vec3 orientation_origin =
        construction_parameter_preview_
            ? construction_parameter_preview_->origin : zima::kernel::Vec3{};
    const int baseline_translation_dof =
        zima::document::point_constraint_remaining_dof(
            baseline_references, baseline_geometry, orientation_origin);
    const int baseline_rotation_dof =
        zima::document::orientation_constraint_remaining_dof(
            baseline_references, baseline_geometry, true,
            orientation_origin);
    const bool direction_reference = !orientation_reference && index < 3 &&
        baseline_translation_dof == 0 && baseline_rotation_dof > 0;
    // A position row (index < 3) is only truly "full" once both translation
    // AND rotation are resolved: a lone point already zeroes translation,
    // but the 2nd/3rd point still carries the direction/normal information
    // needed by the "2 points define an axis"/"3 points define a plane"
    // shortcut, so it must stay enterable until rotation is resolved too.
    // An orientation row (index >= 3) must stay armable even when rotation
    // is ALREADY fully resolved by an automatically-derived FRONT role on
    // position row 0/1 (Plane's "1st reference decides orientation"
    // contract) -- otherwise clicking an empty, still-clickable FRONT/TOP
    // row in "Orientace kontejneru" would silently do nothing, matching
    // Python's `_container_orientation_references` table, which is always
    // independently pickable regardless of what row 0 already resolved.
    // A manually clicked FRONT/TOP row remains replaceable even when another
    // reference already resolved the frame.  A position row that follows a
    // fully resolving Point is different: its real remaining rotation rank
    // must be used (3 -> 1 after the first plane, 1 -> 0 after the second).
    // Treating that rank as the constant 1 made auto-advance reject the first
    // valid plane because it appeared not to improve the placement.
    const int baseline_dof = orientation_reference
        ? std::max(1, baseline_rotation_dof)
        : direction_reference ? baseline_rotation_dof
        : baseline_translation_dof + baseline_rotation_dof;
    // A completed placement has no next input. Existing rows can still be
    // armed because replacing one reference is evaluated with that row removed.
    const bool shortcut_satisfied = !orientation_reference &&
        construction_shortcut_satisfied(
            construction_reference_dialog_->construction_kind(),
            baseline_references, baseline_geometry);
    const bool axis_extent_row = !orientation_reference && index < 3 &&
        construction_reference_dialog_->construction_kind() ==
            zima::document::ConstructionKind::Axis &&
        baseline_references.size() == 2;
    if (auto_advance && (baseline_dof == 0 || shortcut_satisfied) &&
        !axis_extent_row) {
        pending_construction_reference_index_.reset();
        construction_reference_auto_advance_ = false;
        construction_reference_dialog_->set_active_reference_index(std::nullopt);
        tree_->setProperty("commandSelectionActive", false);
        set_construction_properties_dimension_selection();
        viewer_->clear_selection();
        state_->setText(tr("Konstrukce je již plně určená."));
        return;
    }
    pending_construction_reference_index_ = index;
    tree_->setProperty("commandSelectionActive", true);
    // Reference entry consumes visible supports; ordinary component selection
    // retains its independent whole-to-detail candidate cycle.
    viewer_->set_selection_contract(placement_reference_candidate_kinds());
    viewer_->set_placement_reference_selection();
    viewer_->set_candidate_priority([this](const auto& candidate) {
        return visible_reference_pick_priority(candidate,viewer_->selection_filter());
    });
    viewer_->set_placement_midpoint_offers(true);
    viewer_->set_placement_route_offers(index==0);
    const auto prefix = workspace_.active_occurrence_path().empty()
        ? zima::assembly::InstancePath{}
        : zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
    const bool active_part =
        workspace_.open_part(workspace_.active_document_id()) != nullptr;
    std::set<std::string> unavailable_construction_owners;
    const auto collect_unavailable = [&](const auto& document) {
        bool at_or_after_edited = false;
        for (const auto& object : document.constructions) {
            if (object.id == construction_reference_dialog_->construction_id())
                at_or_after_edited = true;
            if (!at_or_after_edited) continue;
            unavailable_construction_owners.insert(object.id);
            unavailable_construction_owners.insert(object.entity_id);
            unavailable_construction_owners.insert(object.container_origin.id);
        }
    };
    if (const auto* part = workspace_.open_part(workspace_.active_document_id()))
        collect_unavailable(part->session.document());
    else if (const auto* assembly =
            workspace_.open_assembly(workspace_.active_document_id()))
        collect_unavailable(assembly->session.document());
    viewer_->set_candidate_filter([this, prefix, active_part, index,
            orientation_reference, direction_reference, orientation_origin,
            baseline_references, baseline_dof, axis_extent_row,
            unavailable_construction_owners, auto_advance,geometry_index,geometry_revision,frame_owner](const auto& offered) {
        const auto candidate=placement_reference_source_candidate(offered);
        if (construction_reference_dialog_ == nullptr ||
            !placement_origin_allowed(candidate.owner_id)) return false;
        if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            (candidate.owner_id == construction_reference_dialog_->construction_id() ||
             (candidate.semantic_key == "parameter:radius" &&
              construction_reference_dialog_->construction_kind() ==
                  zima::document::ConstructionKind::Curve3D &&
              construction_reference_dialog_->owns_reference_owner(candidate.owner_id))) &&
            candidate.semantic_key.starts_with("parameter:")) return true;
        if (!construction_reference_candidate_passes_static_filters(candidate,
                orientation_reference || direction_reference,
                candidate.instance_path==workspace_.active_occurrence_path() && construction_reference_dialog_->owns_reference_owner(
                    candidate.owner_id),
                candidate.instance_path==workspace_.active_occurrence_path() && unavailable_construction_owners.contains(candidate.owner_id))) {
            return false;
        }
        const auto bound=placement_entry_reference(workspace_,dynamic_cast<QObject*>(construction_reference_dialog_),
            viewer_->base_mesh_revision(),{candidate.instance_path,candidate.owner_id,candidate.semantic_key,0.,candidate_supports_offset(candidate)});
        if(!bound)return false;
        if(*geometry_revision!=viewer_->base_mesh_revision()) {
            *geometry_index=document::PlacementReferenceGeometryIndex(construction_reference_geometry_);
            *geometry_revision=viewer_->base_mesh_revision();
        }
        if(!bound->external_source&&!geometry_index->contains(*bound))return false;
        const auto* active=workspace_.open_part(workspace_.active_document_id());
        const auto* part=active?&active->session.document():nullptr;
        auto candidate_reference=*bound;
        if(const auto* profile_dialog=dynamic_cast<const PrimitivePropertiesDialog*>(primitive_reference_dialog_)) {
            if(!profile_dialog->sheet_reference_allowed(index,candidate_reference))return false;
            if(index==0&&profile_dialog->is_sheet_edge_feature()) {
                const auto edge=std::ranges::find_if(primitive_reference_geometry_.edges,[&](const auto& e) {
                    return e.reference.owner_id==candidate_reference.owner_id&&e.reference.semantic_key==candidate_reference.semantic_key&&e.reference.instance_path==candidate_reference.instance_path;
                });
                if(edge!=primitive_reference_geometry_.edges.end()&&zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Boundary)return true;
            }
        }
        if (orientation_reference || direction_reference) {
            candidate_reference.orientation_drives_rotation = true;
            candidate_reference.orientation_role = direction_reference
                ? "direction" : index == 3 ? "front" : "top";
            candidate_reference.orientation_only = true;
            if (direction_reference) candidate_reference.supports_offset = false;
        }
        auto proposed = baseline_references;
        proposed.push_back(std::move(candidate_reference));
        // The shared solvers need only the exact supports of these rows, not
        // another scan of every face and edge in the displayed Assembly.
        const auto proposed_geometry=select_placement_entry_geometry(*geometry_index,proposed,part,frame_owner,curve_point_reference_from_document_);
        proposed.back()=prepare_placement_pick(construction_reference_dialog_,index,
            std::move(proposed.back()),proposed_geometry,orientation_origin);
        const int proposed_dof = orientation_reference || direction_reference
            ? zima::document::orientation_constraint_remaining_dof(
                proposed, proposed_geometry, true,
                orientation_origin)
            : zima::document::point_constraint_remaining_dof(
                proposed, proposed_geometry, orientation_origin);
        // The generic point DOF rank sees the first point as fully fixing
        // translation, but classic construction shortcuts deliberately use
        // subsequent points for orientation: 2 points define an Axis and 3
        // points define a Plane. Keep those persisted vertices hoverable even
        // when the generic rank does not decrease; accept_construction_reference()
        // applies the identical quota before committing the row.
        const auto construction_kind =
            construction_reference_dialog_->construction_kind();
        const bool shortcut_point = !orientation_reference &&
            candidate.kind == zima::viewer::CandidateKind::Vertex &&
            ((construction_kind == zima::document::ConstructionKind::Axis &&
                 proposed.size() <= 2) ||
             (construction_kind == zima::document::ConstructionKind::Plane &&
                 proposed.size() <= 3));
        if (shortcut_point) return true;
        if (axis_extent_row) {
            return candidate.kind == zima::viewer::CandidateKind::Plane ||
                candidate.kind == zima::viewer::CandidateKind::Face;
        }
        return proposed_dof < baseline_dof ||
            (!auto_advance && proposed_dof == baseline_dof);
    });
    state_->setText(tr("Vyberte stabilní geometrii pro definici konstrukčního objektu."));
}

void AssemblyWorkspaceWindow::accept_construction_reference(
    const zima::viewer::ViewerCandidate& offered, bool from_view) {
    ReferencePickProfile profile;
    const auto candidate=placement_reference_source_candidate(offered);
    if (!placement_origin_allowed(candidate.owner_id)) return;
    if (construction_reference_dialog_ == nullptr ||
        !pending_construction_reference_index_) return;
    const std::size_t selected_index = *pending_construction_reference_index_;
    const bool orientation_reference = selected_index >= 3;
    const auto selection_baseline =
        construction_reference_dialog_->references_without(selected_index);
    const zima::kernel::Vec3 orientation_origin =
        construction_parameter_preview_
            ? construction_parameter_preview_->origin : zima::kernel::Vec3{};
    const auto bound=placement_entry_reference(workspace_,dynamic_cast<QObject*>(construction_reference_dialog_),
        viewer_->base_mesh_revision(),{candidate.instance_path,candidate.owner_id,candidate.semantic_key,0.,candidate_supports_offset(candidate)});
    if(!bound)return;
    const auto& local_path=bound->instance_path;
    if(!bound->external_source&&!placement_reference_exists(candidate,construction_reference_geometry_,local_path))return;
    const auto* active=workspace_.open_part(workspace_.active_document_id());
    const auto* part_document=active?&active->session.document():nullptr;
    const auto frame_owner=primitive_entry_frame_owner(part_document,construction_reference_dialog_,
        construction_reference_dialog_->construction_id(),{});
    std::optional<kernel::ViewerReferenceGeometry> selected_geometry;
    if(bound->external_source || (construction_reference_dialog_->construction_kind()==document::ConstructionKind::Curve3D &&
            construction_parameter_preview_ && construction_parameter_preview_->curve_points.empty() &&
            !candidate.semantic_key.starts_with("origin:"))) {
        auto requested=construction_reference_dialog_->references_without(std::numeric_limits<std::size_t>::max());
        requested.push_back(*bound);
        const document::PlacementReferenceGeometryIndex index(construction_reference_geometry_,requested);
        selected_geometry=select_placement_entry_geometry(index,requested,part_document,frame_owner,curve_point_reference_from_document_);
    }
    const auto& confirmation_geometry=selected_geometry?*selected_geometry:construction_reference_geometry_;
    const ScopedConstructionConstraintInputs widget_inputs(
        dynamic_cast<QWidget*>(construction_reference_dialog_),selected_geometry?&*selected_geometry:nullptr);
    profile.phase("construction confirmation input");
    const int selection_translation_dof =
        zima::document::point_constraint_remaining_dof(
            selection_baseline, confirmation_geometry);
    const int selection_rotation_dof =
        zima::document::orientation_constraint_remaining_dof(
            selection_baseline, confirmation_geometry, true,
            orientation_origin);
    const bool direction_reference = !orientation_reference &&
        selected_index < 3 && selection_translation_dof == 0 &&
        selection_rotation_dof > 0;
    const auto references_current_or_later_construction = [&](const auto& document) {
        bool at_or_after_edited = false;
        for (const auto& object : document.constructions) {
            if (object.id == construction_reference_dialog_->construction_id())
                at_or_after_edited = true;
            if (at_or_after_edited &&
                (candidate.owner_id == object.id ||
                 candidate.owner_id == object.entity_id ||
                 candidate.owner_id == object.container_origin.id)) return true;
        }
        return false;
    };
    const auto active_document_id = workspace_.active_document_id();
    if (const auto* part = workspace_.open_part(active_document_id)) {
        if (!bound->external_source && references_current_or_later_construction(part->session.document())) return;
    } else if (const auto* assembly = workspace_.open_assembly(active_document_id)) {
        if (references_current_or_later_construction(
                assembly->session.document())) return;
    }
    if (!construction_reference_candidate_passes_static_filters(candidate,
            orientation_reference || direction_reference,
            !bound->external_source && construction_reference_dialog_->owns_reference_owner(candidate.owner_id),
            false)) {
        return;
    }
    // Every container kind (Point, Axis, Plane) now shares one placement
    // model, matching Placement/resolve_placement() used by primitives and
    // Extrusion/Revolution: placement references are solved generically
    // (any combination/count of point/axis/edge/plane position rows), and
    // any reference marked orientation_drives_rotation (front/top role)
    // additionally composes the object's orientation. There is no more
    // per-kind "named" definition (TwoPointAxis/AxisReference/
    // ThreePointPlane/PlaneReference) that requires an exact reference
    // count/type -- resolve_construction() detects the classic "2 points
    // define an axis"/"3 points define a plane" shortcuts on its own when
    // no orientation-driving reference is present, and otherwise falls back
    // to the generic position-only solve for any other combination.
    const auto kind = construction_reference_dialog_->construction_kind();
    auto baseline_references =
        construction_reference_dialog_->references_without(selected_index);
    const auto definition = zima::document::ConstructionDefinition::PointReference;
    const int baseline_dof = orientation_reference || direction_reference
        ? zima::document::orientation_constraint_remaining_dof(
            baseline_references, confirmation_geometry, true,
            orientation_origin)
        : zima::document::point_constraint_remaining_dof(
            baseline_references, confirmation_geometry, orientation_origin);
    auto proposed_reference=*bound;
    if (orientation_reference || direction_reference) {
        proposed_reference.orientation_drives_rotation = true;
        proposed_reference.orientation_role = direction_reference
            ? "direction" : selected_index == 3 ? "front" : "top";
        proposed_reference.orientation_only = true;
        if (direction_reference) proposed_reference.supports_offset = false;
    }
    proposed_reference=prepare_placement_pick(construction_reference_dialog_,selected_index,
        std::move(proposed_reference),confirmation_geometry,orientation_origin);
    baseline_references.push_back(proposed_reference);
    const int proposed_dof = orientation_reference || direction_reference
        ? zima::document::orientation_constraint_remaining_dof(
            baseline_references, confirmation_geometry, true,
            orientation_origin)
        : zima::document::point_constraint_remaining_dof(
            baseline_references, confirmation_geometry, orientation_origin);
    // A 2nd (Axis) or 2nd/3rd (Plane) plain point reference carries real
    // direction/normal information via the classic history-order shortcut
    // (1st point = origin, 2nd = direction, 3rd = plane-completing point) --
    // point_constraint_remaining_dof() cannot see that, since a single point
    // already zeroes translation and a bare vertex never drives rotation.
    // Such a reference must therefore be accepted even when it does not
    // shrink the generic DOF count, as long as the container still has room
    // for it (2 points for an Axis, 3 for a Plane).
    // baseline_references already includes the just-pushed proposed_reference
    // at this point, so the total-count checks below compare against the
    // post-push size (i.e. <= the shortcut's point quota, not < it).
    const bool is_shortcut_point = !orientation_reference &&
        candidate.kind == zima::viewer::CandidateKind::Vertex &&
        ((kind == zima::document::ConstructionKind::Axis &&
             baseline_references.size() <= 2) ||
         (kind == zima::document::ConstructionKind::Plane &&
             baseline_references.size() <= 3));
    const bool is_axis_extent = !orientation_reference &&
        kind == zima::document::ConstructionKind::Axis &&
        baseline_references.size() == 3 &&
        (candidate.kind == zima::viewer::CandidateKind::Plane ||
         candidate.kind == zima::viewer::CandidateKind::Face);
    // An orientation row (index >= 3) is always accepted as an explicit
    // user override, even when FRONT/TOP is already fully resolved by an
    // automatically-derived role on a position row -- exactly like the
    // `baseline_dof` override in start_construction_reference_selection()
    // above that arms picking for such a row in the first place. Rejecting
    // the pick here via the generic "no independent constraint" DOF check
    // would silently ignore every manual FRONT/TOP selection the user makes
    // once row 0 already supplied a default, matching Python's always-
    // overridable `_container_orientation_references` contract.
    const bool worsens_or_fails_to_improve = proposed_dof > baseline_dof ||
        (construction_reference_auto_advance_ &&
         proposed_dof == baseline_dof);
    if (!orientation_reference && !is_shortcut_point && !is_axis_extent &&
        worsens_or_fails_to_improve) {
        state_->setText(tr("Tato reference nepřidává žádnou nezávislou vazbu."));
        viewer_->clear_selection();
        return;
    }
    QString reference_label;
    const auto label_from_constructions = [&](const auto& document) {
        const auto found = std::find_if(document.constructions.begin(),
            document.constructions.end(), [&](const auto& object) {
                return candidate.owner_id == object.id ||
                    candidate.owner_id == object.entity_id ||
                    candidate.owner_id == object.container_origin.id;
            });
        if (found != document.constructions.end()) {
            reference_label = QString::fromStdString(found->name);
        }
    };
    if (const auto* part = workspace_.open_part(active_document_id)) {
        label_from_constructions(part->session.document());
        if (candidate.owner_id == part->session.document().document_id + ":origin") {
            reference_label = tr("Počátek dílu");
        }
    } else if (const auto* assembly = workspace_.open_assembly(active_document_id)) {
        label_from_constructions(assembly->session.document());
        if (candidate.owner_id == assembly->session.document().document_id + ":origin") {
            reference_label = tr("Počátek sestavy");
        }
    }
    const auto semantic_label = candidate.semantic_key.starts_with("origin:axis:")
        ? tr("Osa %1").arg(QString::fromStdString(
            candidate.semantic_key.substr(12)).toUpper())
        : candidate.semantic_key.starts_with("origin:plane:")
            ? tr("Rovina %1").arg(QString::fromStdString(
                candidate.semantic_key.substr(13)).toUpper())
        : candidate.semantic_key.starts_with(kernel::edge_midpoint_prefix) ? tr("Střed hrany")
        : candidate.kind == zima::viewer::CandidateKind::Vertex ? tr("Bod")
        : candidate.kind == zima::viewer::CandidateKind::Axis ? tr("Osa")
        : candidate.kind == zima::viewer::CandidateKind::Edge ? tr("Hrana")
        : candidate.kind == zima::viewer::CandidateKind::Plane ? tr("Rovina")
        : tr("Plocha");
    reference_label = reference_label.isEmpty()
        ? semantic_label : reference_label + QStringLiteral(" — ") + semantic_label;
    if (const auto* part=workspace_.open_part(workspace_.active_document_id())) {
        if (const auto* owner=part->session.document().find_container(candidate.owner_id)) {
            const auto cap_label=zima::document::sweep3d_cap_label(*owner,candidate.semantic_key);
            if (!cap_label.empty()) reference_label=QString::fromStdString(owner->name+" — "+cap_label);
        }
    }
    auto committed_reference=*bound;
    if (direction_reference) {
        committed_reference.orientation_drives_rotation = true;
        committed_reference.orientation_role = "direction";
        committed_reference.orientation_only = true;
        committed_reference.supports_offset = false;
    }
    // Every construction dialog now owns the same independent orientation
    // table. Planar position references are mirrored into its first two
    // slots by ContainerPlacementSection; position rows themselves never
    // acquire a second rotational meaning.
    committed_reference.measured_offset=zima::document::measure_placement_reference_offset(committed_reference,confirmation_geometry,orientation_origin);
    if (proposed_reference.station_mode!=document::PlacementStationMode::None || proposed_reference.use_angle)
        committed_reference=proposed_reference;
    if(from_view && curve_point_reference_from_document_ && selected_index==0 &&
            selection_baseline.empty() && construction_reference_dialog_->first_empty_position_index()==0 &&
            candidate.kind==viewer::CandidateKind::Face) {
        const auto* surface=document::placement_surface(committed_reference,confirmation_geometry);
        if((surface && surface->kind!=kernel::SurfaceGeometry::Kind::Plane) ||
                document::placement_exact::is_surface(committed_reference,confirmation_geometry))
            if(const auto ray=viewer_->ray_at(viewer_->last_pointer_position()))
                if(auto hit=confirmed_face_hit(viewer_->candidate_face_triangles(offered),ray->first,ray->second)) {
                    const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
                    if(!path.occurrence_ids.empty())*hit=workspace_.occurrence_point_from_scene(
                        workspace_.displayed_document_id(),path,*hit);
                    *hit=curve_point_reference_from_document_(*hit);
                    auto seeded=construction_reference_dialog_->placement_seed();
                    if(!seeded.value_locks.contains("x"))seeded.x=hit->x;
                    if(!seeded.value_locks.contains("y"))seeded.y=hit->y;
                    if(!seeded.value_locks.contains("z"))seeded.z=hit->z;
                    seeded.references={committed_reference};
                    if(document::resolve_placement(seeded,confirmation_geometry))
                        committed_reference.picked_position=std::array{seeded.x,seeded.y,seeded.z};
                }
    }
    if (selected_index==0 && committed_reference.semantic_key.starts_with(kernel::placement_route_prefix)) {
        if (const auto hit=picked_route_origin(*viewer_,offered,committed_reference,confirmation_geometry))
            committed_reference.picked_position=std::array{hit->x,hit->y,hit->z};
        if (candidate_drives_rotation(candidate)) {
            committed_reference.orientation_drives_rotation=true;
            committed_reference.orientation_role="front";
        }
    }
    const bool auto_advance = construction_reference_auto_advance_;
    profile.phase("construction confirmation solve and label");
    if(bound->external_source && !document::PlacementReferenceGeometryIndex(construction_reference_geometry_,{*bound}).contains(*bound))
        append_reference_geometry(construction_reference_geometry_,external_placement_local_geometry(
            *part_document,frame_owner,*bound,curve_point_reference_from_document_));
    if (!construction_reference_dialog_->set_reference(
        selected_index, committed_reference, reference_label, definition)) {
        state_->setText(tr("Stejná reference už je pro tento objekt zadaná."));
        viewer_->clear_selection();
        return;
    }
    profile.phase("construction dialog set_reference");
    viewer_->remember_reference_face(offered);
    if (auto_advance)
        construction_reference_dialog_->set_reference_inspected(
            selected_index, true);
    pending_construction_reference_index_.reset();
    viewer_->clear_selection();
    // The synchronous preview already published the scene. Whole-Origin
    // entry defers that publication until all its reference checks finish.
    if (auto_advance) {
        const auto next =
            construction_reference_dialog_->first_empty_position_index();
        if (next < 3) {
            start_construction_reference_selection(next, true);
            return;
        }
    }
    construction_reference_auto_advance_ = false;
    construction_reference_dialog_->set_active_reference_index(std::nullopt);
    tree_->setProperty("commandSelectionActive", false);
    set_construction_properties_dimension_selection();
    viewer_->clear_selection();
    profile.phase("construction confirmation selection restore");
}

std::shared_ptr<const document::PlacementReferenceGeometryIndex>
AssemblyWorkspaceWindow::primitive_reference_index() {
    if(!primitive_reference_geometry_index_)
        primitive_reference_geometry_index_=std::make_shared<document::PlacementReferenceGeometryIndex>(primitive_reference_geometry_);
    return primitive_reference_geometry_index_;
}

void AssemblyWorkspaceWindow::start_primitive_reference_selection(
    std::size_t index, bool auto_advance) {
    if(properties_dialog_)for(auto* widget:properties_dialog_->findChildren<QWidget*>())
        if(auto* selector=dynamic_cast<WorkPlaneSelector*>(widget);selector&&selector->entry_active) {
            static_cast<void>(finish_active_reference_selection());break;
        }
    if (primitive_reference_dialog_ == nullptr) return;
    end_placement_branch_selection();
    if (extrusion_target_dialog_ != nullptr)
        finish_extrusion_target_selection(false);
    if(sheet_profile_target_dialog_!=nullptr)
        finish_sheet_profile_target_selection();
    primitive_reference_auto_advance_ = auto_advance;
    primitive_reference_dialog_->set_active_reference_index(index);
    const bool orientation_reference = index >= 3;
    const auto baseline_references =
        primitive_reference_dialog_->references_without(index);
    const auto* body_dialog=dynamic_cast<const BodyPropertiesDialog*>(primitive_reference_dialog_);
    const bool fixed_body_source=body_dialog&&body_dialog->reference_geometry_index();
    const auto geometry_index=fixed_body_source?body_dialog->reference_geometry_index():
        primitive_reference_index();
    const auto* active_part_document=workspace_.open_part(workspace_.active_document_id());
    const auto* part_document=active_part_document?&active_part_document->session.document():nullptr;
    const auto frame_owner=primitive_entry_frame_owner(part_document,primitive_reference_dialog_,
        primitive_parameter_owner_id_,sketch_properties_body_id_);
    const auto entry_frame=external_placement_entry_frame(dynamic_cast<QObject*>(primitive_reference_dialog_));
    const auto baseline_geometry=select_placement_entry_geometry(*geometry_index,baseline_references,part_document,frame_owner,entry_frame);
    auto baseline_placement = primitive_reference_dialog_->placement_seed();
    baseline_placement.references = baseline_references;
    static_cast<void>(zima::document::resolve_placement(
        baseline_placement, baseline_geometry));
    const zima::kernel::Vec3 orientation_origin{baseline_placement.x,
        baseline_placement.y, baseline_placement.z};
    const int baseline_translation_dof =
        zima::document::point_constraint_remaining_dof(
            baseline_references, baseline_geometry, orientation_origin);
    const int baseline_rotation_dof =
        zima::document::orientation_constraint_remaining_dof(
            baseline_references, baseline_geometry, true,
            orientation_origin);
    const bool direction_reference = !orientation_reference && index < 3 &&
        baseline_translation_dof == 0 && baseline_rotation_dof > 0;
    const int baseline_dof = orientation_reference
        ? std::max(1, baseline_rotation_dof)
        : direction_reference ? baseline_rotation_dof
        : baseline_translation_dof + baseline_rotation_dof;
    if (auto_advance && baseline_dof == 0) {
        pending_primitive_reference_index_.reset();
        primitive_reference_auto_advance_ = false;
        primitive_reference_dialog_->set_active_reference_index(std::nullopt);
        set_primitive_properties_dimension_selection();
        state_->setText(tr("Umístění kontejneru je již plně určené."));
        return;
    }
    pending_primitive_reference_index_ = index;
    tree_->setProperty("commandSelectionActive", true);
    // Offer the actual visible boundary; resolve its original parent only
    // when validating/storing the placement reference.
    viewer_->set_original_face_selection(false);
    viewer_->set_selection_contract(placement_reference_candidate_kinds());
    const auto* route_dialog=dynamic_cast<const PrimitivePropertiesDialog*>(primitive_reference_dialog_);
    const auto* route_sketch=dynamic_cast<const SketchPropertiesDialog*>(primitive_reference_dialog_);
    const bool sheet_attachment=(route_dialog&&route_dialog->is_sheet_edge_feature())||
        (route_sketch&&route_sketch->is_sheet_edge_feature());
    if(sheet_attachment)viewer_->set_visible_reference_selection(false);
    else viewer_->set_placement_reference_selection();
    if(!sheet_attachment)viewer_->set_candidate_priority([this](const auto& candidate) {
        // Current faces lead outside the narrow displayed detail pick area.
        return visible_reference_pick_priority(candidate,viewer_->selection_filter());
    });
    viewer_->set_placement_midpoint_offers(true);
    viewer_->set_placement_route_offers(index==0 &&
        !(route_dialog && (route_dialog->is_sheet_form() || route_dialog->is_sheet_edge_feature())) &&
        !(route_sketch && route_sketch->is_sheet_edge_feature()));
    const auto prefix = workspace_.active_occurrence_path().empty()
        ? zima::assembly::InstancePath{}
        : zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
    const bool active_part =
        workspace_.open_part(workspace_.active_document_id()) != nullptr;
    struct PlacementPickValidation {
        document::ConstructionReference source;
        document::ConstructionReference prepared;
        bool allowed{};
    };
    using ValidationKey=std::tuple<viewer::CandidateKind,std::string,std::string,std::string>;
    const auto validation_cache=std::make_shared<std::map<ValidationKey,PlacementPickValidation>>();
    const auto validation_revision=std::make_shared<std::size_t>(viewer_->base_mesh_revision());
    const auto validation_source=std::make_shared<std::size_t>(primitive_reference_geometry_generation_);
    const QPointer<QWidget> entry_dialog(dynamic_cast<QWidget*>(primitive_reference_dialog_));
    const auto current_geometry_index=[this,entry_dialog,geometry_index,fixed_body_source,
            validation_cache,validation_revision,validation_source]() -> std::shared_ptr<const document::PlacementReferenceGeometryIndex> {
        if(!entry_dialog || entry_dialog.data()!=dynamic_cast<QWidget*>(primitive_reference_dialog_))return {};
        if(*validation_revision!=viewer_->base_mesh_revision()||*validation_source!=primitive_reference_geometry_generation_) {
            validation_cache->clear();*validation_revision=viewer_->base_mesh_revision();
            *validation_source=primitive_reference_geometry_generation_;
        }
        return fixed_body_source?geometry_index:primitive_reference_index();
    };
    viewer_->set_candidate_filter([this, prefix, active_part, index,
            orientation_reference, direction_reference, orientation_origin,
            baseline_references, baseline_placement, baseline_dof, auto_advance,
            validation_cache,current_geometry_index,frame_owner,entry_frame](
                const auto& offered) {
        ReferencePickProfile profile;
        const auto candidate=placement_reference_source_candidate(offered);
        if (candidate.kind == zima::viewer::CandidateKind::Dimension &&
            candidate.owner_id == construction_dimension_object_id_ &&
            candidate.semantic_key.starts_with("parameter:")) return true;
        if (!placement_origin_allowed(candidate.owner_id)) return false;
        if (!placement_reference_candidate_has_stable_geometry(candidate)) return false;
        if (primitive_reference_dialog_ == nullptr ||
            (candidate.instance_path==workspace_.active_occurrence_path() &&
            primitive_reference_dialog_->owns_reference_owner(candidate.owner_id)))
            return false;
        if(active_part)
            if(const auto* part=workspace_.open_part(
                    workspace_.active_document_id());part&&
                    !sheet_reference_owner_available(
                        part->session.document(),primitive_reference_dialog_,
                        index,candidate.owner_id))
                return false;
        const auto bound=placement_entry_reference(workspace_,dynamic_cast<QObject*>(primitive_reference_dialog_),
            viewer_->base_mesh_revision(),{candidate.instance_path,candidate.owner_id,candidate.semantic_key,0.,candidate_supports_offset(candidate)});
        if(!bound)return false;
        const auto geometry_index=current_geometry_index();
        if(!geometry_index)return false;
        if(!bound->external_source&&!geometry_index->contains(*bound))return false;
        const auto* active=workspace_.open_part(workspace_.active_document_id());
        const auto* part=active?&active->session.document():nullptr;
        profile.phase("source lookup");
        auto candidate_reference=*bound;
        if(index==1&&!orientation_reference&&!direction_reference)
            choose_development_skin(candidate_reference,baseline_references,primitive_reference_geometry_);
        if(const auto* form=dynamic_cast<const PrimitivePropertiesDialog*>(primitive_reference_dialog_);form&&form->is_sheet_form())
            return form->sheet_reference_allowed(index,candidate_reference);
        if(const auto* sketch_dialog=dynamic_cast<const SketchPropertiesDialog*>(primitive_reference_dialog_)) {
            if(!sketch_dialog->sheet_reference_allowed(index,candidate_reference))return false;
            // Sheet Profile and Flat consume one boundary edge as an atomic
            // attachment bundle (edge + derived joining face + endpoint).
            // Testing the edge as an ordinary single placement row here can
            // reject it before the dialog gets a chance to create that full
            // bundle.  Once the sheet-specific contract above accepted the
            // edge, offer it directly; set_reference() performs the same
            // persisted validation again before committing the bundle.
            if(index==0&&sketch_dialog->is_sheet_edge_feature()) {
                const auto edge=std::ranges::find_if(primitive_reference_geometry_.edges,[&](const auto& e) {
                    return e.reference.owner_id==candidate_reference.owner_id&&e.reference.semantic_key==candidate_reference.semantic_key&&e.reference.instance_path==candidate_reference.instance_path;
                });
                if(edge!=primitive_reference_geometry_.edges.end()&&zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Boundary)return true;
            }
        }
        if(const auto* primitive_dialog=dynamic_cast<const PrimitivePropertiesDialog*>(primitive_reference_dialog_);
            primitive_dialog&&index==0&&primitive_dialog->is_sheet_edge_feature()&&
            primitive_dialog->sheet_reference_allowed(index,candidate_reference)) {
            const auto edge=std::ranges::find_if(primitive_reference_geometry_.edges,[&](const auto& e) {
                return e.reference.owner_id==candidate_reference.owner_id&&e.reference.semantic_key==candidate_reference.semantic_key&&e.reference.instance_path==candidate_reference.instance_path;
            });
            if(edge!=primitive_reference_geometry_.edges.end()&&
                zima::kernel::sheet_edge_role(*edge)==zima::kernel::SheetEdgeRole::Boundary)return true;
        }
        if (orientation_reference || direction_reference) {
            if (direction_reference &&
                !placement_reference_candidate_can_define_direction(candidate))
                return false;
            candidate_reference.orientation_drives_rotation = true;
            candidate_reference.orientation_role = direction_reference
                ? "direction" : index == 3 ? "front" : "top";
            candidate_reference.orientation_only = true;
            if (direction_reference) candidate_reference.supports_offset = false;
        } else if (candidate_drives_rotation(candidate)) {
            assign_automatic_orientation_role(
                candidate_reference, baseline_references);
        }
        const ValidationKey validation_key{candidate.kind,candidate.owner_id,candidate.semantic_key,candidate.instance_path};
        const auto cached=validation_cache->find(validation_key);
        const auto source_reference=candidate_reference;
        // Measurement inputs are the source reference, the fixed entry origin,
        // and this scene revision. Row preparation still consumes current UI state.
        const auto* measured=cached!=validation_cache->end()&&cached->second.source==source_reference
            ? &cached->second.prepared.measured_offset:nullptr;
        profile.phase("row eligibility");
        auto proposed = baseline_references;
        proposed.push_back(candidate_reference);
        std::optional<kernel::ViewerReferenceGeometry> proposed_geometry;
        if(!measured)proposed_geometry=select_placement_entry_geometry(*geometry_index,proposed,part,frame_owner,entry_frame);
        profile.phase("geometry selection");
        candidate_reference=prepare_placement_pick(primitive_reference_dialog_,index,
            std::move(candidate_reference),proposed_geometry?*proposed_geometry:primitive_reference_geometry_,orientation_origin,measured);
        profile.phase("row measurement/preparation");
        // Prepared values include current row locks/side and measured offset.
        // Keep signed zero distinct even though ordinary numeric equality does not.
        if(cached!=validation_cache->end() && cached->second.prepared==candidate_reference &&
            std::signbit(cached->second.prepared.offset)==std::signbit(candidate_reference.offset) &&
            (!candidate_reference.measured_offset || std::signbit(*cached->second.prepared.measured_offset)==
                std::signbit(*candidate_reference.measured_offset)))return cached->second.allowed;
        const auto remember=[&](bool allowed) {
            // This cache belongs to one reference-entry session and scene
            // revision; only stable candidates in that finite scene can enter
            // it. Clearing all entries at 64 caused every warm pass over a
            // dense import to solve the same candidates again. Current row
            // preparation and signed-side checks above still validate reuse.
            validation_cache->insert_or_assign(validation_key,PlacementPickValidation{source_reference,candidate_reference,allowed});return allowed;
        };
        proposed.back()=candidate_reference;
        if(!proposed_geometry)proposed_geometry=select_placement_entry_geometry(*geometry_index,proposed,part,frame_owner,entry_frame);
        auto proposed_placement = baseline_placement;
        proposed_placement.references = proposed;
        if (index==0 && candidate.semantic_key.starts_with(kernel::placement_route_prefix)) {
            const auto route=kernel::placement_route_pieces(proposed_geometry->edges,candidate.owner_id,
                candidate.semantic_key,source_reference.instance_path);
            if (route.empty()) return remember(false);
            const auto seed=route.front().point(.5);
            proposed_placement.x=seed.x;proposed_placement.y=seed.y;proposed_placement.z=seed.z;
        }
        if (!zima::document::resolve_placement(proposed_placement, *proposed_geometry)) return remember(false);
        profile.phase("placement solve");
        const zima::kernel::Vec3 proposed_origin{proposed_placement.x, proposed_placement.y, proposed_placement.z};
        const int proposed_rotation =
            zima::document::orientation_constraint_remaining_dof(
                proposed, *proposed_geometry, true,
                proposed_origin);
        const int proposed_dof = orientation_reference || direction_reference
            ? proposed_rotation
            : proposed_rotation +
                zima::document::point_constraint_remaining_dof(
                    proposed, *proposed_geometry, proposed_origin);
        profile.phase("degrees of freedom");
        return remember(proposed_dof < baseline_dof ||
            (!auto_advance && proposed_dof == baseline_dof));
    });
    state_->setText(tr("Vyberte stabilní geometrii pro umístění kontejneru."));
}

bool AssemblyWorkspaceWindow::component_placement_reference_candidate_allowed(
    const zima::viewer::ViewerCandidate& candidate, bool match_other_side) const {
    using zima::viewer::CandidateKind;
    if (!component_placement_dialog_ || !pending_component_placement_index_ ||
        !placement_reference_candidate_has_stable_geometry(candidate) ||
        candidate.owner_id.empty() || candidate.semantic_key.empty()) return false;
    if (candidate.kind != CandidateKind::Vertex && candidate.kind != CandidateKind::Axis &&
        candidate.kind != CandidateKind::Face && candidate.kind != CandidateKind::Plane &&
        candidate.kind != CandidateKind::Edge && candidate.kind != CandidateKind::SketchPoint &&
        candidate.kind != CandidateKind::SketchSegment) return false;
    const auto kind = component_reference_kind(candidate);
    if(candidate.kind==CandidateKind::Edge&&!component_reference_kind_index_.is_line(candidate))return false;
    const auto& rows = component_placement_dialog_->placement_references();
    bool tangent_entry=false;
    if(*pending_component_placement_index_<rows.size()) {
        const auto& row=rows[*pending_component_placement_index_];
        if(row.mate_type==assembly::MateKind::GearTeeth&&
            (candidate.kind!=CandidateKind::Face||!assembly::is_tooth_flank_key(candidate.semantic_key)))return false;
        const auto& other=pending_component_placement_component_side_?row.target_reference:row.component_reference;
        tangent_entry=row.mate_type==zima::assembly::MateKind::Tangent ||
            (!other.owner_id.empty() && zima::assembly::is_round_surface_reference(other.kind));
        if(!other.owner_id.empty() && other.kind==assembly::MateReferenceKind::Point &&
                kind==assembly::MateReferenceKind::Face &&
                (candidate.kind!=CandidateKind::Face || !component_reference_kind_index_.is_plane(
                    placement_reference_source_candidate(candidate))))return false;
        if(tangent_entry && candidate.kind==CandidateKind::Face && kind==zima::assembly::MateReferenceKind::Face &&
            !component_reference_kind_index_.is_plane(placement_reference_source_candidate(candidate)))return false;
    }
    if (match_other_side && !pending_component_placement_component_side_ && *pending_component_placement_index_ < rows.size()) {
        const auto& source = rows[*pending_component_placement_index_].component_reference;
        if (!source.owner_id.empty() && !zima::assembly::compatible_reference_kinds(source.kind,kind)) return false;
    }
    try {
        const auto prefix = zima::assembly::InstancePath::decode(properties_dialog_instance_path_)
            .parent().value_or(zima::assembly::InstancePath{});
        const auto path = zima::assembly::InstancePath::decode(candidate.instance_path);
        if (path == prefix) return !pending_component_placement_component_side_;
        const auto depth=prefix.occurrence_ids.size();
        if (path.occurrence_ids.size() <= depth ||
            !std::equal(prefix.occurrence_ids.begin(), prefix.occurrence_ids.end(), path.occurrence_ids.begin())) return false;
        // Every supported reference inside an inserted subassembly locates
        // that immediate subassembly as a whole. Retain the complete leaf
        // path for geometry identity; ownership stays with its first child
        // below the editing Assembly, never an internal component.
        const bool own = path.occurrence_ids[depth] == component_placement_occurrence_id_;
        return pending_component_placement_component_side_ ? own : !own;
    } catch (const std::invalid_argument&) { return false; }
}

void AssemblyWorkspaceWindow::start_component_placement_reference_selection(
    std::size_t index, bool component_side, bool auto_advance) {
    if (!component_placement_dialog_ || !component_placement_dialog_->accepts_reference_row(index)) return;
    if (local_origin_selection_active_) set_local_origin_selection_mode(false);
    component_placement_auto_advance_ = auto_advance;
    pending_component_placement_index_ = index;
    pending_component_placement_component_side_ = component_side;
    component_placement_dialog_->set_active_reference_cell(index, component_side);
    tree_->setProperty("commandSelectionActive", true);
    viewer_->set_selection_contract({zima::viewer::CandidateKind::Vertex,
        zima::viewer::CandidateKind::Axis, zima::viewer::CandidateKind::Plane,
        zima::viewer::CandidateKind::SketchSegment,zima::viewer::CandidateKind::SketchPoint,
        zima::viewer::CandidateKind::Edge, zima::viewer::CandidateKind::Face, zima::viewer::CandidateKind::Dimension});
    viewer_->set_placement_reference_selection();
    viewer_->set_candidate_priority([this](const auto& candidate) {
        return visible_reference_pick_priority(candidate,viewer_->selection_filter());
    });
    viewer_->set_candidate_filter([this](const auto& candidate) {
        // Placement dimensions edit the private draft, independently of the
        // armed reference cell. Use the shared source lookup for base and
        // transient dimensions alike; their indices occupy different arrays.
        if(candidate.kind==viewer::CandidateKind::Dimension&&component_placement_dialog_) {
            const bool coordinate=candidate.owner_id==component_placement_dialog_->occurrence_id()&&
                candidate.instance_path==properties_dialog_instance_path_&&
                candidate.semantic_key.starts_with("parameter:placement:");
            const bool reference=candidate.owner_id==component_placement_assembly_document_id_&&
                candidate.instance_path==workspace_.active_occurrence_path()&&
                candidate.semantic_key.starts_with("placement-reference:"+component_placement_dialog_->occurrence_id()+":");
            if(coordinate||reference)return viewer_->dimension_source(candidate).has_value();
        }
        return component_placement_reference_candidate_allowed(candidate);
    });
    state_->setText(component_side
        ? tr("Vyberte referenci na tomto dílu.")
        : tr("Vyberte cílovou referenci."));
}

void AssemblyWorkspaceWindow::accept_component_placement_reference(
    const zima::viewer::ViewerCandidate& offered) {
    if (!component_placement_reference_candidate_allowed(offered)) return;
    // Keep View feedback on the exact offered fragment. Persist only its
    // explicit original parent, as the existing Part placement path does.
    const auto candidate=placement_reference_source_candidate(offered);
    const auto kind = component_reference_kind(candidate);
    auto path = zima::assembly::InstancePath::decode(candidate.instance_path);
    const auto prefix = zima::assembly::InstancePath::decode(properties_dialog_instance_path_)
        .parent().value_or(zima::assembly::InstancePath{});
    path.occurrence_ids.erase(path.occurrence_ids.begin(), path.occurrence_ids.begin() +
        static_cast<std::ptrdiff_t>(prefix.occurrence_ids.size()));
    const auto local_path = path.encoded();
    const std::size_t selected_index = *pending_component_placement_index_;
    const bool component_side = pending_component_placement_component_side_;
    zima::assembly::MateReference reference{
        kind, zima::assembly::InstancePath::decode(local_path),
        candidate.owner_id, candidate.semantic_key};
    const auto semantic_label = kind == zima::assembly::MateReferenceKind::SphereFace ? tr("Kulová plocha") : kind == zima::assembly::MateReferenceKind::CylinderFace ? tr("Válcová plocha") : candidate.kind == zima::viewer::CandidateKind::Vertex
        ? tr("Bod") : candidate.kind == zima::viewer::CandidateKind::Axis
            ? tr("Osa") : candidate.kind == zima::viewer::CandidateKind::Edge ? tr("Hrana") : tr("Plocha");
    // Preserve the nearest orientation when a new pair is picked, but persist
    // that choice in Flip. Subsequent toggles/recalculations use its absolute
    // value and can therefore return from the opposite orientation reliably.
    std::optional<bool> initial_flip;
    const auto& existing=component_placement_dialog_->placement_references();
    if (selected_index<existing.size()&&!assembly::is_tooth_flank_key(reference.semantic_key)) {
        const auto other=component_side?existing[selected_index].target_reference:existing[selected_index].component_reference;
        const auto* assembly=workspace_.open_assembly(component_placement_assembly_document_id_);
        if (assembly && !other.owner_id.empty() && !assembly::point_support_pair(other.kind,kind) && zima::assembly::compatible_reference_kinds(other.kind,kind)) {
            auto geometry=assembly->session.document();
            *geometry.find_occurrence(component_placement_occurrence_id_)=component_placement_dialog_->pending_value();
            const auto source=component_side?reference:other,target=component_side?other:reference;
            if(zima::assembly::round_plane_pair(source.kind,target.kind)) {
                const auto& old=existing[selected_index];
                if(old.mate_type==zima::assembly::MateKind::Tangent &&
                    !old.component_reference.owner_id.empty() && !old.target_reference.owner_id.empty())initial_flip=old.flip;
                else {
                    const bool moving_round=zima::assembly::is_round_surface_reference(source.kind);
                    const auto& round=moving_round?source:target;
                    const auto sphere=geometry.resolve_sphere(round);
                    const auto cylinder=geometry.resolve_cylinder(round);
                    const auto plane=geometry.resolve_plane(moving_round?target:source);
                    if((sphere.status==zima::assembly::MateStatus::Valid || cylinder.status==zima::assembly::MateStatus::Valid) &&
                        plane.status==zima::assembly::MateStatus::Valid) {
                        const auto& c=round.kind==zima::assembly::MateReferenceKind::SphereFace?sphere.center:cylinder.axis.point;
                        const auto& p=plane.plane.point;const auto& n=plane.plane.normal;
                        initial_flip=(c.x-p.x)*n.x+(c.y-p.y)*n.y+(c.z-p.z)*n.z<0;
                    }
                }
            } else if (zima::assembly::is_axis_reference(kind)) {
                const auto a=geometry.resolve_axis(source),b=geometry.resolve_axis(target);
                if(a.status==zima::assembly::MateStatus::Valid && b.status==zima::assembly::MateStatus::Valid)
                    initial_flip=a.axis.direction.x*b.axis.direction.x+a.axis.direction.y*b.axis.direction.y+a.axis.direction.z*b.axis.direction.z<0;
            } else {
                const auto a=geometry.resolve_plane(source),b=geometry.resolve_plane(target);
                if(a.status==zima::assembly::MateStatus::Valid && b.status==zima::assembly::MateStatus::Valid)
                    initial_flip=a.plane.normal.x*b.plane.normal.x+a.plane.normal.y*b.plane.normal.y+a.plane.normal.z*b.plane.normal.z<0;
            }
        }
    }
    if (!component_placement_dialog_->set_placement_reference(
            selected_index, component_side, std::move(reference), semantic_label, initial_flip))
        return;
    const bool auto_advance = component_placement_auto_advance_;
    if (auto_advance)
        component_placement_dialog_->set_reference_inspected(
            selected_index, component_side, true);
    pending_component_placement_index_.reset();
    viewer_->clear_selection();
    // Complete the current pair, then continue down to the next empty cell.
    // Existing references are never offered for automatic replacement.
    const auto& rows = component_placement_dialog_->placement_references();
    const bool row_target_filled = selected_index < rows.size() &&
        !rows[selected_index].target_reference.owner_id.empty();
    const bool row_component_filled = selected_index < rows.size() &&
        !rows[selected_index].component_reference.owner_id.empty();
    if (auto_advance) {
        if (component_side && !row_target_filled) {
            start_component_placement_reference_selection(
                selected_index, false, true);
            return;
        }
        if (!component_side && !row_component_filled) {
            start_component_placement_reference_selection(
                selected_index, true, true);
            return;
        }
        for (auto index = selected_index + 1; component_placement_dialog_->accepts_reference_row(index); ++index) {
            if (index >= rows.size() || rows[index].component_reference.owner_id.empty()) {
                start_component_placement_reference_selection(index, true, true);
                return;
            }
            if (rows[index].target_reference.owner_id.empty()) {
                start_component_placement_reference_selection(index, false, true);
                return;
            }
        }
    }
    component_placement_auto_advance_ = false;
    component_placement_dialog_->set_active_reference_cell(std::nullopt);
    tree_->setProperty("commandSelectionActive", false);
    viewer_->set_selection_contract({});
    viewer_->set_candidate_filter([](const auto&) { return false; });
    state_->setText(tr("Reference zadána."));
}

void AssemblyWorkspaceWindow::accept_primitive_reference(
    const zima::viewer::ViewerCandidate& offered, bool from_view) {
    ReferencePickProfile profile;
    const auto candidate=placement_reference_source_candidate(offered);
    if (!placement_origin_allowed(candidate.owner_id)) return;
    if (primitive_reference_dialog_ == nullptr ||
        !pending_primitive_reference_index_ || candidate.owner_id.empty() ||
        candidate.semantic_key.empty() ||
        (candidate.instance_path==workspace_.active_occurrence_path() &&
        primitive_reference_dialog_->owns_reference_owner(candidate.owner_id)) ||
        !placement_reference_candidate_has_stable_geometry(candidate)) return;
    const auto bound=placement_entry_reference(workspace_,dynamic_cast<QObject*>(primitive_reference_dialog_),
        viewer_->base_mesh_revision(),{candidate.instance_path,candidate.owner_id,candidate.semantic_key,0.,candidate_supports_offset(candidate)});
    if(!bound)return;
    const auto& local_path=bound->instance_path;
    const auto* body_dialog=dynamic_cast<const BodyPropertiesDialog*>(primitive_reference_dialog_);
    const auto* body_index=body_dialog?body_dialog->reference_geometry_index().get():nullptr;
    const auto entry_index=body_index?std::shared_ptr<const document::PlacementReferenceGeometryIndex>{}:primitive_reference_index();
    const auto* source_index=body_index?body_index:entry_index.get();
    if(!bound->external_source&&!source_index->contains(*bound))return;
    const auto* active=workspace_.open_part(workspace_.active_document_id());
    const auto* part_document=active?&active->session.document():nullptr;
    const auto frame_owner=primitive_entry_frame_owner(part_document,primitive_reference_dialog_,
        primitive_parameter_owner_id_,sketch_properties_body_id_);
    const auto select_geometry=[&](const auto& index,const auto& references) {
        return select_placement_entry_geometry(index,references,part_document,frame_owner,
            external_placement_entry_frame(dynamic_cast<QObject*>(primitive_reference_dialog_)));
    };
    const std::size_t selected_index = *pending_primitive_reference_index_;
    if(const auto* part=workspace_.open_part(
            workspace_.active_document_id());part&&
            !sheet_reference_owner_available(part->session.document(),
                primitive_reference_dialog_,selected_index,
                candidate.owner_id))
        return;
    const auto* form_dialog=dynamic_cast<const PrimitivePropertiesDialog*>(primitive_reference_dialog_);
    profile.phase("confirm source lookup");
    const bool form_placement=form_dialog&&form_dialog->is_sheet_form();
    const bool orientation_reference = selected_index >= 3;
    auto baseline_references =
        primitive_reference_dialog_->references_without(selected_index);
    std::optional<kernel::ViewerReferenceGeometry> datum_confirmation_geometry;
    const auto* copy_dialog=dynamic_cast<const DerivedCopyDialog*>(primitive_reference_dialog_);
    const auto* sketch_dialog=dynamic_cast<const SketchPropertiesDialog*>(primitive_reference_dialog_);
    const bool placement_only_copy=copy_dialog && copy_dialog->derived_copy.source_ids.empty() &&
        copy_dialog->derived_copy.path_sketch.empty() && !copy_dialog->derived_copy.path_plane &&
        (copy_dialog->derived_copy.reference.owner_id.empty() ||
            document::is_derived_copy_origin_reference(copy_dialog->derived_copy.reference,
                copy_dialog->pending.id,copy_dialog->derived_copy.pattern.has_value()));
    if(bound->external_source || placement_only_copy || (sketch_dialog&&!sketch_dialog->is_sheet_edge_feature()) ||
            (form_dialog && form_dialog->feature_kind()==document::FeatureKind::Feature &&
            (form_dialog->pending_value().feature.type==document::FeatureType::Point ||
             form_dialog->pending_value().feature.type==document::FeatureType::Axis ||
             form_dialog->pending_value().feature.type==document::FeatureType::Plane ||
             form_dialog->pending_value().feature.type==document::FeatureType::Sketch))) {
        // Replacement may measure an angle against the old row before the
        // shared assignment removes it. Include that support as well.
        auto requested=primitive_reference_dialog_->references_without(std::numeric_limits<std::size_t>::max());
        requested.push_back(*bound);
        datum_confirmation_geometry=select_geometry(*source_index,requested);
    }
    const auto* confirmation_index=body_index?body_index:datum_confirmation_geometry?source_index:nullptr;
    auto baseline_placement = primitive_reference_dialog_->placement_seed();
    baseline_placement.references = baseline_references;
    std::optional<kernel::ViewerReferenceGeometry> baseline_subset;
    if(confirmation_index)baseline_subset=select_geometry(*confirmation_index,baseline_references);
    const auto& baseline_geometry=baseline_subset?*baseline_subset:primitive_reference_geometry_;
    static_cast<void>(zima::document::resolve_placement(
        baseline_placement, baseline_geometry));
    const zima::kernel::Vec3 orientation_origin{baseline_placement.x,
        baseline_placement.y, baseline_placement.z};
    const int baseline_translation_dof =
        zima::document::point_constraint_remaining_dof(
            baseline_references, baseline_geometry, orientation_origin);
    const int baseline_rotation_dof =
        zima::document::orientation_constraint_remaining_dof(
            baseline_references, baseline_geometry, true,
            orientation_origin);
    const bool direction_reference = !form_placement && !orientation_reference &&
        selected_index < 3 && baseline_translation_dof == 0 &&
        baseline_rotation_dof > 0;
    const int baseline_dof = orientation_reference
        ? std::max(1, baseline_rotation_dof)
        : direction_reference ? baseline_rotation_dof
        : baseline_translation_dof + baseline_rotation_dof;
    profile.phase("confirm baseline solve");
    if (direction_reference &&
        !placement_reference_candidate_can_define_direction(candidate)) {
        state_->setText(tr(
            "Po bodu vyberte další bod, rovinu, plochu, osu nebo hranu pro orientaci."));
        viewer_->clear_selection();
        return;
    }
    auto proposed_reference=*bound;
    if(selected_index==1&&!orientation_reference&&!direction_reference)
        choose_development_skin(proposed_reference,baseline_references,primitive_reference_geometry_);
    if (orientation_reference || direction_reference) {
        proposed_reference.orientation_drives_rotation = true;
        proposed_reference.orientation_role = direction_reference
            ? "direction" : selected_index == 3 ? "front" : "top";
        proposed_reference.orientation_only = true;
        if (direction_reference) proposed_reference.supports_offset = false;
    } else if (!form_placement && candidate_drives_rotation(candidate)) {
        assign_automatic_orientation_role(
            proposed_reference, baseline_references);
    }
    std::optional<kernel::ViewerReferenceGeometry> proposed_subset;
    if(confirmation_index) {
        auto references=baseline_references;references.push_back(proposed_reference);
        proposed_subset=select_geometry(*confirmation_index,references);
    }
    const auto& proposed_geometry=proposed_subset?*proposed_subset:primitive_reference_geometry_;
    profile.phase("confirm geometry selection");
    proposed_reference=prepare_placement_pick(primitive_reference_dialog_,selected_index,
        std::move(proposed_reference),proposed_geometry,orientation_origin);
    auto committed_reference = proposed_reference;
    const bool point_curve_pick = candidate.semantic_key.starts_with(kernel::placement_route_prefix) ||
        ((candidate.kind == viewer::CandidateKind::Edge ||
        candidate.kind == viewer::CandidateKind::SketchSegment ||
        candidate.kind == viewer::CandidateKind::SketchCurve) && form_dialog &&
        form_dialog->feature_kind() == document::FeatureKind::Feature &&
        form_dialog->pending_value().feature.type == document::FeatureType::Point);
    if(from_view && selected_index==0 && baseline_references.empty() &&
       primitive_reference_dialog_->first_empty_position_index()==0 &&
       (candidate.kind==zima::viewer::CandidateKind::Face || point_curve_pick)) {
        if(const auto ray=viewer_->ray_at(viewer_->last_pointer_position())) {
            auto hit = point_curve_pick
                ? std::optional<kernel::Vec3>{{ray->first.x + offered.distance * ray->second.x,
                                              ray->first.y + offered.distance * ray->second.y,
                                              ray->first.z + offered.distance * ray->second.z}}
                : confirmed_face_hit(viewer_->candidate_face_triangles(offered),ray->first,ray->second);
            if(hit) {
                const auto path=zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
                if(!path.occurrence_ids.empty())*hit=workspace_.occurrence_point_from_scene(workspace_.displayed_document_id(),path,*hit);
                if(const auto* part=workspace_.open_part(workspace_.active_document_id());part && body_dialog_step_id_.empty()) {
                    const auto& doc=part->session.document();
                    const auto* body=doc.body_owner_for_object(primitive_parameter_owner_id_);
                    if(!body)body=doc.body_history.find(sketch_properties_body_id_.empty()?doc.body_history.active_body_id():sketch_properties_body_id_);
                    if(body)*hit=container_dimension_frame(body->scope.placement).inverse_point(*hit);
                }
                auto seeded=baseline_placement;
                if(!seeded.value_locks.contains("x"))seeded.x=hit->x;
                if(!seeded.value_locks.contains("y"))seeded.y=hit->y;
                if(!seeded.value_locks.contains("z"))seeded.z=hit->z;
                seeded.references={proposed_reference};
                if(zima::document::resolve_placement(seeded,proposed_geometry))
                    committed_reference.picked_position=std::array{seeded.x,seeded.y,seeded.z};
            }
        }
    }
    baseline_references.push_back(proposed_reference);
    auto proposed_placement = baseline_placement;
    if(committed_reference.picked_position) {
        proposed_placement.x=(*committed_reference.picked_position)[0];
        proposed_placement.y=(*committed_reference.picked_position)[1];
        proposed_placement.z=(*committed_reference.picked_position)[2];
    }
    proposed_placement.references = baseline_references;
    if (!form_placement && !zima::document::resolve_placement(proposed_placement, proposed_geometry)) {
        state_->setText(tr("Navržené reference umístění prvku nelze vyřešit."));
        return;
    }
    const zima::kernel::Vec3 proposed_origin{proposed_placement.x, proposed_placement.y, proposed_placement.z};
    const int proposed_rotation_dof =
        zima::document::orientation_constraint_remaining_dof(
            baseline_references, proposed_geometry, true,
            proposed_origin);
    const int proposed_dof = orientation_reference || direction_reference
        ? proposed_rotation_dof
        : proposed_rotation_dof +
            zima::document::point_constraint_remaining_dof(
                baseline_references, proposed_geometry, proposed_origin);
    if (!form_placement && (proposed_dof > baseline_dof ||
        (primitive_reference_auto_advance_ && proposed_dof == baseline_dof))) {
        state_->setText(tr("Tato reference nepřidává žádnou nezávislou vazbu."));
        viewer_->clear_selection();
        return;
    }
    profile.phase("confirm proposed solve");
    QString reference_label;
    const auto label_from_constructions = [&](const auto& document) {
        const auto found = std::find_if(document.constructions.begin(),
            document.constructions.end(), [&](const auto& object) {
                return candidate.owner_id == object.id ||
                    candidate.owner_id == object.entity_id ||
                    candidate.owner_id == object.container_origin.id;
            });
        if (found != document.constructions.end()) {
            reference_label = QString::fromStdString(found->name);
        }
    };
    const auto active_document_id = workspace_.active_document_id();
    if (const auto* part = workspace_.open_part(active_document_id)) {
        label_from_constructions(part->session.document());
        if (candidate.owner_id == part->session.document().document_id + ":origin") {
            reference_label = tr("Počátek dílu");
        }
    }
    const auto semantic_label = candidate.semantic_key.starts_with("origin:axis:")
        ? tr("Osa %1").arg(QString::fromStdString(
            candidate.semantic_key.substr(12)).toUpper())
        : candidate.semantic_key.starts_with("origin:plane:")
            ? tr("Rovina %1").arg(QString::fromStdString(
                candidate.semantic_key.substr(13)).toUpper())
        : candidate.semantic_key.starts_with(kernel::edge_midpoint_prefix) ? tr("Střed hrany")
        : candidate.kind == zima::viewer::CandidateKind::Vertex ? tr("Bod")
        : candidate.kind == zima::viewer::CandidateKind::Axis ? tr("Osa")
        : candidate.kind == zima::viewer::CandidateKind::Plane ? tr("Rovina")
        : candidate.kind == zima::viewer::CandidateKind::Edge ? tr("Hrana")
        : tr("Plocha");
    reference_label = reference_label.isEmpty()
        ? semantic_label : reference_label + QStringLiteral(" — ") + semantic_label;
    if (const auto* part=workspace_.open_part(workspace_.active_document_id())) {
        if (const auto* owner=part->session.document().find_container(candidate.owner_id)) {
            const auto cap_label=zima::document::sweep3d_cap_label(*owner,candidate.semantic_key);
            if (!cap_label.empty()) reference_label=QString::fromStdString(owner->name+" — "+cap_label);
        }
    }
    if (proposed_reference.use_angle) committed_reference=proposed_reference;
    else committed_reference.measured_offset=zima::document::measure_placement_reference_offset(committed_reference,proposed_geometry,orientation_origin);
    const bool auto_advance = primitive_reference_auto_advance_;
    const auto bend_edge=selected_index==0&&properties_dialog_&&properties_dialog_->objectName()=="bendPropertiesDialog"
        ?viewer_->candidate_edge(candidate):std::optional<zima::kernel::ViewerEdge>{};
    const auto bend_ray=bend_edge?viewer_->ray_at(viewer_->last_pointer_position()):std::nullopt;
    profile.phase("confirm label/measurement");
    const auto scene_before_reference=viewer_->base_mesh_revision();
    const auto retained_preview_before_reference=primitive_retained_preview_generation_;
    // All supports required by this datum assignment were selected above from
    // the current packet. Share them with its synchronous branch/UI/preview
    // callbacks, then restore the complete source before any further input.
    // Whole-Origin entry may expand into additional supports and keeps the
    // complete packet. The shared solver and assignment remain unchanged.
    std::optional<QScopedValueRollback<decltype(primitive_confirmation_geometry_)>> confirmation_geometry;
    if(datum_confirmation_geometry && !candidate.semantic_key.starts_with("origin:"))
        confirmation_geometry.emplace(primitive_confirmation_geometry_, &*datum_confirmation_geometry);
    if(bound->external_source&&!source_index->contains(*bound)) {
        append_reference_geometry(primitive_reference_geometry_,
            external_placement_local_geometry(*part_document,frame_owner,*bound,
                external_placement_entry_frame(dynamic_cast<QObject*>(primitive_reference_dialog_))));
        primitive_reference_geometry_index_.reset();++primitive_reference_geometry_generation_;
    }
    if (!primitive_reference_dialog_->set_reference(
        selected_index, std::move(committed_reference), reference_label)) {
        state_->setText(tr("Stejná reference už je pro toto umístění zadaná."));
        viewer_->clear_selection();
        return;
    }
    confirmation_geometry.reset();
    profile.phase("confirm dialog set_reference");
    const bool sketch_preview_published=dynamic_cast<SketchPropertiesDialog*>(primitive_reference_dialog_)&&
        viewer_->base_mesh_revision()!=scene_before_reference;
    const bool retained_primitive_preview_published=
        primitive_retained_preview_generation_!=retained_preview_before_reference;
    if(bend_edge&&bend_ray&&zima::kernel::sheet_edge_role(*bend_edge)==zima::kernel::SheetEdgeRole::Boundary&&
        bend_edge->edge_treatment_endpoint_references.size()==2&&bend_edge->points.size()>=2) {
        // Choose a station on the already confirmed edge. This is not another
        // entity picker and cannot bypass the common selection filter.
        const auto distance=[&](const auto& point) {
            const auto [origin,direction]=*bend_ray;
            const double x=point.x-origin.x,y=point.y-origin.y,z=point.z-origin.z;
            const double projection=x*direction.x+y*direction.y+z*direction.z;
            const double norm=direction.x*direction.x+direction.y*direction.y+direction.z*direction.z;
            return x*x+y*y+z*z-projection*projection/norm;
        };
        if(distance(bend_edge->points.back())<distance(bend_edge->points.front())) {
            const auto& endpoint=bend_edge->edge_treatment_endpoint_references.back();
            primitive_reference_dialog_->set_reference(2,{local_path,endpoint.owner_id,endpoint.semantic_key},tr("Bod"));
        }
    }
    viewer_->remember_reference_face(offered);
    if (auto_advance)
        primitive_reference_dialog_->set_reference_inspected(selected_index, true);
    pending_primitive_reference_index_.reset();
    viewer_->clear_selection();
    profile.phase("confirm inspection cleanup");
    // Body set_reference() synchronously publishes its complete live preview.
    // Its inspection and selection transitions below update their own overlays
    // and contracts; publishing that same Body scene again serves no consumer.
    // Sketch Properties also publishes its completed draft synchronously. Its
    // callback retains all work-plane, manipulator and inspection initialization.
    // New reference Features and derived copies can complete this through their live
    // Origin/work-plane overlay. Its completion generation advances only after
    // the command verifies the retained source and base publication. Rebuilding
    // that unchanged base here also invalidated the command's Cancel retention.
    // Other dialogs and deferred previews still need this established refresh.
    if(!body_dialog&&!sketch_preview_published&&!retained_primitive_preview_published) {
        preserve_view_on_refresh_ = true;
        refresh_scene();
    }
    profile.phase("confirm scene completion");
    if (auto_advance) {
        const auto next = primitive_reference_dialog_->first_empty_position_index();
        if (next < 3) {
            start_primitive_reference_selection(next, true);
            return;
        }
    }
    primitive_reference_auto_advance_ = false;
    primitive_reference_dialog_->set_active_reference_index(std::nullopt);
    profile.phase("confirm input completion");
    set_primitive_properties_dimension_selection();
    profile.phase("confirm dimension selection");
}

bool AssemblyWorkspaceWindow::accept_primitive_tree_reference(
    const QTreeWidgetItem* item) {
    if (item == nullptr || primitive_reference_dialog_ == nullptr ||
        !pending_primitive_reference_index_) return false;
    const auto item_kind = item->data(0, Qt::UserRole + 3).toString();
    if (item_kind == QStringLiteral("document-origin") ||
        item_kind == QStringLiteral("construction-origin") ||
        item_kind == QStringLiteral("body-properties-origin")) {
        const auto origin_id = item->data(0, Qt::UserRole).toString().toStdString();
        if (!placement_origin_allowed(origin_id)) return false;
        if (item->data(0,Qt::UserRole+1).toString().toStdString()==workspace_.active_occurrence_path() &&
                primitive_reference_dialog_->owns_reference_owner(origin_id)) return false;
        if (*pending_primitive_reference_index_ >= 3) return false;
        const auto origin_entry = primitive_reference_dialog_->whole_origin_entry_scope();
        const auto placement_entry = whole_origin_placement_scope(primitive_reference_dialog_);
        struct CapturedPlaneReference {
            std::string owner_id;
            std::string instance_path;
            std::string semantic_key;
        };
        std::vector<CapturedPlaneReference> planes;
        for (int index = 0; index < item->childCount(); ++index) {
            const auto* child = item->child(index);
            const auto semantic = child->data(0, Qt::UserRole + 5)
                .toString().toStdString();
            if (!semantic.starts_with("origin:plane:") &&
                !semantic.starts_with("plane:")) continue;
            planes.push_back({
                child->data(0, Qt::UserRole + 6).isValid()
                    ? child->data(0, Qt::UserRole + 6).toString().toStdString()
                    : child->data(0, Qt::UserRole).toString().toStdString(),
                child->data(0, Qt::UserRole + 1).toString().toStdString(),
                semantic});
        }
        const auto origin_plane_rank = [](const auto& value) {
            return value.semantic_key.ends_with("plane:xz") ? 0
                : value.semantic_key.ends_with("plane:xy") ? 1 : 2;
        };
        std::ranges::sort(planes, {}, origin_plane_rank);
        bool accepted_any = false;
        const bool body_preview=dynamic_cast<BodyPropertiesDialog*>(primitive_reference_dialog_)!=nullptr;
        const bool publish_at_end=!body_preview&&!defer_reference_scene_refresh_;
        {
        // Solve and initialize every reference in the established order. Only
        // the final scene has a consumer during whole-Origin entry. Body
        // Properties retains its independently owned synchronous preview.
        const QScopedValueRollback batch(defer_reference_scene_refresh_,defer_reference_scene_refresh_||!body_preview);
        for (const auto& plane : planes) {
            const auto row = primitive_reference_dialog_->first_empty_position_index();
            if (row >= 3) break;
            start_primitive_reference_selection(row);
            if (!pending_primitive_reference_index_) break;
            const auto before = primitive_reference_dialog_->first_empty_position_index();
            zima::viewer::ViewerCandidate candidate;
            candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
            candidate.kind = zima::viewer::CandidateKind::Plane;
            candidate.owner_id = plane.owner_id;
            candidate.instance_path = plane.instance_path;
            candidate.semantic_key = plane.semantic_key;
            accept_primitive_reference(candidate);
            accepted_any = accepted_any ||
                primitive_reference_dialog_->first_empty_position_index() != before;
        }
        if(accepted_any)order_whole_origin_rows(primitive_reference_dialog_);
        }
        if(accepted_any&&publish_at_end) {
            // Primitive Properties deferred all intermediate draft work, not
            // only scene publication.  Resolve and publish the completed
            // three-plane frame once.  Other placement dialogs retain their
            // established final scene path.
            if(auto* primitive=dynamic_cast<PrimitivePropertiesDialog*>(primitive_reference_dialog_))
                primitive->refresh_sketch_preview();
            else {
                preserve_view_on_refresh_=true;
                refresh_scene();
            }
            set_primitive_properties_dimension_selection();
        }
        return accepted_any;
    }
    if (item_kind != QStringLiteral("origin-reference")) return false;
    zima::viewer::ViewerCandidate candidate;
    candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
    candidate.instance_path =
        item->data(0, Qt::UserRole + 1).toString().toStdString();
    candidate.owner_id = item->data(0, Qt::UserRole + 6).isValid()
        ? item->data(0, Qt::UserRole + 6).toString().toStdString()
        : item->data(0, Qt::UserRole).toString().toStdString();
    candidate.semantic_key =
        item->data(0, Qt::UserRole + 5).toString().toStdString();
    candidate.kind = candidate.semantic_key == "origin:point" ||
            candidate.semantic_key == "point"
        ? zima::viewer::CandidateKind::Vertex
        : candidate.semantic_key.starts_with("origin:axis:") || candidate.semantic_key.starts_with("axis:") || candidate.semantic_key.starts_with("centerline:from:")
            ? zima::viewer::CandidateKind::Axis
            : zima::viewer::CandidateKind::Plane;
    const auto before = primitive_reference_dialog_->first_empty_position_index();
    accept_primitive_reference(candidate);
    return primitive_reference_dialog_->first_empty_position_index() != before;
}

bool AssemblyWorkspaceWindow::accept_component_placement_tree_reference(
    const QTreeWidgetItem* item) {
    if (item == nullptr || component_placement_dialog_ == nullptr) return false;

    const auto item_kind = item->data(0, Qt::UserRole + 3).toString();
    const auto prefix = zima::assembly::InstancePath::decode(properties_dialog_instance_path_)
        .parent().value_or(zima::assembly::InstancePath{});
    // The owning Assembly origin is a complete placement shortcut even when
    // insertion has armed the source cell, or reference entry has ended.
    if (item_kind == "document-origin" &&
        item->data(0, Qt::UserRole).toString().toStdString() ==
            component_placement_assembly_document_id_ + ":origin" &&
        item->data(0, Qt::UserRole + 1).toString().toStdString() == prefix.encoded()) {
        const auto pending = component_placement_dialog_->pending_value();
        std::vector<zima::assembly::ComponentPlacementReference> rows;
        for (const auto key : {"origin:plane:xy", "origin:plane:yz", "origin:plane:xz"}) {
            rows.push_back({zima::assembly::MateKind::PlaneCoincident,
                {zima::assembly::MateReferenceKind::Face,
                    zima::assembly::InstancePath{}.child(pending.occurrence_id),
                    pending.source_document_id + ":origin", key},
                {zima::assembly::MateReferenceKind::Face, {},
                    component_placement_assembly_document_id_ + ":origin", key}});
        }
        pending_component_placement_index_.reset();
        component_placement_dialog_->set_placement_references(std::move(rows));
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_selection_contract({});
        viewer_->set_candidate_filter({});
        viewer_->clear_selection();
        state_->setText(tr("Roviny počátků XY, YZ a XZ jsou spárovány."));
        return true;
    }
    if (!pending_component_placement_index_) return false;
    const auto selected_row = *pending_component_placement_index_;
    const bool component_side = pending_component_placement_component_side_;

    // A complete origin fills the selected side with its point and X/Y axes.
    // Preserve that exact origin and occurrence; never substitute the source
    // document's origin or silently bind the component to itself.
    if (item_kind == "document-origin" || item_kind == "construction-origin") {
        std::vector<zima::viewer::ViewerCandidate> captured;
        for (const auto wanted : {"origin:point", "origin:axis:x", "origin:axis:y"}) {
            for (int index = 0; index < item->childCount(); ++index) {
                const auto* child = item->child(index);
                const auto semantic = child->data(0, Qt::UserRole + 5).toString().toStdString();
                if (semantic != wanted && !(std::string_view(wanted) == "origin:point" && semantic == "point")) continue;
                zima::viewer::ViewerCandidate candidate;
                candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
                candidate.kind = captured.empty() ? zima::viewer::CandidateKind::Vertex : zima::viewer::CandidateKind::Axis;
                candidate.owner_id = child->data(0, Qt::UserRole + 6).isValid()
                    ? child->data(0, Qt::UserRole + 6).toString().toStdString()
                    : child->data(0, Qt::UserRole).toString().toStdString();
                candidate.semantic_key = semantic;
                candidate.instance_path = child->data(0, Qt::UserRole + 1).toString().toStdString();
                if (!component_placement_reference_candidate_allowed(candidate, false)) return false;
                captured.push_back(std::move(candidate)); break;
            }
        }
        if (captured.size() != 3) return false;
        const auto prefix = zima::assembly::InstancePath::decode(properties_dialog_instance_path_)
            .parent().value_or(zima::assembly::InstancePath{});
        for (std::size_t index = 0; index < captured.size(); ++index) {
            auto path = zima::assembly::InstancePath::decode(captured[index].instance_path);
            path.occurrence_ids.erase(path.occurrence_ids.begin(), path.occurrence_ids.begin() +
                static_cast<std::ptrdiff_t>(prefix.occurrence_ids.size()));
            component_placement_dialog_->set_placement_reference(index, component_side,
                {index == 0 ? zima::assembly::MateReferenceKind::Point : zima::assembly::MateReferenceKind::Axis,
                 path, captured[index].owner_id, captured[index].semantic_key}, index == 0 ? tr("Bod") : tr("Osa"));
        }
        const auto& rows = component_placement_dialog_->placement_references();
        for (std::size_t index = 0; index < rows.size(); ++index) {
            if (rows[index].component_reference.owner_id.empty()) {
                start_component_placement_reference_selection(index, true, true); return true;
            }
            if (rows[index].target_reference.owner_id.empty()) {
                start_component_placement_reference_selection(index, false, true); return true;
            }
        }
        pending_component_placement_index_.reset();
        component_placement_dialog_->set_active_reference_cell(std::nullopt);
        tree_->setProperty("commandSelectionActive", false);
        viewer_->set_selection_contract({}); viewer_->set_candidate_filter({}); viewer_->clear_selection();
        state_->setText(tr("Reference počátků jsou zadány."));
        return true;
    }

    if (item_kind != QStringLiteral("origin-reference")) return false;
    zima::viewer::ViewerCandidate candidate;
    candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
    candidate.instance_path =
        item->data(0, Qt::UserRole + 1).toString().toStdString();
    candidate.owner_id = item->data(0, Qt::UserRole + 6).isValid()
        ? item->data(0, Qt::UserRole + 6).toString().toStdString()
        : item->data(0, Qt::UserRole).toString().toStdString();
    candidate.semantic_key =
        item->data(0, Qt::UserRole + 5).toString().toStdString();
    candidate.kind = (candidate.semantic_key == "origin:point" || candidate.semantic_key == "point")
        ? zima::viewer::CandidateKind::Vertex
        : candidate.semantic_key.starts_with("origin:axis:") || candidate.semantic_key.starts_with("axis:") || candidate.semantic_key.starts_with("centerline:from:")
            ? zima::viewer::CandidateKind::Axis
            : zima::viewer::CandidateKind::Face;
    const auto before = component_placement_dialog_->placement_references();
    accept_component_placement_reference(candidate);
    return component_placement_dialog_->placement_references() != before ||
        !pending_component_placement_index_ ||
        *pending_component_placement_index_ != selected_row ||
        pending_component_placement_component_side_ != component_side;
}

bool AssemblyWorkspaceWindow::accept_construction_tree_reference(
    const QTreeWidgetItem* item) {
    if (item == nullptr || construction_reference_dialog_ == nullptr ||
        !pending_construction_reference_index_) return false;
    const auto item_kind = item->data(0, Qt::UserRole + 3).toString();
    if ((item_kind == QStringLiteral("document-origin") ||
         item_kind == QStringLiteral("construction-origin") ||
         item_kind == QStringLiteral("body-properties-origin"))) {
        const auto origin_id =
            item->data(0, Qt::UserRole).toString().toStdString();
        if (!placement_origin_allowed(origin_id)) return false;
        if (construction_reference_dialog_->owns_reference_owner(origin_id)) return false;
        const std::size_t selected_index = *pending_construction_reference_index_;
        // Matches Python's PointConstraintDialog.add_reference() Origin-kind
        // branch (shared, unoverridden, by Point/Axis/every placement
        // dialog): clicking the whole "Počátek dílu"/"Počátek sestavy" tree
        // node -- as opposed to one of its Point/X Axis/.../XZ Plane
        // children -- picking a POSITION row expands the Origin into its
        // datum planes so all three land as position references in one
        // click, fully constraining the container immediately. Only
        // FRONT/TOP no longer accept `origin:plane:*` at all: a document's
        // own datum planes looked selectable there but were misleading, and
        // a container-origin plane is only the container's already-derived
        // preview frame, not an independent orientation anchor.
        const auto find_plane_child = [&](std::string_view plane_key)
            -> const QTreeWidgetItem* {
            for (int i = 0; i < item->childCount(); ++i) {
                const auto* child = item->child(i);
                const auto key = child->data(0, Qt::UserRole + 5)
                    .toString().toStdString();
                if (key == std::string("origin:") + std::string(plane_key) ||
                    key == plane_key) return child;
            }
            return nullptr;
        };
        // Extract each plane child's identifying data into plain QStrings
        // *before* accepting any one of them: accept_origin_reference_value()
        // synchronously calls accept_construction_reference(), which
        // triggers refresh_scene() -> tree_->clear(), destroying every
        // QTreeWidgetItem including `item` and its still-unprocessed
        // siblings. Recursing back into accept_construction_tree_reference()
        // with a QTreeWidgetItem* found before that clear (as this loop used
        // to do) is therefore a use-after-free on the 2nd/3rd iteration --
        // this is the root cause of the crash when clicking the whole
        // "Počátek" origin node while entering a Point/Axis/Plane container
        // reference.
        struct CapturedPlaneReference {
            QString owner_id;
            QString instance_path;
            QString semantic_key;
        };
        const auto capture_plane_child = [&](const QTreeWidgetItem* child)
            -> CapturedPlaneReference {
            return CapturedPlaneReference{
                child->data(0, Qt::UserRole + 6).isValid()
                    ? child->data(0, Qt::UserRole + 6).toString()
                    : child->data(0, Qt::UserRole).toString(),
                child->data(0, Qt::UserRole + 1).toString(),
                child->data(0, Qt::UserRole + 5).toString()};
        };
        if (selected_index >= 3) return false;
        const auto placement_entry = whole_origin_placement_scope(construction_reference_dialog_);
        std::vector<CapturedPlaneReference> captured_planes;
        // XZ first becomes FRONT (+Y after its required inversion), XY
        // second becomes TOP (+Z); YZ completes the positional triad.
        for (const auto plane_key : {"plane:xz", "plane:xy", "plane:yz"}) {
            const auto* plane_child = find_plane_child(plane_key);
            if (plane_child != nullptr) {
                captured_planes.push_back(capture_plane_child(plane_child));
            }
        }
        // Always target the real first empty position row(s) (0/1/2),
        // never assume whatever row happened to be armed when "Počátek"
        // was clicked. A 2nd bulk-fill attempt (e.g. after the user deleted
        // one reference and re-triggered the bulk-fill) can leave the armed
        // row at 1 or 2 while row 0 is still empty (or vice versa) -- the
        // old code always fed xy/yz/xz starting from whatever row was
        // currently armed, so the first one or two planes collided with an
        // already-populated row (duplicate-reference rejection) or were
        // rejected as not adding an independent DOF, and silently failed to
        // show up in the 3D view.
        bool accepted_any = false;
        {
        const QScopedValueRollback batch(defer_reference_scene_refresh_,true);
        for (const auto& reference : captured_planes) {
            const auto target_index =
                construction_reference_dialog_->first_empty_position_index();
            if (target_index >= 3) break;
            start_construction_reference_selection(target_index);
            if (!pending_construction_reference_index_) break;
            if (accept_origin_reference_value(reference.owner_id,
                    reference.instance_path, reference.semantic_key)) {
                accepted_any = true;
            }
        }
        if(accepted_any)order_whole_origin_rows(construction_reference_dialog_);
        }
        if (accepted_any) {
            preserve_view_on_refresh_ = true;
            refresh_scene();
            set_construction_properties_dimension_selection();
        }
        return accepted_any;
    }
    zima::viewer::ViewerCandidate candidate;
    candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
    candidate.instance_path =
        item->data(0, Qt::UserRole + 1).toString().toStdString();
    try {
        const auto path = zima::assembly::InstancePath::decode(
            candidate.instance_path);
        const auto prefix = workspace_.active_occurrence_path().empty()
            ? zima::assembly::InstancePath{}
            : zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
        const bool active_part =
            workspace_.open_part(workspace_.active_document_id()) != nullptr;
        const bool in_scope=placement_reference_path_allowed(path,prefix,active_part);
        if (!in_scope && !(active_part && !prefix.occurrence_ids.empty())) return false;
    } catch (const std::invalid_argument&) {
        return false;
    }
    if (item_kind == QStringLiteral("origin-reference")) {
        candidate.owner_id = item->data(0, Qt::UserRole + 6).isValid()
            ? item->data(0, Qt::UserRole + 6).toString().toStdString()
            : item->data(0, Qt::UserRole).toString().toStdString();
        candidate.semantic_key =
            item->data(0, Qt::UserRole + 5).toString().toStdString();
        candidate.kind =
            (candidate.semantic_key == "origin:point" ||
                candidate.semantic_key == "point")
            ? zima::viewer::CandidateKind::Vertex
            : candidate.semantic_key.starts_with("origin:axis:") || candidate.semantic_key.starts_with("axis:") || candidate.semantic_key.starts_with("centerline:from:")
                ? zima::viewer::CandidateKind::Axis
                : zima::viewer::CandidateKind::Plane;
    } else if (item_kind == QStringLiteral("part-construction") ||
               item_kind == QStringLiteral("assembly-construction")) {
        const auto id = item->data(0, Qt::UserRole).toString().toStdString();
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        const auto* assembly =
            workspace_.open_assembly(workspace_.active_document_id());
        const auto* object = part != nullptr
            ? part->session.document().find_construction(id)
            : assembly != nullptr
                ? assembly->session.document().find_construction(id) : nullptr;
        if (object == nullptr) return false;
        if (object->id == construction_reference_dialog_->construction_id()) {
            return false;
        }
        candidate.owner_id = object->kind ==
                zima::document::ConstructionKind::Point
            ? object->container_origin.id : object->entity_id;
        candidate.kind = object->kind == zima::document::ConstructionKind::Point
            ? zima::viewer::CandidateKind::Vertex
            : object->kind == zima::document::ConstructionKind::Axis
                ? zima::viewer::CandidateKind::Axis
                : zima::viewer::CandidateKind::Plane;
        candidate.semantic_key = object->kind ==
                zima::document::ConstructionKind::Point ? "point"
            : object->kind == zima::document::ConstructionKind::Axis ? "axis"
            : "plane";
    } else {
        return false;
    }
    const bool accepted = candidate.kind == zima::viewer::CandidateKind::Vertex ||
        candidate.kind == zima::viewer::CandidateKind::Axis ||
        candidate.kind == zima::viewer::CandidateKind::Plane;
    if (!accepted) return false;
    accept_construction_reference(candidate);
    return true;
}

bool AssemblyWorkspaceWindow::accept_origin_reference_value(
    const QString& owner_id, const QString& instance_path,
    const QString& semantic_key) {
    if (construction_reference_dialog_ == nullptr ||
        !pending_construction_reference_index_ || owner_id.isEmpty() ||
        semantic_key.isEmpty()) return false;
    zima::viewer::ViewerCandidate candidate;
    candidate.geometry = zima::viewer::CandidateGeometry::OriginalReference;
    candidate.instance_path = instance_path.toStdString();
    try {
        const auto path = zima::assembly::InstancePath::decode(
            candidate.instance_path);
        const auto prefix = workspace_.active_occurrence_path().empty()
            ? zima::assembly::InstancePath{}
            : zima::assembly::InstancePath::decode(workspace_.active_occurrence_path());
        const bool active_part =
            workspace_.open_part(workspace_.active_document_id()) != nullptr;
        const bool in_scope=placement_reference_path_allowed(path,prefix,active_part);
        if (!in_scope && !(active_part && !prefix.occurrence_ids.empty())) return false;
    } catch (const std::invalid_argument&) {
        return false;
    }
    candidate.owner_id = owner_id.toStdString();
    candidate.semantic_key = semantic_key.toStdString();
    candidate.kind =
        (candidate.semantic_key == "origin:point" ||
            candidate.semantic_key == "point")
        ? zima::viewer::CandidateKind::Vertex
        : candidate.semantic_key.starts_with("origin:axis:")
            ? zima::viewer::CandidateKind::Axis
            : zima::viewer::CandidateKind::Plane;
    const bool accepted = candidate.kind == zima::viewer::CandidateKind::Vertex ||
        candidate.kind == zima::viewer::CandidateKind::Axis ||
        candidate.kind == zima::viewer::CandidateKind::Plane;
    if (!accepted) return false;
    accept_construction_reference(candidate);
    return true;
}

} // namespace zima::app
