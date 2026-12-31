#include "trail.hpp"
#include "../seam_inspection_dialog.hpp"
#include "../quick_clip_preview.hpp"
#include <zima/workspace/operation_input.hpp>
#include "cfd_studies.inc"
#include "../finite_wing_dialog.hpp"
#include <zima/workspace/named_view_operations.hpp>
#include "workspace_internal.hpp"
#include "../command_console.hpp"
#include "../dxf/editor.hpp"
#include "../figures/figure_tab.hpp"
#include <QDockWidget>
#include "../sketch_geometry_roles.hpp"
#include "../file_manager_tab.hpp"
#include "ordinary_selection.hpp"
#include "../ordinary_occurrence_pick.hpp"
#include <zima/workspace/document_operations.hpp>
#include "tool_button_style.hpp"
#include "toolbar_style.hpp"
#include "../command_button_paint.hpp"
#include "../documentation.hpp"
#include "../venturi_dialog.hpp"

namespace zima::app {
using namespace workspace_detail;

namespace {
class ApplicationWordmarkLabel final : public QLabel {
public:
    explicit ApplicationWordmarkLabel(QWidget* parent):QLabel(parent) {
        setObjectName(QStringLiteral("applicationWordmark"));
        setAlignment(Qt::AlignCenter);
        setContentsMargins(6, 0, 6, 0);
        refresh();
    }
protected:
    void changeEvent(QEvent* event) override {
        QLabel::changeEvent(event);
        if(event->type()==QEvent::PaletteChange || event->type()==QEvent::DevicePixelRatioChange)refresh();
    }
private:
    void refresh() {
        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        const QSize size(122, 28);
        const qreal scale = devicePixelRatioF();
        const auto wordmark = application_wordmark(dark ? QColor("#FFFFFF") : QColor("#071729"));
        auto pixmap = QPixmap::fromImage(wordmark.scaled((QSizeF(size) * scale).toSize(),
            Qt::KeepAspectRatio, Qt::SmoothTransformation));
        pixmap.setDevicePixelRatio(scale);
        setPixmap(pixmap);
        setFixedSize(size.width() + 12, 38);
    }
};
}

void AssemblyWorkspaceWindow::create_actions() {
    const auto t = [this](const char* key, const char* fallback) {
        return application_settings_.text(
            QString::fromLatin1(key), QString::fromUtf8(fallback));
    };
    const auto make_action = [this](const QString& text, const char* icon = nullptr) {
        auto* action = new QAction(text, this);
        if (icon != nullptr) action->setIcon(resource_icon(QString::fromLatin1(icon)));
        return action;
    };

    auto* file = menuBar()->addMenu(t("menu.file", "Soubor"));
    file->setObjectName("fileMenu");
    new_document_action_ = make_action(t("menu.file.new", "Nový"), "new");
    new_document_action_->setObjectName("newDocumentAction");
    new_document_action_->setShortcuts({QKeySequence(Qt::Key_F1), QKeySequence::New});
    connect(new_document_action_, &QAction::triggered, this,
        [this] { new_document(); });
    file->addAction(new_document_action_);
    open_document_action_ = make_action(t("menu.file.open", "Otevřít..."), "open");
    open_document_action_->setObjectName("openDocumentAction");
    open_document_action_->setShortcuts({QKeySequence(Qt::Key_F2), QKeySequence::Open});
    connect(open_document_action_, &QAction::triggered, this,
        [this] { open_document(); });
    file->addAction(open_document_action_);
    import_action_ = make_action(t("menu.file.import", "Importovat…"), "import");
    import_action_->setObjectName("importDocumentAction");
    import_action_->setShortcut(QKeySequence(Qt::Key_F6));
    connect(import_action_, &QAction::triggered, this, [this] { import_file(); });
    export_action_ = make_action(t("menu.file.export", "Exportovat…"), "export");
    export_action_->setObjectName("exportDocumentAction");
    export_action_->setShortcut(QKeySequence(Qt::Key_F7));
    connect(export_action_, &QAction::triggered, this, [this] { export_file(); });
    close_document_action_ = make_action(t("menu.file.close", "Zavřít"), "close");
    close_document_action_->setObjectName("closeDocumentAction");
    close_document_action_->setShortcuts({QKeySequence(Qt::Key_F10), QKeySequence(Qt::Key_F9), QKeySequence::Close});
    connect(close_document_action_, &QAction::triggered, this,
        [this] { close_document(); });
    save_action_ = make_action(t("menu.file.save", "Uložit"), "save");
    save_action_->setObjectName("saveDocumentAction");
    save_action_->setShortcuts({QKeySequence(Qt::Key_F3), QKeySequence::Save});
    save_action_->setShortcutContext(Qt::ApplicationShortcut);
    connect(save_action_, &QAction::triggered, this,
        [this] { if(auto* f=dynamic_cast<FigureTab*>(active_preview_.data()))f->save();else if(auto* d=dynamic_cast<DxfEditor*>(active_preview_.data()))d->save();else save_active_document(); });
    file->addAction(save_action_);
    save_as_action_ = make_action(
        t("menu.file.save_as", "Uložit jako..."), "save-as");
    save_as_action_->setObjectName("saveDocumentAsAction");
    save_as_action_->setToolTip(tr("Uložit kopii dokumentu včetně navázaného modelu nebo výkresů; původní dokument zůstane otevřený."));
    save_as_action_->setShortcuts({QKeySequence(Qt::Key_F4), QKeySequence::SaveAs});
    save_as_action_->setEnabled(false);
    connect(save_as_action_, &QAction::triggered, this,
        [this] { if(auto* f=dynamic_cast<FigureTab*>(active_preview_.data()))f->save();else if(auto* d=dynamic_cast<DxfEditor*>(active_preview_.data()))d->save(true);else save_active_document_as(); });
    file->addAction(save_as_action_);
    file->addAction(import_action_);
    file->addAction(export_action_);
    rename_document_action_ = make_action(
        t("menu.file.rename", "Přejmenovat…"), "rename");
    rename_document_action_->setObjectName("renameDocumentAction");
    rename_document_action_->setShortcut(QKeySequence(Qt::Key_F8));
    rename_document_action_->setEnabled(false);
    connect(rename_document_action_, &QAction::triggered, this,
        [this] { rename_document_file(); });
    file->addAction(rename_document_action_);
    file->addAction(close_document_action_);

    delete_current_file_action_ = make_action(
        t("menu.file.delete", "Smazat"), "delete");
    delete_current_file_action_->setObjectName("deleteCurrentFileAction");
    connect(delete_current_file_action_, &QAction::triggered, this,
        [this] { delete_current_document_file(); });
    delete_current_file_action_->setEnabled(false);
    file->addAction(delete_current_file_action_);
    file->addSeparator();
    working_directory_action_ = make_action(
        t("menu.file.working_directory", "Nastavit pracovní adresář..."), "working-directory");
    working_directory_action_->setObjectName("workingDirectoryAction");
    working_directory_action_->setShortcut(QKeySequence(Qt::Key_F12));
    connect(working_directory_action_, &QAction::triggered, this,
        [this] { set_working_directory(); });
    file->addAction(working_directory_action_);
    file->addSeparator();
    auto* exit_action = make_action(
        t("menu.file.exit", "Ukončit"), "dialog-cancel");
    exit_action->setObjectName("exitApplicationAction");
    exit_action->setShortcut(QKeySequence(QStringLiteral("Alt+F4")));
    exit_action->setShortcutContext(Qt::ApplicationShortcut);
    connect(exit_action, &QAction::triggered, this, [this] { close(); });
    file->addAction(exit_action);

    auto* edit = menuBar()->addMenu(t("menu.edit", "Upravit"));
    regenerate_document_action_ = make_action(tr("Regenerovat"));
    regenerate_document_action_->setIcon(resource_icon("regenerate"));
    regenerate_document_action_->setObjectName("regenerateDocumentAction");
    regenerate_document_action_->setShortcut(QKeySequence(QStringLiteral("F5")));
    regenerate_document_action_->setToolTip(
        tr("Přepočítá aktivní dokument a jeho otevřené závislosti (F5)"));
    connect(regenerate_document_action_, &QAction::triggered, this,
        [this] { regenerate_active_document(); });
    edit->addAction(regenerate_document_action_);
    auto* repair_references=make_action(tr("Oprava referencí…"),"properties");
    repair_references->setObjectName("repairReferencesAction");
    connect(repair_references,&QAction::triggered,this,[this]{show_reference_repair();});
    edit->addAction(repair_references);
    refresh_file_manager_action_=make_action(tr("Aktualizovat"),"regenerate");
    refresh_file_manager_action_->setObjectName("refreshFileManagerAction");
    refresh_file_manager_action_->setShortcut(QKeySequence(QStringLiteral("F5")));
    refresh_file_manager_action_->setToolTip(tr("Znovu načte seznam souborů, metadata, náhledy a HTML přehled (F5)"));
    refresh_file_manager_action_->setVisible(false);
    connect(refresh_file_manager_action_,&QAction::triggered,this,[this] {
        if(auto* manager=dynamic_cast<FileManagerTab*>(active_file_manager_.data()))
            manager->refresh_contents();
    });
    edit->addSeparator();
    undo_action_ = make_action(tr("Zpět"), "undo");
    redo_action_ = make_action(tr("Znovu"), "redo");
    undo_action_->setObjectName("undoAction");
    redo_action_->setObjectName("redoAction");
    connect(undo_action_, &QAction::triggered, this, [this] { if(auto* f=dynamic_cast<FigureTab*>(active_preview_.data()))f->undo();else if(auto* d=dynamic_cast<DxfEditor*>(active_preview_.data()))d->undo();else undo(); });
    connect(redo_action_, &QAction::triggered, this, [this] { if(auto* f=dynamic_cast<FigureTab*>(active_preview_.data()))f->redo();else if(auto* d=dynamic_cast<DxfEditor*>(active_preview_.data()))d->redo();else redo(); });
    edit->addAction(undo_action_);
    edit->addAction(redo_action_);

    fit_view_action_ = make_action(tr("Obnovit pohled"), "view-fit");
    fit_view_action_->setObjectName("fitViewAction");
    auto* cursor_orbit_action=make_action(tr("Otáčet kolem kurzoru"),"view-orbit-cursor");
    cursor_orbit_action->setObjectName("cursorOrbitAction");
    cursor_orbit_action->setCheckable(true);
    cursor_orbit_action->setToolTip(tr("Otáčet kolem bodu na modelu pod kurzorem při stisku prostředního tlačítka"));
    connect(cursor_orbit_action,&QAction::toggled,this,[this](bool enabled){if(viewer_)viewer_->set_cursor_orbit_enabled(enabled);});
    connect(fit_view_action_, &QAction::triggered, this, [this] {
        if(auto* f=dynamic_cast<FigureTab*>(active_preview_.data())){f->fit();return;}
        if(auto* d=dynamic_cast<DxfEditor*>(active_preview_.data())){d->fit();return;}
        if(workspace_.open_drawing(workspace_.displayed_document_id())) drawing_workspace_->fit_sheet();
        else if (viewer_ != nullptr) viewer_->fit_all();
    });
    auto* normal_view_action = make_action(tr("Pohled kolmo"), "view-normal");
    normal_view_action->setObjectName("normalViewAction");
    normal_view_action->setToolTip(
        tr("Vyberte plochu ve 3D pohledu – natočí pohled kolmo k ní"));
    connect(normal_view_action, &QAction::triggered, this,
        [this] { show_orientation_dialog(); });
    selection_action_ = make_action(tr("Výběr"), "select");
    selection_action_->setObjectName("viewSelectionAction");
    selection_action_->setCheckable(true);
    selection_action_->setChecked(true);
    connect(selection_action_, &QAction::toggled, this, [this](bool enabled) {
        if (viewer_ == nullptr) return;
        if(active_sketch_id_.empty()) {
            if(viewer_->rigid_motion_active())return;
            viewer_->set_selection_suspended(!enabled);
            return;
        }
        if (enabled) refresh_scene();
        else viewer_->set_selection_contract({});
    });
    connect(selection_action_, &QAction::triggered, this, [this] {
        if(viewer_&&viewer_->rigid_motion_active()){QSignalBlocker block(selection_action_);selection_action_->setChecked(true);return;}
        if (active_sketch_id_.empty()) return;
        // "Výběr" is a command switch, not a persistent on/off visibility
        // toggle.  Clicking it always finishes the current Sketch tool and
        // restores ordinary click and rectangle selection.
        static_cast<void>(finish_current_sketch_tool());
        const QSignalBlocker blocker(selection_action_);
        selection_action_->setChecked(true);
        sync_sketch_tool_action_checks();
        preserve_view_on_refresh_ = true;
        refresh_scene();
    });

    display_mode_group_ = new QActionGroup(this);
    display_mode_group_->setExclusive(true);
    const auto display_action = [this, &make_action](
        const QString& text, zima::viewer::DisplayMode mode, const char* icon) {
        auto* action = make_action(text, icon);
        action->setCheckable(true);
        display_mode_group_->addAction(action);
        connect(action, &QAction::triggered, this, [this, mode] {
            if (viewer_ != nullptr) viewer_->set_display_mode(mode);
        });
        return action;
    };
    wire_action_ = display_action(tr("Drátový"), zima::viewer::DisplayMode::Wire, "display-wire");
    hidden_edges_action_ = display_action(
        tr("Skryté hrany"), zima::viewer::DisplayMode::HiddenEdges, "display-hidden");
    no_hidden_edges_action_ = display_action(
        tr("Bez skrytých hran"), zima::viewer::DisplayMode::NoHiddenEdges, "display-visible");
    shaded_edges_action_ = display_action(
        tr("Stínovaný s hranami"), zima::viewer::DisplayMode::ShadedWithEdges, "display-shaded-edges");
    shaded_action_ = display_action(
        tr("Stínovaný"), zima::viewer::DisplayMode::Shaded, "display-shaded");
    wire_action_->setObjectName("wireDisplayAction");
    hidden_edges_action_->setObjectName("hiddenEdgesDisplayAction");
    no_hidden_edges_action_->setObjectName("noHiddenEdgesDisplayAction");
    shaded_edges_action_->setObjectName("shadedEdgesDisplayAction");
    shaded_action_->setObjectName("shadedDisplayAction");
    shaded_edges_action_->setChecked(true);

    camera_projection_group_ = new QActionGroup(this);
    camera_projection_group_->setExclusive(true);
    const auto projection_action = [this, &make_action](const QString& text,
            const char* icon, const QString& tooltip,
            zima::viewer::ProjectionMode mode) {
        auto* action = make_action(text, icon);
        action->setCheckable(true);
        action->setToolTip(tooltip);
        camera_projection_group_->addAction(action);
        connect(action, &QAction::triggered, this, [this, mode] {
            if (viewer_ != nullptr) viewer_->set_projection_mode(mode);
        });
        return action;
    };
    orthographic_camera_action_ = projection_action(tr("Orto"),
        "view-orthographic",
        tr("Ortografický pohled – současné CAD zobrazení"),
        zima::viewer::ProjectionMode::Orthographic);
    perspective_camera_action_ = projection_action(tr("Perspektiva"),
        "view-perspective",
        tr("Perspektivní pohled s otáčením kolem modelu"),
        zima::viewer::ProjectionMode::Perspective);
    fly_camera_action_ = make_action(tr("Průlet"), "view-fly");
    fly_camera_action_->setCheckable(true);
    fly_camera_action_->setToolTip(tr(
        "Zapnout průlet nezávisle na Orto/Perspektivě: prostřední tlačítko "
        "rozhlížení, kolečko nebo W/S vpřed a vzad, A/D do stran, Q/E svisle"));
    connect(fly_camera_action_, &QAction::toggled, this, [this](bool enabled) {
        if (viewer_ != nullptr) viewer_->set_fly_navigation_enabled(enabled);
    });
    orthographic_camera_action_->setObjectName("orthographicCameraAction");
    perspective_camera_action_->setObjectName("perspectiveCameraAction");
    fly_camera_action_->setObjectName("flyCameraAction");
    orthographic_camera_action_->setChecked(true);

    const auto reference_action = [this, &make_action](
        const QString& text, const char* icon,
        zima::viewer::ReferenceVisibility reference) {
        auto* action = make_action(text, icon);
        action->setCheckable(true);
        action->setChecked(true);
        connect(action, &QAction::toggled, this, [this, reference](bool visible) {
            if (viewer_ != nullptr) {
                viewer_->set_reference_visibility(reference, visible);
                if(reference==zima::viewer::ReferenceVisibility::Surfaces && !visible) {
                    viewer_->clear_selection();tree_->clearSelection();
                }
            }
        });
        return action;
    };
    show_origins_action_ = reference_action(
        tr("Počátky"), "origin", zima::viewer::ReferenceVisibility::Origins);
    show_points_action_ = reference_action(
        tr("Body"), "point", zima::viewer::ReferenceVisibility::Points);
    show_axes_action_ = reference_action(
        tr("Osy"), "axis", zima::viewer::ReferenceVisibility::Axes);
    show_planes_action_ = reference_action(
        tr("Roviny"), "plane", zima::viewer::ReferenceVisibility::Planes);
    show_surfaces_action_ = reference_action(tr("Plochy"), "surface", zima::viewer::ReferenceVisibility::Surfaces);
    show_surfaces_action_->setObjectName("showSurfacesAction");
    show_sketches_action_ = reference_action(
        tr("Skici"), "sketch", zima::viewer::ReferenceVisibility::Sketches);
    show_dimensions_action_ = reference_action(tr("Kóty"), "sketch-dimensions", zima::viewer::ReferenceVisibility::Dimensions);
    show_symbols_action_=reference_action(tr("Symboly"),"symbol",zima::viewer::ReferenceVisibility::Symbols);
    show_symbols_action_->setObjectName("showSymbolsAction");
    show_dimensions_action_->setObjectName("showDimensionsAction");
    show_dimensions_action_->setToolTip(tr("Zobrazit nebo skrýt kóty v modelovém pohledu"));
    show_origins_action_->setObjectName("showOriginsAction");
    show_points_action_->setObjectName("showPointsAction");
    show_axes_action_->setObjectName("showAxesAction");
    show_planes_action_->setObjectName("showPlanesAction");
    show_sketches_action_->setObjectName("showSketchesAction");

    command_insert_menu_=menuBar()->addMenu(t("menu.insert", "Vložit"));
    command_insert_menu_->setObjectName("insertMenu");
    auto* view = menuBar()->addMenu(t("menu.view", "Zobrazení"));
    view->setObjectName("viewMenu");
    view->addAction(fit_view_action_);
    view->addAction(cursor_orbit_action);
    auto* clip=make_action(tr("Clipping plane"),"sections");
    clip->setObjectName("quickClipAction");
    view->addAction(clip);
    const auto can_clip=[this] {
        const auto& id=workspace_.displayed_document_id();
        return viewer_&&workspace_stack_->currentWidget()==viewer_&&viewer_->isVisible()
            &&!editor_busy()&&!viewer_->rigid_motion_active()
            &&!viewer_->mesh().triangles.empty()&&(workspace_.open_part(id)||workspace_.open_assembly(id));
    };
    connect(view,&QMenu::aboutToShow,this,[clip,can_clip]{clip->setEnabled(can_clip());});
    connect(clip,&QAction::triggered,this,[this,can_clip] {
        if(!can_clip())return;
        if(auto* running=QuickClipPreview::active(*viewer_))running->finish();
        else new QuickClipPreview(*viewer_);
    });
    auto* zebra=view->addAction(tr("Zebra stripes"));
    zebra->setCheckable(true);zebra->setObjectName("zebraAction");
    zebra->setStatusTip(tr("Inspect reflections on shaded faces. Rotate the model to check the transition."));
    connect(zebra,&QAction::toggled,this,[this](bool on){
        if(!viewer_)return;
        viewer_->setProperty("zebraStripes",on);
        viewer_->update();
    });
    auto* inspect=view->addAction(tr("Inspect continuity"));
    inspect->setObjectName("inspectSeamAction");
    connect(inspect,&QAction::triggered,this,[this]{
        if(!viewer_||properties_dialog_||!active_sketch_id_.empty())return;
        const auto id=workspace_.active_document_id();
        const auto* part=workspace_.open_part(id);
        const auto occurrence=resolve_active_occurrence(id);
        if(!part||!occurrence||!workspace::calculated_operation_input(part->session)){
            state_->setText(tr("Select a single edge shared by two faces of the active body."));return;
        }
        const auto previous=viewer_->confirmed_candidate();
        auto* dialog=new SeamInspectionDialog(this);
        properties_dialog_=dialog;properties_dialog_instance_path_=*occurrence;
        dialog->measure=[this,id](const auto& reference){
            const auto* active=workspace_.open_part(id);
            const auto* input=active?workspace::calculated_operation_input(active->session):nullptr;
            if(!input)throw std::invalid_argument("Select a single edge shared by two faces of the active body.");
            return kernel::inspect_seam(*input,reference);
        };
        dialog->changed=[this,path=*occurrence,dialog]{
            std::set<viewer::EdgeKey> keys;
            if(dialog->inspected())keys.insert({dialog->edge.owner_id,dialog->edge.semantic_key,path});
            viewer_->set_constraint_reference_highlights({},std::move(keys));
        };
        const auto allowed=[path=*occurrence,dialog](const viewer::ViewerCandidate& c){
            return dialog->active()&&c.kind==viewer::CandidateKind::Edge&&
                c.geometry==viewer::CandidateGeometry::Display&&c.instance_path==path&&
                !c.owner_id.empty()&&!c.semantic_key.empty();
        };
        viewer_->set_selection_contract({viewer::CandidateKind::Edge});viewer_->set_candidate_filter(allowed,false);
        feature_reference_pick_=[this,dialog,allowed,id](const auto& c){
            if(!allowed(c))return;
            const auto* active=workspace_.open_part(id);
            if(!active)return;
            const auto* owner=active->session.document().find_container(c.owner_id);
            const auto label=reference_display_label(kernel::EdgeReference{c.owner_id,c.semantic_key,c.instance_path},
                viewer_->mesh().original_references);
            dialog->select_edge({c.owner_id,c.semantic_key,{}},
                QString::fromStdString(owner?owner->name:c.owner_id)+" / "+label.value_or(tr("Hrana")));
        };
        feature_reference_end_=[dialog]{dialog->end_entry();};
        connect(dialog,&QDialog::finished,this,[this,dialog]{
            dialog->changed={};dialog->measure={};feature_reference_pick_={};feature_reference_end_={};
            properties_dialog_=nullptr;properties_dialog_instance_path_.clear();
            viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
            viewer_->set_constraint_reference_highlights({},{});viewer_->clear_selection();
        });
        dialog->show();if(previous&&allowed(*previous))feature_reference_pick_(*previous);
    });
    auto* dimension_frame=view->addAction(tr("Prostorový rám"));
    dimension_frame->setObjectName("showDimensionFrameAction");dimension_frame->setCheckable(true);
    connect(dimension_frame,&QAction::toggled,this,[this](bool shown){if(viewer_)viewer_->set_dimension_frame_visible(shown);});
    standard_views_menu_ = view->addMenu(
        t("toolbar.standard_views", "Základní pohledy"));
    standard_views_menu_->setObjectName("standardViewsMenu");
    const auto add_standard_view = [this](
        const QString& text, zima::viewer::StandardView standard_view,const char* id) {
        auto* action = standard_views_menu_->addAction(text);
        action->setObjectName(id);
        connect(action, &QAction::triggered, this, [this, standard_view] {
            if (viewer_ != nullptr) viewer_->set_standard_view(standard_view);
        });
    };
    add_standard_view(t("toolbar.view.default", "Výchozí – izometrický"), zima::viewer::StandardView::Isometric,"standardIsometricAction");
    add_standard_view(t("toolbar.view.front", "Front – XZ"), zima::viewer::StandardView::Front,"standardFrontAction");
    add_standard_view(t("toolbar.view.back", "Back – XZ opačně"), zima::viewer::StandardView::Back,"standardBackAction");
    add_standard_view(t("toolbar.view.left", "Left – YZ"), zima::viewer::StandardView::Left,"standardLeftAction");
    add_standard_view(t("toolbar.view.right", "Right – YZ opačně"), zima::viewer::StandardView::Right,"standardRightAction");
    add_standard_view(t("toolbar.view.top", "Top – XY"), zima::viewer::StandardView::Top,"standardTopAction");
    add_standard_view(t("toolbar.view.bottom", "Bottom – XY opačně"), zima::viewer::StandardView::Bottom,"standardBottomAction");
    view->addSeparator();
    view->addAction(selection_action_);
    view->addSeparator();
    for (auto* action : {orthographic_camera_action_,
                         perspective_camera_action_, fly_camera_action_}) {
        view->addAction(action);
    }
    view->addSeparator();
    for (auto* action : {wire_action_, hidden_edges_action_, no_hidden_edges_action_,
                         shaded_edges_action_, shaded_action_}) {
        view->addAction(action);
    }
    view->addSeparator();
    for (auto* action : {show_origins_action_, show_points_action_, show_axes_action_,
                         show_planes_action_, show_surfaces_action_, show_sketches_action_, show_dimensions_action_, show_symbols_action_}) {
        view->addAction(action);
    }
    view->addSeparator();
    custom_body_color_action_ = view->addAction(tr("Barvy a vzhled…"));
    custom_body_color_action_->setObjectName("customBodyColorAction");
    custom_body_color_action_->setIcon(resource_icon("appearance"));
    connect(custom_body_color_action_, &QAction::triggered, this,
        &AssemblyWorkspaceWindow::show_body_color_dialog);
    update_body_color_actions();

    auto* applications = menuBar()->addMenu(t("menu.applications", "Aplikace"));
    applications_menu_=applications;
    application_group_ = new QActionGroup(this);
    application_group_->setExclusive(true);
    const std::array<QString, 13> application_names{
        t("application.modeling", "Modelování"),
        t("application.assembly", "Sestava"),
        t("application.sheet_metal", "Plechy"),
        t("application.surface", "Plochy"),
        t("application.piping", "Potrubí"),
        t("application.drawing", "Výkres"),tr("FEM"),tr("Render"),tr("CAM"),tr("MECH"),tr("Mechanisms"),tr("CFD"),tr("Simulations")};
    const std::array<const char*, 13> application_icons{
        "part", "assembly", "bend", "surface", "sweep", "drawing", "fem", "template-image", "cam", "mech", "mech", "cfd", "simulations"};
    for (std::size_t index = 0; index < application_actions_.size(); ++index) {
        auto* action = new QAction(application_names[index],this);
        action->setIcon(resource_icon(QString::fromLatin1(application_icons[index])));
        if(static_cast<ApplicationMode>(index)==ApplicationMode::Piping)
            action->setVisible(false);
        action->setObjectName(
            QStringLiteral("applicationModeAction%1").arg(index));
        action->setCheckable(true);
        action->setData(static_cast<int>(index));
        application_group_->addAction(action);
        connect(action, &QAction::triggered, this, [this, index] {
            const auto mode=static_cast<ApplicationMode>(index);
            if(const auto* owner=workspace_.open_assembly(workspace_.active_document_id());
               owner&&!properties_dialog_&&active_sketch_id_.empty()){
                const auto& document=owner->session.document();
                if(mode==ApplicationMode::Mechanisms&&selected_mechanism_id().empty()&&!document.mechanisms.empty()){
                    activate_mechanism(document.mechanisms.front().id);
                    return;
                }
                if(mode==ApplicationMode::Fem&&!active_assembly_fem_study()&&!document.fem_studies.empty()){
                    activate_assembly_fem(document.fem_studies.front().id);
                    return;
                }
                if(mode==ApplicationMode::Render&&active_render_id().empty()&&!document.renders.empty()){
                    activate_assembly_render(document.renders.front().id);
                    return;
                }
            }
            set_active_application(mode);
        });
        application_actions_[index] = action;
    }
    for(const auto mode:{ApplicationMode::Modeling,ApplicationMode::Surface,
            ApplicationMode::SheetMetal,ApplicationMode::Mech,ApplicationMode::Assembly,
            ApplicationMode::Mechanisms,
            ApplicationMode::Drawing,ApplicationMode::Simulations,ApplicationMode::Render,ApplicationMode::Cam})
        applications->addAction(application_actions_[static_cast<std::size_t>(mode)]);
    application_actions_[0]->setChecked(true);

    applications->addSeparator();
    auto* explosion=new QAction(resource_icon("exploded-view"),tr("Create exploded view"),this);
    explosion->setObjectName("createExplosionAction");
    connect(explosion,&QAction::triggered,this,[this]{show_explosion();});
    auto* loads=new QAction(resource_icon("cfd"),tr("Combined pressure loads"),this);
    loads->setObjectName("combinedPressureAction");
    connect(loads,&QAction::triggered,this,[this] {
        if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
        auto* dialog=simulation_analysis(this,workspace_);
        properties_dialog_=dialog;update_application_actions();
        connect(dialog,&QDialog::finished,this,[this,dialog] {
            if(properties_dialog_==dialog)properties_dialog_=nullptr;
            update_application_actions();
        });
        dialog->show();
    });
    // Keep old editors reachable for saved studies and regression fixtures.
    auto* flow = new QAction(resource_icon("cfd"),tr("CFD – Venturi tube…"),this);
    flow->setObjectName("venturiFlowAction");
    connect(flow, &QAction::triggered, this, [this] {
        if (properties_dialog_ || tree_edit_dialog_ || section_dialog_ || !active_sketch_id_.empty()) return;
        auto* dialog = create_venturi_dialog(this, application_settings_.translations,
            application_settings_.resolved_paths.value("SketchEquations"));
        properties_dialog_ = dialog;
        connect(dialog, &QDialog::finished, this, [this,dialog] {
            if (properties_dialog_ == dialog) properties_dialog_ = nullptr;
        });
        dialog->show();
    });

    auto* airfoil = applications->addAction(resource_icon("cfd"),tr("Create 2D study…"));
    airfoil->setObjectName("airfoilFlowAction");
    connect(airfoil,&QAction::triggered,this,[this]{open_airfoil_study(false);});
    const auto add_cfd_dialog=[&](const QString& name,const char* id,auto create) {
        auto* action=new QAction(resource_icon("cfd"),name,this);
        if(std::string_view(id)=="externalFlowAction")applications->addAction(action);
        action->setObjectName(id);
        connect(action,&QAction::triggered,this,[this,create] {
            if(properties_dialog_||tree_edit_dialog_||section_dialog_||!active_sketch_id_.empty())return;
            const auto* item=tree_->currentItem();
            auto* dialog=create(item);
            if(!dialog)return;
            properties_dialog_=dialog;
            if(auto* source=dynamic_cast<AirSourcePlacement*>(dialog);source&&source->has_frame()) {
                // A pressure plot replaces the viewer packet. Always resolve
                // placement against the published CAD geometry, even on edit.
                if(viewer_->property("tunnelDisplayMode").isValid()) {
                    dialog->setProperty("restoreAir",true);
                    const auto camera=viewer_->camera_state();
                    preserve_view_on_refresh_=true;refresh_scene();viewer_->set_camera_state(camera);
                }
                kernel::ViewerReferenceGeometry geometry;
                const auto& id=workspace_.active_document_id();
                if(auto* part=workspace_.open_part(id)) {
                    const auto& doc=part->session.document();
                    source->model_origins=active_part_origins(doc);
                    const auto& boundaries=part->session.calculated_boundaries();
                    if(!boundaries.empty())geometry=boundaries.back().mesh.original_references;
                    append_reference_geometry(geometry,doc.origin_viewer_mesh().original_references);
                    append_reference_geometry(geometry,doc.body_origin_reference_geometry());
                    append_reference_geometry(geometry,doc.history_origin_reference_geometry_before({}));
                    append_reference_geometry(geometry,doc.construction_viewer_mesh().original_references);
                    append_reference_geometry(geometry,doc.sketch_placement_reference_geometry());
                } else if(auto* assembly=workspace_.open_assembly(id)) {
                    const auto& doc=assembly->session.document();
                    source->model_origins=doc.origin_viewer_mesh();
                    geometry=viewer_->triangle_scalar_field().empty()?viewer_->mesh().original_references:
                        doc.build_scene().original_references;
                    append_reference_geometry(geometry,doc.origin_viewer_mesh().original_references);
                    append_reference_geometry(geometry,doc.construction_viewer_mesh().original_references);
                }
                set_primitive_reference_geometry(std::move(geometry));
                primitive_reference_dialog_=source;
                primitive_parameter_owner_id_="cfd:air-source";
                source->set_reference_request_callback([this,source](std::size_t row){
                    source->end_body();start_primitive_reference_selection(row);
                });
                // Prepare the same read-only container picker used by FEM, lazily.
                // Occurrence paths disambiguate two instances of one Part.
                source->body_input=[this,source,picker=std::function<void()>{}]() mutable {
                    if(source->body_active()) {
                        set_local_origin_selection_mode(false);
                        if(pending_primitive_reference_index_)static_cast<void>(finish_active_reference_selection());
                    }
                    if(!picker)picker=bind_assembly_fem_source_picker(source->available_bodies(),
                        [source]{return source->body_active();},[]{return false;},
                        [source](const auto& key){return source->choose_body(key);},
                        []{return std::vector<assembly::FemSourceSelection>{};},[source]{source->end_body();});
                    picker();
                    viewer_->set_document_origin_context(source->model_origins);
                    source->redraw_source();
                };
                source->edit_inlet=[this,source] {
                    source->end_body();static_cast<void>(finish_active_reference_selection());
                    auto sketch=source->inlet_draft();
                    if(!sketch)return;
                    const auto pose=viewer_->camera_state();
                    const auto anchor=viewer_->camera_viewport_anchor();
                    const auto projection=viewer_->projection_mode();
                    const auto sketches=viewer_->reference_visible(viewer::ReferenceVisibility::Sketches);
                    sweep_profile_sketch_draft_=std::move(*sketch);
                    sketch_edit_initial_=*sweep_profile_sketch_draft_;
                    section_sketch_undo_.clear();section_sketch_redo_.clear();
                    active_sketch_id_=sweep_profile_sketch_draft_->id;
                    selected_sketch_id_=active_sketch_id_;
                    const QPointer<AirSourcePlacement> guard(source);
                    embedded_sketch_finished_=[this,guard,pose,anchor,projection,sketches,before=sketch_edit_initial_->serialized()](auto s) {
                        if(!guard)return;
                        properties_dialog_=guard;primitive_reference_dialog_=guard;
                        guard->show();guard->raise();
                        preserve_view_on_refresh_=true;refresh_scene();
                        viewer_->set_reference_visibility(viewer::ReferenceVisibility::Sketches,sketches);
                        viewer_->set_projection_mode(projection);
                        viewer_->set_camera_state(pose);viewer_->set_camera_viewport_anchor(anchor);
                        if(s.serialized()!=before)guard->set_inlet_sketch(std::move(s));
                        else guard->redraw_source();
                    };
                    properties_dialog_=nullptr;primitive_reference_dialog_=nullptr;source->hide();
                    viewer_->set_transient_context_mesh({});viewer_->set_transient_edges({});
                    viewer_->clear_selection();clear_selected_sketch_geometry();
                    preserve_view_on_refresh_=true;refresh_scene();
                    // Fit this private Sketch without replacing the model navigation frame.
                    const auto& s=*sweep_profile_sketch_draft_;
                    const auto path=assembly::InstancePath::decode(workspace_.active_occurrence_path());
                    const auto& id=workspace_.displayed_document_id();
                    const auto direction=[&](kernel::Vec3 p) {
                        return path.occurrence_ids.empty()?p:workspace_.occurrence_direction_to_scene(id,path,p);
                    };
                    const auto normal=direction(s.normal()),vertical=direction(s.y_axis());
                    const double side=!s.plane_auto&&s.plane==sketcher::SketchPlane::XZ?-1.:1.;
                    const kernel::Vec3 look{-side*normal.x,-side*normal.y,-side*normal.z};
                    const kernel::Vec3 up{side*vertical.x,side*vertical.y,side*vertical.z};
                    // Set the frame synchronously. An animation can continue
                    // after Cancel and overwrite the restored model camera.
                    viewer_->set_reference_visibility(viewer::ReferenceVisibility::Sketches,true);
                    viewer_->set_camera_frame({},look,up,viewer::ProjectionMode::Orthographic,
                                              2.*pose[4],viewer_->camera_field_of_view());
                    std::vector<kernel::Vec3> points;
                    for(const auto& v:s.points) {
                        const auto p=s.world_point(v.x,v.y);
                        points.push_back(path.occurrence_ids.empty()?p:workspace_.occurrence_point_to_scene(id,path,p));
                    }
                    viewer_->fit_points(points,true);
                };
                source->set_reference_highlights_changed_callback([this,source] {
                    viewer_->set_constraint_reference_highlights({},highlighted_reference_edge_keys(*source));
                });
                bind_local_origin_selection(dialog);
                source->bind_frame(primitive_reference_index(),[this](int n){primitive_translation_dof_=n;});
                connect(dialog,&QDialog::finished,this,[this,source] {
                    if(primitive_reference_dialog_!=source)return;
                    if(source->body_active()) {
                        feature_reference_pick_={};feature_reference_end_={};
                        viewer_->set_original_container_selection(false);
                    }
                    source->body_input={};
                    std::vector<QTreeWidgetItem*> temporary;
                    for(QTreeWidgetItemIterator it(tree_);*it;++it)
                        if((*it)->data(0,Qt::UserRole+3)=="assembly-fem-source-body")temporary.push_back(*it);
                    for(auto* row:temporary)delete row;
                    set_local_origin_selection_mode(false);
                    pending_primitive_reference_index_.reset();primitive_reference_auto_advance_=false;
                    primitive_parameter_owner_id_.clear();
                    primitive_reference_dialog_=nullptr;set_primitive_reference_geometry({});
                    viewer_->set_constraint_reference_highlights({},{});
                    viewer_->set_candidate_filter({});viewer_->set_selection_contract({});
                    tree_->setProperty("commandSelectionActive",false);
                });
            }
            connect(dialog,&QDialog::finished,this,[this,dialog](int code) {
                if(properties_dialog_==dialog)properties_dialog_=nullptr;
                if(code!=QDialog::Accepted||!viewer_||dialog->objectName()!="windTunnelDialog")return;
                if(active_application_!=ApplicationMode::Cfd)set_active_application(ApplicationMode::Cfd);
                if(active_application_!=ApplicationMode::Cfd)return;
                if(!dialog->property("externalAir").toBool()&&!tunnel_result_requested(dialog)&&viewer_->property("tunnelDisplayMode").isValid())refresh_scene();
                display_tunnel_result(dialog,*viewer_);
            });
            // Publish with the input revision before committing study metadata.
            bind_cfd_study(dialog);
            dialog->show();
        });
    };
    add_cfd_dialog(tr("Pipe network (1D)"),"pipeNetworkAction",[this](const QTreeWidgetItem*)->QDialog* {
        if(!workspace_.open_assembly(workspace_.active_document_id()))return nullptr;
        return make_pipe_study(this,workspace_);
    });
    add_cfd_dialog(tr("Create 3D study…"),"externalFlowAction",[this](const QTreeWidgetItem* item)->QDialog* {
        std::string frame;
        if(!editing_cfd_study_.empty()) {
            const auto* rows=study_rows(workspace_,workspace_.active_document_id());
            if(!rows)return nullptr;
            const auto found=std::ranges::find(*rows,editing_cfd_study_,&Study::id);
            if(found==rows->end()||!found->settings.contains("tunnelFrame"))return nullptr;
            frame=found->settings.at("tunnelFrame");
            try{
                (void)nlohmann::json::parse(frame).get<document::Placement>();
                if(found->settings.contains("tunnelRectangle"))
                    (void)sketcher::Sketch::from_serialized(found->settings.at("tunnelRectangle"));
            }
            catch(const std::exception&){state_->setText(tr("Repair the air source placement."));return nullptr;}
        }
        return create_wind_tunnel_dialog(this,*viewer_,workspace_,item?item->data(0,Qt::UserRole).toString():QString{},
            item?item->data(0,Qt::UserRole+1).toString():QString{},application_settings_.translations,true,frame);
    });
    // These shared actions also serve Tree context commands. Detach them
    // from Applications in Part mode without disabling the Tree commands.
    const auto commands=applications->actions();
    file_tool_actions_=commands.mid(commands.indexOf(application_actions_[static_cast<std::size_t>(ApplicationMode::Simulations)]));
    add_cfd_dialog(tr("Pipe network (1D)"),"pipeNetworkAction",[this](const QTreeWidgetItem*)->QDialog* {
        if(!workspace_.open_assembly(workspace_.active_document_id()))return nullptr;
        return make_pipe_study(this,workspace_);
    });
    add_cfd_dialog(tr("Create 3D study…"),"finiteWingAction",[this](const QTreeWidgetItem* item) {
        return create_finite_wing_dialog(this,workspace_,item?item->data(0,Qt::UserRole).toString():QString{},
            application_settings_.translations);
    });
    add_cfd_dialog(tr("Wind tunnel…"),"windTunnelAction",[this](const QTreeWidgetItem* item) {
        return create_wind_tunnel_dialog(this,*viewer_,workspace_,item?item->data(0,Qt::UserRole).toString():QString{},
            item?item->data(0,Qt::UserRole+1).toString():QString{},application_settings_.translations);
    });

    auto* tools = menuBar()->addMenu(t("menu.tools", "Nástroje"));
    material_action_ = tools->addAction(t("menu.tools.material", "Materiál..."));
    material_action_->setObjectName("materialAction");
    material_action_->setIcon(resource_icon("material"));
    connect(material_action_, &QAction::triggered, this, &AssemblyWorkspaceWindow::edit_material);
    auto* material_manager=tools->addAction(resource_icon("material"),tr("Material manager"));material_manager->setObjectName("materialManagerAction");
    connect(material_manager,&QAction::triggered,this,[this]{manage_materials();});
    parameters_action_ = tools->addAction(
        t("menu.tools.parameters", "Parametry..."));
    parameters_action_->setObjectName("documentParametersAction");
    parameters_action_->setIcon(resource_icon("parameters"));
    connect(parameters_action_, &QAction::triggered,
        this, &AssemblyWorkspaceWindow::edit_document_parameters);
    family_table_action_ = tools->addAction(t("menu.tools.family_table", "Family Table..."));
    family_table_action_->setObjectName("familyTableAction");
    family_table_action_->setIcon(resource_icon("family-table"));
    connect(family_table_action_, &QAction::triggered, this, &AssemblyWorkspaceWindow::edit_family_table);
    relations_action_ = tools->addAction(t("menu.tools.relations", "Relace..."));
    relations_action_->setObjectName("relationsAction");
    relations_action_->setIcon(resource_icon("relations"));
    connect(relations_action_, &QAction::triggered, this, &AssemblyWorkspaceWindow::edit_relations);
    connect(relations_action_,&QAction::changed,repair_references,[this,repair_references] {
        repair_references->setEnabled(relations_action_->isEnabled());
    });
    repair_references->setEnabled(relations_action_->isEnabled());
    tools->addSeparator();
    file_settings_action_ = tools->addAction(
        t("menu.tools.file_settings", "Nastavení souboru..."));
    file_settings_action_->setObjectName("fileSettingsAction");
    file_settings_action_->setIcon(resource_icon("settings"));
    connect(file_settings_action_, &QAction::triggered, this, &AssemblyWorkspaceWindow::edit_file_settings);
    settings_action_ = make_action(
        t("menu.tools.global_settings", "Globální nastavení..."), "settings");
    settings_action_->setObjectName("globalSettingsAction");
    connect(settings_action_, &QAction::triggered,
        this, [this] { show_global_settings(); });
    tools->addAction(settings_action_);
    auto* controller_settings=make_action(t("controller.title","3D controllers"),"controller-3d");
    controller_settings->setObjectName("controllerSettingsAction");
    controller_settings->setToolTip(t("controller.tooltip","Configure 3D controller motion and buttons"));
    tools->addAction(controller_settings);
    connect(controller_settings,&QAction::triggered,this,[this]{show_controller_settings();});
    auto* setup_action=make_action(tr("System Setup"),"settings");
    setup_action->setObjectName("systemSetupAction");
    tools->addAction(setup_action);
    connect(setup_action,&QAction::triggered,this,[this]{show_global_settings(true);});
    fem_mesh_menu_=new QMenu(tr("Mesh"),this);
    fem_mesh_menu_->setIcon(resource_icon("display-wire"));
    fem_mesh_menu_->setObjectName("femMeshMenu");
    fem_mesh_menu_->menuAction()->setVisible(false);
    auto* mesh_settings=fem_mesh_menu_->addAction(tr("Mesh settings"),this,[this]{show_fem_mesh_settings();});
    mesh_settings->setObjectName("femMeshSettingsAction");
    mesh_settings->setIcon(resource_icon("parameters"));
#ifdef ZIMA_ENABLE_FEM_MESHER
    auto* generate_mesh=fem_mesh_menu_->addAction(tr("Generate mesh"),this,[this]{generate_fem_mesh();});
    generate_mesh->setObjectName("femGenerateMeshAction");
    generate_mesh->setIcon(resource_icon("display-wire"));
    auto* show_mesh=fem_mesh_menu_->addAction(tr("Show mesh"));
    show_mesh->setObjectName("femShowMeshAction");
    show_mesh->setIcon(resource_icon("display-wire"));
    show_mesh->setCheckable(true);
    connect(show_mesh,&QAction::triggered,this,[this](bool show) {
        show_generated_fem_mesh_=show;
        show_fem_deformation_=false;
        preserve_view_on_refresh_=true;
        refresh_scene();
        rebuild_application_toolbar();
    });
    fem_solution_menu_=new QMenu(tr("Calculation"),this);
    fem_solution_menu_->setIcon(resource_icon("parameters"));
    fem_solution_menu_->setObjectName("femCalculationMenu");
    fem_solution_menu_->menuAction()->setVisible(false);
    fem_solution_menu_->addAction(resource_icon("parameters"),tr("Linear statics"),this,[this]{solve_fem_statics();})
        ->setObjectName("femLinearStaticsAction");
    auto* show_deformation=fem_solution_menu_->addAction(tr("Show deformation"));
    show_deformation->setObjectName("femShowDeformationAction");
    show_deformation->setIcon(resource_icon("display-shaded"));
    show_deformation->setCheckable(true);
    connect(show_deformation,&QAction::triggered,this,[this](bool show) {
        show_fem_deformation_=show;
        preserve_view_on_refresh_=true;
        refresh_scene();
        rebuild_application_toolbar();
    });
    fem_solution_menu_->addAction(resource_icon("cfd"),tr("CFD → FEM"),this,[this]{open_airfoil_study(true);})
        ->setObjectName("femAirfoilAction");
    fem_solution_menu_->addAction(resource_icon("delete"),tr("Remove CFD pressure"),this,[this]{clear_fem_airfoil();})
        ->setObjectName("femClearAirfoilAction");
    fem_results_menu_=new QMenu(tr("Results"),this);
    fem_results_menu_->setIcon(resource_icon("display-shaded"));
    fem_results_menu_->setObjectName("femResultsMenu");
    auto* results_group=new QActionGroup(this);results_group->setExclusive(true);
    auto* displacement=fem_results_menu_->addAction(tr("Displacement [mm]"),this,[this]{select_fem_result(FemResultQuantity::Displacement);});
    displacement->setObjectName("femDisplacementResultAction");
    displacement->setIcon(resource_icon("fem-force"));
    auto* stress=fem_results_menu_->addAction(tr("Von Mises stress [MPa]"),this,[this]{select_fem_result(FemResultQuantity::VonMises);});
    stress->setObjectName("femStressResultAction");
    stress->setIcon(resource_icon("display-shaded"));
    auto* temperature=fem_results_menu_->addAction(tr("Temperature [°C]"),this,[this]{select_fem_result(FemResultQuantity::Temperature);});
    temperature->setObjectName("femTemperatureResultAction");
    temperature->setIcon(resource_icon("fem-heat"));
    for(auto* action:{displacement,stress,temperature}){action->setCheckable(true);results_group->addAction(action);}
    fem_results_menu_->addSeparator();
    auto* original=fem_results_menu_->addAction(tr("Transparent original"));
    original->setObjectName("femOriginalAction");original->setCheckable(true);
    original->setIcon(resource_icon("display-hidden"));
    connect(original,&QAction::triggered,this,[this](bool show){fem_show_original_=show;select_fem_result(fem_result_quantity_);});
    auto* extrema=fem_results_menu_->addAction(tr("Show minimum / maximum"));
    extrema->setObjectName("femExtremaAction");extrema->setCheckable(true);
    extrema->setIcon(resource_icon("measure"));
    connect(extrema,&QAction::triggered,this,[this](bool show){fem_show_extrema_=show;select_fem_result(fem_result_quantity_);});
    auto* probe=fem_results_menu_->addAction(tr("Probe results"));
    probe->setObjectName("femProbeAction");probe->setCheckable(true);
    probe->setIcon(resource_icon("point"));
    connect(probe,&QAction::triggered,this,[this](bool show){fem_probe_enabled_=show;select_fem_result(fem_result_quantity_);});
    fem_results_menu_->addAction(resource_icon("media-play"),tr("Deformation player"),this,[this]{show_fem_deformation_settings();})
        ->setObjectName("femDeformationSettingsAction");
#endif
    auto* window_menu = menuBar()->addMenu(t("menu.window", "Okno"));
    window_menu->setObjectName("windowMenu");
    connect(window_menu, &QMenu::aboutToShow, this, [this, window_menu] {
        window_menu->clear();
        if(tabs_&&tabs_->currentIndex()>=0) {
            const auto id=tabs_->tabData(tabs_->currentIndex()).toString();
            if(workspace_.find(id.toStdString())) {
                auto* detach=window_menu->addAction(tr("Show in other window"));
                detach->setObjectName("showInOtherWindowAction");
                detach->setEnabled(!editor_busy());
                connect(detach,&QAction::triggered,this,[this,id]{detach_document(id,{});});
                window_menu->addSeparator();
            }
        }
        if (tabs_ == nullptr || tabs_->count() == 0) {
            auto* empty = window_menu->addAction(application_settings_.text(
                "status.no_open_documents", tr("Není otevřen žádný dokument")));
            empty->setEnabled(false);
            return;
        }
        for (int index = 0; index < tabs_->count(); ++index) {
            const auto id=tabs_->tabData(index).toString().toStdString();
            // Utility tabs have no native document or save state.
            const bool dirty=workspace_.find(id)&&workspace::document_needs_save(workspace_,id);
            auto label=tabs_->tabText(index);
            if(label.isEmpty()&&file_manager_tabs_.contains(tabs_->tabData(index).toString()))label=tabs_->tabToolTip(index);
            auto* action = window_menu->addAction(tabs_->tabIcon(index),label+(dirty?QStringLiteral(" *"):QString{}));
            action->setCheckable(true);
            action->setChecked(index == tabs_->currentIndex());
            connect(action, &QAction::triggered, this, [this, index] {
                if (tabs_ != nullptr && index >= 0 && index < tabs_->count()) {
                    tabs_->setCurrentIndex(index);
                }
            });
        }
    });
    auto* help = menuBar()->addMenu(t("menu.help", "Nápověda"));
    auto* guides_action = help->addAction(t("menu.help.guides", "Guides"));
    guides_action->setObjectName("documentationAction");
    connect(guides_action, &QAction::triggered, this, [this] {
        const auto url = documentation::guide_url(application_settings_);
        if (url.isEmpty()) {
            state_->setText(application_settings_.text("help.unavailable", "Documentation is not available at the configured location."));
            return;
        }
        open_browser(url);
    });
    auto* about_action = help->addAction(
        t("menu.help.about", "O aplikaci ZIMA-CAD"));
    about_action->setObjectName("aboutAction");
    connect(about_action, &QAction::triggered, this, [this] { show_about(); });

    thread_action_ = make_action(tr("Otvor"), "hole");
    thread_action_->setObjectName("threadAction");
    holes_action_ = make_action(tr("Otvory"), "holes");
    holes_action_->setObjectName("holesAction");
    holes_action_->setToolTip(tr("Vrtané kanálky podle úseček skici; společný průměr, délka podle úsečky."));
    connect(holes_action_, &QAction::triggered, this, [this] {
        const auto* part = workspace_.open_part(workspace_.active_document_id());
        if (!part) return;
        std::string source;
        if (const auto* item = tree_->currentItem()) {
            const auto id = item->data(0, Qt::UserRole).toString().toStdString();
            for (const auto& sketch : part->session.document().sketches)
                if (sketch.id == id || sketch.owner_container_id == id) {
                    const auto* owner = part->session.document().find_container(sketch.owner_container_id);
                    if (owner && owner->feature_kind == zima::document::FeatureKind::Sketch) source = sketch.id;
                }
        }
        show_sketch_properties(source, true);
    });
    shaft_thread_action_=make_action(tr("Závit"),"thread");
    shaft_thread_action_->setObjectName("shaftThreadAction");
    connect(shaft_thread_action_,&QAction::triggered,this,[this] { show_shaft_thread_properties(); });
    drill_point_action_ = make_action(tr("Špička"), "drill-point");
    drill_point_action_->setObjectName("drillPointAction");
    construction_point_action_ = make_action(tr("Bod"), "point");
    curve_3d_action_ = make_action(tr("3D křivka"), "sketch-3d");
    mirror_action_=make_action(tr("Zrcadlo"),"mirror");mirror_action_->setObjectName("mirrorAction");
    mirror_action_->setToolTip(tr("Zrcadlený odkaz na vybranou komponentu nebo těleso."));
    connect(mirror_action_,&QAction::triggered,this,[this]{show_derived_copy_properties();});
    pattern_action_=make_action(tr("Pole"),"pattern");pattern_action_->setObjectName("patternAction");
    pattern_action_->setToolTip(tr("Lineární nebo kruhové kopie vybraného tělesa či komponenty."));
    connect(pattern_action_,&QAction::triggered,this,[this]{show_derived_copy_properties({},true);});
    body_copy_action_=make_action(tr("Body copy"),"file-copy");
    body_copy_action_->setObjectName("bodyCopyAction");
    connect(body_copy_action_,&QAction::triggered,this,[this]{show_body_scale_properties({},true);});
    body_scale_action_=make_action(tr("Body scale"),"scale");body_scale_action_->setObjectName("bodyScaleAction");
    connect(body_scale_action_,&QAction::triggered,this,[this]{show_body_scale_properties();});
    sweep_3d_action_ = make_action(tr("3D tažení"), "sweep");
    sweep_3d_action_->setToolTip(tr("3D tažení / přechod mezi profily podél prostorové dráhy."));
    sweep2d_action_ = make_action(tr("2D tažení"), "sweep2d");
    sweep2d_action_->setObjectName("sweep2dAction");
    sweep2d_action_->setToolTip(tr("2D tažení / přechod mezi profily po rovinné dráze."));
    connect(sweep2d_action_, &QAction::triggered, this, [this] { show_sweep2d_properties(); });
    helical_curve_action_ = make_action(tr("H křivka"), "helical-curve");
    helical_curve_action_->setObjectName("helicalCurveAction");
    helical_curve_action_->setToolTip(tr("Vytvoří samostatnou šroubovicovou dráhu."));
    connect(helical_curve_action_, &QAction::triggered, this, [this] {
        show_sweep_properties(zima::document::FeatureKind::HelicalSweep, {}, false, true);
    });
    helical_sweep_action_ = make_action(t("command.helix_sweep", "H-tažení"), "helical-sweep");
    helical_sweep_action_->setObjectName("helicalSweepAction");
    helical_sweep_action_->setToolTip(tr("Šroubovicové tažení profilu."));
    connect(helical_sweep_action_, &QAction::triggered, this, [this] { show_helical_sweep_properties(); });
    loft_action_=make_action(tr("Přechod"),"loft");loft_action_->setObjectName("loftAction");
    loft_action_->setToolTip(tr("Přechod mezi 2D skicami profilů, volitelně řízený dalšími 2D skicami."));
    connect(loft_action_,&QAction::triggered,this,[this]{show_loft_properties();});

    construction_axis_action_ = make_action(tr("Osa"), "axis");
    construction_plane_action_ = make_action(tr("Rovina"), "plane");
    construction_point_action_->setObjectName("constructionPointAction");
    curve_3d_action_->setObjectName("curve3DAction");
    sweep_3d_action_->setObjectName("sweep3DAction");
    construction_axis_action_->setObjectName("constructionAxisAction");
    construction_plane_action_->setObjectName("constructionPlaneAction");
    extrusion_action_ = make_action(tr("Tažení"), "protrusion");
    extrusion_action_->setObjectName("extrusionAction");
    auto* feature_prototype=make_action(tr("Prvek"),"feature");
    feature_prototype->setObjectName("featurePrototypeAction");
    connect(feature_prototype,&QAction::triggered,this,[this]{
        if(properties_dialog_||!active_sketch_id_.empty())return;
        show_primitive_properties(zima::document::FeatureKind::Feature);
    });
    const std::array feature_labels{tr("Bod"),tr("Osa"),tr("Rovina"),tr("Skica"),tr("Tažení"),tr("Rotace")};
    const std::array feature_icons{"point","axis","plane","sketch","protrusion","revolve"};
    for(std::size_t i=0;i<feature_labels.size();++i) {
        auto* shortcut=make_action(feature_labels[i],feature_icons[i]);
        shortcut->setObjectName(QStringLiteral("featureShortcut%1Action").arg(i));
        connect(shortcut,&QAction::triggered,this,[this,i] {
            if(properties_dialog_||!active_sketch_id_.empty())return;
            show_primitive_properties(zima::document::FeatureKind::Feature,{},false,
                static_cast<zima::document::FeatureType>(std::min<std::size_t>(i,4)),i==5);
        });
        connect(feature_prototype,&QAction::changed,shortcut,[this,feature_prototype,shortcut,i] {
            shortcut->setEnabled(feature_prototype->isEnabled()&&
                (i<4||workspace_.open_part(workspace_.active_document_id())));
        });
    }

    revolution_action_ = make_action(tr("Rotace"), "revolve");
    revolution_action_->setObjectName("revolutionAction");
    fillet_action_ = make_action(tr("Zaoblení"), "fillet");
    fillet_action_->setObjectName("filletAction");
    chamfer_action_ = make_action(tr("Sražení"), "chamfer");
    chamfer_action_->setObjectName("chamferAction");
    shell_action_ = make_action(tr("Shell"), "shell");
    shell_action_->setObjectName("shellAction");
    infill_action_=make_action(tr("Internal infill"),"infill");
    infill_action_->setObjectName("infillAction");
    sketch_action_ = make_action(tr("Skica"), "sketch");
    sketch_action_->setObjectName("sketchAction");
    sketch_normal_view_action_ = make_action(tr("Pohled kolmo"), "view-normal");
    sketch_normal_view_action_->setObjectName("sketchNormalViewAction");
    sketch_normal_view_action_->setEnabled(false);
    sketch_flip_view_action_ = make_action(
        tr("Převrátit"), "sketch-view-flip");
    sketch_flip_view_action_->setObjectName("sketchFlipViewAction");
    sketch_flip_view_action_->setEnabled(false);
    sketch_rotate_view_action_ = make_action(
        tr("Otočit"), "sketch-view-rotate");
    sketch_rotate_view_action_->setObjectName("sketchRotateViewAction");
    sketch_rotate_view_action_->setEnabled(false);
    sketch_external_reference_action_ = make_action(
        tr("Reference"), "sketch-reference");
    sketch_external_reference_action_->setObjectName(
        "sketchExternalReferenceAction");
    sketch_external_reference_action_->setCheckable(true);
    sketch_external_reference_action_->setEnabled(false);
    sketch_external_profile_action_ = make_action(
        tr("Reference → obrys"), "sketch-reference-outline");
    sketch_external_profile_action_->setObjectName(
        "sketchExternalProfileAction");
    sketch_external_profile_action_->setCheckable(true);
    sketch_external_profile_action_->setEnabled(false);
    sketch_intersection_reference_action_=make_action(tr("Intersection"),"sketch-intersection");
    sketch_intersection_reference_action_->setObjectName("sketchIntersectionReferenceAction");
    sketch_intersection_reference_action_->setCheckable(true);
    sketch_intersection_reference_action_->setEnabled(false);
    sketch_intersection_profile_action_=make_action(tr("Intersection → contour"),"sketch-intersection-outline");
    sketch_intersection_profile_action_->setObjectName("sketchIntersectionProfileAction");
    sketch_intersection_profile_action_->setCheckable(true);
    sketch_intersection_profile_action_->setEnabled(false);
    sketch_intersection_reference_action_->setToolTip(tr("Create an associative intersection curve or point from a face or curve and the Sketch plane."));
    sketch_intersection_profile_action_->setToolTip(tr("Create linked native Sketch geometry from the selected intersection curve or point."));
    // Sketch geometry uses a white point mark in the View; keep the brown
    // construction/Tree point icon unchanged outside Sketcher.
    sketch_point_action_ = make_action(tr("Bod"), "sketch-point");
    sketch_point_action_->setObjectName("sketchPointAction");
    sketch_point_action_->setEnabled(false);
    sketch_construction_action_ = make_action(
        sketch_geometry_role_label(SketchGeometryRole::Centerline), "sketch-construction");
    sketch_construction_action_->setObjectName("sketchConstructionAction");
    sketch_construction_action_->setEnabled(false);
    sketch_segment_action_ = make_action(tr("Úsečka"), "sketch-segment");
    sketch_segment_action_->setObjectName("sketchSegmentAction");
    sketch_common_tangent_action_ = make_action(
        tr("Společná tečna"), "sketch-common-tangent");
    sketch_common_tangent_action_->setObjectName(
        "sketchCommonTangentAction");
    sketch_polyline_action_ = make_action(tr("Lomená čára"), "sketch-polyline");
    sketch_polyline_action_->setObjectName("sketchPolylineAction");
    sketch_polyline_action_->setEnabled(false);
    sketch_rectangle_action_ = make_action(tr("Obdélník"), "sketch-rectangle");
    sketch_rectangle_action_->setObjectName("sketchRectangleAction");
    sketch_slot_action_ = make_action(tr("Drážka"), "sketch-slot");
    sketch_slot_action_->setObjectName("sketchSlotAction");
    connect(sketch_slot_action_, &QAction::triggered, this, [this] { start_sketch_slot(); });
    // One continuous Python-parity command: after the centre is placed RMB
    // cycles 4 -> 6 -> 8 sides while the live preview stays under the cursor.
    sketch_polygon_action_ = make_action(tr("Mnohoúhelník"), "sketch-hexagon");
    sketch_polygon_action_->setIcon(resource_icon("sketch-hexagon"));
    sketch_polygon_action_->setObjectName("sketchPolygonAction");
    sketch_polygon_action_->setEnabled(false);
    connect(sketch_polygon_action_, &QAction::triggered, this,
        [this] { start_sketch_polygon(4); });
    sketch_trim_action_ = make_action(tr("Ořezat"), "sketch-trim");
    sketch_trim_action_->setObjectName("sketchTrimAction");
    sketch_trim_action_->setCheckable(true);
    sketch_trim_action_->setEnabled(false);
    sketch_corner_fillet_action_ = make_action(tr("Zaoblit roh"), "sketch-fillet");
    sketch_corner_fillet_action_->setObjectName("sketchCornerFilletAction");
    sketch_corner_fillet_action_->setEnabled(false);
    sketch_corner_fillet_action_->setVisible(false);
    sketch_curve_fillet_action_ = make_action(tr("Zaoblení"), "sketch-curve-fillet");
    sketch_curve_fillet_action_->setObjectName("sketchCurveFilletAction");
    sketch_curve_fillet_action_->setEnabled(false);
    sketch_offset_action_ = make_action(tr("Offset"), "sketch-offset");
    sketch_offset_action_->setObjectName("sketchOffsetAction");
    connect(sketch_offset_action_, &QAction::triggered, this, [this]{show_sketch_offset_properties();});
    sketch_mirror_action_ = make_action(tr("Zrcadlit"), "sketch-mirror");
    sketch_mirror_action_->setObjectName("sketchMirrorAction");
    sketch_mirror_action_->setEnabled(false);
    sketch_circle_action_ = make_action(tr("Kružnice"), "sketch-circle");
    sketch_circle_action_->setObjectName("sketchCircleAction");
    sketch_arc_action_ = make_action(tr("Oblouk"), "sketch-arc");
    sketch_arc_action_->setObjectName("sketchArcAction");
    sketch_three_point_arc_action_ = make_action(tr("Oblouk třemi body"), "sketch-arc");
    sketch_three_point_arc_action_->setObjectName("sketchThreePointArcAction");
    sketch_ellipse_action_ = make_action(tr("Elipsa"), "sketch-ellipse");
    sketch_ellipse_action_->setObjectName("sketchEllipseAction");
    sketch_elliptical_arc_action_ = make_action(
        tr("Eliptický oblouk"), "sketch-elliptical-arc");
    sketch_elliptical_arc_action_->setObjectName("sketchEllipticalArcAction");
    sketch_equation_action_=make_action(tr("Curve by equation"),"sketch-spline");
    sketch_equation_action_->setObjectName("sketchEquationAction");
    connect(sketch_equation_action_,&QAction::triggered,this,[this]{show_sketch_equation();});
    sketch_bspline_action_ = make_action(
        tr("B-spline – řídicí body"), "sketch-spline");
    sketch_bspline_action_->setObjectName("sketchBSplineAction");
    sketch_interpolating_spline_action_ = make_action(
        tr("Interpolační spline"), "sketch-spline");
    sketch_interpolating_spline_action_->setObjectName(
        "sketchInterpolatingSplineAction");
    for (auto* action : {sketch_point_action_, sketch_construction_action_,
                         sketch_segment_action_, sketch_polyline_action_,
                         sketch_rectangle_action_, sketch_slot_action_, sketch_polygon_action_,
                         sketch_circle_action_, sketch_arc_action_, sketch_three_point_arc_action_,
                         sketch_ellipse_action_, sketch_elliptical_arc_action_,
                         sketch_bspline_action_,
                         sketch_interpolating_spline_action_}) {
        action->setCheckable(true);
    }
    symbol_action_=make_action(tr("Symbol"),"symbol");
    symbol_action_->setObjectName("insertSymbolAction");
    connect(symbol_action_,&QAction::triggered,this,[this]{start_symbol();});
    sketch_text_action_ = make_action(tr("Text"), "sketch-text");
    sketch_text_action_->setObjectName("sketchTextAction");
    sketch_text_action_->setEnabled(false);
    sketch_horizontal_action_ = make_action(tr("Vodorovnost"));
    sketch_horizontal_action_->setObjectName("sketchHorizontalAction");
    sketch_vertical_action_ = make_action(tr("Svislost"));
    sketch_vertical_action_->setObjectName("sketchVerticalAction");
    sketch_coincident_action_ = make_action(tr("Totožnost"));
    sketch_coincident_action_->setObjectName("sketchCoincidentAction");
    sketch_midpoint_action_ = make_action(tr("Střed"));
    sketch_midpoint_action_->setObjectName("sketchMidpointAction");
    sketch_symmetric_action_ = make_action(tr("Symetrie"));
    sketch_symmetric_action_->setObjectName("sketchSymmetricAction");
    sketch_concentric_action_ = make_action(tr("Soustřednost"));
    sketch_concentric_action_->setObjectName("sketchConcentricAction");
    sketch_tangent_action_ = make_action(tr("Tečnost"));
    sketch_tangent_action_->setObjectName("sketchTangentAction");
    sketch_parallel_action_ = make_action(tr("Rovnoběžnost"));
    sketch_parallel_action_->setObjectName("sketchParallelAction");
    sketch_perpendicular_action_ = make_action(tr("Kolmost"));
    sketch_perpendicular_action_->setObjectName("sketchPerpendicularAction");
    sketch_equal_length_action_ = make_action(tr("Stejnost"));
    sketch_equal_length_action_->setObjectName("sketchEqualAction");
    const auto set_constraint_menu_icon = [](QAction* action,
            zima::sketcher::ConstraintKind kind) {
        action->setIcon(sketch_constraint_tree_icon(kind));
        action->setIconVisibleInMenu(true);
    };
    set_constraint_menu_icon(sketch_horizontal_action_,
        zima::sketcher::ConstraintKind::Horizontal);
    set_constraint_menu_icon(sketch_vertical_action_,
        zima::sketcher::ConstraintKind::Vertical);
    set_constraint_menu_icon(sketch_parallel_action_,
        zima::sketcher::ConstraintKind::Parallel);
    set_constraint_menu_icon(sketch_equal_length_action_,
        zima::sketcher::ConstraintKind::EqualLength);
    set_constraint_menu_icon(sketch_perpendicular_action_,
        zima::sketcher::ConstraintKind::Perpendicular);
    set_constraint_menu_icon(sketch_coincident_action_,
        zima::sketcher::ConstraintKind::Coincident);
    set_constraint_menu_icon(sketch_midpoint_action_,
        zima::sketcher::ConstraintKind::Midpoint);
    set_constraint_menu_icon(sketch_symmetric_action_,
        zima::sketcher::ConstraintKind::Symmetric);
    set_constraint_menu_icon(sketch_tangent_action_,
        zima::sketcher::ConstraintKind::Tangent);
    set_constraint_menu_icon(sketch_concentric_action_,
        zima::sketcher::ConstraintKind::Concentric);
    sketch_fix_point_action_ = make_action(tr("Fixovat bod"));
    sketch_fix_point_action_->setToolTip(tr(
        "Uzamkne bod na jeho současných souřadnicích X a Y."));
    sketch_fix_point_action_->setObjectName("sketchFixPointAction");
    sketch_constraints_action_ = make_action(tr("Vazby"), "sketch-constraints");
    connect(sketch_constraints_action_,&QAction::triggered,this,&AssemblyWorkspaceWindow::show_sketch_constraints);
    sketch_constraints_action_->setObjectName("sketchConstraintsAction");
    sketch_constraints_action_->setCheckable(true);
    sketch_constraints_action_->setEnabled(false);
    sketch_dimension_action_ = make_action(tr("Kóta"), "sketch-dimensions");
    sketch_dimension_action_->setObjectName("sketchDimensionAction");
    sketch_dimension_action_->setCheckable(true);
    sketch_universal_dimension_action_ =
        make_action(tr("Univerzální kóta"), "sketch-dimensions");
    sketch_universal_dimension_action_->setObjectName(
        "sketchUniversalDimensionAction");
    sketch_universal_dimension_action_->setCheckable(true);
    sketch_dimension_x_action_ = make_action(tr("Vodorovná kóta úsečky…"));
    sketch_dimension_x_action_->setObjectName("sketchDimensionXAction");
    sketch_dimension_y_action_ = make_action(tr("Svislá kóta úsečky…"));
    sketch_dimension_y_action_->setObjectName("sketchDimensionYAction");
    sketch_point_line_dimension_action_ =
        make_action(tr("Vzdálenost bodu od přímky…"));
    sketch_point_line_dimension_action_->setObjectName(
        "sketchPointLineDimensionAction");
    sketch_symmetric_dimension_action_ =
        make_action(tr("Symetrická kóta od osy…"));
    sketch_symmetric_dimension_action_->setObjectName(
        "sketchSymmetricDimensionAction");
    sketch_three_point_angle_dimension_action_ =
        make_action(tr("Tříbodová úhlová kóta…"));
    sketch_three_point_angle_dimension_action_->setObjectName(
        "sketchThreePointAngleDimensionAction");
    sketch_angle_dimension_action_ = make_action(tr("Úhel mezi přímkami…"));
    sketch_angle_dimension_action_->setObjectName("sketchAngleDimensionAction");
    sketch_parallel_distance_dimension_action_ =
        make_action(tr("Vzdálenost rovnoběžek…"));
    sketch_parallel_distance_dimension_action_->setObjectName(
        "sketchParallelDistanceDimensionAction");
    sketch_radius_dimension_action_ = make_action(tr("Kóta poloměru…"));
    sketch_radius_dimension_action_->setObjectName("sketchRadiusDimensionAction");
    sketch_diameter_dimension_action_ = make_action(tr("Kóta průměru…"));
    sketch_diameter_dimension_action_->setObjectName("sketchDiameterDimensionAction");
    sketch_ellipse_major_dimension_action_ = make_action(tr("Kóta hlavní poloosy elipsy…"));
    sketch_ellipse_major_dimension_action_->setObjectName(
        "sketchEllipseMajorDimensionAction");
    sketch_ellipse_minor_dimension_action_ = make_action(tr("Kóta vedlejší poloosy elipsy…"));
    sketch_ellipse_minor_dimension_action_->setObjectName(
        "sketchEllipseMinorDimensionAction");
    sketch_ellipse_rotation_dimension_action_ = make_action(tr("Kóta natočení elipsy…"));
    sketch_ellipse_rotation_dimension_action_->setObjectName(
        "sketchEllipseRotationDimensionAction");
    sketch_dimensions_menu_ = new QMenu(tr("Kóty"), this);
    sketch_dimensions_menu_->setObjectName("sketchDimensionsMenu");
    // Until the automatic workflow is complete there must be exactly one
    // visible dimension-entry state machine. The older individual commands
    // remain implementation details for existing documents/properties, but
    // are deliberately not exposed alongside Universal Dimension.
    sketch_dimensions_menu_->addAction(sketch_universal_dimension_action_);
    sketch_dimensions_action_ = sketch_dimensions_menu_->menuAction();
    sketch_dimensions_action_->setText(tr("Kóty"));
    sketch_dimensions_action_->setIcon(resource_icon("sketch-dimensions"));
    sketch_dimensions_action_->setObjectName("sketchDimensionsAction");
    sketch_dimensions_action_->setEnabled(false);
    finish_sketch_action_ = make_action(tr("OK"), "active-check");
    finish_sketch_action_->setToolTip(tr("Dokončit skicu"));
    finish_sketch_action_->setObjectName("finishSketchAction");
    finish_sketch_action_->setEnabled(false);
    cancel_sketch_action_=make_action(tr("Zrušit"),"dialog-cancel");
    cancel_sketch_action_->setObjectName("cancelSketchAction");
    cancel_sketch_action_->setEnabled(false);
    regenerate_part_action_ = make_action(tr("Regenerovat"));
    regenerate_part_action_->setIcon(resource_icon("regenerate"));
    regenerate_part_action_->setObjectName("regeneratePartAction");

    connect(thread_action_, &QAction::triggered, this, [this] {
        show_primitive_properties(zima::document::FeatureKind::Thread); });
    connect(drill_point_action_, &QAction::triggered, this, [this] {
        show_primitive_properties(zima::document::FeatureKind::DrillPoint); });
    connect(construction_point_action_, &QAction::triggered, this, [this] {
        show_construction_properties(zima::document::ConstructionKind::Point); });
    connect(curve_3d_action_, &QAction::triggered, this, [this] {
        show_construction_properties(zima::document::ConstructionKind::Curve3D); });
    connect(sweep_3d_action_, &QAction::triggered, this, [this] {
        show_sweep3d_properties(); });
    connect(construction_axis_action_, &QAction::triggered, this, [this] {
        show_construction_properties(zima::document::ConstructionKind::Axis); });
    connect(construction_plane_action_, &QAction::triggered, this, [this] {
        show_construction_properties(zima::document::ConstructionKind::Plane); });
    connect(extrusion_action_, &QAction::triggered, this, [this] {
        show_primitive_properties(document::FeatureKind::Feature,{},false,document::FeatureType::Modeling); });
    connect(revolution_action_, &QAction::triggered, this, [this] {
        show_primitive_properties(document::FeatureKind::Feature,{},false,document::FeatureType::Modeling,true); });
    connect(fillet_action_, &QAction::triggered, this, [this] {
        start_edge_treatment(zima::document::FeatureKind::Fillet); });
    connect(chamfer_action_, &QAction::triggered, this, [this] {
        start_edge_treatment(zima::document::FeatureKind::Chamfer); });
    connect(shell_action_, &QAction::triggered, this, [this] { start_shell(); });
    connect(infill_action_,&QAction::triggered,this,[this]{show_primitive_properties(document::FeatureKind::Infill);});
    connect(sketch_action_, &QAction::triggered, this, [this] { show_sketch_properties(); });
    connect(sketch_normal_view_action_, &QAction::triggered, this,
        [this] { align_active_sketch_view(); });
    connect(sketch_flip_view_action_, &QAction::triggered, this,
        [this] { flip_active_sketch_view(); });
    connect(sketch_rotate_view_action_, &QAction::triggered, this,
        [this] { rotate_active_sketch_view(); });
    connect(sketch_external_reference_action_, &QAction::toggled, this,
        [this](bool enabled) {
            if (enabled) {sketch_external_profile_active_ = false;sketch_external_intersection_active_=false;}
            set_sketch_external_reference_mode(enabled);
        });
    connect(sketch_external_profile_action_, &QAction::toggled, this,
        [this](bool enabled) {
            sketch_external_profile_active_ = enabled;
            if(enabled)sketch_external_intersection_active_=false;
            set_sketch_external_reference_mode(enabled);
        });
    connect(sketch_intersection_reference_action_,&QAction::toggled,this,[this](bool enabled) {
        if(enabled){sketch_external_intersection_active_=true;sketch_external_profile_active_=false;}
        set_sketch_external_reference_mode(enabled);
    });
    connect(sketch_intersection_profile_action_,&QAction::toggled,this,[this](bool enabled) {
        if(enabled){sketch_external_intersection_active_=true;sketch_external_profile_active_=true;}
        set_sketch_external_reference_mode(enabled);
    });
    connect(sketch_point_action_, &QAction::triggered, this,
        [this] { start_sketch_point(); });
    connect(sketch_construction_action_, &QAction::triggered, this,
        [this] { start_sketch_segment(true); });
    connect(sketch_segment_action_, &QAction::triggered, this, [this] { start_sketch_segment(); });
    connect(sketch_common_tangent_action_, &QAction::triggered, this,
        [this] { start_sketch_common_tangent(); });
    connect(sketch_polyline_action_, &QAction::triggered, this,
        [this] { start_sketch_polyline(); });
    connect(sketch_rectangle_action_, &QAction::triggered, this, [this] { start_sketch_rectangle(); });
    connect(sketch_trim_action_, &QAction::triggered, this,
        [this] { start_sketch_trim(); });
    connect(sketch_corner_fillet_action_, &QAction::triggered, this,
        [this] { start_sketch_corner_fillet(); });
    connect(sketch_curve_fillet_action_, &QAction::triggered, this,
        [this] { start_sketch_corner_fillet(true); });
    connect(sketch_trim_action_, &QAction::changed,
        sketch_corner_fillet_action_, [this] {
            sketch_corner_fillet_action_->setEnabled(
                sketch_trim_action_->isEnabled());
            sketch_curve_fillet_action_->setEnabled(sketch_trim_action_->isEnabled());
        });
    connect(sketch_mirror_action_, &QAction::triggered, this,
        [this] { start_sketch_mirror(); });
    connect(sketch_circle_action_, &QAction::triggered, this, [this] { start_sketch_circle(); });
    connect(sketch_arc_action_, &QAction::triggered, this, [this] { start_sketch_arc(); });
    connect(sketch_three_point_arc_action_, &QAction::triggered, this, [this] { start_sketch_arc(true); });
    connect(sketch_ellipse_action_, &QAction::triggered, this, [this] { start_sketch_ellipse(); });
    connect(sketch_elliptical_arc_action_, &QAction::triggered, this,
        [this] { start_sketch_elliptical_arc(); });
    connect(sketch_bspline_action_, &QAction::triggered, this,
        [this] { start_sketch_bspline(false); });
    connect(sketch_interpolating_spline_action_, &QAction::triggered, this,
        [this] { start_sketch_bspline(true); });
    for (auto* action : {sketch_point_action_, sketch_construction_action_,
                         sketch_segment_action_, sketch_polyline_action_,
                         sketch_rectangle_action_, sketch_slot_action_, sketch_polygon_action_,
                         sketch_circle_action_, sketch_arc_action_, sketch_three_point_arc_action_,
                         sketch_ellipse_action_, sketch_elliptical_arc_action_,
                         sketch_bspline_action_,
                         sketch_interpolating_spline_action_}) {
        // The command starters first cancel the previous Sketch tool.  Sync
        // after that transition so the one command which actually remained
        // active owns the toolbar's green checked state.
        connect(action, &QAction::triggered, this,
            [this] { sync_sketch_tool_action_checks(); });
    }
    connect(sketch_text_action_, &QAction::triggered, this,
        [this] { show_sketch_text_properties(active_sketch_id_); });
    connect(sketch_horizontal_action_, &QAction::triggered, this, [this] {
        if (!selected_sketch_segment_id_.empty()) {
            constrain_selected_segment(zima::sketcher::ConstraintKind::Horizontal);
            if (sketch_constraints_dialog_) start_sketch_coincident(zima::sketcher::ConstraintKind::Horizontal);
        } else start_sketch_coincident(zima::sketcher::ConstraintKind::Horizontal);
    });
    connect(sketch_vertical_action_, &QAction::triggered, this, [this] {
        if (!selected_sketch_segment_id_.empty()) {
            constrain_selected_segment(zima::sketcher::ConstraintKind::Vertical);
            if (sketch_constraints_dialog_) start_sketch_coincident(zima::sketcher::ConstraintKind::Vertical);
        } else start_sketch_coincident(zima::sketcher::ConstraintKind::Vertical);
    });
    connect(sketch_coincident_action_, &QAction::triggered, this, [this] { start_sketch_coincident(); });
    connect(sketch_midpoint_action_, &QAction::triggered, this,
        [this] { start_sketch_midpoint(); });
    connect(sketch_symmetric_action_, &QAction::triggered, this,
        [this] { start_sketch_symmetric(); });
    connect(sketch_concentric_action_, &QAction::triggered, this,
        [this] { start_sketch_concentric(); });
    connect(sketch_tangent_action_, &QAction::triggered, this,
        [this] { start_sketch_tangent(); });
    connect(sketch_parallel_action_, &QAction::triggered, this, [this] {
        start_sketch_segment_pair(zima::sketcher::ConstraintKind::Parallel); });
    connect(sketch_perpendicular_action_, &QAction::triggered, this, [this] {
        start_sketch_segment_pair(zima::sketcher::ConstraintKind::Perpendicular); });
    connect(sketch_equal_length_action_, &QAction::triggered, this, [this] {
        start_sketch_segment_pair(zima::sketcher::ConstraintKind::EqualLength); });
    connect(sketch_fix_point_action_, &QAction::triggered, this,
        [this] { toggle_selected_sketch_point_fixed(); });
    connect(sketch_dimension_action_, &QAction::triggered, this,
        [this] {
            // Kóta is one contextual command. It decides from candidates
            // selected after activation, never from stale geometry latches.
            start_sketch_point_dimension(zima::sketcher::DimensionKind::Distance);
        });
    connect(sketch_universal_dimension_action_, &QAction::triggered, this,
        [this] { start_sketch_universal_dimension(); });
    connect(sketch_dimension_x_action_, &QAction::triggered, this, [this] {
        if (selected_sketch_segment_id_.empty()) {
            start_sketch_point_dimension(zima::sketcher::DimensionKind::DistanceX);
        } else show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::DistanceX); });
    connect(sketch_dimension_y_action_, &QAction::triggered, this, [this] {
        if (selected_sketch_segment_id_.empty()) {
            start_sketch_point_dimension(zima::sketcher::DimensionKind::DistanceY);
        } else show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::DistanceY); });
    connect(sketch_point_line_dimension_action_, &QAction::triggered, this,
        [this] {
            start_sketch_point_dimension(
                zima::sketcher::DimensionKind::DistancePointLine);
        });
    connect(sketch_symmetric_dimension_action_, &QAction::triggered, this,
        [this] {
            start_sketch_point_dimension(
                zima::sketcher::DimensionKind::DistanceSymmetric);
        });
    connect(sketch_three_point_angle_dimension_action_, &QAction::triggered, this,
        [this] {
            start_sketch_point_dimension(
                zima::sketcher::DimensionKind::AngleThreePoint);
        });
    connect(sketch_angle_dimension_action_, &QAction::triggered, this, [this] {
        start_sketch_line_pair_dimension(
            zima::sketcher::DimensionKind::AngleBetween); });
    connect(sketch_parallel_distance_dimension_action_, &QAction::triggered,
        this, [this] {
            start_sketch_line_pair_dimension(
                zima::sketcher::DimensionKind::DistanceLine);
        });
    connect(sketch_angle_dimension_action_, &QAction::changed,
        sketch_parallel_distance_dimension_action_,
        [this] {
            sketch_parallel_distance_dimension_action_->setEnabled(
                sketch_angle_dimension_action_->isEnabled());
        });
    sketch_parallel_distance_dimension_action_->setEnabled(
        sketch_angle_dimension_action_->isEnabled());
    connect(sketch_radius_dimension_action_, &QAction::triggered, this,
        [this] { show_sketch_dimension_properties(active_sketch_id_); });
    connect(sketch_diameter_dimension_action_, &QAction::triggered, this, [this] {
        show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::Diameter); });
    connect(sketch_ellipse_major_dimension_action_, &QAction::triggered, this, [this] {
        show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::EllipseMajorRadius); });
    connect(sketch_ellipse_minor_dimension_action_, &QAction::triggered, this, [this] {
        show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::EllipseMinorRadius); });
    connect(sketch_ellipse_rotation_dimension_action_, &QAction::triggered, this, [this] {
        show_sketch_dimension_properties(active_sketch_id_, {},
            zima::sketcher::DimensionKind::EllipseRotation); });
    connect(finish_sketch_action_, &QAction::triggered, this,
        [this] { finish_active_sketch(); });
    connect(cancel_sketch_action_,&QAction::triggered,this,[this]{cancel_active_sketch();});
    connect(regenerate_part_action_, &QAction::triggered, this,
        [this] { regenerate_active_part(); });

    insert_menu_ = new QMenu(tr("Vložit otevřený dokument"), this);
    insert_menu_->setObjectName("insertComponentMenu");
    insert_action_ = make_action(tr("Vložit komponentu"));
    insert_action_->setIcon(resource_icon("insert-component"));
    insert_action_->setObjectName("insertComponentAction");
    connect(insert_action_, &QAction::triggered, this,
        [this] { insert_component_from_file(); });
    connect(insert_menu_, &QMenu::aboutToShow, this,
        [this] { rebuild_insert_menu(); });
    regenerate_action_ = make_action(tr("Regenerovat"));
    regenerate_action_->setIcon(resource_icon("regenerate"));
    regenerate_action_->setObjectName("regenerateAssemblyAction");
    connect(regenerate_action_, &QAction::triggered, this, [this] { regenerate_assembly(); });

    main_toolbar_ = new QToolBar(tr("Dokument"), this);
    main_toolbar_->setObjectName("mainToolbar");
    main_toolbar_->setMovable(false);
    main_toolbar_->setIconSize(QSize(24, 24));
    main_toolbar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    // The document strip is the first interaction surface below the menu.
    // Give every enabled command the same immediate green offer/press
    // feedback as the View and application toolbars instead of leaving the
    // icon buttons visually inert.
    main_toolbar_->setStyleSheet(command_button_style() + toolbar_separator_style());
    // Reuse the File menu actions directly so the document strip always has
    // the complete command set with identical enablement, shortcuts and
    // behavior. Sharing the menu separator also keeps its administrative
    // commands visually distinct without creating toolbar-only actions.
    for (auto* action : file->actions()) {
        main_toolbar_->addAction(action);
        if (!action->isSeparator())
            if (auto* button=qobject_cast<QToolButton*>(
                    main_toolbar_->widgetForAction(action)))
                button->setStyleSheet(command_button_style());
    }
    main_toolbar_->addSeparator();
    main_toolbar_->addAction(undo_action_);
    main_toolbar_->addAction(redo_action_);
    main_toolbar_->addSeparator();
    main_toolbar_->addAction(settings_action_);
    main_toolbar_->addAction(controller_settings);
    auto* browser_action=make_action(tr("New web tab"),"web");
    browser_action->setObjectName("newBrowserTabAction");
    main_toolbar_->addAction(browser_action);tools->addAction(browser_action);
    connect(browser_action,&QAction::triggered,this,[this]{open_browser();});
    auto* file_manager_action=make_action(tr("Nový tab Správce souborů"),"file-manager");
    file_manager_action->setObjectName("newFileManagerTabAction");
    main_toolbar_->addAction(file_manager_action);tools->addAction(file_manager_action);
    connect(file_manager_action,&QAction::triggered,this,[this]{open_file_manager();});
    auto* assistant=make_action(tr("AI assistant"),"ai");
    assistant->setObjectName("showAiAssistantAction");
    main_toolbar_->addAction(assistant);tools->addAction(assistant);
    connect(assistant,&QAction::triggered,this,[this]{
        console_dock_->show();
        console_dock_->raise();
        console_->open_ai();
    });
    auto* toolbar_spacer = new QWidget(main_toolbar_);
    toolbar_spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    main_toolbar_->addWidget(toolbar_spacer);
    install_trail(this, main_toolbar_,
        [this]{ return QString::fromStdString(document::path_to_utf8(working_directory_)); },
        [this]{ return viewer_; });
    main_toolbar_->addWidget(new ApplicationWordmarkLabel(main_toolbar_));
    for(auto* action:main_toolbar_->actions())
        if(auto* button=qobject_cast<QToolButton*>(
                main_toolbar_->widgetForAction(action)))
            new IconOnlyCommandButtonPaint(button);
    addToolBar(Qt::TopToolBarArea, main_toolbar_);

    view_toolbar_ = new QToolBar(tr("Pohled"), this);
    view_toolbar_->setObjectName("viewToolbar");
    view_toolbar_->setMovable(false);
    view_toolbar_->setIconSize(QSize(16, 16));
    view_toolbar_->setStyleSheet(toolbar_separator_style() + command_button_style());
    view_toolbar_->addAction(regenerate_document_action_);
    view_toolbar_->addAction(refresh_file_manager_action_);
    view_toolbar_->addAction(custom_body_color_action_);
    measure_action_=view_toolbar_->addAction(resource_icon("measure"),tr("Měření…"));
    measure_action_->setObjectName("measureAction");
    connect(measure_action_,&QAction::triggered,this,[this]{show_measurement();});
    auto* tolerance=view_toolbar_->addAction(resource_icon("tolerance-analysis"),tr("Tolerance analysis"));
    tolerance->setObjectName("toleranceAnalysisAction");
    connect(tolerance,&QAction::triggered,this,[this]{show_tolerance();});
    connect(measure_action_,&QAction::changed,this,[this,tolerance]{
        tolerance->setEnabled(measure_action_->isEnabled());
        tolerance->setVisible(measure_action_->isVisible());
    });
    mass_properties_action_=view_toolbar_->addAction(resource_icon("body-properties"),tr("Měření tělesa"));
    mass_properties_action_->setObjectName("massPropertiesAction");
    connect(mass_properties_action_,&QAction::triggered,this,[this]{show_mass_properties();});
    section_action_=new QAction(resource_icon("sections"),tr("Create section"),this);
    section_action_->setObjectName("createSectionAction");
    connect(section_action_,&QAction::triggered,this,[this]{show_section_properties();});
    view_toolbar_->addSeparator();
    view_toolbar_->addAction(fit_view_action_);
    view_toolbar_->addAction(cursor_orbit_action);
    view_toolbar_->addAction(normal_view_action);
    standard_view_combo_ = new QComboBox(view_toolbar_);
    standard_view_combo_->setObjectName("standardViewCombo");
    const std::array<std::pair<QString, zima::viewer::StandardView>, 8> standard_views_data{{
        {tr("Základní pohledy"), zima::viewer::StandardView::Isometric},
        {tr("Výchozí – izometrický"), zima::viewer::StandardView::Isometric},
        {tr("Front – XZ"), zima::viewer::StandardView::Front},
        {tr("Back – XZ opačně"), zima::viewer::StandardView::Back},
        {tr("Left – YZ"), zima::viewer::StandardView::Left},
        {tr("Right – YZ opačně"), zima::viewer::StandardView::Right},
        {tr("Top – XY"), zima::viewer::StandardView::Top},
        {tr("Bottom – XY opačně"), zima::viewer::StandardView::Bottom},
    }};
    for (const auto& [text, mode] : standard_views_data) {
        standard_view_combo_->addItem(resource_icon("plane"), text, static_cast<int>(mode));
    }
    connect(standard_view_combo_, &QComboBox::currentIndexChanged, this,
        [this](int index) {
            if (index <= 0 || viewer_ == nullptr) return;
            if(index<8)viewer_->set_standard_view(static_cast<zima::viewer::StandardView>(
                standard_view_combo_->itemData(index).toInt()));
            else viewer_->animate_camera_state(workspace::named_view(workspace_,workspace_.active_document_id(),
                standard_view_combo_->itemData(index).toString().toStdString()).camera);
            standard_view_combo_->setCurrentIndex(0);
        });
    view_toolbar_->addWidget(standard_view_combo_);
    view_toolbar_->addAction(selection_action_);
    if (auto* selection_button = qobject_cast<QToolButton*>(
            view_toolbar_->widgetForAction(selection_action_))) {
        selection_button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    selection_filter_combo_ = new QComboBox(view_toolbar_);
    selection_filter_combo_->setObjectName("selectionFilterCombo");
    selection_filter_combo_->setToolTip(tr("Filtr prvků vybíraných ve 3D pohledu"));
    const std::array<std::pair<QString, const char*>, 7> selection_filters{{
        {tr("Vše"), "select"}, {tr("Plochy"), "surface"},
        {tr("Body"), "point"}, {tr("Osy"), "axis"},
        {tr("Roviny"), "plane"}, {tr("Hrany/křivky"), "sketch-3d"},
        {tr("Počátky"), "origin"},
    }};
    for (const auto& [text, icon] : selection_filters) {
        selection_filter_combo_->addItem(resource_icon(QString::fromLatin1(icon)), text);
    }
    connect(selection_filter_combo_, &QComboBox::currentIndexChanged, this,
        [this] {
            if (viewer_ == nullptr) return;
            const auto previous_filter = viewer_->selection_filter();
            const bool part = workspace_.open_part(workspace_.active_document_id()) != nullptr;
            const bool ordinary = active_sketch_id_.empty() && !properties_dialog_ &&
                !measurement_dialog_ && !mass_properties_dialog_ && !orientation_dialog_ &&
                !section_dialog_ && !normal_view_selection_active_ &&
                !tree_->property("commandSelectionActive").toBool() &&
                (part || workspace_.open_assembly(workspace_.active_document_id())) &&
                viewer_->selection_contract() == ordinary_selection_kinds(previous_filter, part);
            const auto revision = viewer_->base_mesh_revision();
            const bool previous_preserve_view=preserve_view_on_refresh_;
            // Changing a selection filter may clear an incompatible confirmed
            // candidate. Its empty-selection callback can synchronously rebuild
            // the scene; that rebuild must never fit or recenter the camera.
            preserve_view_on_refresh_=true;
            viewer_->set_selection_filter(static_cast<zima::viewer::SelectionFilter>(
                selection_filter_combo_->currentIndex()));
            if(!active_sketch_id_.empty()&&!sketch_external_reference_active_&&
                    !pending_construction_reference_index_&&!pending_primitive_reference_index_) {
                preserve_view_on_refresh_=previous_preserve_view;
                return;
            }
            // Clearing a feature-dimension inspection can already rebuild the
            // scene in the empty-selection callback. Do not publish it twice.
            if (viewer_->base_mesh_revision() != revision) return;
            if (pending_primitive_reference_index_ || pending_construction_reference_index_ ||
                    pending_component_placement_index_) {
                // Reference entry already owns the exact input scene and its
                // eligibility predicate. A category filter changes neither.
                // Rebuilding here also invalidates the command's retained
                // scene and makes Cancel rebuild that unchanged input again.
                preserve_view_on_refresh_=previous_preserve_view;
                return;
            }
            if (ordinary) {
                preserve_view_on_refresh_=previous_preserve_view;
                // Preserve the exact active Body/occurrence predicate. Only the
                // offered kinds change; geometry, Tree and camera stay intact.
                auto predicate = viewer_->candidate_filter();
                const bool advance = viewer_->advances_selection_on_hover();
                viewer_->set_selection_contract(ordinary_selection_kinds(viewer_->selection_filter(), part));
                viewer_->set_candidate_filter(std::move(predicate), advance);
                if(!part)viewer_->set_candidate_priority([this](const auto& candidate) {
                    return visible_occurrence_pick_priority(candidate,viewer_->mesh());
                });
                return;
            }
            if (workspace_.size() != 0) refresh_scene();
            else preserve_view_on_refresh_=previous_preserve_view;
        });
    view_toolbar_->addWidget(selection_filter_combo_);
    view_toolbar_->addSeparator();
    for (auto* action : {orthographic_camera_action_,
                         perspective_camera_action_, fly_camera_action_}) {
        view_toolbar_->addAction(action);
        if (auto* button = qobject_cast<QToolButton*>(
                view_toolbar_->widgetForAction(action))) {
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
    }
    view_toolbar_->addSeparator();
    for (auto* action : {wire_action_, hidden_edges_action_, no_hidden_edges_action_,
                         shaded_edges_action_, shaded_action_}) {
        view_toolbar_->addAction(action);
    }
    view_toolbar_->addSeparator();
    for (auto* action : {show_origins_action_, show_points_action_, show_axes_action_,
                         show_planes_action_, show_surfaces_action_, show_sketches_action_, show_dimensions_action_, show_symbols_action_}) {
        view_toolbar_->addAction(action);
    }

    tools_toolbar_ = new QToolBar(tr("Nástroje"), this);
    tools_toolbar_->setObjectName("toolsToolbar");
    tools_toolbar_->setMovable(false);
    tools_toolbar_->setOrientation(Qt::Vertical);
    tools_toolbar_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tools_toolbar_->setMinimumWidth(158);
    tools_toolbar_->setIconSize(QSize(16, 16));
    tools_toolbar_->setStyleSheet(toolbar_separator_style() + command_button_style());
}

} // namespace zima::app
