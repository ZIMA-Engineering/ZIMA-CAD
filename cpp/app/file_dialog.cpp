#include <QRegularExpression>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <QSettings>
#endif
#include "file_dialog.hpp"
#include "resource_icon.hpp"
#include "native_file_icon.hpp"
#include "directory_metadata.hpp"
#include <QApplication>
#include <QHash>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QIcon>
#include <QImageReader>
#include <QPixmapCache>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QListView>
#include <QSize>
#include <QSortFilterProxyModel>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QTreeView>

#include <algorithm>
#include <utility>

namespace zima::app {
QString mapped_drive_name(const QString& path,const QString& localDevice) {
    // DOS-device links expose the current mapping even for non-persistent
    // drives. Read the local link only, without contacting the file server.
    QString unc=localDevice;
    unc.replace('\\','/');
    if(!unc.startsWith("//")) {
        bool recognized=false;
        for(const auto* prefix:{"/Device/LanmanRedirector/","/Device/Mup/","/Device/WebDavRedirector/","/?" "?/UNC/"}) {
            if(!unc.startsWith(QLatin1String(prefix),Qt::CaseInsensitive))continue;
            unc.remove(0,QLatin1String(prefix).size());
            recognized=true;
            break;
        }
        if(!recognized)return {};
    }
    auto parts=unc.split('/',Qt::SkipEmptyParts);
    while(!parts.isEmpty()&&parts.front().startsWith(';'))parts.removeFirst();
    if(parts.size()<2)return {};
    return path.left(2).toUpper()+"  "+parts.back()+" ("+parts.front()+")";
}

QString drive_display_name(const QString& path,const QString& systemLabel) {
    const auto native=QDir::toNativeSeparators(path);
#ifdef Q_OS_WIN
    if(native.size()==3&&native[0].isLetter()&&native.endsWith(":\\")) {
        const auto drive=native.left(2).toUpper();
        wchar_t target[4096]{};
        if(QueryDosDeviceW(drive.toStdWString().c_str(),target,4096)) {
            const auto link=QString::fromWCharArray(target);
            if(const auto name=mapped_drive_name(drive,link);!name.isEmpty())return name;
            if(link.startsWith("\\Device\\HarddiskVolume",Qt::CaseInsensitive)) {
                wchar_t label[261]{};
                if(GetDriveTypeW(native.toStdWString().c_str())==DRIVE_FIXED&&
                   GetVolumeInformationW(native.toStdWString().c_str(),label,261,nullptr,nullptr,nullptr,nullptr,0)&&label[0])
                    return drive+"  "+QString::fromWCharArray(label);
            }
        }
        const QSettings mappings("HKEY_CURRENT_USER\\Network",QSettings::NativeFormat);
        const auto remote=mappings.value(drive.left(1)+"/RemotePath").toString();
        if(const auto name=mapped_drive_name(drive,remote);!name.isEmpty())return name;
        if(!systemLabel.trimmed().isEmpty()&&!systemLabel.contains(drive,Qt::CaseInsensitive))
            return drive+"  "+systemLabel;
    }
#endif
    return systemLabel.trimmed().isEmpty()?native:systemLabel;
}

QImage project_image_preview(const QString& path, QSize bounds) {
    const QFileInfo file(path);
    if(path.isEmpty() || !file.isFile())return {};
    auto suffix=file.suffix().toLower();
    if(suffix=="jpg")suffix="jpeg";
    if(suffix!="jpeg" && suffix!="png" && suffix!="gif")return {};
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    if(reader.format()!=suffix.toLatin1())return {};
    if(reader.transformation().testFlag(QImageIOHandler::TransformationRotate90))bounds.transpose();
    const auto size=reader.size();
    if(!size.isValid())return {};
    if(size.width()>bounds.width() || size.height()>bounds.height())
        reader.setScaledSize(size.scaled(bounds,Qt::KeepAspectRatio));
    return reader.read();
}

namespace {

class FileProxyModel final : public QSortFilterProxyModel {
public:
    using QSortFilterProxyModel::QSortFilterProxyModel;

    void set_name_header(QString value) { name_header_ = std::move(value); }
    bool project_images = false;

    QVariant data(const QModelIndex& index, int role) const override {
        // QFileSystemModel calls its icon provider from its gatherer thread.
        // Palette-aware SVG rendering and the shared icon cache belong to GUI
        // painting instead; never install them as a worker icon provider.
        if ((role == Qt::DisplayRole || role == Qt::ToolTipRole) && index.column() == 0) {
            if (const auto* files = qobject_cast<const QFileSystemModel*>(sourceModel())) {
                const auto source=mapToSource(index);
                // Computer rows are volumes. fileName() is empty at a drive
                // root. Keep the system label and never probe its 0000-index.
                if(source.isValid()&&!source.parent().isValid()){
                    const auto path=files->filePath(source);
                    if(role==Qt::ToolTipRole)return QDir::toNativeSeparators(path);
                    if(!labels_.contains(path))labels_.insert(path,drive_display_name(path));
                    const auto& label=labels_.value(path);
                    if(label!=QDir::toNativeSeparators(path))return label;
                    const auto system=source.data(Qt::DisplayRole).toString();
                    return system.trimmed().isEmpty()?label:system;
                }
                const auto info=files->fileInfo(source);
                if(info.isDir()){
                    const QString path=info.absoluteFilePath();
                    if(role==Qt::ToolTipRole)return path;
                    auto found=labels_.constFind(path);
                    if(found==labels_.cend())found=labels_.insert(path,localized_directory_label(path,qApp->property("zimaLanguage").toString()));
                    return *found;
                }
            }
        }
        if (role == Qt::DecorationRole && index.column() == 0) {
            if (const auto* files = qobject_cast<const QFileSystemModel*>(sourceModel())) {
                const auto info = files->fileInfo(mapToSource(index));
                if (!info.isDir()) {
                    if(const auto icon=native_file_icon(info);!icon.isNull())return icon;
                }
            }
        }
        return QSortFilterProxyModel::data(index, role);
    }

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role) const override {
        if (section == 0 && orientation == Qt::Horizontal &&
            role == Qt::DisplayRole && !name_header_.isEmpty()) {
            return name_header_;
        }
        return QSortFilterProxyModel::headerData(section, orientation, role);
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex& parent) const override {
        const auto* files = qobject_cast<const QFileSystemModel*>(sourceModel());
        if (files != nullptr) {
            const QFileInfo info = files->fileInfo(files->index(row, 0, parent));
            if (!project_images && info.isDir() && info.fileName().compare(
                    QStringLiteral("0000-index"), Qt::CaseInsensitive) == 0) return false;
        }
        return QSortFilterProxyModel::filterAcceptsRow(row, parent);
    }

    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override {
        const auto* files = qobject_cast<const QFileSystemModel*>(sourceModel());
        if (files != nullptr) {
            const bool left_dir = files->fileInfo(left).isDir();
            const bool right_dir = files->fileInfo(right).isDir();
            if (left_dir != right_dir) {
                return sortOrder() == Qt::AscendingOrder ? left_dir : right_dir;
            }
        }
        return QSortFilterProxyModel::lessThan(left, right);
    }

private:
    QString name_header_;
    mutable QHash<QString,QString> labels_;
};

class Utf8FileNameDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    struct Place {QString name;QIcon icon;};
    QMap<QUrl,Place> places;
    QFileDialog* owner{};
    bool project_images = false;

    static QString repaired(QString text) {
        // Qt's non-native places model may decode UTF-8 XDG directory names
        // through Latin-1 before handing them to the view.  Repair only the
        // characteristic mojibake form; ordinary names remain untouched.
        if (!text.contains(QChar(0x00c3)) && !text.contains(QChar(0x00c5)))
            return text;
        const QByteArray latin1 = text.toLatin1();
        if (latin1.contains('?')) return text;
        const QString decoded = QString::fromUtf8(latin1);
        return decoded.contains(QChar::ReplacementCharacter)
            ? text : decoded;
    }

    QString displayText(const QVariant& value,
                        const QLocale& locale) const override {
        return repaired(QStyledItemDelegate::displayText(value, locale));
    }

    void initStyleOption(QStyleOptionViewItem* option,
                         const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        if(project_images && index.column()==0) {
            const QFileInfo file(index.data(QFileSystemModel::FilePathRole).toString());
            if(file.isFile()) {
                const auto key=QStringLiteral("project-image:%1:%2:%3")
                    .arg(file.absoluteFilePath()).arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
                QPixmap pixmap;
                if(!QPixmapCache::find(key,&pixmap)) {
                    pixmap=QPixmap::fromImage(project_image_preview(file.absoluteFilePath(),{240,180}));
                    if(!pixmap.isNull())QPixmapCache::insert(key,pixmap);
                }
                if(!pixmap.isNull()) {
                    option->features|=QStyleOptionViewItem::HasDecoration;
                    option->icon=QIcon(pixmap);
                    option->decorationSize={120,90};
                }
            }
        }
        // QFileDialog's places sidebar uses a private model whose paint path
        // does not reliably call displayText().  Repair the final text in the
        // style option as well, immediately before it is painted.
        option->text = repaired(option->text);
        // Qt refreshes its own sidebar names and icons asynchronously.
        // Match the current URL at paint time, even after reordering.
        if(owner) {
            const auto place=places.constFind(owner->sidebarUrls().value(index.row()));
            if(place==places.cend())return;
            if(!place->name.isEmpty())option->text=place->name;
            if(!place->icon.isNull()) {
                option->features|=QStyleOptionViewItem::HasDecoration;
                option->icon=place->icon;
                option->decorationSize=QSize(20,20);
            }
        }
    }
};

// Keep the initial file, folder and name filters chosen by the command.
// The working directory belongs to the owning ZC instance, not the process.
int exec_with_places(QFileDialog& dialog) {
    QString working;
    for(auto* w=dialog.parentWidget();w;w=w->parentWidget()) {
        working=w->property("instanceWorkingDirectory").toString();
        if(!working.isEmpty())break;
    }
    const auto original=dialog.sidebarUrls();
    QList<QUrl> urls{QUrl("file:")};
    QMap<QUrl,Utf8FileNameDelegate::Place> labels;
    const auto add=[&](const QString& path,const QString& name,const QIcon& icon) {
        if(path.isEmpty())return;
        const QFileInfo dir(path);
        if(!dir.isDir())return;
        const auto url=QUrl::fromLocalFile(dir.absoluteFilePath());
        for(const auto& item:urls)
            if(item.isLocalFile()&&!item.path().isEmpty()&&QFileInfo(item.toLocalFile())==dir)return;
        urls.append(url);
        labels.insert(url,{name,icon});
    };
    add(QDir::homePath(),QDir::home().dirName(),resource_icon("web-home"));
    add(working,QObject::tr("Pracovní adresář"),resource_icon("working-directory"));
    add(qApp->property("zimaCadRoot").toString(),QStringLiteral("ZIMA-CAD"),application_icon());
    add(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation),QObject::tr("Downloads"),resource_icon("storage-download"));
    add(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation),QObject::tr("Desktop"),dialog.style()->standardIcon(QStyle::SP_DesktopIcon));
    add(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),QObject::tr("Documents"),resource_icon("web-folder"));
#ifdef Q_OS_WIN
    // Include mapped drives in this dialog only. Compare the drive paths
    // lexically so enumeration never requests network volume metadata.
    for(const auto& drive:QDir::drives()){
        const auto path=drive.filePath();
        const auto url=QUrl::fromLocalFile(path);
        if(std::any_of(urls.cbegin(),urls.cend(),[&](const auto& place){
            return place.toLocalFile().compare(path,Qt::CaseInsensitive)==0;
        }))continue;
        urls.append(url);
        labels.insert(url,{drive_display_name(path),{}});
    }
#endif
    for(const auto& url:original)if(!urls.contains(url))urls.append(url);
    dialog.setSidebarUrls(urls);
    if(auto* sidebar=dialog.findChild<QListView*>("sidebar")) {
        auto* delegate=new Utf8FileNameDelegate(sidebar);
        sidebar->setItemDelegate(delegate);
        delegate->owner=&dialog;
        delegate->places=labels;
        int width=130;
        for(const auto& place:labels)
            width=std::max(width,sidebar->fontMetrics().horizontalAdvance(place.name)+44);
        sidebar->setMinimumWidth(std::min(width,210));
    }
    const auto result=dialog.exec();
    // Qt saves sidebar URLs on destruction. Never accumulate previous
    // working directories or lose the user's own pinned folders.
    auto pins=dialog.sidebarUrls();
    for(const auto& url:labels.keys())if(!original.contains(url))pins.removeAll(url);
    dialog.setSidebarUrls(pins);
    return result;
}

void localize_file_views(QFileDialog& dialog,
                         const QMap<QString, QString>& translations) {
    for (auto* view : dialog.findChildren<QListView*>()) {
        view->setIconSize(QSize(20, 20));
        if(view->objectName()!="sidebar")view->setItemDelegate(new Utf8FileNameDelegate(view));
    }
    for (auto* view : dialog.findChildren<QTreeView*>()) {
        view->setIconSize(QSize(20, 20));
        view->setItemDelegate(new Utf8FileNameDelegate(view));
        view->sortByColumn(0, Qt::AscendingOrder);
    }
}

QString choose_file(QWidget* parent, const QString& caption,
                    const QString& initial_path, const QString& name_filter,
                    QFileDialog::AcceptMode mode, const QString& suffix,
                    const QMap<QString, QString>& translations, bool project_images=false) {
    QFileDialog dialog(parent);
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    dialog.setWindowTitle(caption);
    const QStringList filters = name_filter.split(
        QStringLiteral(";;"), Qt::SkipEmptyParts);
    if (!filters.isEmpty()) dialog.setNameFilters(filters);
    dialog.setOption(QFileDialog::HideNameFilterDetails, false);
    dialog.setAcceptMode(mode);
    dialog.setFileMode(mode == QFileDialog::AcceptOpen
                           ? QFileDialog::ExistingFile : QFileDialog::AnyFile);
    dialog.setViewMode(QFileDialog::Detail);
    if (!suffix.isEmpty()) dialog.setDefaultSuffix(suffix);
    const QFileInfo initial(initial_path);
    if (initial.isDir()) {
        dialog.setDirectory(initial.absoluteFilePath());
    } else {
        dialog.setDirectory(initial.absolutePath());
        dialog.selectFile(initial.fileName());
    }
    if (mode == QFileDialog::AcceptSave && filters.size() > 1) {
        QObject::connect(&dialog, &QFileDialog::filterSelected, &dialog,
            [&dialog](const QString& filter) {
                const auto match=QRegularExpression(QStringLiteral("\\*\\.([A-Za-z0-9]+)")).match(filter);
                if(!match.hasMatch()) return;
                const auto extension=match.captured(1);
                const auto files=dialog.selectedFiles();
                dialog.setDefaultSuffix(extension);
                if(!files.isEmpty()) {
                    const QFileInfo file(files.front());
                    if(!file.fileName().isEmpty())
                        dialog.selectFile(file.completeBaseName()+QStringLiteral(".")+extension);
                }
            });
    }
    if (auto* label = dialog.findChild<QLabel*>("lookInLabel"))
        label->setText(translations.value("file.dialog.look_in", label->text()));
    if (auto* label = dialog.findChild<QLabel*>("fileNameLabel"))
        label->setText(translations.value("file.dialog.file_name", label->text()));
    if (auto* label = dialog.findChild<QLabel*>("fileTypeLabel"))
        label->setText(translations.value("file.dialog.file_type", label->text()));
    if (auto* buttons = dialog.findChild<QDialogButtonBox*>()) {
        if (auto* accept = buttons->button(mode == QFileDialog::AcceptOpen
                ? QDialogButtonBox::Open : QDialogButtonBox::Save)) {
            accept->setText(translations.value(
                mode == QFileDialog::AcceptOpen ? "button.open" : "button.save",
                accept->text()));
        }
        if (auto* cancel = buttons->button(QDialogButtonBox::Cancel))
            cancel->setText(translations.value("button.cancel", cancel->text()));
    }
    if (auto* files = dialog.findChild<QFileSystemModel*>()) {
        files->setNameFilterDisables(false);
    }
    auto* proxy = new FileProxyModel(&dialog);
    proxy->project_images=project_images;
    proxy->set_name_header(
        translations.value("file.dialog.name", QStringLiteral("Name")));
    proxy->setDynamicSortFilter(true);
    dialog.setProxyModel(proxy);
    localize_file_views(dialog, translations);
    if(project_images) {
        dialog.setViewMode(QFileDialog::List);
        if(auto* grid=dialog.findChild<QListView*>("listView")) {
            auto* delegate=new Utf8FileNameDelegate(grid);
            delegate->project_images=true;
            grid->setItemDelegate(delegate);
            grid->setViewMode(QListView::IconMode);
            grid->setMovement(QListView::Static);
            grid->setResizeMode(QListView::Adjust);
            grid->setFlow(QListView::LeftToRight);
            grid->setWrapping(true);
            grid->setUniformItemSizes(true);
            grid->setIconSize({120,90});
            grid->setGridSize({152,102+grid->fontMetrics().height()});
            grid->setTextElideMode(Qt::ElideMiddle);
        }
    }
    proxy->sort(0, Qt::AscendingOrder);
    if (exec_with_places(dialog) != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return {};
    return dialog.selectedFiles().front();
}

}  // namespace

QString open_project_image(QWidget* parent, const QString& initial_path,
                           const QMap<QString, QString>& translations) {
    return choose_file(parent,QObject::tr("Vybrat obrázek"),initial_path,
                       QObject::tr("Images")+QStringLiteral(" (*.jpg *.jpeg *.png *.gif)"),
                       QFileDialog::AcceptOpen,{},translations,true);
}

QString open_file(QWidget* parent, const QString& caption,
                  const QString& initial_path, const QString& name_filter,
                  const QMap<QString, QString>& translations) {
    return choose_file(parent, caption, initial_path, name_filter,
                       QFileDialog::AcceptOpen, {}, translations);
}

QString save_file(QWidget* parent, const QString& caption,
                  const QString& initial_path, const QString& name_filter,
                  const QString& default_suffix,
                  const QMap<QString, QString>& translations) {
    return choose_file(parent, caption, initial_path, name_filter,
                       QFileDialog::AcceptSave, default_suffix, translations);
}

QString choose_directory(QWidget* parent, const QString& caption,
                         const QString& initial_path,
                         const QMap<QString, QString>& translations) {
    QFileDialog dialog(parent);
    dialog.setOption(QFileDialog::DontUseNativeDialog, true);
    dialog.setWindowTitle(caption);
    if (!initial_path.trimmed().isEmpty()) dialog.setDirectory(initial_path);
    dialog.setOption(QFileDialog::ShowDirsOnly, true);
    dialog.setAcceptMode(QFileDialog::AcceptOpen);
    dialog.setFileMode(QFileDialog::Directory);
    dialog.setViewMode(QFileDialog::Detail);
    if (auto* label = dialog.findChild<QLabel*>("lookInLabel"))
        label->setText(translations.value("file.dialog.look_in", label->text()));
    if (auto* label = dialog.findChild<QLabel*>("fileNameLabel"))
        label->setText(translations.value("file.dialog.directory", label->text()));
    if (auto* label = dialog.findChild<QLabel*>("fileTypeLabel"))
        label->setText(translations.value("file.dialog.file_type", label->text()));
    if (auto* buttons = dialog.findChild<QDialogButtonBox*>()) {
        if (auto* accept = buttons->button(QDialogButtonBox::Open))
            dialog.setLabelText(QFileDialog::Accept,
                translations.value("button.select", accept->text()));
        if (auto* cancel = buttons->button(QDialogButtonBox::Cancel))
            cancel->setText(translations.value("button.cancel", cancel->text()));
    }
    auto* proxy = new FileProxyModel(&dialog);
    proxy->set_name_header(
        translations.value("file.dialog.name", QStringLiteral("Name")));
    proxy->setDynamicSortFilter(true);
    dialog.setProxyModel(proxy);
    localize_file_views(dialog, translations);
    proxy->sort(0, Qt::AscendingOrder);
    if (exec_with_places(dialog) != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return {};
    return dialog.selectedFiles().front();
}

}  // namespace zima::app
