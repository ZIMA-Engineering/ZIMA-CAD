#pragma once

#include "application_settings.hpp"

#include <QWidget>
#include <QUrl>
#include <QPixmap>
#include <functional>
#include <filesystem>
#include <memory>

class QAction;
class QFileInfo;
class QFileSystemModel;
class QLineEdit;
class QListWidget;
class QLabel;
class QMenu;
class QPushButton;
class QTabWidget;
class QTabBar;
class QToolButton;
class QSortFilterProxyModel;
class QStackedWidget;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;
class QHBoxLayout;
class QWebEngineView;
class QWebEnginePage;
class QWebEngineProfile;

namespace zima::app {

std::function<std::string(const std::filesystem::path&)> part_library_policy(const ApplicationSettings&);
bool file_manager_can_write(const ApplicationSettings&,const QString& working,
                            const QString& directory,bool parameter_edit=false);

struct FileManagerVariant {
    QString id, name, label;
    // Scalars published by this row's Relations, keyed by native parameter.
    QMap<QString,QString> parameters;
    std::map<std::string,std::string> dimensions;
};
struct FileManagerChoice {
    QString document, row;
    QMap<QString,QString> inputs;
    QString row_name;
    std::function<void()> copy_published;
};
struct FileManagerNativeParameters {
    QStringList order;
    QMap<QString,QString> values;
    QMap<QString,QString> units;
    QMap<QString,QMap<QString,QString>> labels;
    QMap<QString,QMap<QString,QString>> localized_values;
    QString error;
    bool unsaved{};
    QString document, relations, length_unit, angle_unit;
    QList<FileManagerVariant> variants;
    QStringList calculated_parameters;
    bool unresolved_relations{};
    int decimals{3};
};

class FileManagerTab final : public QWidget {
public:
    enum class Purpose { Browse, Component, Skeleton, DxfBlock };
    using WebProfile=std::function<QWebEngineProfile*()>;
    using BindWebLogins=std::function<void(QWebEnginePage*,QLineEdit*,QLineEdit*)>;
    explicit FileManagerTab(const ApplicationSettings& settings,
        const QString& working_directory, const QString& initial_path = {},
        QWidget* parent = nullptr, Purpose purpose = Purpose::Browse,
        BindWebLogins bind_web_logins = {}, WebProfile web_profile = {});
    ~FileManagerTab() override;

    std::function<void(const QString&)> open_file_requested;
    std::function<void(const QString&,const FileManagerChoice&,bool)> catalogue_requested;
    std::function<void(const QString&)> preview_file_requested;
    std::function<void(const QString&)> new_tab_requested;
    std::function<void()> settings_requested;
    std::function<void(const QString&)> working_directory_requested;
    std::function<void(const QString&)> title_changed;
    std::function<FileManagerNativeParameters(const QString&)> native_parameters_requested;
    std::function<QMap<QString,FileManagerNativeParameters>(QStringList)> saved_parameters_requested;
    std::function<QString(const QString&)> native_parameters_revision_requested;
    std::function<QString(const QString&,const QString&,const QString&)> native_parameter_edit_requested;
    std::function<void(const QString&)> component_selection_changed;
    std::function<void(const QString&)> component_file_activated;
    std::function<void(QMenu*,const QString&,const FileManagerChoice&)> component_menu_requested;
    std::function<void(const QString&)> native_file_rename_requested;
    std::function<void(const QStringList&)> batch_file_rename_requested;
    std::function<bool(const QString&)> restore_target_open;
    static QString backup_for_rename(const QString& directory,QString& destination);
    [[nodiscard]] QString selected_component_file() const;

    [[nodiscard]] QString current_directory() const { return current_directory_; }
    [[nodiscard]] QString working_directory() const { return working_directory_; }
    void set_working_directory(const QString& path);
    void reload_settings(const ApplicationSettings& settings);
    void refresh_contents();
    void model_saved(const QString& path);
    void update_document_tab(QTabBar* tabs,int index)const;
    [[nodiscard]] QString tab_title()const{return tab_title_;}
    void refresh_materials();
    void navigate(const QString& path, bool track_history = true);

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    bool saved_model_refresh_pending_{};
    struct NavigationState;
    std::unique_ptr<NavigationState> navigation_;
    [[nodiscard]] QStringList navigation_location()const;
    void restore_navigation_state(const QStringList& last);
    void remember_navigation();
    void restore_branches(int source,const QString& loaded={});
    void refresh_tab_title();
    QString tab_title_;
    QPixmap tab_logo_;
    bool logo_only_{};
    struct LoadingState;
    std::unique_ptr<LoadingState> loading_;
    void update_loading_activity();
    struct SourcePage {
        FileManagerSource source;
        QFileSystemModel* model{};
        QSortFilterProxyModel* proxy{};
        QTreeView* tree{};
        QToolButton* group{};
    };

    ApplicationSettings settings_;
    Purpose purpose_{Purpose::Browse};
    QString selected_component_;
    bool accepts_component(const QString& path) const;
    void select_component_file(const QString& path);
    QString working_directory_;
    QString current_directory_;
    QString tree_root_;
    QString tree_source_id_;
    QVector<SourcePage> sources_;
    struct NavigationLocation {
        QString path,root,source;
        bool operator==(const NavigationLocation&) const = default;
    };
    QVector<NavigationLocation> history_;
    int history_index_{-1};
    int current_source_{-1};
    bool refreshing_files_{};
    QMap<QString,QPair<QString,FileManagerNativeParameters>> native_parameter_cache_;

    QToolButton* catalogues_{};
    QToolButton* factory_catalogues_{};
    QToolButton* engineering_catalogues_{};
    QToolButton* manufacturer_catalogues_{};
    class CatalogueTree;
    CatalogueTree* factory_tree_{};
    CatalogueTree* user_tree_{};
    QStackedWidget* source_stack_{};
    QLineEdit* current_path_{};
    QToolButton* use_current_directory_{};
    QToolButton* home_{};
    QToolButton* back_{};
    QToolButton* forward_{};
    QToolButton* up_{};
    QTabWidget* views_{};
    QWidget* automatic_overview_{};
    QLabel* project_logo_{};
    QLabel* project_title_{};
    QLabel* project_details_{};
    QLabel* project_image_{};
    QLabel* overview_empty_{};
    QStackedWidget* overview_stack_{};
    QListWidget* overview_{};
    bool gallery_active_{};
    BindWebLogins bind_web_logins_;
    WebProfile web_profile_;
    QWebEngineView* overview_web_{};
    QTreeWidget* files_{};
    QPushButton* copy_{};
    QPushButton* move_{};
    QPushButton* remove_{};
    QToolButton* filters_{};
    QToolButton* variants_{};
    QWidget* configuration_{};
    QHBoxLayout* inputs_{};
    class CatalogueDraft;
    CatalogueDraft* draft_{};
    void configure_selection(QTreeWidgetItem*);
    bool catalogue_choice(QTreeWidgetItem*,FileManagerChoice&);
    void activate_choice(QTreeWidgetItem*,bool copy);
    void add_variants(QTreeWidgetItem*,const FileManagerNativeParameters&);
    void edit_filters();
    void add_file_type_filter(const QString& path);
    QMap<QString,QToolButton*> type_filters_;
    QToolButton* external_files_{};
    QMap<QString,QAction*> external_groups_;
    void add_external_filter(QWidget* parent);
    void save_external_filters();
    QPushButton* new_directory_{};
    QMap<QString,QVariant> file_filter_policy_;
    std::function<bool(const QString&)> file_filter_matches_;
    void refresh_type_filters();
    void save_type_filters();
    void create_directory(const QString& directory);
    void add_directory_backup_action(QMenu& menu, const QString& directory);
    void add_new_directory_action(QMenu& menu, QAction* before, const QString& directory);
    void add_paste_action(QMenu& menu, const QString& directory, QAction* before = nullptr);

    void build_ui();
    void rebuild_sources();
    void navigate_home();
    void navigate_source(int index);
    void show_catalogue_tree(QToolButton* heading,bool restoring=false);
    void select_catalogue(QToolButton* heading);
    void restore_navigation(int index);
    enum class NavigationOrigin { Command, Tree };
    void navigate_to(const QString& path, bool track_history, NavigationOrigin origin);
    void sync_navigation_tree(NavigationOrigin origin = NavigationOrigin::Command);
    void add_source_page(const FileManagerSource& source);
    void install_directory_model(int row);
    void refresh_source_labels();
    void refresh_directory();
    void refresh_overview_header();
    struct OverviewTools {
        QToolButton *back{},*forward{},*pin{},*edit{};
        QLineEdit* address{};
        QAction *unpin{},*project{};
    } overview_tools_[2];
    QUrl displayed_address_,pinned_website_;
    QString overview_directory_;
    bool reset_web_history_{};
    QWidget* overview_toolbar(QWidget* parent,int tab);
    void update_overview_tools(const QUrl& url);
    void update_overview_history();
    bool showing_web()const;
    void set_overview_pin(const QUrl& url);
    void show_overview_url(const QUrl& url);
    void edit_overview_html();
    void refresh_overview(bool local=false);
    void sync_overview_theme();
    void refresh_files();
    void apply_file_filters();
    void update_actions();
    void open_entry(const QString& path);
    void edit_directory(const QString& directory);
    void edit_project(const QString& directory, bool create);
    void show_source_menu(int index,const QPoint& global_point);
    void show_tree_menu(QTreeView* tree, const QPoint& point, const QString& directory = {});
    void copy_selected(bool move);
    void copy_paths(const QStringList& paths, const QString& destination, bool move, bool from_clipboard);
    void delete_selected();
    void delete_paths(const QStringList& paths);
    [[nodiscard]] bool removable_directory(const QFileInfo& directory) const;
    void save_column_layout();
    void restore_column_layout();
    void save_parameter(const QModelIndex& index);
    [[nodiscard]] int source_index_for(const QString& path) const;
    [[nodiscard]] bool current_source_read_only() const;
    [[nodiscard]] QString current_source_label() const;
    [[nodiscard]] QStringList selected_paths() const;
};

} // namespace zima::app
