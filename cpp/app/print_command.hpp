#pragma once
#include <functional>
#include <memory>
class QWidget;
class QDialog;
namespace zima::document {struct PrintStudy;struct PrintSimulation;}
namespace zima::cam::printing {struct Job;}
namespace zima::app {
QDialog* create_print_dialog(QWidget*,const document::PrintStudy&,const document::PrintSimulation&,
    std::shared_ptr<const cam::printing::Job>,std::function<bool()>);
}
