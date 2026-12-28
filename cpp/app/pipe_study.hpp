#pragma once
#include <zima/document/cfd_study.hpp>
class QDialog;
class QWidget;
namespace zima::workspace {class Workspace;}
namespace zima::assembly {struct FemStudy;}
namespace zima::app {
const assembly::FemStudy* pipe_pressure_study(QDialog*);
QDialog* make_pipe_study(QWidget*,const workspace::Workspace&);
void pipe_settings(QDialog&,document::CfdStudy&,bool restore);
}
