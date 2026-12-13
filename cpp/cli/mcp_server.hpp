// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "settings.hpp"
#include <aitools.h>

namespace zima::cli {
// One local CAD workspace per launched process. Transport state is separate
// from the command host and never grants editing rights.
class McpServer {
public:
    McpServer(command_host::Host& host, const Settings& settings, bool writable,
              const std::string& document);
    QByteArray receive(const std::string& line, bool too_large);
private:
    enum class Phase { Start, Initializing, Ready };
    Phase phase_ = Phase::Start;
    const QString workspace_id_;
    CadAi::CommandSession session_;
};
}
