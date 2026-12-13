// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcp_server.hpp"
#include <aiaccess.h>
#include <zima_build_info.hpp>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSettings>
#include <QUuid>

namespace zima::cli {
namespace {
using Json = commands::Json;
using Host = command_host::Host;
const QString modern = QStringLiteral("2026-07-28");
const QStringList legacy{"2025-11-25","2025-06-18","2025-03-26","2024-11-05"};
const QString version_key = QStringLiteral("io.modelcontextprotocol/protocolVersion");

QJsonObject object(const Json& value) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(value.dump())).object();
}

// Preserve protections from every layer, even when a project overrides the
// visible source list. Relative paths belong to the config that supplied them.
QJsonArray protected_roots(const Settings& settings, bool writable) {
    QStringList roots;
    if (!writable) return {};
    if (settings.config_layers.empty() || !std::filesystem::is_regular_file(settings.config_layers.front()))
        throw std::runtime_error("MCP writes require a base config.ini");
    for (const auto& layer : settings.config_layers) {
        const QString file = QString::fromStdU16String(layer.u16string());
        const QDir base = QFileInfo(file).absoluteDir();
        if (layer != settings.project_config || layer == settings.config_layers.front()) {
            roots << base.absolutePath() << base.absoluteFilePath("../www/0300-documentation");
        }
        if (!QFileInfo::exists(file)) continue;
        QSettings ini(file, QSettings::IniFormat);
        const auto add = [&](QString path) {
            path = QDir::fromNativeSeparators(path.trimmed());
            if (!path.isEmpty()) roots << QDir::cleanPath(base.absoluteFilePath(path));
        };
        ini.beginGroup("Paths");
        for (const auto& key : ini.childKeys())
            if (key != "WorkingDirectory") add(ini.value(key).toString());
        ini.endGroup();
        const auto encoded = ini.value("FileManager/Sources").toString().trimmed();
        if (!encoded.isEmpty()) {
            const auto sources = QJsonDocument::fromJson(encoded.toUtf8());
            if (!sources.isArray()) throw std::runtime_error("Invalid File Manager source list");
            for (const auto& entry : sources.array()) {
                const auto source = entry.toObject();
                if (source["factory"].toBool() || source["readOnly"].toBool(true))
                    add(source["path"].toString());
            }
        }
        if (ini.status() != QSettings::NoError)
            throw std::runtime_error("Cannot read catalogue protections");
    }
    roots.removeDuplicates();
    return QJsonArray::fromStringList(roots);
}

QJsonObject snapshot(Host& host, const QJsonArray& roots) {
    const auto context = host.execute_text("context");
    const auto docs = host.execute_text("documents");
    if (!context.ok || !docs.ok) throw std::runtime_error("CAD context unavailable");
    const auto cad = object(context.data);
    const auto documents = QJsonDocument::fromJson(QByteArray::fromStdString(docs.data.dump())).array();
    return {{"cad",cad},{"documents",documents},{"currentDirectory",cad["working_directory"]},
            {"protectedDirectories",roots}};
}

QJsonArray tools(bool current) {
    QJsonArray result;
    for (const auto& entry : CadAi::toolDefinitions()) {
        auto tool = entry.toObject();
        tool.remove("type");
        if (current && tool["name"] == "cad_command") {
            auto schema = tool["inputSchema"].toObject();
            auto properties = schema["properties"].toObject();
            auto required = schema["required"].toArray();
            properties["workspace"] = QJsonObject{{"type","string"},{"description","Workspace ID returned by cad_context."}};
            required.append("workspace");
            schema["properties"] = properties;
            schema["required"] = required;
            tool["inputSchema"] = schema;
        }
        result.append(tool);
    }
    return result;
}
}

McpServer::McpServer(Host& host, const Settings& settings, bool writable, const std::string& document)
    : workspace_id_(QUuid::createUuid().toString(QUuid::WithoutBraces)),
      session_([&host](const QString& text) {
              return host.with_write_check([](const auto&){ return false; },
                  [&]{ return host.execute_text(text.toStdString()); });
          },
          [&host, roots=protected_roots(settings,writable)] { return snapshot(host,roots); },
          [writable] { return writable ? CadAi::Access::WorkingDirectory : CadAi::Access::ReadOnly; },
          [&host](const QString& text, const CadAi::CommandSession::WriteCheck& check) {
              return host.with_write_check(check,[&]{ return host.execute_text(text.toStdString()); });
          }) {
    if (!document.empty()) {
        const auto request = Json{{"command","open"},{"arguments",{{"path",document}}}};
        const auto opened = host.with_write_check([](const auto&){ return false; },
            [&]{ return host.execute_text(request.dump()); });
        if (!opened.ok) throw std::runtime_error("Cannot open the requested MCP document");
    }
    session_.begin();
}

QByteArray McpServer::receive(const std::string& line, bool too_large) {
    QJsonValue id(QJsonValue::Null);
    const auto send = [&](const QString& key, const QJsonObject& value) {
        return QJsonDocument(QJsonObject{{"jsonrpc","2.0"},{"id",id},{key,value}})
            .toJson(QJsonDocument::Compact) + '\n';
    };
    const auto error = [&](int code, const QString& message, QJsonObject data = {}) {
        QJsonObject details{{"code",code},{"message",message}};
        if (!data.isEmpty()) details["data"] = data;
        return send("error",details);
    };
    if (too_large) return error(-32600,"Request exceeds 64 KiB");
    QJsonParseError parse;
    const auto input = QJsonDocument::fromJson(QByteArray::fromStdString(line),&parse);
    if (parse.error != QJsonParseError::NoError) return error(-32700,"Parse error");
    const auto request = input.object();
    const auto method = request["method"].toString();
    if (request["jsonrpc"] != "2.0" || method.isEmpty()) return error(-32600,"Invalid request");
    if (!request.contains("id")) {
        // Notifications never execute CAD commands or receive a response.
        if (method == "notifications/initialized" && phase_ == Phase::Initializing) phase_ = Phase::Ready;
        return {};
    }
    const auto key = request["id"];
    if (!key.isString() && !(key.isDouble() && key.toDouble() == double(key.toInteger())))
        return error(-32600,"Invalid request ID");
    id = key;
    if (request.contains("params") && !request["params"].isObject()) return error(-32602,"Invalid params");
    const auto params = request["params"].toObject();
    const auto meta = params["_meta"].toObject();
    const bool current = meta.contains(version_key);
    const auto info = QJsonObject{{"name","zima-cad"},{"version",QString::fromStdString(std::string(distribution::version))}};
    const auto capabilities = QJsonObject{{"tools",QJsonObject{}}};
    const auto versions = QJsonArray::fromStringList(QStringList{modern} + legacy);
    if (current && meta[version_key] != modern)
        return error(-32022,"Unsupported protocol version",{{"supported",versions},{"requested",meta[version_key]}});
    const auto success = [&](QJsonObject value) {
        if (current) {
            value["resultType"] = "complete";
            value["_meta"] = QJsonObject{{"io.modelcontextprotocol/serverInfo",info}};
        }
        return send("result",value);
    };
    if (method == "ping") return success({});
    if (method == "server/discover" && current)
        return success({{"capabilities",capabilities},{"supportedVersions",versions},
                        {"instructions","Read cad_context first. Pass its workspace ID on every cad_command."}});
    if (method == "initialize" && !current) {
        if (phase_ != Phase::Start) return error(-32600,"Already initialized");
        const auto version = params["protocolVersion"].toString();
        if (version.isEmpty() || !params["capabilities"].isObject() || !params["clientInfo"].isObject())
            return error(-32602,"Invalid initialize params");
        phase_ = Phase::Initializing;
        return success({{"protocolVersion",legacy.contains(version) ? version : legacy.front()},
                        {"capabilities",capabilities},{"serverInfo",info},
                        {"instructions","Use cad_context and cad_help before cad_command. Changes require an explicit save."}});
    }
    if (!current && phase_ != Phase::Ready) return error(-32002,"Server not initialized");
    if (method == "tools/list") {
        if (params.contains("cursor") && params["cursor"] != "") return error(-32602,"Unknown cursor");
        return success({{"tools",tools(current)}});
    }
    if (method != "tools/call") return error(-32601,"Method not found");
    const auto name = params["name"].toString();
    if (name != "cad_help" && name != "cad_context" && name != "cad_command")
        return error(-32602,"Unknown tool");
    if (params.contains("arguments") && !params["arguments"].isObject()) return error(-32602,"Invalid tool arguments");
    auto args = params["arguments"].toObject();
    if (current && name == "cad_command" && args.take("workspace") != workspace_id_)
        return error(-32602,"Use the workspace ID from cad_context");
    try {
        auto reply = session_.call(name,args);
        if (name == "cad_context" && reply.success) reply.data["workspace"] = workspace_id_;
        const auto text = QString::fromUtf8(QJsonDocument(reply.data).toJson(QJsonDocument::Compact));
        QJsonObject result{{"content",QJsonArray{QJsonObject{{"type","text"},{"text",text}}}},
                           {"isError",!reply.success}};
        if (current) result["structuredContent"] = reply.data;
        return success(result);
    } catch (const std::exception&) {
        return error(-32603,"CAD tool execution failed");
    }
}
}
