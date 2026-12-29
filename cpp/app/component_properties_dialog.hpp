#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <zima/ui/properties_subwindow.hpp>

#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>

class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTabBar;
class QToolButton;
class QTableWidget;

namespace zima::ui {
class ReferenceCellItem;
}  // namespace zima::ui

namespace zima::app {

// Embedded placement-reference table for an Assembly component: up to four
// rows are entered directly in this dialog instead of
// via separate Plane/Axis/Point/Angle Mate commands and a "Vazby" tree
// branch. Each row picks a component-side reference (geometry on the
// occurrence being placed, in its own un-transformed source-body frame) and
// a target-side reference (geometry on the assembly origin or on another
// already-placed component), a mate type (reusing the existing
// zima::assembly::MateKind values), an offset/angle value, and a FLIP
// toggle (zima::ui::build_reference_row_flip_button) with the same
// semantics as zima::document::ConstructionReference::flip.
class ComponentPropertiesDialog final : public zima::ui::PropertiesSubWindow {
public:
    void select_position(const std::string& id);
    void configure_position_entry(bool inserting,std::function<void()> finish){
        inserting_=inserting;finish_position_entry_=std::move(finish);
    }
    static QString position_status(const assembly::PartOccurrence&);
    using ReferenceLabelResolver = std::function<std::optional<QString>(const zima::assembly::MateReference&)>;
    void set_reference_label_resolver(ReferenceLabelResolver resolver);
    void set_variant_choices(const std::vector<std::pair<std::string, std::string>>& choices,
        const std::string& selected, std::function<void(std::string)> changed);
    void preview_source(const assembly::PartOccurrence&);
    void set_source_display(const QString& path, const QString& filename, bool assembly, bool skeleton);
    void set_source_request_callback(std::function<void()> callback);
    void set_default_origin_callback(std::function<void()> callback) { default_origin_request_=std::move(callback); }
    using CommitCallback = std::function<void(zima::assembly::PartOccurrence)>;
    using PreviewCallback = std::function<void(
        const zima::assembly::PartOccurrence&)>;
    // Requests the viewer accept the next pick for placement-reference row
    // `index`'s `component_side` cell (true = component-side/moving
    // reference, false = target-side/fixed reference).
    using ReferenceRequestCallback = std::function<void(std::size_t index, bool component_side)>;
    using ReferenceHighlightsChangedCallback = std::function<void()>;

    ComponentPropertiesDialog(
        const zima::assembly::PartOccurrence& initial,
        CommitCallback commit,
        QWidget* parent);

    // Identity of the occurrence this dialog edits, used by the viewer to
    // gate free-component drag to the occurrence currently open for editing
    // (matching Python's `assembly_component_dialog`/`dialog.component`
    // guard in `_on_insertion_origin_dragged`).
    [[nodiscard]] const std::string& occurrence_id() const {
        return initial_.occurrence_id;
    }

    // Updates a pending drag pose and recalculates its transient preview.
    void set_pending_placement(const zima::assembly::ComponentPlacement& placement);
    // One private point-drag update, including bounded driving distances.
    void set_pending_motion(const zima::assembly::PartOccurrence& occurrence);
    [[nodiscard]] bool set_inline_placement_value(
        const std::string& key, double value);
    void set_placement_error(const QString& message);
    [[nodiscard]] bool accepts_reference_row(std::size_t index) const {
        return index<zima::assembly::max_component_mates &&
            (index<placement_references_.size() || (!fully_constrained_ && index==placement_references_.size()));
    }
    void set_solved_placement(const zima::assembly::ComponentPlacement& placement,
        const zima::assembly::ComponentConstraintState& state);

    using MeasureReference=std::function<std::optional<double>(const zima::assembly::PartOccurrence&,const zima::assembly::ComponentPlacementReference&)>;
    void set_reference_measure_callback(MeasureReference callback){measure_reference_=std::move(callback);}
    void set_reference_request_callback(ReferenceRequestCallback callback);
    void set_preview_callback(PreviewCallback callback);
    // Assigns the picked reference to row `index`'s component-side or
    // target-side cell and refreshes that row's display. Failed assignment
    // retains the pending definition and the currently armed input.
    bool set_placement_reference(std::size_t index, bool component_side,
        zima::assembly::MateReference reference, const QString& label,
        std::optional<bool> initial_flip = std::nullopt);
    // Replace the complete pending placement in one preview transaction.
    void set_placement_references(
        std::vector<zima::assembly::ComponentPlacementReference> references);
    [[nodiscard]] zima::assembly::PartOccurrence pending_value() const { return current_value(); }
    void set_active_reference_cell(
        std::optional<std::size_t> index, bool component_side = true);
    void set_reference_inspected(
        std::size_t index, bool component_side, bool inspected);
    void clear_reference_highlights();
    void set_reference_highlights_changed_callback(
        ReferenceHighlightsChangedCallback callback);
    [[nodiscard]] std::vector<zima::assembly::MateReference>
        highlighted_references() const;
    [[nodiscard]] const std::vector<zima::assembly::ComponentPlacementReference>&
        placement_references() const { return placement_references_; }

protected:
    bool submit() override;

private:
    ReferenceLabelResolver reference_label_resolver_;
    zima::assembly::PartOccurrence initial_;
    QCheckBox* bom_ignore_variant_{};
    CommitCallback commit_;
    std::array<QDoubleSpinBox*, 3> translation_{};
    std::array<QDoubleSpinBox*, 3> rotation_{};
    QLabel* error_{};
    QLabel* freedom_{};
    QComboBox* variant_{};
    QTabBar* positions_{};
    bool inserting_{};
    std::function<void()> finish_position_entry_;
    void store_active_position(assembly::PartOccurrence&,bool materialize) const;
    enum class PositionAction { Select, Add, Duplicate, Remove };
    void change_position(const std::string& id,PositionAction action);
    void remove_position(int index);
    void build_position_controls();
    void refresh_positions();
    QLineEdit* source_{};
    QLabel* source_filename_{};
    QLabel* source_icon_{};
    std::function<void()> source_request_;
    std::function<void()> default_origin_request_;

    QTableWidget* placement_table_{};
    bool fully_constrained_{};
    std::vector<zima::assembly::ComponentPlacementReference> placement_references_;
    std::array<zima::ui::ReferenceCellItem*, zima::assembly::max_component_mates> component_items_{};
    std::array<zima::ui::ReferenceCellItem*, zima::assembly::max_component_mates> target_items_{};
    std::array<QComboBox*, zima::assembly::max_component_mates> mate_type_combos_{};
    std::array<QDoubleSpinBox*, zima::assembly::max_component_mates> offset_fields_{};
    std::array<QWidget*, zima::assembly::max_component_mates> flip_buttons_{};
    std::array<QToolButton*, zima::assembly::max_component_mates> limit_buttons_{};
    std::array<QToolButton*, zima::assembly::max_component_mates> component_inspection_buttons_{};
    std::array<QToolButton*, zima::assembly::max_component_mates> target_inspection_buttons_{};
    ReferenceRequestCallback reference_request_;
    ReferenceHighlightsChangedCallback reference_highlights_changed_;
    PreviewCallback preview_;
    MeasureReference measure_reference_;
    std::array<bool, zima::assembly::max_component_mates> capture_reference_value_{};
    std::optional<std::size_t> active_reference_index_;
    bool active_reference_component_side_{true};
    std::set<std::pair<std::size_t, bool>> inspected_reference_cells_;

    void refresh_placement_table();
    void apply_reference_visual_states();
    void toggle_reference_highlight(std::size_t index, bool component_side);
    void remove_placement_reference(std::size_t index);
    [[nodiscard]] zima::assembly::PartOccurrence current_value() const;
    void notify_preview();
};

}  // namespace zima::app
