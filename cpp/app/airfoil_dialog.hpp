#pragma once
#include <QMap>
#include <QString>
#include <functional>
class QApplication;
class QDialog;
class QWidget;
namespace zima::workspace { class Workspace; }
namespace zima::app {
QDialog* create_airfoil_dialog(QWidget*,const workspace::Workspace&,const QString& selection,
    const QMap<QString,QString>& translations,const QString& equation_directory);
int verify_airfoil(QApplication&,QWidget&,const std::function<bool(const QString&)>& open);
}
