#pragma once
#include <zima/commands/dispatcher.hpp>
#include <QWidget>
#include <functional>
#include "aitools.h"
#include "aipreferences.h"
#include <memory>
#include <QTextCursor>
#include <QHash>
#include <QPointer>
namespace CadAi { class Dictation; class BackgroundJob; }
class QPlainTextEdit;
class QLineEdit;
class QPushButton;
class QLabel;
class AiProvider;
namespace zima::workspace { class Workspace; }
namespace zima::app {
class CommandConsole final : public QWidget {
public:
    using Execute = std::function<zima::commands::Result(const QString&)>;
    struct AiOptions {
        CadAi::CommandSession::Snapshot snapshot;
        std::function<void()> show_settings;
        std::function<CadAi::Preferences()> preferences;
        AiProvider* provider = nullptr;
        QPointer<QWidget> view;
        std::function<QJsonObject(QPoint)> point_at;
        std::function<void(const QString&)> set_title;
        CadAi::CommandSession::RestrictedExecute restricted_execute;
        std::function<QString()> working_directory;
        std::function<void(const QString&,const QString&)> copy_part;
        std::function<bool(const QString&)> open_result;
        QString config_path;
        workspace::Workspace* workspace{};
        std::function<bool()> desktop_ready;
        std::function<void()> desktop_changed;
    };
    explicit CommandConsole(Execute execute, QWidget* parent = nullptr);
    CommandConsole(Execute execute, AiOptions ai, QWidget* parent = nullptr);
    ~CommandConsole() override;
    void focus_input();
    void open_ai();
    void refresh_permissions();
private:
    Execute execute_;
    QPlainTextEdit* output_{};
    QLineEdit* input_{};
    QPushButton* run_{};
    QPushButton* connect_{};
    QPushButton* stop_{};
    QLabel* ai_status_{};
    QLabel* hint_{};
    QLabel* permissions_{};
    QWidget* ai_controls_{};
    QPushButton *microphone_{}, *discard_{}, *point_{}, *clear_points_{};
    CadAi::Dictation* voice_{};
    QJsonArray points_;
    QJsonObject point_context_;
    QPointer<QWidget> marker_;
    QPlainTextEdit* ai_input_{};
    bool point_press_ = false;
    QPoint press_position_;
    bool eventFilter(QObject*, QEvent*) override;
    void hideEvent(QHideEvent*) override;
    void point_at(const QPoint&);
    void clear_points();
    void refresh_controls();
    void cancel_input();
    QWidget* review_{};
    QPlainTextEdit* review_text_{};
    AiOptions ai_options_;
    AiProvider* provider_{};
    std::unique_ptr<CadAi::CommandSession> ai_session_;
    bool ai_mode_ = false, ai_pending_ = false, local_executing_ = false;
    QString call_id_, target_;
    QPointer<CadAi::BackgroundJob> background_;
    QPushButton* open_result_{};
    QString result_path_, pending_prompt_;
    QJsonObject pending_context_, pending_command_;
    void begin_background_request();
    bool starting_background_ = false, external_background_ = false;
    bool start_background(const QJsonObject& snapshot, CadAi::Access access);
    void stop_background(bool completed);
    bool background_current() const;
    void background_tool(const QString& id, const QString& name, const QJsonObject& args);
    void complete_tool(const QString& id,const QJsonObject& arguments,const CadAi::CommandSession::Reply& result);
    struct AiMessageRange { QTextCursor start,end; };
    QHash<QString,AiMessageRange> ai_messages_;
    void update_ai_message(const QString& id,const QString& text,bool completed);
    void submit();
    void submit_ai(const QString& text);
    void finish_ai();
    void refresh_ai();
    void decide(bool allow);
    void receive_tool(const QString& id, const QString& name, const QJsonObject& arguments);
};
}
