#include <zima/interchange/solidworks.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

namespace zima::interchange {
namespace {
constexpr auto incomplete="OpenSWX could not convert the complete model. Check the component files and rebuild the source in SolidWorks.";
constexpr auto missing="OpenSWX is unavailable. Set ZIMA_OPENSWX to the absolute path of swx2step.";
constexpr auto failed="OpenSWX could not read this SolidWorks file.";

// Keep the original directory available to OpenSWX for assembly references.
// Never search the model directory or the working directory for a program.
QString converter() {
    auto path=qEnvironmentVariable("ZIMA_OPENSWX");
    if(path.isEmpty() && QCoreApplication::instance()) {
        path=QDir(QCoreApplication::applicationDirPath()).filePath("swx2step");
#ifdef Q_OS_WIN
        path+=".exe";
#endif
    }
    const QFileInfo program(path);
    if(!program.isAbsolute() || !program.isFile() || !program.isExecutable())
        throw std::runtime_error(missing);
    return program.canonicalFilePath();
}

std::filesystem::path convert(const std::filesystem::path& source,const QTemporaryDir& staging,
                              std::stop_token stop) {
    kernel::check_step_cancelled(stop);
    const QFileInfo input(QString::fromStdU16String(source.u16string()));
    if(!staging.isValid() || !input.isFile() || input.size()<=0 || input.size()>512LL*1024*1024)
        throw std::runtime_error(failed);
    const QString output=staging.filePath("transfer.step");
    QProcess process;
    process.setWorkingDirectory(staging.path());
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    auto argument=input.absoluteFilePath();
    if(input.suffix().compare("sldprt",Qt::CaseInsensitive)==0) {
        // The helper uses narrow argv. Standalone Parts can have Unicode
        // paths even on Windows, where that would lose characters.
        argument=QStringLiteral("source.SLDPRT");
        if(!QFile::copy(input.absoluteFilePath(),staging.filePath(argument)))throw std::runtime_error(failed);
    }
    process.start(converter(),{argument,"transfer.step"});
    if(!process.waitForStarted(10000))throw std::runtime_error(missing);
    QElapsedTimer timer;
    timer.start();
    constexpr qint64 limit=512LL*1024*1024;
    while(!process.waitForFinished(100) && process.state()!=QProcess::NotRunning) {
        if(stop.stop_requested() || timer.elapsed()>120000 || QFileInfo(output).size()>limit ||
           process.bytesAvailable()>1024*1024) {
            process.kill();
            process.waitForFinished();
            kernel::check_step_cancelled(stop);
            throw std::runtime_error(failed);
        }
    }
    kernel::check_step_cancelled(stop);
    // swx2step can write a valid, partial STEP and can also return success
    // with an outdated body. Accept only the normal one-line summary.
    const auto report=process.readAllStandardOutput().trimmed();
    if(process.exitCode()==3 || report.contains("Missing:") || report.contains("Note:"))
        throw std::runtime_error(incomplete);
    QFile file(output);
    if(process.exitStatus()!=QProcess::NormalExit || process.exitCode()!=0 ||
       !report.startsWith("Parts: ") || report.contains('\n') ||
       QFileInfo(file).isSymLink() || !QFileInfo(file).isFile() || file.size()>limit ||
       !file.open(QIODevice::ReadOnly) || !file.read(64).trimmed().startsWith("ISO-10303-21;"))
        throw std::runtime_error(failed);
    return std::filesystem::path(output.toStdU16String());
}
}

StepImportedPart import_solidworks_part(document::PartDocument doc,
        const std::vector<kernel::BodyResult>& previous,const std::filesystem::path& source,
        std::optional<double> mesh,std::stop_token stop,HistoryRecovery* recovery) {
    QTemporaryDir staging;
    auto transfer=convert(source,staging,stop);
    return import_step_part(std::move(doc),previous,transfer,mesh,false,stop,source,recovery);
}

StepAssemblyImport import_solidworks_assembly(const std::filesystem::path& source,
        const std::filesystem::path& directory,const std::map<std::string,std::string>& precision,
        std::optional<double> mesh,std::stop_token stop) {
    QTemporaryDir staging;
    auto transfer=convert(source,staging,stop);
    auto result=import_step_assembly(transfer,directory,precision,mesh,false,stop,source);
    if(!result.skipped_parts.empty())throw std::runtime_error(incomplete);
    return result;
}
}
