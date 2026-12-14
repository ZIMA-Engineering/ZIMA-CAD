#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

namespace zima::app::dxf {

// Never resolve an executable in the drawing's directory or the working directory.
inline QString dwgConverter() {
    QStringList candidates;
    const auto configured=qEnvironmentVariable("ZIMA_DWG2DXF");
    if(!configured.isEmpty())candidates<<configured;
    else {
#ifdef Q_OS_WIN
        candidates<<QCoreApplication::applicationDirPath()+"/tools/libredwg/dwg2dxf.exe";
#else
        candidates<<QCoreApplication::applicationDirPath()+"/tools/libredwg/dwg2dxf"
                  <<"/usr/local/bin/dwg2dxf"<<"/usr/bin/dwg2dxf";
#endif
    }
    for(const auto& path:candidates){
        const QFileInfo program(path);
        if(program.isAbsolute()&&program.isFile()&&program.isExecutable())return program.canonicalFilePath();
    }
    return {};
}

inline QByteArray convertDwg(const QString& program,const QString& path) {
    constexpr qint64 limit=256LL*1024*1024;
    const QFileInfo source(path);
    if(program.isEmpty()||!source.isFile()||source.size()<=0||source.size()>limit)return {};
    // Short ASCII names also work with narrow-character builds of LibreDWG.
    QTemporaryDir directory;
    if(!directory.isValid()||!QFile::copy(path,directory.filePath("input.dwg")))return {};
    QProcess process;
    process.setWorkingDirectory(directory.path());
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program,{"-o","result.dxf","input.dwg"});
    if(!process.waitForStarted(10000))return {};
    QFile output(directory.filePath("result.dxf"));
    QElapsedTimer timer;
    timer.start();
    while(!process.waitForFinished(250)){
        if(process.state()==QProcess::NotRunning)break;
        if(timer.elapsed()>120000||QFileInfo(output).size()>limit){
            process.kill();
            process.waitForFinished();
            return {};
        }
    }
    if(process.exitStatus()!=QProcess::NormalExit||process.exitCode()!=0||
       !output.open(QIODevice::ReadOnly)||output.size()>limit)return {};
    const auto bytes=output.readAll();
    return output.error()==QFile::NoError?bytes:QByteArray{};
}
}
