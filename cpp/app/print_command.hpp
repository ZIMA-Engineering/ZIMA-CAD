#pragma once
#include <functional>
class QWidget;
class QDialog;
namespace zima::document { class DocumentSession; }
namespace zima::app {
QDialog* create_print_dialog(QWidget*,const document::DocumentSession&,std::function<bool()>);
}
