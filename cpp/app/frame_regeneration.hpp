#pragma once
#include <zima/workspace/frame_regeneration.hpp>

namespace zima::app {
struct FileManagerPreferences;
void regenerate_with_frames(workspace::Workspace&,const kernel::OcctKernel&,const std::string&,
                            const workspace::PartCalculationPolicy&,const FileManagerPreferences&);
}
