// SPDX-License-Identifier: GPL-3.0-or-later
#include "aiaccess.h"
#include <QSet>
#include <vector>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace CadAi {
namespace {
namespace fs = std::filesystem;
fs::path pathOf(const QJsonValue& value) {
    return fs::u8path(value.toString().toStdString());
}

bool safeName(const fs::path& component) {
    const auto& text = component.native();
    if (text.empty() || component == ".." || text.find(fs::path::value_type{}) != text.npos) return false;
#ifdef Q_OS_WIN
    // Reject device aliases, alternate streams and Win32 path normalization.
    if (text.find_first_of(L":*?\"<>|") != text.npos || text.back() == L'.' || text.back() == L' ') return false;
    const auto base = QString::fromStdWString(text).section('.', 0, 0).trimmed().toUpper();
    if (base == "CON" || base == "PRN" || base == "AUX" || base == "NUL" ||
        base == "CONIN$" || base == "CONOUT$" ||
        ((base.startsWith("COM") || base.startsWith("LPT")) && base.size() == 4 &&
         QStringLiteral("0123456789¹²³").contains(base.back()))) return false;
#endif
    return true;
}

bool atOrBelow(const fs::path& path, const fs::path& parent) {
    auto part = path.begin();
    for (const auto& segment : parent) {
        if (segment.empty()) continue;
        if (part == path.end()) return false;
#ifdef Q_OS_WIN
        if (CompareStringOrdinal(part->c_str(), -1, segment.c_str(), -1, TRUE) != CSTR_EQUAL) return false;
#else
        if (*part != segment) return false;
#endif
        ++part;
    }
    return true;
}

bool inside(const fs::path& directory, const fs::path& root, const fs::path& target,
            const std::vector<fs::path>& protectedPaths) {
    if (target.empty() || !target.has_filename() || (target.has_root_name() && !target.is_absolute())) return false;
    const auto absolute = target.is_absolute() ? target : directory / target;
    for (const auto& part : absolute.relative_path())
        if (part != "." && !safeName(part)) return false;
    const auto normalized = absolute.lexically_normal();
    const auto relative = normalized.lexically_relative(directory);
    if (relative.empty() || relative == "." || *relative.begin() == "..") return false;
    std::error_code ec;
    if (fs::canonical(directory, ec) != root || ec) return false;
    // Check both the configured spelling and the resolved path, including
    // a working directory that is itself a link into a catalogue.
    const auto resolved = fs::weakly_canonical(normalized);
    if (!atOrBelow(resolved, root)) return false;
    for (const auto& catalog : protectedPaths)
        if (atOrBelow(normalized, catalog) || atOrBelow(resolved, catalog)) return false;
    auto path = directory;
    for (const auto& part : relative) {
        path /= part;
#ifdef Q_OS_WIN
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            const auto code = GetLastError();
            if (code != ERROR_FILE_NOT_FOUND && code != ERROR_PATH_NOT_FOUND) return false;
        } else if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#endif
        const auto status = fs::symlink_status(path, ec);
        if (status.type() == fs::file_type::not_found) return true;
        if (ec || fs::is_symlink(status)) return false;
        if (path == normalized)
            return fs::is_regular_file(status) && fs::hard_link_count(path, ec) == 1 && !ec;
        if (!fs::is_directory(status)) return false;
    }
    return false;
}
}

CommandSession::WriteCheck workingDirectoryCheck(const QJsonObject& snapshot) {
    try {
        const auto cad = snapshot["cad"].toObject();
        if (cad["working_directory"] != snapshot["currentDirectory"]) return {};
        const auto directory = pathOf(snapshot["currentDirectory"]).lexically_normal();
        if (!directory.is_absolute() || !fs::is_directory(directory)) return {};
        const auto root = fs::canonical(directory);
        if (root == root.root_path()) return {};
        if (!snapshot["protectedDirectories"].isArray()) return {};
        std::vector<fs::path> protectedPaths;
        for (const auto& entry : snapshot["protectedDirectories"].toArray()) {
            const auto catalog = pathOf(entry).lexically_normal();
            if (!catalog.is_absolute()) return {};
            protectedPaths.push_back(catalog);
            const auto resolved = fs::weakly_canonical(catalog);
            if (resolved != catalog) protectedPaths.push_back(resolved);
        }
        return [directory,root,protectedPaths=std::move(protectedPaths)](const fs::path& target) {
            try {
                auto temporary = target;
                temporary += ".tmp";
                return inside(directory,root,target,protectedPaths) && inside(directory,root,temporary,protectedPaths);
            } catch (const std::exception&) { return false; }
        };
    } catch (const std::exception&) { return {}; }
}

bool allowsWorkspaceCommand(const QJsonObject& request, const QJsonObject& snapshot,
                            const CommandSession::WriteCheck& check) {
    // Opt in exact commands. New write routes and multi-document edits
    // (title write-back, grouped appearance history, file renames) stay closed
    // until their complete set of targets can be checked.
    static const QSet<QString> edits{
        "assembly.cut.move", "assembly.cut.remove",
        "assembly.cut.suppress", "bend.create", "bend.set", "bend_back.create", "bend_back.set",
        "body.activate", "body.boolean.create", "body.boolean.set", "body.create", "body.cursor",
        "body.link", "body.reference.set", "body.scale", "body.set", "body.suppress",
        "body_properties.create", "body_properties.delete", "body_properties.set", "chamfer.create",
        "chamfer.set", "component.insert", "component.remove", "component.replace", "component.set",
        "construction.create", "construction.delete", "construction.reference.set", "construction.set",
        "dimension.layout.set", "document.family.open", "document.family.set", "document.material.load",
        "document.material.set", "document.parameters.set", "document.relations.set",
        "document.settings.set", "drawing.annotation.set", "drawing.annotation.show_erase",
        "drawing.balloon.create", "drawing.balloon.delete", "drawing.balloon.erase_all",
        "drawing.balloon.set", "drawing.balloon.show_all", "drawing.dimension.create",
        "drawing.dimension.delete", "drawing.dimension.extend", "drawing.dimension.set",
        "drawing.frame.clear", "drawing.frame.load", "drawing.sheet.create", "drawing.sheet.delete",
        "drawing.sheet.set", "drawing.title_block.clear", "drawing.title_block.load",
        "drawing.view.create", "drawing.view.delete", "drawing.view.hatch.set",
        "drawing.view.labels.set", "drawing.view.set", "drill_point.create", "drill_point.set",
        "edge_treatment.remove", "feature.create", "feature.set", "feature.sketch.edit",
        "fillet.create", "fillet.set", "fit", "flat.create", "flat.set", "helical.create",
        "helical.reference.set", "helical.set", "history.cursor", "history.delete", "history.move",
        "history.suppress", "hole.component.remove", "hole.create", "hole.reference.set", "hole.set",
        "holes.create", "holes.set", "import.reference.set", "import.set", "measurement.create",
        "measurement.delete", "measurement.set", "mirror.create", "mirror.set",
        "opening.component.remove", "opening.create", "opening.reference.set", "opening.set",
        "pattern.create", "pattern.set", "placement.reference.remove", "placement.reference.set",
        "placement.set", "undo", "redo", "regenerate", "restore_shape.create", "restore_shape.set", "save",
        "section.activate", "section.create", "section.delete", "section.reference.set", "section.set",
        "section.sketch.edit", "shaft_thread.create", "shaft_thread.set", "sheet_cut.create",
        "sheet_cut.reference.set", "sheet_cut.set", "sheet_cut.sketch.edit", "sheet_revolution.create",
        "sheet_revolution.reference.set", "sheet_revolution.set", "sheet_revolution.sketch.edit",
        "shell.create", "shell.set", "sketch.arc.create", "sketch.bspline.create", "sketch.bspline.set",
        "sketch.circle.create", "sketch.common_tangent.create", "sketch.constraint.create",
        "sketch.constraint.delete", "sketch.corner_fillet.create", "sketch.create",
        "sketch.curve.retain", "sketch.delete", "sketch.dimension.create", "sketch.dimension.delete",
        "sketch.dimension.set", "sketch.edit", "sketch.ellipse.create", "sketch.elliptical_arc.create",
        "sketch.geometry.construction", "sketch.geometry.delete", "sketch.mirror",
        "sketch.offset.create", "sketch.offset.free", "sketch.offset.set",
        "sketch.oriented_rectangle.create", "sketch.point.create", "sketch.point.delete",
        "sketch.point.fixed", "sketch.point.move", "sketch.polygon.create", "sketch.rectangle.create",
        "sketch.reference.create", "sketch.reference.delete", "sketch.reference.project",
        "sketch.reference.refresh", "sketch.reference.replace", "sketch.reference.set",
        "sketch.segment.centerline", "sketch.segment.create", "sketch.set", "sketch.solve",
        "sketch.tangent_arc.create", "sketch.text.create", "sketch.text.set",
        "sketch.three_point_arc.create", "sketch.translate", "sketch.trim", "straighten.create",
        "straighten.set", "surface_shell.create", "surface_shell.set", "sweep2d.create",
        "sweep2d.reference.set", "sweep2d.set", "sweep3d.create", "sweep3d.reference.set",
        "sweep3d.set", "tree.rename", "twisted_sheet.create", "twisted_sheet.set", "unbend.create",
        "unbend.set", "value_lock.set", "view.named.delete", "view.named.set",
    };
    static const QSet<QString> navigate{
        "activate", "open", "component.open", "component.activate", "component.deactivate"
    };
    static const QSet<QString> outputs{
        "save_as", "export.view", "export.image", "export.pdf", "export.dxf", "export.iges",
        "export.step", "export.stl"
    };
    static const QSet<QString> imports{"import.step", "import.iges", "import.stl", "import.dxf"};
    const auto command = request["command"].toString();
    const auto args = request["arguments"].toObject();
    if (navigate.contains(command)) return true;
    if (!check) return false;
    try {
        if (command == "new") {
            const auto leaf = pathOf(args["name"]);
            // Host repeats the destination check after applying naming rules.
            return leaf == leaf.filename() && safeName(leaf) && leaf != "." && check(leaf);
        }
        const auto active = publicContext(snapshot)["activeDocument"].toObject();
        if (active.isEmpty() || (args.contains("document") && args["document"] != active["id"])) return false;
        if (outputs.contains(command)) return check(pathOf(args["path"]));
        const auto path = pathOf(active["path"]);
        if (!path.is_absolute() || !check(path)) return false;
        if (imports.contains(command)) {
            if (active["type"] != "assembly") return !args.contains("output_directory");
            // New output directory only. The importer refuses existing ones.
            return check(pathOf(args["output_directory"]));
        }
        return edits.contains(command);
    } catch (const std::exception&) { return false; }
}
}
