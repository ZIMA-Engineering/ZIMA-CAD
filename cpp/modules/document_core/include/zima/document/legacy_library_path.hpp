#pragma once
#include <zima/document/file_path.hpp>

namespace zima::document {
// The original factory files used the default Family row in their names.
inline std::filesystem::path renamed_rolling_bearing(const std::filesystem::path& relative) {
    static const std::filesystem::path rolling="09-BEARINGS/02-ROLLING";
    if(relative.parent_path().parent_path()!=rolling)return {};
    static constexpr struct { const char* folder; const char* series; const char* size; } names[]{
        {"01-BALL","BB-ISO15","25x52x15"},
        {"01-BALL","BB-ISO15-2Z","25x52x15"},
        {"01-BALL","BB-ISO15-2RS","25x52x15"},
        {"01-BALL","TB-ISO104","25x42x11"},
        {"02-CYLINDRICAL","CRB-ISO15-NU","25x52x15"},
        {"03-NEEDLE","NR-ISO3030-K","25x30x17"},
        {"04-TAPERED","TRB-ISO355","25x52x16.25"},
        {"05-SPHERICAL","SRB-ISO15","30x62x20"}
    };
    for(const auto& [folder,series,size]:names)
        if(relative.parent_path().filename()==folder&&
           relative.filename()==std::string(series)+"-D"+size+"-generated.prtz")
            return relative.parent_path()/(std::string(series)+"-generated.prtz");
    return {};
}

// Only resolve missing references under a recognizable former factory root.
// The ordinary source loaders still have to check document and Family identity.
inline void resolve_legacy_library_path(std::filesystem::path& path,
                                        const std::filesystem::path& owner) {
    namespace fs=std::filesystem;
    if(path.empty())return;
    static const auto lib=fs::path("lib").native();
    if(path.native().find(lib)==fs::path::string_type::npos)return;
    const auto full=path.is_absolute()?path:(fs::absolute(owner).parent_path()/path).lexically_normal();
    for(auto root=full.parent_path();root.has_relative_path();root=root.parent_path()) {
        const auto parent=root.parent_path();
        if(parent.filename()!="lib"||parent.parent_path().filename()!="config")continue;
        fs::path current;
        fs::path candidate;
        const auto name=root.filename();
        if(name=="01-SHEETMETAL"||name=="02-NATIVE")current=parent/"01-ZIMA-CAD"/name;
        else if(name=="04-CAM")current=parent/"01-ZIMA-CAD"/"03-CAM";
        else if(name=="02-ENGINEERING-TABLES") {
            static const auto rolling=fs::path("02-ROLLING").native();
            if(full.native().find(rolling)==fs::path::string_type::npos)return;
            const auto renamed=renamed_rolling_bearing(full.lexically_relative(root));
            if(renamed.empty())return;
            candidate=root/renamed;
        }
        else if(name=="03-ENGINEERING-TABLES")current=parent/"02-ENGINEERING-TABLES";
        else if(name=="05-MANUFACTURERS")current=parent/"03-MANUFACTURERS";
        else return;
        std::error_code ec;
        if(fs::symlink_status(native_file_io_path(full),ec).type()!=fs::file_type::not_found ||
           !fs::is_regular_file(parent.parent_path()/"config.ini",ec))return;
        if(candidate.empty())candidate=current/full.lexically_relative(root);
        if(fs::is_regular_file(native_file_io_path(candidate),ec))
            path=path.is_absolute()?candidate:candidate.lexically_relative(fs::absolute(owner).parent_path());
        return;
    }
}
} // namespace zima::document
