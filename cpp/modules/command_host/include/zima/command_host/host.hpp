#pragma once
#include <zima/commands/dispatcher.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <functional>
#include <optional>

class QImage;

namespace zima::command_host {
using commands::Json;
using commands::Result;
struct Settings {
    workspace::NativeTemplateSettings templates;
    std::map<std::string,std::string> units;
    std::function<std::string(const std::string&)> normalize_document_name;
    document::SweepPrecisionDefaults sweep_precision_defaults;
};
struct Interaction {
    bool browser_active{};
    bool editing{};
    bool template_document{};
    bool template_editor_ready{};
    std::string active_occurrence, active_sketch;
    Json selection=nullptr, hover=nullptr, camera=nullptr;
    Json pointer={{"inside_view",false}};
};
enum class ChangeKind { Open, New, Save, Regenerate, History, Model, Activate, Occurrence, Close, Copy, Directory, Files, Metadata, Appearance, Rename };
struct Change { ChangeKind kind; std::string document_id; bool clear_selection{}; };
enum class Activity { Read, Write, Export, Rename };
struct Options {
    std::filesystem::path browser_directory;
    std::function<bool(const std::string&)> open_browser;
    std::function<void()> bookmarks_changed;
    std::function<void(const std::filesystem::path&)> reserve_directory;
    std::function<Settings()> settings;
    std::function<Interaction()> interaction;
    std::function<std::string(const char*)> translate;
    // Must finish (and propagate failures) before returning. Task captures no Workspace.
    // A GUI can wait with its event loop; a command-line host executes directly.
    std::function<void(std::function<void()>)> run_io;
    std::function<void(Activity,const std::filesystem::path&)> progress;
    std::function<void()> fit;
    // Capture on the View owner thread; the immutable image may be encoded by run_io.
    std::function<QImage()> capture_view;
};
[[nodiscard]] Json documents(const workspace::Workspace& workspace);
[[nodiscard]] Json model_tree(const workspace::Workspace& workspace,
    const std::string& document_id, std::size_t limit=2000);

// Synchronous, Workspace-owner-thread command execution. No Qt or window callbacks
// implement model operations. Optional adapters supply interaction, I/O scheduling
// and view-only actions. Changes tell the caller which presentation to refresh.
class Host {
public:
    Host(workspace::Workspace&,const kernel::OcctKernel&,std::filesystem::path& working_directory,Options={});
    Host(const Host&)=delete;
    Host& operator=(const Host&)=delete;
    // Bind a destination check to one synchronous GUI command, including
    // implicit source saves. Manual/CLI commands keep their normal behavior.
    using WriteCheck = std::function<bool(const std::filesystem::path&)>;
    [[nodiscard]] Result with_write_check(const WriteCheck& check, const std::function<Result()>& command);
    [[nodiscard]] bool permits_write(const std::filesystem::path& path) const {
        return !write_check_ || (*write_check_)(path);
    }
    [[nodiscard]] Result execute_text(std::string_view text);
    [[nodiscard]] Result execute(const Json& request);
    [[nodiscard]] const std::optional<Change>& change() const { return change_; }
private:
    workspace::Workspace& workspace_;
    const kernel::OcctKernel& kernel_;
    std::filesystem::path& directory_;
    Options options_;
    const WriteCheck* write_check_{};
    void change_directory(const std::filesystem::path& path,bool required=false) {
        if(write_check_)return; // A restricted Save/Copy must never move its own boundary.
        try {if(options_.reserve_directory)options_.reserve_directory(path);}
        catch(const std::exception&) {if(required)throw;return;}
        directory_=path;
    }
    commands::Dispatcher dispatcher_;
    struct SketchEditCommand {
        commands::Command declaration;
        std::function<Json(sketcher::Sketch&,const Json&)> operation;
    };
    // Only local Sketch mutations are eligible for an owning feature's batch.
    std::map<std::string,SketchEditCommand> sketch_edit_commands_;
    [[nodiscard]] commands::Dispatcher sketch_draft_dispatcher(sketcher::Sketch&) const;
    bool executing_{};
    std::optional<Change> change_;
    void register_commands();
    void register_browser_commands();
    void register_template_commands();
    void register_template_object_commands();
    void register_primitive_commands();
    void register_profile_commands();
    void register_holes_commands();
    void register_bend_commands();
    void register_solid_state_commands();
    void register_flat_commands();
    void register_assembly_cut_commands();
    void register_sweep_commands();
    void register_opening_commands();
    void register_hole_commands();
    void register_appearance_commands();
    void register_section_commands();
    void register_measurement_commands();
    void register_body_properties_commands();
    void register_drill_point_commands();
    void register_shell_commands();
    void register_edge_treatment_queries();
    void register_edge_treatment_commands();
    void register_value_lock_commands();
    void register_derived_copy_queries();
    void register_derived_copy_commands();
    void register_document_commands();
    void register_body_commands();
    void register_history_commands();
    void register_reference_commands();
    void register_construction_commands();
    void register_model_dimension_layout_commands();
    void register_placement_commands();
    void register_sketch_commands();
    void register_sketch_curve_commands();
    void register_sketch_relation_commands();
    void register_sketch_dimension_commands();
    void register_sketch_reference_commands();
    void register_sketch_text_commands();
    void register_sketch_spline_commands();
    void register_import_commands();
    void register_export_commands();
    void register_named_view_commands();
    void register_metadata_commands();
    void register_engineering_metadata_commands();
    void register_component_commands();
    void register_component_property_commands();
    void register_drawing_commands();
    void register_drawing_annotation_commands();
    void register_drawing_balloon_commands();
    void register_drawing_dimension_commands();
    void register_drawing_title_commands();
    void add_sketch_query(commands::Command,std::function<Json(const sketcher::Sketch&,const Json&)>);
    void add_sketch_command(commands::Command,std::function<Json(sketcher::Sketch&,const Json&)>);
    [[nodiscard]] Interaction interaction() const;
    [[nodiscard]] std::string tr(const char*) const;
    [[nodiscard]] Result target(const Json&) const;
    [[nodiscard]] Result run(const std::function<Result()>&);
    void io(std::function<void()> task) const;
    void activate(const std::string& id);
};
} // namespace zima::command_host
