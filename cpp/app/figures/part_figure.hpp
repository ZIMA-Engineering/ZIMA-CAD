#pragma once
#include <QString>
#include <functional>
#include <string>

class QDialog;
class QWidget;
namespace zima::viewer { class MeshView; }
namespace zima::interchange::figure { class Model; }
namespace zima::workspace { class Workspace; }
namespace zima::app {
void setFigureFrontView(viewer::MeshView& view);
const interchange::figure::Model* previewFigure(QWidget* owner);
void editPartFigure(QWidget* owner, viewer::MeshView* view, QDialog*& active, workspace::Workspace& live, const QString& file,
                    const std::string& feature, std::function<void()> publish);
}
