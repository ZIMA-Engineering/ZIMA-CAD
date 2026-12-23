#include "command_console.hpp"
#include <liveconnection.hpp>
#include "../cli/mcp_desktop.hpp"
#include <backgroundjob.hpp>
#include <QFileInfo>
#include "aiprovider.h"
#include "dictation.h"
#include "resource_icon.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <QShortcut>
#include <QTimer>
#include <QScopedValueRollback>
#include <QPlainTextEdit>
#include <QTextDocument>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QStringList>
#include <utility>
#include <optional>

namespace zima::app {
namespace {
class InputHistory {
public:
    void remember(const QString& command) {
        if (history_.isEmpty() || history_.last()!=command) history_.append(command);
        if (history_.size()>100) history_.removeFirst();
        index_=history_.size();
        draft_.clear();
    }
    std::optional<QString> navigate(int key, const QString& current) {
        if (key==Qt::Key_Up && index_>0) {
            if (index_==history_.size()) draft_=current;
            return history_[--index_];
        }
        if (key==Qt::Key_Down && index_<history_.size()) {
            ++index_;
            return index_==history_.size() ? draft_ : history_[index_];
        }
        return {};
    }
private:
    QStringList history_;
    qsizetype index_{};
    QString draft_;
};
class CommandInput final : public QLineEdit {
public:
    using QLineEdit::QLineEdit;
    InputHistory history;
protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (const auto value=history.navigate(event->key(),text())) {
            setText(*value);
            event->accept();
            return;
        }
        QLineEdit::keyPressEvent(event);
    }
};
class AiInput final : public QPlainTextEdit {
public:
    explicit AiInput(QWidget* parent) : QPlainTextEdit(parent) {
        setTabChangesFocus(true);
        resize_for_font();
    }
    InputHistory history;
    std::function<void()> send;
protected:
    void changeEvent(QEvent* event) override {
        QPlainTextEdit::changeEvent(event);
        if (event->type()==QEvent::FontChange || event->type()==QEvent::StyleChange) resize_for_font();
    }
    void keyPressEvent(QKeyEvent* event) override {
        const auto key=event->key();
        if ((key==Qt::Key_Return || key==Qt::Key_Enter) && !(event->modifiers() & Qt::ShiftModifier)) {
            event->accept();
            if (send) send();
            return;
        }
        // Keep ordinary arrow navigation inside wrapped and multiline drafts.
        if ((key==Qt::Key_Up || key==Qt::Key_Down) && event->modifiers()==Qt::NoModifier) {
            auto cursor=textCursor();
            if (!cursor.hasSelection() && !cursor.movePosition(key==Qt::Key_Up ? QTextCursor::Up : QTextCursor::Down)) {
                if (const auto value=history.navigate(key,toPlainText())) {
                    setPlainText(*value);
                    moveCursor(QTextCursor::End);
                    event->accept();
                    return;
                }
            }
        }
        QPlainTextEdit::keyPressEvent(event);
    }
private:
    void resize_for_font() {
        setFixedHeight(3*fontMetrics().lineSpacing()+2*frameWidth()+2*qCeil(document()->documentMargin())+4);
    }
};
}
CommandConsole::CommandConsole(Execute execute,QWidget* parent)
    : CommandConsole(std::move(execute), AiOptions{}, parent) {}
CommandConsole::CommandConsole(Execute execute,AiOptions ai,QWidget* parent)
    : QWidget(parent),execute_(std::move(execute)),ai_options_(std::move(ai)) {
    setObjectName("commandConsole");
    auto* layout=new QVBoxLayout(this);layout->setContentsMargins(6,4,6,4);layout->setSpacing(3);
    hint_=new QLabel(tr("Příkazy CADu: help · documents · context · tree. Historie: ↑ / ↓."),this);
    hint_->setWordWrap(true);layout->addWidget(hint_);
    output_=new QPlainTextEdit(this);output_->setObjectName("commandConsoleOutput");
    output_->setReadOnly(true);output_->setMaximumBlockCount(1500);
    output_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    output_->setMinimumHeight(output_->fontMetrics().height()+2*output_->frameWidth()+2*static_cast<int>(output_->document()->documentMargin()));
    output_->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Ignored);
    layout->addWidget(output_,1);
    if(ai_options_.snapshot) {
        provider_=ai_options_.provider?ai_options_.provider:cadAiProvider();
        ai_session_=std::make_unique<CadAi::CommandSession>(execute_,ai_options_.snapshot,[this] {
            return ai_options_.preferences ? ai_options_.preferences().access : CadAi::Access::Review;
        },ai_options_.restricted_execute);
        // Explicitly opt in at GUI startup. Never inherit headless authority:
        // the live channel also needs the GUI setting and the same project.
        if(!CadAi::Live::token().isEmpty()&&qEnvironmentVariableIntValue("ZIMA_CAD_MCP_LIVE")==1){
            auto access=[this]{
                return ai_options_.preferences?ai_options_.preferences().access:CadAi::Access::ReadOnly;
            };
            auto permit=std::make_shared<bool>(false);
            auto session=std::make_shared<CadAi::CommandSession>(execute_,ai_options_.snapshot,[access,permit]{
                return *permit&&access()==CadAi::Access::WorkingDirectory?
                    CadAi::Access::WorkingDirectory:CadAi::Access::ReadOnly;
            },ai_options_.restricted_execute);
            // Bind the target once per connection. Never send a worker command
            // to a live tab after Stop, a preference change or a process failure.
            auto isolated=std::make_shared<std::optional<bool>>();
            auto desktop=std::make_shared<cli::DesktopTools>(ai_options_.workspace,ai_options_.config_path,
                ai_options_.snapshot,ai_options_.desktop_ready,ai_options_.desktop_changed);
            new CadAi::Live::Server(this,[this,session,permit,isolated,access,desktop](const QString& name,const QJsonObject& args,
                                    bool write,const QString& path,bool first,CadAi::Live::Server::Complete done){
                if(ai_pending_||local_executing_||QApplication::activeModalWidget()||QApplication::activePopupWidget())
                    return done(CadAi::Live::failure("live_busy"));
                QScopedValueRollback guard(local_executing_,true);
                *permit=write&&!path.isEmpty()&&ai_options_.working_directory&&
                    QFileInfo(path).isDir()&&QFileInfo(path)==QFileInfo(ai_options_.working_directory());
                const bool requested=write&&ai_options_.preferences&&!ai_options_.preferences().showModelling;
                if(!isolated->has_value()){
                    *isolated=requested;
                    if(requested&&*permit&&access()==CadAi::Access::WorkingDirectory)
                        external_background_=start_background(ai_options_.snapshot(),access());
                }
                if(requested!=**isolated)return done(CadAi::Live::failure("context_changed"));
                if(**isolated){
                    if(CadAi::Live::job_tool(name))return done(CadAi::Live::failure("jobs_require_visible_desktop"));
                    if(!*permit||!external_background_||!background_current())
                        return done(CadAi::Live::failure("background_unavailable"));
                    return background_->call(name,args,std::move(done));
                }
                if(first||name=="cad_context")session->begin(points_,point_context_);
                done(desktop->call(*session,name,args,*permit&&access()==CadAi::Access::WorkingDirectory));
            },[this,isolated,session,desktop]{
                desktop->disconnect();
                isolated->reset();
                session->cancel();
                if(external_background_){external_background_=false;stop_background(true);refresh_ai();}
            });
        }
        permissions_=new QLabel(this);
        permissions_->setObjectName("consoleAiAccess");
        permissions_->setTextFormat(Qt::PlainText);
        permissions_->setWordWrap(true);
        layout->addWidget(permissions_);
        auto* ai_row=new QHBoxLayout;
        ai_status_=new QLabel(this);ai_status_->setObjectName("consoleAiStatus");ai_status_->setTextFormat(Qt::PlainText);
        ai_status_->setWordWrap(true);ai_row->addWidget(ai_status_,1);
        voice_=new CadAi::Dictation(this);
        ai_controls_=new QWidget(this);
        auto* controls=new QHBoxLayout(ai_controls_);
        controls->setContentsMargins(0,0,0,0);
        microphone_=new QPushButton(resource_icon("ai-microphone"),tr("Dictate"),ai_controls_);
        microphone_->setObjectName("consoleAiMicrophone");
        microphone_->setToolTip(tr("Record up to 90 seconds and review the transcript before sending."));
        discard_=new QPushButton(resource_icon("dialog-cancel"),tr("Cancel dictation"),ai_controls_);
        discard_->setObjectName("consoleAiDiscard");
        point_=new QPushButton(resource_icon("ai-point"),tr("Point in 3D"),ai_controls_);
        point_->setObjectName("consoleAiPoint");
        point_->setCheckable(true);
        point_->setToolTip(tr("Click an object in the 3D view to include its reference. Esc cancels pointing."));
        clear_points_=new QPushButton(resource_icon("delete"),QString{},ai_controls_);
        clear_points_->setObjectName("consoleAiClearPoints");
        for (auto* button : {microphone_,discard_,point_,clear_points_}) controls->addWidget(button);
        ai_row->addWidget(ai_controls_);
        connect(microphone_,&QPushButton::clicked,this,[this]{
            if (voice_->recording()) voice_->stop();
            else voice_->start(ai_options_.preferences ? ai_options_.preferences() : CadAi::Preferences{},
                               qApp->property("zimaLanguage").toString());
        });
        connect(discard_,&QPushButton::clicked,voice_,&CadAi::Dictation::cancel);
        connect(voice_,&CadAi::Dictation::changed,this,&CommandConsole::refresh_controls);
        connect(voice_,&CadAi::Dictation::failed,output_,&QPlainTextEdit::appendPlainText);
        connect(voice_,&CadAi::Dictation::draft,this,[this](const QString& text){
            if (!ai_mode_ || !isVisible()) return;
            ai_input_->moveCursor(QTextCursor::End);
            ai_input_->insertPlainText((ai_input_->document()->isEmpty() ? QString{} : QStringLiteral(" ")) + text);
            ai_input_->ensureCursorVisible();
            focus_input();
        });
        if (ai_options_.view) ai_options_.view->installEventFilter(this);
        auto* escape=new QShortcut(QKeySequence(Qt::Key_Escape),this);
        escape->setEnabled(false);
        connect(escape,&QShortcut::activated,this,[this]{ point_->setChecked(false); });
        connect(point_,&QPushButton::toggled,escape,&QShortcut::setEnabled);
        connect(point_,&QPushButton::toggled,this,&CommandConsole::refresh_controls);
        connect(clear_points_,&QPushButton::clicked,this,&CommandConsole::clear_points);
        auto* settings=new QPushButton(resource_icon("settings"),tr("AI settings"),this);settings->setObjectName("consoleAiSettings");ai_row->addWidget(settings);
        connect_=new QPushButton(resource_icon("ai-connect"),tr("Connect"),this);
        connect_->setObjectName("consoleAiConnect");
        ai_row->addWidget(connect_);
        connect(connect_,&QPushButton::clicked,this,[this]{
            if (!provider_->connected() && !provider_->busy()) {
                const auto preferences=ai_options_.preferences ? ai_options_.preferences() : CadAi::Preferences{};
                if (preferences.provider == "codex") provider_->connectAccount(preferences.executable);
                else if (ai_options_.show_settings) ai_options_.show_settings();
            }
        });
        stop_=new QPushButton(resource_icon("media-stop"),tr("Stop"),this);stop_->setObjectName("consoleAiStop");ai_row->addWidget(stop_);
        open_result_=new QPushButton(tr("Open saved result"),this);
        open_result_->setObjectName("consoleAiOpenResult");
        open_result_->hide();ai_row->addWidget(open_result_);
        connect(open_result_,&QPushButton::clicked,this,[this]{
            if(!result_path_.isEmpty()&&ai_options_.open_result)ai_options_.open_result(result_path_);
        });
        layout->addLayout(ai_row);
        review_=new QWidget(this);review_->setObjectName("consoleAiReview");
        auto* review_layout=new QVBoxLayout(review_);review_layout->setContentsMargins(0,0,0,0);
        review_text_=new QPlainTextEdit(review_);review_text_->setObjectName("consoleAiReviewText");
        review_text_->setReadOnly(true);review_text_->setMaximumHeight(180);review_text_->setMinimumHeight(65);
        review_text_->setFont(output_->font());review_layout->addWidget(review_text_);
        auto* choices=new QHBoxLayout;
        auto* allow=new QPushButton(resource_icon("active-check"),tr("Allow command"),review_);allow->setObjectName("consoleAiAllow");
        auto* deny=new QPushButton(resource_icon("dialog-cancel"),tr("Deny"),review_);deny->setObjectName("consoleAiDeny");
        choices->addStretch();choices->addWidget(allow);choices->addWidget(deny);review_layout->addLayout(choices);
        layout->addWidget(review_);review_->hide();
        connect(allow,&QPushButton::clicked,this,[this]{decide(true);});
        connect(deny,&QPushButton::clicked,this,[this]{decide(false);});
        connect(settings,&QPushButton::clicked,this,[this]{if(ai_options_.show_settings)ai_options_.show_settings();});
        connect(stop_,&QPushButton::clicked,this,[this]{
            if(local_executing_)return;
            if(external_background_){external_background_=false;stop_background(false);refresh_ai();return;}
            finish_ai();provider_->cancel();
        });
        connect(provider_,&AiProvider::changed,this,&CommandConsole::refresh_ai);
        connect(provider_,&AiProvider::toolRequested,this,&CommandConsole::receive_tool);
        connect(provider_,&AiProvider::messageUpdated,this,&CommandConsole::update_ai_message);
        connect(provider_,&AiProvider::answer,this,[this]{if(ai_pending_){stop_background(true);finish_ai();}});
        connect(provider_,&AiProvider::failed,this,[this](const QString& text){if(ai_pending_||ai_mode_)output_->appendPlainText(text);finish_ai();});
        connect(provider_,&AiProvider::cancelled,this,[this]{finish_ai();});
    }
    auto* row=new QHBoxLayout;
    input_=new CommandInput(this);input_->setObjectName("commandConsoleInput");
    input_->setPlaceholderText(tr("Zadejte příkaz nebo JSON požadavek…"));
    input_->setFont(output_->font());row->addWidget(input_,1);
    if (provider_) {
        auto* draft=new AiInput(this);
        draft->setObjectName("consoleAiInput");
        draft->setPlaceholderText(tr("Ask about the active Part, Assembly or Drawing…"));
        draft->setToolTip(tr("Enter sends the message. Shift+Enter starts a new line."));
        draft->send=[this]{submit();};
        row->addWidget(draft,1);
        ai_input_=draft;
    }
    run_=new QPushButton(resource_icon("media-play"),tr("Spustit"),this);run_->setObjectName("commandConsoleRun");row->addWidget(run_);
    auto* clear=new QPushButton(resource_icon("delete"),tr("Vyčistit výpis"),this);clear->setObjectName("commandConsoleClear");row->addWidget(clear);
    layout->addLayout(row);
    connect(input_,&QLineEdit::returnPressed,this,[this]{submit();});
    connect(run_,&QPushButton::clicked,this,[this]{submit();});
    connect(clear,&QPushButton::clicked,this,[this]{ai_messages_.clear();output_->clear();});
    refresh_ai();
}
CommandConsole::~CommandConsole(){if(background_)background_->stop();if(ai_pending_){provider_->disconnect(this);provider_->cancel();}}
void CommandConsole::focus_input() {
    if (ai_mode_) ai_input_->setFocus(Qt::ShortcutFocusReason);
    else input_->setFocus(Qt::ShortcutFocusReason);
}
void CommandConsole::open_ai() {
    if (!provider_ || local_executing_ || !input_->isEnabled()) return;
    if (!ai_mode_) {
        ai_mode_=true;
        refresh_ai();
    }
    focus_input();
}
void CommandConsole::submit() {
    const auto text=(ai_mode_ ? ai_input_->toPlainText() : input_->text()).trimmed();
    if (text.isEmpty() || !input_->isEnabled()) return;
    if(ai_pending_ || local_executing_)return; // A draft is never queued or sent automatically.
    if(provider_ && !ai_mode_ && (text.compare("ai",Qt::CaseInsensitive)==0 || text=="codex")) {
        input_->clear();
        open_ai();
        return;
    }
    if(ai_mode_) {
        if (text=="/exit") {
            cancel_input();
            ai_mode_=false;
            ai_input_->clear();
            refresh_ai();
            if (ai_options_.set_title) ai_options_.set_title({});
            focus_input();
            return;
        }
        if (text=="/new") {
            if (!provider_->busy()) {
                cancel_input();
                provider_->newConversation();
                ai_input_->clear();
                output_->appendPlainText(tr("New AI conversation."));
            }
            return;
        }
        if (!voice_->busy()) submit_ai(text);
        return;
    }
    static_cast<CommandInput*>(input_)->history.remember(text);input_->clear();input_->setEnabled(false);
    output_->appendPlainText(QStringLiteral("> ")+text);
    const auto result=execute_(text);
    QString report;
    const bool catalog_help=result.ok && text==QStringLiteral("help") && result.data.is_array();
    if(catalog_help) {
        QStringList lines;
        for(const auto& command:result.data) {
            QString usage=QString::fromStdString(command.at("name").get<std::string>());
            for(const auto& argument:command.at("arguments")) {
                const auto name=QString::fromStdString(argument.at("name").get<std::string>());
                usage+=argument.at("required").get<bool>()?QStringLiteral(" <")+name+">":QStringLiteral(" [")+name+"]";
            }
            lines.append(usage+QStringLiteral(" — ")+QString::fromStdString(command.at("description").get<std::string>()));
        }
        report=lines.join('\n');
    } else if(result.ok)report=QString::fromStdString(result.data.dump(2, ' ', false, zima::commands::Json::error_handler_t::replace));
    else report=tr("Chyba [%1]: %2").arg(QString::fromStdString(result.code),QString::fromStdString(result.message));
    constexpr qsizetype limit=24000;
    if(!catalog_help && report.size()>limit)report=report.left(limit)+QStringLiteral("\n")+tr("… Výpis byl zkrácen.");
    output_->appendPlainText(report);input_->setEnabled(true);focus_input();
}
void CommandConsole::refresh_permissions() {
    if (!ai_mode_) return;
    const auto mode=ai_options_.preferences ? ai_options_.preferences().access : CadAi::Access::Review;
    auto label=CadAi::accessLabel(mode);
    if (mode!=CadAi::Access::ReadOnly && ai_options_.working_directory)
        label += " · " + ai_options_.working_directory();
    permissions_->setText(label);
}
void CommandConsole::refresh_ai() {
    if(!provider_ || !run_)return;
    ai_controls_->setVisible(ai_mode_);
    permissions_->setVisible(ai_mode_);
    refresh_permissions();
    hint_->setVisible(!ai_mode_);
    run_->setIcon(resource_icon(ai_mode_ ? "ai-send" : "media-play"));
    run_->setText(ai_mode_ ? tr("Send") : tr("Spustit"));
    refresh_controls();
    connect_->setVisible(ai_mode_ && !provider_->connected() && !provider_->busy());
    stop_->setVisible(ai_pending_ || external_background_ || (ai_mode_ && provider_->busy()));
    stop_->setEnabled((ai_pending_||external_background_||provider_->busy()) && !local_executing_);
    const auto name=provider_->displayName();
    if (ai_mode_ && ai_options_.set_title) ai_options_.set_title(name);
    ai_status_->setText(ai_mode_ ? (ai_pending_ ? tr("AI · %1 · %2 · %3").arg(name,target_,provider_->status())
        : tr("AI · %1 · /new · /exit · %2").arg(name,provider_->status())) : tr("Type ai to open the AI assistant (%1).").arg(name));
    input_->setVisible(!ai_mode_);
    ai_input_->setVisible(ai_mode_);
}
void CommandConsole::refresh_controls() {
    if (!run_ || !voice_) return;
    run_->setEnabled(!ai_pending_ && !external_background_ && !local_executing_ && (!ai_mode_ || (!provider_->busy() && !voice_->busy())));
    const bool recording = voice_->recording();
    const auto caption = recording ? tr("Stop recording · %1 s").arg(voice_->elapsed()/1000)
        : voice_->busy() ? tr("Transcribing…") : tr("Dictate");
    if (microphone_->text() != caption) microphone_->setText(caption);
    microphone_->setEnabled(recording || !voice_->busy());
    discard_->setVisible(voice_->busy());
    point_->setEnabled(ai_options_.view && ai_options_.point_at && points_.size()<16 && !ai_pending_
        && (!ai_options_.preferences||ai_options_.preferences().showModelling||ai_options_.preferences().access==CadAi::Access::ReadOnly));
    point_->setText(point_->isChecked() ? tr("Click in 3D · Esc") : tr("Point in 3D"));
    clear_points_->setVisible(!points_.isEmpty());
    clear_points_->setText(tr("Clear picks (%1)").arg(points_.size()));
}
void CommandConsole::clear_points() {
    points_={};
    point_context_={};
    if (marker_) marker_->hide();
    point_->setChecked(false);
    refresh_controls();
}
void CommandConsole::cancel_input() {
    if (!voice_) return;
    voice_->cancel();
    clear_points();
    point_press_=false;
}
void CommandConsole::hideEvent(QHideEvent* event) {
    cancel_input();
    QWidget::hideEvent(event);
}
bool CommandConsole::eventFilter(QObject* object, QEvent* event) {
    if (object!=ai_options_.view || !ai_mode_ || !isVisible() || (!point_->isChecked() && !point_press_))
        return false;
    const auto type=event->type();
    if (type==QEvent::Hide) { point_->setChecked(false); point_press_=false; return false; }
    if (type!=QEvent::MouseButtonPress && type!=QEvent::MouseButtonDblClick && type!=QEvent::MouseButtonRelease)
        return false;
    auto* mouse=static_cast<QMouseEvent*>(event);
    if (mouse->button()!=Qt::LeftButton) return false;
    if (type!=QEvent::MouseButtonRelease) {
        point_press_=true;
        press_position_=mouse->position().toPoint();
        return true;
    }
    if (!std::exchange(point_press_,false)) return false;
    const auto pos=mouse->position().toPoint();
    if (point_->isChecked() && ai_options_.view->rect().contains(pos)
            && (pos-press_position_).manhattanLength()<QApplication::startDragDistance()) point_at(pos);
    return true;
}
void CommandConsole::point_at(const QPoint& pos) {
    if (!point_->isEnabled()) return;
    auto reference=ai_options_.point_at(pos);
    if (reference.isEmpty()) {
        output_->appendPlainText(tr("Point at a visible object in a Part or Assembly."));
        return;
    }
    const auto binding=CadAi::pointingContext(ai_options_.snapshot());
    if (!points_.isEmpty() && point_context_!=binding) {
        clear_points();
        output_->appendPlainText(tr("The CAD context changed. Point again before sending."));
        return;
    }
    point_context_=binding;
    reference["index"]=int(points_.size()+1);
    if (voice_->recording()) reference["recording_ms"]=voice_->elapsed();
    points_.append(reference);
    const auto number=QString::number(points_.size());
    const auto path=reference["instance_path"].toString();
    const auto owner=reference["label"].toString(reference["owner_id"].toString());
    const auto key=reference["semantic_key"].toString();
    QStringList names;
    for (const auto& value : {owner,key}) if (!value.isEmpty()) names.append(value);
    if (names.isEmpty()) names.append(path);
    output_->appendPlainText(tr("Pick #%1 · %2").arg(number,names.join(" · ")));
    if (!ai_options_.preferences || ai_options_.preferences().showPointer) {
        if (marker_) marker_->deleteLater();
        auto* mark=new QLabel(number,ai_options_.view);
        marker_=mark;
        mark->setObjectName("aiPointerMarker");
        mark->setAttribute(Qt::WA_TransparentForMouseEvents);
        mark->setAlignment(Qt::AlignCenter);
        mark->setFixedSize(26,26);
        mark->setStyleSheet("background:#00D1FF;color:#102027;border:2px solid #102027;border-radius:13px;font-weight:bold");
        mark->move(pos-QPoint(13,13));
        mark->show();
        QTimer::singleShot(900,mark,&QObject::deleteLater);
    }
    point_->setChecked(false);
    focus_input();
}
bool CommandConsole::start_background(const QJsonObject& snapshot,CadAi::Access access) {
    if(background_)return false;
    auto* job=new CadAi::BackgroundJob(this,access);
    if(!job->prepare(snapshot,ai_options_.config_path,ai_options_.copy_part)){
        job->deleteLater();
        output_->appendPlainText(tr("Cannot start background modelling. Use an editable Part, Assembly, Drawing or an empty workspace and a writable project folder."));
        return false;
    }
    background_=job;
    open_result_->hide();
    result_path_.clear();
    output_->appendPlainText(tr("Background modelling in %1").arg(QDir::toNativeSeparators(job->directory)));
    refresh_ai();
    return true;
}
bool CommandConsole::background_current() const {
    if(!background_||!ai_options_.preferences||!ai_options_.working_directory)return false;
    const auto settings=ai_options_.preferences();
    return !settings.showModelling&&settings.access==background_->access&&
        QFileInfo(ai_options_.working_directory())==QFileInfo(background_->root);
}
void CommandConsole::stop_background(bool completed) {
    if(!background_)return;
    auto* job=background_.data();
    background_.clear();
    const auto saved=completed?job->saved:QString{};
    job->retire([this,saved]{
        if(!saved.isEmpty()&&!background_) {
            result_path_=saved;
            output_->appendPlainText(tr("Saved result in %1").arg(QDir::toNativeSeparators(saved)));
            open_result_->setToolTip(QDir::toNativeSeparators(saved));
            open_result_->show();
        }
    });
}
void CommandConsole::begin_background_request() {
    starting_background_=false;
    review_->hide();
    const auto now=ai_options_.snapshot();
    if(!ai_options_.preferences||ai_options_.preferences().showModelling||
       CadAi::pointingContext(pending_context_)!=CadAi::pointingContext(now)){
        output_->appendPlainText(tr("The CAD context changed. Point again before sending."));
        finish_ai();return;
    }
    if(!start_background(now,ai_options_.preferences().access)){finish_ai();return;}
    auto* job=background_.data();
    job->call("cad_context",{},[this,job](auto result){
        if(!ai_pending_||background_!=job)return;
        if(!result.success||!background_current()) {
            output_->appendPlainText(tr("Background modelling stopped. Check the working directory and CLI installation."));
            finish_ai();return;
        }
        auto context=CadAi::publicContext(result.data);
        context["language"]=pending_context_["language"];
        context["cadAccess"]=result.data["cadAccess"];
        context["background"]=true;
        context["instructions"]=result.data["instructions"];
        target_=context["activeDocument"].toObject()["name"].toString(tr("No active document"));
        auto prompt=std::exchange(pending_prompt_,{});
        pending_context_={};
        static_cast<AiInput*>(ai_input_)->history.remember(prompt);
        if(ai_input_->toPlainText().trimmed()==prompt)ai_input_->clear();
        output_->appendPlainText(tr("> %1 [%2]: %3").arg(provider_->displayName(),target_,prompt));
        provider_->ask(prompt,context,ai_options_.preferences().model);
    });
}
void CommandConsole::background_tool(const QString& id,const QString& name,const QJsonObject& args) {
    if(!background_current()){
        provider_->toolResult(id,CadAi::Live::failure("context_changed").data,false);return;
    }
    auto* job=background_.data();
    job->call(name,args,[this,id,job,args](auto result){
        if(ai_pending_&&background_==job){
            result.automatic=job->access==CadAi::Access::WorkingDirectory&&args.contains("command");
            complete_tool(id,args,result);
        }
    });
}
void CommandConsole::submit_ai(const QString& text) {
    if(provider_->busy()||external_background_)return;
    if(!provider_->ready()) {if(ai_options_.show_settings)ai_options_.show_settings();return;}
    const auto preferences=ai_options_.preferences?ai_options_.preferences():CadAi::Preferences{};
    if(!preferences.showModelling&&preferences.access!=CadAi::Access::ReadOnly){
        if(!points_.isEmpty()){output_->appendPlainText(tr("Clear 3D picks before starting a background job."));return;}
        pending_prompt_=text;
        pending_context_=ai_options_.snapshot();
        ai_pending_=true;
        if(preferences.access==CadAi::Access::Review) {
            starting_background_=true;
            call_id_="prepare";
            review_text_->setPlainText(tr("Create a separate AI workspace in %1 and copy the active Part if present?")
                                       .arg(pending_context_["currentDirectory"].toString()));
            review_->show();
        }else begin_background_request();
        refresh_ai();return;
    }
    const auto context=ai_session_->begin(points_, point_context_);
    if (context.isEmpty()) {
        clear_points();
        output_->appendPlainText(tr("The CAD context changed. Point again before sending."));
        return;
    }
    clear_points();
    const auto document=context["activeDocument"].toObject();
    target_=document["name"].toString();
    if(target_.isEmpty())target_=context["cad"].toObject()["active_document"].toString();
    if(target_.isEmpty())target_=tr("No active document");
    static_cast<AiInput*>(ai_input_)->history.remember(text);
    ai_input_->clear();
    output_->appendPlainText(tr("> %1 [%2]: %3").arg(provider_->displayName(),target_,text));
    ai_pending_=true;refresh_ai();
    provider_->ask(text,context,ai_options_.preferences?ai_options_.preferences().model:QString{});
}
void CommandConsole::finish_ai() {
    ai_pending_=false;call_id_.clear();
    pending_prompt_.clear();pending_context_={};pending_command_={};starting_background_=false;
    if(!external_background_)stop_background(false);
    ai_messages_.clear();
    if(ai_session_)ai_session_->cancel();
    if(review_)review_->hide();
    refresh_ai();
}
void CommandConsole::update_ai_message(const QString& id,const QString& text,bool completed) {
    if(!ai_pending_)return;
    auto found=ai_messages_.find(id);
    QTextCursor cursor(output_->document());
    if(found==ai_messages_.end()||found->start.position()==found->end.position()) {
        cursor.movePosition(QTextCursor::End);
        if(!output_->document()->isEmpty())cursor.insertBlock();
    } else {
        cursor.setPosition(found->start.position());
        cursor.setPosition(found->end.position(),QTextCursor::KeepAnchor);
    }
    AiMessageRange range;
    range.start=cursor;
    range.start.setPosition(cursor.selectionStart());
    range.start.setKeepPositionOnInsert(true);
    cursor.insertText(text);
    range.end=cursor;
    range.end.setKeepPositionOnInsert(true);
    // Independent boundaries exclude a later message appended at this end.
    // A selected QTextCursor would grow its anchor into that neighbour.
    if(completed)ai_messages_.remove(id);else ai_messages_.insert(id,std::move(range));
    output_->moveCursor(QTextCursor::End);output_->ensureCursorVisible();
}
void CommandConsole::receive_tool(const QString& id,const QString& name,const QJsonObject& arguments) {
    if(!ai_pending_)return;
    if(local_executing_) {
        provider_->toolResult(id,{{"ok",false},{"code","busy"},{"message","Wait for the current CAD command."}},false);return;
    }
    if(background_){
        if(!call_id_.isEmpty()){provider_->toolResult(id,CadAi::Live::failure("approval_pending").data,false);return;}
        if(name=="cad_command"&&background_->access==CadAi::Access::Review) {
            call_id_=id;pending_command_=arguments;
            review_text_->setPlainText(tr("Review command for %1").arg(background_->directory)+"\n"+
                QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Indented)));
            review_->show();refresh_ai();return;
        }
        return background_tool(id,name,arguments);
    }
    CadAi::CommandSession::Reply result;
    {
        const QScopedValueRollback running(local_executing_,true);
        result=ai_session_->call(name,arguments);
    }
    complete_tool(id,arguments,result);
}
void CommandConsole::complete_tool(const QString& id,const QJsonObject& arguments,const CadAi::CommandSession::Reply& result) {
    if(!ai_pending_)return;
    if(result.approval) {
        call_id_=id;
        // An explicitly approved new/open/activate command may have changed
        // the target. Every subsequent review names that actual document.
        const auto document=result.data["activeDocument"].toObject();
        target_=document["name"].toString(tr("No active document"));
        review_text_->setPlainText(tr("Review command for %1").arg(target_)+"\n"+result.review);
        review_->show();
        refresh_ai();
    } else {
        if (result.data["code"] == "access_denied") {
            auto message=tr("AI permissions blocked the command %1.").arg(arguments["command"].toString());
            if (!result.data["message"].toString().isEmpty()) message+=" "+result.data["message"].toString();
            output_->appendPlainText(message);
        } else if (result.automatic) {
            output_->appendPlainText(tr("AI command %1 · %2").arg(arguments["command"].toString(),
                result.success ? tr("CAD command completed.") : result.data["message"].toString()));
        }
        provider_->toolResult(id,result.data,result.success);
    }
}
void CommandConsole::decide(bool allow) {
    if(!ai_pending_ || local_executing_ || call_id_.isEmpty())return;
    const auto id=std::exchange(call_id_,{});review_->hide();
    if(starting_background_){
        if(!allow||!ai_options_.preferences||ai_options_.preferences().access!=CadAi::Access::Review)finish_ai();
        else begin_background_request();
        return;
    }
    if(background_){
        const auto args=std::exchange(pending_command_,{});
        if(allow)background_tool(id,"cad_command",args);
        else provider_->toolResult(id,CadAi::Live::failure("denied").data,false);
        return;
    }
    CadAi::CommandSession::Reply result;
    {
        const QScopedValueRollback running(local_executing_,true);refresh_ai();
        result=ai_session_->decide(allow);
    }
    output_->appendPlainText(result.success ? tr("CAD command completed.")
        : tr("CAD [%1]: %2").arg(result.data["code"].toString(),result.data["message"].toString()));
    if(ai_pending_)provider_->toolResult(id,result.data,result.success);
    refresh_ai();
}
} // namespace zima::app
