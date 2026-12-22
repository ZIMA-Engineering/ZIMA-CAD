#pragma once
#include <QMap>
#include <string>
#include <QString>
class QWidget;
class QDialog;
namespace zima::workspace { class Workspace; }
namespace zima::viewer { class MeshView; }
namespace zima::app {
bool tunnel_result_requested(QDialog*);
void display_tunnel_result(QDialog*,viewer::MeshView&);
QDialog* create_wind_tunnel_dialog(QWidget*,viewer::MeshView&,const workspace::Workspace&,const QString& selection,
                                  const QString& path,const QMap<QString,QString>& translations,bool external=false,const std::string& frame={});
QDialog* create_finite_wing_dialog(QWidget*,const workspace::Workspace&,const QString& selection,
                                  const QMap<QString,QString>& translations);
}
