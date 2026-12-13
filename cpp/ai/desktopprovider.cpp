// SPDX-License-Identifier: GPL-3.0-or-later
#include "aiprovider.h"
#include "aipreferences.h"
#include "aitools.h"
#include "codexprovider.h"
#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUuid>

namespace {
QString compact(const QJsonObject& value) {
    return QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));
}
QJsonArray toolsFor(bool claude) {
    QJsonArray result;
    for(const auto& item:CadAi::toolDefinitions()) {
        auto tool=item.toObject();
        tool.remove("type");
        const auto schema=tool.take("inputSchema");
        tool[claude?"input_schema":"parameters"]=schema;
        if(claude)result.append(tool);
        else result.append(QJsonObject{{"type","function"},{"function",tool}});
    }
    return result;
}

// Keep one stable signal source for all existing console windows. HTTP
// providers only request tools. The host still checks each command, approval,
// target revision and permitted path at the point of execution.
class DesktopProvider final:public AiProvider {
    CodexProvider codex_;
    QNetworkAccessManager& network_;
    QPointer<QNetworkReply> reply_;
    QTimer timeout_;
    QString provider_,model_,scope_,call_,messageId_;
    QUrl url_;
    QByteArray token_,buffer_;
    QJsonArray messages_;
    int calls_=0,turns_=0;
    bool running_=false;
    bool codex() const {return provider_=="codex";}
    bool claude() const {return provider_=="claude";}
    void clear() {
        messages_={};scope_.clear();call_.clear();buffer_.clear();turns_=calls_=0;
    }
    void endRequest() {
        timeout_.stop();
        if(auto* old=reply_.data()) {
            reply_.clear();
            old->disconnect(this);old->abort();old->deleteLater();
        }
        running_=false;clear();
    }
    void fail(const QString& reason) {
        endRequest();emit failed(reason);emit changed();
    }
    void invalid() {fail(tr("The AI server returned an invalid response."));}
    void read() {
        if(!reply_)return;
        buffer_+=reply_->readAll();
        if(buffer_.size()>4*1024*1024)invalid();
    }
    void post() {
        QJsonObject body{{"model",model_},{"messages",messages_},{"tools",toolsFor(claude())}};
        if(claude()) {
            body["system"]=CadAi::instructions()+"\n"+CadAi::hostInstructions();
            body["max_tokens"]=4096;
        }
        const auto payload=QJsonDocument(body).toJson(QJsonDocument::Compact);
        if(payload.size()>4*1024*1024){fail(tr("The AI request is too large."));return;}
        QNetworkRequest request(url_);
        request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
        request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
        request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
        if(claude()) {
            request.setRawHeader("anthropic-version","2023-06-01");
            request.setRawHeader("x-api-key",token_);
        } else if(!token_.isEmpty())request.setRawHeader("Authorization","Bearer "+token_);
        buffer_.clear();
        reply_=network_.post(request,payload);
        reply_->setReadBufferSize(256*1024);
        connect(reply_,&QNetworkReply::readyRead,this,&DesktopProvider::read);
        connect(reply_,&QNetworkReply::finished,this,&DesktopProvider::received);
        timeout_.start(180000);
    }
    void received() {
        timeout_.stop();read();if(!reply_)return;
        auto* response=reply_.data();reply_.clear();response->deleteLater();
        const auto status=response->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if(status!=200||response->error()!=QNetworkReply::NoError) {
            fail(tr("AI request failed (HTTP %1). Check the server, model and API key.").arg(status));return;
        }
        const auto data=QJsonDocument::fromJson(buffer_).object();buffer_.clear();
        QString text,id,name;
        QJsonObject arguments,assistant;
        if(claude()) {
            const auto blocks=data["content"].toArray();
            if(data["role"]!="assistant"||blocks.isEmpty()){invalid();return;}
            for(const auto& item:blocks) {
                const auto block=item.toObject();
                if(block["type"]=="text")text+=block["text"].toString();
                if(block["type"]=="tool_use") {
                    if(!id.isEmpty()||!block["input"].isObject()||block["id"].toString().isEmpty()){invalid();return;}
                    id=block["id"].toString();name=block["name"].toString();arguments=block["input"].toObject();
                }
            }
            if(data["stop_reason"]!=(id.isEmpty()?"end_turn":"tool_use")){invalid();return;}
            assistant={{"role","assistant"},{"content",blocks}};
        } else {
            const auto choices=data["choices"].toArray();
            if(choices.size()!=1){invalid();return;}
            const auto choice=choices.at(0).toObject();
            assistant=choice["message"].toObject();
            if(assistant["role"]!="assistant"){invalid();return;}
            text=assistant["content"].toString();
            auto calls=assistant["tool_calls"].toArray();
            if(calls.size()>1){fail(tr("The AI must request one CAD command at a time."));return;}
            if(!calls.isEmpty()) {
                auto tool=calls.at(0).toObject();
                const auto fn=tool["function"].toObject();
                id=tool["id"].toString();name=fn["name"].toString();
                if(id.isEmpty()&&provider_=="ollama") {
                    id=QUuid::createUuid().toString(QUuid::WithoutBraces);tool["id"]=id;assistant["tool_calls"]=QJsonArray{tool};
                }
                const auto args=QJsonDocument::fromJson(fn["arguments"].toString().toUtf8());
                if(id.isEmpty()||tool["type"]!="function"||!args.isObject()||
                    (choice["finish_reason"]!="tool_calls"&&choice["finish_reason"]!="stop")){invalid();return;}
                arguments=args.object();
            }else if(choice["finish_reason"]!="stop"){invalid();return;}
        }
        if(!id.isEmpty()) {
            if(++calls_>64||id.size()>512||(name!="cad_help"&&name!="cad_context"&&name!="cad_command")){invalid();return;}
            messages_.append(assistant);call_=id;
            emit toolRequested(id,name,arguments);return;
        }
        if(text.trimmed().isEmpty()){invalid();return;}
        messages_.append(assistant);running_=false;
        emit messageUpdated(messageId_,text,true);
        emit answer(text);emit changed();
    }
public:
    DesktopProvider(QNetworkAccessManager& network,QObject* parent):AiProvider(parent),network_(network) {
        timeout_.setSingleShot(true);
        connect(&timeout_,&QTimer::timeout,this,[this]{fail(tr("AI request timed out."));});
        connect(&codex_,&AiProvider::loginUrl,this,[](const QUrl& url){QDesktopServices::openUrl(url);});
        connect(&codex_,&AiProvider::changed,this,[this]{if(codex())emit changed();});
        connect(&codex_,&AiProvider::failed,this,[this](const QString& e){if(codex())emit failed(e);});
        connect(&codex_,&AiProvider::cancelled,this,[this]{if(codex())emit cancelled();});
        connect(&codex_,&AiProvider::messageUpdated,this,[this](auto id,auto text,bool done){if(codex())emit messageUpdated(id,text,done);});
        connect(&codex_,&AiProvider::answer,this,[this](const QString& text){if(codex())emit answer(text);});
        connect(&codex_,&AiProvider::toolRequested,this,[this](auto id,auto name,auto args){if(codex())emit toolRequested(id,name,args);});
        configure(CadAi::preferences(),{});
    }
    void configure(const CadAi::Preferences& value,const QByteArray& key) override {
        const auto url=CadAi::chatEndpoint(value);
        const bool same=provider_==value.provider&&url_==url;
        if(same&&model_==value.model&&key.isEmpty())return;
        if(busy())cancel();
        newConversation();
        if(!same)token_.clear();
        if(!key.isEmpty())token_=key.contains('\r')||key.contains('\n')?QByteArray{}:key;
        provider_=value.provider;model_=value.model;url_=url;
        emit changed();
    }
    QString displayName() const override {
        if(codex())return codex_.displayName();
        const auto name=CadAi::providerName(provider_);
        return model_.isEmpty()?name:name+" / "+model_;
    }
    bool ready() const override {
        return codex()?codex_.ready():!url_.isEmpty()&&!model_.isEmpty()&&
            (!(claude()||provider_=="gemini")||!token_.isEmpty());
    }
    bool connected() const override {return codex()?codex_.connected():ready();}
    bool busy() const override {return codex()?codex_.busy():running_;}
    QString status() const override {
        if(codex())return codex_.status();
        if(running_)return tr("Waiting for the AI response…");
        return ready()?url_.host():tr("Complete the connection details in Settings > AI.");
    }
    QJsonArray models() const override {return codex()?codex_.models():QJsonArray{};}
    void connectAccount(const QString& path) override {if(codex())codex_.connectAccount(path);else emit changed();}
    void login() override {if(codex())codex_.login();}
    void logout() override {
        if(codex()){codex_.logout();return;}
        cancel();token_.clear();clear();emit changed();
    }
    void newConversation() override {
        if(codex())codex_.newConversation();
        else if(!running_)clear();
    }
    void cancel() override {
        if(codex()){codex_.cancel();return;}
        if(!running_)return;
        endRequest();emit cancelled();emit changed();
    }
    void ask(const QString& text,const QJsonObject& context,const QString& model) override {
        if(codex()){codex_.ask(text,context,model);return;}
        if(!ready()||busy()||model!=model_){emit failed(tr("Complete the connection details in Settings > AI."));return;}
        const auto prompt=compact({{"request",text},{"context",context}});
        if(prompt.size()>100000){emit failed(tr("The AI request is too large."));return;}
        const auto cad=context["cad"].toObject();
        const auto scope=compact({{"directory",context["currentDirectory"]},{"active",cad["active_document"]},
            {"displayed",cad["displayed_document"]},{"occurrence",cad["active_occurrence"]},{"access",context["cadAccess"]}});
        if(scope_!=scope||turns_>=20)clear();
        if(messages_.isEmpty()&&!claude())messages_.append(QJsonObject{{"role","system"},{"content",CadAi::instructions()+"\n"+CadAi::hostInstructions()}});
        scope_=scope;++turns_;calls_=0;running_=true;
        messageId_=QUuid::createUuid().toString();
        messages_.append(QJsonObject{{"role","user"},{"content",prompt}});
        emit changed();post();
    }
    void toolResult(const QString& id,const QJsonObject& result,bool success) override {
        if(codex()){codex_.toolResult(id,result,success);return;}
        if(!running_||call_.isEmpty()||id!=call_)return;
        call_.clear();
        if(claude()) {
            QJsonObject block{{"type","tool_result"},{"tool_use_id",id},{"content",compact(result)},{"is_error",!success}};
            messages_.append(QJsonObject{{"role","user"},{"content",QJsonArray{block}}});
        }else messages_.append(QJsonObject{{"role","tool"},{"tool_call_id",id},{"content",compact(result)}});
        post();
    }
};
}
AiProvider* CadAi::makeDesktopProvider(QNetworkAccessManager& network,QObject* parent) {
    return new DesktopProvider(network,parent);
}
AiProvider* cadAiProvider() {
    static auto* provider=CadAi::makeDesktopProvider(*new QNetworkAccessManager(qApp),qApp);
    return provider;
}
