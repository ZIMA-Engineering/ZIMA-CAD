// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "settings.hpp"
#include <aitools.h>
#include "mcp_automation.hpp"
#include <liveconnection.hpp>

namespace zima::cli {
// One local CAD workspace per launched process. Transport state is separate
// from the command host and never grants editing rights.
class McpServer {
public:
    McpServer(workspace::Workspace&, command_host::Host& host, const Settings& settings, bool writable,
              const std::string& document, bool live=false, const std::filesystem::path& directory={});
    QByteArray receive(const std::string& line, bool too_large);
private:
    enum class Phase { Start, Initializing, Ready };
    Phase phase_ = Phase::Start;
    const QString workspace_id_;
    CadAi::CommandSession session_;
    McpAutomation automation_;
    std::unique_ptr<CadAi::Live::Client> live_;
};
}
