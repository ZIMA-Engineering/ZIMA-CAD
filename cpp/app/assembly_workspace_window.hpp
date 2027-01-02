#pragma once

#include <QPointer>
#include <QImage>
#include <zima/commands/dispatcher.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/document/spline_catalog.hpp>
#include "sketch_inference_policy.hpp"

#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/assembly_fem_sources.hpp>
#include <zima/assembly/component_placement_context.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/sketcher/sketch_trim.hpp>
#include <zima/viewer/picking.hpp>
#include <zima/viewer/measurement.hpp>
#include "application_settings.hpp"
#include "application_instance.hpp"
#include "tree_reference_state.hpp"
#include "component_reference_kind.hpp"
#include "command_feedback.hpp"

#include <QMainWindow>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <array>
#include <cstdint>
#include <utility>
#include <vector>
#include <set>

class QDockWidget;
class QApplication;
class QAction;
class QActionGroup;
class QComboBox;
class QColor;
class QDialog;
class QEvent;
class QLabel;
class QKeyEvent;
class QCloseEvent;
class QLineEdit;
class QMenu;
class QProgressBar;
class QPushButton;
class QString;
class QTabBar;
class QToolBar;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class QStackedWidget;
class QSplitter;
class QVariantAnimation;

namespace zima::ui { class ContainerPlacementSection; class OperationActivity; class PropertiesSubWindow; }

namespace zima::viewer { class MeshView; struct ViewerCandidate; }
namespace zima::app { struct OwnedProfileInput; }
namespace zima::document { class PlacementReferenceGeometryIndex; }

namespace zima::command_host { class Host; struct Change; }
namespace zima::browser { class Runtime; class Tab; }

namespace zima::app {
struct AssemblyReferenceSnapshot;
struct AssemblyAnnotationScene;
class MechanismMotionController;
class SketchConfirmationControls;
namespace controller {class InputService;struct Target;}

class CommandConsole;
class PrimitivePropertiesDialog;
class SketchPropertiesDialog;
class ShaftThreadDialog;
class PlacementReferenceDialog;
class ConstructionPropertiesDialog;
class GeneralSurfaceDialog;
class SweepPlacementDialog;
class ComponentPropertiesDialog;
class OrientationDialog;
class DrawingWindow;
class SketchTextPropertiesDialog;
class SectionPropertiesDialog;
class MeasurementDialog;
class ToleranceDialog;
class SketchOffsetDialog;
class FileManagerTab;
class CadRain;
struct FileManagerNativeParameters;
struct FileManagerChoice;

class WireFemWorkspace;
class PrintWorkspace;
class AssemblyWorkspaceWindow final : public QMainWindow {
    friend class PrintWorkspace;
    std::shared_ptr<PrintWorkspace> print_workspace_;
    friend class WireFemWorkspace;
    std::shared_ptr<WireFemWorkspace> wire_fem_;
    friend int verify_body_link(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_cam_body(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_fem_body(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_assembly_fem(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_assembly_weld(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_render_body(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_assembly_modes_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_flexibility_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_assembly_navigation_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
    friend int verify_external_placement_ui(QApplication&,const std::filesystem::path&);
    friend int verify_pdf_preview_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
public:
    explicit AssemblyWorkspaceWindow(
        const QString& working_directory = {}, const QString& settings_directory = {},
        AssemblyWorkspaceWindow* main_editor = nullptr);
    ~AssemblyWorkspaceWindow() override;
    struct RestartState { QString working_directory; QString settings_directory; QStringList documents; };
    [[nodiscard]] const std::optional<RestartState>& restart_state() const { return restart_state_; }
    [[nodiscard]] zima::commands::Result execute_console_command(const QString& text);
    [[nodiscard]] bool open_document_path(const QString& path, bool choose_family = false,
        std::optional<std::pair<std::string,std::string>> family_selection = {});
    FileManagerTab* open_file_manager(const QString& initial_path={});
    void offer_system_setup();
    [[nodiscard]] controller::InputService* controller_input_for_test()const{return controller_input_;}
    void show_tree_item_properties(QTreeWidgetItem* item);
    bool enter_property_context(const std::string& id);
    void refresh_mechanism_motion_tree();
    void activate_mechanism(const std::string& id);
    void show_reference_repair(bool report_empty = true);
    void export_sheet_dxf();
    void show_sheet_from_body(const std::string& container_id={});
    [[nodiscard]] QString dimension_identifier(const std::string& owner, const std::string& key) const;
    std::optional<bool> parameter_value_locked(const std::string& owner,const std::string& key);
    void toggle_parameter_value_lock(const std::string& owner,const std::string& key);
    void edit_dimension_inline(const zima::viewer::ViewerCandidate& candidate);
    bool finish_parameter_dimensions(bool refresh_presentation = true);
    void show_dimension_layout_properties(const zima::viewer::ViewerCandidate&);
    void commit_dimension_layout(const zima::kernel::EdgeReference&,zima::kernel::DimensionLayout);
    void update_assembly_dimension_visibility();
    bool show_pattern_occurrence_dimensions(const std::string& path);
    void show_parameter_dimensions(const std::string& owner_id,
        const std::string& component = {});
    // Exposed for regression coverage of nested Assembly occurrence
    // activation through the real window (no context-menu interaction).
    [[nodiscard]] bool open_component_source(const std::string& instance_path);
    [[nodiscard]] bool activate_occurrence_for_test(const std::string& instance_path);
    void deactivate_active_occurrence_for_test();
    [[nodiscard]] const std::string& active_occurrence_path_for_test() const {
        return workspace_.active_occurrence_path();
    }
    [[nodiscard]] const zima::sketcher::Sketch* active_sketch_for_test() const {
        return active_sketch();
    }
    [[nodiscard]] const zima::sketcher::Sketch* sketch_trim_preview_for_test() const {
        return sketch_trim_preview_ ? &*sketch_trim_preview_ : nullptr;
    }
    void delete_part_object_for_test(const std::string& object_id,const QString& kind) {
        delete_part_object(object_id,kind);
    }

    int verify_explosion_ui(const std::filesystem::path&);
    int verify_tolerance_ui(const std::filesystem::path&);
private:
    bool closing_{};
    bool restart_requested_{};
    std::optional<RestartState> restart_state_;
    bool confirm_application_close();
    void request_language_restart();
    QDialog* mass_properties_dialog_{};
    bool mass_properties_origin_inspected_{};
    QAction* mass_properties_action_{};
    void show_mass_properties(const std::string& id = {});
    void update_mass_properties_ui();
    bool mass_properties_context_menu(QTreeWidgetItem*,const QPoint&);
    QPointer<MeasurementDialog> measurement_dialog_;
    QPointer<ToleranceDialog> tolerance_dialog_;
    void show_tolerance(const std::string& id={},const std::string& measurement={});
    bool accept_tolerance(const zima::viewer::ViewerCandidate&);
    bool end_tolerance_entry();
    bool tolerance_menu(QTreeWidgetItem*,const QPoint&);
    void show_manufacturing_tolerance();
    void show_explosion(const std::string& id={});
    void append_explosion_rows(QTreeWidgetItem*);
    bool explosion_menu(QTreeWidgetItem*,const QPoint&);
    QPointer<QDialog> explosion_dialog_;
    void append_tolerance_rows(QTreeWidgetItem*);
    QAction* measure_action_{};
    QAction* sketch_offset_action_{};
    QPointer<SketchOffsetDialog> sketch_offset_dialog_;
    void show_sketch_offset_properties(const std::string& id = {});
    void update_sketch_offset_preview();
    void show_measurement(const std::string& id = {});
    bool accept_measurement(const zima::viewer::ViewerCandidate&);
    std::optional<zima::measurement::MeasurementGeometry> resolve_measurement(const zima::kernel::MeasurementReference&) const;
    QString measurement_label(const zima::kernel::MeasurementReference&) const;
    void update_measurement_selection();
    void update_measurement_ui();
    bool measurement_context_menu(QTreeWidgetItem*, const QPoint&);
    std::string assembly_dimension_path_;
    void show_section_properties(const std::string& id = {}, bool draw = false);
    void update_section_ui();
    void populate_section_tree_group(QTreeWidgetItem*);
    std::string section_tree_key(const QTreeWidgetItem*) const;
    bool section_tree_editable(const QTreeWidgetItem*) const;
    zima::kernel::ViewerMesh section_display_scene(zima::kernel::ViewerMesh,const std::string&) const;
    std::map<std::string,bool> section_tree_expanded_;
    void preview_section();
    void begin_section_sketch();
    bool section_sketch_history(bool redo);
    bool section_confirmation(const zima::viewer::ViewerCandidate&);
    bool section_context_menu(QTreeWidgetItem*,const QPoint&);
    QAction* section_action_{};
    QPointer<SectionPropertiesDialog> section_dialog_;
    bool section_component_picking_{};
    std::vector<zima::sketcher::Sketch> section_sketch_undo_,section_sketch_redo_,section_drag_sketches_;
    std::array<float,11> section_camera_{};
    zima::kernel::ViewerMesh section_preview_source_;
    struct SectionPreviewCache {
        std::string key;
        zima::kernel::ViewerMesh clipped,plane;
    };
    std::map<std::string,SectionPreviewCache> section_preview_cache_;
    std::string section_cache_document_;
    std::uint64_t section_calculation_count_{};
    const SectionPreviewCache& cached_section_preview(const zima::kernel::ViewerMesh&,const zima::document::SectionDefinition&);
    std::string section_document_id_;
    const zima::sketcher::Sketch* template_sketch() const;
    const zima::sketcher::Sketch* image_sketch() const;
    void save_template_document(bool copy);
    void start_template_region();
    bool template_region_ray(const zima::kernel::Vec3&, const zima::kernel::Vec3&, bool commit);
    void show_template_region_properties(const std::string& id,
        std::optional<zima::sketcher::SketchRepeatRegion> initial = {});
    void remove_template_region(const std::string& id);
    void select_template_region(const std::string& id);
    void start_symbol();
    void initialize_symbol_handles();
    void show_model_symbol_properties(const std::string&, std::optional<zima::symbols::Placement> initial = {});
    void append_model_symbols_to_tree();
    const zima::sketcher::Sketch* symbol_document_sketch() const;
    void save_symbol_document(bool copy);
    void show_symbol_properties(const std::string& id, std::optional<zima::sketcher::SymbolInstance> initial = {});
    void remove_symbol(const std::string& id);
    void select_symbol(const std::string& id);
    QAction* symbol_action_{};
    std::string selected_symbol_;
    std::function<void(double,double)> symbol_anchor_;
    void start_template_image();
    void show_template_image_properties(const std::string& id,
        std::optional<zima::sketcher::TemplateImage> initial = {});
    bool template_image_ray(const zima::kernel::Vec3&, const zima::kernel::Vec3&);
    void remove_template_image(const std::string& id);
    void select_template_image(const std::string& id);
    QAction* template_image_action_{};
    std::function<void(double,double)> template_image_anchor_;
    std::string selected_template_image_;
    QAction* template_region_action_{};
    bool template_region_picking_{};
    std::optional<std::array<double,2>> template_region_first_;
    std::string selected_template_region_;
    enum class ApplicationMode {
        Modeling,
        Assembly,
        SheetMetal,
        Surface,
        Piping,
        Drawing,
        Fem,
        Render,
        Cam,
        Mech,
        Mechanisms,
        Cfd,
        Simulations,
    };

    void create_command_console();
    void report_operation_error(const QString& title, const QString& message);
    std::unique_ptr<zima::command_host::Host> command_host_;
    void apply_console_change(const zima::command_host::Change& change);
    void finish_document_switch(bool opening, bool creating = false);
    bool console_status_operation_{};
    QDockWidget* console_dock_{};
    CommandConsole* console_{};
    bool console_executing_{};
    QString console_operation_error_;

    zima::workspace::Workspace workspace_;
    std::shared_ptr<ApplicationInstance> instance_;
    QPointer<AssemblyWorkspaceWindow> main_editor_, second_editor_;
    bool syncing_editor_{};
    bool editor_busy() const;
    void detach_document(const QString& id, const QPoint& global);
    void synchronize_editor();
    void install_editor_switching();
    void change_working_directory(const std::filesystem::path& path, bool required = false);
    void synchronize_instance_files();
    zima::kernel::OcctKernel kernel_;
    ApplicationSettings application_settings_;
    std::filesystem::path working_directory_{std::filesystem::current_path()};
    QTabBar* tabs_{};
    browser::Runtime* browser_runtime_{};
    QStackedWidget* browser_stack_{};
    QPointer<QWidget> active_browser_;
    std::map<QString,browser::Tab*> browser_tabs_;
    unsigned browser_tab_sequence_{};
    browser::Tab* open_browser(const QUrl& url=QUrl{});
    void ensure_browser_runtime();
    void select_browser(const QString& id);
    bool close_browser(int index);
    QStackedWidget* file_manager_stack_{};
    QPointer<QWidget> active_file_manager_;
    std::map<QString,FileManagerTab*> file_manager_tabs_;
    unsigned file_manager_tab_sequence_{};
    void select_file_manager(const QString& id);
    bool close_file_manager(int index);
    void reload_file_managers();
    void save_model_thumbnail(const QString& path);
    QStackedWidget* preview_stack_{};
    QPointer<QWidget> active_preview_;
    std::map<QString,QWidget*> preview_tabs_;
    bool open_model_preview(const QString& path);
    bool open_dxf_tab(const QString& path,bool create=false);
    void select_model_preview(const QString& id);
    bool close_model_preview(int index);
    [[nodiscard]] FileManagerNativeParameters file_manager_native_parameters(const QString& path) const;
    [[nodiscard]] QString edit_file_manager_native_parameter(const QString& path,const QString& parameter,const QString& value);
    QTreeWidget* tree_{};
    TreeReferenceState tree_reference_state_;
    QToolButton* document_kind_button_{};
    zima::viewer::MeshView* viewer_{};
    QStackedWidget* workspace_stack_{};
    QSplitter* document_splitter_{};
    QWidget* model_workspace_{};
    DrawingWindow* drawing_workspace_{};
    CommandStatusLabel* state_{};
    CommandGuidance* command_guidance_{};
    SketchConfirmationControls* sketch_confirmation_{};
    QProgressBar* operation_progress_{};
    zima::ui::OperationActivity* operation_activity_{};
    CadRain* cad_rain_{};
    std::uint64_t status_activity_token_{};
    int operation_progress_generation_{};
    QToolBar* main_toolbar_{};
    QToolBar* view_toolbar_{};
    QToolBar* tools_toolbar_{};
    QWidget* application_mode_selector_{};
    QToolButton* modeling_mode_button_{};
    QToolButton* assembly_mode_button_{};
    QToolButton* mechanisms_mode_button_{};
    QToolButton* sheet_metal_mode_button_{};
    QToolButton* surface_mode_button_{};
    QToolButton* mech_mode_button_{};
    QToolButton* simulations_mode_button_{};
    QToolButton* fem_mode_button_{};
    QToolButton* cfd_mode_button_{};
    QToolButton* render_mode_button_{};
    QToolButton* cam_mode_button_{};
    QComboBox* standard_view_combo_{};
    QLineEdit* inline_dimension_edit_{};
    QComboBox* selection_filter_combo_{};
    QAction* new_document_action_{};
    QAction* open_document_action_{};
    QAction* close_document_action_{};
    QAction* insert_action_{};
    QMenu* insert_menu_{};
    QAction* regenerate_document_action_{};
    QAction* refresh_file_manager_action_{};
    QAction* regenerate_action_{};
    QAction* save_action_{};
    QAction* save_as_action_{};
    QAction* rename_document_action_{};
    QAction* delete_current_file_action_{};
    QAction* working_directory_action_{};
    QAction* undo_action_{};
    QAction* redo_action_{};
    QAction* fit_view_action_{};
    QAction* selection_action_{};
    QAction* wire_action_{};
    QAction* hidden_edges_action_{};
    QAction* no_hidden_edges_action_{};
    QAction* shaded_edges_action_{};
    QAction* shaded_action_{};
    QAction* orthographic_camera_action_{};
    QAction* perspective_camera_action_{};
    QAction* fly_camera_action_{};
    QAction* show_origins_action_{};
    QAction* show_points_action_{};
    QAction* show_axes_action_{};
    QAction* show_planes_action_{};
    QAction* show_surfaces_action_{};
    QAction* show_sketches_action_{};
    QAction* show_dimensions_action_{};
    QAction* show_symbols_action_{};
    QAction* custom_body_color_action_{};
    QActionGroup* display_mode_group_{};
    QActionGroup* camera_projection_group_{};
    QActionGroup* application_group_{};
    std::array<QAction*, 13> application_actions_{};
    ApplicationMode active_application_{ApplicationMode::Modeling};
    std::map<std::string,ApplicationMode> document_application_modes_;
    std::set<std::string> file_overviews_;
    QMenu* applications_menu_{};
    QList<QAction*> file_tool_actions_;
    std::map<std::pair<std::string,ApplicationMode>,std::string> part_mode_bodies_;
    QMenu* command_insert_menu_{};
    QMenu* fem_mesh_menu_{};
    QMenu* fem_solution_menu_{};
    QMenu* fem_results_menu_{};
    QAction* thread_action_{};
    QAction* holes_action_{};
    QAction* drill_point_action_{};
    QAction* construction_point_action_{};
    QAction* curve_3d_action_{};
    QAction* sweep_3d_action_{};
    QAction* helical_curve_action_{};
    QAction* helical_sweep_action_{};
    QAction* loft_action_{};
    QAction* sweep2d_action_{};
    QAction* construction_axis_action_{};
    QAction* construction_plane_action_{};
    QAction* extrusion_action_{};
    QAction* revolution_action_{};
    QAction* fillet_action_{};
    QAction* chamfer_action_{};
    QAction* shell_action_{};
    QAction* infill_action_{};
    QAction* sketch_action_{};
    QAction* sketch_normal_view_action_{};
    QAction* sketch_flip_view_action_{};
    QAction* sketch_rotate_view_action_{};
    QAction* sketch_external_reference_action_{};
    QAction* sketch_external_profile_action_{};
    QAction* sketch_intersection_reference_action_{};
    QAction* sketch_intersection_profile_action_{};
    QAction* sketch_point_action_{};
    QAction* sketch_construction_action_{};
    QAction* sketch_segment_action_{};
    QAction* sketch_common_tangent_action_{};
    QAction* sketch_polyline_action_{};
    QAction* sketch_rectangle_action_{};
    QAction* sketch_slot_action_{};
    QAction* sketch_polygon_action_{};
    QAction* sketch_trim_action_{};
    QAction* sketch_corner_fillet_action_{};
    QAction* sketch_curve_fillet_action_{};
    QAction* sketch_mirror_action_{};
    QAction* sketch_circle_action_{};
    QAction* sketch_arc_action_{};
    QAction* sketch_three_point_arc_action_{};
    QAction* sketch_ellipse_action_{};
    QAction* sketch_elliptical_arc_action_{};
    QAction* sketch_bspline_action_{};
    QAction* sketch_interpolating_spline_action_{};
    QAction* sketch_equation_action_{};
    void show_sketch_equation(const std::string& id={});
    void edit_spline_handle(const std::string& spline_id,const std::string& point_id);
    QAction* sketch_text_action_{};
    QAction* sketch_constraints_action_{};
    SketchInferenceSettings sketch_inference_settings_;
    QPointer<QDialog> sketch_constraints_dialog_;
    void show_sketch_constraints();
    zima::sketcher::ConstraintKind sketch_view_constraint_kind(zima::sketcher::ConstraintKind kind) const;
    void refresh_sketch_hv_labels();
    bool automatic_constraint_enabled(zima::sketcher::ConstraintKind kind) const { return sketch_inference_settings_.enabled(sketch_view_constraint_kind(kind)); }
    std::optional<SketchPointAlignment> sketch_point_alignment(const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction) const;
    QAction* sketch_horizontal_action_{};
    QAction* sketch_vertical_action_{};
    QAction* sketch_coincident_action_{};
    QAction* sketch_midpoint_action_{};
    QAction* sketch_symmetric_action_{};
    QAction* sketch_concentric_action_{};
    QAction* sketch_tangent_action_{};
    QAction* sketch_parallel_action_{};
    QAction* sketch_perpendicular_action_{};
    QAction* sketch_equal_length_action_{};
    QAction* sketch_dimensions_action_{};
    QMenu* sketch_dimensions_menu_{};
    QAction* sketch_dimension_action_{};
    QAction* sketch_universal_dimension_action_{};
    QAction* sketch_dimension_x_action_{};
    QAction* sketch_dimension_y_action_{};
    QAction* sketch_point_line_dimension_action_{};
    QAction* sketch_symmetric_dimension_action_{};
    QAction* sketch_three_point_angle_dimension_action_{};
    QAction* sketch_angle_dimension_action_{};
    QAction* sketch_parallel_distance_dimension_action_{};
    QAction* sketch_radius_dimension_action_{};
    QAction* sketch_diameter_dimension_action_{};
    QAction* sketch_ellipse_major_dimension_action_{};
    QAction* sketch_ellipse_minor_dimension_action_{};
    QAction* sketch_ellipse_rotation_dimension_action_{};
    QAction* sketch_fix_point_action_{};
    QAction* finish_sketch_action_{};
    QAction* cancel_sketch_action_{};
    std::optional<zima::sketcher::Sketch> sketch_edit_initial_;
    QAction* regenerate_part_action_{};
    QAction* parameters_action_{};
    QAction* material_action_{};
    QAction* relations_action_{};
    QAction* family_table_action_{};
    QAction* file_settings_action_{};
    QAction* import_action_{};
    QAction* export_action_{};
    QAction* settings_action_{};
    QMenu* standard_views_menu_{};
    QDialog* properties_dialog_{};
    std::optional<zima::document::PartDocument> body_dialog_preview_;
    std::optional<std::vector<std::string>> body_dialog_context_;
    std::string body_dialog_step_id_;
    std::optional<zima::assembly::AssemblyDocument> derived_copy_assembly_preview_;
    QAction* create_body_action_{};
    QAction* body_boolean_action_{};
    QAction* mirror_action_{};
    QAction* pattern_action_{};
    QAction* body_scale_action_{};
    QAction* body_copy_action_{};
    QAction* create_fem_action_{};
    QAction* create_cam_action_{};
    bool active_cam_body() const;
    void show_cam_body_properties(const std::string& id = {});
    void calculate_cam_body();
    void show_cam_nc();
    bool accept_cam_tree_reference(QTreeWidgetItem*);
    kernel::ViewerMesh cam_display_mesh() const;
    std::shared_ptr<kernel::ViewerMesh> cam_setup_input_;
    std::optional<document::CamDefinition> cam_setup_preview_;
    void apply_cam_surface_styles(const kernel::SurfaceStyle&, const std::map<std::string,kernel::SurfaceStyle>&,
        const std::map<std::string,kernel::SurfaceStyle>&, std::map<std::string,kernel::SurfaceStyle>&) const;
    QAction* create_render_action_{};
    bool active_render_body() const;
    std::string active_render_id() const;
    std::map<std::string,std::string> assembly_render_ids_;
    void show_assembly_render_properties(const std::string& id);
    void activate_assembly_render(const std::string& id);
    void remove_assembly_render(const std::string& id);
    const document::RenderObject* active_render_object(const std::string&) const;
    void show_render_body_properties(const std::string& id = {});
    void show_render_object_properties(document::RenderObjectKind,const std::string& id = {});
    bool accept_render_tree_reference(QTreeWidgetItem*);
    kernel::ViewerMesh render_display_mesh() const;
    kernel::ViewerMesh render_object_wire(const document::RenderObject&) const;
    document::RenderObject render_camera_from_view() const;
    void view_from_render_camera(const document::RenderObject&);
    void select_render_object(std::string,bool inspect);
    void remove_render_object(const std::string&);
    void start_render();
    void show_render_result();
    void export_render_image();
    bool render_result_current() const;
    bool render_inputs_current() const;
    bool render_running() const;
    void stop_render();
    std::optional<document::RenderObject> render_object_preview_;
    struct RenderJob;
    std::shared_ptr<RenderJob> render_job_;
    QStackedWidget* render_stack_{};
    QPointer<QWidget> active_render_page_;
    std::map<QString,QWidget*> render_tabs_;
    void select_render_tab(const QString&);
    bool close_render_tab(int);
    void refresh_render_tabs();
    bool render_gallery_available() const;
    void retain_render_image();
    void show_fem_body_properties(const std::string& id = {});
    void show_assembly_fem_properties(const std::string& id = {});
    void show_assembly_collisions();
    void show_component_set(bool copy = false, const std::string& id = {});
    void show_frame_layout(const std::string& frame_id = {}, bool routing = false);
    void dissolve_frame(const std::string& frame_id);
    void show_assembly_weld_properties(const std::string& id = {});
    QAction* weld_action_{};
    std::string editing_weld_;
    void activate_assembly_fem(const std::string&);
    void remove_assembly_fem(const std::string&);
    const zima::assembly::FemStudy* active_assembly_fem_study() const;
    std::string active_fem_id() const;
    const zima::document::FemDefinition* current_fem_definition(std::optional<zima::document::FemDefinition>&) const;
    std::map<std::string,std::string> assembly_fem_ids_;
    bool accept_assembly_fem_tree_reference(QTreeWidgetItem*);
    std::function<void()> bind_assembly_fem_source_picker(std::vector<zima::workspace::AssemblyFemPublishedBody>,
        std::function<bool()>,std::function<bool()>,std::function<bool(const zima::assembly::FemSourceSelection&)>,
        std::function<std::vector<zima::assembly::FemSourceSelection>()>,std::function<void()>);
    void show_fem_mesh_settings();
    void generate_fem_mesh();
    void solve_fem_statics();
    void show_press_brake(const std::string& id={},bool remove=false,bool playback=false);
    void bind_cfd_study(QDialog*);
    void open_cfd_study(QTreeWidgetItem*,bool remove=false);
    void populate_cfd_studies(QTreeWidgetItem*,const std::vector<zima::document::CfdStudy>&);
    std::string editing_cfd_study_;
    void open_airfoil_study(bool from_fem);
    void clear_fem_airfoil();
    QString fem_airfoil_label() const;
    bool part_fem_mesh_current(const std::string&) const;
    [[nodiscard]] const zima::kernel::ViewerMesh* active_fem_deformation() const;
    [[nodiscard]] const zima::kernel::ViewerMesh* active_generated_fem_mesh() const;
    bool accept_fem_tree_reference(QTreeWidgetItem* item);
    bool active_fem_body() const;
    const zima::document::FemCondition* active_fem_condition(const std::string&) const;
    zima::kernel::ViewerMesh fem_display_mesh(bool annotations_only=false) const;
    void select_fem_condition(const std::string&,bool inspect);
    void remove_fem_condition(const std::string&);
    void show_fem_condition_properties(zima::document::FemConditionKind,const std::string& id = {});
    void show_fem_distance_properties(const std::string& id = {});
    bool accept_fem_distance_tree_reference(QTreeWidgetItem*);
    std::optional<zima::document::FemCondition> fem_condition_preview_;
    struct GeneratedFemMesh;
    std::shared_ptr<GeneratedFemMesh> generated_fem_mesh_;
    bool show_generated_fem_mesh_{};
    bool show_fem_deformation_{};
    enum class FemResultQuantity { Displacement, VonMises, Temperature };
    bool fem_thermal_analysis() const;
    document::FemAnalysisKind fem_analysis_kind() const;
    bool fem_expansion_analysis() const;
    FemResultQuantity fem_result_quantity_{FemResultQuantity::Displacement};
    void update_fem_result_presentation();
    void select_fem_result(FemResultQuantity);
    void show_fem_deformation_settings();
    void set_fem_animation(bool);
    bool fem_animation_running() const;
    void update_fem_deformation();
    void update_fem_result_markers();
    double fem_magnification_{1},fem_animation_speed_{1},fem_animation_fraction_{1};
    bool fem_show_original_{},fem_show_extrema_{},fem_probe_enabled_{};
    QVariantAnimation* fem_animation_{};
    std::optional<std::pair<std::size_t,std::size_t>> fem_probe_selection_;
    std::string fem_inspected_condition_;
    void show_body_scale_properties(const std::string& id = {}, bool copy = false);
    bool accept_body_scale_tree_reference(QTreeWidgetItem* item);
    void show_derived_copy_properties(const std::string& id = {},bool pattern=false);
    bool accept_derived_copy_tree_reference(QTreeWidgetItem* item);
    void show_derived_source(const std::string& id,bool properties);
    void show_body_properties(const std::string& id = {},std::optional<zima::document::BodyHistory> link_draft = {});
    void insert_linked_body(const QString& file = {});
    void show_body_boolean_properties(const std::string& id = {});
    void activate_first_part_body();
    void activate_body(const std::string& id,bool file_overview=false);
    void finish_body_dialog(QDialog* dialog);
    ShaftThreadDialog* shaft_thread_dialog_{};
    QAction* shaft_thread_action_{};
    void show_shaft_thread_properties(const std::string& container_id = {});
    void refresh_shaft_thread_preview(std::function<bool()> retain_input = {});
    void accept_shaft_thread_reference(const zima::viewer::ViewerCandidate& candidate);
    std::string properties_dialog_instance_path_;
    QDialog* rename_document_dialog_{};
    QDialog* global_settings_dialog_{};
    controller::InputService* controller_input_{};
    QPointer<QDialog> controller_settings_dialog_;
    QMap<QString,QPointer<QAction>> controller_actions_;
    void initialize_controllers();
    void show_controller_settings();
    [[nodiscard]] controller::Target controller_target()const;
    struct PartRollbackContext {
        std::string part_document_id;
        std::string instance_path;
        std::size_t history_limit{};
        std::optional<zima::kernel::BodyResult> input_body;
    };
    std::optional<PartRollbackContext> part_rollback_;
    std::shared_ptr<OwnedProfileInput> owned_profile_input_;
    struct AssemblyCutRollbackContext {
        std::string assembly_document_id;
        std::string cut_id;
        std::size_t cut_index{};
        std::map<std::string, zima::kernel::BodySnapshot> input_component_bodies;
    };
    std::optional<AssemblyCutRollbackContext> assembly_cut_rollback_;
    // A newly invoked Extrusion/Revolution owns this transient draft while
    // its internal Sketch is being edited. OCCT is not called until the
    // reopened feature Properties dialog is confirmed with OK.
    std::optional<zima::document::HistoryContainer> pending_profile_feature_;
    std::optional<zima::document::HistoryContainer> opening_clipboard_;
    std::optional<zima::document::HistoryContainer> opening_paste_seed_;
    // Geometry edited from a profile's Properties or its Sketcher remains
    // pending until the owning container is confirmed.
    std::optional<zima::sketcher::Sketch> property_owned_sketch_draft_;
    std::optional<zima::document::HistoryContainer> property_owned_feature_draft_;
    // Set only while a standalone Sketch container is being transactionally
    // transformed into Extrusion/Revolution.  The draft feature may be
    // installed temporarily while Sketcher is open; Cancel restores this
    // exact container instead of deleting an existing history entry.
    std::optional<zima::document::HistoryContainer>
        pending_profile_transform_original_;
    // "Pohled kolmo" (normal_view_action in Python): while active the viewer
    // is restricted to Face candidates; on selection the camera is rotated
    // to be perpendicular to the picked face and the mode is exited.
    bool normal_view_selection_active_{};
    zima::app::OrientationDialog* orientation_dialog_{};
    std::array<float, 11> orientation_dialog_original_camera_{};
    double orientation_dialog_original_field_of_view_{45};
    std::map<std::string, zima::viewer::ViewerCandidate>
        orientation_reference_candidates_;
    std::size_t pending_orientation_reference_index_{};
    std::optional<zima::document::FeatureKind> edge_treatment_selection_;
    PrimitivePropertiesDialog* edge_treatment_dialog_{};
    std::vector<zima::kernel::EdgeReference> pending_edge_treatment_edges_;
    std::vector<std::vector<zima::kernel::EdgeReference>>
        pending_edge_treatment_groups_;
    std::vector<zima::kernel::EdgeReference> pending_edge_treatment_seeds_;
    std::optional<zima::viewer::ViewerCandidate> edge_treatment_hover_seed_;
    zima::document::EdgeTreatmentParameters edge_treatment_preview_parameters_;
    std::string edge_treatment_preview_owner_id_;
    bool edge_treatment_preview_refresh_active_{};
    bool shell_face_selection_active_{};
    PrimitivePropertiesDialog* shell_dialog_{};
    std::vector<zima::kernel::FaceReference> pending_shell_faces_;
    bool drill_point_face_selection_active_{};
    PrimitivePropertiesDialog* drill_point_dialog_{};
    std::vector<zima::kernel::FaceReference> pending_drill_point_faces_;
    PrimitivePropertiesDialog* extrusion_target_dialog_{};
    bool extrusion_target_assembly_cut_{};
    SketchPropertiesDialog* sheet_profile_target_dialog_{};
    std::shared_ptr<zima::sketcher::Sketch> sheet_profile_target_frame_;
    ConstructionPropertiesDialog* construction_reference_dialog_{};
    // Command-local carrier for an ordinary Curve editor nested in General Surface.
    std::function<zima::document::HistoryContainer(zima::document::ConstructionObject)> general_surface_curve_preview_;
    std::optional<zima::document::Placement> general_surface_curve_annotation_placement_;
    ConstructionPropertiesDialog* curve_axis_dialog_{};
    std::optional<std::size_t> pending_curve_axis_index_;
    std::optional<zima::kernel::ViewerMesh> construction_preview_mesh_;
    bool construction_preview_in_overlay_{};
    bool sketch_inspection_in_overlay_{};
    std::optional<zima::kernel::ViewerMesh> primitive_origin_preview_mesh_;
    // Exactly one presentation channel owns the pending Origin/work plane.
    bool primitive_origin_preview_in_overlay_{};
    std::function<bool()> retain_sketch_scene_;
    struct OwnedSketchReferences {
        std::string container_id;
        QPointer<zima::viewer::MeshView> view;
        std::function<bool()> source_current;
        zima::kernel::ViewerReferenceGeometry geometry;
    };
    std::optional<OwnedSketchReferences> owned_sketch_references_;
    // Advances only after a synchronous preview retains a still-current base.
    std::size_t primitive_retained_preview_generation_{};
    std::string sketch_properties_preview_id_;
    std::string sketch_properties_body_id_;
    zima::kernel::ViewerReferenceGeometry construction_reference_geometry_;
    std::string construction_dimension_object_id_;
    std::pair<std::string,std::string> opening_component_edit_;
    bool refreshing_scene_{};
    bool defer_reference_scene_refresh_{};
    std::optional<zima::document::HistoryContainer>
        parameter_dimension_preview_;
    std::optional<zima::document::ConstructionObject>
        construction_parameter_preview_;
    // Exists only while editing a Curve/Sweep-owned Point. Reference geometry
    // uses its parent's local frame, after the owning Body transformation.
    std::function<zima::kernel::Vec3(zima::kernel::Vec3)> curve_point_reference_from_document_;
    std::optional<std::size_t> pending_construction_reference_index_;
    bool construction_reference_auto_advance_{};
    int construction_translation_dof_{3};
    int construction_rotation_dof_{3};
    // Universal container placement (Box PoC): mirrors the
    // construction_reference_* state above but for HistoryContainer.placement
    // reference picking in PrimitivePropertiesDialog.
    PlacementReferenceDialog* primitive_reference_dialog_{};
    std::string primitive_parameter_owner_id_;
    zima::kernel::ViewerReferenceGeometry primitive_reference_geometry_;
    // One source owns one disposable lookup across hover, assignment and row
    // changes. Replacing the source invalidates it before any further query.
    std::shared_ptr<zima::document::PlacementReferenceGeometryIndex> primitive_reference_geometry_index_;
    std::size_t primitive_reference_geometry_generation_{};
    void set_primitive_reference_geometry(zima::kernel::ViewerReferenceGeometry geometry) {
        primitive_reference_geometry_index_.reset();
        ++primitive_reference_geometry_generation_;
        primitive_reference_geometry_=std::move(geometry);
    }
    std::shared_ptr<const zima::document::PlacementReferenceGeometryIndex> primitive_reference_index();
    // One unchanged command input may survive closing Properties.
    // Guards own source/history and presentation validity; no persisted data.
    struct PreparedPropertiesInput {
        std::string container_id, scene_key;
        QPointer<zima::viewer::MeshView> view;
        std::function<bool()> normal_scene_current, presentation_current;
        zima::kernel::ViewerReferenceGeometry references;
        enum class Kind { PointFeature, Pattern };
        Kind kind{Kind::PointFeature};
    };
    std::optional<PreparedPropertiesInput> prepared_properties_input_;
    // Exact selected supports, borrowed only during one synchronous datum
    // reference confirmation. Never retained across edits or source changes.
    const zima::kernel::ViewerReferenceGeometry* primitive_confirmation_geometry_{};
    const zima::kernel::ViewerReferenceGeometry& primitive_placement_geometry() const {
        return primitive_confirmation_geometry_ ? *primitive_confirmation_geometry_ : primitive_reference_geometry_;
    }
    std::optional<std::size_t> pending_primitive_reference_index_;
    bool primitive_reference_auto_advance_{};
    int primitive_translation_dof_{3};
    bool local_origin_selection_active_{};
    QPointer<QPushButton> local_origin_selection_button_;
    QDialog* local_origin_selection_owner_{};
    std::vector<zima::viewer::CandidateKind> origin_suspended_selection_contract_;
    std::function<bool(const zima::viewer::ViewerCandidate&)> origin_suspended_candidate_filter_;
    bool origin_suspended_advance_on_hover_{true};
    bool origin_suspended_tree_command_{};
    std::set<std::string> visible_local_origin_ids_;
    std::set<std::string> visible_occurrence_origin_paths_;
    std::set<std::string> shown_occurrence_origin_paths_;
    std::set<std::string> selectable_local_origin_container_ids_;
    // Previous owned Sketches in the current, possibly uncommitted, parent.
    std::map<std::string,std::string> owned_sketch_origin_ids_;
    std::optional<std::size_t> suspended_primitive_reference_index_;
    bool suspended_primitive_reference_auto_advance_{};
    PlacementReferenceDialog* local_origin_selection_dialog_{};
    std::optional<std::size_t> suspended_construction_reference_index_;
    bool suspended_construction_reference_auto_advance_{};
    std::optional<std::size_t> suspended_component_reference_index_;
    bool suspended_component_reference_side_{true};
    bool suspended_component_reference_auto_advance_{};
    std::string active_sketch_id_;
    // Identifies a newly created first Sketch before that command-owned draft
    // enters the document vector. The first persisted ordinary Part Sketch is
    // detected from document order and keeps approximate monitor scale too.
    std::string first_empty_sketch_entry_id_;

    // A profile Sketch owned by a pending 3D Sweep is edited by the regular
    // Sketcher, but remains inside the parent dialog transaction until the
    // Sweep itself is confirmed with OK.
    std::optional<zima::sketcher::Sketch> sweep_profile_sketch_draft_;
    std::function<void(zima::sketcher::Sketch)> embedded_sketch_finished_;
    std::optional<zima::kernel::ViewerMesh> helical_sketch_context_;
    zima::kernel::ViewerReferenceGeometry loft_profile_reference_geometry_;
    zima::kernel::ViewerReferenceGeometry owned_sketch_reference_geometry_;
    std::optional<zima::document::HistoryContainer> owned_sketch_reference_parent_;
    bool is_owned_sketch_reference(const zima::viewer::ViewerCandidate&) const;
    bool is_loft_profile_point_reference(const zima::viewer::ViewerCandidate&) const;
    std::function<void(const zima::viewer::ViewerCandidate&)> feature_reference_pick_;
    std::function<void()> feature_reference_end_;
    ConstructionPropertiesDialog* sweep_profile_parent_dialog_{};
    std::optional<std::size_t> sweep_profile_sketch_index_;
    // Engaged outer optional means a Point-pick command is active.  The inner
    // empty value creates a new profile; an index reassigns an existing one.
    std::string sketch_view_state_id_;
    bool sketch_view_back_{};
    int sketch_view_quarter_turns_{};
    zima::document::SketchViewStates sketch_view_states_;
    std::string selected_sketch_id_;
    std::string selected_sketch_segment_id_;
    std::string selected_sketch_circle_id_;
    std::string selected_sketch_arc_id_;
    std::string selected_sketch_ellipse_id_;
    std::string selected_sketch_elliptical_arc_id_;
    std::string selected_sketch_bspline_id_;
    std::string selected_sketch_text_id_;
    std::string selected_sketch_external_reference_id_;
    std::string selected_sketch_point_id_;
    std::set<std::string> selected_sketch_geometry_ids_;
    std::optional<zima::sketcher::Sketch> sketch_corner_drag_source_;
    std::string sketch_corner_drag_first_segment_id_;
    std::string sketch_corner_drag_second_segment_id_;
    std::string sketch_corner_drag_vertex_id_;
    bool sketch_point_active_{};
    std::optional<std::array<double, 2>> pending_segment_start_;
    std::string pending_sketch_snap_geometry_id_;
    std::optional<zima::sketcher::ConstraintKind> pending_sketch_snap_kind_;
    std::string pending_segment_start_snap_geometry_id_;
    std::optional<zima::sketcher::ConstraintKind>
        pending_segment_start_snap_kind_;
    std::size_t sketch_segment_inference_cycle_{};
    std::size_t sketch_segment_inference_variant_count_{1};
    bool sketch_inference_cycle_refresh_{};
    std::optional<std::array<int,2>> sketch_inference_pointer_position_;
    bool sketch_skip_candidate_snap_{};
    bool sketch_endpoint_inference_cycle_{};
    bool sketch_segment_active_{};
    bool sketch_segment_construction_{};
    bool sketch_polyline_active_{};
    bool sketch_polyline_arc_mode_{};
    std::string pending_polyline_tangent_geometry_id_;
    bool pending_polyline_tangent_arc_seed_only_{};
    bool sketch_rectangle_active_{};
    bool sketch_slot_active_{};
    std::optional<std::array<double,2>> pending_slot_second_center_;
    std::string pending_slot_symmetry_axis_id_;
    std::optional<zima::sketcher::ConstraintKind> pending_slot_direction_kind_;
    std::string pending_slot_reference_point_id_;
    std::string pending_slot_second_snap_geometry_id_;
    std::optional<zima::sketcher::ConstraintKind> pending_slot_second_snap_kind_;
    bool sketch_rectangle_axis_selecting_{};
    std::string pending_rectangle_axis_id_;
    std::optional<std::array<double, 2>> pending_rectangle_corner_;
    std::string pending_rectangle_corner_snap_geometry_id_;
    std::optional<zima::sketcher::ConstraintKind>
        pending_rectangle_corner_snap_kind_;
    bool sketch_polygon_active_{};
    unsigned sketch_polygon_sides_{6};
    std::optional<std::array<double, 2>> pending_polygon_center_;
    bool sketch_trim_active_{};
    bool sketch_corner_fillet_active_{};
    bool sketch_curve_fillet_materialized_{};
    std::string pending_corner_fillet_segment_id_;
    bool sketch_trim_changed_{};
    std::optional<zima::sketcher::Sketch> sketch_trim_preview_;
    std::vector<zima::sketcher::SketchTrimPiece> sketch_trim_topology_;
    std::vector<std::array<double, 2>> sketch_trim_path_;
    std::optional<std::size_t> sketch_trim_pressed_piece_;
    bool sketch_mirror_active_{};
    bool sketch_mirror_selecting_sources_{};
    std::vector<std::string> pending_mirror_geometry_ids_;
    std::string pending_mirror_axis_id_;
    bool sketch_circle_active_{};
    std::optional<std::array<double, 2>> pending_circle_center_;
    bool sketch_arc_active_{};
    bool sketch_arc_clockwise_{};
    bool sketch_three_point_arc_{};
    std::array<std::optional<std::array<double,2>>,2> pending_three_point_arc_;
    std::optional<sketcher::ConstraintKind> pending_chord_kind_;
    std::string pending_chord_axis_;
    std::optional<std::array<double, 2>> pending_arc_center_;
    std::optional<std::array<double, 2>> pending_arc_start_;
    bool sketch_ellipse_active_{};
    std::optional<std::array<double, 2>> pending_ellipse_center_;
    std::optional<std::array<double, 2>> pending_ellipse_major_;
    bool sketch_elliptical_arc_active_{};
    std::optional<std::array<double, 2>> pending_elliptical_arc_center_;
    std::optional<std::array<double, 2>> pending_elliptical_arc_major_;
    std::optional<std::array<double, 2>> pending_elliptical_arc_minor_;
    std::optional<std::array<double, 2>> pending_elliptical_arc_start_;
    bool pending_elliptical_arc_reversed_{};
    std::vector<std::pair<std::string,
        std::optional<zima::sketcher::ConstraintKind>>> pending_curve_point_snaps_;
    bool sketch_bspline_active_{};
    bool sketch_bspline_interpolating_{};
    std::vector<std::array<double, 2>> pending_bspline_points_;
    bool sketch_text_active_{};
    std::string editing_sketch_text_id_;
    SketchTextPropertiesDialog* sketch_text_dialog_{};
    bool sketch_external_reference_active_{};
    bool sketch_external_profile_active_{};
    bool sketch_external_intersection_active_{};
    struct SketchIntersectionInputs {
        std::string document,occurrence,sketch;
        std::vector<std::pair<std::shared_ptr<const int>,std::uint64_t>> generations;
        bool operator==(const SketchIntersectionInputs&) const = default;
    };
    std::optional<SketchIntersectionInputs> sketch_intersection_inputs_;
    std::vector<zima::sketcher::SketchExternalReference> sketch_intersection_choices_;
    bool sketch_coincident_active_{};
    std::string pending_coincident_point_id_;
    zima::sketcher::ConstraintKind pending_point_pair_constraint_kind_{
        zima::sketcher::ConstraintKind::Coincident};
    bool sketch_midpoint_active_{};
    std::string pending_midpoint_point_id_;
    bool sketch_symmetric_active_{};
    std::vector<std::string> pending_symmetric_point_ids_;
    bool sketch_concentric_active_{};
    std::string pending_concentric_geometry_id_;
    bool sketch_tangent_active_{};
    std::string pending_tangent_geometry_id_;
    bool pending_tangent_reference_is_segment_{};
    bool pending_tangent_reference_supports_curve_pair_{};
    bool sketch_common_tangent_active_{};
    std::string pending_common_tangent_curve_id_;
    std::optional<std::array<double, 2>> pending_common_tangent_first_hint_;
    std::optional<std::array<double, 2>> sketch_pointer_position_;
    bool sketch_segment_pair_active_{};
    std::string pending_pair_geometry_id_;
    bool pending_pair_reference_is_circular_{};
    zima::sketcher::ConstraintKind pending_pair_kind_{
        zima::sketcher::ConstraintKind::Parallel};
    bool sketch_point_dimension_active_{};
    std::string pending_point_dimension_first_id_;
    std::string pending_point_dimension_second_id_;
    std::string pending_point_dimension_vertex_id_;
    std::optional<std::array<double, 2>> pending_point_dimension_cursor_;
    zima::sketcher::DimensionKind pending_point_dimension_kind_{
        zima::sketcher::DimensionKind::Distance};
    bool sketch_line_pair_dimension_active_{};
    std::string pending_line_dimension_reference_id_;
    zima::sketcher::DimensionKind pending_line_dimension_kind_{
        zima::sketcher::DimensionKind::DistanceLine};
    std::optional<zima::sketcher::SketchDimension> pending_sketch_dimension_;
    std::string pending_corner_radius_dimension_id_;
    enum class UniversalDimensionReferenceKind { Point, Line };
    struct UniversalDimensionReference {
        UniversalDimensionReferenceKind kind{};
        std::string id;
    };
    bool sketch_universal_dimension_active_{};
    std::vector<UniversalDimensionReference> universal_dimension_references_;
    std::optional<zima::sketcher::SketchDimension>
        universal_pending_dimension_;
    std::string universal_corner_radius_dimension_id_;
    std::optional<std::array<double, 2>> universal_dimension_cursor_;
    zima::kernel::DimensionLayout universal_dimension_layout_;
    bool preserve_view_on_refresh_{};
    struct DocumentCameraState {
        std::array<float,11> pose;
        double field_of_view{45};
        bool orthographic{true};
        std::array<float,4> viewport_anchor{};
    };
    std::map<std::string, DocumentCameraState> document_camera_states_;
    std::map<std::string, QImage> document_presented_frames_;
    struct RetainedAssemblyScene {
        std::string document_id;
        std::shared_ptr<const int> runtime_identity;
        std::uint64_t generation{};
        std::size_t publication{};
        std::shared_ptr<const AssemblyReferenceSnapshot> references;
        std::shared_ptr<const AssemblyAnnotationScene> annotations;
        std::string active_occurrence;
        std::optional<std::set<std::string>> appearance_paths;
        std::uint64_t authored_generation{},dimension_allocations{};
        std::vector<zima::assembly::OccurrenceSnapshot> occurrences;
        std::vector<zima::kernel::BodySnapshot> sources;
    };
    [[nodiscard]] static bool retained_assembly_scene_current(const RetainedAssemblyScene& saved,
            const zima::workspace::AssemblyState& current) {
        if(saved.runtime_identity!=current.runtime_identity)return false;
        if(saved.generation==current.session.data_generation())return true;
        const auto& document=current.session.document();
        if(saved.authored_generation!=current.session.authored_generation()||
                saved.dimension_allocations!=document.dimension_identifiers.allocation_count()||
                saved.occurrences!=document.occurrence_snapshot()||saved.sources.size()!=document.components.size())return false;
        for(std::size_t i=0;i<saved.sources.size();++i)
            if(!saved.sources[i].shares_with(document.components[i].calculated_source))return false;
        return true;
    }
    // At most the View's parked scene and the outgoing pending scene. The View
    // still owns one displaced GPU packet; this only keeps its matching stamp.
    std::map<std::string, RetainedAssemblyScene> retained_assembly_scenes_;
    bool document_display_transition_{};
    bool cached_document_navigation_{};
    void remember_document_camera(bool retain_scene = true);
    void restore_document_camera(const std::string& id);
    void refresh_document_display();
    std::optional<zima::document::PartDocument> sketch_drag_document_;
    std::optional<zima::assembly::AssemblyDocument> assembly_sketch_drag_document_;
    // Point/dimension dragging owns only a lightweight Sketch overlay.  The
    // calculated Part/Assembly context is published once at the first mouse
    // movement instead of being rebuilt for every pointer event.
    bool sketch_drag_overlay_active_{};
    std::string sketch_drag_point_id_;
    std::string sketch_drag_geometry_id_;
    std::optional<zima::sketcher::Sketch> sketch_contour_drag_source_;
    std::array<double, 2> sketch_contour_drag_press_{};
    std::string sketch_drag_dimension_id_;
    bool sketch_drag_changed_{};
    // Drag-to-adjust for an embedded placement_references row's dimension
    // overlay, addressed by owning occurrence_id + row index rather than a
    // top-level mate_id, matching PartOccurrence::placement_references'
    // storage.
    std::optional<zima::assembly::AssemblyDocument> placement_reference_drag_document_;
    std::string placement_reference_drag_document_id_;
    std::string placement_reference_drag_occurrence_id_;
    std::size_t placement_reference_drag_index_{};
    zima::kernel::Vec3 placement_reference_drag_axis_point_;
    zima::kernel::Vec3 placement_reference_drag_axis_direction_;
    zima::kernel::Vec3 placement_reference_drag_plane_normal_;
    bool placement_reference_drag_angular_{};
    bool placement_reference_drag_free_rotation_{};
    double placement_reference_drag_last_angle_{};
    double placement_reference_drag_pointer_angle_{},placement_reference_drag_start_value_{};
    double placement_reference_drag_preview_scale_{1.};
    bool placement_reference_drag_changed_{};
    // The exact selected occurrence's origin handle projects camera-plane
    // motion into mate-free translations. Properties owns OK/Cancel; direct
    // dragging commits one undoable placement on release.
    std::optional<zima::assembly::AssemblyDocument> component_drag_document_;
    std::optional<zima::assembly::AssemblyDocument> component_drag_preview_;
    // Transient GPU presentation while a component/angle grip owns the mouse.
    // The ordinary native scene and reference picker return on release/Cancel.
    std::optional<zima::assembly::AssemblyDocument> component_motion_base_;
    std::shared_ptr<zima::assembly::ComponentPlacementContext> component_motion_context_;
    std::vector<std::string> component_motion_ids_;
    std::size_t component_motion_publication_{};
    zima::kernel::Vec3 component_motion_grip_;
    std::vector<std::pair<zima::kernel::Vec3,zima::kernel::Vec3>> component_motion_guides_;
    std::string component_motion_value_label_;
    std::vector<zima::kernel::Vec3> component_drag_axes_;
    std::vector<std::pair<zima::kernel::Vec3,zima::kernel::Vec3>> component_drag_control_guides_;
    std::size_t component_drag_preview_publication_{};
    // One previously presented scene, owned by MeshView's existing bounded
    // retention slot. Only the exact direct-drag transaction may reuse it.
    struct ComponentDragHistoryScene {
        std::string document_id;
        std::shared_ptr<const int> runtime_identity;
        std::uint64_t before_revision{}, after_revision{}, generation{};
        std::size_t publication{};
        bool ready{}, at_after{};
        std::string before_key, after_key;
    };
    std::optional<ComponentDragHistoryScene> component_drag_history_scene_;
    std::string selected_component_origin_path_;
    std::string component_drag_document_id_;
    std::string component_drag_instance_path_;
    std::string component_drag_occurrence_id_;
    zima::kernel::Vec3 component_drag_plane_point_;
    zima::kernel::Vec3 component_drag_plane_normal_;
    zima::kernel::Vec3 component_drag_start_hit_;
    zima::kernel::Vec3 component_drag_start_local_origin_;
    // Embedded placement-reference picking state for ComponentPropertiesDialog
    // (mirrors pending_construction_reference_index_/construction_reference_dialog_
    // above, but a row has two independently pickable cells).
    ComponentPropertiesDialog* component_placement_dialog_{};
    mutable ComponentReferenceKindIndex component_reference_kind_index_;
    mutable std::optional<std::size_t> component_reference_kind_revision_;
    std::optional<std::size_t> pending_component_placement_index_;
    bool pending_component_placement_component_side_{};
    bool component_placement_auto_advance_{};
    std::string component_placement_assembly_document_id_;
    std::string component_placement_occurrence_id_;

    void create_layout();
    void create_actions();
    void copy_selected_opening(bool from_view);
    void paste_copied_opening();
    void new_document();
    void create_component();
    [[nodiscard]] QString create_document(
        const QString& document_type, const QString& file_stem,
        const QString& part_mode = {}, const QString& drawing_frame = {}, std::string* created_id = nullptr);
    void new_assembly();
    void new_part();
    void new_drawing();
    void close_document(int tab_index = -1);
    void open_document();
    void rebuild_insert_menu();
    [[nodiscard]] bool has_insertable_component() const;
    void insert_component_from_file(bool skeleton_only = false);
    void insert_component_path(const std::filesystem::path& path, const std::string& requested = {},
        const FileManagerChoice* selection = nullptr);
    void insert_component(const std::string& source_document_id, bool activate_after = false);
    void choose_component_variant(const std::string& source_document_id,
        const std::string& replaced_instance_path = {});
    void rebuild_application_toolbar();
    void sync_sketch_tool_action_checks();
    [[nodiscard]] bool sketch_command_active() const;
    void update_application_actions();
    void set_active_application(ApplicationMode mode,bool file_overview=false);
    void activate_assembly_group(QTreeWidgetItem* item);
    void update_assembly_group_states();
    void update_document_area_visibility();
    void regenerate_active_document();
    void show_flexibility_properties(const std::string& id = {});
    void show_flexibility_preview(const std::string& id);
    [[nodiscard]] const zima::sketcher::Sketch* active_sketch() const;
    [[nodiscard]] std::string sketch_reference_draft_body_id() const;
    [[nodiscard]] const zima::document::BodyHistory* sketch_body(
        const zima::sketcher::Sketch& sketch) const;
    [[nodiscard]] zima::kernel::ViewerMesh place_sketch_mesh(
        const zima::sketcher::Sketch& sketch, zima::kernel::ViewerMesh mesh) const;
    bool publish_retained_sketch_mesh(const std::string& owner,zima::kernel::ViewerMesh mesh);
    [[nodiscard]] zima::kernel::ViewerMesh sketch_input_mesh(
        const zima::document::DocumentSession& session) const;
    void show_sketch_drag_preview(const zima::sketcher::Sketch& sketch);
    void clear_sketch_drag_preview();
    [[nodiscard]] zima::kernel::ViewerMesh sketch_viewer_mesh(
        const zima::sketcher::Sketch& sketch) const;
    bool mutate_active_sketch(
        const std::function<void(zima::sketcher::Sketch&)>& mutation);
    using SketchRelationEdit = std::function<void(zima::sketcher::Sketch&)>;
    bool try_sketch_relation(SketchRelationEdit edit, const std::string& dimension_id = {});
    bool show_sketch_check(SketchRelationEdit edit = {}, const std::string& dimension_id = {});
    void refresh_drawing_tree();
    void edit_document_parameters();
    void edit_parameters_for_document(std::string document_id);
    void edit_material();
    void manage_materials(const QString& initial_path = {});
    void edit_relations();
    void edit_family_table();
    void edit_family_table_for_document(std::string document_id,
        std::optional<zima::document::FamilyTable> draft=std::nullopt);
    void create_unbend_family_variant(const std::string& unbend);
    void update_family_selection();
    void update_relation_selection();
    bool accept_relation_dimension(const zima::viewer::ViewerCandidate&);
    bool accept_family_reference(const zima::viewer::ViewerCandidate&, bool show_dimensions = false);
    void edit_file_settings(bool sheet_metal = false);
    void show_boundary_surface_properties(const std::string& container_id = {});
    void show_surface_sewing_properties(const std::string& container_id = {});
    void show_surface_thicken_properties(const std::string& container_id = {},bool sheet_panel=false,bool blank=false);
    void show_surface_intersection_properties(const std::string& container_id = {});
    void show_surface_trim_properties(const std::string& container_id = {});
    void show_sheet_tab_properties(const std::string& container_id={});
    void show_sheet_state_properties(bool unfold,const std::string& container_id={});
    void show_solid_state_properties(bool restore,const std::string& container_id={});
    void show_sheet_transition_properties(const std::string& container_id={},bool rectangular=false);
    void regenerate_assembly();
    void start_edge_treatment(zima::document::FeatureKind kind);
    [[nodiscard]] bool is_edge_treatment_feature(
        const std::string& owner_id) const;

    void accept_edge_treatment(const zima::viewer::ViewerCandidate& candidate);
    void refresh_edge_treatment_selection_ui();
    void refresh_edge_treatment_preview();
    void refresh_edge_treatment_inspection_nodes();
    void remove_edge_treatment_member(
        std::size_t group, std::optional<std::size_t> member);
    void restore_edge_treatment_route(std::size_t group);
    [[nodiscard]] bool finish_edge_treatment_selection();
    void start_shell(bool surface_only=false);
    void configure_shell_source_entry(PrimitivePropertiesDialog* dialog);
    void accept_shell_face(const zima::viewer::ViewerCandidate& candidate);
    void refresh_shell_selection_ui();
    void remove_shell_face(std::size_t index);
    [[nodiscard]] bool finish_shell_face_selection();
    void accept_drill_point_face(
        const zima::viewer::ViewerCandidate& candidate);
    void refresh_drill_point_selection_ui();
    void remove_drill_point_face(std::size_t index);
    [[nodiscard]] bool finish_drill_point_face_selection();
    void apply_extrusion_target_selection_contract();
    void accept_extrusion_target(const zima::viewer::ViewerCandidate& candidate);
    void finish_extrusion_target_selection(bool clear_inspection=true);
    void apply_sheet_profile_target_selection_contract();
    void accept_sheet_profile_target(
        const zima::viewer::ViewerCandidate& candidate);
    void finish_sheet_profile_target_selection();
    QPointer<zima::ui::ContainerPlacementSection> placement_branch_section_;
    std::vector<zima::document::Placement> placement_branch_choices_;
    bool placement_branch_picking_{};
    void show_placement_branches(zima::ui::ContainerPlacementSection*, QDialog*, bool picking);
    void end_placement_branch_selection();
    bool accept_placement_branch(const zima::viewer::ViewerCandidate&);
    [[nodiscard]] bool finish_active_reference_selection();
    void set_primitive_properties_dimension_selection();
    void set_construction_properties_dimension_selection();
    bool placement_origin_allowed(const std::string& owner_id) const;
    zima::kernel::ViewerMesh active_part_origins(const zima::document::PartDocument& document) const;
    zima::kernel::ViewerMesh selected_container_origins(
        const zima::document::PartDocument& document) const;
    void bind_local_origin_selection(QDialog* dialog);
    void set_local_origin_selection_mode(bool active);
    void toggle_local_origin_visibility(
        const zima::viewer::ViewerCandidate& candidate);
    void begin_normal_view_selection();
    void accept_normal_view_reference(const zima::viewer::ViewerCandidate& candidate);
    void show_orientation_dialog();
    void refresh_named_view_choices();
    void accept_orientation_reference(const zima::viewer::ViewerCandidate& candidate);
    void save_active_assembly();
    void save_active_document();
    void save_active_document_as();
    void begin_status_operation(const QString& message, bool immediate = false);
    void update_status_operation(
        const QString& message, int value = -1, int maximum = -1);
    void finish_status_operation(const QString& message, bool success = true);
    bool native_file_operation_ready(QDialog* own_dialog = nullptr);
    void rename_document_file(std::string document_id = {});
    void add_component_rename_action(QMenu& menu,const std::string& instance_path);
    void delete_current_document_file();
    void delete_document_file();
    void refresh_delete_file_actions();
    [[nodiscard]] std::optional<std::filesystem::path> active_document_file_path() const;
    void set_working_directory();
    void show_global_settings(bool system_setup=false,bool first_launch=false);
    void show_about();
    void import_file();
    void import_sketch_dxf_block();
    void import_selected_file(const QString& path, std::optional<double> mesh_deflection = {}, bool insert_components_directly = false, bool allow_invalid_step_geometry = false, bool recover_history = false, const QString& transfer_source = {});
    void export_file();
    void export_selected_model_file(const QString& path, bool include_skeletons);
    void explode_part_block(const std::string& id);
    void show_primitive_properties(
        zima::document::FeatureKind feature_kind,
        std::string container_id = {}, bool sheet_metal = false,
        std::optional<zima::document::FeatureType> feature_preset = {}, bool rotation_preset = false, bool twist_preset = false, bool wrap_relief_preset = false, bool projection_relief_preset = false, bool planar_surface_preset = false, bool internal_gear_preset = false, bool bevel_gear_preset = false, bool worm_preset = false, bool worm_wheel_preset = false, bool herringbone_preset = false, bool internal_helical_preset = false, bool rack_preset = false,
        std::optional<zima::document::gear_geometry::Kind> face_milled_preset = {},
        zima::document::SplineFamily spline_preset = zima::document::SplineFamily::Straight,
        bool straight_relief_preset = false);
    void install_projection_properties(PrimitivePropertiesDialog*,const std::string& document_id);
    void install_wrapping_properties(PrimitivePropertiesDialog*,const std::string& document_id);
    void install_mech_keyway_properties(PrimitivePropertiesDialog*,const std::string& document_id);
    void show_sweep_properties(zima::document::FeatureKind kind, std::string container_id,
        bool rectangular=false, bool helical_curve=false);
    void show_sweep2d_properties(const std::string& container_id = {});
    void show_general_surface_curve_properties(GeneralSurfaceDialog*,unsigned);
    void show_general_surface_sketch_properties(GeneralSurfaceDialog*,unsigned);
    void show_owned_sketch_properties(SweepPlacementDialog*,unsigned);
    void show_owned_sketch_properties(ui::PropertiesSubWindow*,document::HistoryContainer&,
        unsigned,std::function<void()>,std::function<void()>);
    void show_loft_properties(std::string container_id = {});
    void show_helical_sweep_properties(const std::string& container_id = {});
    void show_sweep3d_properties(std::string container_id = {}, bool start_as_curve = false);
    void show_panel_hem_properties(const std::string& id = {});
    void transform_sketch_container(
        const std::string& container_id,
        zima::document::FeatureKind target_kind);
    void show_construction_properties(
        zima::document::ConstructionKind kind, std::string object_id = {});
    void show_curve_point_properties(
        ConstructionPropertiesDialog* curve_dialog,
        std::optional<std::size_t> point_index);
    void start_curve_axis_selection(
        ConstructionPropertiesDialog* curve_dialog, std::size_t point_index);
    void accept_curve_axis_reference(
        const zima::viewer::ViewerCandidate& candidate);
    void start_construction_reference_selection(
        std::size_t index, bool auto_advance = false);
    void accept_construction_reference(
        const zima::viewer::ViewerCandidate& candidate, bool from_view = false);
    void start_primitive_reference_selection(
        std::size_t index, bool auto_advance = false);
    void accept_primitive_reference(
        const zima::viewer::ViewerCandidate& candidate, bool from_view = false);
    [[nodiscard]] QString placement_reference_hover_label(
        const zima::viewer::ViewerCandidate& candidate) const;
    // Embedded component placement-reference picking (ComponentPropertiesDialog):
    // mirrors start_construction_reference_selection()/accept_construction_reference()
    // but resolves candidates against MateReferenceKind (Face/Axis/Point)
    // instead of ConstructionReference's OCCT-origin-driven contract, and
    // accepts BOTH a component-side and a target-side pick per row.
    [[nodiscard]] bool component_placement_reference_candidate_allowed(
        const zima::viewer::ViewerCandidate& candidate, bool match_other_side = true) const;
    [[nodiscard]] zima::assembly::MateReferenceKind component_reference_kind(
        const zima::viewer::ViewerCandidate& candidate) const;
    void start_component_placement_reference_selection(
        std::size_t index, bool component_side, bool auto_advance = false);
    void accept_component_placement_reference(
        const zima::viewer::ViewerCandidate& candidate);
    [[nodiscard]] bool accept_construction_tree_reference(
        const QTreeWidgetItem* item);
    [[nodiscard]] bool accept_primitive_tree_reference(
        const QTreeWidgetItem* item);
    [[nodiscard]] bool accept_component_placement_tree_reference(
        const QTreeWidgetItem* item);
    // Accepts one already-extracted "origin-reference" leaf (Point/Axis/
    // Plane child of a document/construction Origin node) by value instead
    // of by QTreeWidgetItem pointer. accept_construction_reference()
    // synchronously triggers refresh_scene(), which calls tree_->clear()
    // and destroys every QTreeWidgetItem -- a caller that still needs to
    // read sibling tree items afterwards (e.g. the whole-Origin bulk-accept
    // loop in accept_construction_tree_reference()) must capture their data
    // into plain values *before* accepting any one of them, then feed those
    // values through this helper instead of re-reading a QTreeWidgetItem
    // that may already have been deleted.
    [[nodiscard]] bool accept_origin_reference_value(
        const QString& owner_id, const QString& instance_path,
        const QString& semantic_key);
    void show_sketch_properties(std::string sketch_id = {},
        bool holes_mode = false, bool bend_mode = false,
        bool flat_mode = false, bool sheet_profile_mode = false,
        bool line_bend_mode = false);
    void show_sweep_profile_sketch(
        ConstructionPropertiesDialog* sweep_dialog,
        std::size_t profile_index);
    void show_sketch_bspline_properties(
        const std::string& sketch_id, const std::string& bspline_id);
    void show_sketch_text_properties(
        const std::string& sketch_id, const std::string& text_id = {});
    void set_sketch_external_reference_mode(bool enabled);
    [[nodiscard]] SketchIntersectionInputs sketch_intersection_inputs() const;
    [[nodiscard]] bool sketch_intersection_branch_candidate(const zima::viewer::ViewerCandidate&) const;
    void accept_sketch_intersection_reference(const zima::viewer::ViewerCandidate&);
    [[nodiscard]] zima::kernel::ViewerMesh sketch_intersection_choice_mesh() const;
    void accept_sketch_external_reference(
        const zima::viewer::ViewerCandidate& candidate);
    void align_active_sketch_view(bool fit_view = true);
    void flip_active_sketch_view();
    void rotate_active_sketch_view();
    void remember_active_sketch_view();
    void persist_sketch_views();
    void finish_active_sketch();
    void cancel_active_sketch();
    void set_sketch_placement_selection_contract();
    void configure_sketch_box_selection(bool sketch_available);
    void start_sketch_point();
    void start_sketch_segment(bool construction = false);
    void start_sketch_polyline();
    void cancel_sketch_segment();
    bool cancel_current_sketch_step(bool right_click_behavior = false);
    bool confirm_current_sketch_step();
    bool finish_current_sketch_tool();
    void start_sketch_rectangle();
    void start_sketch_slot();
    void cancel_sketch_rectangle();
    void start_sketch_polygon(unsigned sides);
    void cancel_sketch_polygon();
    void start_sketch_trim();
    void start_sketch_corner_fillet(bool materialized = false);
    void accept_sketch_corner_fillet_segment(
        const zima::viewer::ViewerCandidate& candidate);
    void cancel_sketch_trim();
    [[nodiscard]] bool begin_sketch_trim_gesture(
        const std::optional<zima::viewer::ViewerCandidate>& candidate,
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction);
    void update_sketch_trim_gesture(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction);
    void end_sketch_trim_gesture();
    [[nodiscard]] bool finish_sketch_trim();
    void start_sketch_mirror();
    void cancel_sketch_mirror();
    void accept_sketch_mirror_source(
        const zima::viewer::ViewerCandidate& candidate);
    void accept_sketch_mirror_axis(
        const zima::viewer::ViewerCandidate& candidate);
    [[nodiscard]] bool finish_sketch_mirror();
    void start_sketch_circle();
    void cancel_sketch_circle();
    void start_sketch_arc(bool three_points=false);
    void cancel_sketch_arc();
    void start_sketch_ellipse();
    void cancel_sketch_ellipse();
    void start_sketch_elliptical_arc();
    void cancel_sketch_elliptical_arc();
    void start_sketch_bspline(bool interpolating = false);
    void cancel_sketch_bspline();
    bool finish_sketch_bspline();
    bool finish_sketch_polyline();
    bool accept_sketch_point_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_external_snap(
        const zima::viewer::ViewerCandidate& candidate,
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction);
    struct SketchCandidateSnap {
        zima::kernel::Vec3 origin;
        zima::kernel::Vec3 direction;
        std::string support_geometry_id;
        std::optional<zima::sketcher::ConstraintKind> relation;
    };
    struct SketchPolylineArcCenterSnap {
        std::array<double, 2> end;
        std::string axis_id;
    };
    [[nodiscard]] std::optional<SketchPolylineArcCenterSnap>
        inferred_sketch_polyline_arc_center_snap(
            const std::array<double, 2>& end) const;
    [[nodiscard]] std::optional<SketchCandidateSnap> sketch_candidate_snap_ray(
        const zima::viewer::ViewerCandidate& candidate,
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction) const;
    [[nodiscard]] std::vector<zima::kernel::ViewerPoint> pending_arc_keypoints(
        const zima::kernel::Vec3& origin,const zima::kernel::Vec3& direction) const;
    bool accept_sketch_segment_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    struct SketchSegmentInference {
        std::array<double, 2> position;
        std::optional<zima::sketcher::ConstraintKind> kind;
        std::string reference_point_id;
        std::string equal_length_reference_id;
        std::string symmetry_axis_id;
        std::string tangent_reference_id;
        bool tangent_at_start{};
        std::string perpendicular_reference_id;
        std::string parallel_reference_id;
        std::string midpoint_line_reference_id;
        std::string external_point_reference_id;
        bool external_point_midpoint{};
        std::size_t variant_count{1};
        std::optional<zima::sketcher::ConstraintKind> segment_direction;
    };
    [[nodiscard]] SketchSegmentInference inferred_sketch_segment_end(
        const std::array<double, 2>& position) const;
    [[nodiscard]] SketchSegmentInference inferred_sketch_slot_center(const std::array<double,2>& position, bool snapped = false) const;
    [[nodiscard]] SketchSegmentInference inferred_arc_chord(const std::array<double,2>& position,
        const std::string& support, std::optional<sketcher::ConstraintKind> snap) const;
    void clear_completed_sketch_interaction();
    void clear_sketch_confirmed_selection();
    [[nodiscard]] std::optional<std::array<double, 2>>
        sketch_line_support_direction(const std::string& support_id) const;
    void preview_sketch_segment_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_rectangle_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_slot_ray(const zima::kernel::Vec3& origin,const zima::kernel::Vec3& direction);
    [[nodiscard]] std::optional<SketchSegmentInference> preview_sketch_slot_ray(
        const zima::kernel::Vec3& origin,const zima::kernel::Vec3& direction,bool snapped);
    void preview_sketch_rectangle_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    struct SketchRectangleMidpointSnap {
        struct Constraint {
            std::string axis_id;
            std::size_t side_index{};
            bool external_point{};
            bool midpoint{true};
            bool corner_contact{};
        };
        std::array<double, 2> opposite;
        std::vector<Constraint> constraints;
    };
    [[nodiscard]] std::optional<SketchRectangleMidpointSnap>
    inferred_sketch_rectangle_midpoint_snap(
        const std::array<double, 2>& opposite,
        const std::string& current_snap_geometry_id = {},
        std::optional<zima::sketcher::ConstraintKind> current_snap_kind = {}) const;
    void accept_sketch_rectangle_axis(
        const zima::viewer::ViewerCandidate& candidate);
    bool accept_sketch_polygon_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_polygon_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_circle_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_circle_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    [[nodiscard]] std::optional<std::pair<double, std::string>>
        inferred_sketch_circle_radius(
            const std::array<double, 2>& rim_position) const;
    struct SketchCircleTangentInference {
        double radius{};
        std::string support_id;
        std::array<double, 2> contact{};
        zima::sketcher::ConstraintKind contact_kind{zima::sketcher::ConstraintKind::PointOnLine};
    };
    std::optional<SketchCircleTangentInference>
        pending_circle_tangent_inference_;
    [[nodiscard]] std::optional<SketchCircleTangentInference>
        inferred_sketch_circle_tangent(
            const std::array<double, 2>& rim_position) const;
    bool accept_sketch_arc_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_arc_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_ellipse_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_ellipse_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_elliptical_arc_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_elliptical_arc_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_bspline_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void preview_sketch_bspline_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    bool accept_sketch_text_ray(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void constrain_selected_segment(zima::sketcher::ConstraintKind kind);
    void start_sketch_coincident(
        zima::sketcher::ConstraintKind kind =
            zima::sketcher::ConstraintKind::Coincident);
    void cancel_sketch_coincident();
    void accept_sketch_coincident_point(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_midpoint();
    void cancel_sketch_midpoint();
    void accept_sketch_midpoint_selection(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_symmetric();
    void set_sketch_symmetric_axis_contract();
    void accept_sketch_symmetric_selection(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_concentric();
    void set_sketch_concentric_contract();
    void accept_sketch_concentric_selection(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_tangent();
    void set_sketch_tangent_contract();
    void accept_sketch_tangent_selection(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_common_tangent();
    void set_sketch_common_tangent_contract();
    void accept_sketch_common_tangent_selection(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_segment_pair(zima::sketcher::ConstraintKind kind);
    void set_sketch_pair_contract();
    void accept_sketch_segment_pair(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_point_dimension(zima::sketcher::DimensionKind kind);
    void accept_sketch_point_dimension(
        const zima::viewer::ViewerCandidate& candidate);
    void start_sketch_universal_dimension();
    void reset_sketch_universal_dimension(bool keep_active);
    void set_sketch_universal_dimension_contract();
    void accept_sketch_universal_dimension(
        const zima::viewer::ViewerCandidate& candidate);
    [[nodiscard]] bool accept_sketch_universal_dimension_ray(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction);
    [[nodiscard]] bool accept_sketch_dimension_placement_ray(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction);
    void finish_pending_linear_dimension(
        const std::array<double, 2>& cursor);
    void start_sketch_line_pair_dimension(zima::sketcher::DimensionKind kind);
    void accept_sketch_line_pair_dimension(
        const zima::viewer::ViewerCandidate& candidate);
    void toggle_selected_sketch_point_fixed();
    [[nodiscard]] bool begin_sketch_point_drag(
        const zima::viewer::ViewerCandidate& candidate,
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void update_sketch_point_drag(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void end_sketch_point_drag();

    void update_sketch_dimension_drag(
        const zima::kernel::Vec3& origin, const zima::kernel::Vec3& direction);
    void end_sketch_dimension_drag();
    [[nodiscard]] bool begin_placement_reference_drag(
        const zima::viewer::ViewerCandidate& candidate);
    void update_placement_reference_drag(
        const zima::kernel::Vec3& ray_origin,
        const zima::kernel::Vec3& ray_direction);
    void end_placement_reference_drag();
    void set_selected_component_origin(const std::string& instance_path);
    void set_component_translation_handle(const zima::assembly::AssemblyDocument&,
        const zima::assembly::PartOccurrence&,const std::string& instance_path,bool enabled);
    std::string selected_mechanism_id() const;
    std::string active_mechanism_id_,active_mechanism_document_,active_mechanism_top_,active_mechanism_path_;
    std::shared_ptr<const int> active_mechanism_identity_,active_mechanism_top_identity_;
    MechanismMotionController* mechanism_controller(const std::string& id);
    [[nodiscard]] QString mechanism_reference_hover_label(const viewer::ViewerCandidate&) const;
    void inspect_mechanism_selection(const std::string& instance_path = {}, bool partners = false);
    [[nodiscard]] bool begin_component_drag(
        const zima::viewer::ViewerCandidate& candidate,
        const zima::kernel::Vec3& ray_origin,
        const zima::kernel::Vec3& ray_direction);
    void update_component_drag(
        const zima::kernel::Vec3& ray_origin,
        const zima::kernel::Vec3& ray_direction);
    void end_component_drag();
    void prepare_component_motion_preview(const zima::assembly::AssemblyDocument&);
    bool update_component_motion_preview(const zima::assembly::AssemblyDocument&,
        zima::kernel::Vec3 grip,
        std::vector<std::pair<zima::kernel::Vec3,zima::kernel::Vec3>> guides = {},std::string value_label = {});
    bool end_component_motion_preview();
    void discard_component_drag_history_scene();
    [[nodiscard]] bool component_drag_history_scene_matches(bool redo) const;
    [[nodiscard]] std::function<bool()> restore_component_drag_history_scene(bool redo);
    void clear_selected_sketch_geometry();
    [[nodiscard]] bool delete_selected_sketch_geometry();
    void append_sketch_geometry_role_actions(QMenu&, const zima::sketcher::Sketch&, const std::string&);
    void set_active_sketch_geometry_construction(
        const std::string& geometry_id, bool construction);
    void remove_sketch_relation(
        const std::string& sketch_id, const std::string& relation_id,
        bool dimension);
    void toggle_part_container_suppressed(const std::string& container_id);
    bool part_element_context_menu_enabled(const std::string& owner_id) const;
    bool tree_item_context_menu_enabled(QTreeWidgetItem* item) const;
    std::function<void(QTreeWidgetItem*, const QPoint&)> tree_context_menu_;
    void add_tree_rename_action(QMenu& menu,QTreeWidgetItem* item);
    QAction* exec_tree_menu(QMenu& menu,QTreeWidgetItem* item,const QPoint& position);
    void add_feature_group_action(QMenu& menu,QTreeWidgetItem* item);
    void add_object_rename_action(QMenu& menu,const std::string& document,const std::string& kind,const std::string& object);
    bool tree_item_reorder_enabled(QTreeWidgetItem* item) const;
    bool reorder_tree_item(QTreeWidgetItem* item, const QString& before, bool commit);
    bool reorder_part_history(const std::string& id, const std::string& before, bool commit);
    void move_part_container(const std::string& container_id, int direction);
    void retire_history_deletion_interaction();
    void delete_part_object(const std::string& object_id, const QString& kind,
        bool ask_confirmation = true);
    void show_sketch_dimension_properties(
        const std::string& sketch_id, const std::string& dimension_id = {},
        zima::sketcher::DimensionKind creation_kind =
            zima::sketcher::DimensionKind::Distance,
        const std::string& first_point_id = {},
        const std::string& second_point_id = {},
        const std::string& first_geometry_id = {},
        const std::string& second_geometry_id = {},
        std::optional<std::array<double, 2>> placement = std::nullopt);
    void edit_created_sketch_dimension_inline(
        const std::string& sketch_id, const std::string& semantic_key);
    void regenerate_active_part();
    void undo();
    void redo();
    [[nodiscard]] zima::workspace::PartCalculationPolicy part_calculation_policy() const;
    [[nodiscard]] std::optional<zima::document::HistoryRollbackBoundary>
    part_history_rollback_boundary(const std::string& container_id);
    [[nodiscard]] std::vector<zima::kernel::BodyResult> calculate_part(
        const zima::document::PartDocument& document,
        const std::vector<zima::kernel::BodyResult>* previous = nullptr) const;
    [[nodiscard]] std::vector<zima::kernel::BodyResult>
    calculate_part_with_resolved_references(
        zima::document::PartDocument& document,
        const std::vector<zima::kernel::BodyResult>* previous = nullptr) const;
    std::set<std::string> family_open_sources_;
    void refresh_tabs();
    void schedule_background_physical_analysis();
    void run_background_physical_analysis();
    bool background_physical_analysis_scheduled_{};
    std::uint64_t background_physical_analysis_schedule_generation_{};
    std::set<std::string> background_physical_analysis_jobs_;
    // Optional command-owned Assembly scene, built synchronously after source
    // refresh. Tree, actions and selection preparation still run normally.
    void refresh_scene(std::function<zima::kernel::ViewerMesh()> assembly_preview = {},
                       bool rebuild_tree = true,
                       std::function<bool()> retain_assembly_scene = {},
                       std::function<std::optional<zima::kernel::ViewerMesh>()> prepared_assembly_input = {},
                       bool retain_parameter_dimensions = false,
                       bool staging_component = false);
    [[nodiscard]] bool part_history_insertion_allowed() const;
    void track_tree_edit(QDialog* dialog);
    void add_pending_tree_item(QTreeWidgetItem* parent,
        const std::string& document_id,
        const zima::assembly::InstancePath& instance_path, bool assembly);
    QPointer<QDialog> tree_edit_dialog_;
    std::string tree_edit_document_id_;
    std::optional<zima::document::HistoryContainer> tree_edit_sketch_container_;
    void show_body_color_dialog();
    void update_body_color_actions();
    // Occurrence paths are reusable while runtime identity and calculated data
    // generation match. Surface styles are still read on every refresh.
    struct AppearancePreviewPaths {
        std::shared_ptr<const int> source;
        std::uint64_t generation{};
        std::set<std::string> paths;
    };
    std::optional<AppearancePreviewPaths> appearance_preview_paths_;
    struct AssemblyAppearanceStamp {
        std::string displayed;
        std::vector<std::pair<std::shared_ptr<const int>,std::uint64_t>> sources;
        bool operator==(const AssemblyAppearanceStamp&) const = default;
    };
    std::optional<AssemblyAppearanceStamp> applied_assembly_appearance_;
    void update_viewer_body_colors(const zima::kernel::Appearance* preview = nullptr,
        const std::string& preview_path = {},
        std::optional<zima::kernel::ViewerMesh>* assembled_scene = nullptr,
        const std::set<std::string>* preview_sources = nullptr);
    [[nodiscard]] std::optional<std::string> selected_occurrence_path() const;

    void update_document_kind_button();
    void navigate_document_kind();
    void add_part_tree_children(
        QTreeWidgetItem* parent,
        const zima::document::PartDocument& document);
    void populate_occurrence_history(QTreeWidgetItem* item);
    void edit_occurrence_history(QTreeWidgetItem* item);
    void populate_sketch_tree(const zima::sketcher::Sketch& sketch);
    [[nodiscard]] std::pair<zima::kernel::Vec3, zima::kernel::Vec3>
    active_part_local_ray(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction) const;
    [[nodiscard]] std::pair<zima::kernel::Vec3, zima::kernel::Vec3>
    active_assembly_local_ray(
        const zima::kernel::Vec3& origin,
        const zima::kernel::Vec3& direction) const;
    QTreeWidgetItem* add_assembly_tree_groups(QTreeWidgetItem*,const std::string&,
        const zima::assembly::InstancePath&);
    void add_assembly_tree_children(
        QTreeWidgetItem* parent,
        const std::string& assembly_document_id,
        const zima::assembly::InstancePath& parent_path,
        bool ancestor_suppressed = false);
    void add_snapshot_tree_children(
        QTreeWidgetItem* parent,
        const std::vector<zima::assembly::OccurrenceSnapshot>& snapshots,
        const std::string& owner_assembly_document_id,
        const zima::assembly::InstancePath& parent_path,
        bool ancestor_suppressed = false);
    void select_occurrence(const std::string& instance_path,bool additive=false);
    [[nodiscard]] std::vector<std::string> selected_component_paths() const;
    bool delete_selected_components();
    void select_container(const std::string& container_id);
    void show_component_properties(
        const std::string& instance_path, bool start_reference_entry = false,
        std::function<bool()> restore_cancelled_insertion = {},
        const QString& pending_source_file = {});
    void choose_component_source_file(const std::string& instance_path);
    struct CopiedComponent {
        std::string source_id;
        std::filesystem::path file;
    };
    std::optional<CopiedComponent> copied_component_;
    bool show_empty_assembly_context_menu();
    void show_component_context_menu(
        const std::string& instance_path, const QPoint& global_position);
    [[nodiscard]] std::optional<std::string> resolve_active_occurrence(
        const std::string& part_document_id) const;

protected:
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
};

}  // namespace zima::app
