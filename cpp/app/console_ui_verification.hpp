#pragma once
#include <filesystem>
class QApplication;
namespace zima::app {
class AssemblyWorkspaceWindow;
int verify_boundary_surface_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_planar_surface_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_curve_arc_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_sheet_cut_skin_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_loft_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_general_surface_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_surface_intersection_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_surface_trim_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_projection_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_wrapping_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_mech_keyway_workspace_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_mech_spline_workspace_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_mech_gear_workspace_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_mech_groove_workspace_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_mech_v_pulley_workspace_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_assembly_modes_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_flexibility_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_command_console(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_work_plane_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_rotation_handle_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_holes_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
int verify_edge_treatment_ui(QApplication&,AssemblyWorkspaceWindow&,const std::filesystem::path&);
}
