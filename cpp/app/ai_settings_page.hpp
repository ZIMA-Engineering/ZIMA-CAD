#pragma once
#include "aipreferences.h"
#include <QWidget>
class AiProvider;
class QLineEdit;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
namespace zima::app {
class AiSettingsPage final : public QWidget {
public:
    AiSettingsPage(const QString& preferencesPath, QWidget* parent, AiProvider* provider = nullptr);
    CadAi::Preferences values() const;
    void activate();
private:
    void refresh();
    void showEvent(QShowEvent*) override;
    void updateMicrophones();
    QComboBox* access_;
    QComboBox* microphone_;
    QLineEdit *speech_executable_, *speech_model_;
    QCheckBox *show_pointer_, *show_modelling_;
    bool devices_loaded_ = false;
    AiProvider* provider_;
    QComboBox* choice_;
    QLineEdit *executable_, *server_, *key_;
    QComboBox* model_;
    QLabel* status_;
    QPushButton *connect_, *login_, *logout_, *stop_, *browse_;
};
}
