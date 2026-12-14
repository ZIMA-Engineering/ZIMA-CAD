#pragma once
#include <functional>
class QDialog;
class QString;
class QWidget;
namespace zima::app {
struct ApplicationSettings;
namespace workspace_detail {
// Both File / Import and opening an exchange file use the same template
// precision, options and queued confirmation. Neither path transfers on Cancel.
void show_import_options(QWidget* owner,QDialog*& active,const ApplicationSettings& settings,
                         const QString& path,bool assembly,std::function<void(double,bool,bool,bool)> accepted);
}
}
