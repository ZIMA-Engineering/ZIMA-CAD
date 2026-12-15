#pragma once
#include <zima/document/file_path.hpp>

namespace zima::document {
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
        const auto name=root.filename();
        if(name=="01-SHEETMETAL"||name=="02-NATIVE")current=parent/"01-ZIMA-CAD"/name;
        else if(name=="04-CAM")current=parent/"01-ZIMA-CAD"/"03-CAM";
        else if(name=="03-ENGINEERING-TABLES")current=parent/"02-ENGINEERING-TABLES";
        else if(name=="05-MANUFACTURERS")current=parent/"03-MANUFACTURERS";
        else return;
        std::error_code ec;
        if(fs::symlink_status(native_file_io_path(full),ec).type()!=fs::file_type::not_found ||
           !fs::is_regular_file(parent.parent_path()/"config.ini",ec))return;
        const auto candidate=current/full.lexically_relative(root);
        if(fs::is_regular_file(native_file_io_path(candidate),ec))
            path=path.is_absolute()?candidate:candidate.lexically_relative(fs::absolute(owner).parent_path());
        return;
    }
}
} // namespace zima::document
