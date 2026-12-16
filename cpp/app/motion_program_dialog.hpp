#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <functional>

namespace zima::app {
ui::PropertiesSubWindow* make_motion_program_dialog(QWidget*,const assembly::AssemblyDocument&,
    const assembly::PlanarMechanismDefinition&,std::function<void(std::optional<assembly::MechanismProgram>)>);
}
