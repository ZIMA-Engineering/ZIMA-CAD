#pragma once
#include <QString>
#include <functional>
#include <string>
#include <vector>

class QDialog;
class QWidget;
namespace zima::kernel { struct ViewerEdge; struct ViewerMesh; }
namespace zima::viewer { class MeshView; }
namespace zima::interchange::figure { class Model; }
namespace zima::workspace { class Workspace; }
namespace zima::app {
std::vector<kernel::ViewerEdge> figurePreviewWire(const kernel::ViewerMesh& mesh, const std::string& owner,
                                                  const std::string& occurrence = {});
void setFigureFrontView(viewer::MeshView& view);
const interchange::figure::Model* previewFigure(QWidget* owner);
void editPartFigure(QWidget* owner, viewer::MeshView* view, QDialog*& active, workspace::Workspace& live, const QString& file,
                    const std::string& feature, std::function<void()> publish, bool reset = false);
}
