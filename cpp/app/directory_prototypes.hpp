#pragma once
#include "directory_metadata.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeDatabase>
#include <QSettings>
#include <QTemporaryDir>
#include <QUuid>
#include <QObject>
#include <stdexcept>

namespace zima::app {
// The editable default belongs to the installation, never a version or a project.
inline void prepare_company_logo(const QString& path) {
    if(path.isEmpty() || QFileInfo::exists(path))return;
    if(QDir().mkpath(QFileInfo(path).absolutePath()) &&
       QFile::copy(":/zima/branding/lockup-light.svg",path))
        QFile::setPermissions(path,QFile::permissions(path)|QFileDevice::WriteOwner);
}

inline QString prototype_company_logo(const QDir& index, const QStringList& candidates) {
    if (candidates.isEmpty() || !QFileInfo(index.filePath("company-logo.svg")).isFile() ||
        !QSettings(index.filePath("metadata.ini"), QSettings::IniFormat).value("Template/UseCompanyLogo").toBool())
        return {};
    for (const auto& path : candidates) {
        if (path.isEmpty()) continue;
        const QFileInfo file(path);
        const auto suffix = file.suffix().toLower();
        if (!file.isFile() || !file.isReadable()) continue;
        // WebEngine supports WebP even on installations without Qt's WebP image plugin.
        if (suffix == "webp" && QMimeDatabase().mimeTypeForFile(file, QMimeDatabase::MatchContent).name() == "image/webp")
            return path;
        if (QStringList{"svg","png","jpg","jpeg"}.contains(suffix) && QImageReader(path).canRead())
            return path;
    }
    return {};
}

// Copy into a private sibling first. A failed copy never exposes a partial
// directory or overwrites an existing destination; the prototype is read-only.
enum class PrototypeCopy { NewFolder, StarterLibrary };
inline void create_directory_from_prototype(const QString& parent,const QString& name,const QString& source,
                                            PrototypeCopy purpose=PrototypeCopy::NewFolder,
                                            const QStringList& company_logos={}) {
    const auto fail=[] {throw std::runtime_error(QObject::tr("The folder cannot be created from this prototype.").toStdString());};
    const QDir destination(parent);
    if(name.isEmpty()||QFileInfo(name).fileName()!=name||name=="."||name==".."||QFileInfo::exists(destination.filePath(name)))fail();
    if(source.isEmpty()) {if(!destination.mkdir(name))fail();return;}
    const QFileInfo original(source);
    if(!original.isDir()||original.isSymLink())fail();
    const auto canonical=original.canonicalFilePath();
    const auto target_parent=QFileInfo(parent).canonicalFilePath();
    if(target_parent==canonical||target_parent.startsWith(canonical+'/',Qt::CaseInsensitive))fail();
    QTemporaryDir stage(destination.filePath(".zima-prototype-XXXXXX"));if(!stage.isValid())fail();
    // Only the root overview of an opted-in template has a company logo slot.
    // Copy the original bytes with their actual extension before publishing.
    const QDir index(QDir(canonical).filePath("0000-index"));
    const auto slot=index.filePath("company-logo.svg");
    const auto logo=purpose==PrototypeCopy::NewFolder ? prototype_company_logo(index,company_logos) : QString{};
    const auto copy=[&](auto&& self,const QString& from,const QString& to)->void {
        for(const auto& item:QDir(from).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDir::Name)) {
            if(item.isSymLink())fail();
            if(item.fileName()==".gitkeep"&&item.isFile())continue;
            const auto path=QDir(to).filePath(item.fileName());
            if(item.isDir()) {if(!QDir().mkdir(path))fail();self(self,item.absoluteFilePath(),path);}
            else if(!logo.isEmpty() && item.absoluteFilePath()==slot) {
                if(!QFile::copy(logo,QDir(to).filePath("company-logo."+QFileInfo(logo).suffix().toLower())))fail();
            }
            else if(!item.isFile()||!QFile::copy(item.absoluteFilePath(),path))fail();
        }
        // Installing the library must preserve the localized prototype names.
        if(purpose==PrototypeCopy::StarterLibrary)return;
        const auto metadata=QDir(to).filePath("0000-index/metadata.ini");
        const bool root=to==stage.path();
        const bool has_metadata=QFileInfo::exists(metadata);
        if(root||has_metadata) {
            if(!has_metadata&&!QDir(to).mkpath("0000-index"))fail();
            QSettings data(metadata,QSettings::IniFormat);data.setAtomicSyncRequired(true);
            if(root) {
                // Portable archives may omit the template's empty directories.
                if(data.value("Template/CreateThumbnails").toBool()&&!QDir(to).mkpath("0000-index/thumbnails"))fail();
                // The prototype describes a project type. The user names this
                // particular project once, regardless of the current UI language.
                if(!has_metadata) {
                    data.setValue("Directory/Version",3);
                    data.setValue("Directory/Kind","directory");
                }
                for(const auto& key:data.allKeys())
                    if(key=="Directory/Label"||key.startsWith("Directory/Label\\")||
                       key.startsWith("Directory/Label/"))data.setValue(key,name);
                for(const auto& language:directory_label_languages)
                    data.setValue("Directory/Label/"+language,name);
            }
            data.setValue("Directory/Id",QUuid::createUuid().toString(QUuid::WithoutBraces));data.sync();
            if(data.status()!=QSettings::NoError)fail();
        }
    };
    copy(copy,canonical,stage.path());
    if(QFileInfo::exists(destination.filePath(name))||!QDir().rename(stage.path(),destination.filePath(name)))fail();
    stage.setAutoRemove(false);
}

inline void prepare_directory_prototypes(const QString& installation,const QString& factoryConfig,
                                         const QString& directory,const QString& relative="file-manager/directory-prototypes") {
    if(installation.isEmpty())return;
    const auto target=QDir(installation).filePath("config/"+relative);
    if(directory!=target || QFileInfo::exists(target))return;
    const auto starter=QFileInfo(factoryConfig).dir().filePath(relative);
    const QFileInfo destination(target);
    if(!QFileInfo(starter).isDir() || !QDir().mkpath(destination.absolutePath()))return;
    try {
        create_directory_from_prototype(destination.absolutePath(),destination.fileName(),starter,
                                        PrototypeCopy::StarterLibrary);
    } catch(const std::runtime_error&) {
        // A concurrent first launch may have published the library already.
        if(!QFileInfo(target).isDir())qWarning("Cannot install folder templates");
    }
}
}
