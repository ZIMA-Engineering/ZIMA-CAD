#include "ai_fixture.hpp"
#include "aiaccess.h"
#include "codexprovider.h"
#include "command_console.hpp"
#include "ai_settings_page.hpp"
#include "dictation.h"
#include <QCheckBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QLabel>
#include <QMouseEvent>
#include <QtEndian>
#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#endif
#include <zima/command_host/host.hpp>
#include <QApplication>
#include <QProcess>
#include <QUuid>
#include <QElapsedTimer>
#include <QThread>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QComboBox>
#include <QKeyEvent>
#include <QSettings>
#include <QScopeGuard>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace zima;
namespace {
void check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
void waitFor(const std::function<bool()>& predicate){QElapsedTimer timer;timer.start();while(!predicate() && timer.elapsed()<10000){QCoreApplication::processEvents();QThread::msleep(5);}check(predicate(),"AI protocol fixture timed out");}
QJsonObject request(const char* command,QJsonObject args={}){return {{"command",command},{"arguments",args},{"reason","Test requested operation"}};}
// Route even the fixed vendor endpoints through an isolated loopback fixture.
class LocalNetwork final:public QNetworkAccessManager {
public:
    QTcpServer server;
    QNetworkRequest sent;
    int count=0;
    QNetworkReply* createRequest(Operation op,const QNetworkRequest& req,QIODevice* data) override {
        sent=req;++count;
        auto fixture=req;
        fixture.setUrl(QUrl(QString("http://127.0.0.1:%1/test").arg(server.serverPort())));
        return QNetworkAccessManager::createRequest(op,fixture,data);
    }
    QJsonObject receive(const QByteArray& response,int status=200) {
        waitFor([&]{return server.hasPendingConnections();});
        auto* socket=server.nextPendingConnection();
        QByteArray payload;
        waitFor([&]{
            payload+=socket->readAll();
            int split=payload.indexOf("\r\n\r\n");
            if(split<0)return false;
            for(auto line:payload.left(split).split('\n'))
                if(line.toLower().startsWith("content-length:"))
                    return payload.size()-split-4==line.mid(15).trimmed().toInt();
            return false;
        });
        auto body=QJsonDocument::fromJson(payload.mid(payload.indexOf("\r\n\r\n")+4)).object();
        if(status) {
            socket->write("HTTP/1.1 "+QByteArray::number(status)+" Response\r\nConnection: close\r\nContent-Type: application/json\r\n"
                "Location: http://127.0.0.1/redirect\r\nContent-Length: "+QByteArray::number(response.size())+"\r\n\r\n"+response);
            socket->disconnectFromHost();
        }
        return body;
    }
};
void verifyHttp(const QString& directory) {
    LocalNetwork net;
    check(net.server.listen(QHostAddress::LocalHost),"Loopback AI fixture failed");
    QObject lifetime;
    auto* ai=CadAi::makeDesktopProvider(net,&lifetime);
    int commands=0,answers=0,errors=0,cancels=0;
    QObject::connect(ai,&AiProvider::toolRequested,&lifetime,[&](QString id,QString name,QJsonObject arguments) {
        check(ai->busy()&&name=="cad_context"&&arguments.isEmpty(),"Unexpected server tool call");
        ++commands;ai->toolResult(id,{{"success",true}},true);
    });
    QObject::connect(ai,&AiProvider::answer,&lifetime,[&](QString text){if(text=="answer")++answers;});
    QObject::connect(ai,&AiProvider::failed,&lifetime,[&](QString){++errors;});
    QObject::connect(ai,&AiProvider::cancelled,&lifetime,[&]{++cancels;});
    CadAi::Preferences p;p.model="local-model";p.provider="compatible";
    for(auto invalid:{"http://example.org/v1","https://u:key@example.org/v1","https://example.org/v1?token=x","file:///tmp/","https://example.org/#x"}) {
        p.baseUrl=invalid;check(CadAi::chatEndpoint(p).isEmpty(),"Unsafe server URL accepted");
    }
    p.baseUrl="https://example.org/v1/";
    for(auto id:{"claude","gemini","compatible","ollama"}) {
        p.provider=id;
        const bool claude=p.provider=="claude",local=p.provider=="ollama";
        ai->configure(p,{});
        if(claude||p.provider=="gemini")check(!ai->ready(),"Previous API key carried across providers");
        ai->configure(p,local?QByteArray():QByteArray("fixture-token"));
        check(ai->ready()&&ai->displayName().contains(p.model),"Missing HTTP model");
        const auto expected=answers+1;
        ai->ask("fixture",{},p.model);
        auto body=net.receive(claude?
            R"({"role":"assistant","content":[{"type":"tool_use","id":"c","name":"cad_context","input":{}}],"stop_reason":"tool_use"})":
            R"({"choices":[{"finish_reason":"tool_calls","message":{"role":"assistant","tool_calls":[{"type":"function","id":"c","function":{"name":"cad_context","arguments":"{}"}}]}}]})");
        check(net.sent.url()==CadAi::chatEndpoint(p)&&body["model"]==p.model&&body["tools"].toArray().size()==3&&
            body["messages"].toArray().size()==(claude?1:2),"Bad AI request");
        check(claude?net.sent.rawHeader("x-api-key")=="fixture-token"&&body.contains("system"):
            net.sent.rawHeader("Authorization")== (local?QByteArray():QByteArray("Bearer fixture-token")),"Bad AI authentication");
        auto result=net.receive(claude?
            R"({"role":"assistant","content":[{"type":"text","text":"answer"}],"stop_reason":"end_turn"})":
            R"({"choices":[{"finish_reason":"stop","message":{"role":"assistant","content":"answer"}}]})");
        auto last=result["messages"].toArray().last().toObject();
        check(claude?last["content"].toArray().first().toObject()["tool_use_id"]=="c":
              last["role"]=="tool"&&last["tool_call_id"]=="c","Server lost tool response");
        waitFor([&]{return !ai->busy();});
        check(answers==expected&&commands==answers&&!errors,"AI reply lost");
    }
    p.provider="compatible";ai->configure(p,"fixture-token");
    const auto path=directory+"/server.ini";
    check(CadAi::savePreferences(p,path,nullptr)&&CadAi::preferences(path)==p,"Server preference roundtrip failed");
    QFile config(path);check(config.open(QIODevice::ReadOnly)&&!config.readAll().contains("fixture-token"),"Persisted API secret");
    const auto before=net.count;
    for(int status:{302,200}) {
        ai->ask("fixture",{},p.model);
        net.receive("{}",status);waitFor([&]{return !ai->busy();});
    }
    check(net.count==before+2&&errors==2&&commands==4,"Followed redirect or accepted malformed reply");
    p.baseUrl="https://other.example.org/v1";ai->configure(p,{});
    ai->ask("fixture",{},p.model);net.receive({},0);
    check(net.sent.rawHeader("Authorization").isEmpty(),"Sent old key to new URL");
    ai->cancel();check(!ai->busy()&&cancels==1,"AI cancellation failed");
}
void verifyExecutableRecovery(const QString& directory) {
    const auto current=QCoreApplication::applicationFilePath();
    check(findCodexExecutable(current)==current,"Existing selected executable was replaced");
    const auto custom=directory+"/custom-codex-missing.exe";
    check(findCodexExecutable(custom)==custom,"Missing custom selection was silently replaced");
#ifdef Q_OS_WIN
    const auto local=directory+"/local";
    const auto bins=local+"/OpenAI/Codex/bin/";
    check(QDir().mkpath(bins+"current"),"Executable fixture directory failed");
    const auto installed=bins+"current/codex.exe";
    QFile executable(installed);check(executable.open(QIODevice::WriteOnly),"Executable fixture failed");executable.close();
    const auto old_path=qgetenv("PATH"),old_local=qgetenv("LOCALAPPDATA");
    const auto restore=qScopeGuard([&]{qputenv("PATH",old_path);qputenv("LOCALAPPDATA",old_local);});
    qputenv("PATH",{});qputenv("LOCALAPPDATA",local.toUtf8());
    check(findCodexExecutable()==installed,"Desktop executable discovery failed without PATH");
    const auto stale=bins+"retired/codex.exe";
    check(findCodexExecutable(stale)==installed,"Retired desktop executable did not recover");
    check(findCodexExecutable(installed)==installed,"Existing managed selection was replaced");
    check(findCodexExecutable(bins+"retired/other.exe")==bins+"retired/other.exe","Non-Codex filename was replaced");
    check(findCodexExecutable(bins+"retired/nested/codex.exe")==bins+"retired/nested/codex.exe","Unmanaged nested location was replaced");
    const auto config=directory+"/recovery-config.ini";
    check(CadAi::savePreferences({stale,"saved-model"},config,nullptr),"Recovery preferences failed");
    FakeCadAi provider;
    {
        app::AiSettingsPage page(config,nullptr,&provider);
        check(page.values().executable==installed&&page.values().model=="saved-model","Settings did not offer recovered executable or preserve model");
        check(provider.connections==0,"Executable discovery started Codex automatically");
        page.findChild<QPushButton*>("aiConnect")->click();
        check(provider.connections==1&&provider.executable==installed,"Connect did not use recovered executable");
    }
    check(CadAi::preferences(config).executable==stale,"Opening/closing Settings saved recovered preference before OK");
#endif
}
void verifyProvider(const QString& directory) {
    CodexProvider provider(nullptr,directory+"/profile");int answers=0,failures=0,tools=0,logins=0;QString thread;
    QObject::connect(&provider,&AiProvider::answer,[&](const QString& text){++answers;thread=text;});
    QObject::connect(&provider,&AiProvider::failed,[&]{++failures;});
    QObject::connect(&provider,&AiProvider::loginUrl,[&](const QUrl& url){check(url.host()=="auth.openai.com","Wrong sign-in URL");++logins;});
    QObject::connect(&provider,&AiProvider::toolRequested,[&](const QString& id,const QString& name,const QJsonObject&){check(name=="cad_context","Wrong dynamic tool");++tools;provider.toolResult(id,{{"ok",true}},true);});
    check(!provider.connected() && !provider.busy(),"Provider connected automatically");
    const auto connect=[&]{provider.connectAccount(QCoreApplication::applicationFilePath());waitFor([&]{return provider.ready()&&!provider.models().isEmpty();});};
    connect();
    QJsonObject context{{"currentDirectory",directory},{"cad",QJsonObject{{"active_document","part"},{"displayed_document","part"}}}};
    const auto ask=[&](const char* text){provider.ask(text,context,"fixture");};
    ask("Read context");waitFor([&]{return answers==1;});const auto first=thread;
    ask("Same tab");waitFor([&]{return answers==2;});check(thread==first,"Same document lost conversation");
    context["cad"]=QJsonObject{{"active_document","assembly"},{"displayed_document","assembly"}};
    ask("Different tab, same folder");waitFor([&]{return answers==3;});check(thread!=first,"New tab reused another document's conversation");const auto second=thread;
    context["cad"]=QJsonObject{{"active_document","part"},{"displayed_document","assembly"},{"active_occurrence","assembly/part-2"}};
    ask("Active occurrence");waitFor([&]{return answers==4;});check(thread!=second && tools==4,"Occurrence context failed");
    QStringList partial;int completed_messages=0;
    QObject::connect(&provider,&AiProvider::messageUpdated,[&](const QString&,const QString& text,bool completed){
        if(completed)++completed_messages;else partial.append(text);
    });
    auto* response_timeout=provider.findChild<QTimer*>("codexResponseTimeout");
    check(response_timeout,"Provider idle timeout missing");
    ask("STREAM_REPLY");response_timeout->start(150);
    waitFor([&]{return answers==5||failures>0;});
    check(failures==0&&partial==QStringList{"0","01","012","0123"}&&completed_messages==1&&thread=="0123 complete",
        "Streaming response did not renew idle timeout, ignored turn isolation or lost authoritative final text");
    ask("NATIVE_TOOL");waitFor([&]{return failures==1;});check(!provider.connected(),"Unsupported tool did not close provider");
    connect();ask("INVALID_JSON");waitFor([&]{return failures==2;});
    connect();ask("WAIT_FOREVER");provider.cancel();check(!provider.busy()&&!provider.connected(),"Stop left a running request");
    connect();ask("WAIT_FOREVER");response_timeout->start(50);waitFor([&]{return failures==3;});
    check(!provider.busy()&&!provider.connected(),"Silent provider timeout did not end the request");
    connect();provider.logout();waitFor([&]{return !provider.busy()&&!provider.ready();});provider.login();waitFor([&]{return logins==1&&provider.ready();});
    provider.cancel();
}
int runSpeechFixture(const QStringList& arguments) {
#ifdef Q_OS_WIN
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    QFile stream;
    if (!stream.open(stdin,QIODevice::ReadOnly)) return 1;
    const auto audio=stream.readAll();
    if (!audio.startsWith("RIFF") || audio.mid(8,8)!="WAVEfmt " || audio.mid(36,4)!="data" ||
        qFromLittleEndian<quint32>(audio.constData()+40)!=audio.size()-44 ||
        !arguments.contains("cs") || arguments.last()!="-") return 2;
    std::cout << "Zkontroluj hranu\n";
    return 0;
}
void verifyDictation(app::CommandConsole& console, QPlainTextEdit& input, const QString& directory) {
    auto* voice=console.findChild<CadAi::Dictation*>();
    check(voice,"Dictation missing");
    QAudioFormat stereo;
    stereo.setSampleRate(48000);
    stereo.setChannelCount(2);
    stereo.setSampleFormat(QAudioFormat::Float);
    QByteArray samples(stereo.bytesForDuration(500000),0);
    check(CadAi::Dictation::wave(stereo,samples).isEmpty(),"Silence produced a transcript request");
    const float pair[]{0.75f,-0.25f};
    std::memcpy(samples.data(),pair,sizeof(pair));
    const auto wav=CadAi::Dictation::wave(stereo,samples);
    check(wav.size()==48044 && qFromLittleEndian<quint16>(wav.constData()+22)==1 &&
        qFromLittleEndian<quint32>(wav.constData()+24)==48000 &&
        qFromLittleEndian<qint16>(wav.constData()+44)==8192, "Stereo downmix or PCM16 WAV header failed");
    CadAi::Preferences speech;
    speech.speechExecutable=QCoreApplication::applicationFilePath();
    speech.speechModel=directory+"/fixture model.bin";
    QFile model(speech.speechModel);
    check(model.open(QIODevice::WriteOnly),"Cannot create speech fixture");
    model.close();
    input.setPlainText("Draft");
    voice->transcribe(speech,"cs",stereo,samples);
    check(voice->busy() && !console.findChild<QPushButton*>("commandConsoleRun")->isEnabled(),"Pending voice allowed Send");
    QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
    QApplication::sendEvent(&input,&enter);
    waitFor([&]{return !voice->busy();});
    check(input.toPlainText()=="Draft Zkontroluj hranu","Transcription lost or auto-sent the draft");
    voice->transcribe(speech,"cs",stereo,samples);
    console.findChild<QPushButton*>("consoleAiDiscard")->click();
    check(!voice->busy(),"Cancel left dictation running");
    voice->transcribe(speech,"cs",stereo,samples);
    console.hide();console.show();QCoreApplication::processEvents();
    check(!voice->busy() && input.toPlainText()=="Draft Zkontroluj hranu","Hidden console retained pending voice");
    speech.speechExecutable=directory+"/missing.exe";
    voice->start(speech,"cs");
    check(!voice->busy() && input.toPlainText()=="Draft Zkontroluj hranu","Missing speech program damaged draft");
    // Optional real local decoder test using the upstream JFK fixture.
    if (qEnvironmentVariableIsSet("ZIMA_AI_TEST_JFK")) {
        QAudioFormat mono;
        mono.setSampleRate(16000);
        mono.setChannelCount(1);
        mono.setSampleFormat(QAudioFormat::Int16);
        QFile file(qEnvironmentVariable("ZIMA_AI_TEST_JFK"));
        check(file.open(QIODevice::ReadOnly),"Missing upstream speech sample");
        const auto data=file.readAll();
        input.clear();
        voice->transcribe({},"en",mono,data.mid(data.indexOf("data")+8));
        QElapsedTimer time;
        time.start();
        while (voice->busy() && time.elapsed()<60000) {
            QApplication::processEvents();
            QThread::msleep(5);
        }
        check(input.toPlainText().contains("country",Qt::CaseInsensitive),"Real local decoder failed");
    }
    input.clear();
}
void verifyHostAndConsole(const QString& directory) {
    workspace::Workspace live;kernel::OcctKernel kernel;std::filesystem::path working=directory.toStdString();
    command_host::Interaction interaction;command_host::Options options;options.interaction=[&]{return interaction;};
    options.settings=[]{return command_host::Settings{{std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body 1"},{}};};
    command_host::Host host(live,kernel,working,options);
    int mutations=0;
    const auto execute=[&](const QString& text){auto result=host.execute_text(text.toStdString());if(host.change())++mutations;return result;};
    const auto run=[&](const QString& text){auto result=execute(text);if(!result.ok)throw std::runtime_error(result.code+": "+result.message);return result;};
    const auto restricted=[&](const QString& text,const CadAi::CommandSession::WriteCheck& checkPath) {
        return host.with_write_check(checkPath,[&]{return execute(text);});
    };
    QJsonArray protectedDirectories{directory+"/project/Catalogue"};
    const auto snapshot=[&]{
        const auto cad=QJsonDocument::fromJson(QByteArray::fromStdString(run("context").data.dump())).object();
        return QJsonObject{{"cad",cad},{"documents",QJsonDocument::fromJson(QByteArray::fromStdString(run("documents").data.dump())).array()},
            {"currentDirectory",cad["working_directory"]},{"language","en"},{"protectedDirectories",protectedDirectories}};
    };
    run("new part AI-part");const auto part=live.active_document_id();
    CadAi::CommandSession session(execute,snapshot,{},restricted);
    check(session.begin()["activeDocument"].toObject()["type"]=="part","Missing active Part metadata");
    check(CadAi::instructions().contains("INPUTS")&&CadAi::instructions().contains("MEANS"),"Engineering reasoning resource missing");
    auto page=session.call("cad_help",{{"search",""},{"offset",0}});check(page.success&&page.data["commands"].toArray().size()==12,"Catalog pagination failed");
    auto catalog=session.call("cad_help",{{"search","twisted_sheet.create"},{"offset",0}});check(catalog.success&&!catalog.data["commands"].toArray().isEmpty(),"Real command catalog is unavailable");
    QJsonObject boxArgs;for(const auto& v:catalog.data["commands"].toArray().first().toObject()["arguments"].toArray()){
        const auto arg=v.toObject();if(arg["required"].toBool())boxArgs[arg["name"].toString()]=arg["type"]=="string"?QJsonValue("10"):QJsonValue(10);
    }
    const auto box=request("twisted_sheet.create",boxArgs);const int before=mutations;
    check(session.call("cad_command",box).approval&&mutations==before,"Mutation ran before approval");
    check(session.call("cad_context",{}).data["code"]=="approval_pending","Concurrent tool bypassed review");
    check(session.decide(false).data["code"]=="denied"&&mutations==before,"Deny modified CAD");
    check(session.call("cad_command",box).approval,"Review missing");
    const auto approved=session.decide(true);
    if(!approved.success)std::cerr<<QJsonDocument(approved.data).toJson().constData()<<QJsonDocument(boxArgs).toJson().constData();
    check(approved.success&&mutations==before+1,"Approved command did not reach real CAD host");
    check(!session.decide(true).success&&mutations==before+1,"Approval executed twice");
    check(session.call("cad_context",{}).success,"Approved changes invalidated subsequent queries");
    check(session.call("cad_command",request("undo")).approval&&session.decide(true).success,"AI changes are not undoable");
    check(session.call("cad_command",request("fabricated.command")).data["code"]=="unknown_command","Unknown command accepted");
    session.call("cad_command",box);run("twisted_sheet.create 20 30 45 1 0");check(session.decide(true).data["code"]=="context_changed","Manual geometry changes did not invalidate review");
    session.begin();session.call("cad_command",box);interaction.selection={{"owner_id","other"}};
    check(session.decide(true).data["code"]=="context_changed","Selection change did not invalidate review");interaction.selection=nullptr;
    session.begin();session.call("cad_command",box);interaction.active_occurrence="root/part";
    check(session.decide(true).data["code"]=="context_changed","Occurrence change did not invalidate review");interaction.active_occurrence.clear();
    session.begin();session.call("cad_command",box);interaction.hover={{"owner_id","hover"}};
    check(session.decide(true).success,"Hover invalidated an otherwise unchanged review");
    for(const auto* type:{"assembly","drawing"}){
        run("activate "+QString::fromStdString(part));session.begin();session.call("cad_command",box);
        run(QString("new %1 AI-%1").arg(type));
        const auto count=mutations;check(session.decide(true).data["code"]=="context_changed"&&mutations==count,"Switching tabs redirected AI mutation");
        check(session.begin()["activeDocument"].toObject()["type"]==type,"New request did not follow active tab");
    }
    run("activate "+QString::fromStdString(part));
    session.begin();
    check(session.call("cad_command",request("new",{{"type","part"},{"name","AI-new-target"}})).approval,"New document must be reviewed");
    check(session.decide(true).success,"Approved new document failed");
    check(session.call("cad_command",box).data["activeDocument"].toObject()["name"]=="AI-new-target","Subsequent review named the previous target");
    session.cancel();run("activate "+QString::fromStdString(part));
    // Real CAD documents in temporary sibling folders. The native command
    // host must enforce the same boundary for explicit and implicit writes.
    namespace fs=std::filesystem;
    using Access=CadAi::Access;
    auto mode=Access::ReadOnly;
    CadAi::CommandSession secured(execute,snapshot,[&]{return mode;},restricted);
    auto call=[&](const char* command,QJsonObject args=QJsonObject{}) {
        return secured.call("cad_command",request(command,args));
    };
    const auto deny=[&](const char* name,QJsonObject args=QJsonObject{}) {
        const auto result=call(name,args);
        if(result.approval || result.success || result.data["code"]!="access_denied")
            throw std::runtime_error(std::string("Permission check failed for ")+name+": "+QJsonDocument(result.data).toJson().toStdString());
    };
    const auto permit=[&](const char* name,QJsonObject args=QJsonObject{}) {
        const auto result=call(name,args);
        if(result.approval || !result.success)
            throw std::runtime_error(std::string("Expected permitted command ")+name+": "+QJsonDocument(result.data).toJson().toStdString());
    };
    check(secured.begin()["cadAccess"]=="read-only","Missing read-only policy");
    permit("documents");
    permit("tree");
    deny("twisted_sheet.create",boxArgs);
    deny("save");
    deny("new",{{"type","part"},{"name","Unwanted"}});
    check(!secured.pending()&&!secured.decide(true).success,"Read-only action left a pending approval");
    check(secured.call("cad_help",{{"search","browser."},{"offset",0}}).data["commands"].toArray().isEmpty()
        && call("browser.bookmarks").data["code"]=="unknown_command" && call("browser.open").data["code"]=="unknown_command",
        "Browser commands exposed to AI");
    mode=Access::Review;
    secured.begin();
    check(call("save").approval,"Review did not wait");
    mode=Access::WorkingDirectory;
    check(secured.decide(true).data["code"]=="context_changed","Settings change kept old approval alive");

    const auto base=working;
    const auto project=base/"project";
    const auto outside=base/"project-other";
    fs::create_directories(project/"sub");
    fs::create_directories(outside);
    const auto library=project/"Catalogue";
    fs::create_directories(library);
    working=library;
    run("new part Standard");run("save");
    const auto standard=live.active_document_id();
    const auto standardPath=live.open_part(standard)->path;
    const auto revision=live.open_part(standard)->session.revision();
    for(auto access:{Access::WorkingDirectory,Access::Review}) {
        mode=access;
        working=library;
        check(!secured.begin().contains("protectedDirectories") &&
              !secured.call("cad_context",{}).data.contains("protectedDirectories"),"Local policy leaked to provider");
        permit("tree");
        deny("new",{{"type","part"},{"name","Unwanted"}});
        deny("save");
        deny("twisted_sheet.create",boxArgs);
        working=project;
        secured.begin();
        deny("save");
        deny("twisted_sheet.create",boxArgs);
        deny("delete_file");
        deny("rename_file",{{"name","Changed"}});
        deny("cd",{{"path",".."}});
        deny("export.step",{{"path","Catalogue/standard.step"}});
        deny("save_as",{{"path","Catalogue/copied.prtz"}});
#ifdef Q_OS_WIN
        deny("save_as",{{"path","cAtaLOGue/copied.prtz"}});
#endif
    }
    check(fs::exists(standardPath)&&live.open_part(standard)->session.revision()==revision,"Catalogue document changed");
    check(call("save_as",{{"path","sub/local.prtz"}}).approval && secured.decide(true).success &&
          fs::exists(project/"sub"/"local.prtz") && working==project,"Could not copy a catalogue entry into the project");
    check(call("save_as",{{"path","sub/invalidated.prtz"}}).approval,"Missing local approval");
    protectedDirectories.append(directory+"/project/sub");
    check(secured.decide(true).data["code"]=="context_changed" && !fs::exists(project/"sub"/"invalidated.prtz"),
          "Approval survived a change of catalogue roots");
    protectedDirectories.removeLast();
    mode=Access::WorkingDirectory;
    working=outside;
    run("new part External");
    run("save");
    const auto external=live.active_document_id();
    const auto externalPath=live.open_part(external)->path;
    const auto readExternal=[&] {
        QFile file(QString::fromStdU16String(externalPath.u16string()));
        check(file.open(QIODevice::ReadOnly),"External source missing");
        return file.readAll();
    };
    const auto original=readExternal();
    run("close");
    working=project;
    check(secured.begin()["cadAccess"]=="working-directory","Missing directory policy");
    permit("open",{{"path",QString::fromStdU16String(externalPath.u16string())}});
    permit("tree");
    mode=Access::Review;
    secured.begin();
    deny("save");
    deny("twisted_sheet.create",boxArgs);
    deny("save_as",{{"path",directory+"/project-other/denied.prtz"}});
    check(!secured.pending()&&!secured.decide(true).success,"External edit could be approved");
    mode=Access::WorkingDirectory;
    secured.begin();
    deny("save");
    deny("twisted_sheet.create",boxArgs);
    deny("rename_file",{{"name","Renamed"}});
    deny("delete_file");
    deny("close",{{"discard",true}});
    deny("cd",{{"path",".."}});
    deny("new",{{"type","part"},{"name","../Escape"}});
    deny("save_as",{{"path","../project-other/copy.prtz"}});
    deny("export.step",{{"path",directory+"/project-other/out.step"}});
    permit("save_as",{{"path","sub/copied.prtz"}});
    check(fs::exists(project/"sub"/"copied.prtz")&&working==project,"Copy changed the working directory");
    permit("new",{{"type","part"},{"name","Internal"}});
    const auto inside=live.active_document_id();
    permit("twisted_sheet.create",boxArgs);
    permit("regenerate");
    permit("save");
    permit("export.step",{{"path","sub/geometry.step"}});
    check(fs::file_size(project/"sub"/"geometry.step")>0,"Local export failed");
    const auto internalPath=live.open_part(inside)->path;
    check(fs::exists(internalPath)&&internalPath.parent_path()==working,"Automatic local save missing");
    deny("new",{{"type","part"},{"name","Internal"}});
    deny("save",{{"document",QString::fromStdString(external)}});
    deny("drawing.title.set");
    deny("export.view",{{"path","../outside.png"}});
    deny("save_as",{{"path",directory+"/project-other/prefix.prtz"}});
#ifdef Q_OS_WIN
    deny("export.pdf",{{"path","file.prtz:out.pdf"}});
    deny("export.step",{{"path","NUL.step"}});
#endif
    std::error_code linkError;
    auto temporary=internalPath;
    temporary+=".tmp";
    fs::create_hard_link(externalPath,temporary,linkError);
    if (!linkError) {
        deny("save");
        fs::remove(temporary);
        mode=Access::Review;
        secured.begin();
        check(call("save").approval,"Local save not offered for review");
        fs::create_hard_link(externalPath,temporary);
        check(secured.decide(true).data["code"]=="access_denied","Approved destination not rechecked");
        fs::remove(temporary);
        mode=Access::WorkingDirectory;
        secured.begin();
        check(original==readExternal(),"A temporary name overwrote an external link");
        std::cout<<"Linked save temporary rejected\n";
    } else std::cout<<"Hard links unavailable on test volume\n";
    const auto alias=working/"alias";
    fs::create_directory_symlink(outside,alias,linkError);
    if (!linkError) {
        deny("save_as",{{"path","alias/escape.prtz"}});
        fs::remove(alias);
        std::cout<<"Directory symlink rejected\n";
    } else std::cout<<"Symbolic links unavailable on test volume\n";

    if(qEnvironmentVariableIsSet("ZIMA_AI_TEST_JUNCTION")) {
        const auto dir=qEnvironmentVariable("ZIMA_AI_TEST_JUNCTION");
        const auto checkPath=CadAi::workingDirectoryCheck({{"currentDirectory",dir},{"cad",QJsonObject{{"working_directory",dir}}},
                                                         {"protectedDirectories",QJsonArray{}}});
        check(QFileInfo(dir+"/alias").isDir()&&checkPath&&checkPath("local.prtz")&&!checkPath("alias/outside.prtz"),
              "Junction escaped the working directory");
        std::cout<<"Directory junction rejected\n";
    }

    // A dependent save must reject its entire plan before the first write.
    run("activate "+QString::fromStdString(external));
    run("twisted_sheet.create 20 30 45 1 0");
    secured.begin();
    permit("new",{{"type","assembly"},{"name","LocalAssembly"}});
    const auto assemblyPath=live.open_assembly(live.active_document_id())->path;
    permit("component.insert",{{"source",QString::fromStdString(external)}});
    deny("save");
    mode=Access::Review;
    secured.begin();
    check(call("save").approval&&secured.decide(true).data["code"]=="access_denied","Review bypassed dependent save checks");
    mode=Access::WorkingDirectory;
    secured.begin();
    check(!fs::exists(assemblyPath)&&original==readExternal(),"Blocked assembly save wrote a file");
    deny("import.step",{{"path","test.step"},{"output_directory","../project-other/new"}});
    working=outside;
    check(call("save").data["code"]=="context_changed","Old request followed changed directory");
    working=project;
    run("activate "+QString::fromStdString(inside));
    secured.begin();
    mode=Access::ReadOnly;
    check(call("save").data["code"]=="context_changed","Live permissions change ignored");
    check(!fs::exists(outside/"prefix.prtz")&&!fs::exists(outside/"escape.prtz")&&original==readExternal(),
        "An external file was written");
    std::cout<<"AI working directory, external reads, autonomous CAD writes and dependent saves passed\n";
    working=base;
    run("activate "+QString::fromStdString(part));
    mode=Access::Review;
    bool showModelling=true;QString openedResult;
    FakeCadAi provider;int settingsShown=0;
    app::CommandConsole::AiOptions ai{snapshot,[&]{++settingsShown;},[&]{
        CadAi::Preferences value;value.access=mode;value.showModelling=showModelling;return value;
    },&provider};
    ai.restricted_execute=restricted;
    int publications=0;
    ai.workspace=&live;
    ai.desktop_changed=[&]{++publications;};
    ai.config_path=QDir::current().absoluteFilePath("config/config.ini");
    ai.copy_part=[&](const QString& id,const QString& path){
        static_cast<void>(live.save_copy(id.toStdString(),std::filesystem::path(path.toStdU16String())));
    };
    ai.open_result=[&](const QString& path){openedResult=path;return true;};
    ai.working_directory=[&]{return QString::fromStdU16String(working.u16string());};
    QWidget view;view.show();
    ai.view=&view;
    ai.point_at=[](QPoint p){return QJsonObject{{"owner_id","Body1"},{"instance_path","root/part"},
        {"semantic_key",QString("Edge%1").arg(p.x())},{"kind","edge"}};};
    const auto liveCli=qEnvironmentVariable("ZIMA_TEST_LIVE_CLI");
    if(!liveCli.isEmpty()){
        qputenv("ZIMA_CAD_MCP_LIVE","1");
        qputenv("ZIMA_CAD_MCP_LIVE_TOKEN",QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
    }
    app::CommandConsole console(execute,ai);console.resize(850,600);console.show();QCoreApplication::processEvents();
    if(!liveCli.isEmpty()){
        QProcess peer;
        peer.setProcessChannelMode(QProcess::SeparateChannels);
        peer.start(liveCli,{"--config",QDir::current().absoluteFilePath("config/config.ini"),"--working-directory",
                            ai.working_directory(),"--mcp","--mcp-live","--mcp-write"});
        check(peer.waitForStarted(),"MCP bridge could not start");
        auto rpc=[&](QString method,QJsonObject params,bool notify=false){
            QJsonObject msg{{"jsonrpc","2.0"},{"method",method},{"params",params}};
            if(!notify)msg["id"]=7;
            peer.write(QJsonDocument(msg).toJson(QJsonDocument::Compact)+'\n');
            if(notify)return QJsonObject{};
            waitFor([&]{return peer.canReadLine()||peer.state()==QProcess::NotRunning;});
            if(!peer.canReadLine())std::cerr<<peer.readAllStandardError().constData();
            auto out=QJsonDocument::fromJson(peer.readLine()).object();
            check(out.contains("result"),"Bad reply from live CLI");
            return out["result"].toObject();
        };
        rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},
                           {"clientInfo",QJsonObject{{"name","integration"},{"version","1"}}}});
        rpc("notifications/initialized",{},true);
        check(rpc("tools/list",{})["tools"].toArray().size()==3,"Live console offered headless tools");
        auto tool=[&](QString name,QJsonObject args=QJsonObject{}){
            auto r=rpc("tools/call",{{"name",name},{"arguments",args}});
            return QJsonDocument::fromJson(r["content"].toArray().first().toObject()["text"].toString().toUtf8()).object();
        };
        auto capture=tool("cad_context");
        check(capture["cad"].toObject()["active_document"]==QString::fromStdString(part),"Wrong live Part");
        check(tool("cad_command",request("save",{}))["code"]=="access_denied","Live client bypassed GUI review");
        check(tool("cad_batch",{{"commands",QJsonArray{box}}})["code"]=="access_denied","Batch bypassed GUI review");
        mode=Access::WorkingDirectory;
        check(tool("cad_command",request("history.list",{}))["code"]=="context_changed","Live client followed new permissions");
        tool("cad_context");
        check(tool("cad_command",request("history.list",{}))["ok"].toBool(),"Missing live history");
        const auto modelPage=rpc("tools/list",{{"cursor","model"}})["tools"].toArray();
        check(modelPage.size()>=19,"Missing live tools");
        const auto reconnect=[&]{
            peer.closeWriteChannel();
            waitFor([&]{return peer.state()==QProcess::NotRunning;});
            check(peer.exitCode()==0,"Live process failed");
            QCoreApplication::processEvents();
            peer.start(liveCli,{"--config",ai.config_path,"--working-directory",ai.working_directory(),
                                "--mcp","--mcp-live","--mcp-write"});
            check(peer.waitForStarted(),"Bridge restart failed");
            rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},
                               {"clientInfo",QJsonObject{{"name","reconnect"},{"version","1"}}}});
            rpc("notifications/initialized",{},true);
            return tool("cad_context");
        };
        run("new part MCP-live-job");
        const auto owner=live.active_document_id();
        const auto rev=[&]{return live.open_part(owner)->session.revision();};
        const auto initial=rev();
        tool("cad_context");
        const auto axis=request("construction.create",{{"kind","axis"},{"name","Job axis"}});
        const QJsonObject batch{{"commands",QJsonArray{box,axis}}};
        const auto rejected=tool("cad_batch",{{"commands",QJsonArray{box,request("save")}}});
        check(!rejected["ok"].toBool()&&initial==rev()&&!publications,"Failed batch leaked changes");
        const auto trial=tool("cad_dry_run",batch);
        if(!trial["ok"].toBool())std::cerr<<QJsonDocument(trial).toJson().constData();
        check(trial["ok"].toBool()&&!trial["committed"].toBool()&&initial==rev(),"Trial wrote desktop history or failed");
        const auto submit=[&](const QString& name,const QJsonObject& args){
            QJsonObject spec{{"job_id",QUuid::createUuid().toString(QUuid::WithoutBraces)},{"tool",name},{"arguments",args}};
            const auto response=tool("cad_job_start",spec);
            check(response["state"]=="running","Could not submit native desktop job");
            return spec;
        };
        const auto poll=[&](const QJsonObject& spec){
            QJsonObject response;
            waitFor([&]{
                response=tool("cad_job_status",{{"job_id",spec["job_id"]}});
                return response.contains("result");
            });
            return response;
        };
        check(tool("cad_context",{{"detail","compact"}})["model"].toObject()["type"]=="part","Live context detail missing");
        check(tool("cad_checkpoint",{{"name","temporary"}})["ok"].toBool(),"Missing temporary checkpoint");
        const auto first=submit("cad_batch",batch);
        reconnect();
        const auto recovered=poll(first);
        if(recovered["state"]!="completed")std::cerr<<QJsonDocument(recovered).toJson().constData();
        check(recovered["state"]=="completed"&&recovered["completed_steps"]==2&&initial!=rev()&&publications==1,
              "Job lost or duplicated across disconnect");
        const auto edited=rev();
        check(tool("cad_job_start",first)==recovered&&poll(first)==recovered&&rev()==edited&&publications==1,
              "Replayed desktop edit");
        auto different=first;different["tool"]="cad_validate";
        check(tool("cad_job_start",different)["code"]=="job_id_conflict","Reused job identity");
        check(tool("cad_validate")["ok"].toBool()&&tool("cad_topology")["ok"].toBool(),"Missing live Part inspection");
        const auto picture=rpc("tools/call",{{"name","cad_snapshot"},{"arguments",QJsonObject{}}})["content"].toArray();
        check(picture.size()>1&&picture.at(1).toObject()["type"]=="image"&&
            QByteArray::fromBase64(picture.at(1).toObject()["data"].toString().toLatin1()).startsWith("\x89PNG"),
            "Missing live PNG");
        const auto photo=submit("cad_snapshot",{{"views",QJsonArray{"FRONT","TOP"}}});
        check(poll(photo)["state"]=="completed","Snapshot job failed");
        const auto photos=rpc("tools/call",{{"name","cad_job_status"},
            {"arguments",QJsonObject{{"job_id",photo["job_id"]}}}})["content"].toArray();
        check(photos.size()==3&&photos.at(2).toObject()["type"]=="image","Lost retained views");
        const auto cancelled=submit("cad_batch",batch);
        tool("cad_job_cancel",{{"job_id",cancelled["job_id"]}});
        check(poll(cancelled)["state"]=="cancelled"&&rev()==edited&&publications==1,"Cancelled job committed");
        const auto stale=submit("cad_batch",batch);
        run("undo");
        check(rev()==initial,"Live edit did not undo as one step");
        check(poll(stale)["result"].toObject()["code"]=="context_changed"&&initial==rev(),"Late job overwrote newer work");
        run("redo");run("save");tool("cad_context");
        check(tool("cad_checkpoint_list")["checkpoints"].toArray().isEmpty(),"Client inherited old checkpoints");
        check(tool("cad_checkpoint",{{"name","solid"}})["ok"].toBool(),"Cannot checkpoint live Part");
        check(tool("cad_command",request("undo"))["ok"].toBool(),"Cannot undo from bridge");
        check(tool("cad_delta",{{"checkpoint","solid"}})["ok"].toBool(),"Missing checkpoint delta");
        check(tool("cad_restore",{{"name","solid"}})["changed"].toBool()&&publications==2,"Live restore did not publish");
        check(tool("cad_checkpoint_delete",{{"name","solid"}})["ok"].toBool(),"Cannot delete live checkpoint");
        run("save");
        run("new assembly MCP-live-group");
        const auto group=live.active_document_id();
        tool("cad_context");
        const auto insert=request("component.insert",{{"source",QString::fromStdString(owner)}});
        check(tool("cad_command",insert)["ok"].toBool()&&tool("cad_command",insert)["ok"].toBool(),"Cannot insert repeated Part");
        const auto collisions=tool("cad_components",{{"collisions",true}});
        if(collisions["total"]!=1)std::cerr<<QJsonDocument(collisions).toJson().constData();
        check(collisions["complete"].toBool()&&collisions["total"]==1,"Missed coincident occurrences");
        run("save");
        run("new drawing MCP-live-sheet");
        const auto drawing=live.active_document_id();
        run("save");
        showModelling=false;
        for(const bool isDrawing:{false,true}){
            const auto id=isDrawing?drawing:group;
            run("activate "+QString::fromStdString(id));
            auto context=reconnect();
            if(!context["background"].toBool())std::cerr<<QJsonDocument(context).toJson().constData();
            check(context["background"].toBool()&&context["cad"].toObject()["active_document"]!=QString::fromStdString(id),
                "Missing independent native Assembly or Drawing");
            const auto command=isDrawing?request("drawing.sheet.create",{{"name","Test sheet"},{"format","A3"},{"scale",2}}):
                request("construction.create",{{"kind","axis"},{"name","Private axis"}});
            const auto change=tool("cad_command",command);
            if(!change["ok"].toBool())std::cerr<<QJsonDocument(change).toJson().constData();
            check(change["ok"].toBool(),"Native worker edit failed");
            const auto save=tool("cad_command",request("save"));
            if(!save["ok"].toBool())std::cerr<<QJsonDocument(save).toJson().constData();
            check(save["ok"].toBool()&&live.active_document_id()==id&&!live.open_drawing(drawing)->is_dirty()&&
                !live.open_assembly(group)->session.is_dirty(),"Native background save changed desktop");
        }
        showModelling=true;
        run("activate "+QString::fromStdString(part));
        reconnect();
        run("activate "+QString::fromStdString(inside));
        check(tool("cad_command",request("save",{}))["code"]=="context_changed","Live client silently followed another document");
        run("activate "+QString::fromStdString(part));
        mode=Access::Review;
        peer.closeWriteChannel();
        waitFor([&]{return peer.state()==QProcess::NotRunning;});
        check(peer.exitCode()==0,"Live process failed");
        showModelling=false;mode=Access::WorkingDirectory;
        peer.start(liveCli,{"--config",ai.config_path,"--working-directory",ai.working_directory(),
                            "--mcp","--mcp-live","--mcp-write"});
        check(peer.waitForStarted(),"Background bridge could not start");
        rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",QJsonObject{}},
                           {"clientInfo",QJsonObject{{"name","test"},{"version","1"}}}});
        rpc("notifications/initialized",{},true);
        const auto privateContext=tool("cad_context");
        if(!privateContext["background"].toBool())std::cerr<<QJsonDocument(privateContext).toJson().constData();
        check(privateContext["background"].toBool()&&privateContext["cad"].toObject()["active_document"]!=QString::fromStdString(part),
            "External MCP did not receive an independent copy");
        check(tool("cad_job_start",first)["code"]=="jobs_require_visible_desktop","Private job was redirected");
        const auto beforeWorker=mutations;
        check(tool("cad_command",box)["ok"].toBool()&&mutations==beforeWorker,"External worker changed the desktop");
        check(tool("cad_validate")["ok"].toBool(),"Background tool not forwarded");
        check(tool("cad_command",request("save",{}))["ok"].toBool(),"External background save failed");
        showModelling=true;
        check(tool("cad_command",box)["code"]=="context_changed"&&mutations==beforeWorker,
              "External job switched to live geometry after preference change");
        peer.closeWriteChannel();
        waitFor([&]{return peer.state()==QProcess::NotRunning;});
        mode=Access::Review;
        qunsetenv("ZIMA_CAD_MCP_LIVE");qunsetenv("ZIMA_CAD_MCP_LIVE_TOKEN");
        std::cout<<"MCP desktop handshake, access and document guards passed\n";
    }
    auto* input=console.findChild<QLineEdit*>("commandConsoleInput");auto* allow=console.findChild<QPushButton*>("consoleAiAllow");
    auto* draft=console.findChild<QPlainTextEdit*>("consoleAiInput");
    const auto enter=[&](const QString& value){
        QWidget* target=input;
        if (draft->isVisible()) { draft->setPlainText(value);target=draft; }
        else input->setText(value);
        QKeyEvent event(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
        QApplication::sendEvent(target,&event);
        QCoreApplication::processEvents();
    };
    enter("ai");
    check(console.findChild<QLabel*>("consoleAiStatus")->text().contains(provider.displayName()),"Missing live provider name");
    check(draft && draft->isVisible() && !input->isVisible() && draft->height()>=3*draft->fontMetrics().lineSpacing(),
          "AI editor lacks space for dictation");
    draft->setPlainText("First line");
    draft->moveCursor(QTextCursor::End);
    QKeyEvent newline(QEvent::KeyPress,Qt::Key_Return,Qt::ShiftModifier);
    QApplication::sendEvent(draft,&newline);
    draft->insertPlainText("Second line");
    check(draft->toPlainText()=="First line\nSecond line" && !provider.asks,"Shift+Enter sent instead of inserting a line");
    draft->clear();
    verifyDictation(console,*draft,directory);
    check(!provider.asks,"Recording or transcription contacted AI");
    enter("/exit");
    enter("codex");enter("Create a test box");check(provider.asks==1&&provider.context["activeDocument"].toObject()["id"].toString().toStdString()==part,"Console lost tab context");
    auto* transcript=console.findChild<QPlainTextEdit*>("commandConsoleOutput");
    emit provider.messageUpdated("first","partial",false);
    check(transcript->toPlainText().endsWith("partial")&&provider.running,"Streaming reply was hidden until completion");
    emit provider.messageUpdated("first","partial reply",false);
    emit provider.messageUpdated("first","Corrected final reply",true);
    check(transcript->toPlainText().endsWith("Corrected final reply")&&!transcript->toPlainText().contains("partial"),"Final message duplicated or failed to replace streamed text");
    emit provider.messageUpdated("second","Second reply",true);
    check(transcript->toPlainText().endsWith("Corrected final reply\nSecond reply"),"Consecutive AI messages overwrote each other");
    emit provider.messageUpdated("third","Third partial",false);
    emit provider.messageUpdated("fourth","Fourth partial",false);
    emit provider.messageUpdated("third","Third final",true);
    emit provider.messageUpdated("fourth","Fourth final",true);
    check(transcript->toPlainText().endsWith("Second reply\nThird final\nFourth final"),"Interleaved AI messages overwrote their neighbours");
    emit provider.messageUpdated("cleared","Old partial",false);
    console.findChild<QPushButton*>("commandConsoleClear")->click();
    emit provider.messageUpdated("after-clear","New reply",true);
    emit provider.messageUpdated("cleared","Resumed reply",true);
    check(transcript->toPlainText()=="New reply\nResumed reply","Cleared transcript retained a stale message range");
    transcript->setMaximumBlockCount(3);
    emit provider.messageUpdated("long","one\ntwo\nthree\nfour",false);
    emit provider.messageUpdated("long","one\ntwo\nthree\nfour\nfive",true);
    check(transcript->toPlainText()=="three\nfour\nfive","Transcript limit corrupted an ongoing reply");
    transcript->setMaximumBlockCount(1500);
    const auto unchanged=mutations;emit provider.toolRequested("one","cad_command",box);
    check(allow->isVisible()&&mutations==unchanged,"Review was not inline or ran immediately");
    enter("draft while AI works");check(draft->toPlainText()=="draft while AI works"&&provider.asks==1,"Busy draft was cleared or sent");
    allow->click();check(provider.result["ok"].toBool()&&mutations==unchanged+1,"Inline approval failed");
    provider.done();check(draft->toPlainText()=="draft while AI works"&&provider.asks==1,"Draft was automatically sent after completion");
    enter("Another box");emit provider.toolRequested("two","cad_command",box);
    check(console.grab().save(directory+"/ai-console-review.png"),"AI screenshot failed");
    console.findChild<QPushButton*>("consoleAiStop")->click();allow->click();check(mutations==unchanged+1&&!allow->isVisible(),"Stop left an executable stale review");
    enter("/exit");enter("documents");check(!console.findChild<QPlainTextEdit*>("commandConsoleOutput")->toPlainText().isEmpty(),"Manual console broken");
    enter("ai");
    const auto pick=[&](int x){
        console.findChild<QPushButton*>("consoleAiPoint")->click();
        const QPoint pos(x,10);
        for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
            QMouseEvent mouse(type,pos,view.mapToGlobal(pos),Qt::LeftButton,
                type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&mouse);
        }
    };
    pick(1);pick(2);
    enter("Compare these edges\nUse millimetres");
    check(provider.prompt=="Compare these edges\nUse millimetres","Multiline prompt was flattened");
    const auto picks=provider.context["pointedReferences"].toArray();
    check(picks.size()==2 && picks[0].toObject()["semantic_key"]=="Edge1" && picks[1].toObject()["index"]==2
        && picks[1].toObject()["instance_path"]=="root/part","Lost ordered occurrence picks");
    emit provider.toolRequested("context","cad_context",{});
    check(provider.result["pointedReferences"].toArray()==picks,"Context did not preserve picks");
    provider.done();
    pick(3);interaction.active_occurrence="changed";
    const auto asks=provider.asks;
    enter("Stale target");
    check(provider.asks==asks && draft->toPlainText()=="Stale target","Stale pick silently retargeted");
    interaction.active_occurrence.clear();
    pick(4);console.findChild<QPushButton*>("consoleAiClearPoints")->click();enter("Without targets");
    check(!provider.context.contains("pointedReferences"),"Cleared pick leaked into the next request");
    provider.done();
    pick(5);enter("/new");enter("New request");
    check(!provider.context.contains("pointedReferences"),"Picks survived new conversation");
    provider.done();enter("/exit");
    mode=Access::WorkingDirectory;
    enter("ai");
    check(console.findChild<QLabel*>("consoleAiAccess")->text().contains(ai.working_directory()),"Console hid the write boundary");
    const auto autoBefore=mutations;
    enter("Create geometry in this project");
    emit provider.toolRequested("automatic","cad_command",box);
    check(!allow->isVisible() && provider.result["ok"].toBool() && mutations==autoBefore+1,"Automatic command required approval");
    provider.done();
    mode=Access::ReadOnly;
    enter("Read only");
    emit provider.toolRequested("blocked","cad_command",box);
    check(!allow->isVisible() && provider.result["code"]=="access_denied" && mutations==autoBefore+1,"Read-only console allowed an edit");
    provider.done();
    if(!liveCli.isEmpty()) {
        auto* resultButton=console.findChild<QPushButton*>("consoleAiOpenResult");
        auto* stop=console.findChild<QPushButton*>("consoleAiStop");
        mode=Access::WorkingDirectory;showModelling=false;
        const auto initial=live.open_part(part)->session.revision();
        enter("Work separately");
        waitFor([&]{return provider.running||!stop->isVisible();});
        if(!provider.running)std::cerr<<transcript->toPlainText().right(500).toStdString();
        check(provider.running&&provider.context["background"].toBool(),"No private AI session");
        const auto resultId=provider.context["activeDocument"].toObject()["id"].toString();
        check(!resultId.isEmpty()&&resultId!=QString::fromStdString(part),"Worker copied the original identity");
        run("activate "+QString::fromStdString(inside));
        auto invoke=[&](QJsonObject args){
            provider.result={};emit provider.toolRequested("private","cad_command",args);
            waitFor([&]{return !provider.result.isEmpty();});return provider.result;
        };
        check(invoke(box)["ok"].toBool(),"Worker edit failed after a tab switch");
        check(invoke(request("save_as",{{"path",ai.working_directory()+"/escape.prtz"}}))["code"]=="access_denied",
              "Worker could escape its destination");
        check(invoke(request("save",{}))["ok"].toBool(),"Worker failed to save its result");
        provider.done();
        waitFor([&]{return resultButton->isVisible();});
        resultButton->click();
        check(live.active_document_id()==inside&&live.open_part(part)->session.revision()==initial&&
            QFileInfo(openedResult).isFile()&&document::PartDocument::load(std::filesystem::path(openedResult.toStdU16String())).document_id==resultId.toStdString(),
            "Opening the result changed the parent or lost the independent native document");
        run("activate "+QString::fromStdString(part));
        mode=Access::Review;
        enter("Review workspace");
        check(allow->isVisible()&&!provider.running,"The worker started before approval");
        allow->click();waitFor([&]{return provider.running;});
        provider.result={};emit provider.toolRequested("review","cad_command",box);
        check(allow->isVisible()&&provider.result.isEmpty(),"Worker edit bypassed approval");
        stop->click();QCoreApplication::processEvents();
        check(!provider.running&&!resultButton->isVisible()&&live.open_part(part)->session.revision()==initial,
            "Stopping worker affected the source or published unfinished work");
        showModelling=true;
        std::cout<<"Separate MCP and console workers, project boundary, save, review, stop and tab switch passed\n";
    }
    enter("/exit");
    provider.available=false;
    enter("ai");
    auto* connectButton=console.findChild<QPushButton*>("consoleAiConnect");
    check(connectButton->isVisible() && !provider.connections,"Entering AI automatically connected or hid Connect");
    connectButton->click();
    check(provider.connections==1,"Explicit console Connect failed");
    enter("/exit");
    const auto config=directory+"/config.ini";QSettings settings(config,QSettings::IniFormat);settings.setValue("Unrelated/Value","preserve");settings.sync();
    QString error;check(CadAi::savePreferences({"saved-executable","saved-model"},config,&error),"AI preferences could not be saved");
    app::AiSettingsPage pageUi(config,&console,&provider);check(provider.connections==1,"Opening Settings connected automatically");
    check(pageUi.values().model=="saved-model","Model list replaced saved preference");
    auto* access=pageUi.findChild<QComboBox*>("aiAccess");
    check(access && pageUi.values().access==Access::Review,"Missing safe default for existing profiles");
    access->setCurrentIndex(access->findData(int(Access::WorkingDirectory)));
    check(pageUi.values().access==Access::WorkingDirectory && CadAi::preferences(config).access==Access::Review,
          "Access changed before Settings OK");
    pageUi.findChild<QLineEdit*>("aiExecutable")->setText("pending-executable");
    pageUi.findChild<QLineEdit*>("aiSpeechExecutable")->setText("native-speech");
    pageUi.findChild<QLineEdit*>("aiSpeechModel")->setText("model.bin");
    pageUi.findChild<QCheckBox*>("aiShowPointer")->setChecked(false);
    check(pageUi.values().showModelling,"Default AI modelling mode changed");
    pageUi.findChild<QCheckBox*>("aiShowModelling")->setChecked(false);
    auto* choice=pageUi.findChild<QComboBox*>("aiProvider");
    check(choice&&choice->currentData()=="codex"&&choice->count()==5,"Settings hid AI identity");
    auto* secret=pageUi.findChild<QLineEdit*>("aiApiKey");
    check(secret&&secret->echoMode()==QLineEdit::Password,"Unmasked API key");
    for(const auto* id:{"claude","gemini","ollama","compatible"}) {
        choice->setCurrentIndex(choice->findData(id));
        auto* model=pageUi.findChild<QComboBox*>("aiModel");
        check(model->isEditable()&&model->currentText().isEmpty()&&secret->text().isEmpty(),"Leaked provider settings");
        model->setEditText("local-model");
        secret->setText("test-api-key");
        check(pageUi.values().provider==id&&pageUi.values().model=="local-model","Wrong server settings");
    }
    pageUi.findChild<QLineEdit*>("aiServer")->setText("http://localhost:9000/v1");
    check(secret->text().isEmpty(),"Changed endpoint retained API key");
    choice->setCurrentIndex(choice->findData("codex"));
    check(pageUi.values().model=="saved-model","Switching back lost the Codex model");
    check(CadAi::preferences(config).executable=="saved-executable","Editing Settings saved before OK");
    check(CadAi::savePreferences(pageUi.values(),config,&error),"Preferences commit failed");
    check(CadAi::preferences(config)==pageUi.values() && !CadAi::preferences(config).showModelling && !CadAi::preferences(config).showPointer,"Speech and pointer settings did not round-trip");
    check(QSettings(config,QSettings::IniFormat).value("Unrelated/Value")=="preserve","AI settings damaged unrelated configuration");
    settings.setValue("AI/Access","invalid");settings.sync();
    check(CadAi::preferences(config).access==Access::Review,"Unknown access setting granted automatic writes");
}
}
int main(int argc,char** argv) {
    if(argc>1&&QString::fromLocal8Bit(argv[1])=="-m"){QCoreApplication app(argc,argv);return runSpeechFixture(app.arguments());}
    if(argc>1&&QString::fromLocal8Bit(argv[1])=="app-server"){QCoreApplication app(argc,argv);return runCadAiFixture();}
    if(argc>=3&&QString::fromLocal8Bit(argv[1])=="--probe-codex") {
        QApplication app(argc,argv);app.setApplicationName("ZIMA-CAD");
        const bool live=QStringList(app.arguments()).contains("--live");
        const auto profile=argc>=4&&QString::fromLocal8Bit(argv[3])!="--live"?QString::fromLocal8Bit(argv[3]):QString{};
        CodexProvider provider(nullptr,profile);
        QString failure;
        QObject::connect(&provider,&AiProvider::failed,[&](const QString& text){failure=text;});
        provider.connectAccount(QString::fromLocal8Bit(argv[2]));
        QElapsedTimer timer;timer.start();
        while(provider.busy()&&timer.elapsed()<35000){QCoreApplication::processEvents();QThread::msleep(5);}
        if(provider.ready()) {
            timer.restart();
            while(provider.models().isEmpty()&&failure.isEmpty()&&timer.elapsed()<5000){QCoreApplication::processEvents();QThread::msleep(5);}
        }
        std::cout<<QJsonDocument(QJsonObject{{"connected",provider.connected()},{"signedIn",provider.ready()},
            {"modelCount",provider.models().size()},{"status",provider.status()},{"failure",failure},
            {"timedOut",provider.busy()}}).toJson(QJsonDocument::Compact).constData()<<'\n';
        if(!failure.isEmpty()||provider.busy())return 1;
        if(!live)return 0;
        if(!provider.ready()){std::cerr<<"CAD account is signed out; live inference was not attempted.\n";return 2;}
        QTemporaryDir temporary;
        workspace::Workspace workspace;kernel::OcctKernel kernel;std::filesystem::path working=temporary.path().toStdString();
        command_host::Options options;
        options.settings=[]{return command_host::Settings{{std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body 1"},{}};};
        command_host::Host host(workspace,kernel,working,options);
        const auto execute=[&](const QString& text){return host.execute_text(text.toStdString());};
        const auto created=execute("new part AI-Integration-Diagnostic");
        if(!created.ok){std::cerr<<created.code<<'\n';return 1;}
        const auto snapshot=[&] {
            const auto cad=QJsonDocument::fromJson(QByteArray::fromStdString(execute("context").data.dump())).object();
            return QJsonObject{{"cad",cad},{"documents",QJsonDocument::fromJson(QByteArray::fromStdString(execute("documents").data.dump())).array()},
                {"currentDirectory",cad["working_directory"]},{"language","cs"}};
        };
        CadAi::CommandSession session(execute,snapshot);
        int contexts=0,catalogs=0,denied=0;bool answered=false;
        QObject::connect(&provider,&AiProvider::toolRequested,[&](const QString& id,const QString& name,const QJsonObject& args) {
            auto reply=session.call(name,args);
            if(reply.approval){++denied;reply=session.decide(false);}
            if(name=="cad_context"&&reply.success)++contexts;
            if(name=="cad_help"&&reply.success)++catalogs;
            provider.toolResult(id,reply.data,reply.success);
        });
        QObject::connect(&provider,&AiProvider::answer,[&](const QString& answer){answered=true;std::cout<<"AI diagnostic answer: "<<answer.toStdString()<<'\n';});
        const auto before=workspace.open_part(workspace.active_document_id())->session.document().serialized();
        provider.ask("Read-only integration diagnostic: call cad_context once and cad_help with search documents and offset 0. Then reply briefly in Czech naming the active diagnostic Part and whether the command catalog worked. Do not propose any model or file changes.",session.begin(),{});
        timer.restart();
        while(provider.busy()&&failure.isEmpty()&&timer.elapsed()<180000){QCoreApplication::processEvents();QThread::msleep(5);}
        const bool unchanged=before==workspace.open_part(workspace.active_document_id())->session.document().serialized();
        std::cout<<QJsonDocument(QJsonObject{{"answered",answered},{"contextCalls",contexts},{"catalogCalls",catalogs},
            {"deniedChanges",denied},{"documentUnchanged",unchanged},{"failure",failure},{"timedOut",provider.busy()}}).toJson(QJsonDocument::Compact).constData()<<'\n';
        return answered&&contexts>0&&catalogs>0&&unchanged&&failure.isEmpty()&&!provider.busy()?0:1;
    }
    QApplication app(argc,argv);app.setApplicationName("ZIMA-CAD");QTemporaryDir temporary;
    try{
        check(temporary.isValid(),"Temporary directory failed");
        verifyHttp(temporary.path());
        verifyExecutableRecovery(temporary.path());verifyProvider(temporary.path());verifyHostAndConsole(temporary.path());
        if(qEnvironmentVariableIsSet("ZIMA_AI_SCREENSHOT"))QFile::copy(temporary.filePath("ai-console-review.png"),qEnvironmentVariable("ZIMA_AI_SCREENSHOT"));
        std::cout<<"AI protocol, context binding, command approval, real CAD history, console and settings contracts passed.\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
