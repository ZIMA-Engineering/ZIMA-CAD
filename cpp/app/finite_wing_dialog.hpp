#pragma once
#include <QMap>
#include <QString>
class QWidget;
class QDialog;
namespace zima::workspace { class Workspace; }
namespace zima::app {
QDialog* create_finite_wing_dialog(QWidget*,const workspace::Workspace&,const QString& selection,
                                  const QMap<QString,QString>& translations);
}
