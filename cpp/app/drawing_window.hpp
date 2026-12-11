#pragma once

#include <zima/drawing/drawing_document.hpp>

#include <QMainWindow>
#include <QPointer>
#include <QPointF>
#include <QRectF>

#include <filesystem>
#include <functional>

class QAction;
class QLineEdit;
class QDialog;
class QComboBox;
class QLabel;
class QPushButton;
class QDoubleSpinBox;
class QTabBar;
class QToolBar;
class QMenu;

namespace zima::workspace { class Workspace; class DrawingProjection; struct SheetSettings; }

namespace zima::app {

class DrawingCanvas;
struct ApplicationSettings;

class DrawingWindow final : public QMainWindow {
public:
    explicit DrawingWindow(
        zima::workspace::Workspace* workspace = nullptr,
        bool create_initial_document = true);
    void save_pdf();
    void fit_sheet();
    void navigate_view(const QPointF& pan_fraction,double logarithmic_zoom_in);
    QRectF sheet_rectangle_for_test() const;
    std::optional<QPointF> witness_grip_for_test(const std::string&,const std::string&,int)const;
    void export_dxf(const std::filesystem::path& path);
    void export_jpg(const std::filesystem::path& path);
    void export_pdf(const std::filesystem::path& path);
    void edit_workspace_document(const std::string& document_id);
    void set_formats_directory(const QString& directory);
    void set_view_defaults(const ApplicationSettings& settings);
    void set_status_handler(std::function<void(const QString&)> handler);
    [[nodiscard]] const zima::drawing::DrawingDocument& document_for_test() const {
        return document_;
    }
    void set_document_changed_handler(std::function<void()> handler) { changed_handler_=std::move(handler); }
    void set_selection_handler(std::function<void(const std::vector<std::string>&)> handler) { selection_handler_=std::move(handler); }
    void select_tree_entities(const std::vector<std::string>& ids, const std::string& current);
    void populate_selection_menu(QMenu& menu);
    void erase_selected_entities();
    void set_properties_handler(std::function<void(QDialog*)> handler) { properties_handler_=std::move(handler); }
    [[nodiscard]] std::string selected_source_id() const;
    void select_view(const std::string& view_id);
    void select_manual_dimension(const std::string& view, const std::string& id);
    void select_model_annotation(const std::string& view, const std::string& key);
    void select_view_for_test(const std::string& view_id);
    std::optional<QPointF> view_rectangle_center_for_test(const std::string& id) const;
    std::optional<QRectF> view_rectangle_for_test(const std::string& id) const;
    std::optional<QPointF> view_label_center_for_test(const std::string& id,bool section=false)const;
    std::optional<QPointF> annotation_handle_for_test(const std::string& id,int end=0,bool dimension=false)const;
    std::optional<QPointF> detail_label_handle_for_test(const std::string& id)const;
    std::optional<QPointF> model_annotation_handle_for_test(const zima::drawing::ModelAnnotationReference&,int end=0,const std::string& view={})const;
    std::optional<QPointF> balloon_handle_for_test(const std::string&,int end=0)const;
    QImage render_sheet_for_test(bool printing)const;
    void load_frame_for_test(const std::filesystem::path& path);
    void load_title_block_for_test(const std::filesystem::path& path);
    std::optional<QPointF> title_field_center_for_test(const std::string& id) const;
    std::optional<std::string> title_field_text_for_test(const std::string& id) const;

private:
    void hideEvent(QHideEvent* event) override;
    QPointer<QDialog> title_dialog_;
    zima::drawing::DrawingDocument document_;
    std::filesystem::path path_;
    zima::workspace::Workspace* workspace_{};
    std::string workspace_document_id_;
    std::shared_ptr<const int> workspace_runtime_identity_;
    std::uint64_t workspace_generation_{};
    QTabBar* sheets_{};
    QString formats_directory_;
    zima::drawing::ViewOrientation default_view_orientation_{zima::drawing::ViewOrientation::Isometric};
    int default_dimension_decimal_places_{3};
    zima::drawing::DisplayStyle default_view_style_{zima::drawing::DisplayStyle::HiddenEdges};
    zima::drawing::TangentEdgeStyle default_tangent_edges_{zima::drawing::TangentEdgeStyle::Hidden};
    bool properties_after_placement_{true};
    QComboBox* source_variant_{};
    QWidget* sheet_controls_{};
    QPointer<QDialog> view_dialog_;
    DrawingCanvas* canvas_{};
    QLabel* state_{};
    std::function<void(const QString&)> status_handler_;
    std::function<void()> changed_handler_;
    std::function<void(const std::vector<std::string>&)> selection_handler_;
    std::function<void(QDialog*)> properties_handler_;
    void set_status_message(const QString& message);
    QComboBox* sheet_format_{};
    QComboBox* projection_method_{};
    QDoubleSpinBox* scale_numerator_{};
    QDoubleSpinBox* scale_denominator_{};
    QToolBar* drawing_toolbar_{};
    QAction* save_action_{};
    QAction* add_sheet_action_{};
    QAction* remove_sheet_action_{};
    QAction* edit_sheet_action_{};
    QAction* edit_title_block_action_{};
    QAction* insert_view_action_{};
    QAction* insert_detail_action_{};
    QAction* projected_view_action_{};
    QAction* edit_view_action_{};
    QAction* regenerate_view_action_{};
    QAction* delete_view_action_{};
    QAction* selection_action_{};
    QAction* linear_dimension_action_{};
    QAction* chain_dimension_action_{};
    QAction *dimension_jog_action_{},*dimension_break_action_{};
    QAction* dimension_align_action_{};
    QAction* quick_pdf_action_{};
    QAction* quick_dxf_action_{};
    QAction* text_action_{};
    QAction* symbol_action_{};
    QAction* balloon_action_{};
    QAction* show_erase_action_{};

    void create_actions();
    void create_layout();
    void new_document();
    void open_document();
    void save_document();
    void add_sheet();
    void remove_sheet();
    void edit_sheet();
    void set_sheet_settings(const std::string&,const zima::workspace::SheetSettings&);
    void load_frame();
    void remove_frame();
    void load_title_block();
    void select_title_block_variant(const std::filesystem::path& source={});
    void select_frame_variant(const std::filesystem::path& source={});
    void remove_title_block();
    void edit_title_block();
    void insert_view();
    void quick_export(bool pdf);
    void insert_detail();
    void show_detail_properties(zima::drawing::DrawingView,bool creating);
    void show_view_properties(zima::drawing::DrawingView view, bool creating,
        std::shared_ptr<zima::workspace::DrawingProjection> projection = {});
    void commit_view(zima::drawing::DrawingView accepted,const std::string& sheet_id,bool creating,
        zima::workspace::DrawingProjection* cache);
    void update_source_variant();
    void show_drawing_settings();
    void create_projected_view();
    void edit_selected_view();
    void regenerate_selected_view();
    void delete_selected_view();
    void start_selection();
    void start_linear_dimension();
    void show_balloon_properties(const std::string& id = {});
    void show_text_properties(const std::string& id = {});
    void show_symbol_properties(const std::string& id = {});
    void show_dimension_properties(const std::string&,int,
        std::optional<drawing::DrawingDimensionKind> creation_kind = {});
    void show_erase();
    void edit_model_dimension_value(const std::string&, const std::string&, QPointF);
    QPointer<QLineEdit> inline_dimension_edit_;
    void edit_model_dimension(const std::string&,const std::string&);
    void update_action_states();
    void refresh(bool changed = true);
    void sync_workspace_document(bool changed = true);
    void refresh_title_block_context();
    [[nodiscard]] zima::drawing::DrawingSheet* active_sheet();
};

}  // namespace zima::app
