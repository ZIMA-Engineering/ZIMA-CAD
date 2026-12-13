#include "ai_settings_page.hpp"
#include "aiprovider.h"
#include "dictation.h"
#include <QCheckBox>
#include <QMediaDevices>
#include <QAudioDevice>
#include "file_dialog.hpp"
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QSignalBlocker>
#include <QDesktopServices>

namespace zima::app {
AiSettingsPage::AiSettingsPage(const QString& path, QWidget* parent, AiProvider* provider)
    : QWidget(parent), provider_(provider ? provider : cadAiProvider()) {
    setObjectName("aiSettingsPage");
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(tr("Open the AI assistant with the AI button or type ai in the CAD console. Codex uses your ChatGPT account and its limits. OpenAI receives sent text, CAD context, indicated objects and command results. Connection and sign-in take effect immediately."), this);
    intro->setWordWrap(true); intro->setTextFormat(Qt::PlainText); layout->addWidget(intro);
    auto* form = new QFormLayout;
    const auto preferences = CadAi::preferences(path);
    auto* providerName = new QLabel(provider_->displayName(), this);
    providerName->setObjectName("aiProvider");
    providerName->setTextFormat(Qt::PlainText);
    form->addRow(tr("AI provider"), providerName);
    access_ = new QComboBox(this);
    access_->setObjectName("aiAccess");
    for (auto mode : {CadAi::Access::Review, CadAi::Access::ReadOnly, CadAi::Access::WorkingDirectory})
        access_->addItem(CadAi::accessLabel(mode), int(mode));
    access_->setCurrentIndex(access_->findData(int(preferences.access)));
    form->addRow(tr("AI permissions"), access_);
    auto* scope = new QLabel(tr("AI can only make changes in the working directory and its subfolders. Catalogues and external files are always read-only, even with approval. AI cannot delete or rename files or change the working directory."), this);
    scope->setObjectName("aiAccessHint");
    scope->setWordWrap(true);
    form->addRow(scope);
    executable_ = new QLineEdit(findCodexExecutable(preferences.executable), this);
    executable_->setObjectName("aiExecutable");
    auto* row = new QHBoxLayout; row->addWidget(executable_);
    browse_ = new QPushButton(tr("Browse..."), this); row->addWidget(browse_);
    form->addRow(tr("Codex executable"), row);
    model_ = new QComboBox(this); model_->setObjectName("aiModel");
    model_->addItem(tr("Codex default"), QString());
    if (!preferences.model.isEmpty()) { model_->addItem(preferences.model, preferences.model); model_->setCurrentIndex(1); }
    form->addRow(tr("Model"), model_);
    microphone_ = new QComboBox(this);
    microphone_->setObjectName("aiMicrophone");
    microphone_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    microphone_->addItem(tr("Default microphone"), QString{});
    if (!preferences.microphone.isEmpty()) {
        microphone_->addItem(tr("Unavailable microphone"), preferences.microphone);
        microphone_->setCurrentIndex(1);
    }
    form->addRow(tr("Microphone"), microphone_);
    const auto speechFile = [this,form](const QString& name, const QString& label,
                                       const QString& value, const QString& fallback) {
        auto* field = new QLineEdit(value, this);
        field->setObjectName(name);
        field->setPlaceholderText(fallback);
        auto* browse = new QPushButton(tr("Browse..."), this);
        auto* row = new QHBoxLayout;
        row->addWidget(field);
        row->addWidget(browse);
        form->addRow(label, row);
        connect(browse, &QPushButton::clicked, this, [this,field,label] {
            const auto selected = open_file(this, label, field->text(), tr("All files (*)"));
            if (!selected.isEmpty()) field->setText(selected);
        });
        return field;
    };
    speech_executable_ = speechFile("aiSpeechExecutable", tr("Local transcription (whisper-cli)"),
                                    preferences.speechExecutable, CadAi::speechExecutable({}));
    speech_model_ = speechFile("aiSpeechModel", tr("Speech model (.bin)"),
                                preferences.speechModel, CadAi::speechModel({}));
    show_pointer_ = new QCheckBox(tr("Show a numbered marker when pointing in 3D"), this);
    show_pointer_->setObjectName("aiShowPointer");
    show_pointer_->setChecked(preferences.showPointer);
    form->addRow(show_pointer_);
    layout->addLayout(form);
    auto* privacy = new QLabel(tr("Dictation uses the interface language. The local program receives the audio. Review the text before sending."), this);
    privacy->setWordWrap(true);
    layout->addWidget(privacy);
    auto* buttons = new QHBoxLayout;
    connect_ = new QPushButton(tr("Connect"), this); connect_->setObjectName("aiConnect");
    login_ = new QPushButton(tr("Sign in with ChatGPT"), this); login_->setObjectName("aiLogin");
    logout_ = new QPushButton(tr("Sign out"), this); logout_->setObjectName("aiLogout");
    stop_ = new QPushButton(tr("Stop"), this); stop_->setObjectName("aiConnectionStop");
    for (auto* button : {connect_, login_, logout_, stop_}) buttons->addWidget(button);
    layout->addLayout(buttons);
    status_ = new QLabel(this); status_->setObjectName("aiStatus");
    status_->setTextFormat(Qt::PlainText); status_->setWordWrap(true); layout->addWidget(status_);
    auto* help = new QPushButton(tr("Get Codex / installation instructions"), this);
    layout->addWidget(help, 0, Qt::AlignLeft); layout->addStretch();
    connect(browse_, &QPushButton::clicked, this, [this] {
        const auto selected = open_file(this, tr("Codex executable"), executable_->text(), tr("All files (*)"));
        if (!selected.isEmpty()) executable_->setText(selected);
    });
    connect(connect_, &QPushButton::clicked, this, [this] { provider_->connectAccount(executable_->text().trimmed()); });
    connect(login_, &QPushButton::clicked, provider_, &AiProvider::login);
    connect(logout_, &QPushButton::clicked, provider_, &AiProvider::logout);
    connect(stop_, &QPushButton::clicked, provider_, &AiProvider::cancel);
    connect(provider_, &AiProvider::changed, this, &AiSettingsPage::refresh);
    connect(help, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl("https://learn.chatgpt.com/docs/cli")); });
    refresh();
}
void AiSettingsPage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!devices_loaded_) {
        auto* devices = new QMediaDevices(this);
        connect(devices, &QMediaDevices::audioInputsChanged, this, &AiSettingsPage::updateMicrophones);
        devices_loaded_ = true;
    }
    updateMicrophones();
}
void AiSettingsPage::updateMicrophones() {
    const auto selected = microphone_->currentData().toString();
    microphone_->clear();
    microphone_->addItem(tr("Default microphone"), QString{});
    for (const auto& device : QMediaDevices::audioInputs())
        microphone_->addItem(device.description(), QString::fromLatin1(device.id().toBase64()));
    if (microphone_->findData(selected) < 0)
        microphone_->addItem(tr("Unavailable microphone"), selected);
    microphone_->setCurrentIndex(microphone_->findData(selected));
}
CadAi::Preferences AiSettingsPage::values() const {
    return {executable_->text().trimmed(), model_->currentData().toString(),
        microphone_->currentData().toString(), speech_executable_->text().trimmed(),
        speech_model_->text().trimmed(), show_pointer_->isChecked(),
        static_cast<CadAi::Access>(access_->currentData().toInt())};
}
void AiSettingsPage::refresh() {
    connect_->setEnabled(!provider_->busy());
    login_->setEnabled(provider_->connected() && !provider_->ready() && !provider_->busy());
    logout_->setEnabled(provider_->ready() && !provider_->busy());
    stop_->setEnabled(provider_->busy()); executable_->setEnabled(!provider_->busy()); browse_->setEnabled(!provider_->busy());
    model_->setEnabled(!provider_->busy()); status_->setText(provider_->status());
    QSignalBlocker blocker(model_);
    for (const auto& value : provider_->models()) {
        const auto entry = value.toObject(); const auto id = entry["model"].toString();
        if (!id.isEmpty() && model_->findData(id) < 0) model_->addItem(entry["displayName"].toString(id), id);
    }
}
}
