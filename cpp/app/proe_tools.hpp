#pragma once

#include "external_cad_files.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <optional>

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
// A relative launcher is a single script in the selected directory. Never
// search parent folders, the process's working directory or PATH for it.
inline QString script_name(const QString& path) {
    auto name=QDir::fromNativeSeparators(path);
    if(name.startsWith("./"))name.remove(0,2);
    if(name.isEmpty()||name.startsWith('.')||name.contains('/')||name.contains('\\')||
       name.contains(':')||name.contains('"')||name.contains('\r')||name.contains('\n'))return {};
#ifdef Q_OS_WIN
    if(!name.endsWith(".bat",Qt::CaseInsensitive)&&!name.endsWith(".cmd",Qt::CaseInsensitive))return {};
#else
    if(!name.endsWith(".sh"))return {};
#endif
    return name;
}
inline QString script_example() {
#ifdef Q_OS_WIN
    return QDir::toNativeSeparators("./run_proe.bat");
#else
    return "./run_proe.sh";
#endif
}
inline QString directory_for(const QFileInfo& item) {
    return item.isDir()?item.absoluteFilePath():item.absolutePath();
}
inline QByteArray script_hash(const QString& path) {
    const QFileInfo file(path);
    if(!file.isFile()||file.isSymLink()||file.size()>1024*1024)return {};
    QFile input(path);
    if(!input.open(QIODevice::ReadOnly))return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&input)?hash.result():QByteArray{};
}
inline bool launch(const Options& cfg,const QFileInfo& item,const QByteArray& approved={}) {
    if(!cfg.enabled||(!item.isDir()&&(!item.isFile()||!document(item))))return false;
    const auto dir=directory_for(item);
    const auto args=item.isDir()?QStringList{}:QStringList{item.absoluteFilePath()};
    const auto name=script_name(cfg.launcher);
    if(name.isEmpty()){
        const auto exe=executable(cfg.launcher,{"proe","parametric"});
        return !exe.isEmpty()&&QProcess::startDetached(exe,args,dir);
    }
    const auto script=QDir(dir).absoluteFilePath(name);
    if(approved.isEmpty()||approved!=script_hash(script))return false;
#ifdef Q_OS_WIN
    // Keep both paths out of the command text. Expand each exactly once,
    // quoted, without AutoRun, CALL or delayed expansion.
    wchar_t system[MAX_PATH]{};
    const auto length=GetSystemDirectoryW(system,MAX_PATH);
    if(!length||length>=MAX_PATH||dir.startsWith("//"))return false;
    QProcess process;
    process.setProgram(QDir(QString::fromWCharArray(system)).filePath("cmd.exe"));
    process.setWorkingDirectory(dir);
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("ZIMA_PROE_SCRIPT",QDir::toNativeSeparators(script));
    env.insert("ZIMA_PROE_DOCUMENT",args.isEmpty()?QString{}:QDir::toNativeSeparators(args.first()));
    process.setProcessEnvironment(env);
    process.setNativeArguments(args.isEmpty()
        ?QStringLiteral("/d /v:off /s /c \"\"%ZIMA_PROE_SCRIPT%\"\"")
        :QStringLiteral("/d /v:off /s /c \"\"%ZIMA_PROE_SCRIPT%\" \"%ZIMA_PROE_DOCUMENT%\"\""));
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args){
        args->flags|=CREATE_NO_WINDOW;
    });
    return process.startDetached();
#else
    return QProcess::startDetached("/bin/bash",QStringList{script}+args,dir);
#endif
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

struct PdfTarget {
    QString path;
    qint64 size;
    QDateTime modified;
    bool operator==(const PdfTarget&) const = default;
};
inline std::optional<PdfTarget> replaceablePdf(const QString& path) {
    const QFileInfo file(path);
    if(!file.isFile()||file.isSymLink()||file.isJunction()||!file.isWritable())return {};
    return PdfTarget{file.absoluteFilePath(),file.size(),file.lastModified()};
}
struct PsInput {
    QString path;
    qint64 size;
    QDateTime modified;
    std::optional<PdfTarget> replace{};
};
inline bool postscript(const QFileInfo& file) {
    if(!file.isFile()||file.isSymLink())return false;
    QFile source(file.absoluteFilePath());
    return source.open(QIODevice::ReadOnly)&&source.read(1024).contains("%!PS");
}
inline QList<PsInput> postscriptFiles(const QString& directory) {
    QList<PsInput> inputs;
    const auto files=QDir(directory).entryInfoList({"*.ps","*.eps","*.plt"},
        QDir::Files|QDir::NoSymLinks|QDir::Readable,QDir::Name|QDir::IgnoreCase);
    for(const auto& file:files)if(postscript(file))
        inputs.append({file.absoluteFilePath(),file.size(),file.lastModified()});
    return inputs;
}
inline QString pdfPath(const QFileInfo& ps,const QString& directory={}) {
    return (directory.isEmpty()?ps.absoluteDir():QDir(directory)).filePath(ps.completeBaseName()+".pdf");
}
// Use fixed names in a private working directory. PostScript input is read
// from stdin so special filename characters never become interpreter options.
inline QString convert(const QString& program,const QFileInfo& ps,const QString& directory={},
                       const std::optional<PdfTarget>& replace={}) {
    const auto output=pdfPath(ps,directory);
    const auto changed=[&]{return QObject::tr("The destination PDF changed. Check the file and try again: %1").arg(output);};
    if(replace) {
        if(replaceablePdf(output)!=replace)return changed();
    }else if(QFileInfo::exists(output)||QFileInfo(output).isSymLink())
        return QObject::tr("The PDF already exists: %1").arg(output);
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
    if(replace) {
        // Only the exact file reviewed by the user may be replaced. A failed
        // conversion or write must leave the previous drawing intact.
        QSaveFile destination(output);
        destination.setDirectWriteFallback(false);
        if(!destination.open(QIODevice::WriteOnly))return destination.errorString();
        char buffer[65536];
        for(;;) {
            const auto count=result.read(buffer,sizeof buffer);
            if(count<0)return result.errorString();
            if(!count)break;
            if(destination.write(buffer,count)!=count)return destination.errorString();
        }
        if(replaceablePdf(output)!=replace)return changed();
        if(!destination.commit())return destination.errorString();
        return {};
    }
    result.close();
    if(!result.copy(output))return result.errorString();
    return {};
}
} // namespace zima::app::proe
