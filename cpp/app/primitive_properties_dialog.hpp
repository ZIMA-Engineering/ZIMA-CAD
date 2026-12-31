#pragma once
#include "placement_reference_dialog.hpp"

#include <zima/document/part_document.hpp>
#include <zima/ui/container_placement_section.hpp>
#include <zima/ui/properties_subwindow.hpp>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <QString>

class QAction;
class QComboBox;
class QCheckBox;
class QDoubleSpinBox;
class QEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;
class QToolButton;
class QTreeWidget;
class QWidget;

namespace zima::ui {
class ReferenceCellItem;
}  // namespace zima::ui
namespace zima::viewer {struct ViewerCandidate;}

namespace zima::app {

class FeatureParameterPanel;
class FeatureAxisInput;
class ProfileSketchInput;
class ProjectionParameterPanel;
class WrappingParameterPanel;
class MechKeywayParameterPanel;
class MechGrooveParameterPanel;
class MechVPulleyParameterPanel;
class MechSplineParameterPanel;
class MechGearParameterPanel;
class SheetFormPlacementSection;

enum class FeatureUpToTargetDecision {
    Accepted,
    DirectionChanged,
    SameSideConflict,
    DirectionLocked
};

// Single source of truth for history features that consume the complete
// shared container-placement contract in both Properties and the View.
[[nodiscard]] bool uses_container_placement(
    zima::document::FeatureKind kind);

class PrimitivePropertiesDialog final : public zima::ui::PropertiesSubWindow,
                                        public PlacementReferenceDialog {
public:
    ProfileSketchInput* profile_sketch_input()const;
    FeatureAxisInput* rotation_axis_input(std::size_t side)const;
    std::function<void(zima::document::HistoryContainer&)> resolve_rotation_axis_preview;
    void set_linked_sketch(std::optional<zima::document::LinkedSketchSource>,const QString& label);
    std::function<bool(const zima::viewer::ViewerCandidate&,bool)> profile_source_candidate;
    ProjectionParameterPanel* projection_panel()const;
    WrappingParameterPanel* wrapping_panel()const;
    MechKeywayParameterPanel* mech_keyway_panel()const {return mech_keyway_panel_;}
    MechGrooveParameterPanel* mech_groove_panel()const {return mech_groove_panel_;}
    MechVPulleyParameterPanel* mech_v_pulley_panel()const {return mech_v_pulley_panel_;}
    MechSplineParameterPanel* mech_spline_panel()const {return mech_spline_panel_;}
    MechGearParameterPanel* mech_gear_panel()const {return mech_gear_panel_;}
    void initialize_mech_keyway_placement(const zima::document::Placement&);
    void set_sheet_default_thickness(double value) { sheet_default_thickness_=value; }
    void set_sheet_reference_geometry(zima::kernel::ViewerReferenceGeometry value) {
        sheet_reference_geometry_view_=nullptr;sheet_reference_geometry_=std::move(value);
        if(is_sheet_edge_feature())lock_sheet_attachment_fields();
    }
    // The owning command keeps this immutable packet alive until this dialog's
    // derived destructor has finished, then releases it in QObject::destroyed.
    void borrow_sheet_reference_geometry(const zima::kernel::ViewerReferenceGeometry& value) {
        sheet_reference_geometry_={};sheet_reference_geometry_view_=&value;
        if(is_sheet_edge_feature())lock_sheet_attachment_fields();
    }
    void set_sheet_form_body_origin(std::string value) { sheet_form_body_origin_=std::move(value); }
    void set_sheet_form_draft_resolver(std::function<bool(zima::document::HistoryContainer&)> value) { sheet_form_draft_resolver_=std::move(value); }
    bool resolve_sheet_form_draft(zima::document::HistoryContainer& value) const { return sheet_form_draft_resolver_&&sheet_form_draft_resolver_(value); }
    void set_sheet_form_definition_request(std::function<void()> value) { sheet_form_definition_request_=std::move(value); }
    void replace_sheet_form_definition(zima::document::SheetFormParameters);
    [[nodiscard]] const std::vector<zima::kernel::ViewerEdge>& sheet_form_preview() const { return sheet_form_preview_; }
    bool sheet_reference_allowed(std::size_t,const zima::document::ConstructionReference&) const;
    [[nodiscard]] bool is_sheet_form() const { return initial_.feature_kind==zima::document::FeatureKind::SheetForm; }
    void preserve_opening_direction() { opening_direction_initialized_=true; }
    bool is_sheet_revolution() const { return initial_.revolution.sheet_metal; }
    bool is_sheet_edge_feature() const { return initial_.revolution.sheet_metal ||
        initial_.feature_kind==zima::document::FeatureKind::TwistedSheet; }
    zima::document::Placement placement_seed() const override { return placement_->numeric_placement(); }
    using LegacyCommitCallback =
        std::function<void(zima::document::HistoryContainer)>;
    using CommitCallback = std::function<void(
        zima::document::HistoryContainer, std::vector<std::string>)>;
    using AssemblyTarget = std::pair<std::string, std::string>;
    using ReferenceRequestCallback = std::function<void(std::size_t)>;

    PrimitivePropertiesDialog(
        const zima::document::HistoryContainer& initial,
        bool edit_mode,
        bool allow_subtract,
        CommitCallback commit,
        QWidget* parent,
        std::vector<AssemblyTarget> assembly_targets = {},
        std::vector<std::string> selected_targets = {},
        bool assembly_cut_mode = false);
    PrimitivePropertiesDialog(
        const zima::document::HistoryContainer& initial,
        bool edit_mode,
        bool allow_subtract,
        LegacyCommitCallback commit,
        QWidget* parent);
    void set_extrusion_target(
        zima::kernel::FaceReference reference, zima::kernel::Vec3 origin,
        zima::kernel::Vec3 normal, std::string label = {},
        zima::document::EndTargetKind kind = zima::document::EndTargetKind::Plane);
    [[nodiscard]] bool allows_point_end_target() const;
    [[nodiscard]] bool allows_face_end_target() const;
    [[nodiscard]] bool allows_skeleton_end_target() const;
    void set_extrusion_end_target(zima::document::ExtrusionParameters::EndTarget);
    // Side 1 owns the shared profile-operation direction and automatically
    // faces its Up-to target for both Feature and legacy Extrusion storage.
    // Side 2 never changes that direction. Two Up-to sides may not select
    // targets in the same profile-plane half-space.
    [[nodiscard]] std::size_t active_feature_target_side() const;
    FeatureUpToTargetDecision prepare_feature_up_to_target(
        int target_half_space,std::optional<int> other_half_space);
    void set_extrusion_surface_target(
        zima::kernel::FaceReference reference,
        std::vector<zima::kernel::Vec3> triangles, std::string label = {});
    void set_extrusion_target_request(std::function<void()> callback);
    void set_extrusion_target_cancel(std::function<void()> callback);
    [[nodiscard]] bool requires_planar_end_target() const;
    void finish_extrusion_target_entry(bool clear_inspection=false);
    void set_profile_pick_request(std::function<void(bool)> callback);
    void set_profile_sketch_status(const zima::sketcher::Sketch&);
    void set_edit_sketch_callback(
        std::function<void(zima::document::HistoryContainer)> callback);
    // The numeric fields may be unchanged after returning from an owned
    // Sketch, while the profile geometry itself is newly created/edited.
    // In that case OK must still invoke the explicit body calculation.
    void set_commit_required(bool required);
    void set_feature_name_provider(std::function<std::string(zima::document::FeatureType)> provider);
    void set_preview_callback(
        std::function<void(const zima::document::HistoryContainer&)> callback);
    void set_profile_plane_selection(const zima::sketcher::Sketch&, std::function<void(zima::sketcher::SketchPlane, bool)>);
    [[nodiscard]] std::optional<std::pair<zima::sketcher::SketchPlane,bool>>
        profile_plane_selection() const;
    [[nodiscard]] double profile_plane_offset() const;
    void refresh_sketch_preview() { set_commit_required(true); notify_preview(); }
    [[nodiscard]] zima::document::HistoryContainer pending_value() const { return values(); }
    [[nodiscard]] std::vector<std::string> selected_assembly_targets() const;
    bool set_feature_length_from_drag(std::size_t side,double coordinate,bool baseline_reversed);
    bool set_feature_angle_from_drag(std::size_t side,double angle,bool baseline_reversed);
    [[nodiscard]] double forward_extent_length() const;
    [[nodiscard]] double reverse_extent_length() const;
    [[nodiscard]] zima::document::ProfileExtentMode profile_extent_mode() const;
    [[nodiscard]] bool extrusion_direction_reversed() const;
    void set_profile_offset_and_forward_length(double offset, double length);
    void set_forward_extent_length(double length);
    bool open_thread_catalog();
    void set_forward_extent_and_direction(double length, bool reversed);
    void set_reverse_extent_length(double length);
    void set_reverse_extent_and_direction(double length, bool reversed);
    void add_edge_reference(const zima::kernel::EdgeReference& edge);
    void set_edge_references(std::vector<zima::kernel::EdgeReference> edges);
    using EdgeGroup = std::vector<zima::kernel::EdgeReference>;
    void set_edge_groups(std::vector<EdgeGroup> groups);
    void set_edge_groups(std::vector<EdgeGroup> groups,
        std::vector<std::vector<zima::kernel::ViewerEdge>> displayed_fragments);
    void set_edge_route_start_vertices(
        std::vector<zima::kernel::VertexReference> vertices);
    void set_edge_route_end_vertices(std::size_t route,
        zima::kernel::VertexReference first,
        zima::kernel::VertexReference last);
    void set_edge_route_end_mode(std::size_t route, bool first,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode);
    void set_edge_route_end_modes(
        const std::vector<std::pair<std::size_t,bool>>& route_ends,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode,
        bool initialize_only = false);
    void set_edge_route_end_choice(
        const std::vector<std::pair<std::size_t,bool>>& route_ends,
        zima::document::EdgeTreatmentParameters::RouteEndMode mode,
        const std::vector<zima::kernel::FaceReference>& faces);
    // A pending exact result is part of the Fillet/Chamfer contract: OK is
    // unavailable while that same definition cannot be calculated.
    void set_edge_treatment_preview_error(const QString& message,
        bool input_prompt = false);
    void set_dimension_layouts(const std::vector<zima::kernel::DimensionLayoutEntry>&);
    [[nodiscard]] const std::vector<zima::kernel::DimensionLayoutEntry>& dimension_layouts() const { return dimension_layouts_; }
    [[nodiscard]] std::optional<zima::kernel::DimensionLayout> pending_dimension_layout(const zima::kernel::EdgeReference&) const;
    bool set_pending_dimension_layout(const zima::kernel::EdgeReference&, zima::kernel::DimensionLayout);
    void set_edge_group_callbacks(
        std::function<void(std::size_t, std::optional<std::size_t>)> remove,
        std::function<void(std::size_t)> restore);
    void set_shell_faces(std::vector<zima::kernel::FaceReference> faces);
    void set_shell_face_callbacks(
        std::function<void(std::size_t)> remove,
        std::function<void()> request_selection);
    void set_shell_face_selection_active(bool active);
    void set_shell_source(const std::string& body,const QString& label);
    void set_shell_source_callbacks(std::function<void()> select,std::function<void()> clear,std::function<void()> inspect);
    void set_shell_source_selection_active(bool active);
    bool shell_source_selection_active() const {return shell_source_selecting_;}
    bool shell_source_inspected() const;
    void set_shell_source_inspected(bool inspected);
    void set_drill_point_faces(
        std::vector<zima::kernel::FaceReference> faces,
        const std::vector<QString>& labels = {});
    void set_drill_point_face_callbacks(
        std::function<void(std::size_t)> remove,
        std::function<void()> request_selection);
    void set_drill_point_face_selection_active(bool active);

    // Universal container placement (position + FRONT/TOP orientation
    // references), reusing the same reference/DOF contract as
    // ConstructionPropertiesDialog: index < 3 selects a position reference
    // row, index >= 3 selects the FRONT (3) / TOP (4) orientation reference.
    void set_reference_request_callback(ReferenceRequestCallback callback);
    bool set_reference(std::size_t index,
        zima::document::ConstructionReference reference,
        const QString& label);
    [[nodiscard]] zima::document::ConstructionReference prepare_reference_candidate(
        std::size_t index, zima::document::ConstructionReference reference) const override;
    [[nodiscard]] const std::string& container_id() const;
    [[nodiscard]] zima::document::FeatureKind feature_kind() const;
    [[nodiscard]] bool owns_reference_owner(const std::string& owner_id) const;
    [[nodiscard]] std::vector<zima::document::ConstructionReference>
        references_without(std::size_t index) const;
    [[nodiscard]] std::size_t first_empty_position_index() const;
    void set_active_reference_index(
        std::optional<std::size_t> index) override;
    void set_reference_inspected(
        std::size_t index, bool inspected) override;
    void clear_reference_highlights() override;
    void set_origin_selection_mode_callback(std::function<void(bool)> callback) override;
    void set_origin_selection_mode_active(bool active) override;
    void set_remaining_translation_dof(int dof);
    void set_remaining_rotation_dof(int dof);
    void set_rotation_constraint_state(
        const zima::document::OrientationConstraintState& state) override;
    void set_translation_constraint_state(
        const zima::document::PointConstraintState& state,
        const zima::kernel::Vec3& solution);
    void set_orientation_base_rotation(
        const zima::kernel::Vec3& rotation, bool constrained);
    void set_resolved_rotation(
        const zima::kernel::Vec3& rotation, bool valid = true) override;
    bool set_inline_parameter_value(
        std::string_view key, double value) override;

    // Toggle-highlight-on-click for populated reference rows, matching
    // ConstructionPropertiesDialog and Python's `_reference_cell_clicked`.
    using ReferenceHighlightsChangedCallback = std::function<void()>;
    void set_reference_highlights_changed_callback(
        ReferenceHighlightsChangedCallback callback);
    [[nodiscard]] std::set<std::string> highlighted_reference_owner_ids() const;
    [[nodiscard]] std::vector<zima::document::ConstructionReference>
        highlighted_reference_entries() const;

protected:
    void showEvent(QShowEvent* event) override;
    bool submit() override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    [[nodiscard]] bool retains_unbound_treatment_ends(std::size_t route) const;
    MechKeywayParameterPanel* mech_keyway_panel_{};
    MechGrooveParameterPanel* mech_groove_panel_{};
    MechVPulleyParameterPanel* mech_v_pulley_panel_{};
    MechSplineParameterPanel* mech_spline_panel_{};
    MechGearParameterPanel* mech_gear_panel_{};
    std::string sheet_form_body_origin_;
    std::shared_ptr<SheetFormPlacementSection> sheet_form_placement_;
    bool sheet_form_face_entry_{};
    QLabel* sheet_form_source_{};
    std::vector<zima::kernel::ViewerEdge> sheet_form_preview_;
    std::function<void()> sheet_form_definition_request_;
    void lock_sheet_form_fields();
    FeatureParameterPanel* feature_panel_{};
    std::function<void()> fit_feature_on_show_;
    void store_extrusion_target(zima::document::ExtrusionParameters::EndTarget target);
    std::vector<zima::document::ExtrusionParameters::EndTarget>& profile_end_targets(bool reverse);
    const std::vector<zima::document::ExtrusionParameters::EndTarget>& profile_end_targets(bool reverse) const;
    zima::kernel::ViewerReferenceGeometry sheet_reference_geometry_;
    const zima::kernel::ViewerReferenceGeometry* sheet_reference_geometry_view_{};
    const zima::kernel::ViewerReferenceGeometry& sheet_reference_geometry() const {
        return sheet_reference_geometry_view_?*sheet_reference_geometry_view_:sheet_reference_geometry_;
    }
    std::function<bool(zima::document::HistoryContainer&)> sheet_form_draft_resolver_;
    QCheckBox* sheet_thickness_override_{};
    double sheet_default_thickness_{1};
    void lock_sheet_attachment_fields();
    void show_thread_catalog_after_release();
    bool thread_catalog_pending_{};
    bool opening_direction_initialized_{};
    zima::document::HistoryContainer initial_;
    std::vector<zima::kernel::DimensionLayoutEntry> dimension_layouts_;
    std::map<QDoubleSpinBox*, std::pair<double,double>> primitive_initial_values_;
    bool edit_mode_{};
    bool commit_required_{};
    std::optional<zima::document::HistoryContainer> accepted_baseline_;
    std::vector<std::string> accepted_target_baseline_;
    CommitCallback commit_;
    QLineEdit* name_{};
    std::string feature_automatic_name_;
    std::function<std::string(zima::document::FeatureType)> feature_name_provider_;
    QComboBox* operation_{};
    QPushButton* add_operation_button_{};
    QPushButton* subtract_operation_button_{};
    QDoubleSpinBox* length_{};
    QDoubleSpinBox* width_{};
    QDoubleSpinBox* height_{};
    QDoubleSpinBox* radius_{};
    QDoubleSpinBox* twist_developed_correction_{};
    QLabel* twist_developed_length_{};
    QComboBox* twist_direction_{};
    QComboBox* hole_type_{};
    QWidget* hole_parameters_widget_{};
    QDoubleSpinBox* hole_diameter_{};
    QComboBox* hole_bore_end_{};
    QDoubleSpinBox* hole_bore_length_{};
    QDoubleSpinBox* hole_entrance_chamfer_{};
    QCheckBox* hole_drill_point_{};
    QDoubleSpinBox* hole_drill_angle_{};
    QCheckBox* hole_exit_chamfer_enabled_{};
    QDoubleSpinBox* hole_exit_chamfer_{};
    QCheckBox* hole_thread_enabled_{};
    QCheckBox* thread_modeled_{};
    QDoubleSpinBox* hole_thread_nominal_diameter_{};
    QDoubleSpinBox* hole_thread_pitch_{};
    QComboBox* hole_thread_end_{};
    QDoubleSpinBox* hole_thread_length_{};
    QCheckBox* hole_left_hand_{};
    QComboBox* thread_direction_{};
    QComboBox* thread_standard_{};
    QComboBox* thread_size_{};
    QCheckBox* thread_chamfer_enabled_{};
    QDoubleSpinBox* thread_chamfer_angle_{};
    QCheckBox* thread_custom_profile_diameter_{};
    QDoubleSpinBox* thread_profile_diameter_{};
    QDoubleSpinBox* thread_runout_factor_{};
    QDoubleSpinBox* drill_point_angle_{};
    QTableWidget* drill_point_face_list_{};
    std::vector<zima::kernel::FaceReference> drill_point_faces_;
    std::function<void(std::size_t)> remove_drill_point_face_;
    std::function<void()> request_drill_point_face_selection_;
    QCheckBox* origin_centerline_{};
    QCheckBox* centroid_centerline_{};
    QCheckBox* individual_centroid_centerlines_{};
    QComboBox* extrusion_direction_{};
    QComboBox* extrusion_extent_{};
    QLabel* extrusion_target_{};
    QLineEdit* profile_source_{};
    QPushButton* profile_pick_button_{};
    QPushButton* profile_reset_button_{};
    QPushButton* own_sketch_button_{};
    QLineEdit* profile_status_{};
    QComboBox* profile_plane_{};
    QWidget* profile_plane_selector_{};
    QComboBox* feature_axis_direction_{};
    std::function<void(zima::sketcher::SketchPlane, bool)> profile_plane_changed_;
    QDoubleSpinBox* profile_plane_offset_{};
    QComboBox* result_type_{};
    QComboBox* sheet_cut_method_{};
    QPushButton* result_type_switch_button_{};
    QDoubleSpinBox* thin_thickness_{};
    QComboBox* thin_mode_{};
    QPushButton* thin_mode_switch_button_{};
    QWidget* thin_thickness_row_{};
    QWidget* thin_mode_row_{};
    QComboBox* extent_mode_{};
    QPushButton* extent_switch_button_{};
    QPushButton* direction_flip_button_{};
    QDoubleSpinBox* forward_length_{};
    QDoubleSpinBox* reverse_length_{};
    QComboBox* forward_end_condition_{};
    QComboBox* reverse_end_condition_{};
    QLineEdit* forward_end_target_{};
    QLineEdit* reverse_end_target_{};
    QAction* forward_end_target_clear_action_{};
    QAction* reverse_end_target_clear_action_{};
    QToolButton* forward_end_targets_button_{};
    QToolButton* reverse_end_targets_button_{};
    QWidget* reverse_end_row_{};
    std::array<std::array<double, 2>, 3> revolution_extent_values_{{
        {{360.0, 360.0}}, {{45.0, 45.0}}, {{45.0, 45.0}}}};
    int revolution_previous_extent_index_{};
    std::string active_end_target_side_{"forward"};
    bool forward_end_target_highlighted_{};
    bool reverse_end_target_highlighted_{};
    bool forward_end_target_pick_active_{};
    bool reverse_end_target_pick_active_{};
    std::function<void()> extrusion_target_request_;
    std::function<void()> extrusion_target_cancel_;
    std::function<void(bool)> profile_pick_request_;
    std::function<void(zima::document::HistoryContainer)> edit_sketch_;
    std::function<void(const zima::document::HistoryContainer&)> preview_;
    QCheckBox* treatment_method_zima_{};
    QCheckBox* treatment_method_occt_{};
    QComboBox* treatment_type_{};
    QLabel* treatment_primary_label_{};
    QLabel* treatment_secondary_label_{};
    QLabel* treatment_angle_label_{};
    QDoubleSpinBox* treatment_primary_{};
    QDoubleSpinBox* treatment_secondary_{};
    QDoubleSpinBox* treatment_angle_{};
    QPushButton* treatment_flip_{};
    QPushButton* treatment_reverse_{};
    QTreeWidget* edge_list_{};
    QPushButton* restore_route_button_{};
    std::vector<EdgeGroup> edge_groups_;
    std::vector<std::vector<zima::kernel::ViewerEdge>>
        edge_display_fragments_;
    std::function<void(std::size_t, std::optional<std::size_t>)> remove_edge_;
    std::function<void(std::size_t)> restore_route_;
    QDoubleSpinBox* shell_thickness_{};
    QComboBox* infill_pattern_{};
    QDoubleSpinBox *infill_wall_{}, *infill_rib_{}, *infill_pitch_{};
    QTableWidget* shell_face_list_{};
    QTableWidget* shell_source_table_{};
    QToolButton* shell_source_eye_{};
    bool shell_source_selecting_{};
    std::function<void()> request_shell_source_,clear_shell_source_,inspect_shell_source_;
    std::vector<zima::kernel::FaceReference> shell_faces_;
    std::function<void(std::size_t)> remove_shell_face_;
    std::function<void()> request_shell_face_selection_;
    std::array<QDoubleSpinBox*, 3> translation_{};
    std::array<QDoubleSpinBox*, 3> rotation_{};
    std::unique_ptr<zima::ui::ContainerPlacementSection> placement_;
    QLabel* reference_status_{};
    QLabel* dof_label_{};
    ReferenceRequestCallback reference_request_;
    int remaining_translation_dof_{3};
    int remaining_rotation_dof_{3};
    QLabel* error_{};
    bool projection_region_required_{};
    QString edge_treatment_preview_error_;
    QListWidget* assembly_targets_{};
    ReferenceHighlightsChangedCallback reference_highlights_changed_;
    [[nodiscard]] zima::document::HistoryContainer values() const;
    void request_extrusion_target(const std::string& side);
    void clear_extrusion_target(const std::string& side);
    void toggle_extrusion_target_highlight(const std::string& side);
    void refresh_extrusion_target_styles();
    void notify_preview();
    void refresh_hole_step_state();
    void refresh_edge_treatment_fields();
};

}  // namespace zima::app
