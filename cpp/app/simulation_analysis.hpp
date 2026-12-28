#pragma once
#include <zima/document/cfd_study.hpp>
class QWidget;
class QDialog;
namespace zima::workspace { class Workspace; }
namespace zima::app {
void record_pressure_result(QDialog*,const document::CfdStudy&);
QDialog* simulation_analysis(QWidget*,const workspace::Workspace&);
}
