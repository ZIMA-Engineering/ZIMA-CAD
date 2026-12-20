#pragma once

#include <QWidget>
#include <QJsonArray>

class QComboBox;
class QFormLayout;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace zima::app {
struct ApplicationSettings;

class BackupPage final : public QWidget {
public:
    BackupPage(const ApplicationSettings& settings, QTableWidget* sources, QWidget* parent);
    bool store(QString& value);

private:
    void showEvent(QShowEvent*) override;
    void rebuild();
    void select(int row);
    void edit();
    void move_target(int delta);
    void refresh_sources();
    void start();
    const ApplicationSettings& settings_;
    QTableWidget *sources_, *table_;
    QJsonArray targets_;
    int current_ = -1;
    bool loading_ = false, changed_ = false;
    QWidget* details_;
    QFormLayout* form_;
    QLineEdit *name_, *path_, *host_, *user_, *ssh_key_;
    QWidget* key_row_;
    QComboBox* type_;
    QSpinBox* port_;
    QGridLayout* choices_;
    QPushButton *browse_, *run_;
    QLabel* status_;
};
}
