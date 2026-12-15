#pragma once
#include "directory_metadata.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QUuid>
#include <QObject>
#include <stdexcept>

namespace zima::app {
// Copy into a private sibling first. A failed copy never exposes a partial
// directory or overwrites an existing destination; the prototype is read-only.
enum class PrototypeCopy { NewFolder, StarterLibrary };
inline void create_directory_from_prototype(const QString& parent,const QString& name,const QString& source,
                                            PrototypeCopy purpose=PrototypeCopy::NewFolder) {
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
    const auto copy=[&](auto&& self,const QString& from,const QString& to)->void {
        for(const auto& item:QDir(from).entryInfoList(QDir::AllEntries|QDir::NoDotAndDotDot|QDir::Hidden|QDir::System,QDir::Name)) {
            if(item.isSymLink())fail();
            const auto path=QDir(to).filePath(item.fileName());
            if(item.isDir()) {if(!QDir().mkdir(path))fail();self(self,item.absoluteFilePath(),path);}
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
                                         const QString& directory) {
    if(installation.isEmpty())return;
    const QString relative="file-manager/directory-prototypes";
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
