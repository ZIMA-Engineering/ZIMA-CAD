#pragma once
#include <zima/commands/dispatcher.hpp>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <functional>
#include <filesystem>
#include "aipreferences.h"

namespace CadAi {
QJsonArray toolDefinitions();
QString instructions();
QString hostInstructions();
QJsonObject publicContext(const QJsonObject& snapshot);
QJsonObject pointingContext(const QJsonObject& snapshot);

// The shared CAD command host owns geometry, validation, history and persistence.
// This adapter only binds an AI request to its live document and reviews changes.
class CommandSession {
public:
    using Execute = std::function<zima::commands::Result(const QString&)>;
    using Snapshot = std::function<QJsonObject()>;
    using AccessSetting = std::function<Access()>;
    using WriteCheck = std::function<bool(const std::filesystem::path&)>;
    using RestrictedExecute = std::function<zima::commands::Result(const QString&, const WriteCheck&)>;
    struct Reply {
        QJsonObject data;
        bool success = false, approval = false;
        QString review;
        bool automatic = false;
    };
    CommandSession(Execute execute, Snapshot snapshot, AccessSetting setting = {}, RestrictedExecute restricted = {});
    QJsonObject begin(const QJsonArray& points = {}, const QJsonObject& pointContext = {});
    void cancel();
    Reply call(const QString& name, const QJsonObject& arguments);
    Reply decide(bool allow);
    // A synchronous, host-owned memory transaction kept the directory and
    // grant. Refresh its revision without reloading the command catalogue.
    void resync_workspace() {
        if (!active_ || pending() || !points_.isEmpty() || (setting_ && setting_()!=access_))
            throw std::logic_error("inactive_request");
        captured_=snapshot_();
    }
    bool can_restore_active() const {
        return current() && access_==Access::WorkingDirectory && !pending() &&
            canChange({{"command","regenerate"},{"arguments",QJsonObject{}}});
    }
    bool pending() const { return !pending_.isEmpty(); }
    bool current() const;
    bool has_points() const { return !points_.isEmpty(); }
private:
    bool canChange(const QJsonObject& request) const;
    static Reply accessDenied();
    Reply execute(const QJsonObject& request);
    Execute execute_;
    Snapshot snapshot_;
    AccessSetting setting_;
    RestrictedExecute restricted_;
    Access access_ = Access::Review;
    WriteCheck write_check_;
    QJsonObject captured_, pending_;
    QJsonArray catalog_, points_;
    bool active_ = false;
};
}
