// SPDX-License-Identifier: GPL-3.0-or-later
#include <nlohmann/json.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <iostream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

class Client {
    QProcess process;
    int serial = 0;
public:
    bool modern = false;
    Client(const QString& program, const QString& working, const QStringList& extra = {}) {
        process.start(program, QStringList{"--mcp","--config",QDir::current().filePath("config/config.ini"),
                                         "--working-directory",working} + extra);
        require(process.waitForStarted(),"Cannot start MCP server");
    }
    void send(const QByteArray& data) {
        const auto line = data + '\n';
        require(process.write(line)==line.size(),"MCP input failed");
    }
    Json read() {
        while (!process.canReadLine()) {
            if (!process.waitForReadyRead(15000)) {
                std::cerr<<process.readAllStandardError().constData();
                throw std::runtime_error("MCP reply missing");
            }
        }
        const auto reply = Json::parse(process.readLine().toStdString());
        require(reply.at("jsonrpc")=="2.0","Invalid JSON-RPC response");
        return reply;
    }
    Json rpc(const std::string& method, Json params = Json::object(), int error = 0) {
        const auto id = "test-" + std::to_string(++serial);
        if (modern) params["_meta"]={{"io.modelcontextprotocol/protocolVersion","2026-07-28"},
            {"io.modelcontextprotocol/clientInfo",{{"name","zc-test"},{"version","1"}}},
            {"io.modelcontextprotocol/clientCapabilities",Json::object()}};
        send(QByteArray::fromStdString(Json{{"jsonrpc","2.0"},{"method",method},{"id",id},{"params",params}}.dump()));
        const auto reply = read();
        require(reply.at("id")==id,"Spurious response or incorrect request ID");
        if (error) {
            require(reply.at("error").at("code")==error,"Incorrect JSON-RPC error code");
            return reply.at("error");
        }
        if (!reply.contains("result")) throw std::runtime_error(reply.dump());
        const auto& result = reply.at("result");
        if (modern) require(result.at("resultType")=="complete","Missing modern result type");
        return result;
    }
    void initialize() {
        const auto hello=rpc("initialize",{{"protocolVersion","2025-11-25"},{"capabilities",Json::object()},
            {"clientInfo",{{"name","zc-test"},{"version","1"}}}});
        require(hello.at("protocolVersion")=="2025-11-25"&&hello.at("capabilities").contains("tools"),"MCP negotiation failed");
        send(R"({"jsonrpc":"2.0","method":"notifications/initialized"})");
    }
    Json call(const std::string& name, const Json& args, bool deny = false) {
        const auto result=rpc("tools/call",{{"name",name},{"arguments",args}});
        const auto data=Json::parse(result.at("content").at(0).at("text").get<std::string>());
        if (result.at("isError")!=deny) throw std::runtime_error("Unexpected tool result: "+data.dump().substr(0,320));
        if (deny) require(data.at("code")=="access_denied","Wrong permission error");
        if (modern) require(result.at("structuredContent")==data,"Structured content mismatch");
        return data;
    }
    void finish() {
        process.closeWriteChannel();
        require(process.waitForFinished(15000)&&process.exitCode()==0&&process.exitStatus()==QProcess::NormalExit,
            "MCP server did not exit at EOF");
        require(process.readAllStandardOutput().isEmpty(),"Unexpected stdout at EOF");
    }
};

Json command(std::string name, Json args = Json::object()) {
    return {{"command",name},{"arguments",args},{"reason","MCP integration test"}};
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc,argv);
    try {
        require(argc==2,"Pass the CLI executable path");
        const auto executable=app.arguments().at(1);
        QTemporaryDir root;
        require(root.isValid(),"Temporary directory missing");
        QDir project(root.filePath(QString::fromUtf8("Příprava")));
        require(project.mkpath("library"),"Cannot create project");
        {
            QSettings config(project.filePath("config.ini"),QSettings::IniFormat);
            config.setValue("FileManager/Sources",QStringLiteral(R"([{"id":"private","path":"library","readOnly":true,"enabled":false}])"));
        }
        const auto create=command("new",{{"type","part"},{"name","MCPTEST"}});
        {
            Client client(executable,project.path());
            client.send("{");
            require(client.read()["error"]["code"]==-32700,"Malformed JSON was accepted");
            client.send(QByteArray(70000,'a'));
            require(client.read()["error"]["code"]==-32600,"Oversized input was accepted");
            client.rpc("tools/list",Json::object(),-32002);
            client.initialize();
            client.rpc("ping");
            require(client.rpc("tools/list").at("tools").size()==3,"Missing MCP tools");
            client.rpc("tools/call",{{"name","shell"}},-32602);
            client.rpc("not-registered",Json::object(),-32601);
            const auto context=client.call("cad_context",Json::object());
            require(context.at("cadAccess")=="read-only"&&!context.contains("protectedDirectories"),"Read-only defaults lost");
            client.call("cad_command",create,true);
            client.finish();
        }
        {
            Client client(executable,project.path(),{"--mcp-write"});
            client.modern=true;
            require(client.rpc("server/discover").at("capabilities").contains("tools"),"Missing discovery");
            require(client.rpc("tools/list").at("tools").size()==3,"Missing modern tools");
            const auto context=client.call("cad_context",Json::object());
            require(context.at("cadAccess")=="working-directory","Explicit MCP grant missing");
            const auto run=[&](Json request,bool deny=false) {
                request["workspace"]=context.at("workspace");
                return client.call("cad_command",request,deny);
            };
            client.rpc("tools/call",{{"name","cad_command"},{"arguments",create}},-32602);
            run(create);
            const auto catalog=client.call("cad_help",{{"search","twisted_sheet.create"},{"offset",0}});
            Json arguments=Json::object();
            for(const auto& item:catalog.at("commands").at(0).at("arguments"))
                if(item.at("required")==true)arguments[item.at("name").get<std::string>()]=item.at("type")=="string"?Json("10"):Json(10);
            run(command("twisted_sheet.create",arguments));
            run(command("regenerate"));
            run(command("save"));
            run(command("save_as",{{"path","../escape.prtz"}}),true);
            run(command("save_as",{{"path","library/catalogue.prtz"}}),true);
            run(command("delete_file"),true);
            client.finish();
        }
        const auto saved=project.filePath("MCPTEST.prtz");
        require(QFileInfo(saved).size()>0 && !QFile::exists(root.filePath("escape.prtz")) &&
                !QFile::exists(project.filePath("library/catalogue.prtz")),"Unexpected MCP write");
        {
            Client client(executable,project.path(),{"--mcp-document",saved});
            client.initialize();
            const auto data=client.call("cad_context",Json::object());
            require(data.at("documents").size()==1,"Cannot inspect a startup Part");
            client.call("cad_command",command("save"),true);
            client.finish();
        }
        std::cout<<"MCP stdio protocols, access control, create, regenerate, save and reopen passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
