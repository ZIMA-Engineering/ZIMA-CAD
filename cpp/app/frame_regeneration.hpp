#pragma once
#include <zima/workspace/frame_regeneration.hpp>
#include <QString>

namespace zima::app {
struct FileManagerPreferences;
QString frame_regeneration_message(const std::exception&);
bool change_frame_suppression(workspace::Workspace&,const kernel::OcctKernel&,const FileManagerPreferences&,
                              const std::string& document,const std::string& occurrence,bool suppressed);
void regenerate_with_frames(workspace::Workspace&,const kernel::OcctKernel&,const std::string&,
                            const workspace::PartCalculationPolicy&,const FileManagerPreferences&);
}
