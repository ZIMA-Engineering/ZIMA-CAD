// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "aitools.h"

namespace CadAi {
// Captured once per request. A missing check never confers write access.
CommandSession::WriteCheck workingDirectoryCheck(const QJsonObject& snapshot);
bool allowsWorkspaceCommand(const QJsonObject& request, const QJsonObject& snapshot,
                            const CommandSession::WriteCheck& check);
}
