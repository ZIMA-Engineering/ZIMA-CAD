#include "file_manager_tab.hpp"
#include <zima/document/catalogue.hpp>
#include <zima/document/relation_program.hpp>
#include <cmath>
#include "pdm_lab.hpp"
#include "column_filter_header.hpp"
#include "../common/part_library_roots.hpp"
#include "storage_transfer.hpp"
#include "tree_branch_guides.hpp"

#include "file_dialog.hpp"
#include "directory_metadata.hpp"
#include "file_manager_includes.hpp"
#include "file_entry_geometry.hpp"
#include "thumbnail_image.hpp"
#include "resource_icon.hpp"
#include "native_file_icon.hpp"
#include "external_cad_files.hpp"
#include "proe_tools.hpp"
#include "branding_image.hpp"
#include "path_name_dialog.hpp"
#include "directory_prototypes.hpp"
#include "manufacturer_catalogue.hpp"
#include "file_manager_filters.hpp"
#include "folder_history.hpp"
#include "tool_button_style.hpp"

#include <zima/ui/properties_subwindow.hpp>
#include <zima/ui/reference_cell.hpp>
#include <zima/ui/background_task.hpp>

#include <QAction>
#include <QWheelEvent>
#include <QPointer>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QMimeData>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileIconProvider>
#include <QFileInfo>
#include <zima/document/file_path.hpp>
#include <QFileSystemModel>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPixmapCache>
#include <QCache>
#include <QFutureWatcher>
#include <QPromise>
#include <QThreadPool>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QKeyEvent>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QTimer>
#include <QSignalBlocker>
#include <QSlider>
#include <QHelpEvent>
#include <QToolTip>
#include <QBuffer>
#include <QCryptographicHash>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProcess>
#include <QTextDocument>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QSet>
#include <QSettings>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTabBar>
#include <QScopedValueRollback>
#include <QTableWidget>
#include <QToolBar>
#include <QToolButton>
#include <QScrollBar>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QWebEngineSettings>
#include <QWebEngineHistory>
#include <QFontDatabase>
#include <QWebEnginePage>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineView>

#include <algorithm>
namespace zima::app {
namespace {

QString directory_label(const QString& directory, const QString& language);
QString column_settings_path(const ApplicationSettings& settings);

enum DirectoryBrandingRole {
    BrandingPathRole = Qt::UserRole + 400,
    BrandingModeRole,
};

enum class DirectoryBrandingMode { None, LogoOnly, LogoWithText };

struct DirectoryBranding {
    DirectoryBrandingMode mode{DirectoryBrandingMode::None};
    QString path;
};

DirectoryBranding directory_branding(const QString& directory) {
    const QDir index(QDir(directory).filePath(QStringLiteral("0000-index")));
    QSettings metadata(index.filePath(QStringLiteral("metadata.ini")),QSettings::IniFormat);
    const QString configured_mode=metadata.value(QStringLiteral("Directory/LogoMode")).toString().trimmed().toLower();
    if(configured_mode==QStringLiteral("none"))return {};
    const QString configured_file=metadata.value(QStringLiteral("Directory/Logo")).toString().trimmed();
    if(!configured_file.isEmpty()){
        const QString candidate=index.filePath(configured_file);
        if(QFileInfo::exists(candidate))return {configured_mode==QStringLiteral("logo-text")?DirectoryBrandingMode::LogoWithText:DirectoryBrandingMode::LogoOnly,candidate};
    }
    const auto find=[&](const QString& base){for(const auto& suffix:{QStringLiteral("svg"),QStringLiteral("png")}){const QString candidate=index.filePath(base+QLatin1Char('.')+suffix);if(QFileInfo::exists(candidate))return candidate;}return QString{};};
    if(configured_mode==QStringLiteral("logo")){const QString candidate=find(QStringLiteral("logo"));return candidate.isEmpty()?DirectoryBranding{}:DirectoryBranding{DirectoryBrandingMode::LogoOnly,candidate};}
    if(configured_mode==QStringLiteral("logo-text")){const QString candidate=find(QStringLiteral("logo-text"));return candidate.isEmpty()?DirectoryBranding{}:DirectoryBranding{DirectoryBrandingMode::LogoWithText,candidate};}
    if(const QString candidate=find(QStringLiteral("logo"));!candidate.isEmpty())return {DirectoryBrandingMode::LogoOnly,candidate};
    if(const QString candidate=find(QStringLiteral("logo-text"));!candidate.isEmpty())return {DirectoryBrandingMode::LogoWithText,candidate};
    return {};
}

QString localized_index_file(const QString& directory, QString language) {
    const QDir index(QDir(directory).filePath(QStringLiteral("0000-index")));
    language.replace(QLatin1Char('-'), QLatin1Char('_'));
    QStringList languages;
    if (!language.isEmpty()) languages << language;
    const QString short_language = language.left(2);
    if (!short_language.isEmpty() && !languages.contains(short_language)) languages << short_language;
    QStringList names;
    for (const auto& selected : languages) {
        names << QStringLiteral("index_%1.html").arg(selected)
              << QStringLiteral("index_%1.htm").arg(selected);
    }
    names << QStringLiteral("index.html") << QStringLiteral("index.htm");
    for (const auto& selected : languages) {
        names << QStringLiteral("01_%1.html").arg(selected)
              << QStringLiteral("01_%1.htm").arg(selected);
    }
    names << QStringLiteral("01.html") << QStringLiteral("01.htm");
    for (const auto& name : names) {
        const QString candidate = index.filePath(name);
        if (QFileInfo(candidate).isFile() && QFileInfo(candidate).isReadable()) return candidate;
    }
    return {};
}

class FileManagerOverviewPage final : public QWebEnginePage {
public:
    using QWebEnginePage::QWebEnginePage;
    std::function<bool(const QUrl&)> follow_local_link;
protected:
    bool acceptNavigationRequest(const QUrl& url, NavigationType type, bool main_frame) override {
        if(url.isLocalFile()&&(this->url().scheme()=="http"||this->url().scheme()=="https")&&
           type!=NavigationTypeTyped&&type!=NavigationTypeBackForward&&type!=NavigationTypeOther)return false;
        if(main_frame&&type==NavigationTypeLinkClicked&&url.isLocalFile()&&
           follow_local_link&&follow_local_link(url))return false;
        if(main_frame&&(type==NavigationTypeRedirect||type==NavigationTypeLinkClicked)&&
           this->url().isLocalFile()&&(url.scheme()=="https"||url.scheme()=="http")) {
            // A local catalog redirect inherits Qt's local-origin network
            // restriction. Start the website as an ordinary top-level load;
            // keep local pages' remote subresource access disabled.
            const auto source=this->url();
            QTimer::singleShot(0,this,[this,url,source]{if(this->url()==source)setUrl(url);});
            return false;
        }
        return QWebEnginePage::acceptNavigationRequest(url,type,main_frame);
    }
};

bool path_belongs_to(const QString& path,const QString& root);
// The tree only exposes directory names and icons. Qt asks for an icon
// and a MIME description even for excluded files on each watcher update.
// Let the independent file list handle files, without reading their content.
class DirectoryIcons final : public QObject, public QFileIconProvider {
public:
    using QObject::QObject;
    using QFileIconProvider::icon;
    QIcon icon(const QFileInfo& entry) const override {
        return entry.isDir()?QFileIconProvider::icon(entry):QIcon{};
    }
    // Keep the directory type when Qt gathers a branch asynchronously.
    // The tree never displays files, so skip their shell type lookups.
    QString type(const QFileInfo& entry) const override {
        return entry.isDir()?QFileIconProvider::type(entry):QString{};
    }
};

// QFileSystemModel owns the asynchronous directory scan. Track actual requests,
// including expansion, instead of guessing completion from a row count or timer.
class DirectoryFileSystemModel final : public QFileSystemModel {
public:
    explicit DirectoryFileSystemModel(QObject* parent):QFileSystemModel(parent) {
        setIconProvider(new DirectoryIcons(this));
        connect(this,&QFileSystemModel::directoryLoaded,this,[this](const QString& path){
            pending_.remove(QDir::cleanPath(path));if(loading_changed)loading_changed();
        });
    }
    std::function<void()> loading_changed;
    bool loading()const{return !pending_.isEmpty();}
    void fetchMore(const QModelIndex& parent)override {
        if(parent.isValid()&&!filePath(parent).isEmpty()&&canFetchMore(parent)) {
            pending_.insert(QDir::cleanPath(filePath(parent)));
            if(loading_changed)loading_changed();
        }
        QFileSystemModel::fetchMore(parent);
    }
private:
    QSet<QString> pending_;
};

class DirectoryTreeFilter final : public QSortFilterProxyModel {
public:
    DirectoryTreeFilter(QString language,QStringList global_filters,QObject* parent)
        :QSortFilterProxyModel(parent),language_(std::move(language)),global_filters_(std::move(global_filters)){}
    QVariant data(const QModelIndex& index,int role=Qt::DisplayRole)const override{
        if(index.column()==0&&role!=QFileSystemModel::FilePathRole){
            const auto* files=qobject_cast<QFileSystemModel*>(sourceModel());
            if(files){const QFileInfo info=files->fileInfo(mapToSource(index));if(info.isDir()){
                const QString path=info.absoluteFilePath();
                auto branded=branding_.constFind(path);if(branded==branding_.cend())branded=branding_.insert(path,directory_branding(path));
                if(role==BrandingPathRole)return branded->path;
                if(role==BrandingModeRole)return static_cast<int>(branded->mode);
                if(role==Qt::DecorationRole&&!branded->path.isEmpty())return QIcon(branding_pixmap(branded->path,{160,30},QApplication::palette(),0,branded->mode==DirectoryBrandingMode::LogoWithText));
                if(role==Qt::DisplayRole||role==Qt::AccessibleTextRole){
                    const auto cached=labels_.constFind(path);const QString label=cached!=labels_.cend()?cached.value():directory_label(path,language_);
                    if(cached==labels_.cend())labels_.insert(path,label);
                    if(role==Qt::DisplayRole&&branded->mode==DirectoryBrandingMode::LogoOnly)return QString{};
                    return label;
                }
                if(role==Qt::ToolTipRole)return directory_label(path,language_)+QLatin1Char('\n')+QDir::toNativeSeparators(path);
            }}
        }
        return QSortFilterProxyModel::data(index,role);
    }
    void clear_label_cache(){labels_.clear();branding_.clear();filters_.clear();sort_keys_.clear();invalidate();}
    void set_visible_root(const QString& path,const QString& current){if(visible_root_!=path||current_path_!=current){visible_root_=path;current_path_=current;invalidate();}}
protected:
    bool lessThan(const QModelIndex& left,const QModelIndex& right)const override {
        const auto* files=qobject_cast<QFileSystemModel*>(sourceModel());
        if(files&&left.column()==0) {
            const auto a=files->fileName(left),b=files->fileName(right);
            if(!sort_keys_.isEmpty()) {
                const auto keys=sort_keys_.constFind(files->filePath(left.parent()));
                if(keys!=sort_keys_.cend())return QString::localeAwareCompare(keys->value(a,a),keys->value(b,b))<0;
            }
            return QString::localeAwareCompare(a,b)<0;
        }
        return QSortFilterProxyModel::lessThan(left,right);
    }
    bool filterAcceptsRow(int row,const QModelIndex& parent)const override {
        const auto* files=qobject_cast<QFileSystemModel*>(sourceModel());
        if(!files)return QSortFilterProxyModel::filterAcceptsRow(row,parent);
        if(!visible_root_.isEmpty()) {
            const auto path=files->filePath(files->index(row,0,parent));
            if(!path_belongs_to(path,visible_root_)&&!path_belongs_to(visible_root_,path))return false;
            // The folder selected by navigation is always visible, even when
            // its parent has a rule hiding that name from ordinary browsing.
            if(path_belongs_to(current_path_,path))return true;
        }
        const QString directory=files->filePath(parent);
        auto filter=filters_.constFind(directory);
        if(filter==filters_.cend()) {
            const auto policy=local_file_filters(directory);
            auto order=directory_sort_keys(policy);
            if(!order.isEmpty())sort_keys_.insert(directory,std::move(order));
            filter=filters_.insert(directory,compile_file_filters(effective_file_filters(policy,global_filters_)));
        }
        return (*filter)(files->fileName(files->index(row,0,parent)));
    }
private:
    QString language_;
    QString visible_root_;
    QString current_path_;
    QStringList global_filters_;
    mutable QHash<QString,std::function<bool(const QString&)>> filters_;
    mutable QHash<QString,QHash<QString,QString>> sort_keys_;
    mutable QHash<QString,QString> labels_;
    mutable QHash<QString,DirectoryBranding> branding_;
};

// Keep catalogue artwork legible against the selection highlight.
QPixmap catalogue_tile(const QPixmap& icon,const QBrush& background,const QSizeF& size){
    QPixmap tile((size*icon.devicePixelRatio()).toSize());
    tile.setDevicePixelRatio(icon.devicePixelRatio());tile.fill(Qt::transparent);
    QPainter fill(&tile);fill.setRenderHint(QPainter::Antialiasing);
    fill.setPen(Qt::NoPen);fill.setBrush(background);
    fill.drawRoundedRect(QRectF(QPointF(),size),4,4);
    const auto offset=(size-icon.deviceIndependentSize())*0.5;
    fill.drawPixmap(QPointF(offset.width(),offset.height()),icon);
    fill.end();
    return tile;
}

class CatalogueButton final : public QToolButton {
public:
    using QToolButton::QToolButton;
protected:
    // Only successful navigation changes the active group.
    void nextCheckState()override{}
    void keyPressEvent(QKeyEvent* event)override{
        if(event->key()==Qt::Key_Return||event->key()==Qt::Key_Enter){click();return;}
        QToolButton::keyPressEvent(event);
    }
};

template<class Base>
class FolderTree : public Base {
public:
    using Base::Base;
protected:
    void drawBranches(QPainter* painter,const QRect& rect,const QModelIndex& index) const override {
        Base::drawBranches(painter,rect,index);
        draw_tree_branch_guides(*this,painter,rect,index);
    }
};

class DirectoryTreeDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        auto size=QStyledItemDelegate::sizeHint(option,index);
        size.setHeight(std::max(size.height(),38));return size;
    }
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        const auto mode=static_cast<DirectoryBrandingMode>(index.data(BrandingModeRole).toInt());
        if(mode==DirectoryBrandingMode::LogoWithText&&option.state.testFlag(QStyle::State_Selected)){
            QStyleOptionViewItem item(option);initStyleOption(&item,index);
            const auto icon=item.icon.pixmap(item.decorationSize,painter->device()->devicePixelRatioF());
            if(!icon.isNull()){
                const auto tile=catalogue_tile(icon,item.palette.base(),icon.deviceIndependentSize());
                item.icon=QIcon(tile);item.icon.addPixmap(tile,QIcon::Selected);
                const auto* style=item.widget?item.widget->style():QApplication::style();
                style->drawControl(QStyle::CE_ItemViewItem,&item,painter,item.widget);
                return;
            }
        }
        if(mode!=DirectoryBrandingMode::LogoOnly){QStyledItemDelegate::paint(painter,option,index);return;}
        QStyleOptionViewItem background(option);initStyleOption(&background,index);background.text.clear();background.icon=QIcon();
        const QWidget* widget=option.widget;const QStyle* style=widget?widget->style():QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem,&background,painter,widget);
        const QSize available(std::min(160,std::max(1,option.rect.width()-8)),30);
        const QPixmap pixmap=branding_pixmap(index.data(BrandingPathRole).toString(),available,option.palette,painter->device()->devicePixelRatioF());
        if(pixmap.isNull())return;
        const QSize logical=pixmap.deviceIndependentSize().toSize();
        const QRect target(QPoint(option.rect.left()+4,option.rect.center().y()-logical.height()/2),logical);
        painter->drawPixmap(target,pixmap);
    }
};

QString clean_path(const QString& path) {
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool path_belongs_to(const QString& path, const QString& root) {
    const QString clean = clean_path(path);
    const QString base = clean_path(root);
#ifdef Q_OS_WIN
    constexpr auto sensitivity = Qt::CaseInsensitive;
#else
    constexpr auto sensitivity = Qt::CaseSensitive;
#endif
    return clean.compare(base, sensitivity) == 0 ||
        clean.startsWith(base.endsWith(QLatin1Char('/'))?base:base+QLatin1Char('/'), sensitivity);
}

QString metadata_path(const QString& directory) {
    return QDir(directory).filePath(QStringLiteral("0000-index/metadata.ini"));
}

bool directory_prevents_removal(const QString& directory) {
    QSettings metadata(metadata_path(directory), QSettings::IniFormat);
    metadata.setFallbacksEnabled(false);
    return metadata.value(QStringLiteral("Directory/PreventRemoval"), false).toBool();
}

QString ancestor_removal_lock(QString directory){
    for(;;){if(directory_prevents_removal(directory))return directory;QDir parent(directory);if(!parent.cdUp()||parent.absolutePath()==directory)break;directory=parent.absolutePath();}return {};
}

bool directory_prevents_parameter_edit(QString directory){
    for(;;){QSettings metadata(metadata_path(directory),QSettings::IniFormat);if(metadata.value("Directory/PreventParameterEdit",false).toBool())return true;QDir parent(directory);if(!parent.cdUp()||parent.absolutePath()==directory)break;directory=parent.absolutePath();}return false;
}

QString removal_lock(const QFileInfo& entry) {
    const QString parent = entry.absolutePath();
    if (!entry.isDir() || entry.isSymLink())
        return ancestor_removal_lock(parent);

    const QString directory = entry.absoluteFilePath();
    if(const QString locked=ancestor_removal_lock(directory);!locked.isEmpty())return locked;
    if (entry.fileName().compare(QStringLiteral("0000-index"), Qt::CaseInsensitive) == 0
        && directory_prevents_removal(parent)) return parent;

    QDirIterator children(directory,
        QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System | QDir::NoSymLinks,
        QDirIterator::Subdirectories);
    while (children.hasNext()) {
        const QString child = children.next();
        if (directory_prevents_removal(child)) return child;
    }
    return {};
}

QString metadata_string(QSettings& metadata,const QString& key){
    QVariant value=metadata.value(key);
    if(!value.isValid()){
        // Earlier CAD-created metadata escaped key separators literally.
        // Standard QSettings hierarchy is authoritative; retain authored values
        // from those files until they are explicitly edited through this UI.
        QString previous=key;
        if(metadata.group()==QStringLiteral("Parts"))previous.replace(QLatin1Char('/'),QLatin1Char('\\'));
        else if(previous.startsWith(QStringLiteral("Parts/")))previous=QStringLiteral("Parts/")+previous.mid(6).replace(QLatin1Char('/'),QLatin1Char('\\'));
        else {const qsizetype separator=previous.lastIndexOf(QLatin1Char('/'));if(separator>previous.indexOf(QLatin1Char('/')))previous[separator]=QLatin1Char('\\');}
        if(previous!=key)value=metadata.value(previous);
    }
    return value.metaType().id()==QMetaType::QStringList?value.toStringList().join(QStringLiteral(", ")):value.toString();
}

QStringList metadata_parameter_ids(QSettings& metadata){
    QStringList ids;for(const auto& value:metadata.value(QStringLiteral("Directory/Parameters")).toStringList())for(QString id:value.split(QLatin1Char(','),Qt::SkipEmptyParts)){id=id.trimmed();if(!id.isEmpty()&&!ids.contains(id))ids.push_back(id);}return ids;
}

QString native_parameter_key(const FileManagerNativeParameters& data,const QString& requested){
    QStringList candidates=data.order;
    for(const auto& keys:{data.values.keys(),data.units.keys(),data.labels.keys(),data.localized_values.keys()})
        for(const auto& key:keys)if(!candidates.contains(key))candidates.push_back(key);
    for(const auto& key:candidates)if(key.compare(requested,Qt::CaseInsensitive)==0)return key;
    QString match;
    for(const auto& key:candidates){
        bool matches=false;
        const auto labels=data.labels.value(key);
        for(auto label=labels.cbegin();label!=labels.cend();++label)
            if(label.value().trimmed().compare(requested.trimmed(),Qt::CaseInsensitive)==0){matches=true;break;}
        if(!matches)continue;
        if(!match.isEmpty()&&match.compare(key,Qt::CaseInsensitive)!=0)return {};
        match=key;
    }
    return match;
}

QString translated_value(QSettings& metadata, const QString& base,
                         const QString& language) {
    const QString selected = metadata_string(metadata,base + QLatin1Char('/') + language).trimmed();
    if (!selected.isEmpty()) return selected;
    for (const auto& fallback : {QStringLiteral("cs"), QStringLiteral("en"),
                                QStringLiteral("de"), QStringLiteral("fr"), QStringLiteral("ru"),QStringLiteral("pl"),QStringLiteral("it"),QStringLiteral("es"),QStringLiteral("pt"),QStringLiteral("zh"),QStringLiteral("ja"),QStringLiteral("ar"),QStringLiteral("fa"),QStringLiteral("he"),QStringLiteral("tr"),QStringLiteral("hi")}) {
        const QString value = metadata_string(metadata,base + QLatin1Char('/') + fallback).trimmed();
        if (!value.isEmpty()) return value;
    }
    return metadata_string(metadata,base).trimmed();
}

QString directory_label(const QString& directory, const QString& language) {
    const auto label=localized_directory_label(directory, language);
    return label.isEmpty()?QDir::toNativeSeparators(clean_path(directory)):label;
}

QString first_existing_image(const QString& directory, const QString& preferred,
                             const QString& language, const QStringList& bases) {
    const QDir index(QDir(directory).filePath(QStringLiteral("0000-index")));
    if (!preferred.trimmed().isEmpty()) {
        const QString candidate = index.filePath(preferred);
        if (QFileInfo::exists(candidate)) return candidate;
    }
    const QStringList suffixes{QStringLiteral("png"),QStringLiteral("jpg"),
        QStringLiteral("jpeg"),QStringLiteral("webp"),QStringLiteral("gif"),QStringLiteral("svg")};
    for (const auto& base : bases) {
        for (const auto& localized : {base + QLatin1Char('_') + language, base}) {
            for (const auto& suffix : suffixes) {
                const QString candidate=index.filePath(localized+QLatin1Char('.')+suffix);
                if(QFileInfo::exists(candidate))return candidate;
            }
        }
    }
    return {};
}

bool gallery_image(const QFileInfo& info){
    static const QStringList extensions{"png","jpg","jpeg","webp","gif","svg","bmp","tif","tiff"};
    return extensions.contains(info.suffix().toLower());
}

QIcon compact_preview_icon(const QString& path) {
    if(path.isEmpty())return {};
    if(QFileInfo(path).suffix().compare("svg",Qt::CaseInsensitive)==0)return QIcon(path);
    const QFileInfo file(path);
    // Hash small previews themselves: same-size replacement or preserved file
    // timestamps must not reuse an old picture. Large images decode on demand.
    QByteArray bytes;
    if(file.size()<=1024*1024){QFile input(path);if(input.open(QIODevice::ReadOnly))bytes=input.readAll();}
    const QString key=bytes.isEmpty()?QString{}:"zima-preview:"+file.absoluteFilePath()+":"+
        QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    QPixmap pixmap;
    if(key.isEmpty()||!QPixmapCache::find(key,&pixmap)) {
        QBuffer buffer(&bytes);if(!bytes.isEmpty())buffer.open(QIODevice::ReadOnly);
        QImageReader reader;
        if(bytes.isEmpty())reader.setFileName(path);else reader.setDevice(&buffer);
        const auto size=reader.size();
        if(size.width()>320||size.height()>240)reader.setScaledSize(size.scaled(320,240,Qt::KeepAspectRatio));
        const auto image=compact_thumbnail_image(reader.read());
        if(image.isNull())return QIcon(path);
        pixmap=QPixmap::fromImage(image);if(!key.isEmpty())QPixmapCache::insert(key,pixmap);
    }
    return QIcon(pixmap);
}

bool legacy_project(const QString& directory) {
    const QDir index(QDir(directory).filePath(QStringLiteral("0000-index")));
    const bool html = !index.entryList({QStringLiteral("index_*.html"),QStringLiteral("index.html"),
        QStringLiteral("01_*.html"),QStringLiteral("01.html")},QDir::Files).isEmpty();
    const bool image = !first_existing_image(directory,{},QStringLiteral("cs"),{QStringLiteral("01")}).isEmpty();
    return html && image;
}

bool is_project_directory(const QString& directory) {
    QSettings metadata(metadata_path(directory), QSettings::IniFormat);
    return metadata.value(QStringLiteral("Directory/Kind")).toString().compare(
        QStringLiteral("project"),Qt::CaseInsensitive)==0 || legacy_project(directory);
}

QString logical_file_id(const QFileInfo& info) {
    const auto name=info.fileName();
    const auto match=cad_files::revision(name);if(match.hasMatch())return match.captured(1);
    const QString suffix=info.suffix().toLower();
    if(QStringList{"toolz","prtz","asmz","drwz","frmz","tblz","symz","matz"}.contains(suffix))return info.completeBaseName();
    return name;
}

bool is_version_file(const QFileInfo& info) {
    static const QRegularExpression version(QStringLiteral(R"(\.(?:toolz|prtz|asmz|drwz|frmz|tblz|symz)\.\d+$)"),QRegularExpression::CaseInsensitiveOption);
    return version.match(info.fileName()).hasMatch();
}

struct PasteConflict {
    QString source;
    QString target;
    qint64 size;
    QDateTime modified;
    bool unchanged() const {
        const QFileInfo current(target);
        return current.isFile() && current.isWritable() && !current.isSymLink() && !current.isJunction()
            && current.size()==size && current.lastModified()==modified && current!=QFileInfo(source);
    }
};

struct PastePlan {
    QString error;
    QList<PasteConflict> conflicts;
};

PastePlan plan_paste(const QStringList& paths,const QString& destination,const QString& target) {
    PastePlan plan;
    if(target.isEmpty())return {QObject::tr("The destination is read-only or protected."),{}};
    QSet<QString> names;
    for(const auto& path:paths){
        const QFileInfo info(path);
        if(info.isDir()&&(path_belongs_to(destination,path)||path_belongs_to(target,info.canonicalFilePath())))
            return {QObject::tr("Cílový adresář musí být mimo kopírovaný nebo přesouvaný adresář."),{}};
        if(!info.isReadable()||info.isSymLink()||info.isJunction()||(!info.isDir()&&!info.isFile())||info.fileName().isEmpty())
            return {QObject::tr("Soubor nelze zkopírovat: %1").arg(path),{}};
        const QFileInfo output(QDir(target),info.fileName());
        auto key=info.fileName();
#ifdef Q_OS_WIN
        key=key.toCaseFolded();
#endif
        if(output.isSymLink()||output.isJunction()||names.contains(key))
            return {QObject::tr("Cíl již existuje: %1").arg(output.absoluteFilePath()),{}};
        if(output.exists()){
            if(!info.isFile()||!output.isFile()||!output.isWritable()||output==info)
                return {QObject::tr("Cíl již existuje: %1").arg(output.absoluteFilePath()),{}};
            plan.conflicts.append({path,output.absoluteFilePath(),output.size(),output.lastModified()});
        }
        names.insert(key);
    }
    return plan;
}

// Keep the previous file intact until a complete copy is ready in the same directory.
QString replace_pasted_file(const PasteConflict& approved) {
    const QFileInfo from(approved.source);
    const auto changed=QObject::tr("The destination changed. Paste again to review it: %1").arg(approved.target);
    if(!approved.unchanged())return changed;
    QFile input(approved.source);
    QSaveFile output(approved.target);
    output.setDirectWriteFallback(false);
    const auto failed=QObject::tr("Soubor nelze zkopírovat: %1").arg(approved.source);
    if(!from.isFile()||from.isSymLink()||from.isJunction()||!input.open(QIODevice::ReadOnly)||
       !output.open(QIODevice::WriteOnly))return failed;
    QByteArray buffer(256*1024,Qt::Uninitialized);
    for(;;){
        const auto n=input.read(buffer.data(),buffer.size());
        if(n<0||output.write(buffer.constData(),n)!=n)return failed;
        if(!n)break;
    }
    if(input.pos()!=from.size())return failed;
    if(!approved.unchanged())return changed;
    return output.commit()?QString{}:failed;
}

bool copy_path(const QString& source, const QString& destination_directory, QString* error, bool from_clipboard,
               bool snapshot=false) {
    const QFileInfo from(source);
    // Never capture the current destination or an older snapshot, including in subprojects.
    if(snapshot && from.fileName().compare("backup",Qt::CaseInsensitive)==0 &&
       from.dir().dirName().compare("0000-index",Qt::CaseInsensitive)==0 && from.isDir())return true;
    if(from_clipboard&&(from.isSymLink()||from.isJunction()||(!from.isFile()&&!from.isDir())||
                       !from.isReadable()||from.fileName().isEmpty())){
        if(error)*error=QObject::tr("Soubor nelze zkopírovat: %1").arg(source);
        return false;
    }
    const QString target=QDir(destination_directory).filePath(from.fileName());
    if(QFileInfo::exists(target)||QFileInfo(target).isSymLink()){
        if(error)*error=QObject::tr("Cíl již existuje: %1").arg(target);return false;
    }
    if(from.isFile()){
        if(QFile::copy(source,target))return true;
        if(error)*error=QObject::tr("Soubor nelze zkopírovat: %1").arg(source);return false;
    }
    if(!from.isDir()||!QDir().mkdir(target)){
        if(error)*error=QObject::tr("Adresář nelze zkopírovat: %1").arg(source);return false;
    }
    const QDir input(source);
    const auto entries=input.entryInfoList(QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    for(const auto& entry:entries)if(!copy_path(entry.absoluteFilePath(),target,error,from_clipboard,snapshot)){
        QDir(target).removeRecursively();return false;
    }
    return true;
}

QString snapshot_folder(const QString& path,QString& destination){
    const QFileInfo source(path);
    const auto failed=QObject::tr("Adresář nelze zkopírovat: %1").arg(path);
    if(!source.isDir()||!source.isReadable()||source.isSymLink()||source.isJunction()||
       source.canonicalFilePath().isEmpty()||
       (source.canonicalFilePath()+"/").contains("/0000-index/",Qt::CaseInsensitive))return failed;
    QDir directory(source.canonicalFilePath());
    QDir bucket=directory;
    for(const auto* name:{"0000-index","backup"}){
        const QFileInfo child(bucket.filePath(name));
        if(child.isSymLink()||child.isJunction()||(!child.exists()&&!bucket.mkdir(name))||
           !bucket.cd(name))return failed;
    }
    const auto stamp=QDateTime::currentDateTime().toString(folder_history::timestamp);
    QTemporaryDir pending(bucket.filePath(".pending-XXXXXX"));
    if(!pending.isValid())return failed;
    QString error;
    const auto entries=directory.entryInfoList(QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System);
    for(const auto& entry:entries)
        if(!copy_path(entry.absoluteFilePath(),pending.path(),&error,true,true))return error;
    destination=bucket.filePath(stamp);
    if(!QDir().rename(pending.path(),destination))return failed;
    pending.setAutoRemove(false);
    return {};
}

#include "folder_history_dialog.inc"

bool atomic_metadata_update(const QString& path, const QMap<QString,QVariant>& values, QString* error) {
    const QFileInfo target(path);if(!QDir().mkpath(target.absolutePath())){if(error)*error=QObject::tr("Adresář metadat nelze vytvořit.");return false;}
    QSettings output(path,QSettings::IniFormat);output.setAtomicSyncRequired(true);
    for(auto it=values.cbegin();it!=values.cend();++it)output.setValue(it.key(),it.value());output.sync();
    if(output.status()!=QSettings::NoError){
        if(error)*error=QObject::tr("Metadata nelze atomicky uložit.");return false;
    }
    return true;
}

bool safe_index_target(const QString &path) {
    const QFileInfo target(path), index(target.absolutePath()), directory(index.absolutePath());
    for (const auto &info : {target, index, directory})
        if (info.isSymLink() || info.isJunction())
            return false;
    return index.fileName() == "0000-index" && directory.isDir() && (!index.exists() || index.isDir()) &&
           (!target.exists() || (target.isFile() && target.isWritable()));
}

QComboBox *overview_content(QWidget *parent, const QString &selected) {
    auto *box = new QComboBox(parent);
    box->setObjectName("fileManagerOverviewContent");
    box->addItem(QObject::tr("Folders only"), "folders");
    box->addItem(QObject::tr("Images only"), "images");
    box->addItem(QObject::tr("Folders and images"), "both");
    box->setCurrentIndex(std::max(0, box->findData(selected)));
    return box;
}

struct ProjectValues {
    QString number, title, customer, description, preview, logo;
    bool convert = false, editable_overview = false;
    QString content;
};

// A legacy project is migrated only on explicit editor confirmation. Keep
// the original bytes and verify that Qt can round-trip every unrelated key.
bool convert_project_metadata(const QString &path, const QByteArray &original,
                              const QMap<QString, QVariant> &updates, QString *error) {
    const auto fail = [&] {
        *error = QObject::tr("Cannot safely convert the project metadata. The original file was kept: %1")
                     .arg(path);
        return false;
    };
    const auto matches = [&](const QString &name) {
        const QFileInfo info(name);
        QFile input(name);
        return info.isFile() && !info.isSymLink() && !info.isJunction() && input.open(QIODevice::ReadOnly) &&
               input.readAll() == original && input.error() == QFileDevice::NoError;
    };
    if (original.isEmpty() || !matches(path))
        return fail();
    QTemporaryDir stage;
    if (!stage.isValid())
        return fail();
    const auto staged = stage.filePath("metadata.ini");
    if (!QFile::copy(path, staged) || !matches(staged) || !atomic_metadata_update(staged, updates, error))
        return fail();
    QSettings before(path, QSettings::IniFormat), after(staged, QSettings::IniFormat);
    for (const auto &key : before.allKeys()) {
        if (!updates.contains(key) && (!after.contains(key) || before.value(key) != after.value(key)))
            return fail();
    }
    if (before.status() != QSettings::NoError || after.status() != QSettings::NoError)
        return fail();
    const auto backup = path + ".v2.bak";
    if (!matches(path) || (!QFileInfo::exists(backup) && !QFile::copy(path, backup)) || !matches(backup))
        return fail();
    QFile prepared(staged);
    QSaveFile output(path);
    if (!prepared.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
        return fail();
    const auto bytes = prepared.readAll();
    if (bytes.isEmpty() || prepared.error() != QFileDevice::NoError || output.write(bytes) != bytes.size() ||
        !matches(path) || !output.commit())
        return fail();
    before.sync();
    return true;
}

class FileFiltersDialog final : public zima::ui::PropertiesSubWindow {
public:
  FileFiltersDialog(const QString &directory,
                    const QMap<QString, QVariant> &policy,
                    const QStringList &global, bool writable, QWidget *parent)
      : PropertiesSubWindow(QObject::tr("File filters"), parent) {
    setObjectName("fileManagerFiltersDialog");
    setProperty("expandBottomTable", true);
    auto *path = new QLabel(QDir::toNativeSeparators(directory), this);
    path->setWordWrap(true);
    content_layout()->addWidget(path);
    inherit_ = new QCheckBox(QObject::tr("Use global filters"), this);
    inherit_->setObjectName("fileManagerInheritGlobalFilters");
    inherit_->setChecked(policy.value("Filters/InheritGlobal", true).toBool());
    inherit_->setEnabled(writable);
    content_layout()->addWidget(inherit_);
    auto *inherited = new QLabel(
        QObject::tr("Global filters: %1").arg(global.join(", ")), this);
    inherited->setWordWrap(true);
    content_layout()->addWidget(inherited);
    auto *label = new QLabel(QObject::tr("Hidden names and patterns"), this);
    content_layout()->addWidget(label);
    patterns_ = new QPlainTextEdit(
        file_pattern_list(policy.value("Filters/Hide")).join('\n'), this);
    patterns_->setObjectName("fileManagerHiddenPatterns");
    patterns_->setReadOnly(!writable);
    patterns_->setToolTip(
        QObject::tr("One name or wildcard pattern per line. Matches files and "
                    "folders, without case sensitivity."));
    content_layout()->addWidget(patterns_, 1);
    label->setBuddy(patterns_);
    buttons()->button(QDialogButtonBox::Ok)->setEnabled(writable);
    set_initial_size({650, 450});
  }
  std::function<void(QStringList, bool)> saved;

protected:
  bool submit() override {
    QStringList hidden;
    for (const auto &pattern : patterns_->toPlainText().split('\n'))
      if (!pattern.trimmed().isEmpty() && !hidden.contains(pattern.trimmed()))
        hidden << pattern.trimmed();
    if (saved)
      saved(hidden, inherit_->isChecked());
    return true;
  }

private:
  QCheckBox *inherit_{};
  QPlainTextEdit *patterns_{};
};

class ProjectEditor final : public zima::ui::PropertiesSubWindow {
public:
  ProjectEditor(ProjectValues values, const QString &directory,
                const ApplicationSettings &settings, QWidget *parent)
      : PropertiesSubWindow(QObject::tr("Projektový přehled"), parent),
        values_(std::move(values)), directory_(directory), settings_(settings) {
    setObjectName("fileManagerProjectEditor");
    if(values_.convert){
        auto* notice=new QLabel(QObject::tr("OK converts metadata from version 2 to 3 and keeps a backup in 0000-index/metadata.ini.v2.bak. The original HTML and images are preserved."),this);
        notice->setObjectName("projectConversionNotice");
        notice->setWordWrap(true);
        content_layout()->addWidget(notice);
    }
    auto *form = new QFormLayout;
    number_ = new QLineEdit(values_.number, this);
    title_ = new QLineEdit(values_.title, this);
    title_->setObjectName("projectTitle");
    customer_ = new QLineEdit(values_.customer, this);
    description_ = new QPlainTextEdit(values_.description, this);
    description_->setMaximumHeight(100);
    preview_ = new QLineEdit(values_.preview, this);
    logo_ = new QLineEdit(values_.logo, this);
    const auto image_row = [&](QLineEdit *edit) {
      auto *row = new QWidget(this);
      auto *layout = new QHBoxLayout(row);
      layout->setContentsMargins(0, 0, 0, 0);
      layout->addWidget(edit, 1);
      auto *browse = new QPushButton(QObject::tr("Procházet…"), row);
      layout->addWidget(browse);
      connect(browse, &QPushButton::clicked, this,
              [this, edit] {
                const QString path=open_file(this,QObject::tr("Vybrat obrázek"),directory_,QObject::tr("Obrázky (*.svg *.png *.jpg *.jpeg *.webp)"),settings_.translations);
                if(!path.isEmpty())
                  edit->setText(path);
              });
      return row;
    };
    form->addRow(QObject::tr("Číslo projektu"), number_);
    form->addRow(QObject::tr("Název projektu"), title_);
    form->addRow(QObject::tr("Zákazník"), customer_);
    form->addRow(QObject::tr("Popis"), description_);
    form->addRow(QObject::tr("Hlavní obrázek"), image_row(preview_));
    form->addRow(QObject::tr("Logo projektu"), image_row(logo_));
    content_=overview_content(this,values_.content);
    form->addRow(QObject::tr("Overview content"),content_);
    if(values_.editable_overview||!localized_index_file(directory,settings.language).isEmpty()||legacy_project(directory)){
        editable_=new QCheckBox(QObject::tr("Show the editable overview instead of the HTML page"),this);
        editable_->setObjectName("projectEditableOverview");
        editable_->setChecked(values_.editable_overview);
        connect(content_,&QComboBox::activated,this,[this]{editable_->setChecked(true);});
        form->addRow(editable_);
    }
    content_layout()->addLayout(form);
    set_initial_size({680, 0});
  }
  std::function<bool(const ProjectValues&)> save;
protected:
    bool submit()override{
        if(title_->text().trimmed().isEmpty()){QMessageBox::warning(this,QObject::tr("Projektový přehled"),QObject::tr("Zadejte název projektu."));return false;}
        values_={number_->text().trimmed(),title_->text().trimmed(),customer_->text().trimmed(),description_->toPlainText().trimmed(),preview_->text().trimmed(),logo_->text().trimmed(),values_.convert,editable_&&editable_->isChecked(),content_->currentData().toString()};
        return !save||save(values_);
    }
private:
    QCheckBox* editable_{};
    QComboBox* content_{};
    ProjectValues values_;QString directory_;ApplicationSettings settings_;QLineEdit *number_{},*title_{},*customer_{},*preview_{},*logo_{};QPlainTextEdit* description_{};
};

struct DirectoryParameterValues {
    QString id;
    QMap<QString,QString> labels;
    bool operator==(const DirectoryParameterValues&) const = default;
};

struct DirectoryValues {
    QMap<QString,QString> labels;
    bool subdirectories_as_parts{true};
    bool auto_index{true};
    QString content;
    bool prevent_removal{};
    bool prevent_parameter_edit{};
    DirectoryBrandingMode branding{DirectoryBrandingMode::None};
    QString logo;
    QVector<DirectoryParameterValues> parameters;
    QStringList include_parameters,include_thumbnails;
    bool operator==(const DirectoryValues&) const = default;
};

class DirectoryParametersPage final : public QWidget {
    enum Column { Order, Indicator, Id, FirstLabel };
    QTableWidget* table_;
    QPushButton *up_, *down_;
    QPersistentModelIndex selected_;

    int prompt() const { return table_->rowCount()-1; }

    void update_moves() {
        up_->setEnabled(selected_.row()>0);
        down_->setEnabled(selected_.isValid() && selected_.row()+1<prompt());
    }

    void select_row(int row) {
        const auto check=[this](int i) {return table_->cellWidget(i,Order)->findChild<QCheckBox*>();};
        if(selected_.isValid())check(selected_.row())->setChecked(false);
        selected_=table_->model()->index(row,Order);
        if(selected_.isValid())check(row)->setChecked(true);
        update_moves();
    }

    void move_row(int delta) {
        const int from=selected_.row(), to=from+delta;
        if(from<0 || to<0 || to>=prompt())return;
        const QSignalBlocker block(table_);
        for(int column=Id;column<table_->columnCount();++column) {
            auto* item=table_->takeItem(from,column);
            table_->setItem(from,column,table_->takeItem(to,column));
            table_->setItem(to,column,item);
        }
        select_row(to);
        table_->setCurrentCell(to,Id);
        table_->scrollToItem(table_->item(to,Id));
    }

    void append_prompt() {
        const QSignalBlocker block(table_);
        const int row=table_->rowCount();
        table_->insertRow(row);
        table_->setVerticalHeaderItem(row,new QTableWidgetItem(QString{}));
        auto* entry=ui::build_reference_row_indicator({});
        auto* arrow=entry->findChild<QLabel*>();
        arrow->setToolTip(QObject::tr("Add row"));
        arrow->setAccessibleName(arrow->toolTip());
        table_->setCellWidget(row,Indicator,ui::centered_cell_widget(entry));
        for(int column=Id;column<table_->columnCount();++column) {
            auto* item=new ui::ReferenceCellItem;
            item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable|Qt::ItemIsEditable);
            table_->setItem(row,column,item);
        }
        update_moves();
    }

    void promote_prompt() {
        const int row=prompt();
        const QSignalBlocker block(table_);
        delete table_->takeVerticalHeaderItem(row); // Restore the automatic row number.
        const QPersistentModelIndex index(table_->model()->index(row,Order));
        auto* check=new QCheckBox;
        check->setToolTip(QObject::tr("Vybrat položku pro změnu pořadí"));
        check->setAccessibleName(check->toolTip());
        connect(check,&QCheckBox::clicked,this,[this,index](bool on){select_row(on?index.row():-1);});
        table_->setCellWidget(row,Order,ui::centered_cell_widget(check));
        auto* entry=ui::build_reference_row_indicator([this,index]{
            if(!index.isValid())return;
            table_->removeRow(index.row());
            update_moves();
        });
        ui::set_reference_row_populated(entry,true);
        auto* remove=entry->findChild<QPushButton*>();
        remove->setToolTip(QObject::tr("Remove row"));
        remove->setAccessibleName(remove->toolTip());
        table_->setCellWidget(row,Indicator,ui::centered_cell_widget(entry));
        for(int column=Id;column<table_->columnCount();++column)
            static_cast<ui::ReferenceCellItem*>(table_->item(row,column))->set_reference({});
        append_prompt();
    }

public:
    DirectoryParametersPage(QSettings& metadata,QWidget* parent) : QWidget(parent) {
        auto* layout=new QVBoxLayout(this);
        table_=new QTableWidget(this);
        table_->setObjectName("fileManagerDirectoryParameters");
        QStringList headings{QString{},QString{},QObject::tr("ID")};
        for(const auto& language:directory_label_languages)headings<<language.toUpper();
        table_->setColumnCount(headings.size());
        table_->setHorizontalHeaderLabels(headings);
        auto* header=table_->horizontalHeader();
        header->setSectionResizeMode(QHeaderView::Stretch);
        for(int col:{Order,Indicator}) {
            header->setSectionResizeMode(col,QHeaderView::Fixed);
            table_->setColumnWidth(col,34);
        }
        table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        table_->verticalHeader()->setDefaultSectionSize(std::max(34,table_->fontMetrics().height()+10));
        table_->setSelectionMode(QAbstractItemView::NoSelection);
        table_->setEditTriggers(QAbstractItemView::EditKeyPressed|QAbstractItemView::AnyKeyPressed);
        ui::install_reference_cell_delegate(table_);
        layout->addWidget(table_,1);
        auto* actions=new QHBoxLayout;
        actions->addStretch();
        up_=new QPushButton(ui::reference_arrow_icon(Qt::UpArrow),QObject::tr("Nahoru"),this);
        down_=new QPushButton(ui::reference_arrow_icon(Qt::DownArrow),QObject::tr("Dolů"),this);
        up_->setObjectName("fileManagerDirectoryParameterUp");
        down_->setObjectName("fileManagerDirectoryParameterDown");
        actions->addWidget(up_);
        actions->addWidget(down_);
        layout->addLayout(actions);
        connect(up_,&QPushButton::clicked,this,[this]{move_row(-1);});
        connect(down_,&QPushButton::clicked,this,[this]{move_row(1);});
        append_prompt();
        merge(metadata,metadata_parameter_ids(metadata),false);
        connect(table_,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(row==prompt() && column==Indicator)column=Id;
            if(column<Id)return;
            table_->setCurrentCell(row,column);
            table_->editItem(table_->item(row,column));
        });
        connect(table_,&QTableWidget::itemChanged,this,[this](QTableWidgetItem* item){
            if(item->row()==prompt() && !item->text().trimmed().isEmpty())promote_prompt();
        });
    }

    void merge(QSettings& data,const QStringList& ids,bool match_existing=true) {
        const QSignalBlocker block(table_);
        for(const auto& id:ids) {
            int row=0;
            if(match_existing)while(row<prompt() && table_->item(row,Id)->text().compare(id,Qt::CaseInsensitive)!=0)++row;
            else row=prompt();
            if(row==prompt()) {
                table_->item(row,Id)->setText(id);
                promote_prompt();
            }
            int column=FirstLabel;
            for(const auto& lang:directory_label_languages) {
                const auto key=QStringLiteral("Parameters/%1/Label/%2").arg(id,lang);
                if(!match_existing || data.contains(key))table_->item(row,column)->setText(metadata_string(data,key));
                ++column;
            }
        }
    }

    QVector<DirectoryParameterValues> values() const {
        QVector<DirectoryParameterValues> result;
        for(int row=0;row<prompt();++row) {
            DirectoryParameterValues parameter;
            parameter.id=table_->item(row,Id)->text().trimmed();
            int column=FirstLabel;
            for(const auto& lang:directory_label_languages)
                parameter.labels.insert(lang,table_->item(row,column++)->text().trimmed());
            result.push_back(std::move(parameter));
        }
        return result;
    }
};

class DirectoryIncludeEditor final : public QWidget {
public:
    DirectoryIncludeEditor(const QString& directory,const QStringList& links,const ApplicationSettings& settings,QWidget* parent)
        :QWidget(parent),directory_(directory){
        setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
        auto* layout=new QVBoxLayout(this);layout->setContentsMargins(0,0,0,0);layout->setSpacing(4);
        auto* row=new QHBoxLayout;paths_=new QPlainTextEdit(this);paths_->document()->setDocumentMargin(2);paths_->setLineWrapMode(QPlainTextEdit::NoWrap);paths_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);paths_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);paths_->setPlainText(links.join('\n'));paths_->setFixedHeight(paths_->fontMetrics().lineSpacing()+2*paths_->frameWidth()+qRound(2*paths_->document()->documentMargin()));paths_->setToolTip(QObject::tr("Jeden zdrojový adresář na řádek. Relativní cesty se vztahují k tomuto adresáři."));row->addWidget(paths_,1);
        auto* browse=new QPushButton(QObject::tr("Procházet…"),this);browse->setObjectName("includeBrowse");row->addWidget(browse);
        auto* clear=new QToolButton(this);clear->setObjectName("includeClear");clear->setIcon(resource_icon("delete"));clear->setToolTip(QObject::tr("Zrušit odkazy na zdrojové adresáře"));row->addWidget(clear);layout->addLayout(row);
        resolved_=new QLabel(this);resolved_->setObjectName("includeResolved");resolved_->setTextFormat(Qt::PlainText);resolved_->setWordWrap(true);layout->addWidget(resolved_);
        connect(clear,&QToolButton::clicked,paths_,&QPlainTextEdit::clear);
        connect(browse,&QPushButton::clicked,this,[this,settings]{const auto selected=choose_directory(this,QObject::tr("Vybrat zdrojový adresář"),directory_,settings.translations);if(selected.isEmpty())return;auto links=paths();const auto relative=QDir(directory_).relativeFilePath(selected);if(!links.contains(relative))links.push_back(relative);paths_->setPlainText(links.join('\n'));});
        connect(paths_,&QPlainTextEdit::textChanged,this,[this,clear]{QStringList resolved;for(const auto& link:paths())resolved.push_back(QDir::toNativeSeparators(include_directory_path(directory_,link)));resolved_->setText(resolved.join('\n'));resolved_->setVisible(!resolved.isEmpty());clear->setEnabled(!paths().isEmpty());});
        emit paths_->textChanged();
    }
    QStringList paths()const{QStringList result;for(const auto& line:paths_->toPlainText().split('\n')){const auto path=line.trimmed();if(!path.isEmpty())result.push_back(QDir(directory_).relativeFilePath(include_directory_path(directory_,path)));}result.removeDuplicates();return result;}
    void set_paths(const QStringList& paths){paths_->setPlainText(paths.join('\n'));}
private:
    QString directory_;QPlainTextEdit* paths_{};QLabel* resolved_{};
};

// Match the Engineering project HTML, including an existing language-specific image.
const QStringList sheet_extensions{"jpg","jpeg","png","gif"};
QString directory_image(const QDir& index,const QString& language) {
    for(const auto& stem:{"01_"+language,QStringLiteral("01")})
        for(const auto& ext:sheet_extensions) {
            const auto path=index.filePath(stem+"."+ext);
            if(QFileInfo(path).isFile())return path;
        }
    return {};
}

// Keep old artwork recoverable until the whole Properties edit is saved.
// In particular, a previous 01.jpg would mask a newly selected 01.png.
class DirectoryArtwork {
    QDir index_;
    std::unique_ptr<QTemporaryDir> stage_;
    QStringList installed_;
    QMap<QString,QString> originals_;
public:
    explicit DirectoryArtwork(const QString& index) : index_(index) {}
    ~DirectoryArtwork() {
        for(const auto& path:installed_)QFile::remove(path);
        for(auto it=originals_.cbegin();it!=originals_.cend();++it)
            if(!QFile::rename(it.value(),it.key()))stage_->setAutoRemove(false);
    }
    void commit() { installed_.clear();originals_.clear(); }
    bool install(const QString& source,const QString& stem,bool photo) {
        const QFileInfo file(source);
        const auto suffix=file.suffix().toLower();
        const auto name=stem+"."+suffix;
        const auto target=index_.filePath(name);
        if(!file.isFile() || file.isSymLink() || file.isJunction() || !safe_index_target(target))return false;
        if(!photo && file==QFileInfo(target))return true;
        if(!stage_)stage_=std::make_unique<QTemporaryDir>(index_.filePath(".artwork-XXXXXX"));
        if(!stage_->isValid())return false;
        const auto staged=stage_->filePath("new-"+name);
        if(!QFile::copy(source,staged))return false;
        if(photo ? project_image_preview(staged,{320,240}).isNull() : !QImageReader(staged).canRead())return false;
        const auto formats=photo?sheet_extensions:QStringList{suffix};
        for(const auto& ext:formats) {
            const auto path=index_.filePath(stem+"."+ext);
            if(!safe_index_target(path))return false;
            if(!QFileInfo::exists(path))continue;
            const auto previous=stage_->filePath(QFileInfo(path).fileName());
            if(!QFile::rename(path,previous))return false;
            originals_.insert(path,previous);
        }
        if(!QFile::rename(staged,target))return false;
        installed_.append(target);
        return true;
    }
};

class DirectoryEditor final : public zima::ui::PropertiesSubWindow {
public:
    DirectoryEditor(const QString& directory,const ApplicationSettings& settings,bool editable,bool protection_editable,QWidget* parent)
        :PropertiesSubWindow(QObject::tr("Vlastnosti adresáře"),parent),metadata_editable_(editable),directory_(directory),settings_(settings){
        setObjectName("fileManagerDirectoryEditor");setProperty("expandBottomTable",true);
        QSettings metadata(metadata_path(directory_),QSettings::IniFormat);
        auto* location=new QLineEdit(QDir::toNativeSeparators(directory_),this);location->setObjectName("fileManagerDirectoryPath");location->setReadOnly(true);location->setCursorPosition(0);location->setToolTip(location->text());
        auto* location_form=new QFormLayout;location_form->addRow(QObject::tr("Adresář"),location);content_layout()->addLayout(location_form);
        auto* template_row=new QHBoxLayout;auto* templates=new QComboBox(this);templates->setObjectName("fileManagerMetadataTemplate");
        const auto template_path=settings_.resolved_paths.value("MetadataPrototypes");
        if(!template_path.isEmpty())for(const auto& file:QDir(template_path).entryInfoList({"*.ini"},QDir::Files|QDir::NoSymLinks,QDir::Name)) {
            QSettings data(file.absoluteFilePath(),QSettings::IniFormat);
            const auto label=data.contains("Template/Label/"+settings_.language)?metadata_string(data,"Template/Label/"+settings_.language):metadata_string(data,"Directory/Label/"+settings_.language);
            templates->addItem(label.isEmpty()?file.completeBaseName():label,file.absoluteFilePath());
        }
        auto* load=new QPushButton(QObject::tr("Load metadata template"),this);load->setObjectName("fileManagerLoadMetadataTemplate");load->setEnabled(templates->count()>0);
        template_row->addWidget(templates,1);template_row->addWidget(load);content_layout()->addLayout(template_row);
        connect(load,&QPushButton::clicked,this,[this,templates]{load_template(templates->currentData().toString());});
        auto* tabs=new QTabWidget(this);tabs->setObjectName("fileManagerDirectoryPropertiesTabs");
        auto* general=new QWidget(tabs);auto* general_form=new QFormLayout(general);general_form->setFormAlignment(Qt::AlignTop);
        for(const auto& language:directory_label_languages){
            auto* edit=new QLineEdit(metadata_string(metadata,QStringLiteral("Directory/Label/%1").arg(language)),general);edit->setObjectName(QStringLiteral("fileManagerDirectoryLabel_%1").arg(language));labels_.insert(language,edit);general_form->addRow(language.toUpper(),edit);
        }
        subdirectories_=new QCheckBox(QObject::tr("Zobrazovat podadresáře v záložce Soubory"),general);subdirectories_->setObjectName("fileManagerDirectorySubdirectories");subdirectories_->setChecked(metadata.value("Directory/SubdirectoriesAsParts",true).toBool());general_form->addRow(subdirectories_);
        auto_index_=new QCheckBox(QObject::tr("Vytvořit automatický přehled, když chybí HTML"),general);auto_index_->setObjectName("fileManagerDirectoryAutoIndex");auto_index_->setChecked(metadata.value("Directory/AutoIndex",true).toBool());general_form->addRow(auto_index_);
        content_=overview_content(general,metadata.value("Directory/OverviewContent").toString());
        general_form->addRow(QObject::tr("Overview content"),content_);
        connect(auto_index_,&QCheckBox::toggled,content_,&QComboBox::setEnabled);
        content_->setEnabled(auto_index_->isChecked());
        prevent_removal_=new QCheckBox(QObject::tr("Chránit obsah adresáře před smazáním a přesunutím"),general);prevent_removal_->setObjectName("fileManagerDirectoryPreventRemoval");prevent_removal_->setChecked(metadata.value("Directory/PreventRemoval",false).toBool());general_form->addRow(prevent_removal_);
        prevent_parameter_edit_=new QCheckBox(QObject::tr("Zakázat úpravy parametrů"),general);prevent_parameter_edit_->setObjectName("fileManagerDirectoryPreventParameterEdit");prevent_parameter_edit_->setChecked(metadata.value("Directory/PreventParameterEdit",false).toBool());prevent_parameter_edit_->setToolTip(QObject::tr("Ochrana úprav parametrů platí také pro podadresáře."));general_form->addRow(prevent_parameter_edit_);
        include_parameters_=new DirectoryIncludeEditor(directory_,metadata.value("Directory/IncludeParameters").toStringList(),settings_,general);include_parameters_->setObjectName("fileManagerIncludeParameters");general_form->addRow(QObject::tr("Parametry ze zdrojových adresářů"),include_parameters_);
        include_thumbnails_=new DirectoryIncludeEditor(directory_,metadata.value("Directory/IncludeThumbnails").toStringList(),settings_,general);include_thumbnails_->setObjectName("fileManagerIncludeThumbnails");general_form->addRow(QObject::tr("Náhledy ze zdrojových adresářů"),include_thumbnails_);tabs->addTab(general,QObject::tr("Obecné"));

        auto* appearance=new QWidget(tabs);auto* appearance_form=new QFormLayout(appearance);
        branding_=new QComboBox(appearance);branding_->setObjectName("fileManagerDirectoryLogoMode");branding_->addItem(QObject::tr("Bez loga"),static_cast<int>(DirectoryBrandingMode::None));branding_->addItem(QObject::tr("Pouze logo"),static_cast<int>(DirectoryBrandingMode::LogoOnly));branding_->addItem(QObject::tr("Logo a název"),static_cast<int>(DirectoryBrandingMode::LogoWithText));
        const auto current_branding=directory_branding(directory_);branding_->setCurrentIndex(branding_->findData(static_cast<int>(current_branding.mode)));appearance_form->addRow(QObject::tr("Zobrazení"),branding_);
        auto* logo_row=new QWidget(appearance);auto* logo_layout=new QHBoxLayout(logo_row);logo_layout->setContentsMargins(0,0,0,0);logo_=new QLineEdit(current_branding.path,logo_row);logo_->setObjectName("fileManagerDirectoryLogo");logo_layout->addWidget(logo_,1);auto* browse=new QPushButton(QObject::tr("Procházet…"),logo_row);browse->setObjectName("fileManagerDirectoryLogoBrowse");logo_layout->addWidget(browse);appearance_form->addRow(QObject::tr("Soubor loga"),logo_row);
        connect(browse,&QPushButton::clicked,this,[this]{const QString selected=open_file(this,QObject::tr("Vybrat logo"),directory_,QObject::tr("Loga (*.svg *.png)"),settings_.translations);if(!selected.isEmpty())logo_->setText(selected);});
        appearance_form->setFormAlignment(Qt::AlignTop);
        logo_preview_=new QLabel(appearance);
        logo_preview_->setObjectName("fileManagerDirectoryLogoPreview");
        logo_preview_->setFixedHeight(46);
        logo_preview_->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        appearance_form->addRow(QString{},logo_preview_);
        const auto update_logo=[this,browse]{
            const bool enabled=branding_->currentData().toInt()!=static_cast<int>(DirectoryBrandingMode::None);
            logo_->setEnabled(enabled);
            browse->setEnabled(enabled);
            show_logo();
        };
        connect(logo_,&QLineEdit::textChanged,this,update_logo);
        connect(branding_,&QComboBox::currentIndexChanged,this,update_logo);
        update_logo();

        const QDir index(QDir(directory_).filePath("0000-index"));
        const auto thumbnails=index.filePath("thumbnails");
        const auto current=directory_image(index,settings_.language);
        auto* image_row=new QHBoxLayout;
        auto* image=new QLineEdit(current,appearance);
        image->setObjectName("fileManagerDirectoryPreview");
        image->setReadOnly(true);
        image->setToolTip(current);
        auto* pick=new QPushButton(QObject::tr("Procházet…"),appearance);
        pick->setObjectName("fileManagerDirectoryPreviewBrowse");
        image_row->addWidget(image,1);
        image_row->addWidget(pick);
        appearance_form->addRow(QObject::tr("Hlavní obrázek"),image_row);
        image_preview_=new QLabel(appearance);
        image_preview_->setObjectName("fileManagerDirectoryImagePreview");
        image_preview_->setAlignment(Qt::AlignLeft|Qt::AlignVCenter);
        image_preview_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Expanding);
        image_preview_->setMinimumHeight(140);
        appearance_form->addRow(QString{},image_preview_);
        tabs->addTab(appearance,QObject::tr("Vzhled"));
        connect(tabs,&QTabWidget::currentChanged,this,[this,tabs,appearance,current]{
            if(tabs->currentWidget()==appearance && !current.isEmpty() && image_data_.isNull())
                show_image(current);
        });
        connect(pick,&QPushButton::clicked,this,[this,index,thumbnails,image]{
            const auto start=QFileInfo(thumbnails).isDir()?thumbnails:index.exists()?index.path():directory_;
            const auto selected=open_project_image(this,start,settings_.translations);
            if(selected.isEmpty())return;
            if(!show_image(selected)) {
                show_submission_error(QObject::tr("Choose a valid JPEG, PNG or GIF image."));
                return;
            }
            show_submission_error({});
            selected_image_=selected;
            image->setText(selected);
            image->setToolTip(selected);
        });

        parameters_=new DirectoryParametersPage(metadata,tabs);
        tabs->addTab(parameters_,QObject::tr("Parametry"));
        content_layout()->addWidget(tabs);
        initial_=values();
        if(!editable) {
            templates->setEnabled(false);load->setEnabled(false);
            for(auto* child:general->findChildren<QWidget*>(QString{},Qt::FindDirectChildrenOnly))child->setEnabled(false);
            appearance->setEnabled(false);parameters_->setEnabled(false);
            prevent_removal_->setEnabled(protection_editable);
            auto* notice=new QLabel(QObject::tr("The folder is protected. Unlock it before editing metadata."),this);
            notice->setObjectName("fileManagerMetadataProtectionNotice");notice->setWordWrap(true);content_layout()->addWidget(notice);
        }
        set_initial_size({900,0});
    }
    std::function<QString(const DirectoryValues&,bool,const QString&)> save;
protected:
    bool submit() override {
        // Commit an in-place cell editor even on middle-button confirmation.
        if(auto* focus=QApplication::focusWidget();focus && parameters_->isAncestorOf(focus))focus->clearFocus();
        const auto result=values();
        const bool changed=metadata_editable_ && result!=initial_;
        if(changed) {
            for(const auto& entry:{std::pair{QStringLiteral("Directory/IncludeParameters"),result.include_parameters},
                                   std::pair{QStringLiteral("Directory/IncludeThumbnails"),result.include_thumbnails}}) {
                const auto included=directory_includes(directory_,entry.first,&entry.second);
                if(!included.error.isEmpty()){show_submission_error(included.error);return false;}
            }
            QSet<QString> ids;
            const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_.-]+$"));
            for(const auto& parameter:result.parameters) {
                if(!valid.match(parameter.id).hasMatch()) {
                    show_submission_error(QObject::tr("ID parametru smí obsahovat pouze písmena bez diakritiky, číslice, tečku, pomlčku a podtržítko."));
                    return false;
                }
                const auto normalized=parameter.id.toCaseFolded();
                if(ids.contains(normalized)) {
                    show_submission_error(QObject::tr("ID parametrů musí být jedinečná."));
                    return false;
                }
                ids.insert(normalized);
            }
            if(result.branding!=DirectoryBrandingMode::None && (!QFileInfo(result.logo).isFile() ||
                    !QStringList{"svg","png"}.contains(QFileInfo(result.logo).suffix().toLower()))) {
                show_submission_error(QObject::tr("Vyberte existující logo ve formátu SVG nebo PNG."));
                return false;
            }
        }
        const auto error=save(result,changed,selected_image_);
        if(!error.isEmpty()){show_submission_error(error);return false;}
        return true;
    }
    void changeEvent(QEvent* event) override {
        PropertiesSubWindow::changeEvent(event);
        if(logo_preview_ && event->type()==QEvent::PaletteChange)show_logo();
    }
    bool eventFilter(QObject* object,QEvent* event) override {
        if(object==image_preview_ && event->type()==QEvent::Resize)fit_image();
        return PropertiesSubWindow::eventFilter(object,event);
    }
private:
    bool metadata_editable_{};
    QLabel *logo_preview_{},*image_preview_{};
    QString selected_image_;
    QImage image_data_;
    void show_logo() {
        const auto mode=static_cast<DirectoryBrandingMode>(branding_->currentData().toInt());
        const auto path=logo_->text().trimmed();
        if(mode==DirectoryBrandingMode::None || path.isEmpty() || !QFileInfo(path).isFile())
            logo_preview_->clear();
        else logo_preview_->setPixmap(branding_pixmap(path,{200,42},palette(),devicePixelRatioF(),
                                                     mode==DirectoryBrandingMode::LogoWithText));
    }
    void fit_image() {
        if(image_data_.isNull())return;
        const auto ratio=image_preview_->devicePixelRatioF();
        const auto size=image_preview_->contentsRect().size()*ratio;
        if(size.isEmpty())return;
        auto pixmap=QPixmap::fromImage(image_data_.scaled(size,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        pixmap.setDevicePixelRatio(ratio);
        image_preview_->setPixmap(pixmap);
    }
    bool show_image(const QString& path) {
        auto image=project_image_preview(path,{1600,1200});
        if(image.isNull())return false;
        image_data_=std::move(image);
        fit_image();
        return true;
    }
    DirectoryValues values() const {
        DirectoryValues result;
        result.prevent_removal=prevent_removal_->isChecked();
        if(!metadata_editable_)return result;
        for(auto it=labels_.cbegin();it!=labels_.cend();++it)result.labels.insert(it.key(),it.value()->text().trimmed());
        result.subdirectories_as_parts=subdirectories_->isChecked();
        result.auto_index=auto_index_->isChecked();
        result.content=content_->currentData().toString();
        result.prevent_parameter_edit=prevent_parameter_edit_->isChecked();
        result.branding=static_cast<DirectoryBrandingMode>(branding_->currentData().toInt());
        result.logo=logo_->text().trimmed();
        result.include_parameters=include_parameters_->paths();
        result.include_thumbnails=include_thumbnails_->paths();
        result.parameters=parameters_->values();
        return result;
    }
    void load_template(const QString& path) {
        if(!metadata_editable_)return;
        QSettings data(path,QSettings::IniFormat);
        const auto ids=metadata_parameter_ids(data);QSet<QString> seen;
        const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9_.-]+$"));
        for(const auto& id:ids)if(!valid.match(id).hasMatch()||seen.contains(id.toCaseFolded())) {
            show_submission_error(QObject::tr("The metadata template is invalid."));return;
        }else seen.insert(id.toCaseFolded());
        if(data.status()!=QSettings::NoError||!QFileInfo(path).isFile()) {
            show_submission_error(QObject::tr("The metadata template is invalid."));return;
        }
        for(auto it=labels_.cbegin();it!=labels_.cend();++it)if(data.contains("Directory/Label/"+it.key()))
            it.value()->setText(metadata_string(data,"Directory/Label/"+it.key()));
        for(const auto& [key,box]:{std::pair{"Directory/SubdirectoriesAsParts",subdirectories_},
            std::pair{"Directory/AutoIndex",auto_index_},std::pair{"Directory/PreventRemoval",prevent_removal_},
            std::pair{"Directory/PreventParameterEdit",prevent_parameter_edit_}})if(data.contains(key))box->setChecked(data.value(key).toBool());
        const int content=content_->findData(data.value("Directory/OverviewContent"));
        if(content>=0)content_->setCurrentIndex(content);
        // Only the definitions are imported, never file values or the directory identity.
        parameters_->merge(data,ids);
        for(const auto& [key,editor]:{std::pair{"Directory/IncludeParameters",include_parameters_},std::pair{"Directory/IncludeThumbnails",include_thumbnails_}})
            if(data.contains(key)) {
                QStringList links;for(const auto& link:data.value(key).toStringList())
                    links.push_back(QDir(directory_).relativeFilePath(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(link)));
                editor->set_paths(links);
            }
        if(data.contains("Directory/LogoMode")) {
            const auto mode=data.value("Directory/LogoMode").toString();
            branding_->setCurrentIndex(mode=="logo"?1:mode=="logo-text"?2:0);
            logo_->setText(QDir(QFileInfo(path).absolutePath()).absoluteFilePath(data.value("Directory/Logo").toString()));
        }
    }
    QString directory_;ApplicationSettings settings_;QMap<QString,QLineEdit*> labels_;QCheckBox *subdirectories_{},*auto_index_{},*prevent_removal_{},*prevent_parameter_edit_{};QComboBox* content_{};QComboBox* branding_{};QLineEdit* logo_{};DirectoryParametersPage* parameters_{};DirectoryValues initial_;DirectoryIncludeEditor *include_parameters_{},*include_thumbnails_{};
};

QString local_entry_thumbnail(const QFileInfo& info,const QString& directory,const QString& language,QSettings* supplied=nullptr){
    const QDir thumbnails(QDir(directory).filePath("0000-index/thumbnails"));
    QSettings local_metadata(metadata_path(directory),QSettings::IniFormat);QSettings& metadata=supplied?*supplied:local_metadata;
    // A same-name drawing displays the Part's current preview, including its
    // configured image, without copying it or loading either native document.
    if(info.suffix().compare("drwz",Qt::CaseInsensitive)==0){
        const QFileInfo part(QDir(directory).filePath(info.completeBaseName()+".prtz"));
        if(part.isFile())if(const auto preview=local_entry_thumbnail(part,directory,language,&metadata);!preview.isEmpty())return preview;
    }
    const QString configured=metadata.value("Files/"+info.fileName()+"/Thumbnail",metadata.value("Files/"+logical_file_id(info)+"/Thumbnail")).toString();
    if(!configured.isEmpty()){const QString candidate=QDir(directory).filePath(configured);if(QFileInfo(candidate).isFile())return candidate;}
    if(QFileInfo::exists(document_thumbnail_path(info.absoluteFilePath())))return document_thumbnail_path(info.absoluteFilePath());
    for(const auto& suffix:{"svg","png","jpg","jpeg","webp","gif"}){
        const QString candidate=thumbnails.filePath(logical_file_id(info)+QLatin1Char('.')+suffix);if(QFileInfo(candidate).isFile())return candidate;
        // Parts strips the foreign format extension when matching previews.
        for(const auto& folder:{QDir(directory),thumbnails}){const QString fallback=folder.filePath(info.completeBaseName()+QLatin1Char('.')+suffix);if(QFileInfo(fallback).isFile()&&fallback!=info.absoluteFilePath())return fallback;}
    }
    if(info.isDir())return first_existing_image(info.absoluteFilePath(),{},language,{"01"});
    if(QStringList{"png","jpg","jpeg","webp","gif","svg"}.contains(info.suffix().toLower()))return info.absoluteFilePath();
    return {};
}

QString entry_thumbnail(const QFileInfo& info,const QString& directory,const QString& language,QSettings* supplied=nullptr,const QStringList* sources=nullptr){
    if(const auto local=local_entry_thumbnail(info,directory,language,supplied);!local.isEmpty())return local;
    const auto included=sources?DirectoryIncludes{*sources,{}}:directory_includes(directory,"Directory/IncludeThumbnails");
    for(int index=1;index<included.directories.size();++index){
        const auto& source=included.directories[index];
        if(const auto image=local_entry_thumbnail(QFileInfo(QDir(source).filePath(info.fileName())),source,language);!image.isEmpty())return image;
        if(const auto image=local_entry_thumbnail(QFileInfo(QDir(source).filePath(info.completeBaseName()+".prtz")),source,language);!image.isEmpty())return image;
    }
    return {};
}

QIcon entry_icon(const QFileInfo& info,const QString& directory,int size,const QString& language,bool search_thumbnail=true) {
    if(search_thumbnail)if(const QString thumbnail=entry_thumbnail(info,directory,language);!thumbnail.isEmpty())return QIcon(thumbnail);
    const QDir thumbnails(QDir(directory).filePath(QStringLiteral("0000-index/thumbnails")));
    const QString stem=logical_file_id(info);
    if(info.isDir())for(const auto& suffix:{QStringLiteral("svg"),QStringLiteral("png"),QStringLiteral("jpg"),QStringLiteral("jpeg"),QStringLiteral("webp"),QStringLiteral("gif")}){
        const QString candidate=QDir(directory).filePath(stem+QLatin1Char('.')+suffix);if(QFileInfo::exists(candidate))return QIcon(candidate);
    }
    for(const auto& suffix:{QStringLiteral("svg"),QStringLiteral("png"),QStringLiteral("jpg"),QStringLiteral("jpeg"),QStringLiteral("webp"),QStringLiteral("gif")}){
        const QString candidate=thumbnails.filePath(stem+QLatin1Char('.')+suffix);if(QFileInfo::exists(candidate))return QIcon(candidate);
    }
    if(info.isDir()){
        QSettings metadata(metadata_path(info.absoluteFilePath()),QSettings::IniFormat);
        const QString preview=first_existing_image(info.absoluteFilePath(),metadata.value("Project/Preview").toString(),language,{QStringLiteral("01")});if(!preview.isEmpty())return QIcon(preview);
        const auto branding=directory_branding(info.absoluteFilePath());if(!branding.path.isEmpty())return QIcon(branding_pixmap(branding.path,{size,size},QApplication::palette(),0,branding.mode==DirectoryBrandingMode::LogoWithText));
    }
    if(info.suffix().compare("png",Qt::CaseInsensitive)==0||info.suffix().compare("jpg",Qt::CaseInsensitive)==0||
       info.suffix().compare("jpeg",Qt::CaseInsensitive)==0||info.suffix().compare("webp",Qt::CaseInsensitive)==0)return QIcon(info.absoluteFilePath());
    Q_UNUSED(size);
    return QFileIconProvider().icon(info);
}

// No directory-wide queue. Only a visible cell can request a decode. A
// completed job repaints the current viewport, which admits the next request.
class GalleryThumbnails final : public QObject {
  public:
    explicit GalleryThumbnails(QObject *parent) : QObject(parent) {}
    void reset() {
        ++generation_;
        cache_.clear();
    }
    QIcon icon(const QString &path, QWidget *viewport) {
        if (auto *hit = cache_.object(path))
            return *hit;
        if (!viewport->isVisible())
            return resource_icon("template-image");
        const int visible = (1 + viewport->width() / 200) * (1 + viewport->height() / 200);
        if (visible > cache_.maxCost())
            cache_.setMaxCost(visible);
        const auto key = QString::number(generation_) + '/' + path;
        if (pending_.size() < 2 && !pending_.contains(key)) {
            pending_.insert(key);
            auto *watcher = new QFutureWatcher<QImage>(this);
            connect(watcher, &QFutureWatcher<QImage>::finished, this,
                    [this, watcher, key, path, version = generation_, view = QPointer<QWidget>(viewport)] {
                        pending_.remove(key);
                        if (version == generation_) {
                            const auto image = watcher->result();
                            cache_.insert(path, new QIcon(image.isNull() ? resource_icon("template-image")
                                                                         : QIcon(QPixmap::fromImage(image))));
                        }
                        watcher->deleteLater();
                        if (view)
                            view->update();
                        if (otherView && otherView != view)
                            otherView->update();
                    });
            QPromise<QImage> promise;
            watcher->setFuture(promise.future());
            QThreadPool::globalInstance()->start([path, promise = std::move(promise)]() mutable {
                promise.start();
                QImageReader reader(path);
                reader.setAutoTransform(true);
                const auto size = reader.size();
                if (size.width() > 320 || size.height() > 320)
                    reader.setScaledSize(size.scaled(320, 320, Qt::KeepAspectRatio));
                auto image = reader.read();
                if (image.width() > 320 || image.height() > 320)
                    image = image.scaled(320, 320, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                promise.addResult(std::move(image));
                promise.finish();
            });
        }
        otherView = viewport;
        return resource_icon("template-image");
    }

  private:
    QPointer<QWidget> otherView;
    // Keep at least a full viewport on large displays to prevent eviction
    // and repaint loops while traversing the visible cells.
    QCache<QString, QIcon> cache_{96};
    QSet<QString> pending_;
    quint64 generation_{};
};

class OverviewTileDelegate final : public QStyledItemDelegate {
public:
    OverviewTileDelegate(QListWidget* view,GalleryThumbnails* gallery):QStyledItemDelegate(view),gallery_(gallery),view_(view){}
    void reset(){gallery_->reset();}
    QSize sizeHint(const QStyleOptionViewItem&,const QModelIndex&)const override{return view_->gridSize()-QSize(16,16);}
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        painter->save();const QRect card=option.rect.adjusted(2,2,-2,-2);
        const bool highlighted=option.state&(QStyle::State_Selected|QStyle::State_MouseOver);
        painter->setPen(option.palette.color(highlighted?QPalette::Highlight:QPalette::Mid));
        painter->setBrush(option.palette.brush(highlighted?QPalette::Highlight:QPalette::AlternateBase));painter->drawRoundedRect(card,5,5);
        painter->setPen(option.palette.color(highlighted?QPalette::HighlightedText:QPalette::Text));QFont font=option.font;font.setBold(true);painter->setFont(font);
        painter->drawText(card.adjusted(10,10,-10,-card.height()+58),Qt::AlignHCenter|Qt::AlignTop|Qt::TextWordWrap,index.data(Qt::DisplayRole).toString());
        const QRect image=card.adjusted(14,66,-14,-14);
        const QIcon icon=index.data(Qt::UserRole+1).toBool()
            ?gallery_->icon(index.data(Qt::UserRole).toString(),view_->viewport())
            :qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        icon.paint(painter,image,Qt::AlignCenter,option.state&QStyle::State_Enabled?QIcon::Normal:QIcon::Disabled);
        if(option.state&QStyle::State_HasFocus){QPen pen(option.palette.color(QPalette::Text));pen.setStyle(Qt::DotLine);painter->setPen(pen);painter->setBrush(Qt::NoBrush);painter->drawRoundedRect(card.adjusted(3,3,-3,-3),3,3);}
        painter->restore();
    }
private:
    GalleryThumbnails* gallery_{};
    QListWidget* view_{};
};

class ImagePreviewDialog final : public zima::ui::PropertiesSubWindow {
public:
    using PropertiesSubWindow::PropertiesSubWindow;
protected:
    bool submit()override{return true;}
};

class FileEntryItem final : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem& other)const override {
        const bool directory=data(0,Qt::UserRole+3).toBool(),other_directory=other.data(0,Qt::UserRole+3).toBool();
        if(directory!=other_directory)return treeWidget()->header()->sortIndicatorOrder()==Qt::AscendingOrder?directory:other_directory;
        if(directory&&treeWidget()->sortColumn()==0)return QString::localeAwareCompare(
            data(0,Qt::UserRole+10).toString(),other.data(0,Qt::UserRole+10).toString())<0;
        return QTreeWidgetItem::operator<(other);
    }
};

class FileTable final : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    std::function<void(const QModelIndex&)> preview_requested;
protected:
    void mouseDoubleClickEvent(QMouseEvent* event)override{
        const auto index=indexAt(event->position().toPoint());auto* item=itemFromIndex(index);
        if(event->button()==Qt::LeftButton&&index.column()==file_preview_column&&item){
            if(preview_requested)preview_requested(index);
            event->accept();return;
        }
        if(event->button()==Qt::LeftButton&&index.column()==0&&item&&!item->parent()){
            QStyleOptionViewItem option;initViewItemOption(&option);option.rect=visualRect(index);option.features|=QStyleOptionViewItem::HasCheckIndicator|QStyleOptionViewItem::HasDecoration|QStyleOptionViewItem::HasDisplay;option.checkState=item->checkState(0);option.icon=item->icon(0);option.decorationSize=iconSize();option.text=item->text(0);
            const auto geometry=file_entry_geometry(option,index,this);
            if(style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&geometry.content,this).contains(event->position().toPoint())){consume_checkbox_release_=true;event->accept();return;}
        }
        QTreeWidget::mouseDoubleClickEvent(event);
    }
    void mousePressEvent(QMouseEvent* event)override{
        if(event->button()==Qt::LeftButton)consume_checkbox_release_=false;
        const auto index=indexAt(event->position().toPoint());auto* item=itemFromIndex(index);
        if(event->button()==Qt::LeftButton&&index.column()==0&&item&&!item->parent()&&item->isSelected()&&selectedItems().size()>1){
            QStyleOptionViewItem option;initViewItemOption(&option);option.rect=visualRect(index);option.features|=QStyleOptionViewItem::HasCheckIndicator|QStyleOptionViewItem::HasDecoration|QStyleOptionViewItem::HasDisplay;option.checkState=item->checkState(0);option.icon=item->icon(0);option.decorationSize=iconSize();option.text=item->text(0);
            const auto geometry=file_entry_geometry(option,index,this);
            if(style()->subElementRect(QStyle::SE_ItemViewItemCheckIndicator,&geometry.content,this).contains(event->position().toPoint())){
                const auto checked=item->checkState(0)==Qt::Checked?Qt::Unchecked:Qt::Checked;QSignalBlocker block(this);for(auto* selected:selectedItems())if(!selected->parent())selected->setCheckState(0,checked);consume_checkbox_release_=true;event->accept();return;
            }
        }
        QTreeWidget::mousePressEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event)override{
        if(event->button()==Qt::LeftButton&&consume_checkbox_release_){
            // The group was toggled on press. Qt's delegate would toggle it
            // again on release using the last selected row's pressed index.
            consume_checkbox_release_=false;event->accept();return;
        }
        QTreeWidget::mouseReleaseEvent(event);
    }
private:
    bool consume_checkbox_release_{};
};

class ParameterDelegate final : public QStyledItemDelegate {
public:
    ParameterDelegate(std::function<void(const QModelIndex&)> committed,GalleryThumbnails* gallery,QObject* parent)
        :QStyledItemDelegate(parent),gallery_(gallery),committed_(std::move(committed)){setObjectName("fileManagerParameterDelegate");}
    void paint(QPainter* painter,const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        if(index.column()!=0&&index.column()!=file_preview_column){QStyledItemDelegate::paint(painter,option,index);return;}
        auto* view=qobject_cast<QAbstractItemView*>(parent());
        QStyleOptionViewItem styled(option);initStyleOption(&styled,index);
        const auto geometry=file_entry_geometry(styled,index,view);
        painter->save();painter->setClipRect(option.rect);
        if(!geometry.thumbnail.isEmpty()){
            auto background=styled;background.text.clear();background.icon={};
            background.features&=~(QStyleOptionViewItem::HasDisplay|QStyleOptionViewItem::HasDecoration|QStyleOptionViewItem::HasCheckIndicator);
            background.state&=~QStyle::State_HasFocus;
            view->style()->drawControl(QStyle::CE_ItemViewItem,&background,painter,view);
        }
        view->style()->drawControl(QStyle::CE_ItemViewItem,&geometry.content,painter,view);
        if(index.column()==file_preview_column&&!geometry.thumbnail.isEmpty()) {
            const auto image=index.data(Qt::UserRole).toString();
            const auto icon=image.isEmpty()?qvariant_cast<QIcon>(index.data(Qt::DecorationRole)):
                                             gallery_->icon(image,view->viewport());
            const auto pixmap=icon.pixmap(geometry.thumbnail.size(),painter->device()->devicePixelRatioF(),
                option.state&QStyle::State_Enabled?QIcon::Normal:QIcon::Disabled);
            if(!pixmap.isNull()) {
                // Raster QIcons may return their smaller original size. Fit the
                // decoded image explicitly, also when the cell needs upscaling.
                const auto size=pixmap.size().scaled(geometry.thumbnail.size(),Qt::KeepAspectRatio);
                const QRect target(geometry.thumbnail.x()+(geometry.thumbnail.width()-size.width())/2,
                    geometry.thumbnail.y()+(geometry.thumbnail.height()-size.height())/2,size.width(),size.height());
                painter->setRenderHint(QPainter::SmoothPixmapTransform);
                painter->drawPixmap(target,pixmap,pixmap.rect());
            }
        }
        painter->restore();
    }
    QSize sizeHint(const QStyleOptionViewItem& option,const QModelIndex& index)const override{
        auto styled=option;if(index.column()==0)styled.decorationSize={20,20};
        auto size=QStyledItemDelegate::sizeHint(styled,index);
        if(index.column()==file_preview_column){
            const auto* view=qobject_cast<QAbstractItemView*>(parent());size.setWidth(view->iconSize().width()+4);
            size.setHeight(std::max(size.height(),view->iconSize().height()+4));
        }
        return size;
    }
    QWidget* createEditor(QWidget* parent,const QStyleOptionViewItem& option,
                          const QModelIndex& index)const override{
        if(index.column()<file_parameter_first_column||!(index.flags()&Qt::ItemIsEditable))return nullptr;
        return QStyledItemDelegate::createEditor(parent,option,index);
    }
    void setModelData(QWidget* editor,QAbstractItemModel* model,const QModelIndex& index)const override{
        QStyledItemDelegate::setModelData(editor,model,index);if(committed_)committed_(index);
    }
private:
    GalleryThumbnails* gallery_{};
    std::function<void(const QModelIndex&)> committed_;
public:
    bool helpEvent(QHelpEvent* event,QAbstractItemView* view,const QStyleOptionViewItem& option,const QModelIndex& index)override {
        if(index.column()==file_preview_column){
            QStyleOptionViewItem styled(option);initStyleOption(&styled,index);
            const auto geometry=file_entry_geometry(styled,index,view);
            if(geometry.thumbnail.contains(event->pos())){
                const QString path=index.siblingAtColumn(0).data(Qt::UserRole+4).toString();
                if(!path.isEmpty()){
                    const QPixmap pixmap=QPixmap(path).scaled(320,240,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                    QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);pixmap.save(&buffer,"PNG");
                    QToolTip::showText(event->globalPos(),"<img src=\"data:image/png;base64,"+QString::fromLatin1(bytes.toBase64())+"\">",view);return true;
                }
            }
        }
        return QStyledItemDelegate::helpEvent(event,view,option,index);
    }

};

} // namespace

QString FileManagerTab::backup_for_rename(const QString& directory,QString& destination) {
    return snapshot_folder(directory,destination);
}

struct FileManagerTab::LoadingState {
    ui::OperationActivity activity;
    ui::OperationActivity::Token token{};
    int synchronous{};
    bool tree{},web{};
    QElapsedTimer paint_clock;
    explicit LoadingState(QWidget* owner):activity(owner,owner){paint_clock.start();}
    void update() {
        if(synchronous||tree||web) {
            if(!token)token=activity.begin(QObject::tr("Pracuji…"));
        }else if(token){activity.end(token);token=0;}
    }
    void paint() {
        if(paint_clock.elapsed()<40)return;
        // Paint slices exclude competing input. Background I/O additionally
        // uses the shared input gate; ordinary validation prompts stay usable.
        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents,1);
        paint_clock.restart();
    }
    struct Scope {
        LoadingState& state;
        explicit Scope(LoadingState& value):state(value){++state.synchronous;state.update();}
        ~Scope(){--state.synchronous;state.update();}
    };
};

struct SourcePresentation {
    QString label;
    DirectoryBranding branding;
    QIcon icon;
    QString tooltip;
};

static bool cam_library(const FileManagerSource& source){
    return source.factory&&source.id.startsWith("cam:");
}

static SourcePresentation source_presentation(const FileManagerSource& source,const ApplicationSettings& settings,const QPalette& palette){
    const auto& path=source.resolved_path;
    const bool available=QFileInfo(path).isDir();
    // Older shared template folders predate the factory icon. Borrow the
    // presentation without writing into the user's existing library.
    auto presentation=path;
    if(available&&source.factory&&source.id=="directory_prototypes"&&!settings.base_config_path.isEmpty()&&
            !QDir(path).exists("0000-index"))
        presentation=QFileInfo(settings.base_config_path).dir().filePath("file-manager/directory-prototypes");
    // Two CAM roles can point at the same branded directory. Keep their roles distinct.
    const bool cam=cam_library(source);
    const auto branding=available&&!cam?directory_branding(presentation):DirectoryBranding{};
    auto label=cam?source.name:localized_directory_label(presentation,settings.language,source.name);
#ifdef Q_OS_WIN
    if(path.size()==3&&QDir(path).isRoot()&&
       (label.isEmpty()||QDir::fromNativeSeparators(label)==QDir::fromNativeSeparators(path)||label==path.left(2)))
        label=drive_display_name(path);
#endif
    const bool equations=source.factory&&source.id=="sketch_equations";
    const auto icon=!available?resource_icon("suppress"):
        cam?resource_tree_icon("web-folder"):branding.path.isEmpty()?
        resource_icon(equations?"sketch-equations":"web-folder"):
        QIcon(branding_pixmap(branding.path,{160,30},palette,0,branding.mode==DirectoryBrandingMode::LogoWithText));
    const auto tooltip=available?label+QLatin1Char('\n')+QDir::toNativeSeparators(path):QObject::tr("Zdroj není dostupný: %1").arg(path);
    return {label,branding,icon,tooltip};
}

// Save presentation only. The configured source still owns its path and permissions.
// Each tab keeps its own in-memory expansion state. QSettings coalesces disk writes.
struct FileManagerTab::NavigationState {
    std::unique_ptr<QSettings> layout;
    bool restoring{};
    QSet<int> initialized;
    struct Branches {
        QString key;
        QSet<QString> open;
        bool saved{};
    };
    QHash<QString,Branches> trees;
    explicit NavigationState(const QString& path){
        if(!path.isEmpty())layout=std::make_unique<QSettings>(path,QSettings::IniFormat);
    }
    Branches& branches(const FileManagerSource& source){
        const auto id=source.id+QLatin1Char('\n')+source.resolved_path;
        auto found=trees.find(id);
        if(found!=trees.end())return found.value();
        Branches state;
        state.key="Trees/"+QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(),QCryptographicHash::Sha256).toHex());
        if(layout&&layout->contains(state.key)){
            const auto paths=layout->value(state.key).toStringList();
            state.open=QSet<QString>(paths.begin(),paths.end());
            state.saved=true;
        }
        return trees.insert(id,std::move(state)).value();
    }
    void set_open(const FileManagerSource& source,const QString& path,bool open){
        if(!layout||restoring||path.isEmpty()||!path_belongs_to(path,source.resolved_path))return;
        auto& state=branches(source);
        if(state.saved&&state.open.contains(path)==open)return;
        // A newly visited tree can already have a visible, expanded root
        // before the first manual click. Retain the ancestry of that click.
        if(!state.saved){
            auto parent=path;
            while(parent.size()>source.resolved_path.size()){
                const auto next=QFileInfo(parent).absolutePath();
                if(next.size()>=parent.size())break;
                parent=next;
                state.open.insert(parent);
            }
        }
        if(open)state.open.insert(path);else state.open.remove(path);
        state.saved=true;
        layout->setValue(state.key,state.open.values());
    }
};

// Group roots have no common physical parent. Reuse the individual sources'
// asynchronous models, filters, ordering and branding. Only expanded folders
// need child rows, even for a very large or remote catalogue.
class FileManagerTab::CatalogueTree final : public FolderTree<QTreeWidget> {
    struct Folder final : QTreeWidgetItem {
        int source;
        QPersistentModelIndex label;
        QString source_path;
        Folder(int row,const QModelIndex& index,QString root={})
            :source(row),label(index),source_path(std::move(root)){}
        QString path()const{
            return source_path.isEmpty()?label.data(QFileSystemModel::FilePathRole).toString():source_path;
        }
        QVariant data(int column,int role)const override{
            if(!source_path.isEmpty())return QTreeWidgetItem::data(column,role);
            switch(role){
            case Qt::DisplayRole: case Qt::AccessibleTextRole: case Qt::DecorationRole:
            case Qt::ToolTipRole: case BrandingPathRole: case BrandingModeRole:
                return label.data(role);
            default:return QTreeWidgetItem::data(column,role);
            }
        }
    };
    FileManagerTab* owner_;
    QToolButton* heading_;
    QTreeWidgetItem* root_;
    QTreeWidgetItem* cam_{};
    QList<Folder*> source_folders_;
    QTimer pending_;
    int focus_source_{-1};
    QString focus_path_;
    bool restoring_focus_{};

    void restore_folder(Folder* folder){
        if(!owner_->navigation_->layout)return;
        auto& state=owner_->navigation_->branches(owner_->sources_.at(folder->source).source);
        if(!state.open.isEmpty()&&state.open.contains(folder->path()))folder->setExpanded(true);
    }

    void update_folder(Folder* folder,const QModelIndex& directory){
        auto* proxy=owner_->sources_.at(folder->source).proxy;
        if(folder->source==focus_source_&&path_belongs_to(focus_path_,folder->path())){
            const auto& source=owner_->sources_.at(folder->source).source;
            auto& memory=*owner_->navigation_;
            if(!restoring_focus_||!memory.branches(source).saved){
                folder->setExpanded(true);
                memory.set_open(source,folder->path(),true);
            }
            if(folder->path()==focus_path_){
                setCurrentItem(folder);scrollToItem(folder);focus_source_=-1;
            }else if(!folder->isExpanded())focus_source_=-1;
        }
        if(!directory.isValid())return;
        folder->setChildIndicatorPolicy(proxy->hasChildren(directory)?QTreeWidgetItem::ShowIndicator:
                                        QTreeWidgetItem::DontShowIndicatorWhenChildless);
        if(!folder->isExpanded())return;
        if(proxy->canFetchMore(directory))proxy->fetchMore(directory);
        const int count=proxy->rowCount(directory);
        for(int i=0;i<count;++i){
            const auto index=proxy->index(i,0,directory);
            auto* child=static_cast<Folder*>(folder->child(i));
            if(!child||child->label!=index){
                // Keep expanded subtrees attached to their model indexes when
                // the filesystem inserts, removes or reorders a sibling.
                while(child&&(!child->label.isValid()||child->label.row()<i)){
                    delete folder->takeChild(i);
                    child=static_cast<Folder*>(folder->child(i));
                }
                if(!child||child->label!=index){
                    child=new Folder(folder->source,index);
                    folder->insertChild(i,child);
                    restore_folder(child);
                }
            }
            update_folder(child,index);
        }
        while(folder->childCount()>count)delete folder->takeChild(count);
    }
public:
    CatalogueTree(FileManagerTab* owner,QToolButton* heading)
        :FolderTree<QTreeWidget>(owner->source_stack_),owner_(owner),heading_(heading),root_(new QTreeWidgetItem(this)){
        setObjectName(heading==owner->factory_catalogues_?"fileManagerFactoryTree":"fileManagerUserTree");
        setHeaderHidden(true);setIconSize({28,28});setItemDelegate(new DirectoryTreeDelegate(this));
        setExpandsOnDoubleClick(true);setContextMenuPolicy(Qt::CustomContextMenu);
        root_->setExpanded(true);
        pending_.setSingleShot(true);
        const auto schedule=[this]{if(!isHidden())pending_.start(0);};
        connect(&pending_,&QTimer::timeout,this,[this]{refresh();});
        for(int row=0;row<owner->sources_.size();++row){
            if(!includes(row))continue;
            const auto& page=owner->sources_.at(row);
            auto* folder=new Folder(row,{},page.source.resolved_path);
            if(cam_library(page.source)){
                if(!cam_){
                    cam_=new QTreeWidgetItem(root_);
                    cam_->setText(0,tr("CAM"));
                    cam_->setIcon(0,resource_tree_icon("cam"));
                    const auto& layout=owner_->navigation_->layout;
                    if(layout)cam_->setExpanded(layout->value("Trees/"+objectName()+"/CAM/Open",false).toBool());
                }
                cam_->addChild(folder);
            }else root_->addChild(folder);
            source_folders_.push_back(folder);
            restore_folder(folder);
            auto* proxy=static_cast<DirectoryTreeFilter*>(page.proxy);
            proxy->set_visible_root(folder->source_path,folder->source_path);
            connect(proxy,&QAbstractItemModel::rowsInserted,this,schedule);
            connect(proxy,&QAbstractItemModel::rowsRemoved,this,schedule);
            connect(proxy,&QAbstractItemModel::layoutChanged,this,schedule);
            connect(proxy,&QAbstractItemModel::modelReset,this,schedule);
            connect(proxy,&QAbstractItemModel::dataChanged,this,schedule);
        }
        refresh_labels();
        const auto save_branch=[this](QTreeWidgetItem* item){
            auto& memory=*owner_->navigation_;
            if(!memory.layout||memory.restoring)return;
            if(item==root_)memory.layout->setValue("Trees/"+objectName()+"/Open",item->isExpanded());
            else if(item==cam_)memory.layout->setValue("Trees/"+objectName()+"/CAM/Open",item->isExpanded());
            else{
                const auto* folder=static_cast<Folder*>(item);
                memory.set_open(owner_->sources_.at(folder->source).source,folder->path(),folder->isExpanded());
            }
        };
        connect(this,&QTreeWidget::itemExpanded,this,save_branch);
        connect(this,&QTreeWidget::itemCollapsed,this,save_branch);
        connect(this,&QTreeWidget::itemExpanded,this,schedule);
        const auto open=[this](QTreeWidgetItem* item){
            if(!item||item==root_||item==cam_)return;
            const auto* folder=static_cast<Folder*>(item);
            const auto& source=owner_->sources_.at(folder->source).source;
            const auto path=folder->path();
            if(path.isEmpty()||(owner_->tree_source_id_==source.id&&owner_->current_directory_==path))return;
            if(QFileInfo(path).isDir()){
                owner_->tree_root_=source.resolved_path;
                owner_->tree_source_id_=source.id;
            }
            focus_source_=-1; // Cancel any pending asynchronous reveal of an earlier path.
            owner_->navigate_to(path,true,NavigationOrigin::Tree);
        };
        connect(this,&QTreeWidget::itemClicked,this,open);
        connect(this,&QTreeWidget::itemActivated,this,open);
        connect(this,&QWidget::customContextMenuRequested,this,[this](const QPoint& point){
            auto* item=itemAt(point);
            if(!item||item==root_||item==cam_)return;
            const auto* folder=static_cast<Folder*>(item);
            if(!folder->source_path.isEmpty())owner_->show_source_menu(folder->source,viewport()->mapToGlobal(point));
            else owner_->show_tree_menu(this,point,folder->path());
        });
    }
    bool includes(int row)const{return owner_->sources_.at(row).group==heading_;}
    void refresh_labels(){
        root_->setText(0,heading_->text());
        // An expanded tree requests QIcon::On. Keep the smaller checked
        // button tile out of the tree and use its own selection backdrop.
        if(heading_==owner_->catalogues_){
            root_->setIcon(0,QIcon(heading_->icon().pixmap(48,48)));
            root_->setData(0,BrandingModeRole,static_cast<int>(DirectoryBrandingMode::LogoWithText));
        }else root_->setIcon(0,heading_->icon());
        for(auto* item:source_folders_){
            const auto& source=owner_->sources_.at(item->source).source;
            const auto info=source_presentation(source,owner_->settings_,palette());
            item->setData(0,BrandingPathRole,info.branding.path);
            item->setData(0,BrandingModeRole,static_cast<int>(info.branding.mode));
            item->setText(0,info.branding.mode==DirectoryBrandingMode::LogoOnly?QString{}:info.label);
            item->setData(0,Qt::AccessibleTextRole,info.label);
            item->setIcon(0,info.icon);
            item->setToolTip(0,info.tooltip);
        }
    }
    void focus(int source,const QString& path,bool restoring=false){
        focus_source_=source;focus_path_=path;restoring_focus_=restoring;
        const auto& layout=owner_->navigation_->layout;
        if(restoring&&layout&&!layout->value("Trees/"+objectName()+"/Open",true).toBool()){
            const QSignalBlocker block(this);
            root_->setExpanded(false);
            return;
        }
        root_->setExpanded(true);
        if(cam_&&source>=0&&cam_library(owner_->sources_.at(source).source)&&!restoring)
            cam_->setExpanded(true);
        refresh();
    }
    void refresh(){
        if(!root_->isExpanded())return;
        const QSignalBlocker block(this);
        for(auto* folder:source_folders_){
            const auto& page=owner_->sources_.at(folder->source);
            if(cam_&&folder->parent()==cam_){
                if(!cam_->isExpanded())continue;
                if(page.model->rootPath()!=folder->source_path)page.model->setRootPath(folder->source_path);
            }
            update_folder(folder,page.proxy->mapFromSource(page.model->index(folder->source_path)));
        }
        viewport()->update();
    }
};

void FileManagerTab::select_catalogue(QToolButton* heading){
    for(auto* button:{factory_catalogues_,engineering_catalogues_,manufacturer_catalogues_,catalogues_})
        button->setChecked(button==heading);
}

void FileManagerTab::show_catalogue_tree(QToolButton* heading,bool restoring){
    if(heading==engineering_catalogues_||heading==manufacturer_catalogues_){
        for(int i=0;i<sources_.size();++i)
            if(sources_.at(i).group==heading){navigate_source(i);break;}
        return;
    }
    auto*& tree=heading==factory_catalogues_?factory_tree_:user_tree_;
    if(!tree){
        tree=new CatalogueTree(this,heading);
        source_stack_->addWidget(tree);
    }
    source_stack_->setCurrentWidget(tree);
    select_catalogue(heading);
    tree->focus(current_source_>=0&&tree->includes(current_source_)?current_source_:-1,current_directory_,restoring);
    remember_navigation();
    update_loading_activity();
}

void FileManagerTab::update_loading_activity() {
    loading_->tree=false;
    const auto* group=dynamic_cast<CatalogueTree*>(source_stack_->currentWidget());
    for(int row=0;row<sources_.size();++row){
        const auto& page=sources_.at(row);
        if((source_stack_->currentWidget()==page.tree||(group&&group->includes(row)))&&
           static_cast<DirectoryFileSystemModel*>(page.model)->loading()){loading_->tree=true;break;}
    }
    loading_->update();
}

static const FileManagerSource* file_manager_source_policy(const ApplicationSettings& settings,const QString& directory){
    const QString path=QFileInfo(directory).canonicalFilePath();if(path.isEmpty())return nullptr;
    const FileManagerSource* policy{};qsizetype length=-1;
    for(const auto& source:settings.file_manager.sources)if(source.enabled) {
        const QString root=QFileInfo(source.resolved_path).canonicalFilePath();
        if(!root.isEmpty()&&path_belongs_to(path,root)&&root.size()>length){length=root.size();policy=&source;}
    }
    return policy;
}
namespace {
constexpr int familyRowRole=Qt::UserRole+31;
constexpr int familyOwnerRole=Qt::UserRole+32;
}
static PartLibraryRoots part_roots(const ApplicationSettings& settings) {
    PartLibraryRoots roots;
    roots.add_factory(settings.base_config_path);
    for(const auto& source:settings.file_manager.sources)
        if(source.enabled||source.is_part_library())
            roots.add(source.resolved_path,source.read_only,source.is_part_library());
    return roots;
}
std::function<std::string(const std::filesystem::path&)> part_library_policy(const ApplicationSettings& settings) {
    const auto message=settings.text("Read only","Read only").toStdString();
    return [roots=part_roots(settings),message](const std::filesystem::path& file)->std::string {
        return roots.protects(file)?message:std::string{};
    };
}
static bool file_manager_source_writable(const ApplicationSettings& settings,const QString& working,const QString& directory){
    if(part_roots(settings).locked(QFileInfo(directory).canonicalFilePath(),true))return false;
    if(const auto* source=file_manager_source_policy(settings,directory))return !source->read_only;
    const QString path=QFileInfo(directory).canonicalFilePath(),root=QFileInfo(working).canonicalFilePath();
    return !path.isEmpty()&&!root.isEmpty()&&path_belongs_to(path,root);
}
bool file_manager_can_write(const ApplicationSettings& settings,const QString& working,const QString& directory,bool parameter_edit){
    const QString path=QFileInfo(directory).canonicalFilePath();
    return file_manager_source_writable(settings,working,path)&&ancestor_removal_lock(path).isEmpty()&&
        (!parameter_edit||!directory_prevents_parameter_edit(path));
}
static bool file_manager_can_change_protection(const ApplicationSettings& settings,const QString& working,const QString& directory){
    const QString path=QFileInfo(directory).canonicalFilePath();
    // A folder may release its own lock, never an inherited/source lock.
    return file_manager_source_writable(settings,working,path)&&
        ancestor_removal_lock(QFileInfo(path).absolutePath()).isEmpty();
}

namespace {
class ProePreferences final : public ui::PropertiesSubWindow {
    QString path_;
    QCheckBox* enabled_;
    QLineEdit *launcher_,*ghostscript_;
public:
    ProePreferences(const QString& path,const QMap<QString,QString>& translations,QWidget* owner)
        : PropertiesSubWindow(QObject::tr("Pro/E tools"),owner),path_(path) {
        setObjectName("fileManagerProeSettings");
        const auto config=proe::options(path);
        enabled_=new QCheckBox(QObject::tr("Enable Pro/E commands and open Pro/E files on double-click"),this);
        enabled_->setObjectName("proeEnabled");enabled_->setChecked(config.enabled);
        content_layout()->addWidget(enabled_);
        auto* form=new QFormLayout;
        const auto add=[&](const QString& name,const QString& path,const char* id,const QString& hint){
            auto* row=new QHBoxLayout;
            auto* field=new QLineEdit(QDir::toNativeSeparators(path),this);
            field->setObjectName(id);field->setPlaceholderText(QDir::toNativeSeparators(hint));
            row->addWidget(field,1);
            if(field->objectName()=="proeLauncher"){
                auto* local=new QPushButton(proe::script_example(),this);
                local->setObjectName("proeUseLocalScript");
                local->setToolTip(QObject::tr("Use a script in the selected folder"));
                connect(local,&QPushButton::clicked,field,[field]{field->setText(proe::script_example());});
                row->addWidget(local);
            }
            auto* browse=new QPushButton(QObject::tr("Procházet…"),this);
            row->addWidget(browse);
            connect(browse,&QPushButton::clicked,this,[this,name,field,translations]{
                const auto chosen=open_file(this,name,field->text(),"*",translations);
                if(chosen.isEmpty())return;
                const auto script=proe::script_name(QFileInfo(chosen).fileName());
                field->setText(QDir::toNativeSeparators(field->objectName()=="proeLauncher"&&!script.isEmpty()
                    ?QString("./")+script:chosen));
            });
            form->addRow(name,row);
            return field;
        };
        launcher_=add("Pro/E · Creo",config.launcher,"proeLauncher",proe::executable({},{"proe","parametric"}));
        ghostscript_=add("Ghostscript",config.ghostscript,"proeGhostscript",proe::ghostscript({}));
        content_layout()->addLayout(form);
        auto* hint=new QLabel(QObject::tr("Leave a path empty to search PATH. PS files are kept. Cleanup only offers older numbered revisions in the selected folder."),this);
        hint->setWordWrap(true);
        content_layout()->addWidget(hint);
        auto* local_hint=new QLabel(QObject::tr("Pro/E looks for %1 in the folder of the selected file. Confirm each local script before its first use.").arg(proe::script_example()),this);
        local_hint->setWordWrap(true);
        content_layout()->addWidget(local_hint);
        set_initial_size({720,320});
    }
    bool submit() override {
        const auto launcher=QDir::fromNativeSeparators(launcher_->text().trimmed());
        const auto gs=QDir::fromNativeSeparators(ghostscript_->text().trimmed());
        if(enabled_->isChecked()&&!launcher.isEmpty()&&proe::script_name(launcher).isEmpty()&&
           proe::executable(launcher,{}).isEmpty()){
            QMessageBox::warning(this,windowTitle(),QObject::tr("Choose a program or enter a local script name such as %1.").arg(proe::script_example()));
            return false;
        }
        if(enabled_->isChecked()&&!gs.isEmpty()&&proe::executable(gs,{}).isEmpty()){
            QMessageBox::warning(this,windowTitle(),QObject::tr("Select an executable file: %1").arg(gs));return false;
        }
        const auto before=proe::options(path_);
        if(enabled_->isChecked()==before.enabled&&launcher==before.launcher&&gs==before.ghostscript)return true;
        QString error;
        if(!atomic_metadata_update(path_,{{"ProE/Enabled",enabled_->isChecked()},{"ProE/Launcher",launcher},
                                         {"ProE/Ghostscript",gs}},&error))throw std::runtime_error(error.toStdString());
        return true;
    }
};

class PsToPdfPreview final : public ui::PropertiesSubWindow {
    QString directory_;
    QList<proe::PsInput> inputs_;
    QTreeWidget* list_;
    QCheckBox* subfolder_;
    QCheckBox* overwrite_;
    QLabel* conflicts_;
    QString destination() const {
        return subfolder_->isChecked()?QDir(directory_).filePath("pdf"):directory_;
    }
    void update_selection() {
        QSet<QString> outputs;
        bool duplicate=false;
        for(int i=0;i<inputs_.size();++i) {
            const auto* row=list_->topLevelItem(i);
            if(row->checkState(0)!=Qt::Checked)continue;
            const auto key=row->text(1).toCaseFolded();
            if(outputs.contains(key))duplicate=true;
            outputs.insert(key);
        }
        conflicts_->setVisible(duplicate);
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(!duplicate&&!outputs.isEmpty());
    }
    void update_paths() {
        const QSignalBlocker block(list_);
        for(int i=0;i<inputs_.size();++i) {
            auto* row=list_->topLevelItem(i);
            const auto output=proe::pdfPath(QFileInfo(inputs_[i].path),destination());
            row->setText(1,QDir::toNativeSeparators(QDir(directory_).relativeFilePath(output)));
            const QFileInfo target(output);
            const bool exists=target.exists()||target.isSymLink();
            inputs_[i].replace=overwrite_->isChecked()?proe::replaceablePdf(output):std::nullopt;
            const bool blocked=exists&&!inputs_[i].replace;
            row->setToolTip(1,exists?QObject::tr("The PDF already exists: %1").arg(output):QString{});
            row->setIcon(1,exists?style()->standardIcon(QStyle::SP_MessageBoxWarning):QIcon{});
            if(blocked||row->isDisabled())row->setCheckState(0,blocked?Qt::Unchecked:Qt::Checked);
            row->setDisabled(blocked);
        }
        update_selection();
    }
public:
    std::function<bool(const QString&,const QList<proe::PsInput>&)> confirm;
    PsToPdfPreview(QString directory,QList<proe::PsInput> inputs,QWidget* owner)
        :PropertiesSubWindow(QObject::tr("PS2PDF — Convert PS to PDF…"),owner),
         directory_(std::move(directory)),inputs_(std::move(inputs)) {
        setObjectName("fileManagerPsToPdfPreview");setProperty("expandBottomTable",true);
        auto* folder=new QLabel(this);folder->setTextFormat(Qt::PlainText);
        folder->setText(QDir::toNativeSeparators(directory_));folder->setWordWrap(true);
        content_layout()->addWidget(folder);
        subfolder_=new QCheckBox(QObject::tr("Save in the pdf subfolder"),this);
        subfolder_->setChecked(true);content_layout()->addWidget(subfolder_);
        overwrite_=new QCheckBox(QObject::tr("Overwrite existing PDFs for selected files"),this);
        overwrite_->setObjectName("psToPdfOverwrite");content_layout()->addWidget(overwrite_);
        list_=new QTreeWidget(this);list_->setRootIsDecorated(false);
        list_->setHeaderLabels({"PS / EPS / PLT","PDF"});
        list_->header()->setSectionResizeMode(QHeaderView::Stretch);
        for(const auto& input:inputs_) {
            auto* row=new QTreeWidgetItem(list_,QStringList{QFileInfo(input.path).fileName()});
            row->setCheckState(0,Qt::Checked);
        }
        content_layout()->addWidget(list_,1);
        conflicts_=new QLabel(QObject::tr("Select only one source for each PDF."),this);
        content_layout()->addWidget(conflicts_);
        connect(list_,&QTreeWidget::itemChanged,this,[this]{update_selection();});
        connect(overwrite_,&QCheckBox::toggled,this,[this]{update_paths();});
        connect(subfolder_,&QCheckBox::toggled,this,[this]{
            const QSignalBlocker block(overwrite_);
            overwrite_->setChecked(false);update_paths();
        });
        update_paths();set_initial_size({720,450});
    }
    bool submit() override {
        QList<proe::PsInput> selected;
        for(int i=0;i<inputs_.size();++i)
            if(list_->topLevelItem(i)->checkState(0)==Qt::Checked)selected.append(inputs_[i]);
        if(selected.isEmpty()||!confirm)return false;
        if(confirm(destination(),selected))return true;
        overwrite_->setChecked(false);
        update_paths();return false;
    }
};

class PtcPreview final : public ui::PropertiesSubWindow {
public:
    QCheckBox* consent{};
    std::function<void()> confirm;
    PtcPreview(const QString& directory,const QList<proe::Revision>& plan,QWidget* owner)
        :PropertiesSubWindow(QObject::tr("Clean PTC"),owner) {
        setObjectName("fileManagerPtcPreview");setProperty("expandBottomTable",true);
        auto* folder=new QLabel(this);folder->setTextFormat(Qt::PlainText);
        folder->setText(QDir::toNativeSeparators(directory));folder->setWordWrap(true);
        content_layout()->addWidget(folder);
        consent=new QCheckBox(QObject::tr("Move %1 older revisions to the Recycle Bin").arg(plan.size()),this);
        consent->setObjectName("ptcConsent");content_layout()->addWidget(consent);
        auto* ok=buttons()->button(QDialogButtonBox::Ok);ok->setEnabled(false);
        connect(consent,&QCheckBox::toggled,ok,&QPushButton::setEnabled);
        auto* list=new QTreeWidget(this);
        list->setRootIsDecorated(false);
        list->setHeaderLabels({QObject::tr("Move to Recycle Bin"),QObject::tr("Keep")});
        list->header()->setSectionResizeMode(QHeaderView::Stretch);
        for(const auto& r:plan)new QTreeWidgetItem(list,QStringList{QFileInfo(r.path).fileName(),QFileInfo(r.keeper).fileName()});
        content_layout()->addWidget(list,1);
        set_initial_size({720,450});
    }
    bool submit() override {
        if(!consent->isChecked())return false;
        if(confirm)confirm();
        return true;
    }
};

// A project's config.ini may override the browser layout, but must never
// select an external program to execute on a document double-click.
QString proe_settings_path(const ApplicationSettings& settings) {
    if(!settings.installation_root.isEmpty())
        return QDir(settings.installation_root).filePath("config/file-manager-layout.ini");
    if(settings.base_config_path.isEmpty())return {};
    return QFileInfo(settings.base_config_path).absoluteDir().filePath("file-manager-layout.ini");
}
void launch_proe(FileManagerTab* tab,const proe::Options& config,const QFileInfo& item) {
    const auto name=proe::script_name(config.launcher);
    QByteArray digest;
    if(!name.isEmpty()){
        const auto script=QDir(proe::directory_for(item)).absoluteFilePath(name);
        const auto display=QDir::toNativeSeparators(script);
        digest=proe::script_hash(script);
        if(digest.isEmpty()){
            QMessageBox::warning(tab,QObject::tr("Pro/E tools"),
                QObject::tr("Cannot read the local Pro/E script.\n%1").arg(display));
            return;
        }
        // Never persist trust in a project. Reconfirm after a change or restart.
        static QHash<QString,QByteArray> approved;
        const auto canonical=QFileInfo(script).canonicalFilePath();
        if(canonical.isEmpty())return;
        if(approved.value(canonical)!=digest){
            QMessageBox confirm(QMessageBox::Question,QObject::tr("Pro/E tools"),{},
                QMessageBox::Ok|QMessageBox::Cancel,tab);
            confirm.setObjectName("proeConfirmScript");
            confirm.setTextFormat(Qt::PlainText);
            confirm.setText(QObject::tr("Run this script? Only continue if you trust its source.\n%1").arg(display));
            confirm.button(QMessageBox::Ok)->setText(QObject::tr("Start Pro/E"));
            confirm.button(QMessageBox::Cancel)->setText(QObject::tr("Zrušit"));
            confirm.setDefaultButton(QMessageBox::Cancel);
            if(confirm.exec()!=QMessageBox::Ok)return;
            approved.insert(canonical,digest);
        }
    }
    if(!proe::launch(config,item,digest))QMessageBox::warning(tab,QObject::tr("Pro/E tools"),
        QObject::tr("Could not start Pro/E. Check the program path in External > Pro/E tools."));
}

// Match the ZIMA-Parts directory convention and pass paths as data, never shell text.
QString script_shell(){
#ifdef Q_OS_WIN
    for(const auto& base:{qEnvironmentVariable("ProgramW6432"),qEnvironmentVariable("ProgramFiles"),
                          qEnvironmentVariable("LOCALAPPDATA")+"/Programs"}){
        if(!QDir::isAbsolutePath(base))continue;
        const auto bash=QDir(base).filePath("Git/bin/bash.exe");
        if(QFileInfo(bash).isExecutable())return bash;
    }
    return {};
#else
    return QFileInfo("/bin/bash").isExecutable()?QStringLiteral("/bin/bash"):QStringLiteral("/bin/sh");
#endif
}

void run_directory_script(FileManagerTab* tab,const ApplicationSettings& settings,
                          const QString& root,const QString& folder,const QString& script){
    const auto title=QObject::tr("Run script");
    const auto hash=proe::script_hash(script);
    const auto display=QDir::toNativeSeparators(script);
    const auto failure=QObject::tr("Cannot run script.\n%1").arg(display);
    if(hash.isEmpty()){QMessageBox::warning(tab,title,failure);return;}
    QMessageBox confirm(QMessageBox::Question,title,{},QMessageBox::Ok|QMessageBox::Cancel,tab);
    confirm.setObjectName("fileManagerConfirmScript");
    confirm.setTextFormat(Qt::PlainText);
    confirm.setText(QObject::tr("Run this script? Only continue if you trust its source.\n%1").arg(display));
    confirm.setInformativeText(QObject::tr("Pracovní adresář: %1").arg(QDir::toNativeSeparators(folder)));
    confirm.button(QMessageBox::Ok)->setText(title);
    confirm.button(QMessageBox::Cancel)->setText(QObject::tr("Zrušit"));
    confirm.setDefaultButton(QMessageBox::Cancel);
    if(confirm.exec()!=QMessageBox::Ok)return;
    if(hash!=proe::script_hash(script)||QFileInfo(script).canonicalFilePath()!=script||
       QFileInfo(folder).canonicalFilePath()!=folder||!file_manager_can_write(settings,tab->working_directory(),folder)){
        QMessageBox::warning(tab,title,failure);
        return;
    }
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("ZCP_WORKDIR",tab->working_directory());
    env.insert("ZCP_DATASOURCE_ROOT",root);
    env.insert("ZCP_DIRECTORY",folder);
    auto* proc=new QProcess(qApp);
    proc->setWorkingDirectory(folder);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    proc->setStandardInputFile(QProcess::nullDevice());
#ifdef Q_OS_WIN
    if(!script.endsWith(".sh",Qt::CaseInsensitive)){
        wchar_t system[MAX_PATH]{};
        const auto length=GetSystemDirectoryW(system,MAX_PATH);
        if(!length||length>=MAX_PATH||folder.startsWith("//")){
            proc->deleteLater();
            QMessageBox::warning(tab,title,failure);
            return;
        }
        proc->setProgram(QDir(QString::fromWCharArray(system)).filePath("cmd.exe"));
        env.insert("ZIMA_FOLDER_SCRIPT",display);
        proc->setNativeArguments(QStringLiteral("/d /v:off /s /c \"\"%ZIMA_FOLDER_SCRIPT%\"\""));
    }else
#endif
    {
        proc->setProgram(script_shell());
        proc->setArguments({script});
    }
    proc->setProcessEnvironment(env);
    auto* status=new QMessageBox(QMessageBox::Information,title,{},QMessageBox::Close,tab->window());
    status->setObjectName("fileManagerScriptStatus");
    status->setTextFormat(Qt::PlainText);
    status->setAttribute(Qt::WA_DeleteOnClose);
    status->setWindowModality(Qt::NonModal);
    status->setText(QObject::tr("Running %1…").arg(QFileInfo(script).fileName()));
    status->show();
    QObject::connect(proc,&QProcess::readyRead,proc,[proc,log=QByteArray{},box=QPointer(status)]() mutable {
        log=(log+proc->readAll()).right(16384);
        if(box)box->setDetailedText(QString::fromUtf8(log));
    });
    QObject::connect(proc,&QProcess::errorOccurred,proc,[proc,box=QPointer(status),failure](auto error){
        if(error!=QProcess::FailedToStart)return;
        if(box){box->setIcon(QMessageBox::Warning);box->setText(failure);box->setDetailedText(proc->errorString());}
        proc->deleteLater();
    });
    QObject::connect(proc,&QProcess::finished,proc,[proc,box=QPointer(status),script](int code,QProcess::ExitStatus exit){
        const bool ok=exit==QProcess::NormalExit&&code==0;
        if(box){
            const auto name=QFileInfo(script).fileName();
            if(!ok)box->setIcon(QMessageBox::Warning);
            box->setText(ok?QObject::tr("Script completed.\n%1").arg(name):
                          QObject::tr("Script failed (exit code %1).\n%2").arg(code).arg(name));
        }
        proc->deleteLater();
    });
    proc->start();
}

void script_actions(QMenu& menu,FileManagerTab* tab,const ApplicationSettings& settings,const QFileInfo& item){
    const auto folder=item.canonicalFilePath();
    if(folder.isEmpty()||!file_manager_can_write(settings,tab->working_directory(),folder))return;
    const auto* source=file_manager_source_policy(settings,folder);
    const auto root=QFileInfo(source?source->resolved_path:tab->working_directory()).canonicalFilePath();
    if(root.isEmpty()||!path_belongs_to(folder,root))return;
    QStringList locations{root};
    if(folder!=root)locations<<folder;
    QMenu* scripts=nullptr;
    const bool shell=!script_shell().isEmpty();
    for(const auto& base:locations){
        QDir dir(QDir(base).filePath("0000-index/scripts"));
        if(dir.canonicalPath()!=dir.absolutePath())continue;
        bool first=true;
        for(const auto& file:dir.entryInfoList(QDir::Files|QDir::NoSymLinks|QDir::Readable,QDir::Name|QDir::IgnoreCase)){
            const auto suffix=file.suffix().toLower();
#ifdef Q_OS_WIN
            if(suffix=="sh"&&(dir.exists(file.completeBaseName()+".bat")||dir.exists(file.completeBaseName()+".cmd")))continue;
            if(suffix!="bat"&&suffix!="cmd"&&!(suffix=="sh"&&shell))continue;
#else
            if(suffix!="sh"||!shell)continue;
#endif
            const auto path=file.absoluteFilePath();
            if(file.canonicalFilePath()!=path||file.fileName().contains(QRegularExpression("[\\x00-\\x1f]")))continue;
            if(!scripts){
                scripts=menu.addMenu(resource_icon("console"),QObject::tr("Run script"));
                scripts->setObjectName("fileManagerScripts");
                scripts->setToolTipsVisible(true);
            }else if(first)scripts->addSeparator();
            first=false;
            auto* action=scripts->addAction(QString(file.fileName()).replace("&","&&"));
            action->setToolTip(QDir::toNativeSeparators(path));
            QObject::connect(action,&QAction::triggered,tab,[tab,&settings,root,folder,path]{
                run_directory_script(tab,settings,root,folder,path);
            });
        }
    }
}

void proe_actions(QMenu& menu,FileManagerTab* tab,const ApplicationSettings& settings,const QFileInfo& item) {
    const auto config=proe::options(proe_settings_path(settings));
    if(!config.enabled)return;
    const bool folder=item.isDir(), ps=item.suffix().compare("ps",Qt::CaseInsensitive)==0;
    if(!folder&&!ps&&!proe::document(item))return;
    const auto directory=folder?item.absoluteFilePath():item.absolutePath();
    const auto writable=[tab,&settings,directory]{
        return file_manager_can_write(settings,tab->working_directory(),directory);
    };
    menu.addSeparator();
    if(folder||!ps){
        auto* launch=menu.addAction(cad_files::badge("PE",0x80cc94),folder?QObject::tr("Start Pro/E"):QObject::tr("Open in Pro/E"));
        launch->setObjectName("fileManagerLaunchProe");
        QObject::connect(launch,&QAction::triggered,tab,[tab,item,config]{
            launch_proe(tab,config,item);
        });
    }
    if(folder){
        auto* clean=menu.addAction(resource_icon("delete"),QObject::tr("Clean PTC"));
        clean->setObjectName("fileManagerCleanPtc");clean->setEnabled(writable());
        QObject::connect(clean,&QAction::triggered,tab,[tab,directory,writable]{
            if(!writable())return;
            const auto plan=ui::run_background_task([directory]{return proe::obsolete(directory);});
            if(plan.isEmpty()){
                QMessageBox::information(tab,QObject::tr("Clean PTC"),QObject::tr("No older PTC revisions in this folder."));return;
            }
            auto* preview=new PtcPreview(directory,plan,tab->window());
            preview->setAttribute(Qt::WA_DeleteOnClose);
            QObject::connect(tab,&QObject::destroyed,preview,&QDialog::reject);
            preview->confirm=[tab,plan,directory,writable]{
                QString error;
                if(!writable())error=QObject::tr("The destination is read-only or protected.");
                else error=ui::run_background_task([plan,directory]{
                    return proe::cleanup(directory,plan,
                        [](const QString& path){return removal_lock(QFileInfo(path)).isEmpty();},
                        [](const QString& path){return QFile::moveToTrash(path);});
                });
                tab->refresh_contents();
                if(!error.isEmpty())QMessageBox::warning(tab,QObject::tr("Clean PTC"),error);
            };
            preview->show();
        });
        auto* batch=menu.addAction(resource_icon("export-pdf"),QStringLiteral("PS2PDF"));
        batch->setObjectName("fileManagerPsToPdf");batch->setEnabled(writable());
        QObject::connect(batch,&QAction::triggered,tab,[tab,directory,writable,config,&settings]{
            if(!writable())return;
            auto files=ui::run_background_task([directory]{return proe::postscriptFiles(directory);});
            if(files.isEmpty()){
                QMessageBox::information(tab,QObject::tr("Convert PS to PDF"),
                    QObject::tr("No PostScript files (PS, EPS, PLT) in this folder."));return;
            }
            auto* dialog=new PsToPdfPreview(directory,std::move(files),tab->window());
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            QObject::connect(tab,&QObject::destroyed,dialog,&QDialog::reject);
            dialog->confirm=[tab,directory,writable,config,&settings](const QString& out,const QList<proe::PsInput>& selected){
                const auto program=proe::ghostscript(config);
                const auto title=QObject::tr("Convert PS to PDF");
                QString error;
                if(program.isEmpty())error=QObject::tr("Set the Ghostscript path in External > Pro/E tools.");
                else if(!writable()||(out!=directory&&(!QDir(directory).mkpath("pdf")||
                        QFileInfo(out).isSymLink()||QFileInfo(out).isJunction()||
                        !file_manager_can_write(settings,tab->working_directory(),out))))
                    error=QObject::tr("The destination is read-only or protected.");
                else {
                    ui::OperationActivity activity(tab->window(),tab);
                    for(const auto& input:selected) {
                        ui::OperationActivity::Scope busy(&activity,title+" — "+QFileInfo(input.path).fileName());
                        error=ui::run_background_task([program,input,out]{
                            const QFileInfo file(input.path);
                            if(file.size()!=input.size||file.lastModified()!=input.modified||!proe::postscript(file))
                                return QObject::tr("The source file changed. Reopen PS2PDF.");
                            return proe::convert(program,file,out,input.replace);
                        });
                        if(!error.isEmpty()){error=QFileInfo(input.path).fileName()+"\n"+error;break;}
                    }
                    tab->refresh_contents();
                }
                if(!error.isEmpty())QMessageBox::warning(tab,title,error);
                return error.isEmpty();
            };
            dialog->show();
        });
    }else if(ps){
        auto* convert=menu.addAction(resource_icon("export-pdf"),QObject::tr("Convert PS to PDF"));
        convert->setObjectName("fileManagerPsToPdf");convert->setEnabled(writable());
        QObject::connect(convert,&QAction::triggered,tab,[tab,item,config,writable]{
            if(!writable())return;
            const auto program=proe::ghostscript(config);
            QString error;
            if(program.isEmpty())error=QObject::tr("Set the Ghostscript path in External > Pro/E tools.");
            else{
                ui::OperationActivity activity(tab->window(),tab);
                ui::OperationActivity::Scope busy(&activity,QObject::tr("Convert PS to PDF"));
                const auto output=proe::pdfPath(item);
                const auto replace=proe::replaceablePdf(output);
                if(replace&&QMessageBox::question(tab,QObject::tr("Overwrite"),
                        QDir::toNativeSeparators(output)+"\n"+QObject::tr("This file already exists. Overwrite it?"),
                        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes)return;
                if(!writable())return;
                error=ui::run_background_task([program,item,replace]{return proe::convert(program,item,{},replace);});
            }
            if(!error.isEmpty())QMessageBox::warning(tab,QObject::tr("Convert PS to PDF"),error);
            tab->refresh_contents();
        });
    }
}
} // namespace

FileManagerTab::FileManagerTab(const ApplicationSettings& settings,const QString& working_directory,
                               const QString& initial_path,QWidget* parent,Purpose purpose,BindWebLogins bind_web_logins,WebProfile web_profile)
    :QWidget(parent),settings_(settings),purpose_(purpose),working_directory_(clean_path(working_directory)),
     bind_web_logins_(std::move(bind_web_logins)),web_profile_(std::move(web_profile)){
    loading_=std::make_unique<LoadingState>(this);
    LoadingState::Scope loading(*loading_);
    navigation_=std::make_unique<NavigationState>(purpose==Purpose::Browse?column_settings_path(settings_):QString{});
    setObjectName("fileManagerTab");build_ui();rebuild_sources();
    if(initial_path.isEmpty()&&navigation_->layout)
        restore_navigation_state(navigation_->layout->value("Navigation/Last").toStringList());
    else{
        tree_root_=working_directory_;tree_source_id_="working";
        navigate(initial_path.isEmpty()?working_directory_:initial_path);
    }
}

void FileManagerTab::build_ui(){
    auto* root=new QVBoxLayout(this);root->setContentsMargins(0,0,0,0);root->setSpacing(3);
    auto* navigation=new QHBoxLayout;
    navigation->setContentsMargins(0,0,4,0);
    const auto nav_button=[&](const char* name,const QString& tooltip,const QString& icon){auto* button=new QToolButton(this);button->setObjectName(name);button->setIcon(resource_icon(icon));button->setToolTip(tooltip);navigation->addWidget(button);return button;};
    back_=nav_button("fileManagerBack",tr("Zpět"),"web-back");
    forward_=nav_button("fileManagerForward",tr("Vpřed"),"web-forward");up_=nav_button("fileManagerUp",tr("Nahoru"),"web-up");
    auto* current_label=new QLabel(tr("Aktuální složka")+QLatin1Char(':'),this);current_label->setObjectName("fileManagerCurrentDirectoryLabel");navigation->addWidget(current_label);
    current_path_=new QLineEdit(this);current_path_->setObjectName("fileManagerCurrentPath");current_path_->setReadOnly(true);current_label->setBuddy(current_path_);navigation->addWidget(current_path_,1);
    root->addLayout(navigation);
    connect(back_,&QToolButton::clicked,this,[this]{if(history_index_>0)restore_navigation(history_index_-1);});
    connect(forward_,&QToolButton::clicked,this,[this]{if(history_index_+1<history_.size())restore_navigation(history_index_+1);});
    connect(up_,&QToolButton::clicked,this,[this]{QDir current(current_directory_);if(current_directory_!=tree_root_&&current.cdUp()&&path_belongs_to(current.absolutePath(),tree_root_))navigate(current.absolutePath());});

    auto* splitter=new QSplitter(Qt::Horizontal,this);splitter->setObjectName("fileManagerSplitter");
    auto* source_panel=new QWidget(splitter);source_panel->setObjectName("fileManagerSourcePanel");source_panel->setMinimumWidth(220);
    auto* source_layout=new QVBoxLayout(source_panel);source_layout->setContentsMargins(0,0,0,0);source_layout->setSpacing(0);
    auto* source_toolbar=new QToolBar(source_panel);source_toolbar->setObjectName("fileManagerSourceToolbar");source_toolbar->setIconSize({20,20});
    auto* source_settings=source_toolbar->addAction(resource_icon("settings"),tr("Nastavení Správce souborů"));source_settings->setObjectName("fileManagerSettings");source_layout->addWidget(source_toolbar);
    connect(source_settings,&QAction::triggered,this,[this]{if(settings_requested)settings_requested();});
    const auto source_button=[&](const char* name,const QString& icon,const QString& label,bool visible=true){
        auto* button=new QToolButton(source_toolbar);
        button->setObjectName(name);
        button->setIcon(resource_icon(icon));
        button->setText(label);
        button->setAccessibleName(label);
        button->setToolTip(label);
        source_toolbar->addWidget(button)->setVisible(visible);
        return button;
    };
    home_=source_button("fileManagerHome","web-home",tr("Domů"));
    connect(home_,&QToolButton::clicked,this,&FileManagerTab::navigate_home);
    use_current_directory_=source_button("fileManagerUseCurrentDirectory","working-directory",tr("Nastavit jako pracovní adresář"),purpose_==Purpose::Browse);
    connect(use_current_directory_,&QToolButton::clicked,this,[this]{if(working_directory_requested){const auto target=current_directory_;working_directory_requested(target);if(working_directory_==target)navigate_home();}});
    auto* context=source_button("fileManagerContext","file-manager",tr("Správce souborů"));
    context->setToolTip(context->text()+QLatin1Char('\n')+tr("Zobrazit celý zdroj a vybrat pracovní adresář"));
    connect(context,&QToolButton::clicked,this,[this]{tree_root_.clear();tree_source_id_.clear();navigate(working_directory_);});
    // Keep Settings first and match the Part and Assembly tree controls.
    for(auto* button:{qobject_cast<QToolButton*>(source_toolbar->widgetForAction(source_settings)),home_,use_current_directory_,context}) {
        if(!button)continue;
        button->setAutoRaise(true);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(source_toolbar->iconSize());
        button->setFixedSize(30,32);
        button->setStyleSheet(command_button_style());
    }
    source_toolbar->setMinimumWidth(source_toolbar->sizeHint().width());
    source_stack_=new QStackedWidget(source_panel);source_stack_->setObjectName("fileManagerSourceTrees");source_layout->addWidget(source_stack_,1);
    // The full height above the group buttons belongs to the active tree.
    const auto group_button=[&](const QString& name){
        auto* button=new CatalogueButton(source_panel);
        button->setObjectName(name);
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
        button->setIconSize({20,20});
        button->setCheckable(true);
        source_layout->addWidget(button);
        connect(button,&QToolButton::clicked,this,[this,button]{show_catalogue_tree(button);});
        return button;
    };
    factory_catalogues_=group_button("fileManagerFactoryCatalogues");
    engineering_catalogues_=group_button("fileManagerEngineeringCatalogues");
    manufacturer_catalogues_=group_button("fileManagerManufacturerCatalogues");
    catalogues_=group_button("fileManagerCatalogues");
    for(auto* button:{engineering_catalogues_,manufacturer_catalogues_}){
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button,&QWidget::customContextMenuRequested,this,[this,button](const QPoint& point){
            for(int i=0;i<sources_.size();++i)
                if(sources_.at(i).group==button){show_source_menu(i,button->mapToGlobal(point));break;}
        });
    }
    views_=new QTabWidget(splitter);views_->setObjectName("fileManagerViews");views_->setDocumentMode(true);
    auto* overview_page=new QWidget(views_);
    auto* page_layout=new QVBoxLayout(overview_page);
    page_layout->setContentsMargins(0,0,0,0);
    page_layout->setSpacing(3);
    page_layout->addWidget(overview_toolbar(overview_page,0));
    overview_stack_=new QStackedWidget(overview_page);
    page_layout->addWidget(overview_stack_,1);
    overview_stack_->setObjectName("fileManagerOverviewStack");
    automatic_overview_=new QWidget(overview_stack_);automatic_overview_->setObjectName("fileManagerAutomaticOverview");
    auto* overview_layout=new QVBoxLayout(automatic_overview_);overview_layout->setContentsMargins(0,0,0,0);overview_layout->setSpacing(6);
    auto* header=new QHBoxLayout;header->setContentsMargins(4,4,4,0);
    project_title_=new QLabel(automatic_overview_);project_title_->setObjectName("fileManagerOverviewTitle");project_title_->setWordWrap(true);
    auto title_font=project_title_->font();title_font.setPointSizeF(title_font.pointSizeF()+5);title_font.setBold(true);project_title_->setFont(title_font);header->addWidget(project_title_,1);
    project_logo_=new QLabel(automatic_overview_);project_logo_->setObjectName("fileManagerOverviewLogo");project_logo_->setFixedSize(180,52);project_logo_->setAlignment(Qt::AlignRight|Qt::AlignVCenter);header->addWidget(project_logo_);overview_layout->addLayout(header);
    project_details_=new QLabel(automatic_overview_);project_details_->setObjectName("fileManagerOverviewDetails");project_details_->setWordWrap(true);project_details_->setTextFormat(Qt::PlainText);overview_layout->addWidget(project_details_);
    project_image_=new QLabel(automatic_overview_);project_image_->setObjectName("fileManagerOverviewPreview");project_image_->setAlignment(Qt::AlignCenter);project_image_->setFixedHeight(220);overview_layout->addWidget(project_image_);
    overview_empty_=new QLabel(tr("Žádné podadresáře"),automatic_overview_);overview_empty_->setObjectName("fileManagerOverviewEmpty");overview_empty_->setAlignment(Qt::AlignCenter);overview_layout->addWidget(overview_empty_);
    auto* gallery=new GalleryThumbnails(this);
    overview_=new QListWidget(automatic_overview_);overview_->setObjectName("fileManagerOverview");overview_->setViewMode(QListView::IconMode);overview_->setResizeMode(QListView::Adjust);overview_->setMovement(QListView::Static);overview_->setWordWrap(true);overview_->setSpacing(8);overview_->setUniformItemSizes(true);overview_->setMouseTracking(true);overview_->setFrameShape(QFrame::NoFrame);overview_->setItemDelegate(new OverviewTileDelegate(overview_,gallery));overview_layout->addWidget(overview_,1);
    overview_stack_->addWidget(automatic_overview_);
    connect(overview_,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem* item){
        open_entry(item->data(Qt::UserRole).toString());
    });views_->addTab(overview_page,resource_icon("overview"),tr("Přehled"));

    auto* files_page=new QWidget(views_);auto* files_layout=new QVBoxLayout(files_page);files_layout->setContentsMargins(0,0,0,12);
    files_layout->setSpacing(3);
    files_layout->addWidget(overview_toolbar(files_page,1));
    files_=new FileTable(files_page);files_->setObjectName("fileManagerFiles");files_->setHeader(new ColumnFilterHeader(files_));files_->setRootIsDecorated(false);files_->setUniformRowHeights(true);files_->setAlternatingRowColors(true);files_->setSelectionMode(QAbstractItemView::ExtendedSelection);files_->setEditTriggers(QAbstractItemView::SelectedClicked);files_->header()->setSortIndicator(0,Qt::AscendingOrder);files_->setSortingEnabled(true);files_->setIconSize({48,48});files_->header()->setSectionsMovable(true);files_->header()->setStretchLastSection(false);
    static_cast<ColumnFilterHeader*>(files_->header())->filters_changed=[this]{apply_file_filters();};
    connect(files_,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem* item,int column){
        if(column!=0&&purpose_==Purpose::Browse)return;
        const auto path=item->data(0,Qt::UserRole).toString();
        activate_choice(item,false);
        if(purpose_!=Purpose::Browse&&accepts_component(path)&&component_file_activated)
            component_file_activated(selected_component_file());
    });
    auto* include_status=new QLabel(files_page);include_status->setObjectName("fileManagerIncludeStatus");include_status->setTextFormat(Qt::PlainText);include_status->setWordWrap(true);include_status->hide();files_layout->addWidget(include_status);files_layout->addWidget(files_,1);
    auto* actions=new QHBoxLayout;
    filters_=new QToolButton(files_page);filters_->setObjectName("fileManagerFilters");filters_->setText(tr("Filters…"));filters_->setIcon(resource_icon("filter"));filters_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);filters_->setCheckable(true);filters_->setStyleSheet(command_button_style());actions->addWidget(filters_);connect(filters_,&QToolButton::clicked,this,&FileManagerTab::edit_filters);
    variants_=new QToolButton(files_page);
    variants_->setObjectName("fileManagerVariants");
    variants_->setCheckable(true);
    variants_->setStyleSheet(command_button_style());
    variants_->setText(tr("Collapse variants"));
    variants_->hide();
    actions->addWidget(variants_);
    connect(variants_,&QToolButton::toggled,this,[this](bool collapsed) {
        variants_->setText(collapsed?tr("Expand variants"):tr("Collapse variants"));
        if(collapsed&&files_->currentItem()&&files_->currentItem()->parent())
            files_->setCurrentItem(files_->currentItem()->parent());
        if(collapsed)files_->collapseAll();else files_->expandAll();
    });
    configuration_=new QWidget(files_page);
    configuration_->setObjectName("fileManagerConfiguration");
    configuration_->hide();
    auto* configLayout=new QHBoxLayout(configuration_);
    configLayout->setContentsMargins(0,0,0,0);
    inputs_=new QHBoxLayout;
    configLayout->addLayout(inputs_);
    configLayout->addStretch();
    auto* openChoice=new QPushButton(resource_icon("open"),tr("Otevřít"),configuration_);
    openChoice->setObjectName("fileManagerOpenChoice");
    auto* copyChoice=new QPushButton(resource_icon("file-copy"),tr("Copy selected model"),configuration_);
    copyChoice->setObjectName("fileManagerCopyChoice");
    configLayout->addWidget(openChoice);
    configLayout->addWidget(copyChoice);
    files_layout->addWidget(configuration_);
    connect(files_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){configure_selection(item);});
    connect(files_,&QTreeWidget::itemCollapsed,this,[this](QTreeWidgetItem* parent){
        if(files_->currentItem()&&files_->currentItem()->parent()==parent)files_->setCurrentItem(parent);
    });
    connect(openChoice,&QPushButton::clicked,this,[this]{activate_choice(files_->currentItem(),false);});
    connect(copyChoice,&QPushButton::clicked,this,[this]{activate_choice(files_->currentItem(),true);});
    for(const auto* extension:{"toolz","prtz","asmz","drwz","dxf","pdf","matz","frmz","tblz","symz"}){
        const QString type=QString::fromLatin1(extension);
        auto* button=new QToolButton(files_page);
        button->setText(type);
        button->setStyleSheet(command_button_style());
        if(type=="pdf")button->setIcon(resource_icon("export-pdf"));
        else if(type=="matz")button->setIcon(resource_icon("material"));
        else button->setIcon(native_file_icon(QFileInfo("file."+type)));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setObjectName("fileManagerType_"+type);
        button->setCheckable(true);
        button->setChecked(true);
        type_filters_.insert(type,button);
        actions->addWidget(button);
        connect(button,&QToolButton::toggled,this,[this]{save_type_filters();apply_file_filters();});
    }
    if(purpose_==Purpose::Browse) {
        add_external_filter(files_page);
        actions->addWidget(external_files_);
    }
    files_->header()->setContextMenuPolicy(Qt::CustomContextMenu);connect(files_->header(),&QWidget::customContextMenuRequested,this,[this](const QPoint& point){QMenu menu(this);auto* type=menu.addAction(tr("Show Type column"));type->setCheckable(true);type->setChecked(!files_->isColumnHidden(2));connect(type,&QAction::toggled,this,[this](bool visible){files_->setColumnHidden(2,!visible);save_column_layout();});menu.exec(files_->header()->mapToGlobal(point));});
    new_directory_=new QPushButton(tr("New folder…"),files_page);new_directory_->setObjectName("fileManagerNewDirectory");new_directory_->setIcon(resource_icon("web-folder"));new_directory_->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);
    connect(new_directory_,&QPushButton::clicked,this,[this]{create_directory(current_directory_);});
    const auto operation=[&](const QString& text,const char* name){auto* button=new QPushButton(text,files_page);button->setObjectName(name);button->setSizePolicy(QSizePolicy::Maximum,QSizePolicy::Fixed);actions->addWidget(button);return button;};
    auto* thumbnail_size=new QSlider(Qt::Horizontal,files_page);thumbnail_size->setObjectName("fileManagerThumbnailSize");thumbnail_size->setRange(48,192);thumbnail_size->setMinimumWidth(80);thumbnail_size->setToolTip(tr("Velikost náhledů"));thumbnail_size->setAccessibleName(tr("Velikost náhledů"));actions->addWidget(thumbnail_size,1);
    int initial_size=96;if(!column_settings_path(settings_).isEmpty()){QSettings layout(column_settings_path(settings_),QSettings::IniFormat);initial_size=layout.value("Thumbnails/ColumnSize",std::max(96,layout.value("Thumbnails/Size",96).toInt())).toInt();}thumbnail_size->setValue(initial_size);files_->setIconSize({thumbnail_size->value(),thumbnail_size->value()});
    connect(thumbnail_size,&QSlider::valueChanged,this,[this](int size){files_->setIconSize({size,size});files_->setColumnWidth(file_preview_column,size+4);if(!column_settings_path(settings_).isEmpty()){QSettings layout(column_settings_path(settings_),QSettings::IniFormat);layout.setValue("Thumbnails/ColumnSize",size);}});
    actions->addWidget(new_directory_);
    copy_=operation(tr("Kopírovat do pracovního adresáře"),"fileManagerCopy");copy_->setIcon(resource_icon("file-copy"));
    move_=operation(tr("Přesunout do pracovního adresáře"),"fileManagerMove");move_->setIcon(resource_icon("file-move"));
    auto* batch_rename=operation(tr("Batch rename…"),"fileManagerBatchRename");
    batch_rename->setIcon(resource_icon("rename"));
    batch_rename->setEnabled(false);
    batch_rename->setToolTip(tr("Check at least two .prtz, .asmz, .drwz or .toolz files in the same writable folder."));
    remove_=operation(tr("Smazat…"),"fileManagerDelete");remove_->setIcon(resource_icon("delete"));files_layout->addLayout(actions);
    for(auto* button:{new_directory_,copy_,move_,batch_rename,remove_}) {
        button->setStyleSheet(QStringLiteral(
            "QPushButton:enabled{background:#00D1FF;color:#102027;border:1px solid #008DAA;border-radius:2px;padding:3px 6px;}"
            "QPushButton:enabled:hover{background:#64E2FF;border-color:#00A2C0;}"
            "QPushButton:enabled:pressed{background:#00AFCF;}"
            "QPushButton:enabled:focus{border:1px solid #102027;}"));
        // Keep the five distinct resource silhouettes readable against azure.
        QIcon icon;
        for(int size:{18,36,54}) {
            auto mask=button->icon().pixmap(size,size);
            QPainter paint(&mask);paint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            paint.fillRect(mask.rect(),button==remove_?QColor("#A21612"):QColor("#102027"));paint.end();
            icon.addPixmap(mask);
        }
        button->setIcon(icon);button->setIconSize({18,18});
    }
    connect(copy_,&QPushButton::clicked,this,[this]{copy_selected(false);});connect(move_,&QPushButton::clicked,this,[this]{copy_selected(true);});connect(remove_,&QPushButton::clicked,this,&FileManagerTab::delete_selected);
    files_->setItemDelegate(new ParameterDelegate([this](const QModelIndex& index){save_parameter(index);},gallery,files_));
    static_cast<FileTable*>(files_)->preview_requested=[this](const QModelIndex& index){
        auto* item=files_->itemFromIndex(index);if(!item)return;const QString file=item->data(0,Qt::UserRole).toString();
        const QString suffix=QFileInfo(file).suffix().toLower();
        if(QStringList{"step","stp","iges","igs","dxf"}.contains(suffix)&&preview_file_requested){preview_file_requested(file);return;}
        const QString thumbnail=item->data(0,Qt::UserRole+4).toString();if(thumbnail.isEmpty())return;
        auto* dialog=new ImagePreviewDialog(tr("Náhled"),window());dialog->setObjectName("fileManagerImagePreview");dialog->setAttribute(Qt::WA_DeleteOnClose);
        auto* image=new QLabel(dialog);image->setAlignment(Qt::AlignCenter);image->setPixmap(QPixmap(thumbnail).scaled(720,540,Qt::KeepAspectRatio,Qt::SmoothTransformation));dialog->content_layout()->addWidget(image);dialog->set_initial_size({760,600});dialog->show();
    };
    connect(files_,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem* item,int column){
        if(refreshing_files_||column!=0||!item->isSelected())return;QSignalBlocker block(files_);
        for(auto* selected:files_->selectedItems())if(!selected->parent())selected->setCheckState(0,item->checkState(0));
    });
    auto* layout_timer=new QTimer(this);layout_timer->setSingleShot(true);layout_timer->setInterval(250);
    connect(files_->header(),&QHeaderView::sectionMoved,layout_timer,qOverload<>(&QTimer::start));
    connect(files_->header(),&QHeaderView::sectionResized,layout_timer,qOverload<>(&QTimer::start));
    connect(layout_timer,&QTimer::timeout,this,[this]{if(!refreshing_files_)save_column_layout();});
    views_->addTab(files_page,resource_icon("file-manager"),tr("Soubory"));views_->setCurrentIndex(settings_.file_manager.default_view=="files"?1:0);splitter->addWidget(source_panel);splitter->addWidget(views_);splitter->setStretchFactor(0,0);splitter->setStretchFactor(1,1);splitter->setSizes({270,900});root->addWidget(splitter,1);
    if(purpose_==Purpose::Browse)
        add_pdm_lab(views_,settings_.language,[this](const QString& path){navigate(path);},tr("Unavailable source"));
    if(purpose_!=Purpose::Browse) {
        files_->setSelectionMode(QAbstractItemView::SingleSelection);
        files_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        for(auto* button:{new_directory_,copy_,move_,batch_rename,remove_})button->hide();
        filters_->hide();source_settings->setVisible(false);
        for(auto it=type_filters_.begin();it!=type_filters_.end();++it)
            it.value()->setVisible(purpose_==Purpose::DxfBlock?it.key()=="dxf":
                it.key()=="prtz"||(purpose_==Purpose::Component&&it.key()=="asmz"));
        connect(files_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){
            select_component_file(item?item->data(0,Qt::UserRole).toString():QString{});
        });
    } else {
        const auto can_batch_rename=[this](const QStringList& paths){
            return paths.size()>1 && batch_file_rename_requested &&
                std::ranges::all_of(paths,[this](const QString& entry){
                    const QFileInfo info(entry);
                    return info.isFile() && info.absolutePath()==current_directory_ &&
                        QStringList{"prtz","asmz","drwz","toolz"}.contains(info.suffix().toLower());
                }) && file_manager_can_write(settings_,working_directory_,current_directory_);
        };
        // Group checkbox gestures block the widget signals. Observe the model and
        // evaluate the checked paths once after the whole gesture.
        auto* batch_update=new QTimer(this);
        batch_update->setSingleShot(true);
        connect(files_->model(),&QAbstractItemModel::dataChanged,this,
            [this,batch_update](const QModelIndex& first,const QModelIndex&,const QList<int>& roles){
                if(!refreshing_files_ && first.column()==0 && roles.contains(Qt::CheckStateRole))
                    batch_update->start(0);
            });
        connect(files_->model(),&QAbstractItemModel::modelReset,batch_rename,[batch_rename]{batch_rename->setEnabled(false);});
        connect(batch_update,&QTimer::timeout,this,[this,batch_rename,can_batch_rename]{
            batch_rename->setEnabled(can_batch_rename(selected_paths()));
        });
        connect(batch_rename,&QPushButton::clicked,this,[this,can_batch_rename]{
            const auto paths=selected_paths();
            if(can_batch_rename(paths))batch_file_rename_requested(paths);
        });
        files_->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(files_,&QWidget::customContextMenuRequested,this,[this,can_batch_rename](const QPoint& point){
            auto* item=files_->itemAt(point);
            if(item&&item->parent()&&item->data(0,familyRowRole).isValid()) {
                files_->setCurrentItem(item);
                QMenu menu(this);menu.setObjectName("fileManagerComponentMenu");
                auto* open=menu.addAction(resource_icon("open"),tr("Otevřít"));
                auto* copy=menu.addAction(resource_icon("file-copy"),tr("Kopírovat do pracovního adresáře"));
                const auto path=item->parent()->data(0,Qt::UserRole).toString();
                if(component_menu_requested&&accepts_component(path)) {
                    FileManagerChoice choice;
                    if(catalogue_choice(item,choice))component_menu_requested(&menu,path,choice);
                }
                const auto* picked=menu.exec(files_->viewport()->mapToGlobal(point));
                if(picked==open||picked==copy)activate_choice(files_->currentItem(),picked==copy);
                return;
            }
            const QString path=item?item->data(0,Qt::UserRole).toString():current_directory_;
            const QFileInfo file(path);
            if(file.isDir()){
                QMenu menu(this);menu.setObjectName("fileManagerDirectoryMenu");
                add_paste_action(menu,path);
                add_directory_backup_action(menu,path);
                add_storage_action(menu,this,settings_,file_manager_source_policy(settings_,path),path);
                script_actions(menu,this,settings_,file);
                proe_actions(menu,this,settings_,file);
                if(!menu.isEmpty())menu.exec(files_->viewport()->mapToGlobal(point));
                return;
            }
            if(!file.isFile())return;
            const auto checked=selected_paths();
            const bool single=files_->selectedItems().size()<=1 &&
                (checked.isEmpty()||(checked.size()==1&&checked.front()==path));
            const bool native=QStringList{"prtz","asmz","drwz","frmz","tblz","symz","toolz"}.contains(file.suffix().toLower());
            QMenu menu(this);menu.setObjectName("fileManagerComponentMenu");
            if(native||file.suffix().compare("matz",Qt::CaseInsensitive)==0){
                auto* open=menu.addAction(resource_icon("open"),tr("Otevřít"));
                open->setObjectName("fileManagerOpenFile");
                open->setEnabled(static_cast<bool>(open_file_requested));
                connect(open,&QAction::triggered,this,[this,item]{activate_choice(item,false);});
                menu.addSeparator();
            }
            const bool batch=checked.contains(path) && can_batch_rename(checked);
            auto* rename=menu.addAction(resource_icon("rename"),batch?tr("Batch rename…"):tr("Přejmenovat…"));
            rename->setObjectName("fileManagerRenameFile");
            rename->setEnabled(batch || (single && (!native || native_file_rename_requested) &&
                file_manager_can_write(settings_,working_directory_,file.absolutePath())));
            auto* copy_name=menu.addAction(resource_icon("file-copy"),tr("Copy name"));
            copy_name->setObjectName("fileManagerCopyName");copy_name->setEnabled(single);
            copy_name->setToolTip(tr("Copy the file name without its extension."));
            connect(copy_name,&QAction::triggered,this,[file]{
                const auto base=file.completeBaseName();
                QApplication::clipboard()->setText(base.isEmpty()?file.fileName():base);
            });
            if(single)add_storage_action(menu,this,settings_,file_manager_source_policy(settings_,path),path);
            menu.addSeparator();
            const QString pattern = cad_files::exclusion(file);
            auto* hide_type = menu.addAction(resource_icon("filter"), tr("Přidat do filtru (%1)").arg(pattern));
            hide_type->setObjectName("fileManagerFilterExtension");
            hide_type->setEnabled(single && !pattern.isEmpty() && file_manager_can_write(settings_, working_directory_, file.absolutePath()));
            hide_type->setToolTip(tr("Skrýt soubory odpovídající %1 v tomto adresáři.").arg(pattern));
            connect(hide_type, &QAction::triggered, this, [this, path] { add_file_type_filter(path); });
            connect(rename,&QAction::triggered,this,[this,path,file,native,batch,checked]{
                if(!file_manager_can_write(settings_,working_directory_,file.absolutePath()))return;
                if(batch){batch_file_rename_requested(checked);return;}
                if(native){if(native_file_rename_requested)native_file_rename_requested(path);return;}
                auto* dialog=new PathNameDialog(tr("Přejmenovat…"),file.fileName(),
                    [this,path,file](const QString& name){
                        if(name==file.fileName())return;
                        if(!file_manager_can_write(settings_,working_directory_,file.absolutePath()))
                            throw std::runtime_error(tr("The destination is read-only or protected.").toStdString());
                        const QString target=file.dir().filePath(name);
                        if(QFileInfo::exists(target))
                            throw std::runtime_error(tr("A file with this name already exists.").toStdString());
                        QFile source(path);
                        if(!QFileInfo(path).isFile()||!source.rename(target))
                            throw std::runtime_error(tr("The file could not be renamed: %1").arg(source.errorString()).toStdString());
                        if(current_directory_==file.absolutePath())refresh_directory();
                    },window());
                dialog->setObjectName("fileManagerRenameDialog");dialog->setAttribute(Qt::WA_DeleteOnClose);
                dialog->findChild<QLineEdit*>("pathName")->setSelection(0,
                    file.completeBaseName().isEmpty()?file.fileName().size():file.completeBaseName().size());
                dialog->show();
            });
            if(single)proe_actions(menu,this,settings_,file);
            if(single&&accepts_component(path)&&component_menu_requested) {
                FileManagerChoice choice;
                if(!item||!item->data(0,familyOwnerRole).isValid()||catalogue_choice(item,choice)) {
                    menu.addSeparator();
                    component_menu_requested(&menu,path,choice);
                }
            }
            menu.exec(files_->viewport()->mapToGlobal(point));
        });
    }
}

bool FileManagerTab::accepts_component(const QString& path) const {
    const QFileInfo file(path);if(!file.isFile())return false;
    if(purpose_==Purpose::DxfBlock)return file.suffix().compare("dxf",Qt::CaseInsensitive)==0;
    if(purpose_==Purpose::Skeleton)return file.fileName().endsWith("_skeleton.prtz",Qt::CaseInsensitive);
    return file.suffix().compare("prtz",Qt::CaseInsensitive)==0||file.suffix().compare("asmz",Qt::CaseInsensitive)==0;
}
QString FileManagerTab::selected_component_file() const {
    return accepts_component(selected_component_)?selected_component_:QString{};
}
void FileManagerTab::select_component_file(const QString& path) {
    const QString selected=accepts_component(path)?QFileInfo(path).absoluteFilePath():QString{};
    if(!selected.isEmpty()&&clean_path(QFileInfo(selected).absolutePath())!=current_directory_)
        navigate(QFileInfo(selected).absolutePath());
    if(selected==selected_component_)return;
    selected_component_=selected;
    if(!selected.isEmpty()) {
        QSignalBlocker block(files_);
        for(int i=0;i<files_->topLevelItemCount();++i) {
            auto* item=files_->topLevelItem(i);
            if(item->data(0,Qt::UserRole).toString()!=selected)continue;
            files_->setCurrentItem(item);files_->scrollToItem(item);break;
        }
        views_->setCurrentIndex(1);
    }
    if(component_selection_changed)component_selection_changed(selected);
}

// Install only the initial category labels and icons, never product files.
// A later version must not repopulate renamed or intentionally removed folders.
static void prepare_manufacturer_library(const ApplicationSettings& settings,const FileManagerSource& source){
    if(settings.installation_root.isEmpty()||!source.factory||source.id!="manufacturers"||source.read_only)return;
    const auto target=QDir(settings.installation_root).filePath("config/lib/03-MANUFACTURERS");
    if(source.resolved_path!=target||QFileInfo::exists(target))return;
    const QDir starter(QFileInfo(settings.base_config_path).absoluteDir().filePath("lib/03-MANUFACTURERS"));
    if(!starter.exists("0000-index/metadata.ini"))return;
    const auto parent=QFileInfo(target).absolutePath();
    if(!QDir().mkpath(parent))return;
    QTemporaryDir pending(QDir(parent).filePath(".manufacturer-XXXXXX"));
    if(!pending.isValid())return;
    const auto seed_index=[&](const QString& sub){
        const QDir from(starter.filePath(sub));
        if(!from.exists("metadata.ini"))return true;
        const QDir to(pending.filePath(sub));
        if(!QDir().mkpath(to.path()))return false;
        for(const auto* name:{"metadata.ini","logo-text.svg","logo-text.png"}){
            const QFileInfo file(from.filePath(name));
            if(file.exists()&&(file.isSymLink()||!QFile::copy(file.filePath(),to.filePath(name))))return false;
        }
        return true;
    };
    if(!seed_index("0000-index"))return;
    for(const auto& name:starter.entryList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks)){
        if(name!="0000-index"&&!seed_index(name+"/0000-index"))return;
    }
    if(QDir().rename(pending.path(),target))pending.setAutoRemove(false);
}

void FileManagerTab::rebuild_sources(){
    prepare_company_logo(settings_.default_company_logo());
    navigation_->initialized.clear();
    current_source_=-1;
    select_catalogue(nullptr);
    for(auto* button:{factory_catalogues_,engineering_catalogues_,manufacturer_catalogues_,catalogues_})button->hide();
    loading_->tree=false;loading_->update();
    delete factory_tree_;factory_tree_=nullptr;
    delete user_tree_;user_tree_=nullptr;
    while(source_stack_->count()){auto* page=source_stack_->widget(0);source_stack_->removeWidget(page);delete page;}sources_.clear();
    FileManagerSource working;working.id="working";working.name=tr("Pracovní adresář");working.path=working_directory_;working.resolved_path=working_directory_;working.enabled=true;working.read_only=false;working.factory=true;
    QVector<FileManagerSource> all{working};for(const auto& source:settings_.file_manager.sources)if(source.enabled)all.push_back(source);
    // Global Settings > CAM owns these paths. Navigation shortcuts must not add
    // persisted File Manager sources or override an existing source's permissions.
    const auto native=std::ranges::find(all,QStringLiteral("native"),&FileManagerSource::id);
    auto position=native==all.end()?all.size():std::distance(all.begin(),native)+1;
    const auto add_cam=[&](const QString& key,const QString& name){
        const auto path=settings_.resolved_paths.value(key);
        if(path.isEmpty())return;
        all.insert(position++,FileManagerSource{"cam:"+key,name,settings_.configured_paths.value(key),path,true,true,true});
    };
    add_cam("CamMachines",settings_.text("file_manager.cam.machines","Machines"));
    add_cam("CamTools",settings_.text("file_manager.cam.tools","Tools"));
    add_cam("CamFixtures",settings_.text("file_manager.cam.fixtures","Workholding"));
    for(const auto& source:all){
        prepare_manufacturer_library(settings_,source);
        if(source.factory && source.id=="directory_prototypes" && !source.read_only)
            prepare_directory_prototypes(settings_.installation_root,settings_.base_config_path,source.resolved_path);
        add_source_page(source);
    }
    refresh_source_labels();
}

void FileManagerTab::add_source_page(const FileManagerSource& source){
        auto* tree=new FolderTree<QTreeView>(source_stack_);tree->setObjectName(QStringLiteral("fileManagerSourceTree_%1").arg(source.id));tree->setHeaderHidden(true);tree->setAnimated(false);tree->setIconSize({28,28});tree->setItemDelegate(new DirectoryTreeDelegate(tree));tree->setContextMenuPolicy(Qt::CustomContextMenu);
        auto* proxy=new DirectoryTreeFilter(settings_.language,settings_.file_manager.hidden_patterns,tree);
        QToolButton* group=nullptr;
        if(source.id!="working"&&!source.id.startsWith("filesystem:")){
            if(source.factory&&source.id=="engineering_tables")group=engineering_catalogues_;
            else if(source.factory&&source.id=="manufacturers")group=manufacturer_catalogues_;
            else group=source.factory?factory_catalogues_:catalogues_;
            group->show();
        }
        source_stack_->insertWidget(sources_.size(),tree);
        const int row=sources_.size();
        sources_.push_back({source,nullptr,proxy,tree,group});
        install_directory_model(row);
        const auto save_branch=[this,row,tree](const QModelIndex& idx){
            navigation_->set_open(sources_.at(row).source,idx.data(QFileSystemModel::FilePathRole).toString(),tree->isExpanded(idx));
        };
        connect(tree,&QTreeView::expanded,tree,save_branch);
        connect(tree,&QTreeView::collapsed,tree,save_branch);
        tree->setExpandsOnDoubleClick(true);
        const auto open=[this,row,proxy](const QModelIndex& selected){
            const auto info=sources_.at(row).model->fileInfo(proxy->mapToSource(selected));
            if(info.isDir()&&info.absoluteFilePath()!=current_directory_)
                navigate_to(info.absoluteFilePath(),true,NavigationOrigin::Tree);
        };
        connect(tree,&QTreeView::clicked,this,open);
        connect(tree,&QTreeView::activated,this,open);
        connect(tree,&QTreeView::customContextMenuRequested,this,[this,tree](const QPoint& point){show_tree_menu(tree,point);});
}

void FileManagerTab::install_directory_model(int row){
        auto& page=sources_[row];
        auto* tree=page.tree;
        auto* proxy=page.proxy;
        auto* previous=page.model;
        auto* model=new DirectoryFileSystemModel(tree);
        QDir::Filters filters=QDir::Dirs|QDir::NoDotAndDotDot;
        if(settings_.file_manager.show_hidden)filters|=QDir::Hidden|QDir::System;
        model->setFilter(filters);
        // Defer watching CAM shares until the group is expanded or a path is opened.
        const bool deferred=cam_library(page.source)&&!previous;
        if(!deferred)model->setRootPath(page.source.resolved_path);
        page.model=model;
        proxy->setSourceModel(model);
        delete previous;
        proxy->sort(0,Qt::AscendingOrder);
        if(tree->model()!=proxy)tree->setModel(proxy);
        if(!deferred)tree->setRootIndex(proxy->mapFromSource(model->index(page.source.resolved_path)));
        for(int column=1;column<proxy->columnCount();++column)tree->hideColumn(column);
        navigation_->initialized.remove(row);
        model->loading_changed=[this]{update_loading_activity();};
        connect(model,&QFileSystemModel::directoryLoaded,tree,[this,row,tree,model,proxy](const QString& directory){
            if(source_stack_->currentWidget()!=tree)return;
            restore_branches(row,directory);
            if(!path_belongs_to(current_directory_,clean_path(directory)))return;
            // Ancestors arrive asynchronously and can move a deep selection
            // below the viewport after the initial navigation scroll.
            QTimer::singleShot(0,model,[this,tree,model,proxy]{
                if(source_stack_->currentWidget()!=tree)return;
                const auto current=proxy->mapFromSource(model->index(current_directory_));
                for(auto parent=current.parent();parent.isValid()&&parent!=tree->rootIndex();parent=parent.parent())
                    if(!tree->isExpanded(parent))return;
                if(current.isValid()&&tree->currentIndex()==current)tree->scrollTo(current);
            });
        });
}

int FileManagerTab::source_index_for(const QString& path)const{
    int best=-1;qsizetype length=-1;for(int i=0;i<sources_.size();++i)if(path_belongs_to(path,sources_.at(i).source.resolved_path)&&sources_.at(i).source.resolved_path.size()>length){best=i;length=sources_.at(i).source.resolved_path.size();}return best;
}

void FileManagerTab::refresh_source_labels(){
    if(!catalogues_)return;
    const auto colors=palette();
    const auto style=QStringLiteral("QToolButton {padding:3px 6px;border:1px solid %1;border-radius:2px;background:%2;color:%3;}")
        .arg(colors.mid().color().name(),colors.button().color().name(),colors.buttonText().color().name())+command_button_style();
    const auto present=[&](QToolButton* button,const QString& text,QIcon icon,const QString& tooltip){
        const auto image=icon.pixmap(button->iconSize()-QSize(2,2),button->devicePixelRatioF());
        if(!image.isNull())icon.addPixmap(catalogue_tile(image,colors.base(),button->iconSize()),QIcon::Normal,QIcon::On);
        button->setStyleSheet(style);
        button->setText(text);
        button->setIcon(icon);
        button->setToolTip(tooltip);
    };
    const auto tooltip=tr("Show the sources in the tree");
    present(factory_catalogues_,"ZIMA-CAD",application_icon(),tooltip);
    present(catalogues_,tr("My sources"),QIcon(resource_icon("my-sources").pixmap(48,48)),tooltip);
    for(const auto& page:sources_){
        if(page.group!=engineering_catalogues_&&page.group!=manufacturer_catalogues_)continue;
        const auto info=source_presentation(page.source,settings_,palette());
        present(page.group,info.label,info.icon,info.tooltip);
    }
    if(factory_tree_)factory_tree_->refresh_labels();
    if(user_tree_)user_tree_->refresh_labels();
}

void FileManagerTab::model_saved(const QString& path){
    const QFileInfo saved(path);
    if(saved.absolutePath()!=current_directory_)return;
    native_parameter_cache_.remove(saved.absoluteFilePath());
    // Saving is not navigation. A hidden tab can receive several saves or
    // a full project settings reload before the user next sees its list.
    if(isVisible())refresh_directory();
    else saved_model_refresh_pending_=true;
}

void FileManagerTab::showEvent(QShowEvent* event){
    QWidget::showEvent(event);
    if(saved_model_refresh_pending_)refresh_directory();
    remember_navigation();
}

void FileManagerTab::remember_navigation(){
    if(!isVisible()||!navigation_->layout||navigation_->restoring||current_source_<0)return;
    navigation_->layout->setValue("Navigation/Last",navigation_location());
}

QStringList FileManagerTab::navigation_location()const{
    const auto* view=source_stack_->currentWidget();
    const QString group=view==factory_tree_?"factory":view==user_tree_?"user":QString{};
    return {tree_source_id_,tree_root_,current_directory_,group};
}

void FileManagerTab::restore_navigation_state(const QStringList& last){
    const QScopedValueRollback restoring(navigation_->restoring,true);
    tree_root_=working_directory_;tree_source_id_="working";
    QString folder=working_directory_;
    if(last.size()==4&&QDir::isAbsolutePath(last[1])&&QDir::isAbsolutePath(last[2])&&path_belongs_to(last[2],last[1])){
        const auto& id=last[0];
        const auto& root=last[1];
        // Never reinterpret a disabled or repointed catalogue as a filesystem
        // root. A previous working directory can still be browsed independently.
        const bool same_source=std::any_of(sources_.cbegin(),sources_.cend(),[&](const auto& page){
            return page.source.id==id&&page.source.resolved_path==root;
        });
        if(same_source||id=="working"||(id=="filesystem:"+root&&QDir(root).isRoot())){
            const QFileInfo target(last[2]);
            if(target.isDir()&&target.isReadable()){
                folder=last[2];
                if(same_source){tree_root_=root;tree_source_id_=id;}
            }
        }
    }
    navigate(folder);
    if(last.value(3)=="factory"&&!factory_catalogues_->isHidden()&&tree_source_id_!="manufacturers")show_catalogue_tree(factory_catalogues_,true);
    if(last.value(3)=="user"&&!catalogues_->isHidden())show_catalogue_tree(catalogues_,true);
}

void FileManagerTab::restore_branches(int row,const QString& loaded){
    if(!navigation_->layout)return;
    const auto& page=sources_.at(row);
    const auto& state=navigation_->branches(page.source);
    if(!state.saved||(!loaded.isEmpty()&&!state.open.contains(loaded)))return;
    const QScopedValueRollback restoring(navigation_->restoring,true);
    // Only descend into rows published by the filtered model. Never resolve a
    // stored branch directly, or walk a collapsed remote subtree.
    const auto visit=[&](auto&& self,const QModelIndex& index)->void{
        if(!index.isValid())return;
        const auto path=index.data(QFileSystemModel::FilePathRole).toString();
        const bool open=state.open.contains(path);
        page.tree->setExpanded(index,open);
        if(open)for(int i=0;i<page.proxy->rowCount(index);++i)self(self,page.proxy->index(i,0,index));
    };
    // A directoryLoaded notification only needs to restore that subtree.
    visit(visit,page.proxy->mapFromSource(page.model->index(loaded.isEmpty()?page.source.resolved_path:loaded)));
}

void FileManagerTab::navigate_home(){
    tree_root_=working_directory_;tree_source_id_="working";navigate(working_directory_);
}

void FileManagerTab::navigate_source(int index){
    if(index<0||index>=sources_.size())return;
    const auto source=sources_[index].source;
    if(!QFileInfo(source.resolved_path).isDir()){navigate(source.resolved_path);return;}
    source_stack_->setCurrentWidget(sources_.at(index).tree);
    tree_root_=source.resolved_path;tree_source_id_=source.id;navigate(tree_root_);
}

void FileManagerTab::restore_navigation(int index){
    const auto location=history_.at(index);history_index_=index;
    tree_root_=location.root;tree_source_id_=location.source;navigate(location.path,false);
}

void FileManagerTab::sync_navigation_tree(NavigationOrigin origin){
    const auto target=current_directory_;
    int source=-1;
    if(!tree_root_.isEmpty()&&path_belongs_to(target,tree_root_))
        for(int i=0;i<sources_.size();++i)if(sources_[i].source.id==tree_source_id_){source=i;break;}
    if(source<0){
        // Outside a focused root, show the complete configured source. Home
        // remains an explicit focus action, not an automatic navigation trap.
        qsizetype length=-1;
        for(int i=0;i<sources_.size();++i){const auto& candidate=sources_[i].source;
            if(candidate.id!="working"&&path_belongs_to(target,candidate.resolved_path)&&candidate.resolved_path.size()>length){source=i;length=candidate.resolved_path.size();}}
        if(source>=0){tree_root_=sources_[source].source.resolved_path;tree_source_id_=sources_[source].source.id;}
    }
    if(source<0){
        // Explicit navigation outside configured sources uses a transient
        // volume tree. Up stays inside the displayed root; this fallback does
        // not change Home or the independent configured-source write policy.
        QDir root(target);while(root.cdUp()){}
        FileManagerSource volume;volume.id="filesystem:"+root.absolutePath();
        volume.name=QDir::toNativeSeparators(root.absolutePath());
        volume.path=root.absolutePath();volume.resolved_path=volume.path;
        volume.enabled=true;volume.read_only=true;
        add_source_page(volume);refresh_source_labels();source=sources_.size()-1;
        tree_root_=volume.resolved_path;tree_source_id_=volume.id;
    }
    auto& page=sources_[source];
    auto* group=dynamic_cast<CatalogueTree*>(source_stack_->currentWidget());
    current_source_=source;
    select_catalogue(page.group);
    if(!group||!group->includes(source))source_stack_->setCurrentWidget(page.tree);
    // Keep the focused project or source root stable while navigating its
    // descendants. Expand the actual ancestry and select the current folder.
    page.model->setRootPath(tree_root_);
    static_cast<DirectoryTreeFilter*>(page.proxy)->set_visible_root(tree_root_,target);
    // The clicked item is already visible and selected. Let Qt handle the
    // branch indicator and double-click without changing the open branches.
    if(origin==NavigationOrigin::Tree){update_loading_activity();return;}
    if(group&&group->includes(source)){
        group->focus(source,target);update_loading_activity();return;
    }
    const auto root=page.proxy->mapFromSource(page.model->index(tree_root_));
    const auto index=page.proxy->mapFromSource(page.model->index(target));
    page.tree->setRootIndex(root.parent());
    for(auto ancestor=index;ancestor.isValid()&&ancestor!=root.parent();ancestor=ancestor.parent())page.tree->expand(ancestor);
    page.tree->setCurrentIndex(index);page.tree->scrollTo(index);
    if(!navigation_->initialized.contains(source)){
        navigation_->initialized.insert(source);
        restore_branches(source);
    }
    update_loading_activity();
}

void FileManagerTab::navigate(const QString& requested,bool track_history){
    navigate_to(requested,track_history,NavigationOrigin::Command);
}

void FileManagerTab::navigate_to(const QString& requested,bool track_history,NavigationOrigin origin){
    const QString target=clean_path(requested);if(!QFileInfo(target).isDir()){if(QFileInfo(target).isFile()){open_entry(target);return;}QMessageBox::warning(this,tr("Správce souborů"),tr("Adresář neexistuje: %1").arg(target));return;}
    LoadingState::Scope loading(*loading_);
    current_directory_=target;sync_navigation_tree(origin);
    home_->setToolTip(tr("Domů")+QLatin1Char('\n')+QDir::toNativeSeparators(working_directory_));
    current_path_->setText(QDir::toNativeSeparators(current_directory_));current_path_->setToolTip(current_path_->text());
    if(track_history){while(history_.size()>history_index_+1)history_.removeLast();const NavigationLocation location{target,tree_root_,tree_source_id_};if(history_.isEmpty()||history_.last()!=location){history_.push_back(location);history_index_=history_.size()-1;}}
    back_->setEnabled(history_index_>0);forward_->setEnabled(history_index_+1<history_.size());
    QDir parent(target);up_->setEnabled(target!=tree_root_&&parent.cdUp()&&path_belongs_to(parent.absolutePath(),tree_root_));
    refresh_directory();
    remember_navigation();
}

void FileManagerTab::refresh_directory(){
    saved_model_refresh_pending_=false;
    LoadingState::Scope loading(*loading_);
    refresh_type_filters();refresh_overview();refresh_files();update_actions();
    refresh_tab_title();
}

void FileManagerTab::refresh_tab_title(){
    tab_title_=tr("Soubory – %1").arg(directory_label(current_directory_,settings_.language));
    const auto branding=directory_branding(current_directory_);
    const bool wide=branding.mode==DirectoryBrandingMode::LogoOnly;
    tab_logo_=branding.path.isEmpty()?QPixmap{}:branding_pixmap(branding.path,{wide?140:22,22},palette(),devicePixelRatioF(),!wide);
    logo_only_=wide&&!tab_logo_.isNull();
    if(title_changed)title_changed(tab_title_);
}

void FileManagerTab::update_document_tab(QTabBar* tabs,int index)const{
    tabs->setTabToolTip(index,tab_title_);
    tabs->setAccessibleTabName(index,tab_title_);
    tabs->setTabText(index,logo_only_?QString{}:tab_title_.left(60));
    tabs->setTabIcon(index,logo_only_?QIcon{}:tab_logo_.isNull()?resource_icon("file-manager"):QIcon(tab_logo_));
    auto* logo=qobject_cast<QLabel*>(tabs->tabButton(index,QTabBar::LeftSide));
    if(logo_only_){
        if(!logo){
            logo=new QLabel(tabs);
            logo->setObjectName("fileManagerTabLogo");
            logo->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        logo->setPixmap(tab_logo_);
        logo->setFixedSize(tab_logo_.deviceIndependentSize().toSize());
        tabs->setTabButton(index,QTabBar::LeftSide,logo);
        logo->show();
    }else if(logo){
        tabs->setTabButton(index,QTabBar::LeftSide,nullptr);
        logo->deleteLater();
    }
}

void FileManagerTab::refresh_overview_header(){
    QSettings metadata(metadata_path(current_directory_),QSettings::IniFormat);const bool project=is_project_directory(current_directory_);
    const QString title=project?translated_value(metadata,"Project/Title",settings_.language):QString{};
    project_title_->setText(title.isEmpty()?directory_label(current_directory_,settings_.language):title);
    QStringList details;
    if(project){
        const QString number=metadata.value("Project/Number").toString().trimmed(),customer=metadata.value("Project/Customer").toString().trimmed(),description=translated_value(metadata,"Project/Description",settings_.language);
        if(!number.isEmpty())details<<tr("Číslo projektu: %1").arg(number);if(!customer.isEmpty())details<<tr("Zákazník: %1").arg(customer);if(!description.isEmpty())details<<description;
    }
    project_details_->setText(details.join(QStringLiteral("\n")));project_details_->setVisible(!details.isEmpty());
    const QString preview=project?first_existing_image(current_directory_,metadata.value("Project/Preview").toString(),settings_.language,{"01"}):QString{};
    project_image_->setVisible(!preview.isEmpty());project_image_->setPixmap(preview.isEmpty()?QPixmap{}:QIcon(preview).pixmap({640,220}));
    QString logo=first_existing_image(current_directory_,project?metadata.value("Project/Logo").toString():metadata.value("Directory/Logo").toString(),settings_.language,{"logo-text","logo","ZIMA-Engineering"});if(logo.isEmpty())logo=settings_.file_manager.company_logo;
    project_logo_->setVisible(!logo.isEmpty());project_logo_->setPixmap(logo.isEmpty()?QPixmap{}:branding_pixmap(logo,project_logo_->size(),palette()));
}

void FileManagerTab::sync_overview_theme(){
    if(!overview_web_)return;
    const auto colors=palette();const bool dark=colors.color(QPalette::Window).lightness()<128;
    QString source=QStringLiteral("document.documentElement.dataset.zimaTheme='%1';").arg(dark?"dark":"light");
    for(const auto& entry:{std::pair{"paper",QPalette::Base},std::pair{"text",QPalette::Text},
        std::pair{"muted",QPalette::PlaceholderText},std::pair{"line",dark?QPalette::Midlight:QPalette::Mid},
        std::pair{"head",QPalette::Button},std::pair{"stripe",QPalette::AlternateBase},std::pair{"link",QPalette::Link}})
        source+=QStringLiteral("document.documentElement.style.setProperty('--zima-%1','%2');")
            .arg(QString::fromLatin1(entry.first),colors.color(entry.second).name(QColor::HexRgb));
    const auto website=QUrl::fromUserInput(settings_.file_manager.company_website.trimmed());
    const bool linked=!settings_.file_manager.company_website.trimmed().isEmpty()&&
        website.isValid()&&(website.scheme()=="https"||website.scheme()=="http");
    const auto link=QJsonDocument(QJsonArray{linked?website.toString(QUrl::FullyEncoded):QString{}}).toJson(QJsonDocument::Compact);
    source+=QStringLiteral("{const website=%1[0];document.querySelectorAll('a.reference-brand').forEach(a=>{if(website)a.setAttribute('href',website);else a.removeAttribute('href');});}")
        .arg(QString::fromUtf8(link));
    source="if(location.protocol==='file:'){"+source+"}";
    auto& scripts=overview_web_->page()->scripts();
    const QString name=QStringLiteral("zima-file-manager-theme");
    for(const auto& old:scripts.find(name))scripts.remove(old);
    QWebEngineScript script;script.setName(name);script.setInjectionPoint(QWebEngineScript::DocumentReady);
    script.setWorldId(QWebEngineScript::MainWorld);script.setSourceCode(source);scripts.insert(script);
    overview_web_->page()->runJavaScript(source);
}

void FileManagerTab::changeEvent(QEvent* event){
    QWidget::changeEvent(event);
    if(event->type()==QEvent::PaletteChange){
        sync_overview_theme();
        refresh_source_labels();
        if(project_logo_&&!current_directory_.isEmpty()){refresh_overview_header();refresh_tab_title();}
        if(overview_)for(int row=0;row<overview_->count();++row){
            auto* item=overview_->item(row);
            if(!item->data(Qt::UserRole+1).toBool())item->setIcon(entry_icon(QFileInfo(item->data(Qt::UserRole).toString()),current_directory_,overview_->iconSize().width(),settings_.language));
        }
    }
}

namespace {
QString overview_options(const QString &directory) {
    return QDir(directory).filePath("0000-index/overview.ini");
}

QUrl website_address(const QString &address) {
    const QUrl url(address.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
        (url.scheme() != "https" && url.scheme() != "http"))
        return {};
    return url;
}

class OverviewHtmlEditor final : public zima::ui::PropertiesSubWindow {
  public:
    OverviewHtmlEditor(const QString &path, const QString &text, QWidget *parent)
        : PropertiesSubWindow(QObject::tr("Edit overview HTML"), parent) {
        setObjectName("fileManagerHtmlEditor");
        setProperty("expandBottomTable", true);
        auto *label = new QLabel(QDir::toNativeSeparators(path), this);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        content_layout()->addWidget(label);
        editor_ = new QPlainTextEdit(this);
        editor_->setObjectName("fileManagerHtmlSource");
        editor_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        editor_->setPlainText(text);
        content_layout()->addWidget(editor_, 1);
        set_initial_size({880, 620});
    }
    std::function<bool(const QString &, bool)> save;

  protected:
    bool submit() override { return save(editor_->toPlainText(), editor_->document()->isModified()); }

  private:
    QPlainTextEdit *editor_{};
};
}

QWidget *FileManagerTab::overview_toolbar(QWidget *parent, int tab) {
    auto *bar = new QWidget(parent);
    const QString prefix = tab ? "fileManagerFiles" : "fileManagerOverview";
    bar->setObjectName(prefix + "Toolbar");
    auto *row = new QHBoxLayout(bar);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(4);
    auto &tools = overview_tools_[tab];
    const auto button = [&](const QString &name, const QString &icon, const QString &text, auto action) {
        auto *tool = new QToolButton(bar);
        tool->setObjectName(prefix + name);
        tool->setIcon(resource_icon(icon));
        tool->setAccessibleName(text);
        tool->setToolTip(text);
        connect(tool, &QToolButton::clicked, this, action);
        row->addWidget(tool);
        return tool;
    };
    tools.back = button("Back", "web-back", tr("Zpět"), [this, tab] {
        if (!tab && showing_web() && !reset_web_history_ && overview_web_->history()->canGoBack())
            overview_web_->back();
        else if (!tab && showing_web() && !displayed_address_.isLocalFile())
            refresh_overview(true);
        else
            back_->click();
    });
    tools.forward = button("Forward", "web-forward", tr("Vpřed"), [this, tab] {
        if (!tab && showing_web() && !reset_web_history_ && overview_web_->history()->canGoForward())
            overview_web_->forward();
        else
            forward_->click();
    });
    button("Refresh", "web-refresh", tr("Regenerate overview or refresh files"), [this, tab] {
        if (!tab && showing_web())
            overview_web_->reload();
        else
            refresh_contents();
    });
    tools.address = new QLineEdit(bar);
    tools.address->setObjectName(prefix + "Address");
    tools.address->setPlaceholderText(tr("Website address"));
    tools.address->setAccessibleName(tr("Website address"));
    tools.address->setClearButtonEnabled(true);
    row->addWidget(tools.address, 1);
    const auto go = [this, tab] {
        const auto text = overview_tools_[tab].address->text().trimmed();
        if (QUrl(text).isLocalFile() && QUrl(text) == displayed_address_) {
            views_->setCurrentIndex(0);
            refresh_overview(true);
            return;
        }
        const auto url = website_address(text);
        if (url.isEmpty()) {
            QMessageBox::warning(this, tr("Přehled"),
                                 tr("Enter an HTTP or HTTPS address without login details."));
            return;
        }
        views_->setCurrentIndex(0);
        show_overview_url(url);
    };
    connect(tools.address, &QLineEdit::returnPressed, this, go);
    button("Go", "web-forward", tr("Otevřít"), go);
    tools.pin = button("Pin", "web-pin", tr("Pin website to this folder"), [this, tab] {
        overview_tools_[tab].pin->setChecked(!pinned_website_.isEmpty());
        const auto url = website_address(overview_tools_[tab].address->text());
        if (url.isEmpty()) {
            QMessageBox::warning(this, tr("Přehled"),
                                 tr("Enter an HTTP or HTTPS address without login details."));
            return;
        }
        set_overview_pin(url);
    });
    tools.pin->setPopupMode(QToolButton::MenuButtonPopup);
    auto *menu = new QMenu(tools.pin);
    tools.pin->setMenu(menu);
    tools.unpin = menu->addAction(resource_icon("web-pin"), tr("Unpin website"), this,
                                  [this] { set_overview_pin({}); });
    tools.unpin->setObjectName(prefix + "Unpin");
    menu->addAction(resource_icon("web-home"), tr("Show local overview"), this, [this] {
        views_->setCurrentIndex(0);
        refresh_overview(true);
    });
    menu->addAction(resource_icon("regenerate"), tr("Regenerate overview"), this, [this] {
        views_->setCurrentIndex(0);
        refresh_directory();
    });
    tools.project = menu->addAction(resource_icon("properties"), tr("Projektový přehled"), this, [this] {
        edit_project(current_directory_, !is_project_directory(current_directory_));
    });
    tools.edit = button("EditHtml", "edit", tr("Edit overview HTML"), [this] { edit_overview_html(); });
    return bar;
}

bool FileManagerTab::showing_web() const {
    return overview_web_ && overview_stack_->currentWidget() == overview_web_;
}

void FileManagerTab::update_overview_tools(const QUrl &url) {
    displayed_address_ = url;
    const bool writable = purpose_ == Purpose::Browse && !current_directory_.isEmpty() &&
                          file_manager_can_write(settings_, working_directory_, current_directory_);
    for (auto &tools : overview_tools_) {
        tools.address->setText(url.toString(QUrl::FullyEncoded));
        tools.address->setCursorPosition(0);
        tools.pin->setEnabled(writable || !pinned_website_.isEmpty());
        tools.pin->setPopupMode(writable ? QToolButton::MenuButtonPopup : QToolButton::InstantPopup);
        tools.pin->setCheckable(true);
        tools.pin->setChecked(!pinned_website_.isEmpty());
        tools.unpin->setEnabled(writable && !pinned_website_.isEmpty());
        tools.edit->setEnabled(writable);
        tools.project->setEnabled(writable);
    }
    update_overview_history();
}

void FileManagerTab::update_overview_history() {
    for (auto &tools : overview_tools_) {
        if (!tools.back)
            continue;
        const bool page = &tools == overview_tools_ && showing_web();
        tools.back->setEnabled(history_index_ > 0 ||
                               (page && (!displayed_address_.isLocalFile() ||
                                         (!reset_web_history_ && overview_web_->history()->canGoBack()))));
        tools.forward->setEnabled(history_index_ + 1 < history_.size() ||
                                  (page && !reset_web_history_ && overview_web_->history()->canGoForward()));
    }
}

void FileManagerTab::set_overview_pin(const QUrl &url) {
    const auto directory = current_directory_;
    const auto path = overview_options(directory);
    QString message;
    if (purpose_ != Purpose::Browse || !file_manager_can_write(settings_, working_directory_, directory) ||
        !safe_index_target(path) ||
        !atomic_metadata_update(path, {{"Overview/Url", url.toString(QUrl::FullyEncoded)}}, &message)) {
        QMessageBox::warning(this, tr("Uložení selhalo"),
                             message.isEmpty() ? tr("Metadata nelze atomicky uložit.") : message);
        update_overview_tools(displayed_address_);
        return;
    }
    views_->setCurrentIndex(0);
    refresh_overview();
}

void FileManagerTab::edit_overview_html() {
    const auto directory = current_directory_;
    if (purpose_ != Purpose::Browse || !file_manager_can_write(settings_, working_directory_, directory))
        return;
    auto path = localized_index_file(directory, settings_.language);
    const bool exists = !path.isEmpty();
    if (!exists) {
        const auto language =
            QStringList{"cs", "en", "de", "fr", "ru", "it", "pl","es","pt","zh","ja","ar","fa","he","tr","hi"}.contains(settings_.language)
                ? settings_.language
                : QStringLiteral("en");
        path = QDir(directory).filePath("0000-index/index_" + language + ".html");
    }
    const auto fail = [this, path] {
        QMessageBox::warning(this, tr("Edit overview HTML"),
                             tr("Cannot safely edit this HTML file. Check its permissions, UTF-8 encoding "
                                "and any external changes. %1")
                                 .arg(path));
        return false;
    };
    QFile input(path);
    if (!safe_index_target(path) || exists != input.exists() ||
        (exists && !input.open(QIODevice::ReadOnly))) {
        fail();
        return;
    }
    const auto bytes = exists ? input.readAll() : QByteArray{};
    if (input.error() != QFileDevice::NoError || !bytes.isValidUtf8() || bytes.contains('\0')) {
        fail();
        return;
    }
    input.close();
    const auto text =
        exists ? QString::fromUtf8(bytes)
               : QStringLiteral(
                     "<!doctype html>\n<html lang=\"%1\">\n<head><meta "
                     "charset=\"utf-8\"><title>%2</title></head>\n<body>\n<h1>%2</h1>\n</body>\n</html>\n")
                     .arg(settings_.language.toHtmlEscaped(),
                          directory_label(directory, settings_.language).toHtmlEscaped());
    auto *dialog = new OverviewHtmlEditor(path, text, window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(this, &QObject::destroyed, dialog, &QDialog::reject);
    dialog->save = [this, directory, path, bytes, exists, fail](const QString &html, bool modified) {
        if (exists && !modified)
            return true;
        QFile previous(path);
        if (current_directory_ != directory ||
            !file_manager_can_write(settings_, working_directory_, directory) || !safe_index_target(path) ||
            exists != previous.exists() ||
            (exists && (!previous.open(QIODevice::ReadOnly) || previous.readAll() != bytes ||
                        previous.error() != QFileDevice::NoError)))
            return fail();
        previous.close();
        QByteArray data = html.toUtf8();
        if (bytes.startsWith("\xef\xbb\xbf"))
            data.prepend("\xef\xbb\xbf");
        if (bytes.contains("\r\n"))
            data.replace("\n", "\r\n");
        if (!QDir().mkpath(QFileInfo(path).absolutePath()))
            return fail();
        QSaveFile output(path);
        if (!output.open(QIODevice::WriteOnly) || output.write(data) != data.size() || !output.commit())
            return fail();
        views_->setCurrentIndex(0);
        show_overview_url(QUrl::fromLocalFile(path));
        return true;
    };
    dialog->show();
}

void FileManagerTab::show_overview_url(const QUrl &url) {
    if (!overview_web_) {
        overview_web_ = new QWebEngineView(overview_stack_);
        overview_web_->setObjectName("fileManagerOverviewWeb");
        connect(overview_web_, &QWebEngineView::loadStarted, this, [this] {
            loading_->web = overview_stack_->currentWidget() == overview_web_;
            loading_->update();
        });
        connect(overview_web_, &QWebEngineView::urlChanged, this, [this](const QUrl &location) {
            if (showing_web() && !location.isEmpty())
                update_overview_tools(location);
        });
        connect(overview_web_, &QWebEngineView::loadFinished, this, [this](bool ok) {
            if (ok && showing_web() && reset_web_history_) {
                overview_web_->history()->clear();
                reset_web_history_ = false;
            }
            update_overview_history();
            loading_->web = false;
            loading_->update();
        });
        // The workspace supplies its download handler and cookie policy lazily.
        // Standalone pickers have no browser runtime.
        auto *page = web_profile_ ? new FileManagerOverviewPage(web_profile_(),overview_web_)
                                  : new FileManagerOverviewPage(overview_web_);
        overview_web_->setPage(page);
        if(bind_web_logins_)bind_web_logins_(page,overview_tools_[0].address,overview_tools_[1].address);
        page->follow_local_link = [this](const QUrl &url) {
            const QFileInfo file(url.toLocalFile());
            if (!file.isFile() || source_index_for(file.absolutePath()) < 0)
                return false;
            QDir directory = file.dir();
            static const QRegularExpression index_name(
                QStringLiteral("^index(?:_(?:cs|en|de|fr|ru|pl|it))?\\.html$"));
            if (directory.dirName() == "0000-index" && index_name.match(file.fileName()).hasMatch() &&
                directory.cdUp()) {
                const QString target = clean_path(directory.absolutePath());
                if (target == current_directory_)
                    return false;
                // Finish the original navigation callback before loading the
                // directory's localized page and refreshing its native files.
                QTimer::singleShot(0, this, [this, target] { navigate(target); });
                return true;
            }
            if (purpose_ == Purpose::DxfBlock
                    ? accepts_component(file.absoluteFilePath())
                    : ((purpose_ != Purpose::Browse || open_file_requested) &&
                       QStringList{"prtz", "asmz", "drwz", "frmz", "tblz", "symz", "matz", "toolz"}.contains(
                           file.suffix().toLower()))) {
                const QString path = file.absoluteFilePath();
                QTimer::singleShot(0, this, [this, path] { open_entry(path); });
                return true;
            }
            return false;
        };
        overview_web_->settings()->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls, true);
        overview_stack_->addWidget(overview_web_);
        sync_overview_theme();
    }
    overview_stack_->setCurrentWidget(overview_web_);
    update_overview_tools(url);
    overview_web_->load(url);
}

void FileManagerTab::refresh_overview(bool local){
    LoadingState::Scope loading(*loading_);
    static_cast<OverviewTileDelegate*>(overview_->itemDelegate())->reset();
    gallery_active_=false;
    if(overview_directory_!=current_directory_){
        overview_directory_=current_directory_;
        if(overview_web_)overview_web_->stop();
        reset_web_history_=true;
    }
    pinned_website_=website_address(QSettings(overview_options(current_directory_),QSettings::IniFormat)
                                        .value("Overview/Url").toString());
    if(!local&&!pinned_website_.isEmpty()){show_overview_url(pinned_website_);return;}
    const QString index_file=QSettings(metadata_path(current_directory_),QSettings::IniFormat)
        .value("Project/EditableOverview",false).toBool()?QString{}:localized_index_file(current_directory_,settings_.language);
    if(!index_file.isEmpty()){
        if(local)reset_web_history_=true;
        show_overview_url(QUrl::fromLocalFile(index_file));return;
    }
    loading_->web=false;loading_->update();
    if(showing_web())overview_web_->stop();
    reset_web_history_=true;
    overview_stack_->setCurrentWidget(automatic_overview_);
    update_overview_tools(QUrl::fromLocalFile(current_directory_+"/"));
    refresh_overview_header();
    overview_->clear();const int thumbnail=std::max(150,settings_.file_manager.thumbnail_size);overview_->setIconSize({thumbnail,thumbnail});overview_->setGridSize({std::max(220,thumbnail+48),thumbnail+84});
    QSettings metadata(metadata_path(current_directory_),QSettings::IniFormat);const bool automatic=metadata.value("Directory/AutoIndex",true).toBool();
    if(automatic){
        const auto content=metadata.value("Directory/OverviewContent").toString();
        gallery_active_=content=="images"||content=="both";
        QDir directory(current_directory_);
        QDir::Filters filters=QDir::NoDotAndDotDot;
        if(content!="images")filters|=QDir::Dirs;
        if(gallery_active_)filters|=QDir::Files;
        if(settings_.file_manager.show_hidden)filters|=QDir::Hidden|QDir::System;
        auto entries=ui::run_background_task([directory,filters]{return directory.entryInfoList(filters,QDir::Name|QDir::IgnoreCase);});
        const auto order=directory_sort_keys(file_filter_policy_);
        if(!order.isEmpty())std::stable_sort(entries.begin(),entries.end(),[&](const QFileInfo& a,const QFileInfo& b){
            return QString::localeAwareCompare(order.value(a.fileName(),a.fileName()),order.value(b.fileName(),b.fileName()))<0;
        });
        for(const auto& info:entries){
            loading_->paint();
            if(file_filter_matches_&&!file_filter_matches_(info.fileName()))continue;
            const bool image=!info.isDir();
            if(image&&(!gallery_active_||!gallery_image(info)||info.isSymLink()||!info.isFile()||is_version_file(info)))continue;
            const QString label=image?info.fileName():directory_label(info.absoluteFilePath(),settings_.language);
            auto* item=new QListWidgetItem(image?QIcon{}:entry_icon(info,current_directory_,thumbnail,settings_.language),label,overview_);
            item->setData(Qt::UserRole+1,image);
            item->setData(Qt::UserRole,info.absoluteFilePath());item->setData(Qt::AccessibleTextRole,label);item->setToolTip(label+QLatin1Char('\n')+info.absoluteFilePath());
        }
    }
    overview_empty_->setText(gallery_active_?tr("No matching images or folders"):tr("Žádné podadresáře"));
    overview_empty_->setVisible(automatic&&overview_->count()==0);

}


void FileManagerTab::add_variants(QTreeWidgetItem* parent,const FileManagerNativeParameters& data) {
    if(purpose_!=Purpose::Browse||!catalogue_requested||data.document.isEmpty())return;
    parent->setData(0,familyOwnerRole,data.document);
    if(data.variants.isEmpty())return;
    files_->setRootIsDecorated(true);
    variants_->show();
    parent->setToolTip(0,tr("Original with all variants"));
    for(const auto& entry:data.variants) {
        auto* child=new QTreeWidgetItem(parent);
        child->setFlags(Qt::ItemIsSelectable|Qt::ItemIsEnabled);
        // A virtual row has no file path or checkbox. File operations must
        // never mistake a selected member for the file containing the table.
        child->setData(0,familyRowRole,entry.id);
        child->setData(0,Qt::UserRole+33,entry.name);
        child->setText(0,entry.label.isEmpty()?entry.name:entry.label);
        child->setToolTip(0,parent->text(0)+" / "+entry.name);
        child->setIcon(0,parent->icon(0));
        child->setText(2,tr("Variant"));
        // Follow the directory's column mapping, including translated aliases.
        // Never repeat a generic's physical results for an uncalculated row.
        for(int column=file_parameter_first_column;column<files_->columnCount();++column) {
            const auto key=parent->data(column,Qt::UserRole+6).toString();
            QString value=parent->text(column);
            if(data.unresolved_relations)value.clear();
            else if(data.calculated_parameters.contains(key)||entry.parameters.contains(key))value=entry.parameters.value(key);
            else if(key=="name"&&!data.localized_values.value(key).contains(settings_.language))value=entry.label;
            child->setText(column,value);
            if(!value.isEmpty())child->setToolTip(column,(value+' '+data.units.value(key)).trimmed());
        }
    }
    parent->setExpanded(!variants_->isChecked());
}

// A single selection owns the draft. It has no document session, file I/O or
// geometry access. Only the explicit choice is handed to the normal copy path.
class FileManagerTab::CatalogueDraft final : public QObject {
    struct Field {
        document::CatalogueInput rule;
        QString initial,unit;
        QLineEdit* edit{};
        QComboBox* menu{};
        QLabel* limits{};
        int wheel{};
        std::optional<double> number() const {
            bool ok=false;
            const auto v=edit->text().replace(',','.').toDouble(&ok);
            if(!ok||!std::isfinite(v))return {};
            return v;
        }
        void set_number(double value) {
            if(menu) {
                const auto index=menu->findData(QString::number(value,'g',17));
                if(index>=0) {
                    menu->setCurrentIndex(index);
                    if(edit->text()!=menu->itemText(index))edit->setText(menu->itemText(index));
                    return;
                }
            }
            edit->setText(QString::number(value,'g',15));
        }
        void update(const document::CatalogueInput& next) {
            if(menu&&rule.choices!=next.choices) {
                // Preserve a still-valid choice. Keep an invalid one visible
                // until the user picks a replacement, including while typing.
                const QSignalBlocker blockMenu(menu),blockEdit(edit);
                const auto raw=edit->text();
                const auto value=number();
                const auto cursor=edit->cursorPosition();
                menu->clear();
                int index=-1;
                for(double option:next.choices) {
                    if(value==option)index=menu->count();
                    menu->addItem(QString::number(option,'g',15),QString::number(option,'g',17));
                }
                menu->setCurrentIndex(index);
                edit->setText(raw);
                edit->setCursorPosition(cursor);
            }
            rule=next;
            QStringList hints;
            if(rule.minimum)hints<<(rule.minimum_exclusive?QStringLiteral("> "):QStringLiteral("≥ "))+QLocale().toString(*rule.minimum);
            if(rule.maximum)hints<<(rule.maximum_exclusive?QStringLiteral("< "):QStringLiteral("≤ "))+QLocale().toString(*rule.maximum);
            if(rule.increment)hints<<tr("Step %1").arg(QLocale().toString(*rule.increment));
            limits->setText((unit+"  "+hints.join(", ")).trimmed());
        }
        void step(bool up) {
            const auto v=number();
            if(!v)return;
            if(!rule.choices.empty()) {
                const auto& list=rule.choices;
                if(up) {
                    const auto next=std::ranges::upper_bound(list,*v);
                    if(next!=list.end())set_number(*next);
                } else {
                    const auto next=std::ranges::lower_bound(list,*v);
                    if(next!=list.begin())set_number(*std::prev(next));
                }
            } else if(rule.increment) {
                const auto origin=*rule.origin,step=*rule.increment;
                auto pos=(*v-origin)/step;
                const auto nearest=std::round(pos);
                if(std::abs(pos-nearest)<1e-10)pos=nearest;
                const auto next=std::fma(up?std::floor(pos)+1:std::ceil(pos)-1,step,origin);
                if(!std::isfinite(next))return;
                const auto value=QString::number(next,'g',15).toDouble();
                if(rule.minimum&&(value<*rule.minimum||(rule.minimum_exclusive&&value==*rule.minimum)))return;
                if(rule.maximum&&(value>*rule.maximum||(rule.maximum_exclusive&&value==*rule.maximum)))return;
                set_number(value);
            }
        }
    };
    struct Cell {
        QPersistentModelIndex index;
        QAbstractItemModel* model;
        QString key,original,tooltip,unit;
        void show(const QString& text,const QString& hint) const {
            if(!index.isValid())return;
            if(index.data().toString()!=text)model->setData(index,text,Qt::DisplayRole);
            if(index.data(Qt::ToolTipRole).toString()!=hint)model->setData(index,hint,Qt::ToolTipRole);
        }
    };
    document::CatalogueProgram program_;
    std::map<std::string,std::string> parameters_,dimensions_;
    int decimals_;
    bool radians_;
    std::vector<Field> fields_;
    std::vector<Cell> cells_;
    QPushButton* open_;
    QLabel* results_{};
    bool valid_{true};

    bool eventFilter(QObject* obj,QEvent* event) override {
        for(auto& f:fields_)if(obj==f.menu||obj==f.edit) {
            if(event->type()==QEvent::FocusOut)f.wheel=0;
            if(event->type()!=QEvent::Wheel)break;
            auto* wheel=static_cast<QWheelEvent*>(event);
            if((!f.edit->hasFocus()&&(!f.menu||!f.menu->hasFocus()))||
                (f.rule.choices.empty()&&!f.rule.increment)) {
                wheel->ignore();
                return true;
            }
            wheel->accept();
            f.wheel+=wheel->angleDelta().y();
            while(std::abs(f.wheel)>=120) {
                const bool up=f.wheel>0;
                f.wheel+=up?-120:120;
                f.step(up);
            }
            return true;
        }
        return false;
    }

    void refresh() {
        auto parameters=parameters_;
        bool changed=false;
        QString error;
        for(const auto& f:fields_) {
            const auto value=f.number();
            if(value==f.initial.toDouble())continue;
            changed=true;
            parameters[f.rule.name]=value?QString::number(*value,'g',17).toStdString():std::string{};
            if(!value)error=tr("Enter a valid number for %1.").arg(QString::fromStdString(f.rule.name));
        }
        const auto state=program_.preview(parameters,dimensions_,decimals_,radians_);
        for(auto& f:fields_) {
            const auto rule=std::ranges::find(state.inputs,f.rule.name,&document::CatalogueInput::name);
            f.update(*rule);
        }
        if(changed&&error.isEmpty()&&!state.requirements_met)error=tr("The required condition is not satisfied.");
        valid_=error.isEmpty();
        open_->setText(changed?tr("Copy and open"):tr("Otevřít"));

        QStringList results;
        for(const auto& [key,value]:state.outputs) {
            if(!value||std::ranges::any_of(fields_,[&](const Field& f){return f.rule.default_dimension==key;}))continue;
            // A stock profile can drive dozens of internal dimensions. Show
            // only the dimension results exposed by the selected Family row.
            if(key.size()>1&&key.front()=='d'&&key.find_first_not_of("0123456789",1)==std::string::npos&&
               !dimensions_.contains(key))continue;
            const auto id=QString::fromStdString(key);
            if(!std::ranges::any_of(cells_,[&](const Cell& c){return c.key==id;}))
                results<<id+" = "+QString::fromStdString(*value);
        }
        const auto summary=valid_?results.join(QStringLiteral("   ·   ")):error;
        results_->setText(summary);
        results_->setToolTip(summary);
        for(const auto& c:cells_) {
            const auto key=c.key.toStdString();
            if(!changed) {c.show(c.original,c.tooltip);continue;}
            if(auto it=state.outputs.find(key);it!=state.outputs.end()) {
                const auto text=valid_&&it->second?QString::fromStdString(*it->second):QString{};
                c.show(text,text.isEmpty()?QString{}:(text+" "+c.unit).trimmed());
            } else if(auto field=std::ranges::find_if(fields_,[&](const auto& f){return f.rule.name==key;});field!=fields_.end()) {
                const auto text=field->edit->text();
                c.show(text,(text+" "+c.unit).trimmed());
            } else c.show(c.original,c.tooltip);
        }
    }
public:
    CatalogueDraft(FileManagerTab* tab,QTreeWidgetItem* selected,const FileManagerNativeParameters& data,
                   QPushButton* open)
        :QObject(tab->configuration_),program_(data.relations.toStdString()),decimals_(data.decimals),
         radians_(data.angle_unit=="rad"),open_(open) {
        const auto id=selected->data(0,familyRowRole).toString();
        const auto row=std::ranges::find(data.variants,id,&FileManagerVariant::id);
        const bool member=row!=data.variants.cend();
        // Family dimensions are in mm and degrees. Don't guess binding types.
        if(member&&(data.length_unit.isEmpty()||data.length_unit=="mm")&&!radians_)dimensions_=row->dimensions;
        for(auto it=data.values.cbegin();it!=data.values.cend();++it)parameters_[it.key().toStdString()]=it->toStdString();
        const auto initial=program_.preview(parameters_,dimensions_,decimals_,radians_);
        auto* panel=tab->configuration_;
        auto* layout=tab->inputs_;
        const auto label=[&](const QString& text){
            auto* widget=new QLabel(text,panel);
            widget->setTextFormat(Qt::PlainText);
            layout->addWidget(widget);
            return widget;
        };
        for(const auto& input:initial.inputs) {
            const auto key=QString::fromStdString(input.name);
            if(!data.values.contains(key))continue;
            auto value=data.values.value(key);
            if(value=="0"&&!input.default_dimension.empty()&&!data.variants.empty()) {
                if(!member)continue;
                value=row->parameters.value(key,QString::fromStdString(dimensions_[input.default_dimension]));
                if(value.isEmpty())continue;
            }
            const auto labels=data.labels.value(key);
            auto text=labels.value(tab->settings_.language,labels.value("",key));
            label(text.isEmpty()?key:text);
            Field f;
            f.initial=value;
            f.unit=input.angle?data.angle_unit:data.length_unit;
            QWidget* field{};
            if(input.has_choices) {
                f.menu=new QComboBox(panel);
                f.menu->setEditable(true);
                f.menu->setInsertPolicy(QComboBox::NoInsert);
                f.menu->setCompleter(nullptr);
                f.menu->installEventFilter(this);
                f.edit=f.menu->lineEdit();
                field=f.menu;
            } else field=f.edit=new QLineEdit(panel);
            f.edit->setText(value);
            f.edit->installEventFilter(this);
            field->setFocusPolicy(Qt::StrongFocus);
            field->setObjectName("fileManagerInput_"+key);
            field->setMaximumWidth(130);
            layout->addWidget(field);
            f.limits=label({});
            f.update(input);
            fields_.push_back(f);
            connect(f.edit,&QLineEdit::textChanged,this,[this]{refresh();});
            connect(f.edit,&QLineEdit::returnPressed,this,[tab]{tab->activate_choice(tab->files_->currentItem(),false);});
        }
        if(fields_.empty())return;
        // Never replace an editable project cell with a preview.
        auto* owner=selected->parent()?selected->parent():selected;
        if(member||tab->current_source_read_only())for(int c=file_parameter_first_column;c<tab->files_->columnCount();++c) {
            const auto key=owner->data(c,Qt::UserRole+6).toString();
            if(!key.isEmpty())cells_.push_back({tab->files_->indexFromItem(selected,c),tab->files_->model(),key,selected->text(c),
                selected->toolTip(c),data.units.value(key)});
        }
        results_=label({});
        results_->setObjectName("fileManagerCatalogueResults");
        results_->setMaximumWidth(420);
        results_->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Preferred);
        refresh();
    }
    void restore() {
        for(const auto& c:cells_)c.show(c.original,c.tooltip);
    }
    bool collect(FileManagerChoice& choice) {
        if(!valid_) {
            QMessageBox::warning(open_->window(),tr("Správce souborů"),results_->text());
            return false;
        }
        for(const auto& f:fields_) {
            const auto number=f.number();
            if(!number)return false;
            if(f.initial.toDouble()==*number)continue;
            choice.inputs[QString::fromStdString(f.rule.name)]=QString::number(*number,'g',17);
            const auto suffix=QRegularExpression("[xX×]([0-9]+)$").match(choice.row_name);
            if(!f.rule.default_dimension.empty()&&suffix.hasMatch()&&suffix.captured(1).toDouble()==f.initial.toDouble())
                choice.row_name.truncate(suffix.capturedStart());
        }
        if(!choice.inputs.isEmpty())choice.copy_published=[self=QPointer(this)] {
            if(!self)return;
            for(const auto& f:self->fields_) {
                const QSignalBlocker block(f.edit);
                if(f.menu) {
                    const QSignalBlocker menuBlock(f.menu);
                    f.menu->setCurrentIndex(f.menu->findData(QString::number(f.initial.toDouble(),'g',17)));
                }
                f.edit->setText(f.initial);
            }
            self->refresh();
        };
        return true;
    }
};

void FileManagerTab::configure_selection(QTreeWidgetItem* selected) {
    configuration_->hide();
    if(draft_) {
        draft_->restore();
        delete draft_;
        draft_=nullptr;
    }
    while(auto* item=inputs_->takeAt(0)) {
        // Return on an input can publish a model and refresh this same tab.
        // Keep its event receiver alive until the key event returns.
        auto* field=item->widget();
        field->hide();
        field->setObjectName(QString{});
        field->deleteLater();
        delete item;
    }
    if(!selected||refreshing_files_||!catalogue_requested)return;
    const auto* original=selected->parent()?selected->parent():selected;
    const auto path=original->data(0,Qt::UserRole).toString();
    const auto it=native_parameter_cache_.constFind(path);
    if(it==native_parameter_cache_.cend()||!original->data(0,familyOwnerRole).isValid())return;
    const auto& data=it->second;
    auto* open=configuration_->findChild<QPushButton*>("fileManagerOpenChoice");
    open->setText(tr("Otevřít"));
    try {
        if(data.relations.contains("input"))draft_=new CatalogueDraft(this,selected,data,open);
    } catch(const document::RelationError& error) {
        // A broken definition can still be opened for repair.
        auto* info=new QLabel(QString::fromUtf8(error.what()),configuration_);
        info->setTextFormat(Qt::PlainText);
        inputs_->addWidget(info);
    }
    if(selected->parent()||selected->childCount()||inputs_->count()||path.endsWith(".asmz",Qt::CaseInsensitive))
        configuration_->show();
}

void FileManagerTab::activate_choice(QTreeWidgetItem* item,bool copy) {
    if(!item)return;
    auto* original=item->parent()?item->parent():item;
    const auto path=original->data(0,Qt::UserRole).toString();
    const auto owner=original->data(0,familyOwnerRole).toString();
    if(owner.isEmpty()||!catalogue_requested||purpose_!=Purpose::Browse) {
        if(!copy)open_entry(path);
        return;
    }
    FileManagerChoice choice;
    if(catalogue_choice(item,choice))catalogue_requested(path,choice,copy);
}

bool FileManagerTab::catalogue_choice(QTreeWidgetItem* item,FileManagerChoice& choice) {
    auto* original=item->parent()?item->parent():item;
    choice={original->data(0,familyOwnerRole).toString(),item->data(0,familyRowRole).toString(),{},
        item->data(0,Qt::UserRole+33).toString()};
    return files_->currentItem()!=item||!draft_||draft_->collect(choice);
}

void FileManagerTab::refresh_files(){
    LoadingState::Scope loading(*loading_);
    if(files_->columnCount()>=4)save_column_layout();
    configuration_->hide();variants_->hide();files_->setRootIsDecorated(false);
    files_->setExpandsOnDoubleClick(false);
    refreshing_files_=true;select_component_file({});files_->clear();QSettings metadata(metadata_path(current_directory_),QSettings::IniFormat);const int version=metadata.value("Directory/Version",2).toInt();
    QStringList parameters=metadata_parameter_ids(metadata);for(auto& value:parameters)value=value.trimmed();parameters.removeDuplicates();
    const auto parameter_sources=directory_includes(current_directory_,"Directory/IncludeParameters");
    const auto thumbnail_sources=directory_includes(current_directory_,"Directory/IncludeThumbnails");
    if(auto* status=findChild<QLabel*>("fileManagerIncludeStatus")){status->setText(parameter_sources.error.isEmpty()?thumbnail_sources.error:parameter_sources.error);status->setVisible(!status->text().isEmpty());}
    QMap<QString,QVariant> inherited_metadata;
    QDir directory(current_directory_);auto filters=QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot;if(settings_.file_manager.show_hidden)filters|=QDir::Hidden|QDir::System;
    auto entries=ui::run_background_task([directory,filters,browse=purpose_==Purpose::Browse]{
        auto files=directory.entryInfoList(filters,QDir::DirsFirst|QDir::Name|QDir::IgnoreCase);
        if(browse)cad_files::retainCurrent(files);
        return files;
    });
    if(!metadata.value("Directory/SubdirectoriesAsParts",true).toBool())entries.erase(std::remove_if(entries.begin(),entries.end(),[](const QFileInfo& info){return info.isDir();}),entries.end());
    if(purpose_==Purpose::DxfBlock)
        entries.removeIf([](const QFileInfo& info){return !info.isDir()&&info.suffix().compare("dxf",Qt::CaseInsensitive)!=0;});
    QMap<QString,FileManagerNativeParameters> native_parameters;
    const auto native_file=[](const QFileInfo& info){return info.isFile()&&QStringList{"toolz","prtz","asmz","frmz","tblz","symz","matz"}.contains(info.suffix().toLower());};
    const auto stamp_for=[](const QFileInfo& info,const QString& revision){
        return info.lastModified().toUTC().toString(Qt::ISODateWithMs)+QLatin1Char(':')+QString::number(info.size())+QLatin1Char(':')+revision;
    };
    const auto revision_for=[this](const QString& path){
        return native_parameters_revision_requested?native_parameters_revision_requested(path):QString{};
    };
    // Visit open documents only on the GUI thread. Uncached disk reads share
    // one worker and one event loop, even for thousands of imported Parts.
    const auto cached_parameters=[&](const QString& path,const QString& stamp)->const FileManagerNativeParameters*{
        const auto it=native_parameter_cache_.constFind(path);
        return it!=native_parameter_cache_.cend()&&it->first==stamp?&it->second:nullptr;
    };
    const auto read_native=[&](const QFileInfo& info){
        const auto path=info.absoluteFilePath();
        const auto stamp=stamp_for(info,revision_for(path));
        if(const auto* cached=cached_parameters(path,stamp))return *cached;
        auto data=native_parameters_requested(path);
        if(data.error.isEmpty())native_parameter_cache_.insert(path,{stamp,data});
        return data;
    };
    QStringList pending;
    if(native_parameters_requested)for(const auto& info:entries){
        loading_->paint();
        if(!native_file(info))continue;
        const auto path=info.absoluteFilePath();
        if(saved_parameters_requested&&native_parameters_revision_requested&&revision_for(path).isEmpty()){
            if(const auto* cached=cached_parameters(path,stamp_for(info,{})))native_parameters.insert(path,*cached);
            else pending.push_back(path);
            continue;
        }
        auto data=read_native(info);
        if(data.error.isEmpty())native_parameters.insert(path,std::move(data));
    }
    if(!pending.empty()){
        auto saved=saved_parameters_requested(std::move(pending));
        for(const auto& info:entries){
            const auto path=info.absoluteFilePath();
            auto it=saved.find(path);
            if(it==saved.end())continue;
            // A timer may have opened a document while processing paints.
            if(!revision_for(path).isEmpty())*it=read_native(info);
            else if(it->error.isEmpty())native_parameter_cache_.insert(path,{stamp_for(info,{}),*it});
            if(it->error.isEmpty())native_parameters.insert(path,std::move(*it));
        }
    }
    QSet<QString> stems;for(const auto& info:entries)if(info.isFile())stems.insert(info.completeBaseName());
    for(int source_index=1;source_index<parameter_sources.directories.size();++source_index){
        const auto& source=parameter_sources.directories[source_index];QSettings included(metadata_path(source),QSettings::IniFormat);QMap<QString,QVariant> values;
        for(const auto& key:included.allKeys())if(key.startsWith("Parts/")||key.startsWith("Parameters/"))values.insert(key,included.value(key));
        for(const auto& parameter:metadata_parameter_ids(included))if(!parameter.trimmed().isEmpty()&&!parameters.contains(parameter))parameters.push_back(parameter);
        if(native_parameters_requested)for(const auto& info:QDir(source).entryInfoList(QDir::Files,QDir::Name)){
            loading_->paint();
            if(!native_file(info)||!stems.contains(info.completeBaseName()))continue;const auto data=read_native(info);if(!data.error.isEmpty())continue;
            const auto prefix=QStringLiteral("Parts/%1/").arg(logical_file_id(info));
            // Native data is authoritative over the source's saved mirror,
            // including empty values and unsaved values of open documents.
            for(auto it=values.begin();it!=values.end();)if(it.key().startsWith(prefix))it=values.erase(it);else ++it;
            for(auto it=data.values.cbegin();it!=data.values.cend();++it)values.insert(prefix+it.key(),it.value());
            for(auto it=data.localized_values.cbegin();it!=data.localized_values.cend();++it)for(auto language=it->cbegin();language!=it->cend();++language)values.insert(prefix+it.key()+(language.key().isEmpty()?QString{}:QLatin1Char('/')+language.key()),language.value());
            for(auto it=data.labels.cbegin();it!=data.labels.cend();++it)for(auto language=it->cbegin();language!=it->cend();++language)values.insert("Parameters/"+it.key()+"/Label"+(language.key().isEmpty()?QString{}:QLatin1Char('/')+language.key()),language.value());
        }
        for(auto it=values.cbegin();it!=values.cend();++it)if(!inherited_metadata.contains(it.key()))inherited_metadata.insert(it.key(),it.value());
    }
    const auto inherited_value=[&](const QString& key)->QString{return inherited_metadata.value(key).toStringList().join(", ");};
    QStringList headers{tr("Název souboru"),tr("Náhled"),tr("Typ"),tr("Velikost"),tr("Změněno")};
    const auto parameter_unit_suffix=[&](const QString& parameter){
        QSet<QString> units;
        for(const auto& data:native_parameters){const QString native=native_parameter_key(data,parameter);if(!native.isEmpty())units.insert(data.units.value(native));}
        if(units.size()==1&&!units.constBegin()->isEmpty()&&*units.constBegin()!="1")return QStringLiteral(" [%1]").arg(*units.constBegin());
        return QString{};
    };
    for(const auto& parameter:parameters){const auto key=QStringLiteral("Parameters/%1/Label").arg(parameter);QString label=translated_value(metadata,key,settings_.language);if(label.isEmpty())label=inherited_value(key+QLatin1Char('/')+settings_.language);if(label.isEmpty())label=inherited_value(key);if(label.isEmpty())for(auto it=native_parameters.cbegin();it!=native_parameters.cend();++it){const auto labels=it->labels.value(parameter);label=labels.value(settings_.language,labels.value(QString{}));if(!label.isEmpty())break;}headers<<((label.isEmpty()?parameter:label)+parameter_unit_suffix(parameter));}files_->setColumnCount(headers.size());files_->setHeaderLabels(headers);static_cast<ColumnFilterHeader*>(files_->header())->configure(headers,QStringLiteral("fileManagerColumnFilter_"),file_preview_column);
    for(int p=0;p<parameters.size();++p)files_->headerItem()->setData(file_parameter_first_column+p,Qt::UserRole,parameters[p]);
    files_->header()->setSectionResizeMode(QHeaderView::Interactive);
    const bool editable=purpose_==Purpose::Browse&&file_manager_can_write(settings_,working_directory_,current_directory_,true);
    QSet<QString> existing_labels;for(const auto& parameter:parameters)for(const auto& language:{QString{},QStringLiteral("cs"),QStringLiteral("en"),QStringLiteral("de"),QStringLiteral("fr"),QStringLiteral("ru"),QStringLiteral("pl"),QStringLiteral("it"),QStringLiteral("es"),QStringLiteral("pt"),QStringLiteral("zh"),QStringLiteral("ja"),QStringLiteral("ar"),QStringLiteral("fa"),QStringLiteral("he"),QStringLiteral("tr"),QStringLiteral("hi")}){const QString key=QStringLiteral("Parameters/%1/Label").arg(parameter)+(language.isEmpty()?QString{}:QLatin1Char('/')+language);if(metadata.contains(key))existing_labels.insert(key);}
    const bool saved_native=std::ranges::any_of(native_parameters,[](const auto& data){return !data.unsaved;});
    const auto directory_order=directory_sort_keys(file_filter_policy_);
    // A read-only visit must not silently convert legacy project metadata.
    const bool mirror_allowed=metadata.value("Directory/Version",3).toInt()==3;
    QMap<QString,QVariant> mirror_updates;
    if(editable&&saved_native&&!parameters.isEmpty()){mirror_updates.insert("Directory/Version",3);if(!metadata.contains("Directory/Kind"))mirror_updates.insert("Directory/Kind","directory");if(!metadata.contains("Directory/Id"))mirror_updates.insert("Directory/Id",QUuid::createUuid().toString(QUuid::WithoutBraces));}
    cad_files::Icons cadIcons;
    for(const auto& info:entries){
        loading_->paint();
        if((info.isDir()&&file_filter_matches_&&!file_filter_matches_(info.fileName()))||is_version_file(info))continue;
        auto* item=new FileEntryItem(files_);
        if(info.isDir())item->setData(0,Qt::UserRole+10,directory_order.value(info.fileName(),info.fileName()));
        item->setData(0,Qt::UserRole+3,info.isDir());item->setData(0,Qt::UserRole,info.absoluteFilePath());item->setData(0,Qt::UserRole+1,logical_file_id(info));if(purpose_==Purpose::Browse)item->setCheckState(0,Qt::Unchecked);const QString thumbnail=entry_thumbnail(info,current_directory_,settings_.language,&metadata,&thumbnail_sources.directories);item->setData(0,Qt::UserRole+4,thumbnail);auto type_icon=native_file_icon(info);
        const auto revision=cad_files::revision(info.fileName());
        const auto suffix=revision.hasMatch()?revision.captured(2).toLower():info.suffix().toLower();
        if(!info.isDir()&&type_icon.isNull())type_icon=cadIcons.forFile(info,suffix,revision.hasMatch());
        if(!info.isDir()){
            const auto* family=cad_files::family(suffix,revision.hasMatch());
            if(family){
                item->setData(0,Qt::UserRole+18,suffix=="neu"?suffix:family->id);
                item->setToolTip(2,family->label);
            }
        }
        item->setIcon(0,type_icon.isNull()?QFileIconProvider().icon(info):type_icon);
        if(gallery_active_&&!thumbnail.isEmpty()&&thumbnail==info.absoluteFilePath()&&gallery_image(info)){
            item->setData(file_preview_column,Qt::UserRole,thumbnail);
            item->setIcon(file_preview_column,resource_icon("template-image"));
        }else item->setIcon(file_preview_column,compact_preview_icon(thumbnail));
        item->setText(0,info.isDir()?directory_label(info.absoluteFilePath(),settings_.language):info.fileName());auto display=suffix;
        if(!revision.hasMatch()&&suffix=="prt"){
            const auto name=info.fileName().toLower();
            if(name.endsWith(".asm_.prt")||name.endsWith("_asm.prt"))display="prt (ASM)";
            if(name.endsWith("._drw.prt")||name.endsWith("_drw.prt")||name.endsWith("_dwg.prt"))display="prt (DRW)";
        }
        item->setText(2,info.isDir()?tr("Adresář"):display);item->setText(3,info.isDir()?QString{}:QLocale().formattedDataSize(info.size()));item->setText(4,QLocale().toString(info.lastModified(),QLocale::ShortFormat));
        const QString id=logical_file_id(info);const auto native=native_parameters.constFind(info.absoluteFilePath());item->setData(0,Qt::UserRole+2,native==native_parameters.cend()?QStringLiteral("metadata"):QStringLiteral("zima-cad"));
        metadata.beginGroup("Parts");for(int p=0;p<parameters.size();++p){
            const QString parameter=parameters[p],key=id+QLatin1Char('/')+parameter;
            const QString native_parameter=native==native_parameters.cend()?QString{}:native_parameter_key(*native,parameter);
            QString value;bool localized=false;
            if(!native_parameter.isEmpty()){
                const auto variants=native->localized_values.value(native_parameter);localized=std::ranges::any_of(variants.keys(),[](const QString& language){return !language.isEmpty();});
                value=variants.value(settings_.language,variants.value(QString{},native->values.value(native_parameter)));
            }else {
                for(const auto& language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"})localized=localized||metadata.contains(key+QLatin1Char('/')+language);
                value=metadata_string(metadata,key+QLatin1Char('/')+settings_.language);
                if(value.isEmpty())value=metadata_string(metadata,key);
                if(value.isEmpty())for(const auto& language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"}){value=metadata_string(metadata,key+QLatin1Char('/')+language);if(!value.isEmpty())break;}
            }
            if(native==native_parameters.cend()){
                bool local=metadata.contains(key);for(const auto& language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"})local=local||metadata.contains(key+QLatin1Char('/')+language);
                if(local){if(metadata.contains(key+QLatin1Char('/')+settings_.language))value=metadata_string(metadata,key+QLatin1Char('/')+settings_.language);else if(metadata.contains(key))value=metadata_string(metadata,key);}
                else {
                    for(const auto& source_id:{id,info.completeBaseName()}){
                        const auto base="Parts/"+source_id+QLatin1Char('/')+parameter;
                        for(const auto& language:{"cs","en","de","fr","ru","pl","it","es","pt","zh","ja","ar","fa","he","tr","hi"})localized=localized||inherited_metadata.contains(base+QLatin1Char('/')+language);
                        for(const auto& language:{settings_.language,QString{},QStringLiteral("cs"),QStringLiteral("en"),QStringLiteral("de"),QStringLiteral("fr"),QStringLiteral("ru"),QStringLiteral("pl"),QStringLiteral("it"),QStringLiteral("es"),QStringLiteral("pt"),QStringLiteral("zh"),QStringLiteral("ja"),QStringLiteral("ar"),QStringLiteral("fa"),QStringLiteral("he"),QStringLiteral("tr"),QStringLiteral("hi")}){const auto inherited_key=base+(language.isEmpty()?QString{}:QLatin1Char('/')+language);if(inherited_metadata.contains(inherited_key)){value=inherited_value(inherited_key);break;}}
                        if(inherited_metadata.contains(base)||inherited_metadata.contains(base+QLatin1Char('/')+settings_.language))break;
                    }
                }
            }
            item->setText(file_parameter_first_column+p,value);if(!native_parameter.isEmpty())item->setToolTip(file_parameter_first_column+p,value+QLatin1Char(' ')+native->units.value(native_parameter));item->setData(file_parameter_first_column+p,Qt::UserRole+5,localized);item->setData(file_parameter_first_column+p,Qt::UserRole+6,native_parameter);if(editable&&(version>=3||native!=native_parameters.cend()||parameter_sources.directories.size()>1))item->setFlags(item->flags()|Qt::ItemIsEditable);
            if(!native_parameter.isEmpty()&&editable&&!native->unsaved){
                const QString mirror=QStringLiteral("Parts/%1/%2").arg(id,parameter);if(native->units.contains(native_parameter))mirror_updates.insert(mirror+QStringLiteral("/Unit"),native->units.value(native_parameter));if(native->values.contains(native_parameter))mirror_updates.insert(mirror,native->values.value(native_parameter));
                const auto variants=native->localized_values.value(native_parameter);for(auto it=variants.cbegin();it!=variants.cend();++it)mirror_updates.insert(it.key().isEmpty()?mirror:mirror+QLatin1Char('/')+it.key(),it.value());
                const auto labels=native->labels.value(native_parameter);for(auto it=labels.cbegin();it!=labels.cend();++it){const QString label_key=QStringLiteral("Parameters/%1/Label").arg(parameter)+(it.key().isEmpty()?QString{}:QLatin1Char('/')+it.key());if(!existing_labels.contains(label_key))mirror_updates.insert(label_key,it.value());}
            }
        }metadata.endGroup();
        if(native!=native_parameters.cend())add_variants(item,*native);
        if(native!=native_parameters.cend()&&editable&&!native->unsaved&&!parameters.isEmpty()){mirror_updates.insert(QStringLiteral("Files/%1/Provider").arg(id),"zima-cad");mirror_updates.insert(QStringLiteral("Files/%1/Path").arg(id),info.fileName());mirror_updates.insert(QStringLiteral("Files/%1/ModifiedUtc").arg(id),info.lastModified().toUTC().toString(Qt::ISODateWithMs));}
    }
    if (mirror_allowed&&!mirror_updates.isEmpty()) {
      QString error;
      if (!atomic_metadata_update(metadata_path(current_directory_),
                                  mirror_updates, &error) &&
          isVisible())
        QMessageBox::warning(this, tr("Správce souborů"), error);
    }
    restore_column_layout();
    refreshing_files_ = false;
    apply_file_filters();
}

namespace {
QString external_group(const QString& suffix) {
    // All suffixes without a dedicated toggle belong to exactly one group.
    static const QHash<QString,QString> groups=[] {
        QHash<QString,QString> result;
        const auto add=[&](const QString& id,const QString& extensions) {
            for(const auto& ext:extensions.split(' '))result.insert(ext,id);
        };
        add("step","step stp");
        add("iges","iges igs");
        add("stl","stl");
        add("images","png jpg jpeg bmp gif webp tif tiff svg ico avif heic");
        add("documents","txt csv tsv rtf md doc docx docm xls xlsx xlsm ppt pptx odt ods odp html htm xml ps");
        add("archives","zip 7z rar tar gz bz2 xz tgz zst");
        return result;
    }();
    return groups.value(suffix,QStringLiteral("other"));
}
}

void FileManagerTab::add_external_filter(QWidget* parent) {
    // The styled split button can report just the label width on Windows.
    // Recompute the minimum when the font, translation or display scale changes.
    class ExternalButton final:public QToolButton {
    public:
        using QToolButton::QToolButton;
        QSize sizeHint()const override{
            auto size=QToolButton::sizeHint();
            const auto arrow=style()->pixelMetric(QStyle::PM_MenuButtonIndicator,nullptr,this);
            size.setWidth(std::max(size.width(),fontMetrics().horizontalAdvance(text())+std::max(14,arrow)+18));
            return size;
        }
        QSize minimumSizeHint()const override{return sizeHint();}
    };
    external_files_=new ExternalButton(parent);
    external_files_->setObjectName("fileManagerExternal");
    external_files_->setText(tr("External"));
    external_files_->setToolTip(tr("Show external files. Use the arrow to choose file types."));
    external_files_->setCheckable(true);
    external_files_->setChecked(true);
    external_files_->setPopupMode(QToolButton::MenuButtonPopup);
    external_files_->setStyleSheet(command_button_style());
    auto* menu=new QMenu(external_files_);
    external_files_->setMenu(menu);
    const auto group=[&](const QString& id,const QString& label,QMenu* parentMenu=nullptr) {
        auto* action=(parentMenu?parentMenu:menu)->addAction(label);
        action->setObjectName("fileManagerExternal_"+id);
        action->setCheckable(true);
        action->setChecked(true);
        external_groups_.insert(id,action);
        connect(action,&QAction::triggered,this,[this] {
            QSignalBlocker block(external_files_);
            external_files_->setChecked(std::ranges::any_of(external_groups_,[](auto* a){return a->isChecked();}));
            save_external_filters();
        });
    };
    group("step",QStringLiteral("STEP (*.step, *.stp)"));
    group("iges",QStringLiteral("IGES (*.iges, *.igs)"));
    group("stl",QStringLiteral("STL (*.stl)"));
    group("neu",QStringLiteral("Pro/E NEU (*.neu, *.neu.*)"));
    auto* cad=menu->addMenu("CAD");
    for(const auto& family:cad_files::families()){
        group(family.id,family.label.isEmpty()?tr("Other CAD files"):family.label,cad);
        auto* entry=external_groups_.value(family.id);
        entry->setIcon(cad_files::badge(family.badge,family.accent));
        entry->setToolTip(family.id=="creo"?"*.prt.*  *.asm.*  *.drw.*  *.frm.*":
                          "*."+QString(family.extensions).replace(" ","  *."));
    }
    cad->setToolTipsVisible(true);
    menu->addSeparator();
    group("images",tr("Images"));
    group("documents",tr("Documents"));
    group("archives",tr("Archives"));
    group("other",tr("Other files"));
    if(purpose_==Purpose::Browse){
        menu->addSeparator();
        auto* tools=menu->addAction(resource_icon("properties"),tr("Pro/E tools"));
        tools->setObjectName("fileManagerProeTools");
        connect(tools,&QAction::triggered,this,[this]{
            auto* dialog=new ProePreferences(proe_settings_path(settings_),settings_.translations,window());
            dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->show();
        });
    }
    connect(external_files_,&QToolButton::toggled,this,[this](bool on) {
        if(on&&std::ranges::none_of(external_groups_,[](auto* a){return a->isChecked();}))
            for(auto* action:external_groups_)action->setChecked(true);
        save_external_filters();
    });
}

void FileManagerTab::save_external_filters() {
    QStringList excluded;
    for(auto it=external_groups_.cbegin();it!=external_groups_.cend();++it)
        if(!it.value()->isChecked())excluded<<it.key();
    const QMap<QString,QVariant> values{{"External/Enabled",external_files_->isChecked()},
                                        {"External/Excluded",excluded},{"External/CadGroups",true}};
    file_filter_policy_.insert(values);
    // Keep glob rules (including inherited exclusions) independent of the groups.
    if(file_manager_can_write(settings_,working_directory_,current_directory_)) {
        QString error;
        if(!atomic_metadata_update(file_filters_path(current_directory_),values,&error))
            QMessageBox::warning(this,tr("Uložení selhalo"),error);
    }
    apply_file_filters();
}

void FileManagerTab::apply_file_filters() {
  if (!files_)
    return;
  const auto *header = static_cast<ColumnFilterHeader *>(files_->header());
  for (int row = 0; row < files_->topLevelItemCount(); ++row) {
    auto *item = files_->topLevelItem(row);
    const QFileInfo info(item->data(0, Qt::UserRole).toString());
    const auto suffix=info.suffix().toLower();
    const auto family=item->data(0,Qt::UserRole+18).toString();
    bool visible = !file_filter_matches_ || file_filter_matches_(info.fileName());
    if(visible && !item->data(0, Qt::UserRole + 3).toBool()) {
      if(auto* type=type_filters_.value(suffix))visible=type->isChecked();
      else if(external_files_)visible=external_files_->isChecked() &&
          external_groups_.value(family.isEmpty()?external_group(suffix):family)->isChecked();
    }
    if(purpose_!=Purpose::Browse&&!info.isDir())visible=visible&&accepts_component(info.absoluteFilePath());
    const bool type_visible=visible;
    for (int column = 0; visible && column < files_->columnCount(); ++column) {
      const QString filter = header->filter(column).trimmed();
      if (!filter.isEmpty() &&
          !item->text(column).contains(filter, Qt::CaseInsensitive)) {
        visible = false;
        break;
      }
    }
    const auto name_filter=header->filter(0).trimmed();
    bool matched=false;
    for(int k=0;k<item->childCount();++k) {
        auto* child=item->child(k);
        bool show=type_visible&&(item->text(0).contains(name_filter,Qt::CaseInsensitive)||
            child->text(0).contains(name_filter,Qt::CaseInsensitive));
        for(int column=1;show&&column<files_->columnCount();++column) {
            const auto term=header->filter(column).trimmed();
            show=term.isEmpty()||child->text(column).contains(term,Qt::CaseInsensitive)||
                (column<file_parameter_first_column&&item->text(column).contains(term,Qt::CaseInsensitive));
        }
        child->setHidden(!show);
        matched|=show;
    }
    if(matched&&!visible)item->setExpanded(true);
    visible|=matched;
    item->setHidden(!visible);
    if(!visible&&item->data(0,Qt::UserRole).toString()==selected_component_)select_component_file({});
  }
}

void FileManagerTab::refresh_type_filters() {
  file_filter_policy_ = local_file_filters(current_directory_);
  if(external_files_) {
    QSignalBlocker block(external_files_);
    external_files_->setChecked(file_filter_policy_.value("External/Enabled",true).toBool());
    auto excluded=file_filter_policy_.value("External/Excluded").toStringList();
    if(excluded.contains("cad")&&!file_filter_policy_.value("External/CadGroups",false).toBool())
        for(const auto& family:cad_files::families())excluded<<family.id;
    for(auto it=external_groups_.cbegin();it!=external_groups_.cend();++it)
      it.value()->setChecked(!excluded.contains(it.key()));
  }
  file_filter_matches_ = compile_file_filters(effective_file_filters(
      file_filter_policy_, settings_.file_manager.hidden_patterns));
  // A DXF visibility toggle in the regular Files tab must not hide every
  // candidate in a dedicated block picker. Keep directory filters intact.
  if(purpose_==Purpose::DxfBlock){
    const auto matches=file_filter_matches_;
    file_filter_matches_=[matches](const QString& name){
        return name.endsWith(".dxf",Qt::CaseInsensitive)||!matches||matches(name);
    };
  }
  for (auto it = type_filters_.cbegin(); it != type_filters_.cend(); ++it) {
    QSignalBlocker block(it.value());
    it.value()->setChecked(file_filter_matches_("file." + it.key()));
  }
  filters_->setChecked(
      !effective_file_filters(file_filter_policy_,
                              settings_.file_manager.hidden_patterns)
           .isEmpty());
}
void FileManagerTab::save_type_filters() {
  if(purpose_!=Purpose::Browse)return;
  auto hidden = file_pattern_list(file_filter_policy_.value("Filters/Hide"));
  bool inherit =
      file_filter_policy_.value("Filters/InheritGlobal", true).toBool();
  if (inherit)
    for (auto it = type_filters_.cbegin(); it != type_filters_.cend(); ++it)
      if (it.value()->isChecked() &&
          settings_.file_manager.hidden_patterns.contains(
              "*." + it.key(), Qt::CaseInsensitive)) {
        hidden = effective_file_filters(file_filter_policy_,
                                        settings_.file_manager.hidden_patterns);
        inherit = false;
        break;
      }
  for (auto it = type_filters_.cbegin(); it != type_filters_.cend(); ++it) {
    const QString pattern = "*." + it.key();
    hidden.removeIf([&](const QString &value) {
      return value.compare(pattern, Qt::CaseInsensitive) == 0;
    });
    if (!it.value()->isChecked())
      hidden << pattern;
  }
  file_filter_policy_["Filters/Hide"] = hidden;
  file_filter_policy_["Filters/InheritGlobal"] = inherit;
  file_filter_policy_.remove("Filters/ShowZimaVersions");
  file_filter_matches_ = compile_file_filters(effective_file_filters(
      file_filter_policy_, settings_.file_manager.hidden_patterns));
  filters_->setChecked(
      !effective_file_filters(file_filter_policy_,
                              settings_.file_manager.hidden_patterns)
           .isEmpty());
  if (file_manager_can_write(settings_, working_directory_,
                             current_directory_)) {
    QString error;
    if (!atomic_metadata_update(file_filters_path(current_directory_),
                                file_filter_policy_, &error))
      QMessageBox::warning(this, tr("Uložení selhalo"), error);
  }
}

void FileManagerTab::add_file_type_filter(const QString& path) {
  const QFileInfo file(path);
  const QString directory = file.absolutePath();
  if (purpose_ != Purpose::Browse || !file.isFile() || file.suffix().isEmpty() ||
      !file_manager_can_write(settings_, working_directory_, directory)) return;
  auto policy = local_file_filters(directory);
  auto hidden = file_pattern_list(policy.value("Filters/Hide"));
  const QString pattern = cad_files::exclusion(file);
  if (!hidden.contains(pattern, Qt::CaseInsensitive)) hidden << pattern;
  QString error;
  if (!atomic_metadata_update(file_filters_path(directory), {{"Filters/Hide", hidden}}, &error)) {
    QMessageBox::warning(this, tr("Uložení selhalo"), error);
    return;
  }
  for (auto& source : sources_)
    static_cast<DirectoryTreeFilter*>(source.proxy)->clear_label_cache();
  if (current_directory_ == directory) refresh_directory();
}

void FileManagerTab::edit_filters() {
  filters_->setChecked(
      !effective_file_filters(file_filter_policy_,
                              settings_.file_manager.hidden_patterns)
           .isEmpty());
  const QString directory = current_directory_;
  auto *dialog = new FileFiltersDialog(
      directory, file_filter_policy_, settings_.file_manager.hidden_patterns,
      !current_source_read_only() && ancestor_removal_lock(directory).isEmpty(),
      window());
  dialog->saved = [this, directory](QStringList hidden, bool inherit) {
    if (!file_manager_can_write(settings_, working_directory_, directory))
      throw std::runtime_error(
          tr("The destination is read-only or protected.").toStdString());
    QString error;
    if (!atomic_metadata_update(
            file_filters_path(directory),
            {{"Filters/Hide", hidden}, {"Filters/InheritGlobal", inherit}},
            &error))
      throw std::runtime_error(error.toStdString());
    for (auto &source : sources_)
      static_cast<DirectoryTreeFilter *>(source.proxy)->clear_label_cache();
    if (current_directory_ == directory)
      refresh_directory();
  };
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->show();
}

void FileManagerTab::update_actions() {
  use_current_directory_->setEnabled(purpose_==Purpose::Browse&&static_cast<bool>(working_directory_requested)&&
      current_directory_!=working_directory_&&QFileInfo(current_directory_).isDir());
  const auto protection = ancestor_removal_lock(current_directory_);
  const bool read_only = current_source_read_only();
  const auto* source_policy=file_manager_source_policy(settings_,current_directory_);
  const bool writable = !read_only && protection.isEmpty();
  const QString reason = read_only
      ? tr("Source '%1' is read-only. Change 'Read only' in Settings > File Manager > Data sources.").arg(source_policy?source_policy->name:current_source_label())
      : protection.isEmpty() ? QString{}
      : tr("Folder contents are protected in '%1'. Change the protection in that folder's Properties.").arg(QDir::toNativeSeparators(protection));
  for (auto* button : {new_directory_, move_, remove_}) {
    button->setEnabled(writable);
    button->setToolTip(reason);
    button->setStatusTip(reason);
  }
  const bool destination_writable = QFileInfo(working_directory_).isDir() &&
      file_manager_can_write(settings_, working_directory_, working_directory_);
  copy_->setEnabled(destination_writable);
  move_->setEnabled(writable && destination_writable);
  copy_->setToolTip(destination_writable ? QDir::toNativeSeparators(working_directory_) :
      tr("The destination is read-only or protected."));
  if (writable) move_->setToolTip(copy_->toolTip());
  if(auto* model=configuration_->findChild<QPushButton*>("fileManagerCopyChoice")) {
      model->setEnabled(destination_writable);
      model->setToolTip(copy_->toolTip());
  }
}
static QStringList clipboard_file_paths(){
    const auto* mime=QApplication::clipboard()->mimeData();
    if(!mime)return {};
    auto urls=mime->urls();
    if(urls.isEmpty()&&mime->hasFormat("x-special/gnome-copied-files")){
        auto lines=mime->data("x-special/gnome-copied-files").split('\n');
        if(lines.isEmpty()||lines.takeFirst().trimmed()!="copy")return {};
        for(const auto& line:lines)if(!line.trimmed().isEmpty())urls.append(QUrl::fromEncoded(line.trimmed()));
    }
    QStringList paths;
    for(const auto& url:urls){
        if(!url.isLocalFile()||url.hasQuery()||url.hasFragment())return {};
        const auto path=url.toLocalFile();
        if(!QDir::isAbsolutePath(path)||path.contains(QChar::Null))return {};
        paths.append(QDir::cleanPath(path));
    }
    paths.removeDuplicates();
    return paths;
}

void FileManagerTab::add_paste_action(QMenu& menu,const QString& directory,QAction* before){
    if(purpose_!=Purpose::Browse)return;
    auto* paste=new QAction(resource_icon("file-copy"),tr("Paste"),&menu);
    paste->setObjectName("fileManagerPaste");
    const auto paths=clipboard_file_paths();
    paste->setEnabled(!paths.isEmpty()&&file_manager_can_write(settings_,working_directory_,directory));
    connect(paste,&QAction::triggered,this,[this,directory,paths]{
        if(!paths.isEmpty()&&paths==clipboard_file_paths())copy_paths(paths,directory,false,true);
    });
    menu.insertAction(before,paste);
}

void FileManagerTab::add_directory_backup_action(QMenu& menu,const QString& directory){
    const auto path=QFileInfo(directory).canonicalFilePath();
    if(path.isEmpty()||(path+"/").contains("/0000-index/",Qt::CaseInsensitive))return;
    auto* action=menu.addAction(resource_icon("save-as"),tr("Back up folder…"));
    action->setObjectName("fileManagerFolderBackup");
    action->setEnabled(file_manager_can_write(settings_,working_directory_,path));
    connect(action,&QAction::triggered,this,[this,path]{
        if(!file_manager_can_write(settings_,working_directory_,path))return;
        QString destination,error;
        {
            ui::OperationActivity activity(window(),this);
            ui::OperationActivity::Scope busy(&activity,tr("Backing up…"));
            error=ui::run_background_task([path,&destination]{return snapshot_folder(path,destination);});
        }
        if(!error.isEmpty())QMessageBox::critical(this,tr("Back up folder…"),error);
        else QMessageBox::information(this,tr("Back up folder…"),
                                      tr("Backup created in %1").arg(QDir::toNativeSeparators(destination)));
    });
    auto* history=menu.addAction(resource_icon("web-folder"),tr("Version history…"));
    history->setObjectName("fileManagerFolderHistory");
    history->setEnabled(!folder_history::snapshots(path).isEmpty());
    connect(history,&QAction::triggered,this,[this,path]{
        const auto versions=folder_history::snapshots(path);
        if (versions.isEmpty()) return;
        auto* dialog=new FolderHistoryDialog(path,versions,[this]{
            return [settings=settings_,working=working_directory_](const QString& folder){
                return file_manager_can_write(settings,working,folder,true);
            };
        },[this](const QString& file){
            return restore_target_open && restore_target_open(file);
        },[this]{
            for (const auto& page:sources_)
                static_cast<DirectoryTreeFilter*>(page.proxy)->clear_label_cache();
            refresh_contents();
        },window());
        connect(this,&QObject::destroyed,dialog,&QDialog::reject);
        dialog->show();
    });
}

void FileManagerTab::add_new_directory_action(QMenu& menu,QAction* before,const QString& directory){
    auto* create=new QAction(new_directory_->icon(),new_directory_->text(),&menu);
    create->setObjectName("fileManagerNewSubdirectory");
    create->setEnabled(file_manager_can_write(settings_,working_directory_,directory));
    connect(create,&QAction::triggered,this,[this,directory]{create_directory(directory);});
    menu.insertAction(before,create);
    add_paste_action(menu,directory,before);
    const auto source=std::find_if(sources_.begin(),sources_.end(),[&](const auto& page){
        return page.source.factory && page.source.id=="manufacturers" &&
               path_belongs_to(directory,page.source.resolved_path);
    });
    if(source==sources_.end() || source->source.read_only)return;
    const auto root=QDir(source->source.resolved_path).absolutePath();
    using manufacturers::Action;
    const auto add=[&](Action action,const QString& label,const QString& name){
        auto* item=new QAction(resource_icon(action==Action::Add?"web-folder":"web-refresh"),label,&menu);
        item->setObjectName(name);
        item->setEnabled(file_manager_can_write(settings_,working_directory_,directory));
        connect(item,&QAction::triggered,this,[this,root,directory,action]{
            const auto writable=[settings=settings_,working=working_directory_](const QString& path){
                return file_manager_can_write(settings,working,path,true);
            };
            manufacturers::openBrowser(window(),this,root,directory,settings_.language,action,writable,[this]{
                for(const auto& page:sources_)
                    if(page.source.id=="manufacturers")
                        static_cast<DirectoryTreeFilter*>(page.proxy)->clear_label_cache();
                refresh_directory();
            });
        });
        menu.insertAction(before,item);
    };
    add(Action::Add,tr("Add from catalogue…"),"manufacturerCatalogueAdd");
    if(directory==root)add(Action::CheckAll,tr("Check for updates…"),"manufacturerCatalogueCheck");
    else if(QFileInfo(QDir(directory).filePath(manufacturers::recordPath)).isFile())
        add(Action::UpdateFolder,tr("Update this folder…"),"manufacturerCatalogueUpdate");
}

void FileManagerTab::create_directory(const QString& directory) {
  if (!file_manager_can_write(settings_, working_directory_, directory))return;
  const auto prototype=std::make_shared<QString>();
  auto *dialog = new PathNameDialog(
      tr("New folder…"), {},
      [this, directory,prototype](const QString &name) {
        if (!file_manager_can_write(settings_, working_directory_, directory) ||
            QFileInfo::exists(QDir(directory).filePath(name)))
          throw std::runtime_error(
              tr("The folder cannot be created.").toStdString());
        create_directory_from_prototype(directory,name,*prototype,PrototypeCopy::NewFolder,
                                       {settings_.file_manager.company_logo,settings_.default_company_logo()});
        for(const auto& source:sources_)
            if(path_belongs_to(directory,source.source.resolved_path))
                static_cast<DirectoryTreeFilter*>(source.proxy)->clear_label_cache();
        if (current_directory_ == directory)
          refresh_directory();
      },
      window());
  auto* choices=new QComboBox(dialog);choices->setObjectName("fileManagerDirectoryPrototype");choices->addItem(tr("Empty folder"),QString{});
  const QDir prototypes(settings_.resolved_paths.value("DirectoryPrototypes"));
  if(!settings_.resolved_paths.value("DirectoryPrototypes").isEmpty())for(const auto& item:prototypes.entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks,QDir::Name))
      if(item.fileName().compare("0000-index",Qt::CaseInsensitive)!=0)
          choices->addItem(item.fileName(),item.absoluteFilePath());
  auto* form=new QFormLayout;form->addRow(tr("Directory prototype"),choices);dialog->content_layout()->addLayout(form);
  connect(choices,&QComboBox::currentIndexChanged,dialog,[choices,prototype]{*prototype=choices->currentData().toString();});
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->show();
}
void FileManagerTab::save_parameter(const QModelIndex &index) {
  if (refreshing_files_ || index.column() < file_parameter_first_column)
    return;
  if (!file_manager_can_write(settings_,working_directory_,current_directory_,true)) {
    refresh_files();
    return;
  }
  auto *item = files_->itemFromIndex(index);
  auto *header = files_->headerItem();
  if (!item || !header)
    return;
  const QString parameter =
                    header->data(index.column(), Qt::UserRole).toString(),
                id = item->data(0, Qt::UserRole + 1).toString();
  if (parameter.isEmpty() || id.isEmpty())
    return;
  if (item->data(0, Qt::UserRole + 2).toString() == "zima-cad") {
    if (!native_parameter_edit_requested) {
      if (isVisible())
        QMessageBox::warning(this, tr("Správce souborů"),
                             tr("Nativní parametry nyní nelze upravit."));
      refresh_files();
      return;
    }
    const QString mapped_parameter=item->data(index.column(),Qt::UserRole+6).toString();
    const QString native_error =
        native_parameter_edit_requested(item->data(0, Qt::UserRole).toString(),
                                        mapped_parameter.isEmpty()?parameter:mapped_parameter,
                                        item->text(index.column()));
    if (!native_error.isEmpty()) {
      if (isVisible())
        QMessageBox::critical(this, tr("Uložení selhalo"), native_error);
      refresh_files();
      return;
    }
    native_parameter_cache_.remove(item->data(0, Qt::UserRole).toString());
  }
  QSettings existing(metadata_path(current_directory_), QSettings::IniFormat);
  QString value_key = QStringLiteral("Parts/%1/%2").arg(id, parameter);
  if (item->data(index.column(), Qt::UserRole + 5).toBool())
    value_key += QLatin1Char('/') + settings_.language;
  QMap<QString, QVariant> update{{value_key, item->text(index.column())}};
  if (existing.value("Directory/Version", 2).toInt() < 3) {
    QStringList parameters;
    for (int column = file_parameter_first_column;
         column < files_->columnCount(); ++column) {
      const QString key = header->data(column, Qt::UserRole).toString();
      if (!key.isEmpty())
        parameters.push_back(key);
    }
    update.insert("Directory/Version", 3);
    update.insert("Directory/Kind",
                  existing.value("Directory/Kind", "directory"));
    update.insert("Directory/Id",
                  existing.value("Directory/Id", QUuid::createUuid().toString(
                                                     QUuid::WithoutBraces)));
    update.insert("Directory/Parameters", parameters.join(','));
  }
  if (item->data(0, Qt::UserRole + 2).toString() == "zima-cad") {
    const QString file_path = item->data(0, Qt::UserRole).toString();
    update.insert(QStringLiteral("Files/%1/Provider").arg(id), "zima-cad");
    update.insert(QStringLiteral("Files/%1/Path").arg(id),
                  QFileInfo(file_path).fileName());
    update.insert(QStringLiteral("Files/%1/ModifiedUtc").arg(id),
                  QFileInfo(file_path).lastModified().toUTC().toString(
                      Qt::ISODateWithMs));
  }
  QString error;
  if (atomic_metadata_update(metadata_path(current_directory_), update,
                             &error)) {
    apply_file_filters();
    return;
  }
  if (isVisible())
    QMessageBox::critical(this, tr("Uložení selhalo"), error);
  else
    qWarning().noquote() << error;
  refresh_files();
}
bool FileManagerTab::current_source_read_only()const{return !file_manager_source_writable(settings_,working_directory_,current_directory_);}
QString FileManagerTab::current_source_label()const{const int index=source_index_for(current_directory_);return index<0?QString{}:sources_.at(index).source.name;}

void FileManagerTab::open_entry(const QString& path) {
    const QFileInfo info(path);
    if(info.isDir()){navigate(path);return;}
    if(purpose_!=Purpose::Browse){select_component_file(path);return;}
    const QString suffix=info.suffix().toLower();
    const auto revision=cad_files::revision(info.fileName());
    const bool neutral=suffix=="neu" || revision.captured(2).compare("neu",Qt::CaseInsensitive)==0;
    if((neutral || suffix=="f3d" || suffix=="ipt" || suffix=="ifc" || suffix=="sldprt" || suffix=="sldasm" || suffix=="fcstd" || suffix=="glb" || suffix=="blend" || suffix=="mitcad" || suffix=="sc" || QStringList{"toolz","prtz","asmz","drwz","frmz","tblz","symz","matz","pdf","dxf","dwg","step","stp","iges","igs","stl"}.contains(suffix))&&open_file_requested){
        open_file_requested(path);
        return;
    }
    // A numeric revision is not a reliable system file association. Use
    // the same opt-in launcher and working directory as the context menu.
    if(proe::document(info)){
        const auto config=proe::options(proe_settings_path(settings_));
        if(config.enabled){launch_proe(this,config,info);return;}
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

static void add_system_folder_action(QMenu& menu,QAction* before,const QString& path){
#ifdef Q_OS_WIN
    const auto label=QObject::tr("Open in File Explorer");
#else
    const auto label=QObject::tr("Open in system file manager");
#endif
    auto* action=new QAction(resource_icon("web-folder"),label,&menu);
    action->setObjectName("fileManagerOpenSystemFolder");
    menu.insertAction(before,action);
    QObject::connect(action,&QAction::triggered,&menu,[parent=menu.parentWidget(),path]{
        if(!QFileInfo(path).isDir()||!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
            QMessageBox::warning(parent,QObject::tr("Správce souborů"),
                                 QObject::tr("Cannot open folder %1").arg(QDir::toNativeSeparators(path)));
    });
}

void FileManagerTab::show_source_menu(int index,const QPoint& global_point){
    if(purpose_!=Purpose::Browse||index<0||index>=sources_.size())return;
    const auto& source=sources_.at(index).source;const QString directory=source.resolved_path;if(!QFileInfo(directory).isDir())return;
    QMenu menu(this);menu.setObjectName("fileManagerSourceMenu");auto* open=menu.addAction(resource_icon("web-folder"),tr("Otevřít"));auto* tab=menu.addAction(resource_icon("new"),tr("Otevřít v novém tabu"));auto* working=menu.addAction(resource_icon("web-home"),tr("Nastavit jako pracovní adresář"));working->setObjectName("fileManagerSetWorkingDirectory");working->setEnabled(static_cast<bool>(working_directory_requested));connect(working,&QAction::triggered,this,[this,directory]{if(working_directory_requested){working_directory_requested(directory);if(working_directory_==directory)navigate_home();}});menu.addSeparator();auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti adresáře…"));properties->setObjectName("fileManagerSourceProperties");
    auto* project=menu.addAction(resource_icon("properties"),is_project_directory(directory)?tr("Upravit projektový přehled"):tr("Vytvořit projektový přehled"));project->setObjectName("fileManagerSourceProject");project->setEnabled(file_manager_can_write(settings_,working_directory_,directory));
    connect(open,&QAction::triggered,this,[this,index]{navigate_source(index);});connect(tab,&QAction::triggered,this,[this,directory]{if(new_tab_requested)new_tab_requested(directory);});connect(properties,&QAction::triggered,this,[this,directory]{edit_directory(directory);});connect(project,&QAction::triggered,this,[this,directory]{edit_project(directory,!is_project_directory(directory));});
    add_system_folder_action(menu,working,directory);
    add_new_directory_action(menu,properties,directory);
    add_directory_backup_action(menu,directory);
    add_storage_action(menu,this,settings_,&source,directory,true);
    script_actions(menu,this,settings_,QFileInfo(directory));
    proe_actions(menu,this,settings_,QFileInfo(directory));
    menu.exec(global_point);
}

void FileManagerTab::show_tree_menu(QTreeView* tree,const QPoint& point,const QString& directory){
    if(purpose_!=Purpose::Browse)return;
    QFileInfo info(directory);
    if(directory.isEmpty()){
        const QModelIndex index=tree->indexAt(point);if(!index.isValid())return;
        const auto page=std::ranges::find_if(sources_,[tree](const auto& source){return source.tree==tree;});
        if(page==sources_.end())return;
        info=page->model->fileInfo(page->proxy->mapToSource(index));
    }
    if(!info.isDir()||source_index_for(info.absoluteFilePath())<0)return;
    QMenu menu(this);menu.setObjectName("fileManagerTreeMenu");auto* open=menu.addAction(resource_icon("web-folder"),tr("Otevřít"));auto* tab=menu.addAction(resource_icon("new"),tr("Otevřít v novém tabu"));auto* working=menu.addAction(resource_icon("web-home"),tr("Nastavit jako pracovní adresář"));working->setObjectName("fileManagerSetWorkingDirectory");working->setEnabled(static_cast<bool>(working_directory_requested));connect(working,&QAction::triggered,this,[this,info]{if(working_directory_requested){const auto target=info.absoluteFilePath();working_directory_requested(target);if(working_directory_==target)navigate_home();}});menu.addSeparator();auto* properties=menu.addAction(resource_icon("properties"),tr("Vlastnosti adresáře…"));properties->setObjectName("fileManagerDirectoryProperties");auto* project=menu.addAction(resource_icon("properties"),is_project_directory(info.absoluteFilePath())?tr("Upravit projektový přehled"):tr("Vytvořit projektový přehled"));project->setEnabled(file_manager_can_write(settings_,working_directory_,info.absoluteFilePath()));
    project->setObjectName("fileManagerDirectoryProject");
    add_system_folder_action(menu,working,info.absoluteFilePath());
    add_new_directory_action(menu,properties,info.absoluteFilePath());
    add_directory_backup_action(menu,info.absoluteFilePath());
    add_storage_action(menu,this,settings_,file_manager_source_policy(settings_,info.absoluteFilePath()),info.absoluteFilePath());
    script_actions(menu,this,settings_,info);
    proe_actions(menu,this,settings_,info);
    menu.addSeparator();
    auto* remove=menu.addAction(resource_icon("delete"),tr("Smazat…"));
    remove->setObjectName("fileManagerDeleteDirectory");
    remove->setEnabled(removable_directory(info)&&ancestor_removal_lock(info.absoluteFilePath()).isEmpty());
    connect(remove,&QAction::triggered,this,[this,path=info.absoluteFilePath()]{delete_paths({path});});
    const auto selected=menu.exec(tree->viewport()->mapToGlobal(point));
    if(selected==open)navigate(info.absoluteFilePath());
    else if(selected==tab&&new_tab_requested)new_tab_requested(info.absoluteFilePath());
    else if(selected==properties)edit_directory(info.absoluteFilePath());
    else if(selected==project)edit_project(info.absoluteFilePath(),!is_project_directory(info.absoluteFilePath()));
}

void FileManagerTab::edit_directory(const QString& directory){
    const bool editable=file_manager_can_write(settings_,working_directory_,directory);
    const bool protection_editable=file_manager_can_change_protection(settings_,working_directory_,directory);
    auto* dialog=new DirectoryEditor(directory,settings_,editable,protection_editable,window());dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->save=[this,owner=QPointer<FileManagerTab>(this),directory,editable,protection_editable]
            (const DirectoryValues& values,bool changed,const QString& selected)->QString {
        if(!owner)return tr("Uložení selhalo");
        const auto metadata_file=metadata_path(directory);
        if(!editable) {
            if(protection_editable&&!values.prevent_removal&&
                    file_manager_can_change_protection(settings_,working_directory_,directory)&&directory_prevents_removal(directory)) {
                QString error;
                if(!atomic_metadata_update(metadata_file,{{"Directory/PreventRemoval",false}},&error))return error;
                if(path_belongs_to(current_directory_,clean_path(directory)))refresh_directory();
            }
            return {};
        }
        if(!changed && selected.isEmpty())return {};
        if(!file_manager_can_write(settings_,working_directory_,directory))
            return tr("The folder is protected. Unlock it before editing metadata.");
        const QDir index(QDir(directory).filePath("0000-index"));
        if(!safe_index_target(changed?metadata_file:index.filePath("01."+QFileInfo(selected).suffix().toLower())) ||
           !QDir().mkpath(index.path()))return tr("Adresář metadat nelze vytvořit.");
        DirectoryArtwork artwork(index.path());
        if(!selected.isEmpty()) {
            const auto current=directory_image(index,settings_.language);
            const auto stem=current.isEmpty()?QStringLiteral("01"):QFileInfo(current).completeBaseName();
            if(!artwork.install(selected,stem,true))return tr("Soubor nelze zkopírovat: %1").arg(selected);
        }
        // A cover-only change must leave existing HTML and legacy metadata byte-for-byte intact.
        if(changed) {
            QString logo_name;
            if(values.branding!=DirectoryBrandingMode::None) {
                const auto base=values.branding==DirectoryBrandingMode::LogoOnly?QStringLiteral("logo"):QStringLiteral("logo-text");
                if(!artwork.install(values.logo,base,false))return tr("Logo nelze zkopírovat do adresáře metadat.");
                logo_name=base+"."+QFileInfo(values.logo).suffix().toLower();
            }
            QSettings metadata(metadata_file,QSettings::IniFormat);
            metadata.setAtomicSyncRequired(true);
            metadata.setValue("Directory/Version",3);
            if(metadata.value("Directory/Kind").toString().trimmed().isEmpty())metadata.setValue("Directory/Kind","directory");
            if(metadata.value("Directory/Id").toString().trimmed().isEmpty())
                metadata.setValue("Directory/Id",QUuid::createUuid().toString(QUuid::WithoutBraces));
            for(auto it=values.labels.cbegin();it!=values.labels.cend();++it)
                metadata.setValue("Directory/Label/"+it.key(),it.value());
            metadata.setValue("Directory/SubdirectoriesAsParts",values.subdirectories_as_parts);
            metadata.setValue("Directory/AutoIndex",values.auto_index);
            metadata.setValue("Directory/OverviewContent",values.content);
            metadata.setValue("Directory/PreventRemoval",values.prevent_removal);
            metadata.setValue("Directory/PreventParameterEdit",values.prevent_parameter_edit);
            metadata.setValue("Directory/IncludeParameters",values.include_parameters);
            metadata.setValue("Directory/IncludeThumbnails",values.include_thumbnails);
            metadata.setValue("Directory/LogoMode",values.branding==DirectoryBrandingMode::None?"none":
                                                   values.branding==DirectoryBrandingMode::LogoOnly?"logo":"logo-text");
            metadata.setValue("Directory/Logo",logo_name);
            QStringList parameter_ids;
            metadata.beginGroup("Parameters");
            metadata.remove("");
            metadata.endGroup();
            for(const auto& parameter:values.parameters) {
                parameter_ids<<parameter.id;
                for(auto it=parameter.labels.cbegin();it!=parameter.labels.cend();++it)
                    metadata.setValue(QStringLiteral("Parameters/%1/Label/%2").arg(parameter.id,it.key()),it.value());
            }
            metadata.setValue("Directory/Parameters",parameter_ids.join(','));
            metadata.sync();
            if(metadata.status()!=QSettings::NoError)return tr("Metadata nelze atomicky uložit.");
        }
        artwork.commit();
        if(changed) {
            for(auto& source:sources_)static_cast<DirectoryTreeFilter*>(source.proxy)->clear_label_cache();
            refresh_source_labels();
        }
        if(path_belongs_to(current_directory_,clean_path(directory)))refresh_directory();
        return {};
    };
    dialog->show();
}

void FileManagerTab::edit_project(const QString &directory, bool create) {
    if (!file_manager_can_write(settings_, working_directory_, directory))
        return;
    const auto path = metadata_path(directory);
    QSettings metadata(path, QSettings::IniFormat);
    const bool exists = QFileInfo::exists(path);
    const int version = metadata.value("Directory/Version", exists && !create ? 2 : 3).toInt();
    QFile input(path);
    const auto error = [this, path] {
        QMessageBox::warning(
            this, tr("Projektový přehled"),
            tr("Cannot safely convert the project metadata. The original file was kept: %1").arg(path));
    };
    if (!safe_index_target(path) || (version != 2 && version != 3) ||
        metadata.status() != QSettings::NoError || (exists && !input.open(QIODevice::ReadOnly))) {
        error();
        return;
    }
    const QByteArray original = exists ? input.readAll() : QByteArray{};
    if (input.error() != QFileDevice::NoError) {
        error();
        return;
    }
    input.close();
    const auto language = settings_.language;
    ProjectValues values{metadata.value("Project/Number").toString(),
                         translated_value(metadata, "Project/Title", language),
                         metadata.value("Project/Customer").toString(),
                         translated_value(metadata, "Project/Description", language),
                         metadata.value("Project/Preview").toString(),
                         metadata.value("Project/Logo").toString(),
                         version == 2,
                         metadata.value("Project/EditableOverview", version == 2).toBool(),
                         metadata.value("Directory/OverviewContent").toString()};
    if (values.title.isEmpty())
        values.title = directory_label(directory, language);
    if (values.convert) {
        if (values.preview.isEmpty())
            values.preview = QFileInfo(first_existing_image(directory, {}, language, {"01"})).fileName();
        if (values.logo.isEmpty())
            values.logo = QFileInfo(first_existing_image(directory, {}, language,
                                                         {"logo", "ZIMA-Engineering", "logo-text"}))
                              .fileName();
    }
    auto *dialog = new ProjectEditor(values, directory, settings_, window());
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(this, &QObject::destroyed, dialog, &QDialog::reject);
    dialog->save = [this, directory, path, language, original, exists, error](const ProjectValues &values) {
        QFile current(path);
        if (!file_manager_can_write(settings_, working_directory_, directory) || !safe_index_target(path) ||
            exists != current.exists() ||
            (exists && (!current.open(QIODevice::ReadOnly) || current.readAll() != original ||
                        current.error() != QFileDevice::NoError))) {
            error();
            return false;
        }
        current.close();
        QMap<QString, QVariant> updates{{"Directory/Version", 3},
                                        {"Directory/Kind", "project"},
                                        {"Directory/Label/" + language, values.title},
                                        {"Project/Number", values.number},
                                        {"Project/Title/" + language, values.title},
                                        {"Project/Customer", values.customer},
                                        {"Project/Description/" + language, values.description},
                                        {"Project/EditableOverview", values.editable_overview},
                                        {"Directory/OverviewContent", values.content}};
        if (QSettings(path, QSettings::IniFormat).value("Directory/Id").toString().isEmpty())
            updates.insert("Directory/Id", QUuid::createUuid().toString(QUuid::WithoutBraces));
        const auto index = QFileInfo(path).dir();
        QStringList added;
        const auto import_image = [&](QString selected, const QString &key) {
            const QFileInfo source(selected);
            if (!selected.isEmpty() && source.isAbsolute()) {
                if (!source.isFile() || source.isSymLink() || !QImageReader(selected).canRead())
                    return false;
                if (source.absolutePath() == index.absolutePath())
                    selected = source.fileName();
                else {
                    selected =
                        QUuid::createUuid().toString(QUuid::WithoutBraces) + "." + source.suffix().toLower();
                    const auto target = index.filePath(selected);
                    if (!QDir().mkpath(index.path()) || !QFile::copy(source.filePath(), target))
                        return false;
                    added << target;
                }
            }
            updates.insert(key, selected);
            return true;
        };
        QString message;
        if (!import_image(values.preview, "Project/Preview") || !import_image(values.logo, "Project/Logo") ||
            !(values.convert ? convert_project_metadata(path, original, updates, &message)
                             : atomic_metadata_update(path, updates, &message))) {
            for (const auto &file : added)
                QFile::remove(file);
            QMessageBox::critical(this, tr("Uložení selhalo"),
                                  message.isEmpty() ? tr("Metadata nelze atomicky uložit.") : message);
            return false;
        }
        return true;
    };
    connect(dialog, &QDialog::accepted, this, [this, directory] {
        for (auto &source : sources_)
            static_cast<DirectoryTreeFilter *>(source.proxy)->clear_label_cache();
        refresh_source_labels();
        if (path_belongs_to(current_directory_, clean_path(directory)))
            refresh_directory();
    });
    dialog->show();
}

FileManagerTab::~FileManagerTab(){save_column_layout();}
void FileManagerTab::refresh_contents(){native_parameter_cache_.clear();refresh_directory();}
void FileManagerTab::refresh_materials(){
    for(auto it=native_parameter_cache_.begin();it!=native_parameter_cache_.end();)if(QFileInfo(it.key()).suffix().compare("matz",Qt::CaseInsensitive)==0)it=native_parameter_cache_.erase(it);else ++it;
    refresh_overview();refresh_files();update_actions();
}

namespace {
QString column_id(QTreeWidget* table,int column){
    if(column<file_parameter_first_column)return QStringList{"file","preview","type","size","modified"}.at(column);
    return "parameter:"+table->headerItem()->data(column,Qt::UserRole).toString();
}
QString column_settings_path(const ApplicationSettings& settings){
    if(!settings.local_config_path.isEmpty())return QDir(QFileInfo(settings.local_config_path).absolutePath()).filePath("file-manager-layout.ini");
    if(!settings.installation_root.isEmpty())return QDir(settings.installation_root).filePath("config/file-manager-layout.ini");
    return settings.base_config_path.isEmpty()?QString{}:QDir(QFileInfo(settings.base_config_path).absolutePath()).filePath("file-manager-layout.ini");
}
}
void FileManagerTab::save_column_layout(){
    if(!files_||files_->columnCount()<4||refreshing_files_)return;const QString path=column_settings_path(settings_);if(path.isEmpty())return;
    QSettings settings(path,QSettings::IniFormat);QStringList order;
    for(int visual=0;visual<files_->columnCount();++visual){const int logical=files_->header()->logicalIndex(visual);const QString id=column_id(files_,logical);order<<id;settings.setValue("Widths/"+id,files_->columnWidth(logical));}
    settings.setValue("Table/Order",order);
    settings.setValue("Table/HideType",files_->isColumnHidden(2));
    settings.sync();
}
void FileManagerTab::restore_column_layout(){
    QSettings settings(column_settings_path(settings_),QSettings::IniFormat);
    files_->setColumnHidden(2,settings.value("Table/HideType",false).toBool());
    QStringList order=settings_.base_config_path.isEmpty()?QStringList{}:settings.value("Table/Order").toStringList();
    if(!order.isEmpty()&&!order.contains("preview"))order.insert(std::max<qsizetype>(0,order.indexOf("file")+1),"preview");
    for(int column=0;column<files_->columnCount();++column){files_->resizeColumnToContents(column);const int initial=std::clamp(files_->columnWidth(column),column==0?180:95,column==0?360:240);files_->setColumnWidth(column,settings.value("Widths/"+column_id(files_,column),initial).toInt());}
    files_->setColumnWidth(file_preview_column,settings.value("Widths/preview",files_->iconSize().width()+4).toInt());
    int visual=0;for(const auto& id:order)for(int logical=0;logical<files_->columnCount();++logical)if(column_id(files_,logical)==id){files_->header()->moveSection(files_->header()->visualIndex(logical),visual++);break;}
}

QStringList FileManagerTab::selected_paths()const{QStringList paths;for(int i=0;i<files_->topLevelItemCount();++i){auto* item=files_->topLevelItem(i);if(item->checkState(0)==Qt::Checked)paths<<item->data(0,Qt::UserRole).toString();}return paths;}

void FileManagerTab::copy_selected(bool move){
    const auto paths=selected_paths();
    if(paths.isEmpty()){QMessageBox::information(this,tr("Správce souborů"),tr("Nejprve zaškrtněte soubory nebo adresáře."));return;}
    // A single assembly needs its source documents even when the file
    // filter hides them. A batch or a move keeps the ordinary file semantics.
    if(!move&&catalogue_requested&&paths.size()==1&&paths.first().endsWith(".asmz",Qt::CaseInsensitive)) {
        for(int i=0;i<files_->topLevelItemCount();++i) {
            auto* item=files_->topLevelItem(i);
            if(item->data(0,Qt::UserRole).toString()==paths.first()&&item->data(0,familyOwnerRole).isValid()) {
                activate_choice(item,true);
                return;
            }
        }
    }
    copy_paths(paths,working_directory_,move,false);
}

void FileManagerTab::copy_paths(const QStringList& paths,const QString& destination,bool move,bool from_clipboard){
    if(!QFileInfo(destination).isDir() || !file_manager_can_write(settings_,working_directory_,destination)) {
        QMessageBox::warning(this,tr("Operace se nezdařila"),tr("The destination is read-only or protected."));return;
    }
    const auto target=QFileInfo(destination).canonicalFilePath();
    QStringList pending=paths;
    QList<PasteConflict> conflicts;
    if(from_clipboard){
        ui::OperationActivity activity(window(),this);
        ui::OperationActivity::Scope busy(&activity,tr("Copying files…"));
        const auto plan=ui::run_background_task([paths,destination,target] {
            return plan_paste(paths,destination,target);
        });
        if(!plan.error.isEmpty()){QMessageBox::critical(this,tr("Operace se nezdařila"),plan.error);return;}
        conflicts=plan.conflicts;
    }
    QMap<QString,PasteConflict> approved;
    for(const auto& item:conflicts){
        QMessageBox question(QMessageBox::Question,tr("Paste"),tr("This file already exists. Overwrite it?"),
                             QMessageBox::Yes|QMessageBox::No|QMessageBox::Cancel,this);
        question.setObjectName("fileManagerPasteOverwrite");
        question.setTextFormat(Qt::PlainText);
        question.setInformativeText(QDir::toNativeSeparators(item.target));
        question.button(QMessageBox::Yes)->setText(tr("Overwrite"));
        question.button(QMessageBox::No)->setText(tr("Přeskočit"));
        question.button(QMessageBox::Cancel)->setText(tr("Zrušit"));
        question.setDefaultButton(QMessageBox::Cancel);
        question.setEscapeButton(QMessageBox::Cancel);
        const auto choice=question.exec();
        if(choice==QMessageBox::Yes)approved.insert(item.source,item);
        else if(choice==QMessageBox::No)pending.removeAll(item.source);
        else return;
    }
    if(pending.isEmpty())return;
    QString error;
    if(QFileInfo(destination).canonicalFilePath()!=target||!file_manager_can_write(settings_,working_directory_,target)){
        QMessageBox::warning(this,tr("Operace se nezdařila"),tr("The destination is read-only or protected."));return;
    }
    {
        ui::OperationActivity activity(window(),this);
        ui::OperationActivity::Scope busy(&activity,move?tr("Moving files…"):tr("Copying files…"));
        error=ui::run_background_task([paths=pending,destination,target,move,from_clipboard,approved] {
            if(!from_clipboard)for(const auto& path:paths){
                const QFileInfo info(path);
                if(info.isDir()&&(path_belongs_to(destination,path)||path_belongs_to(target,info.canonicalFilePath())))
                    return QObject::tr("Cílový adresář musí být mimo kopírovaný nebo přesouvaný adresář.");
            }
            for(const auto& item:approved)if(!item.unchanged())
                return QObject::tr("The destination changed. Paste again to review it: %1").arg(item.target);
            if(move)for(const auto& path:paths)if(const auto locked=removal_lock(QFileInfo(path));!locked.isEmpty())
                return QObject::tr("Adresář „%1“ je chráněný. Ochranu vypněte ve Vlastnostech adresáře před mazáním nebo přesouváním jeho obsahu.").arg(QDir::toNativeSeparators(locked));
            for(const auto& path:paths) {
                if(auto it=approved.constFind(path);it!=approved.cend()){
                    const auto failure=replace_pasted_file(it.value());
                    if(!failure.isEmpty())return failure;
                    continue;
                }
                QString failure;if(!copy_path(path,target,&failure,from_clipboard))return failure;
                if(move) {
                    const QFileInfo info(path);
                    // Do not remove an original whose directory became protected
                    // while its copy was being written.
                    const bool removed=removal_lock(info).isEmpty()&&(info.isDir()?QDir(path).removeRecursively():QFile::remove(path));
                    if(!removed)return QObject::tr("Kopie vznikla, ale původní položku nelze odstranit: %1").arg(path);
                }
            }
            return QString{};
        });
    }
    if(!error.isEmpty())QMessageBox::critical(this,tr("Operace se nezdařila"),error);
    refresh_directory();
}

void FileManagerTab::delete_selected(){
    const auto paths=selected_paths();
    if(paths.isEmpty()){QMessageBox::information(this,tr("Správce souborů"),tr("Nejprve zaškrtněte soubory nebo adresáře."));return;}
    delete_paths(paths);
}

bool FileManagerTab::removable_directory(const QFileInfo& directory)const{
    const auto target=directory.canonicalFilePath();
    if(target.isEmpty()||!directory.isDir()||directory.isRoot()||directory.isSymLink()||directory.isJunction()||
       !file_manager_source_writable(settings_,working_directory_,target)||
       !file_manager_source_writable(settings_,working_directory_,directory.absolutePath()))return false;
    for(const auto& page:sources_){
        const auto root=QFileInfo(page.source.resolved_path).canonicalFilePath();
        if(!root.isEmpty()&&path_belongs_to(root,target))return false;
    }
    return true;
}

void FileManagerTab::delete_paths(const QStringList& paths){
    if(purpose_!=Purpose::Browse||paths.isEmpty())return;
    QStringList directories;
    for(const auto& path:paths){
        const QFileInfo item(path);
        if(!item.isDir())continue;
        if(!removable_directory(item)){
            QMessageBox::warning(this,tr("Odstranění selhalo"),tr("This folder is read-only, linked or contains a source or working folder.\n%1").arg(QDir::toNativeSeparators(path)));
            return;
        }
        directories.append(path);
    }
    QString error;
    {
        ui::OperationActivity activity(window(),this);
        ui::OperationActivity::Scope busy(&activity,tr("Checking selected items…"));
        error=ui::run_background_task([paths] {
            for(const auto& path:paths)if(const auto locked=removal_lock(QFileInfo(path));!locked.isEmpty())
                return QObject::tr("Adresář „%1“ je chráněný. Ochranu vypněte ve Vlastnostech adresáře před mazáním nebo přesouváním jeho obsahu.").arg(QDir::toNativeSeparators(locked));
            return QString{};
        });
    }
    if(!error.isEmpty()){QMessageBox::warning(this,tr("Odstranění selhalo"),error);return;}
    QMessageBox question(QMessageBox::Warning,tr("Smazat vybrané položky"),
        tr("Opravdu chcete přesunout %1 vybraných položek do koše?").arg(paths.size()),
        QMessageBox::Yes|QMessageBox::No,this);
    question.setDefaultButton(QMessageBox::No);
    question.setTextFormat(Qt::PlainText);
    if(paths.size()==1)question.setInformativeText(QDir::toNativeSeparators(paths.front()));
    if(question.exec()!=QMessageBox::Yes)return;
    for(const auto& directory:directories)if(!removable_directory(QFileInfo(directory)))return;
    QList<QPointer<FileManagerTab>> browsers;
    if(!directories.isEmpty())for(auto* widget:QApplication::allWidgets()){
        auto* browser=dynamic_cast<FileManagerTab*>(widget);
        if(!browser)continue;
        browsers.append(browser);
#ifdef Q_OS_WIN
        // Windows cannot recycle a folder while a tree watches a descendant.
        // A collapsed branch or an inactive tab may still hold those handles.
        for(const auto& page:browser->sources_){
            for(const auto& path:directories)if(path_belongs_to(path,page.source.resolved_path)){
                page.model->setOption(QFileSystemModel::DontWatchForChanges,true);
                break;
            }
        }
#endif
    }
    {
        ui::OperationActivity activity(window(),this);
        ui::OperationActivity::Scope busy(&activity,tr("Moving selected items to the Recycle Bin…"));
        error=ui::run_background_task([paths] {
            for(const auto& path:paths) {
                if(const auto locked=removal_lock(QFileInfo(path));!locked.isEmpty())
                    return QObject::tr("Adresář „%1“ je chráněný. Ochranu vypněte ve Vlastnostech adresáře před mazáním nebo přesouváním jeho obsahu.").arg(QDir::toNativeSeparators(locked));
                QFile item(path);
                if(!item.moveToTrash())return QObject::tr("Položku nelze přesunout do koše: %1").arg(QDir::toNativeSeparators(path))
                    +QLatin1Char('\n')+item.errorString();
            }
            return QString{};
        });
    }
    for(const auto& browser:browsers)if(browser){
        bool reset=false;
#ifdef Q_OS_WIN
        // Re-enabling notifications alone leaves the old, populated nodes
        // unwatched. Rebind the existing tree and proxy to a fresh model.
        for(int i=0;i<browser->sources_.size();++i)
            if(browser->sources_[i].model->testOption(QFileSystemModel::DontWatchForChanges)){
                browser->install_directory_model(i);
                reset=true;
            }
#endif
        QString parent;
        for(const auto& path:directories){
            if(QFileInfo::exists(path))continue;
            if(path_belongs_to(browser->current_directory_,path))parent=QFileInfo(path).absolutePath();
            for(int i=browser->history_.size()-1;i>=0;--i)
                if(path_belongs_to(browser->history_[i].path,path)){
                    browser->history_.removeAt(i);
                    if(i<=browser->history_index_)--browser->history_index_;
                }
        }
        if(!parent.isEmpty())browser->navigate(parent);
        else{
            if(reset)browser->sync_navigation_tree();
            browser->back_->setEnabled(browser->history_index_>0);
            browser->forward_->setEnabled(browser->history_index_+1<browser->history_.size());
        }
    }
    if(!error.isEmpty())QMessageBox::critical(this,tr("Odstranění selhalo"),error);
    refresh_directory();
}

void FileManagerTab::set_working_directory(const QString& path){
    const auto previous_working=working_directory_;
    working_directory_=clean_path(path);
    if(!sources_.isEmpty()){
        if(previous_working!=working_directory_)navigation_->initialized.remove(0);
        sources_[0].source.path=working_directory_;sources_[0].source.resolved_path=working_directory_;
        sources_[0].model->setRootPath(working_directory_);
    }
    home_->setToolTip(tr("Domů")+QLatin1Char('\n')+QDir::toNativeSeparators(working_directory_));
    // Setting the working root is not navigation. In particular, keep a table's
    // source, loaded HTML, scroll position and reading marker intact.
    if(tree_source_id_=="working"&&tree_root_==previous_working){
        if(path_belongs_to(current_directory_,working_directory_))tree_root_=working_directory_;
        else {tree_root_.clear();tree_source_id_.clear();}
    }
    if(QFileInfo(current_directory_).isDir()){
        sync_navigation_tree();
        QDir parent(current_directory_);up_->setEnabled(current_directory_!=tree_root_&&parent.cdUp()&&path_belongs_to(parent.absolutePath(),tree_root_));
        update_actions();remember_navigation();
        return;
    }
    history_.clear();history_index_=-1;navigate_home();
}

void FileManagerTab::reload_settings(const ApplicationSettings& settings){
    const auto last=navigation_location();
    if(purpose_==Purpose::Browse&&column_settings_path(settings)!=column_settings_path(settings_))
        navigation_=std::make_unique<NavigationState>(column_settings_path(settings));
    settings_=settings;sync_overview_theme();rebuild_sources();history_.clear();history_index_=-1;
    restore_navigation_state(last);
    remember_navigation();
}

} // namespace zima::app
