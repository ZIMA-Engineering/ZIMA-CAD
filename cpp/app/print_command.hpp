#pragma once
#include <functional>
#include <memory>
#include <QString>
namespace zima::assembly {class MachineMotion;}
class QWidget;
class QDialog;
namespace zima::document {struct PrintStudy;struct PrintSimulation;}
namespace zima::cam::printing {struct Job;}
namespace zima::app {
bool save_print_code(const QString& path,const cam::printing::Job&);
QDialog* create_print_dialog(QWidget*,const document::PrintStudy&,const document::PrintSimulation&,
    std::shared_ptr<const cam::printing::Job>,std::function<bool()>,
    std::shared_ptr<assembly::MachineMotion> motion={},QString model={});
}
