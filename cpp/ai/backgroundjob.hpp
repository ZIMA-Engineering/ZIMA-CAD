// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "aiaccess.h"
#include "liveconnection.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QFileInfo>
#include <QTimer>
#include <QProcess>
#include <QUuid>
#include <utility>

namespace CadAi {
// One fresh native MCP workspace per job. Only this object talks to its child.
// No nested event loop, worker thread access to the GUI or retry after EOF.
class BackgroundJob final : public QObject {
public:
    using Reply=CommandSession::Reply;
    using Done=std::function<void(Reply)>;
    BackgroundJob(QObject* owner,Access grant):QObject(owner),access(grant) {
        connect(&process,&QProcess::readyReadStandardOutput,this,[this]{read();});
        connect(&process,&QProcess::errorOccurred,this,[this]{fail();});
        connect(&process,&QProcess::finished,this,[this]{fail();});
        process.setStandardErrorFile(QProcess::nullDevice());
    }
    ~BackgroundJob() override { stop(); }
    const Access access;
    QString root,directory,saved;
    bool prepare(const QJsonObject& snapshot,const QString& config,
                 const std::function<void(const QString&,const QString&)>& copy) {
        auto executable=QCoreApplication::applicationDirPath()+"/zima-cad-cli";
#ifdef Q_OS_WIN
        executable+=".exe";
#endif
        const auto check=workingDirectoryCheck(snapshot);
        if(!check||access==Access::ReadOnly||!QFileInfo(executable).isExecutable()||!QFileInfo(config).isFile())return false;
        root=snapshot["currentDirectory"].toString();
        directory=QDir(root).filePath("AI-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
        const auto document=publicContext(snapshot)["activeDocument"].toObject();
        const auto type=document["type"].toString();
        const auto target=QDir(directory).filePath(type=="assembly"?"Result.asmz":type=="drawing"?"Result.drwz":"Result.prtz");
        const auto checked=[&]{return check(std::filesystem::path(target.toStdU16String()));};
        if(!checked()||!QDir(root).mkdir(QFileInfo(directory).fileName())||!checked())return false;
        QStringList arguments{"--config",config,"--working-directory",directory,"--mcp","--mcp-write"};
        try {
            if(!document.isEmpty()) {
                if((type!="part"&&type!="assembly"&&type!="drawing")||!copy||document["id"].toString().isEmpty())
                    throw std::invalid_argument("unsupported_background_source");
                copy(document["id"].toString(),target);
                arguments<<"--mcp-document"<<target;
            }
        } catch(...) {
            QDir().rmdir(directory); // Empty directories only.
            return false;
        }
        auto env=QProcessEnvironment::systemEnvironment();
        env.remove("ZIMA_CAD_MCP_LIVE");
        env.remove("ZIMA_CAD_MCP_LIVE_TOKEN");
        process.setProcessEnvironment(env);
        process.setWorkingDirectory(directory);
        process.start(executable,arguments);
        send("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},
                           {"clientInfo",QJsonObject{{"name","zima-desktop"},{"version","1"}}}});
        return true;
    }
    void call(const QString& name,const QJsonObject& args,Done done) {
        if(failed||pending||!(name=="cad_context"||name=="cad_command"||name=="cad_help"||Live::model_tool(name))) {
            done(error(failed?"background_process_failed":"background_busy"));return;
        }
        pending=std::move(done);
        tool=name;command=args["command"].toString();
        request=QJsonObject{{"name",name},{"arguments",args}};
        if(ready)send("tools/call",request);
    }
    // Release the native file reservation before offering the result.
    void retire(std::function<void()> finished) {
        stop();
        if(process.state()==QProcess::NotRunning){finished();deleteLater();return;}
        connect(&process,&QProcess::finished,this,[this,finished=std::move(finished)]{
            finished();deleteLater();
        });
        QTimer::singleShot(5000,this,[this]{if(process.state()!=QProcess::NotRunning)process.kill();});
    }
    void stop() {
        process.disconnect(this);
        failed=true;
        if(process.state()!=QProcess::NotRunning) {
            process.closeWriteChannel();
            if(pending)process.kill();
        }
        if(pending)std::exchange(pending,{})(error("background_stopped"));
    }
private:
    QProcess process;
    bool ready=false,failed=false;
    int serial=0;
    QString tool,command;
    QJsonObject request;
    Done pending;
    static Reply error(const QString& code){return {{{"ok",false},{"code",code}},false};}
    void fail() {
        failed=true;
        if(pending)std::exchange(pending,{})(error("background_process_failed"));
    }
    void send(const QString& method,const QJsonObject& params,bool notify=false) {
        QJsonObject frame{{"jsonrpc","2.0"},{"method",method},{"params",params}};
        if(!notify)frame["id"]=++serial;
        if(process.write(QJsonDocument(frame).toJson(QJsonDocument::Compact)+'\n')<0)fail();
    }
    void read() {
        if(failed)return;
        if(process.bytesAvailable()>6*1024*1024){fail();return;}
        while(process.canReadLine()) {
            const auto response=QJsonDocument::fromJson(process.readLine()).object();
            const auto result=response["result"].toObject();
            if(response["id"].toInt()!=serial||result.isEmpty()){fail();return;}
            if(!ready) {
                if(result["serverInfo"].toObject()["name"]!="zima-cad"){fail();return;}
                ready=true;
                send("notifications/initialized",{},true);
                if(pending)send("tools/call",request);
                continue;
            }
            if(!pending){fail();return;}
            if(result["content"].toArray().isEmpty()){fail();return;}
            const auto content=result["content"].toArray().first().toObject()["text"].toString();
            auto data=QJsonDocument::fromJson(content.toUtf8()).object();
            if(data.isEmpty()){fail();return;}
            auto media=result["content"].toArray();
            media.removeFirst();
            if(!media.isEmpty())data["images"]=media;
            const bool ok=!result["isError"].toBool(true);
            if(ok&&tool=="cad_context") {
                data["background"]=true;
                data["cadAccess"]=accessKey(access);
                data["outputDirectory"]=directory;
                data["instructions"]="Independent workspace. Save explicitly with cad_command save before finishing.";
            }
            if(ok&&tool=="cad_command"&&(command=="save"||command=="save_as")) {
                QString path;
                if(command=="save_as")path=data["data"].toObject()["paths"].toArray().at(0).toString();
                else for(const auto& item:data["data"].toArray()) {
                    auto doc=item.toObject();
                    if(doc["active"].toBool()){path=doc["path"].toString();break;}
                }
                const QFileInfo file(path);
                if(file.isFile()&&file.canonicalFilePath().startsWith(QDir(directory).canonicalPath()+"/"))
                    saved=file.absoluteFilePath();
            }
            auto done=std::exchange(pending,{});
            done({data,ok});
            return;
        }
    }
};
}
