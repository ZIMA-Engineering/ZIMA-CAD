// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "aitools.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageAuthenticationCode>
#include <QScopedValueRollback>
#include <QUuid>
#include <QPointer>

namespace CadAi::Live {
inline QByteArray token(){
    const auto value=qgetenv("ZIMA_CAD_MCP_LIVE_TOKEN");
    return value.size()>=32&&value.size()<=256?value:QByteArray{};
}
inline QString endpoint(const QByteArray& key){
    return "zima-cad-"+QString::fromLatin1(QCryptographicHash::hash(key,QCryptographicHash::Sha256).toHex().left(32));
}
inline QByteArray proof(const QByteArray& data,const QByteArray& key){
    return QMessageAuthenticationCode::hash(data,key,QCryptographicHash::Sha256).toHex();
}
inline QByteArray encode(const QJsonObject& value){
    return QJsonDocument(value).toJson(QJsonDocument::Compact)+'\n';
}
inline CommandSession::Reply failure(const QString& code){
    return {QJsonObject{{"code",code},{"ok",false}},false};
}

inline bool history_tool(const QString& name){
    return name=="cad_checkpoint"||name=="cad_checkpoint_list"||name=="cad_checkpoint_delete"||
        name=="cad_restore"||name=="cad_delta";
}
inline bool model_tool(const QString& name){
    return history_tool(name)||name=="cad_topology"||name=="cad_validate"||name=="cad_snapshot"||name=="cad_components"||
        name=="cad_dependencies"||name=="cad_parametric_test"||name=="cad_diagnose"||
        name=="cad_dry_run"||name=="cad_batch"||name=="cad_script"||name=="cad_catalog";
}
inline bool job_tool(const QString& name){
    return name=="cad_job_start"||name=="cad_job_status"||name=="cad_job_cancel";
}

// A disconnected transport must never retry an edit.
class Client {
    QLocalSocket socket_;
    QByteArray line(int timeout){
        while(!socket_.canReadLine()){
            if(socket_.bytesAvailable()>6*1024*1024||!socket_.waitForReadyRead(timeout))return {};
        }
        return socket_.readLine(6*1024*1024);
    }
public:
    bool connectToConsole(bool write,const QString& path){
        const auto key=token();
        if(key.isEmpty())return false;
        socket_.connectToServer(endpoint(key));
        if(!socket_.waitForConnected(3000))return false;
        auto greeting=QJsonDocument::fromJson(line(3000)).object();
        auto nonce=greeting["nonce"].toString().toLatin1();
        if(nonce.size()!=36||greeting["proof"].toString().toLatin1()!=proof("server:"+nonce,key))return false;
        socket_.write(encode({{"proof",QString::fromLatin1(proof("client:"+nonce,key))},{"write",write},{"directory",path}}));
        return QJsonDocument::fromJson(line(3000)).object()["connected"].toBool();
    }
    CommandSession::Reply call(const QString& name,const QJsonObject& args){
        if(socket_.state()!=QLocalSocket::ConnectedState)return failure("live_disconnected");
        if(socket_.write(encode({{"tool",name},{"arguments",args}}))<0)return failure("live_disconnected");
        const auto value=QJsonDocument::fromJson(line(120000)).object();
        if(!value["data"].isObject()){
            socket_.abort();
            return failure("live_result_unknown");
        }
        return {value["data"].toObject(),value["success"].toBool()};
    }
};

class Server final:public QLocalServer {
public:
    using Complete=std::function<void(CommandSession::Reply)>;
    using Execute=std::function<void(const QString&,const QJsonObject&,bool,const QString&,bool,Complete)>;
    Server(QObject* parent,Execute execute,std::function<void()> closed):QLocalServer(parent){
        const auto key=token();
        if(key.isEmpty())return;
        setSocketOptions(QLocalServer::UserAccessOption);
        setMaxPendingConnections(1);
        connect(this,&QLocalServer::newConnection,this,[this,key,execute,closed]{
            auto* client=nextPendingConnection();
            if(!client)return;
            connect(client,&QLocalSocket::disconnected,client,&QObject::deleteLater);
            if(peer_&&peer_->state()!=QLocalSocket::UnconnectedState){client->abort();return;}
            peer_=client;
            connect(client,&QLocalSocket::disconnected,this,[this,client,closed]{
                if(peer_==client){peer_.clear();busy_=false;closed();}
            });
            client->setReadBufferSize(65537);
            const auto nonce=QUuid::createUuid().toString(QUuid::WithoutBraces).toLatin1();
            client->write(encode({{"nonce",QString::fromLatin1(nonce)},{"proof",QString::fromLatin1(proof("server:"+nonce,key))}}));
            connect(client,&QLocalSocket::readyRead,client,[this,client,key,nonce,execute,ready=false,
                    writable=false,directory=QString{}]() mutable {
                while(client->canReadLine()){
                    auto line=client->readLine();
                    auto msg=QJsonDocument::fromJson(line).object();
                    if(line.size()>65536||msg.isEmpty()||client->bytesToWrite()>1024*1024){client->abort();return;}
                    if(!ready){
                        if(msg["proof"].toString().toLatin1()!=proof("client:"+nonce,key)){client->abort();return;}
                        writable=msg["write"].toBool();
                        directory=msg["directory"].toString();
                        ready=true;client->write(encode({{"connected",true}}));continue;
                    }
                    const auto name=msg["tool"].toString();
                    if(busy_||!(name=="cad_command"||name=="cad_context"||name=="cad_help"||model_tool(name)||job_tool(name))||!msg["arguments"].isObject()){
                        client->write(encode({{"data",failure("live_busy").data},{"success",false}}));
                        continue;
                    }
                    busy_=true;
                    const bool first=!client->property("started").toBool();
                    auto complete=[server=QPointer<Server>(this),socket=QPointer<QLocalSocket>(client)](CommandSession::Reply result){
                        if(!server||!socket||server->peer_!=socket)return;
                        server->busy_=false;
                        if(result.success)socket->setProperty("started",true);
                        socket->write(encode({{"data",result.data},{"success",result.success}}));
                    };
                    try{execute(name,msg["arguments"].toObject(),writable,directory,first,complete);}
                    catch(...){complete(failure("live_execution_failed"));}
                }
                if(client->bytesAvailable()>65536)client->abort();
            });
        });
        if(!listen(endpoint(key)))qWarning("MCP live channel unavailable");
    }
private:
    QPointer<QLocalSocket> peer_;
    bool busy_=false;
};
}
