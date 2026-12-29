#include <zima/document/sheet_revolution_direction.hpp>
#include "../loft_dialog.hpp"
#include "../panel_hem_dialog.hpp"
#include <zima/workspace/surface_thicken_operations.hpp>
#include <zima/workspace/loft_operations.hpp>
#include <zima/workspace/mech_keyway_operations.hpp>
#include <zima/workspace/mech_groove_operations.hpp>
#include <zima/workspace/mech_v_pulley_operations.hpp>
#include <zima/document/v_pulley_parameters.hpp>
#include <zima/workspace/mech_spline_operations.hpp>
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/document/groove_catalog.hpp>
#include <zima/workspace/family_operations.hpp>
#include "../inline_dimension_edit.hpp"
#include <zima/workspace/placement_edit.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/workspace/sweep_operations.hpp>
#include <zima/workspace/opening_operations.hpp>
#include <zima/workspace/component_properties.hpp>
#include <zima/workspace/holes_operations.hpp>
#include <zima/workspace/section_operations.hpp>
#include <zima/workspace/sketch_properties.hpp>
#include "workspace_internal.hpp"
#include <zima/document/feature_direction.hpp>
#include <zima/document/bend.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/line_bend_operations.hpp>
#include <zima/workspace/flat_operations.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/workspace/sheet_form_operations.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/document/sheet_form_dimensions.hpp>
#include "../numeric_expression_edit.hpp"

namespace zima::app {
using namespace workspace_detail;

namespace {

double owned_placement_input(const document::HistoryContainer& parent,
        const std::string& owner,std::string_view key,double displayed) {
    for(const auto& item:parent.loft.sketches)
        if(item.sketch_feature&&item.sketch_feature->id==owner)
            return document::placement_dimension_stored_value(item.sketch_feature->placement.references,key,displayed);
    return displayed;
}

// Same interaction as a numeric inline dimension: choose to commit, dismiss
// to cancel, then continue editing dimensions in View without Properties.
class InlineThreadSizeEdit final : public QComboBox {
public:
    using QComboBox::QComboBox;
    void open_after_release() {
        QTimer::singleShot(10,this,[this] {
            if (QApplication::mouseButtons() & Qt::LeftButton) {
                open_after_release();
                return;
            }
            show();
            setFocus(Qt::MouseFocusReason);
            showPopup();
        });
    }
    void hidePopup() override {
        QComboBox::hidePopup();
        hide();
        deleteLater();
    }
};


} // namespace


QString AssemblyWorkspaceWindow::dimension_identifier(
    const std::string& owner, const std::string& key) const {
    const auto id = workspace_.active_document_id();
    if (const auto* part = workspace_.open_part(id))
        return QString::fromStdString(part->session.document().dimension_identifiers.identifier(owner,key));
    if (const auto* assembly = workspace_.open_assembly(id))
        return QString::fromStdString(assembly->session.document().dimension_identifiers.identifier(owner,key));
    return {};
}

void AssemblyWorkspaceWindow::edit_dimension_inline(
    const zima::viewer::ViewerCandidate& candidate) {
    if(workspace_.part_read_only(workspace_.active_document_id())){
        state_->setText(application_settings_.text("Read only","Read only"));return;
    }
    if(candidate.semantic_key.starts_with("placement-reference:")&&candidate.semantic_key.ends_with(":handle"))return;
    if (candidate.semantic_key.starts_with("measurement:")) return;
    if(candidate.semantic_key.starts_with("parameter:gear_")) {
        state_->setText(tr("This dimension is not directly editable"));return;
    }
    if(document::is_sheet_form_internal_dimension(candidate.semantic_key)) {
        const auto* part=workspace_.open_part(workspace_.active_document_id());
        const auto* feature=part?part->session.document().find_container(candidate.owner_id):nullptr;
        if(properties_dialog_||candidate.instance_path!=workspace_.active_occurrence_path()||!feature||
            !part_element_context_menu_enabled(candidate.owner_id)||!document::sheet_form_internal_dimension_editable(*feature,candidate.semantic_key)) {
            state_->setText(tr("This dimension is not directly editable"));return;
        }
    }
    if(parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false)){state_->setText(tr("Hodnota je zamčená. Nejprve ji odemkněte."));return;}
    const auto value = viewer_->candidate_dimension_value(candidate);
    const auto dimension = viewer_->dimension_source(candidate);
    if (!value||!dimension||dimension->reference.instance_path!=candidate.instance_path) return;
    if(candidate.semantic_key=="parameter:hem_stage") {
        const auto document_id=workspace_.active_document_id();
        const auto editable=[this,document_id,owner=candidate.owner_id,path=candidate.instance_path]()
            ->const document::HistoryContainer* {
            if(properties_dialog_||workspace_.active_document_id()!=document_id||
               workspace_.active_occurrence_path()!=path||!part_element_context_menu_enabled(owner)||
               workspace_.part_read_only(document_id))return nullptr;
            const auto* part=workspace_.open_part(document_id);
            const auto* source=part?part->session.document().find_container(owner):nullptr;
            if(!source||source->feature_kind!=document::FeatureKind::SurfaceThicken||
               !source->surface_thicken.hem||source->value_locks.contains("hem_stage"))return nullptr;
            return source;
        };
        const auto* source=editable();
        if(!source)return;
        if(!sketch_drag_dimension_id_.empty())end_sketch_dimension_drag();
        auto* selector=new InlineThreadSizeEdit(viewer_);
        selector->setObjectName("inlineHemStageEdit");
        selector->addItems(panel_hem_stages());
        selector->setCurrentIndex(source->surface_thicken.hem->stage-1);
        const auto at=viewer_->candidate_dimension_label_position(candidate).value_or(viewer_->last_pointer_position());
        selector->setFixedWidth(std::max(180,selector->sizeHint().width()));
        selector->move(std::clamp(at.x(),0,std::max(0,viewer_->width()-selector->width())),
                       std::clamp(at.y(),0,std::max(0,viewer_->height()-selector->sizeHint().height())));
        connect(selector,&QComboBox::activated,this,[this,document_id,editable,owner=candidate.owner_id](int index){
            try {
                const auto* current=editable();
                if(!current||index<0||index>=3||current->surface_thicken.hem->stage==index+1)return;
                auto changed=*current;
                changed.surface_thicken.hem->stage=index+1;
                if(workspace::commit_surface_thicken(workspace_,kernel_,document_id,std::move(changed))){
                    preserve_view_on_refresh_=true;refresh_tabs();show_parameter_dimensions(owner);
                }
            }catch(const std::exception& error){state_->setText(tr(error.what()));}
        });
        selector->open_after_release();return;
    }
    if(candidate.semantic_key=="parameter:twist_direction") {
        if(candidate.instance_path!=workspace_.active_occurrence_path())return;
        auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_);
        const auto document_id=workspace_.active_document_id();
        const auto* part=workspace_.open_part(document_id);
        const auto* stored=part?part->session.document().find_container(candidate.owner_id):nullptr;
        if(dialog) {if(!dialog->owns_parameter_owner(candidate.owner_id)||dialog->pending_value().feature_kind!=document::FeatureKind::TwistedSheet)return;}
        else if(properties_dialog_||!stored||stored->feature_kind!=document::FeatureKind::TwistedSheet||!part_element_context_menu_enabled(candidate.owner_id))return;
        if(!sketch_drag_dimension_id_.empty())end_sketch_dimension_drag();
        auto* selector=new InlineThreadSizeEdit(viewer_);
        selector->setObjectName("inlineTwistDirectionEdit");
        selector->addItem(resource_foreground_icon("rotation-clockwise"),QStringLiteral("R — ")+tr("Doprava"),false);
        selector->addItem(resource_foreground_icon("rotation-counterclockwise"),QStringLiteral("L — ")+tr("Doleva"),true);
        selector->setCurrentIndex(*value==1.?1:0);
        const auto position=viewer_->candidate_dimension_label_position(candidate).value_or(viewer_->last_pointer_position());
        selector->setFixedWidth(210);
        selector->move(std::clamp(position.x(),0,std::max(0,viewer_->width()-210)),std::clamp(position.y(),0,std::max(0,viewer_->height()-30)));
        const QPointer<PrimitivePropertiesDialog> draft(dialog);
        connect(selector,&QComboBox::activated,this,[this,document_id,owner=candidate.owner_id,draft,pending=dialog!=nullptr](int index) {
            if(index<0||index>1||workspace_.active_document_id()!=document_id)return;
            try {
                if(pending) {if(draft)static_cast<void>(draft->set_inline_parameter_value("twist_direction",index));return;}
                auto* part=workspace_.open_part(document_id);
                const auto* source=part?part->session.document().find_container(owner):nullptr;
                if(!source)return;
                auto changed=*source;changed.twisted_sheet.reverse=index==1;
                static_cast<void>(workspace::commit_primitive(workspace_,kernel_,document_id,std::move(changed),workspace::PrimitiveEditMode::Replace));
                preserve_view_on_refresh_=true;refresh_tabs();show_parameter_dimensions(owner);
            } catch(const std::exception& error) {state_->setText(tr(error.what()));}
        });
        selector->open_after_release();return;
    }
    if (candidate.semantic_key == "parameter:thread_designation") {
        if (!sketch_drag_dimension_id_.empty()) end_sketch_dimension_drag();
        auto* dialog = dynamic_cast<PrimitivePropertiesDialog*>(primitive_reference_dialog_);
        if (dialog == nullptr && properties_dialog_ == nullptr) {
            const auto document_id=workspace_.active_document_id();
            const auto* part=workspace_.open_part(document_id);
            const auto* opening=part == nullptr ? nullptr
                : part->session.document().find_container(candidate.owner_id);
            if (opening == nullptr || opening->feature_kind !=
                    zima::document::FeatureKind::Thread || !opening->thread.enabled) return;
            const auto standard=opening->thread.standard == zima::document::ThreadStandard::Metric
                ? "metric" : opening->thread.standard == zima::document::ThreadStandard::Whitworth
                    ? "whitworth" : "pipe";
            auto* selector=new InlineThreadSizeEdit(viewer_);
            selector->setObjectName("inlineThreadSizeEdit");
            const auto catalog=load_thread_catalog(standard);
            for (const auto& size : catalog) selector->addItem(size.designation);
            selector->setCurrentIndex(selector->findText(
                QString::fromStdString(opening->thread.designation)));
            const auto position=viewer_->candidate_dimension_label_position(candidate)
                .value_or(viewer_->last_pointer_position());
            selector->setFixedWidth(210);
            selector->move(std::clamp(position.x(),0,std::max(0,viewer_->width()-210)),
                std::clamp(position.y(),0,std::max(0,viewer_->height()-30)));
            connect(selector,&QComboBox::activated,this,
                [this,document_id,owner=candidate.owner_id,catalog,component=opening_component_edit_.second](int index) {
                    if (index<0 || static_cast<std::size_t>(index)>=catalog.size()) return;
                    auto* part=workspace_.open_part(document_id);
                    if (part == nullptr || workspace_.active_document_id()!=document_id) return;
                    const auto* existing=part->session.document().find_container(owner);
                    if (existing == nullptr) return;
                    auto opening=*existing;
                    const auto& size=catalog[index];
                    try {
                        ui::OperationActivity::Scope activity(operation_activity_,tr("Updating dimension…"));
                        zima::document::select_opening_thread_size(opening,opening.thread.standard,
                            {size.designation.toStdString(),size.nominal_diameter,size.pitch,
                             size.internal_root_diameter,size.external_root_diameter,size.preferred});
                        static_cast<void>(zima::workspace::commit_opening(workspace_,kernel_,document_id,
                            std::move(opening),zima::workspace::OpeningEditMode::Replace));
                        refresh_tabs();
                        show_parameter_dimensions(owner,component);
                    } catch (const std::exception& error) {
                        state_->setText(tr(error.what()));
                    }
                });
            connect(selector,&QObject::destroyed,this,
                [this,document_id,owner=candidate.owner_id,component=opening_component_edit_.second] {
                    if (workspace_.active_document_id()==document_id)
                        show_parameter_dimensions(owner,component);
                });
            selector->open_after_release();
            return;
        }
        if (dialog != nullptr && dialog->owns_reference_owner(candidate.owner_id))
            static_cast<void>(dialog->open_thread_catalog());
        return;
    }
    const auto label_position =
        viewer_->candidate_dimension_label_position(candidate);
    // A double click is preceded by a press that may have started dimension
    // placement dragging. Finish it before creating the value editor;
    // otherwise the release following the double click refreshes the scene
    // underneath the editor and makes the dimension disappear.
    if (!sketch_drag_dimension_id_.empty()) end_sketch_dimension_drag();
    if (inline_dimension_edit_ != nullptr) inline_dimension_edit_->deleteLater();
    auto* edit = new InlineDimensionEdit(viewer_);
    inline_dimension_edit_ = edit;
    edit->setObjectName("inlineDimensionValueEdit");
    edit->setMaxLength(4096);
    const auto identifier = dimension_identifier(candidate.owner_id, candidate.semantic_key);
    edit->setProperty("dimensionIdentifier", identifier);
    edit->setToolTip(identifier);
    const auto quantity=dimension->kind==kernel::ViewerDimensionKind::Angular?ui::InputQuantity::Angle:
        dimension->label_only&&dimension->unit_suffix.empty()?ui::InputQuantity::Scalar:ui::InputQuantity::Length;
    const auto unit=quantity==ui::InputQuantity::Length?ui::document_unit(this,"Length","mm"):
        quantity==ui::InputQuantity::Angle?ui::document_unit(this,"Angle","deg"):QString{};
    const double native_per_unit=quantity==ui::InputQuantity::Length?document::length_unit_mm(unit.toStdString()):
        quantity==ui::InputQuantity::Angle&&unit=="rad"?180./std::numbers::pi:1.;
    const auto initial_text=QString::fromStdString(kernel::dimension_number(
        *value/native_per_unit, viewer_->dimension_decimal_places()))+(unit.isEmpty()?QString{}:QStringLiteral(" ")+unit);
    edit->setText(initial_text);
    const QPoint pointer = label_position.value_or(viewer_->last_pointer_position());
    edit->move(std::clamp(pointer.x() - edit->width() / 2, 0,
                             std::max(0, viewer_->width() - edit->width())),
               std::clamp(pointer.y() - edit->height() / 2, 0,
                             std::max(0, viewer_->height() - edit->height())));
    const QPointer<InlineDimensionEdit> guarded(edit);
    const auto commit = [this, candidate, guarded,quantity,native_per_unit,initial_text,original=*value] {
        if (guarded.isNull() || guarded->property("committed").toBool() ||
            guarded->property("cancelled").toBool()) return;
        guarded->setProperty("committed", true);
        QString text = guarded->text().trimmed();
        bool valid{true};
        double parsed_value{};
        try { parsed_value = text==initial_text?original:quantity_expression_value(text,quantity,native_per_unit); }
        catch (const std::exception&) { valid = false; }
        if (!valid || !std::isfinite(parsed_value)) {
            guarded->setProperty("committed", false);
            guarded->setStyleSheet(guarded->styleSheet() +
                " QLineEdit { border-color:#C64B4B; }");
            guarded->selectAll();
            return;
        }
        const double next_value = parsed_value;
        if(next_value==original&&std::signbit(next_value)==std::signbit(original)) {
            guarded->hide();guarded->deleteLater();return;
        }
        try {
            ui::OperationActivity::Scope activity(operation_activity_,tr("Updating dimension…"));
            if(parameter_value_locked(candidate.owner_id,candidate.semantic_key).value_or(false))throw std::runtime_error(tr("Hodnota je zamčená.").toStdString());
            if(document::is_sheet_form_internal_dimension(candidate.semantic_key)) {
                if(candidate.instance_path!=workspace_.active_occurrence_path()||properties_dialog_||!part_element_context_menu_enabled(candidate.owner_id))
                    throw std::runtime_error("Dimension is outside the active editing occurrence");
                static_cast<void>(workspace::set_sheet_form_dimension(workspace_,kernel_,workspace_.active_document_id(),candidate.owner_id,candidate.semantic_key,next_value));
                guarded->hide();construction_dimension_object_id_=candidate.owner_id;
                preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();guarded->deleteLater();return;
            }
            if(candidate.semantic_key.starts_with("parameter:pattern:")&&!properties_dialog_) {
                if(candidate.instance_path!=workspace_.active_occurrence_path())throw std::runtime_error("Dimension is outside the active editing occurrence");
                const auto edit=workspace::prepare_derived_copy_edit(workspace_,workspace_.active_document_id(),candidate.owner_id);
                auto next=edit.initial;
                if(!document::assign_pattern_dimension(next.parameters,candidate.semantic_key.substr(10),next_value))
                    throw std::runtime_error("This dimension is not directly editable");
                next.parameters.pattern=kernel::validated_pattern(*next.parameters.pattern);
                static_cast<void>(workspace::commit_derived_copy(workspace_,kernel_,edit,std::move(next)));
                guarded->hide();guarded->deleteLater();preserve_view_on_refresh_=true;
                refresh_tabs();refresh_scene();return;
            }
            if(candidate.semantic_key.starts_with("placement-reference:")){
                if(candidate.owner_id!=workspace_.active_document_id()||(properties_dialog_ && !component_placement_dialog_))
                    throw std::runtime_error("Kóta nepatří aktivní sestavě.");
                auto* source=workspace_.open_assembly(candidate.owner_id);
                if(!source)throw std::runtime_error("Sestava již není dostupná.");
                const auto separator=candidate.semantic_key.rfind(':');
                if(separator==std::string::npos||separator<=20)throw std::runtime_error("Neplatná reference kóty.");
                const auto occurrence_id=candidate.semantic_key.substr(20,separator-20);
                const auto* occurrence=source->session.document().find_occurrence(occurrence_id);
                const auto index=std::stoul(candidate.semantic_key.substr(separator+1));
                if (component_placement_dialog_) {
                    if (component_placement_assembly_document_id_ != candidate.owner_id ||
                        component_placement_dialog_->occurrence_id() != candidate.semantic_key.substr(20,separator-20))
                        throw std::runtime_error("Kóta nepatří upravované komponentě.");
                    auto references = component_placement_dialog_->pending_value().placement_references;
                    if (index >= references.size()) throw std::runtime_error("Reference kóty již neexistuje.");
                    auto& pending = references[index];
                    if (pending.offset_locked) throw std::runtime_error("Hodnota je zamčená.");
                    if ((pending.lower_limit && next_value < *pending.lower_limit) ||
                        (pending.upper_limit && next_value > *pending.upper_limit))
                        throw std::runtime_error("Hodnota je mimo povolené meze.");
                    pending.offset = next_value;
                    guarded->hide();
                    component_placement_dialog_->set_placement_references(std::move(references));
                    guarded->deleteLater();
                    return;
                }
                if(!occurrence||index>=occurrence->placement_references.size())
                    throw std::runtime_error("Reference kóty již neexistuje.");
                const auto& row=occurrence->placement_references[index];
                if(row.offset_locked)throw std::runtime_error("Hodnota je zamčená.");
                if((row.lower_limit&&next_value<*row.lower_limit)||(row.upper_limit&&next_value>*row.upper_limit))
                    throw std::runtime_error("Hodnota je mimo povolené meze.");
                const auto edit=zima::workspace::prepare_component_edit(workspace_,candidate.owner_id,occurrence_id);
                auto value=edit.initial;value.references[index].offset=next_value;
                static_cast<void>(zima::workspace::commit_component_properties(workspace_,edit,value));
                guarded->hide();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();guarded->deleteLater();return;
            }
            if (component_placement_dialog_ &&
                candidate.semantic_key.starts_with("parameter:placement:") &&
                candidate.owner_id == component_placement_dialog_->occurrence_id() &&
                candidate.instance_path == properties_dialog_instance_path_) {
                const auto key = candidate.semantic_key.substr(
                    std::string_view{"parameter:placement:"}.size());
                if (!component_placement_dialog_->set_inline_placement_value(
                        key, next_value))
                    throw std::runtime_error("This dimension is not directly editable");
                guarded->hide();
                guarded->deleteLater();
                return;
            }
            const auto edit_sketch=[candidate,next_value](zima::sketcher::Sketch& sketch){
                auto next=run_background_task([source=sketch,candidate,next_value]() mutable {
                    if(candidate.semantic_key.starts_with("dimension:")){
                        if(!source.set_dimension_value(candidate.semantic_key.substr(10),next_value))
                            throw std::runtime_error("Zadanou hodnotu nelze použít: je mimo meze nebo odporuje vazbám skici.");
                    }else{
                        const auto radius=std::ranges::find(source.corner_radii,candidate.semantic_key.substr(17),&zima::sketcher::SketchCornerRadius::id);
                        if(radius==source.corner_radii.end())throw std::runtime_error("Corner radius no longer exists");
                        const auto first=radius->first_segment_id,second=radius->second_segment_id;
                        static_cast<void>(source.add_corner_fillet(first,second,next_value));
                    }
                    source.validate();return source;
                });
                sketch=std::move(next);
            };
            const bool sketch_dimension=candidate.semantic_key.starts_with("dimension:")||candidate.semantic_key.starts_with("corner_dimension:");
            if(sketch_dimension&&!properties_dialog_&&!construction_dimension_object_id_.empty()) {
                const auto document=workspace_.active_document_id();
                const std::vector<zima::document::SectionDefinition>* sections=nullptr;
                if(const auto* part=workspace_.open_part(document))sections=&part->session.document().sections;
                else if(const auto* assembly=workspace_.open_assembly(document))sections=&assembly->session.document().sections;
                if(sections)for(const auto& section:*sections)if(section.id==construction_dimension_object_id_&&section.sketch.id==candidate.owner_id) {
                    const auto edit=workspace::prepare_section_edit(workspace_,document,section.id);
                    auto pending=edit.initial;edit_sketch(pending.sketch);
                    static_cast<void>(workspace::commit_section(workspace_,edit,std::move(pending)));
                    guarded->hide();refresh_tabs();show_parameter_dimensions(edit.initial.id);guarded->deleteLater();return;
                }
            }
            if(sketch_dimension&&candidate.owner_id==active_sketch_id_){
                if(!mutate_active_sketch(edit_sketch))throw std::runtime_error("Sketch is no longer active");
                guarded->hide();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();guarded->deleteLater();return;
            }
            if(sketch_dimension&&properties_dialog_){
                bool edited=false;
                if (auto* dialog=dynamic_cast<SketchPropertiesDialog*>(properties_dialog_))
                    edited=dialog->mutate_sketch(candidate.owner_id, edit_sketch);
                if (auto* dialog=dynamic_cast<PrimitivePropertiesDialog*>(properties_dialog_)) {
                    if (property_owned_sketch_draft_ && property_owned_sketch_draft_->id==candidate.owner_id) {
                        auto next=*property_owned_sketch_draft_;
                        edit_sketch(next);
                        QComboBox* direction=nullptr;
                        if(dialog->is_sheet_revolution()) {
                            auto pending=dialog->pending_value();
                            const int side=document::attached_revolution_side(pending,*property_owned_sketch_draft_);
                            if(document::preserve_attached_revolution_direction(pending,side,next))
                                direction=dialog->findChild<QComboBox*>("extrusionDirection");
                        }
                        property_owned_sketch_draft_=std::move(next);
                        if(direction)direction->setCurrentIndex(direction->findData(
                            dialog->extrusion_direction_reversed()?"forward":"reverse"));
                        else dialog->refresh_sketch_preview();
                        // Profile-frame caching intentionally ignores geometry;
                        // an edited Sketch must also refresh its static annotations.
                        preserve_view_on_refresh_=true;refresh_scene();
                        if(!pending_primitive_reference_index_)set_primitive_properties_dimension_selection();
                        edited=true;
                    }
                }
                if(auto* dialog=dynamic_cast<SectionPropertiesDialog*>(properties_dialog_)) {
                    auto sketch=dialog->values().sketch;
                    if(sketch.id==candidate.owner_id){edit_sketch(sketch);dialog->set_sketch(0,sketch);edited=true;}
                }
                if(!edited)if(auto* dialog=dynamic_cast<SweepPlacementDialog*>(properties_dialog_)){
                    auto pending=dialog->pending;
                    zima::document::visit_feature_sketches(pending,[&](auto& data,std::size_t stage){
                        auto sketch=zima::sketcher::Sketch::from_serialized(data);if(sketch.id!=candidate.owner_id)return;
                        edit_sketch(sketch);dialog->set_sketch(static_cast<unsigned>(stage),sketch);edited=true;
                    });
                }
                if(!edited&&construction_reference_dialog_&&construction_reference_dialog_->is_sweep()){
                    auto pending=construction_reference_dialog_->pending_sweep_value();
                    zima::document::visit_feature_sketches(pending,[&](const auto& data,std::size_t stage){
                        auto sketch=zima::sketcher::Sketch::from_serialized(data);if(sketch.id!=candidate.owner_id)return;
                        edit_sketch(sketch);construction_reference_dialog_->set_sweep_profile_sketch(stage,sketch);edited=true;
                    });
                }
                if(!edited)throw std::runtime_error(tr("Tuto kótu upravte tlačítkem Skica v otevřených vlastnostech.").toStdString());
                guarded->hide();guarded->deleteLater();return;
            }
            if(sketch_dimension&&!properties_dialog_&&workspace_.open_assembly(workspace_.active_document_id())) {
                if(candidate.instance_path!=workspace_.active_occurrence_path())
                    throw std::runtime_error("Dimension is outside the active editing occurrence");
                const auto id=workspace_.active_document_id();
                auto pending=workspace::document_sketch(workspace_,id,candidate.owner_id);
                const auto& document=workspace_.open_assembly(id)->session.document();
                const auto* owner=document.find_sketch_container(pending.owner_container_id);
                if(!owner)if(const auto* cut=document.find_cut(pending.owner_container_id))owner=&cut->definition;
                if(!owner)throw std::runtime_error("Sketch no longer exists");
                const auto placement=workspace::sketch_properties_placement(*owner);
                const auto inspected=pending.owner_container_id;
                edit_sketch(pending);
                static_cast<void>(workspace::commit_sketch_properties(workspace_,kernel_,id,std::move(pending),placement));
                guarded->hide();guarded->deleteLater();preserve_view_on_refresh_=true;
                static_cast<void>(finish_parameter_dimensions(false));
                refresh_tabs();refresh_scene();show_parameter_dimensions(inspected);return;
            }
            if (candidate.semantic_key.starts_with("parameter:") &&
                edge_treatment_dialog_ != nullptr &&
                candidate.owner_id == edge_treatment_preview_owner_id_) {
                guarded->hide();
                if (!edge_treatment_dialog_->set_inline_parameter_value(
                        candidate.semantic_key.substr(10), next_value)) {
                    throw std::runtime_error(
                        "This treatment dimension is not currently editable");
                }
                state_->setText(tr(
                    "Hodnota kóty byla přenesena do otevřeného okna vlastností."));
                guarded->deleteLater();
                return;
            }
            if (shaft_thread_dialog_ && candidate.semantic_key.starts_with("parameter:") &&
                shaft_thread_dialog_->pending().id==candidate.owner_id) {
                if (!shaft_thread_dialog_->set_numeric(std::string_view(candidate.semantic_key).substr(10),next_value))
                    throw std::runtime_error("Tuto kótu nelze upravit.");
                guarded->deleteLater();return;
            }
            if (candidate.semantic_key == "parameter:radius") {
                if (construction_reference_dialog_ != nullptr &&
                    construction_reference_dialog_->owns_reference_owner(candidate.owner_id)) {
                    if (!construction_reference_dialog_->set_curve_point_radius(
                            candidate.owner_id, next_value))
                        throw std::runtime_error("Tento radius nelze právě upravit.");
                    guarded->hide();
                    guarded->deleteLater();
                    return;
                }
                std::string radius_owner;
                const auto edit_path = [&](zima::document::ConstructionObject& path,
                                           const std::string& owner) {
                    if (path.kind != zima::document::ConstructionKind::Curve3D)
                        return false;
                    for (std::size_t i = 1; i + 1 < path.curve_points.size(); ++i) {
                        if (path.curve_points[i].id != candidate.owner_id) continue;
                        if (!path.curve_rounding_enabled ||
                            path.curve_type != zima::document::Curve3DType::Polyline ||
                            next_value < 0)
                            throw std::runtime_error("Tento radius nelze právě upravit.");
                        path.curve_points[i].curve_radius = next_value;
                        radius_owner = owner;
                        return true;
                    }
                    return false;
                };
                const auto document_id=workspace_.active_document_id();
                const auto edit_constructions=[&](const auto& constructions) {
                    for (const auto& path : constructions) {
                        auto value=path;
                        if (!edit_path(value,value.id)) continue;
                        if (value!=path)
                            static_cast<void>(zima::workspace::commit_construction(workspace_,document_id,
                                std::move(value),zima::workspace::ConstructionEditMode::Replace));
                        break;
                    }
                };
                if (const auto* source = workspace_.open_part(document_id)) {
                    edit_constructions(source->session.document().constructions);
                    if (radius_owner.empty()) {
                        for (const auto& feature : source->session.document().history) {
                            if (feature.feature_kind!=zima::document::FeatureKind::Sweep3D) continue;
                            auto value=feature;
                            if (!edit_path(value.sweep3d.path,value.id)) continue;
                            if (value!=feature)
                                static_cast<void>(zima::workspace::commit_sweep(workspace_,kernel_,document_id,
                                    std::move(value),zima::workspace::SweepEditMode::Replace));
                            break;
                        }
                    }
                } else if (const auto* source = workspace_.open_assembly(document_id)) {
                    edit_constructions(source->session.document().constructions);
                }
                if (!radius_owner.empty()) {
                    guarded->hide();
                    construction_dimension_object_id_ = radius_owner;
                    preserve_view_on_refresh_ = true;
                    refresh_tabs();
                    refresh_scene();
                    state_->setText(tr("Radius byl změněn přímo ve view."));
                    guarded->deleteLater();
                    return;
                }
            }
            if(candidate.semantic_key.starts_with("parameter:"))if(auto* loft=dynamic_cast<LoftDialog*>(properties_dialog_)) {
                if(candidate.owner_id!=loft->pending.id&&loft->owns_reference_owner(candidate.owner_id)) {
                    const auto* source=workspace_.open_part(workspace_.active_document_id());
                    auto draft=source->session.document();
                    auto* stored=draft.find_container(loft->pending.id);
                    if(stored)*stored=loft->pending;
                    else {draft.insert_history_entry(document::PartHistoryKind::Feature,loft->pending.id);draft.history.push_back(loft->pending);}
                    if(!workspace::assign_driving_dimension(draft,{"dimension",candidate.owner_id,candidate.semantic_key},owned_placement_input(loft->pending,candidate.owner_id,candidate.semantic_key,next_value)))throw std::runtime_error("This dimension is not directly editable");
                    loft->pending=*draft.find_container(loft->pending.id);loft->refresh();loft->changed();
                    guarded->hide();guarded->deleteLater();return;
                }
            }
            PlacementReferenceDialog* inline_placement_dialog =
                construction_reference_dialog_ != nullptr
                ? static_cast<PlacementReferenceDialog*>(
                      construction_reference_dialog_)
                : primitive_reference_dialog_ != nullptr
                    ? primitive_reference_dialog_
                    : dynamic_cast<PlacementReferenceDialog*>(properties_dialog_);
            if (candidate.semantic_key.starts_with("parameter:") &&
                inline_placement_dialog != nullptr &&
                inline_placement_dialog->owns_parameter_owner(
                    candidate.owner_id)) {
                guarded->hide();
                if (!inline_placement_dialog->set_inline_parameter_value(
                        candidate.semantic_key.substr(10), next_value)) {
                    throw std::runtime_error(
                        "This dimension is not currently editable");
                }
                state_->setText(
                    tr("Hodnota kóty byla přenesena do otevřeného okna vlastností."));
                guarded->deleteLater();
                return;
            }
            if (candidate.semantic_key.starts_with("parameter:")) {
                const auto key = std::string_view(candidate.semantic_key).substr(10);
                const auto mutate_construction = [&](zima::document::ConstructionObject* construction,
                        const zima::kernel::ViewerReferenceGeometry& geometry) {
                    auto construction_key = key;
                    bool placement_key{};
                    constexpr std::string_view placement_prefix{"placement:"};
                    if (construction_key.starts_with(placement_prefix)) {
                        construction_key.remove_prefix(placement_prefix.size());
                        placement_key = true;
                    }
                    if (construction->kind ==
                            zima::document::ConstructionKind::Point ||
                        placement_key) {
                        if (!workspace::assign_displayed_placement_dimension(*construction, geometry,
                                construction_key, next_value)) return false;
                    } else if (construction->kind ==
                                   zima::document::ConstructionKind::Axis &&
                               (key == "length" || key == "reverse_length")) {
                        if (next_value <= 1.0e-9)
                            throw std::runtime_error(
                                "Dimension must be positive");
                        if (key == "length") construction->display_size = next_value;
                        else construction->axis_reverse_length = next_value;
                    } else if (construction->kind ==
                                   zima::document::ConstructionKind::Plane &&
                               key == "offset") {
                        construction->offset = next_value;
                    } else {
                        return false;
                    }
                    return true;
                };
                bool construction_changed{};
                bool retain_curve_inspection{};
                const zima::document::ConstructionObject* existing = nullptr;
                if (const auto* source = workspace_.open_part(workspace_.active_document_id()))
                    existing = source->session.document().find_construction(candidate.owner_id);
                else if (const auto* source = workspace_.open_assembly(workspace_.active_document_id()))
                    existing = source->session.document().find_construction(candidate.owner_id);
                if (existing) {
                    retain_curve_inspection=!existing->parent_construction_id.empty()&&
                        existing->parent_construction_id==construction_dimension_object_id_;
                    auto pending = *existing;
                    construction_changed = mutate_construction(&pending,
                        workspace::placement_edit_geometry(workspace_, workspace_.active_document_id(), candidate.owner_id));
                    if (construction_changed)
                        static_cast<void>(workspace::commit_construction(workspace_,
                            workspace_.active_document_id(), std::move(pending), workspace::ConstructionEditMode::Replace));
                }
                if (construction_changed) {
                    guarded->hide();
                    if(!retain_curve_inspection)construction_dimension_object_id_ = candidate.owner_id;
                    const auto inspection_owner=construction_dimension_object_id_;
                    preserve_view_on_refresh_ = true;
                    refresh_tabs();
                    if(retain_curve_inspection)show_parameter_dimensions(inspection_owner);
                    else refresh_scene();
                    state_->setText(
                        tr("Hodnota kóty byla změněna přímo ve view."));
                    guarded->deleteLater();
                    return;
                }
            }
            constexpr std::string_view placement_key_prefix{"parameter:placement:"};
            if (candidate.semantic_key.starts_with(placement_key_prefix) &&
                candidate.instance_path == workspace_.active_occurrence_path()) {
                const auto document_id = workspace_.active_document_id();
                const auto* assembly = workspace_.open_assembly(document_id);
                const auto* cut = assembly ? assembly->session.document().find_cut(candidate.owner_id) : nullptr;
                if (cut && cut->definition.feature_kind == document::FeatureKind::Feature &&
                    cut->definition.feature.type == document::FeatureType::Point) {
                    const auto key = candidate.semantic_key.substr(placement_key_prefix.size());
                    static_cast<void>(workspace::set_placement_values(
                        workspace_, kernel_, document_id, candidate.owner_id, {{key,
                            document::placement_dimension_stored_value(cut->definition.placement.references,key,next_value)}}));
                    guarded->hide();
                    guarded->deleteLater();
                    refresh_tabs();
                    show_parameter_dimensions(candidate.owner_id);
                    return;
                }
            }
            if (candidate.semantic_key == "parameter:profile_offset" &&
                candidate.instance_path == workspace_.active_occurrence_path()) {
                const auto id = workspace_.active_document_id();
                const auto* assembly = workspace_.open_assembly(id);
                const auto* cut = assembly ? assembly->session.document().find_cut(candidate.owner_id) : nullptr;
                if (cut && cut->definition.feature_kind == document::FeatureKind::Feature &&
                    cut->definition.feature.type == document::FeatureType::Axis) {
                    auto feature = cut->definition;
                    feature.feature.profile_plane_offset = next_value;
                    workspace::commit_assembly_profile(workspace_, kernel_, id, std::move(feature),
                        cut->target_occurrence_ids, workspace::ProfileEditMode::Replace);
                    guarded->hide();
                    guarded->deleteLater();
                    refresh_tabs();
                    show_parameter_dimensions(candidate.owner_id);
                    return;
                }
            }
            auto* part = workspace_.open_part(workspace_.active_document_id());
            if (part == nullptr) throw std::runtime_error(
                "Inline dimension editing currently requires an active Part");
            auto next = part->session.document();
            if(const auto* primitive=next.find_container(candidate.owner_id);
                primitive&&primitive->feature_kind==document::FeatureKind::TwistedSheet&&
                (candidate.semantic_key=="parameter:length"||candidate.semantic_key=="parameter:angle")) {
                auto changed=*primitive;
                workspace::assign_primitive_dimensions(changed,{{candidate.semantic_key.substr(10),next_value}});
                static_cast<void>(workspace::commit_primitive(workspace_,kernel_,next.document_id,std::move(changed),workspace::PrimitiveEditMode::Replace));
                guarded->hide();guarded->deleteLater();preserve_view_on_refresh_=true;
                refresh_tabs();show_parameter_dimensions(candidate.owner_id);return;
            }
            if(!properties_dialog_)for(const auto& parent:part->session.document().history)if(parent.feature_kind==document::FeatureKind::Loft) {
                const bool owned=std::ranges::any_of(parent.loft.sketches,[&](const auto& item){return item.sketch_feature&&(item.sketch_feature->id==candidate.owner_id||item.sketch_feature->feature.sketch_id==candidate.owner_id);});
                if(!owned)continue;
                if(!workspace::assign_driving_dimension(next,{"dimension",candidate.owner_id,candidate.semantic_key},owned_placement_input(parent,candidate.owner_id,candidate.semantic_key,next_value)))throw std::runtime_error("This dimension is not directly editable");
                static_cast<void>(workspace::commit_loft(workspace_,kernel_,workspace_.active_document_id(),*next.find_container(parent.id)));
                construction_dimension_object_id_=parent.id;guarded->hide();preserve_view_on_refresh_=true;refresh_tabs();refresh_scene();guarded->deleteLater();return;
            }

            // Direct View editing must use the same owned Sketch and transaction
            // as Holes Properties. The plane offset belongs to that Sketch.
            if (const auto* holes=next.find_container(candidate.owner_id);
                holes && holes->feature_kind==zima::document::FeatureKind::Holes &&
                (candidate.semantic_key=="parameter:diameter" || candidate.semantic_key=="parameter:profile_offset")) {
                const auto sketch=std::ranges::find(next.sketches,holes->holes.sketch_id,&zima::sketcher::Sketch::id);
                if (sketch==next.sketches.end()) throw std::runtime_error("Holes Sketch no longer exists");
                auto feature=*holes;
                if (candidate.semantic_key=="parameter:diameter") feature.holes.diameter=next_value;
                else sketch->plane_offset=next_value;
                static_cast<void>(workspace::commit_holes(workspace_,kernel_,workspace_.active_document_id(),feature,*sketch));
                guarded->hide();
                refresh_tabs();show_parameter_dimensions(candidate.owner_id);
                guarded->deleteLater();return;
            }
            bool changed{};
            if (const auto* body=next.body_history.find(candidate.owner_id);
                    body && candidate.semantic_key.starts_with("parameter:placement:")) {
                auto updated=*body;
                auto& placement=updated.scope.placement;
                const auto geometry=workspace::placement_edit_geometry(workspace_,workspace_.active_document_id(),candidate.owner_id);
                const auto key=std::string_view(candidate.semantic_key).substr(std::string_view("parameter:placement:").size());
                changed = workspace::assign_displayed_placement_dimension(placement, geometry, key, next_value);
                if(changed)next.body_history.update_body(std::move(updated));
            } else if (candidate.semantic_key.starts_with("dimension:")) {
                const auto sketch = std::find_if(next.sketches.begin(),
                    next.sketches.end(), [&](const auto& value) {
                        return value.id == candidate.owner_id;
                    });
                if(sketch!=next.sketches.end()) {
                    auto* owner=next.find_container(sketch->owner_container_id);
                    const int side=owner?document::attached_revolution_side(*owner,*sketch):0;
                    changed=sketch->set_dimension_value(candidate.semantic_key.substr(10),next_value);
                    if(changed&&side)document::preserve_attached_revolution_direction(*owner,side,*sketch);
                }
            } else if (candidate.semantic_key.starts_with("corner_dimension:")) {
                if (next_value <= 1.0e-9)
                    throw std::runtime_error("Corner radius must be positive");
                const auto sketch = std::find_if(next.sketches.begin(),
                    next.sketches.end(), [&](const auto& value) {
                        return value.id == candidate.owner_id;
                    });
                if (sketch != next.sketches.end()) {
                    const auto radius_id = candidate.semantic_key.substr(17);
                    const auto radius = std::ranges::find_if(
                        sketch->corner_radii, [&](const auto& value) {
                            return value.id == radius_id;
                        });
                    if (radius != sketch->corner_radii.end()) {
                        const auto first_segment_id = radius->first_segment_id;
                        const auto second_segment_id = radius->second_segment_id;
                        static_cast<void>(sketch->add_corner_fillet(
                            first_segment_id, second_segment_id, next_value));
                        changed = true;
                    }
                }
            } else if (candidate.semantic_key.starts_with("parameter:")) {
                const auto container = std::find_if(next.history.begin(),
                    next.history.end(), [&](const auto& value) {
                        return value.id == candidate.owner_id;
                    });
                if (container == next.history.end()) {
                    throw std::runtime_error("Dimension owner no longer exists");
                }
                const auto key = candidate.semantic_key.substr(10);
                using zima::document::FeatureKind;
                const auto positive = [&](double& target, bool allow_zero = false) {
                    if (next_value < (allow_zero ? 0.0 : 1.0e-9))
                        throw std::runtime_error("Dimension must be positive");
                    target = next_value;
                    changed = true;
                };
                if (key.starts_with("placement:")) {
                    const auto placement_key = std::string_view(key).substr(
                        std::string_view{"placement:"}.size());
                    // Use the same persisted reference universe as the displayed
                    // dimensions, including Body Origins in the owner's frame.
                    const auto geometry = workspace::placement_edit_geometry(
                        workspace_, workspace_.active_document_id(), candidate.owner_id);
                    changed = workspace::assign_displayed_placement_dimension(
                        *container, geometry, placement_key, next_value);
                } else if(!container->sheet_profile_binding.parent_id.empty()&&
                          (key=="direction"||key=="side0_length"||key=="side1_length"||
                           key=="side0_up_to_length_correction"||key=="side1_up_to_length_correction")) {
                    const auto* parent=next.find_container(container->sheet_profile_binding.parent_id);
                    if(!parent)throw std::runtime_error("Invalid Sheet Profile child binding");
                    auto width=container->sheet_profile_binding.width.value_or(parent->sheet_profile.width);
                    if(key=="direction") {
                        if(!document::set_feature_direction(width,next_value))
                            throw std::runtime_error(document::feature_direction_error);
                    } else if(key=="side0_length"||key=="side1_length") {
                        if(next_value<0&&container->value_locks.contains("direction"))
                            throw std::runtime_error(tr("Hodnota je zamčená. Nejprve ji odemkněte.").toStdString());
                        if(!document::set_feature_signed_length(width,key=="side0_length"?0:1,next_value))
                            throw std::runtime_error("Dimension must be positive");
                    } else {
                        if(!std::isfinite(next_value))throw std::runtime_error("Invalid Feature definition.");
                        width.sides[key=="side0_up_to_length_correction"?0:1].up_to.length_correction=next_value;
                    }
                    container->sheet_profile_binding.width=std::move(width);changed=true;
                } else if(container->feature_kind==FeatureKind::MechVPulley) {
                    document::assign_v_pulley_parameter(*container,key,next_value);changed=true;
                } else if(container->feature_kind==FeatureKind::MechGroove) {
                    auto& p=container->mech_groove;
                    if(key=="groove_width"&&document::is_relief(p.profile)) {
                        positive(p.width);
                        if(p.profile==document::GrooveProfile::ReliefE)p.radius=p.width*.5;
                    } else if(key=="groove_length"&&p.profile==document::GrooveProfile::ReliefE)positive(p.length);
                    else if(key=="groove_width"&&p.profile==document::GrooveProfile::Rectangular) {
                        if(!p.catalogue.empty()) {
                            const auto& row=document::groove_size(p.catalogue,p.support_diameter);
                            if(next_value<row.width_min||next_value>row.width_max)
                                throw std::runtime_error("Groove width is outside the selected range");
                            p.width_position=(next_value-row.width_min)/(row.width_max-row.width_min);
                        }
                        positive(p.width);
                    } else if(p.catalogue.empty()&&key=="groove_depth")positive(p.depth);
                    else if(p.catalogue.empty()&&key=="groove_radius"&&p.profile!=document::GrooveProfile::ReliefE&&
                        (p.profile==document::GrooveProfile::Circular||document::is_relief(p.profile)))positive(p.radius);
                } else if(container->feature_kind==FeatureKind::MechKeyway) {
                    auto& p=container->mech_keyway;
                    if(key=="mech_length"&&p.position!=document::KeywayPosition::TwoSided&&!(p.type==document::KeywayType::Woodruff&&!p.internal))positive(p.length);
                    else for(std::size_t i=0;i<2;++i){
                        if(key==(i?"mech_reverse_length":"mech_forward_length")&&p.position==document::KeywayPosition::TwoSided&&
                                p.limits[i].termination==document::KeywayTermination::Length&&next_value>=0){p.limits[i].length=next_value;changed=true;}
                        if(key==(i?"mech_reverse_correction":"mech_forward_correction")&&p.position==document::KeywayPosition::TwoSided&&
                                p.limits[i].termination==document::KeywayTermination::UpTo){p.limits[i].correction=next_value;changed=true;}
                    }
                } else if(container->feature_kind==FeatureKind::Bend&&
                        (key=="corner_first"||key=="corner_last")) {
                    if(!std::isfinite(next_value)||next_value<0.||next_value>1.)throw std::runtime_error("Corner closure must be between 0 and 1.");
                    const auto side=key=="corner_last"?1:0;
                    container->bend.corner[side]=next_value;changed=true;
                } else if (container->feature_kind == FeatureKind::Sketch &&
                           key == "profile_offset") {
                    const auto sketch = std::find_if(next.sketches.begin(),
                        next.sketches.end(), [&](const auto& value) {
                            return value.owner_container_id == container->id;
                        });
                    if (sketch != next.sketches.end()) {
                        sketch->plane_offset = next_value; changed = true;
                    }
                } else if (container->feature_kind == FeatureKind::SheetTransition) {
                    auto& p=container->sheet_transition;
                    if(key=="end_x"){p.end_position.x=next_value;changed=true;}
                    else if(key=="end_y"){p.end_position.y=next_value;changed=true;}
                    else if(key=="end_z"){p.end_position.z=next_value;changed=true;}
                    else if(key=="end_rx"){p.end_rotation.x=next_value;changed=true;}
                    else if(key=="end_ry"){p.end_rotation.y=next_value;changed=true;}
                    else if(key=="end_rz"){p.end_rotation.z=next_value;changed=true;}
                    else if(key=="thickness"&&p.thickness_override)positive(p.thickness);
                    else if(key=="inside_radius")positive(p.inside_radius);
                } else if (container->feature_kind == FeatureKind::ShaftThread) {
                    if (key=="root_diameter") positive(container->shaft_thread.root_diameter);
                    else if (key=="length" && container->shaft_thread.end_condition==zima::document::EndCondition::Length)
                        positive(container->shaft_thread.length);
                } else if (container->feature_kind == FeatureKind::Thread) {
                    auto& thread = container->thread;
                    if (key == "bore_length" && thread.end_condition_forward == zima::document::EndCondition::Length)
                        positive(thread.bore_length);
                    else if (key == "bore_diameter" && !thread.enabled)
                        positive(thread.nominal_diameter);
                    else if (key == "thread_length" && thread.enabled &&
                             thread.length_end_condition == zima::document::EndCondition::Length) {
                        positive(thread.length_forward);
                        if (thread.end_condition_forward == zima::document::EndCondition::Length)
                            thread.bore_length = std::max(thread.bore_length,
                                std::ceil((thread.length_forward + thread.runout_pitch_factor * thread.pitch) * 1000.0) / 1000.0);
                    } else if (key == "chamfer_depth" && thread.chamfer_enabled)
                        positive(thread.chamfer_depth);
                    else if ((key == "chamfer_angle" && thread.chamfer_enabled) ||
                             (key == "drill_point_angle" && container->hole.drill_point_enabled)) {
                        if (next_value <= 0 || next_value >= 180)
                            throw std::runtime_error("Opening angle must be in (0, 180) degrees");
                        if (key == "chamfer_angle") thread.chamfer_angle_degrees = next_value;
                        else container->hole.drill_point_angle_degrees = next_value;
                        changed = true;
                    }
                } else if (container->feature_kind == FeatureKind::Hole) {
                    auto& hole=container->hole;
                    if(key=="thread_length"&&hole.thread_enabled&&
                            hole.thread_end_condition==
                                zima::document::EndCondition::Length) {
                        positive(hole.thread_length);
                        if(hole.thread_length>hole.bore_length)
                            throw std::runtime_error(
                                "Délka závitu nesmí přesáhnout délku válcové části otvoru.");
                    }
                } else if (container->feature_kind == FeatureKind::Loft && key=="thickness"&&container->loft.result_type==document::ProfileResultType::Thin) {
                    positive(container->loft.thickness);
                } else if (container->feature_kind == FeatureKind::HelicalSweep && key=="pitch") {
                    positive(container->helical.pitch);
                } else if (container->feature_kind == FeatureKind::MechGear) {
                    if(key!="side0_length"&&key!="side1_length")throw std::runtime_error("This dimension is not directly editable");
                    document::assign_gear_parameter(*container,key,next_value);changed=true;
                } else if (container->feature_kind == FeatureKind::Feature || container->feature_kind == FeatureKind::MechSpline) {
                    if(container->feature_kind==FeatureKind::MechSpline&&key.starts_with("spline_")) {
                        auto& p=container->mech_spline;
                        if(key=="spline_minor"&&document::custom_spline(p.catalogue))positive(p.minor_diameter);
                        else if(key=="spline_major"&&document::custom_spline(p.catalogue))positive(p.major_diameter);
                        else if(key=="spline_cutter")positive(p.cutter_radius);
                        else if(key=="spline_offset"&&!p.internal) {
                            if(!std::isfinite(next_value)||next_value<0)throw std::runtime_error("Invalid straight-sided spline section");
                            p.tool_offset=next_value;changed=true;
                        }
                    }
                    if(key=="direction") {
                        if(!document::set_feature_direction(container->feature,next_value))throw std::runtime_error(document::feature_direction_error);
                        changed=true;
                    } else if(key=="profile_offset") {container->feature.profile_plane_offset=next_value;changed=true;}
                    else if(key=="relief_depth") {
                        auto& p=container->feature;
                        if(p.type==document::FeatureType::Projection&&p.projection.output==document::ProjectionOutput::Relief) {
                            p.projection.height=std::abs(next_value);changed=true;
                        } else if(p.type==document::FeatureType::Wrapping&&p.wrapping.output==document::WrappingOutput::Relief) {
                            p.wrapping.height=std::abs(next_value);changed=true;
                        }
                        if(changed)container->combine_mode=next_value<0?document::CombineMode::Subtract:document::CombineMode::Add;
                    }
                    else if(key=="thin_thickness")positive(container->feature.thin_thickness);
                    else if(key=="side0_length" || key=="side1_length") {
                        if(next_value<0&&container->value_locks.contains("direction"))throw std::runtime_error(tr("Hodnota je zamčená. Nejprve ji odemkněte.").toStdString());
                        if(std::abs(next_value)<1e-9||!document::set_feature_signed_length(container->feature,key=="side0_length"?0:1,next_value))
                            throw std::runtime_error("Dimension must be positive");
                        changed=true;
                    }
                    else if(key=="side0_angle" || key=="side1_angle") {
                        const auto side=key=="side0_angle"?0:1;
                        if(container->feature.sides[side].operation!=document::FeatureSideOperation::Revolution&&next_value<=0)
                            throw std::runtime_error("Revolution angle must be in (0, 360]");
                        if(next_value<0&&container->value_locks.contains("direction"))throw std::runtime_error(tr("Hodnota je zamčená. Nejprve ji odemkněte.").toStdString());
                        if(!document::set_feature_signed_angle(container->feature,side,next_value))
                            throw std::runtime_error("Revolution angle must be in (0, 360]");
                        changed=true;
                    } else if(key=="side0_draft_angle" || key=="side1_draft_angle") {
                        if(!std::isfinite(next_value)||std::abs(next_value)>=90)
                            throw std::runtime_error("Draft angle must be between -90 and 90 degrees.");
                        container->feature.sides[key=="side0_draft_angle"?0:1].draft_angle_degrees=next_value;changed=true;
                    } else if(key=="side0_up_to_length_correction"||key=="side1_up_to_length_correction") {
                        if(!std::isfinite(next_value))throw std::runtime_error("Invalid Feature definition.");
                        container->feature.sides[key=="side0_up_to_length_correction"?0:1].up_to.length_correction=next_value;changed=true;
                    } else if(key=="side0_up_to_angle_correction"||key=="side1_up_to_angle_correction") {
                        if(!std::isfinite(next_value)||std::abs(next_value)>=360)throw std::runtime_error("Invalid Feature definition.");
                        container->feature.sides[key=="side0_up_to_angle_correction"?0:1].up_to.angle_correction_degrees=next_value;changed=true;
                    }
                } else if(container->feature_kind==FeatureKind::SheetProfile&&
                          !container->sheet_profile.sheet_attachment) {
                    auto& width=container->sheet_profile.width;
                    if(key=="direction") {
                        if(!document::set_feature_direction(width,next_value))
                            throw std::runtime_error(
                                document::feature_direction_error);
                        changed=true;
                    } else if(key=="side0_length"||key=="side1_length") {
                        if(next_value<0&&container->value_locks.contains(
                                "direction"))
                            throw std::runtime_error(tr(
                                "Hodnota je zamčená. Nejprve ji odemkněte.").toStdString());
                        if(std::abs(next_value)<1e-9||
                           !document::set_feature_signed_length(width,
                                key=="side0_length"?0:1,next_value))
                            throw std::runtime_error(
                                "Dimension must be positive");
                        changed=true;
                    } else if(key=="side0_up_to_length_correction"||
                              key=="side1_up_to_length_correction") {
                        if(!std::isfinite(next_value))
                            throw std::runtime_error(
                                "Invalid Feature definition.");
                        width.sides[key=="side0_up_to_length_correction"?0:1]
                            .up_to.length_correction=next_value;
                        changed=true;
                    }
                } else if (container->feature_kind == FeatureKind::Extrusion) {
                    if (key == "length_forward") positive(
                        container->extrusion.length_forward);
                    else if (key == "length_reverse") positive(
                        container->extrusion.length_reverse);
                    else if (key == "profile_offset") {
                        container->extrusion.profile_plane_offset = next_value;
                        changed = true;
                    }
                } else if (container->feature_kind == FeatureKind::Revolution) {
                    if (key == "angle" || key == "length_reverse") {
                        if (next_value <= 0.0 || next_value > 360.0)
                            throw std::runtime_error(
                                "Revolution angle must be in (0, 360]");
                        if (key == "length_reverse")
                            container->revolution.angle_reverse = next_value;
                        else container->revolution.angle_degrees = next_value;
                        changed = true;
                    } else if (key == "profile_offset") {
                        container->revolution.profile_plane_offset = next_value;
                        changed = true;
                    }
                } else if (container->feature_kind == FeatureKind::Fillet ||
                           container->feature_kind == FeatureKind::Chamfer) {
                    if (key == "size" || key == "primary") {
                        positive(container->edge_treatment.primary_size);
                    } else if (key == "secondary") {
                        positive(container->edge_treatment.secondary_size);
                    } else if (key == "treatment_angle") {
                        if (next_value <= 0.0 || next_value >= 90.0) {
                            throw std::runtime_error(
                                "Chamfer angle must be in (0, 90) degrees");
                        }
                        container->edge_treatment.angle_degrees = next_value;
                        changed = true;
                    }
                } else if (container->feature_kind == FeatureKind::Loft && key=="thickness") {
                    positive(container->loft.thickness);
                } else if (container->feature_kind == FeatureKind::SurfaceThicken && key=="thickness") {
                    positive(container->surface_thicken.thickness);
                } else if (container->feature_kind == FeatureKind::Shell &&
                           key == "thickness") {
                    positive(container->shell.thickness);
                }
            }
            if(!changed&&sketch_dimension)for(auto& feature:next.history){
                zima::document::visit_feature_sketches(feature,[&](auto& data,std::size_t stage){
                    auto sketch=zima::sketcher::Sketch::from_serialized(data);if(sketch.id!=candidate.owner_id)return;
                    edit_sketch(sketch);
                    if(feature.feature_kind==zima::document::FeatureKind::Bend) {
                        const auto start=std::ranges::find(next.sketches,feature.bend.sketch_id,&zima::sketcher::Sketch::id);
                        if(start==next.sketches.end())throw std::runtime_error("Bend start profile is missing.");
                        zima::document::accept_bend_sketch(feature,*start,stage,std::move(sketch),zima::document::sheet_metal_defaults(next));
                    } else data=sketch.serialized();
                    changed=true;
                    construction_dimension_object_id_=feature.id;
                });
            }
            if (!changed) throw std::runtime_error(
                "This dimension is not directly editable");
            const auto profile_parent=std::ranges::find_if(next.history,
                [&](const auto& feature) {
                    return sketch_dimension&&
                        feature.feature_kind==
                            document::FeatureKind::SheetProfile&&
                        feature.sheet_profile.sketch_id==candidate.owner_id;
                });
            const auto* edited_feature=next.find_container(candidate.owner_id);
            const document::HistoryContainer* dimension_feature{};
            const sketcher::Sketch* dimension_feature_sketch{};
            if(sketch_dimension) {
                const auto primary=std::ranges::find(next.sketches,
                    candidate.owner_id,&sketcher::Sketch::id);
                if(primary!=next.sketches.end()) {
                    dimension_feature=next.find_container(
                        primary->owner_container_id);
                    dimension_feature_sketch=&*primary;
                }
                if(!dimension_feature)
                    for(const auto& feature:next.history) {
                        bool owns_dimension{};
                        document::visit_feature_sketches(feature,
                            [&](const auto& data,std::size_t) {
                                owns_dimension=owns_dimension||
                                    sketcher::Sketch::from_serialized(data).id==
                                        candidate.owner_id;
                            });
                        if(!owns_dimension)continue;
                        dimension_feature=&feature;
                        const auto sketch_id=feature.feature_kind==
                                document::FeatureKind::Bend
                            ?feature.bend.sketch_id:
                            feature.feature_kind==document::FeatureKind::Flat
                                ?feature.flat.sketch_id:std::string{};
                        const auto primary=std::ranges::find(next.sketches,
                            sketch_id,&sketcher::Sketch::id);
                        if(primary!=next.sketches.end())
                            dimension_feature_sketch=&*primary;
                        break;
                    }
            }
            if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::Bend&&
                    (candidate.semantic_key=="parameter:corner_first"||candidate.semantic_key=="parameter:corner_last")) {
                const auto start=std::ranges::find(next.sketches,edited_feature->bend.sketch_id,&sketcher::Sketch::id);
                if(start==next.sketches.end())throw std::runtime_error("Bend start profile is missing.");
                static_cast<void>(workspace::commit_bend(workspace_,kernel_,next.document_id,*edited_feature,*start));
                construction_dimension_object_id_=edited_feature->id;
            } else if(edited_feature&&!edited_feature->sheet_profile_binding.parent_id.empty()&&
                    candidate.semantic_key.starts_with("parameter:")) {
                const auto& sketch_id=edited_feature->feature_kind==document::FeatureKind::Bend
                    ?edited_feature->bend.sketch_id:edited_feature->flat.sketch_id;
                const auto start=std::ranges::find(next.sketches,sketch_id,&sketcher::Sketch::id);
                if(start==next.sketches.end())throw std::runtime_error("Sheet Profile child Sketch is missing.");
                static_cast<void>(workspace::commit_sheet_profile_master_edit(workspace_,kernel_,next.document_id,*edited_feature,*start));
                construction_dimension_object_id_=edited_feature->id;
            } else if(profile_parent!=next.history.end()) {
                const auto route=std::ranges::find(next.sketches,
                    profile_parent->sheet_profile.sketch_id,
                    &zima::sketcher::Sketch::id);
                if(route==next.sketches.end())
                    throw std::runtime_error(
                        "Sheet Profile route Sketch no longer exists");
                static_cast<void>(workspace::commit_sheet_profile(
                    workspace_,kernel_,next.document_id,*profile_parent,*route));
                construction_dimension_object_id_=profile_parent->id;
            } else if(edited_feature&&edited_feature->feature_kind==
                    document::FeatureKind::SheetProfile&&
                    candidate.semantic_key.starts_with("parameter:")) {
                const auto route=std::ranges::find(next.sketches,
                    edited_feature->sheet_profile.sketch_id,
                    &zima::sketcher::Sketch::id);
                if(route==next.sketches.end())
                    throw std::runtime_error(
                        "Sheet Profile route Sketch no longer exists");
                static_cast<void>(workspace::commit_sheet_profile(
                    workspace_,kernel_,next.document_id,*edited_feature,*route));
                construction_dimension_object_id_=edited_feature->id;
            } else if(dimension_feature&&dimension_feature_sketch&&
                    dimension_feature->feature_kind==document::FeatureKind::Sketch) {
                // Use the ordinary Sketch transaction, including its dependency
                // proof, instead of treating every Sketch dimension as material.
                static_cast<void>(workspace::commit_part_sketch_properties(workspace_,kernel_,
                    next.document_id,*dimension_feature_sketch,
                    workspace::sketch_properties_placement(*dimension_feature)));
                construction_dimension_object_id_=dimension_feature->id;
            } else if(dimension_feature&&dimension_feature_sketch&&
                    dimension_feature->feature_kind==
                        document::FeatureKind::Flat) {
                static_cast<void>(workspace::commit_flat(workspace_,kernel_,
                    next.document_id,*dimension_feature,
                    *dimension_feature_sketch));
                construction_dimension_object_id_=dimension_feature->id;
            } else if(dimension_feature&&dimension_feature_sketch&&
                    dimension_feature->feature_kind==
                        document::FeatureKind::Bend) {
                static_cast<void>(workspace::commit_bend(workspace_,kernel_,
                    next.document_id,*dimension_feature,
                    *dimension_feature_sketch));
                construction_dimension_object_id_=dimension_feature->id;
            } else if(dimension_feature&&dimension_feature_sketch&&
                    dimension_feature->feature_kind==
                        document::FeatureKind::LineBend) {
                static_cast<void>(workspace::commit_line_bend(workspace_,
                    kernel_,next.document_id,*dimension_feature,
                    *dimension_feature_sketch));
                construction_dimension_object_id_=dimension_feature->id;
            } else if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::MechGear) {
                static_cast<void>(workspace::commit_mech_gear(workspace_,kernel_,next.document_id,*edited_feature));
                construction_dimension_object_id_=edited_feature->id;
            } else if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::MechSpline) {
                static_cast<void>(workspace::commit_mech_spline(workspace_,kernel_,next.document_id,*edited_feature));
                construction_dimension_object_id_=edited_feature->id;
            } else if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::MechVPulley) {
                static_cast<void>(workspace::commit_mech_v_pulley(workspace_,kernel_,next.document_id,*edited_feature));
            } else if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::MechGroove) {
                static_cast<void>(workspace::commit_mech_groove(workspace_,kernel_,next.document_id,*edited_feature));
                construction_dimension_object_id_=edited_feature->id;
            } else if(edited_feature&&edited_feature->feature_kind==document::FeatureKind::MechKeyway) {
                static_cast<void>(workspace::commit_mech_keyway(workspace_,kernel_,next.document_id,*edited_feature));
                construction_dimension_object_id_=edited_feature->id;
            } else if(edited_feature && edited_feature->feature_kind==document::FeatureKind::Feature &&
               candidate.semantic_key.starts_with("parameter:")) {
                workspace::commit_profile(workspace_,kernel_,next.document_id,*edited_feature,
                    workspace::ProfileEditMode::Replace);
            } else {
                workspace::commit_part_parameter_edit(*part, kernel_, std::move(next),
                    candidate.owner_id, candidate.semantic_key.starts_with("parameter:"),
                    part_calculation_policy());
            }
            // Remove the editor before rebuilding the scene. Keeping the
            // child QLineEdit over the old label while refresh_scene() swaps
            // the dimension mesh makes a successful edit look as if the
            // dimension disappeared and its input window remained open.
            guarded->hide();
            if(!sketch_dimension||construction_dimension_object_id_.empty())construction_dimension_object_id_ = candidate.owner_id;
            preserve_view_on_refresh_ = true;
            refresh_tabs();
            refresh_scene();
            state_->setText(tr("Hodnota kóty byla změněna přímo ve view."));
            guarded->deleteLater();
        } catch (const std::exception& error) {
            const auto message=tr(error.what());
            // The attempted edit is transactional. Explicitly restore the
            // unchanged scene and close the editor after a rejected solve or
            // calculation. A submitted value must never leave a stale input
            // floating over the restored dimension.
            guarded->hide();
            preserve_view_on_refresh_ = true;
            refresh_scene();
            state_->setText(message);
            guarded->deleteLater();
        }
    };
    connect(edit, &QLineEdit::returnPressed, this, commit);
    connect(edit, &QLineEdit::editingFinished, this, commit);
    connect(edit, &QObject::destroyed, this, [this, edit] {
        if (inline_dimension_edit_ == edit) inline_dimension_edit_ = nullptr;
    });
    edit->show();
    edit->raise();
    edit->setFocus(Qt::MouseFocusReason);
    edit->selectAll();
}

} // namespace zima::app
