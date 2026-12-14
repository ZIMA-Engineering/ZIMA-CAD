#pragma once

#include "external_cad_files.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace zima::app::proe {
struct Options {
    bool enabled{};
    QString launcher, ghostscript;
};
inline Options options(const QString& path) {
    if(path.isEmpty())return {};
    QSettings settings(path,QSettings::IniFormat);
    return {settings.value("ProE/Enabled",false).toBool(),
            settings.value("ProE/Launcher").toString(),settings.value("ProE/Ghostscript").toString()};
}

inline QString executable(const QString& configured,const QStringList& candidates) {
    if(!configured.isEmpty()){
        const QFileInfo file(configured);
        if(!file.isAbsolute()||!file.isFile()||!file.isExecutable())return {};
#ifdef Q_OS_WIN
        if(file.suffix().compare("exe",Qt::CaseInsensitive)!=0)return {};
#endif
        return file.absoluteFilePath();
    }
    for(const auto& name:candidates){
        const auto path=QStandardPaths::findExecutable(name);
        if(!path.isEmpty())return path;
    }
    return {};
}
inline QString ghostscript(const Options& cfg) {
    return executable(cfg.ghostscript,{"gswin64c","gswin32c","gs"});
}
inline bool document(const QFileInfo& file) {
    return cad_files::revision(file.fileName()).hasMatch()||
           QStringList{"prt","asm","drw","frm","neu"}.contains(file.suffix().toLower());
}
inline bool launch(const Options& cfg,const QFileInfo& item) {
    const auto exe=executable(cfg.launcher,{"proe","parametric"});
    if(!cfg.enabled||exe.isEmpty())return false;
    if(item.isDir())return QProcess::startDetached(exe,{},item.absoluteFilePath());
    return item.isFile()&&document(item)&&QProcess::startDetached(exe,{item.absoluteFilePath()},item.absolutePath());
}

struct Revision {
    QString path,keeper;
    qint64 size{},keeperSize{};
    QDateTime modified,keeperModified;
    bool operator==(const Revision&) const = default;
};
// Scan only the selected directory. Ignore links, unrelated numbered files,
// hidden files and ambiguous ties (e.g. .9 and .009 are the same revision).
inline QList<Revision> obsolete(const QString& directory) {
    const auto files=QDir(directory).entryInfoList(QDir::Files|QDir::NoSymLinks,QDir::Name);
    QHash<QString,QPair<QString,int>> current;
    struct Candidate {int index;QString base,number;};
    QList<Candidate> versions;
    for(int i=0;i<files.size();++i){
        const auto& file=files[i];
        const auto match=cad_files::revision(file.fileName());
        if(!match.hasMatch()||!file.isFile())continue;
        auto base=file.completeBaseName();
#ifdef Q_OS_WIN
        base=base.toCaseFolded();
#endif
        const auto n=cad_files::number(match.captured(3));
        versions.append(Candidate{i,base,n});
        auto& latest=current[base];
        if(cad_files::later(n,latest.first))latest={n,i};
    }
    QList<Revision> result;
    for(const auto& entry:versions){
        const auto latest=current.value(entry.base);
        if(!cad_files::later(latest.first,entry.number))continue;
        const auto& old=files.at(entry.index);
        const auto& keeper=files.at(latest.second);
        if(!old.isWritable()||!keeper.isReadable()||keeper.size()==0)continue;
        result.append(Revision{old.absoluteFilePath(),keeper.absoluteFilePath(),old.size(),
                              keeper.size(),old.lastModified(),keeper.lastModified()});
    }
    return result;
}
inline bool unchanged(const Revision& r) {
    const QFileInfo old(r.path),kept(r.keeper);
    return old.isFile()&&old.isWritable()&&!old.isSymLink()&&old.size()==r.size&&old.lastModified()==r.modified&&
           kept.isFile()&&!kept.isSymLink()&&kept.isReadable()&&kept.size()==r.keeperSize&&
           kept.lastModified()==r.keeperModified;
}

// Re-scan before the first move and re-check each pair immediately before use.
template<class CanRemove,class Trash>
QString cleanup(const QString& directory,const QList<Revision>& plan,CanRemove canRemove,Trash trash) {
    const auto changed=QObject::tr("Files changed. Check the PTC cleanup preview again.");
    if(obsolete(directory)!=plan)return changed;
    for(const auto& r:plan){
        if(!canRemove(r.path)||!unchanged(r))return changed;
        if(!trash(r.path))return QObject::tr("Položku nelze přesunout do koše: %1").arg(r.path);
    }
    return {};
}

inline QString pdfPath(const QFileInfo& ps) {
    return ps.absoluteDir().filePath(ps.completeBaseName()+".pdf");
}
// Use fixed names in a private working directory. PostScript input is read
// from stdin so special filename characters never become interpreter options.
inline QString convert(const QString& program,const QFileInfo& ps) {
    const auto output=pdfPath(ps);
    if(QFileInfo::exists(output))return QObject::tr("The PDF already exists: %1").arg(output);
    QTemporaryDir tmp;
    if(!tmp.isValid())return tmp.errorString();
    QProcess process;
    process.setWorkingDirectory(tmp.path());
    process.setStandardInputFile(ps.absoluteFilePath());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.start(program,{"-q","-dSAFER","-dBATCH","-dNOPAUSE","-sDEVICE=pdfwrite","-sOutputFile=result.pdf","-"});
    if(!process.waitForStarted())return process.errorString();
    if(!process.waitForFinished(120000)){
        process.kill();process.waitForFinished();
        return QObject::tr("PDF conversion failed.");
    }
    QFile result(tmp.filePath("result.pdf"));
    if(process.exitStatus()!=QProcess::NormalExit||process.exitCode()!=0||
       !result.open(QIODevice::ReadOnly)||result.peek(5)!="%PDF-")
        return QObject::tr("PDF conversion failed.")+" "+QString::fromLocal8Bit(process.readAllStandardError()).left(500);
    result.close();
    if(!result.copy(output))return result.errorString();
    return {};
}
} // namespace zima::app::proe
