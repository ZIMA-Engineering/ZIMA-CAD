#pragma once

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QStandardPaths>

namespace zima::app {
inline QString pdm_preview_home(){
    const auto external=qEnvironmentVariable("ZIMA_PDM_LAB_HOME");
    if(!external.isEmpty())return external;
    const auto test=qEnvironmentVariable("ZIMA_VERIFY_PDM_LAB");
    if(!test.isEmpty())return QFileInfo(test).absoluteDir().filePath("preview-test");
    const auto base=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return base.isEmpty()?QString{}:QDir(base).filePath("PDM-preview");
}

// All File Manager tabs in the process use one local helper. It listens only
// on loopback and reports its ephemeral port and session key over a private pipe.
class PdmPreview final : public QProcess {
public:
    static QString executable(){
        auto file=QCoreApplication::applicationDirPath()+"/zima-pdm-preview";
#ifdef Q_OS_WIN
        file+=".exe";
#endif
        return file;
    }
    static PdmPreview* instance(){
        static auto* helper=new PdmPreview;
        return helper;
    }
    int port=0;
    QByteArray secret;
    bool ensureRunning(){
        if(state()!=NotRunning)return true;
        const auto home=pdm_preview_home();
        if(!QDir::isAbsolutePath(home)||!QDir().mkpath(home)||!lock.tryLock())return false;
        start(executable(),{"-desktop-preview","-home",home});
        return true;
    }
private:
    QLockFile lock{QDir(pdm_preview_home()).filePath(".preview.lock")};
    PdmPreview():QProcess(QCoreApplication::instance()){
        lock.setStaleLockTime(0);
        connect(this,&QProcess::readyReadStandardOutput,this,[this]{
            if(!canReadLine())return;
            const auto response=readLine().trimmed().split(' ');
            if(response.size()!=2||response[1].size()!=64)return;
            port=response[0].toUShort();
            secret=response[1];
        });
        connect(this,&QProcess::finished,this,[this]{
            port=0;secret.clear();lock.unlock();
        });
        connect(this,&QProcess::errorOccurred,this,[this](ProcessError error){
            if(error==FailedToStart)lock.unlock();
        });
        connect(QCoreApplication::instance(),&QCoreApplication::aboutToQuit,this,[this]{
            if(state()!=NotRunning){closeWriteChannel();waitForFinished(3000);}
        });
    }
};
}
