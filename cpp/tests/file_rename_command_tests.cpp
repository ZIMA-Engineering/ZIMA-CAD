#include "profile_solid_fixture.hpp"
#include <zima/workspace/file_rename_operations.hpp>
#include <zima/workspace/rename_pattern.hpp>
#include <zima/command_host/host.hpp>
#include <zima/document/file_path.hpp>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
using namespace zima;
namespace fs = std::filesystem;
namespace {
void require(bool value, const char* text) { if (!value) throw std::runtime_error(text); }
std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary); require(static_cast<bool>(file), "Cannot read native fixture");
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
void write(const fs::path& path, const std::string& bytes) {
    std::ofstream file(path, std::ios::binary); file << bytes; require(static_cast<bool>(file), "Cannot write fixture");
}
template<class Action> void rejects(Action action, const char* code) {
    try { action(); }
    catch (const workspace::FileRenameError& error) { require(error.code == code, "Wrong rename rejection"); return; }
    throw std::runtime_error("Invalid rename accepted");
}
struct Fixture {
    fs::path root, source, target, companion, renamed_companion, assembly_file, closed_file, work;
    workspace::Workspace live;
    document::PartDocument part;
    assembly::AssemblyDocument group;
    drawing::DrawingDocument drawing;
    std::map<fs::path, std::string> original;
    const kernel::BodyResult* cached{};
    Fixture(const fs::path& path, const document::PartDocument& input, const std::vector<kernel::BodyResult>& boundaries)
        : root(path), work(path / "work"), part(input) {
        fs::create_directories(root / "source"); fs::create_directories(work / "nested"); fs::create_directories(root / "outside");
        source = root / "source" / fs::path(u8"díl.prtz"); target = root / "source" / fs::path(u8"nový díl.prtz");
        companion = source; companion.replace_extension(".drwz");
        renamed_companion = target; renamed_companion.replace_extension(".drwz");
        assembly_file = root / "outside" / "open.asmz"; closed_file = work / "nested" / "closed.asmz";
        part.save(source, boundaries);
        // Current saves no longer generate a numbered legacy archive.
        auto legacy=source;legacy+=".1";fs::copy_file(source,legacy);
        group = assembly::AssemblyDocument::create_default();
        group.components.push_back(assembly::AssemblyDocument::create_part_occurrence("saved component", part.document_id, source, boundaries.back()));
        group.components.push_back(assembly::AssemblyDocument::create_part_occurrence("second occurrence", part.document_id, source, boundaries.back()));
        group.save(assembly_file);
        auto closed = assembly::AssemblyDocument::create_default();
        closed.components.push_back(assembly::AssemblyDocument::create_part_occurrence("closed component", part.document_id, source, boundaries.back()));
        closed.save(closed_file);
        drawing = drawing::DrawingDocument::create_default();
        drawing.source_document_id = part.document_id; drawing.source_path = source; drawing.source_name = part.name;
        drawing.sheets.front().views.push_back(drawing::DrawingDocument::create_view(part.document_id, source, boundaries.back().mesh));
        drawing::BomRow row; row.item_number = 1; row.source_document_id = part.document_id;
        row.source_path = source; row.name = "saved row"; row.file_stem = document::path_to_utf8(source.stem());
        row.designation = part.document_id + "|" + document::path_to_utf8(source);
        drawing.sheets.front().bom_rows.push_back(row);
        row.item_number = 2; row.designation = "Original drawing designation";
        drawing.sheets.front().bom_rows.push_back(row); drawing.save(companion);
        for (const auto& file : {source, companion, assembly_file, closed_file}) original[file] = read(file);
        live.add_part(part, boundaries, source); live.add_assembly(group, assembly_file); live.add_drawing(drawing, companion);
        auto edited = part; edited.user_parameters["LIVE_ONLY"] = "one";
        live.open_part(part.document_id)->session.commit(edited, boundaries);
        edited.user_parameters["LIVE_ONLY"] = "two"; live.open_part(part.document_id)->session.commit(edited, boundaries);
        require(live.open_part(part.document_id)->session.undo(), "Part Undo fixture failed");
        auto edited_group = group; edited_group.components[0].name = "live component";
        live.open_assembly(group.document_id)->session.commit(edited_group);
        auto edited_drawing = drawing; edited_drawing.sheets.front().bom_rows[0].name = "live row";
        live.open_drawing(drawing.document_id)->commit(edited_drawing);
        live.display_top_level(group.document_id);
        require(live.activate_occurrence(group.document_id, {{group.components[0].occurrence_id}}).has_value(), "No occurrence context");
        live.refresh_source_geometry();
        cached = &live.open_part(part.document_id)->session.calculated_boundaries().back();
    }
    workspace::FileRenameJob job() {
        return workspace::prepare_document_file_rename(live, part.document_id, document::path_to_utf8(target.filename()), work);
    }
    void unchanged() const {
        for (const auto& [path, bytes] : original) require(read(path) == bytes, "Failed rename changed original bytes");
        require(!fs::exists(target) && live.open_part(part.document_id)->path == source &&
            live.open_part(part.document_id)->session.document().name == part.name &&
            cached == &live.open_part(part.document_id)->session.calculated_boundaries().back(),
            ("Failed rename changed native path, metadata or cached body: " + root.filename().string()).c_str());
    }
    void clean_staging() const {
        for (const auto& entry : fs::recursive_directory_iterator(root))
            require(!document::path_to_utf8(entry.path().filename()).starts_with(".zima-rename-"), "Owned staging was not cleaned");
    }
};
}
int main() {
    try {
        auto part = document::PartDocument::create_default(); part.name = "Source";
        part.history.push_back(zima::test::rectangular_feature(part));
        kernel::OcctKernel kernel; const auto boundaries = kernel.evaluate_history(part.kernel_operations());
        require(!boundaries.empty() && boundaries.back().volume > 0, "No calculated rename fixture");
        const auto root = fs::canonical(fs::temp_directory_path()) / ("zima-native-rename-" + part.document_id);
        fs::create_directory(root);
        {
            using Field=workspace::RenameField;
            using Mode=Field::Mode;
            using workspace::renamed_stem;
            const Field head{7,2,Mode::Text,U"02"}, tail{12,4,Mode::Sequence,{},7,3};
            require(renamed_stem(U"ZE0026-0100-0001",{head},0)==U"ZE0026-0200-0001" &&
                renamed_stem(U"ZE0026-0100-0002",{head},1)==U"ZE0026-0200-0002" &&
                renamed_stem(U"ZE0026-0100-0002",{tail,head,{0,2,Mode::Text,U"CAD"}},1)==U"CAD0026-0200-0010" &&
                renamed_stem(U"Č🚗007",{{2,3,Mode::Offset,{},-1}},0)==U"Č🚗006","Incorrect positional change");
            require(!renamed_stem(U"99",{{0,2,Mode::Offset,{},1}},0) &&
                !renamed_stem(U"A5",{{0,2,Mode::Sequence,{},0}},0) &&
                !renamed_stem(U"ZE0026-0100",{head,head},0) && !renamed_stem(U"short",{head},0),
                "Out of range, overlapping or nonnumeric field accepted");
        }
        const auto writable=[](const fs::path&){return true;};
        {
            Fixture f(root / "batch",part,boundaries);
            const auto archive=f.root / "0000-index" / "backup" / "previous" / "part.prtz";
            fs::create_directories(archive.parent_path());
            fs::copy_file(f.source,archive);
            const auto new_group=f.assembly_file.parent_path() / "new.asmz";
            {
                auto job=workspace::prepare_batch_file_rename(f.live,{f.root,
                    {{f.source,f.target},{f.companion,f.renamed_companion},{f.assembly_file,new_group}},writable});
                job.inspect();
                require(job.preview().size()==4,"Closed assembly missing in preview");
                f.unchanged(); f.clean_staging();
                job.stage();
                require(job.commit(f.live).ok(),"Batch failed");
            }
            f.clean_staging();
            const auto reopened=assembly::AssemblyDocument::load(f.closed_file,{},false);
            const auto drawing=drawing::DrawingDocument::load(f.renamed_companion);
            require(reopened.components.front().source_path==f.target &&
                assembly::AssemblyDocument::load(new_group,{},false).components[1].source_path==f.target &&
                drawing.source_path==f.target && drawing.sheets[0].views[0].source_path==f.target &&
                drawing.sheets[0].bom_rows[0].source_path==f.target &&
                drawing.sheets[0].bom_rows[0].designation==part.document_id+"|"+document::path_to_utf8(f.target) &&
                drawing.sheets[0].bom_rows[1].designation=="Original drawing designation" &&
                read(archive)==f.original.at(f.source),"Batch did not preserve saved relationships");
            auto* active=f.live.open_part(part.document_id);
            require(active->path==f.target && active->session.redo() &&
                active->session.document().user_parameters.at("LIVE_ONLY")=="two" &&
                f.live.open_assembly(f.group.document_id)->path==new_group &&
                f.live.open_drawing(f.drawing.document_id)->document().source_path==f.target,
                "Batch lost open document edits");
        }
        {
            Fixture f(root / "reject-batch",part,boundaries);
            workspace::BatchRenameRequest req{f.root,{{f.source,f.target},{f.companion,f.renamed_companion}},writable};
            auto locked=req;locked.writable=[&](const auto& p){return p!=f.closed_file;};
            rejects([&]{workspace::prepare_batch_file_rename(f.live,locked).inspect();},"protected_dependency");
            auto unpaired=req;unpaired.files.pop_back();
            rejects([&]{workspace::prepare_batch_file_rename(f.live,unpaired).inspect();},"drawing_pair");
            auto job=workspace::prepare_batch_file_rename(f.live,req);
            job.inspect();
            write(f.work/"new.asmz","external");
            rejects([&]{job.stage();},"stale_file");
            f.unchanged();f.clean_staging();
        }
        {
            Fixture f(root / "batch-races",part,boundaries);
            workspace::BatchRenameRequest req{f.root,{{f.source,f.target},{f.companion,f.renamed_companion}},writable};
            {
                auto job=workspace::prepare_batch_file_rename(f.live,req);
                job.inspect();job.stage();
                write(f.target,"external");
                const auto result=job.commit(f.live);
                require(!result.ok()&&!result.changed&&read(f.target)=="external","Batch overwrote a late destination");
                fs::remove(f.target);
            }
            f.unchanged();f.clean_staging();
            fs::copy_file(f.source,f.work/"copy.prtz");
            rejects([&]{workspace::prepare_batch_file_rename(f.live,req).inspect();},"duplicate_document_identity");
            fs::remove(f.work/"copy.prtz");
            auto wrong=drawing::DrawingDocument::create_default();
            wrong.save(f.root/"source"/"orphan.drwz");
            req.files={{f.source,f.root/"source"/"orphan.prtz"},{f.companion,f.root/"source"/"orphan.drwz"}};
            rejects([&]{workspace::prepare_batch_file_rename(f.live,req).inspect();},"destination_exists");
            auto unrelated=assembly::AssemblyDocument::create_default();
            unrelated.save(f.root/"source"/"orphan.asmz");
            req.files={{f.root/"source"/"orphan.asmz",f.root/"source"/"target.asmz"},
                {f.root/"source"/"orphan.drwz",f.root/"source"/"target.drwz"}};
            rejects([&]{workspace::prepare_batch_file_rename(f.live,req).inspect();},"drawing_pair");
            f.unchanged();f.clean_staging();
        }
        {
            Fixture f(root / "permutation",part,boundaries);
            const auto a=f.root/"a.asmz",b=f.root/"b.asmz";
            auto first=assembly::AssemblyDocument::create_default(),second=assembly::AssemblyDocument::create_default();
            first.save(a);second.save(b);
            auto job=workspace::prepare_batch_file_rename(f.live,{f.root,{{a,b},{b,a}},writable});
            job.stage();
            require(job.commit(f.live).ok() && assembly::AssemblyDocument::load(a,{},false).document_id==second.document_id &&
                assembly::AssemblyDocument::load(b,{},false).document_id==first.document_id,"Swap overwrote a file");
        }
        {
            Fixture portable(root / "portable", part, boundaries);
            const auto moved = root / "moved-project";
            fs::create_directories(moved / "source"); fs::create_directories(moved / "outside");
            fs::copy_file(portable.source,moved / "source" / portable.source.filename());
            fs::copy_file(portable.assembly_file,moved / "outside" / portable.assembly_file.filename());
            const auto reopened=assembly::AssemblyDocument::load(moved / "outside" / portable.assembly_file.filename());
            require(reopened.components.front().source_path == moved / "source" / portable.source.filename() &&
                !reopened.components.front().source_missing,
                "Assembly source paths did not survive moving the project directory");
        }
        {
            Fixture fixture(root / "success", part, boundaries);
            auto parent=assembly::AssemblyDocument::create_default();const auto parent_id=parent.document_id;
            fixture.live.add_assembly(std::move(parent));
            static_cast<void>(fixture.live.insert_open_assembly(parent_id,fixture.group.document_id,"Subassembly"));
            static_cast<void>(fixture.live.insert_open_assembly(parent_id,fixture.group.document_id,"Repeated subassembly"));
            fixture.live.refresh_source_geometry();
            const auto occurrence = fixture.live.active_occurrence_path();
            const auto source_cache = fixture.live.open_part(part.document_id)->source_geometry;
            require(source_cache.has_value(), "No shared Part source cache in fixture");
            {
                auto job = fixture.job(); job.stage(); fixture.unchanged();
                const auto result = job.commit(fixture.live);
                require(result.ok() && result.changed && result.updated_files.size() == 3 &&
                    result.recovery_paths.empty() && !fs::exists(fixture.source) && !fs::exists(fixture.companion) &&
                    fs::exists(fixture.target) && fs::exists(fixture.renamed_companion), "Native rename transaction failed");
                auto archive = fixture.source; archive += ".1";
                require(read(archive)==fixture.original.at(fixture.source), "Rename changed a legacy archive");
                require(fixture.live.active_document_id() == part.document_id &&
                    fixture.live.displayed_document_id() == fixture.group.document_id &&
                    fixture.live.active_occurrence_path() == occurrence &&
                    fixture.cached == &fixture.live.open_part(part.document_id)->session.calculated_boundaries().back(),
                    "Rename changed activation, occurrence path or body cache");
                fixture.live.refresh_source_geometry();
                require(fixture.live.open_part(part.document_id)->source_geometry->shares_with(*source_cache),
                    "Metadata rename rebuilt the unchanged shared Part source cache");
                auto& session = fixture.live.open_part(part.document_id)->session;
                require(session.is_dirty() && session.can_undo() && session.can_redo() &&
                    session.document().name == document::path_to_utf8(fixture.target.stem()) &&
                    session.document().user_parameters.at("LIVE_ONLY") == "one", "Rename lost live Part state/history");
                require(session.undo() && !session.is_dirty() && session.document().name == document::path_to_utf8(fixture.target.stem()) &&
                    session.redo() && session.redo() && session.document().user_parameters.at("LIVE_ONLY") == "two", "Rename broke Part Undo/Redo");
                const auto* open_group = fixture.live.open_assembly(fixture.group.document_id);
                const auto* open_drawing = fixture.live.open_drawing(fixture.drawing.document_id);
                require(open_group->session.document().components[1].name==document::path_to_utf8(fixture.target.stem())&&
                    fixture.live.open_assembly(parent_id)->session.document().components[0].nested_snapshot[0].name==document::path_to_utf8(fixture.target.filename())&&
                    fixture.live.open_assembly(parent_id)->session.document().components[1].nested_snapshot[1].name==document::path_to_utf8(fixture.target.filename()),
                    "Rename missed repeated or nested occurrence names");
                auto* editable_group=fixture.live.open_assembly(fixture.group.document_id);
                require(editable_group->session.undo()&&editable_group->session.document().components[0].name==document::path_to_utf8(fixture.target.stem())&&
                    editable_group->session.redo(),"Undo restored an obsolete component source name");
                require(open_group->session.is_dirty() && open_group->session.document().components[0].name == document::path_to_utf8(fixture.target.stem()) &&
                    open_group->session.document().components[0].source_path == fixture.target &&
                    open_drawing->is_dirty() && open_drawing->path == fixture.renamed_companion &&
                    open_drawing->document().sheets.front().bom_rows[0].name == "live row" &&
                    open_drawing->document().sheets.front().bom_rows[0].designation == part.document_id+"|"+document::path_to_utf8(fixture.target) &&
                    open_drawing->document().sheets.front().bom_rows[1].designation == "Original drawing designation" &&
                    open_drawing->document().sheets.front().bom_rows[0].source_path == fixture.target,
                    "Rename saved/lost live Assembly/Drawing changes");
                const auto saved_part = document::PartDocument::load(fixture.target);
                const auto saved_group = assembly::AssemblyDocument::load(fixture.assembly_file);
                const auto saved_drawing = drawing::DrawingDocument::load(fixture.renamed_companion);
                const auto closed = assembly::AssemblyDocument::load(fixture.closed_file,{},false);
                require(saved_part.document_id == part.document_id && !saved_part.user_parameters.contains("LIVE_ONLY") &&
                    saved_group.components[0].name == document::path_to_utf8(fixture.target.stem()) && saved_group.components[0].source_path == fixture.target &&
                    saved_drawing.source_path == fixture.target && saved_drawing.sheets.front().bom_rows[0].name == "saved row" &&
                    saved_drawing.sheets.front().views[0].source_path == fixture.target &&
                    closed.components[0].source_path == fixture.source && read(fixture.closed_file) == fixture.original.at(fixture.closed_file),
                    "Disk dependency rename included unrelated live edits or changed closed references or missed open-file references");
                require(!job.commit(fixture.live).ok(), "Rename job could be published twice");
                auto group_companion=fixture.assembly_file;group_companion.replace_extension(".drwz");
                auto group_drawing=drawing::DrawingDocument::create_default();
                group_drawing.source_document_id=fixture.group.document_id;group_drawing.source_path=fixture.assembly_file;
                group_drawing.save(group_companion);
                auto rename_group=workspace::prepare_document_file_rename(fixture.live,fixture.group.document_id,"renamed assembly.asmz",fixture.work);
                rename_group.stage();const auto group_result=rename_group.commit(fixture.live);
                require(group_result.ok()&&group_result.changed,"Subassembly source rename failed");
                require(!fs::exists(group_companion)&&fs::exists(group_companion.parent_path()/"renamed assembly.drwz"),"Assembly did not rename its closed same-name Drawing");
                for(const auto& component:fixture.live.open_assembly(parent_id)->session.document().components)
                    require(component.name=="renamed assembly"&&component.source_document_id==fixture.group.document_id&&
                        component.source_path==fixture.assembly_file.parent_path()/"renamed assembly.asmz",
                        "Subassembly rename missed a repeated parent occurrence");
            }
            fixture.clean_staging();
        }
        {
            Fixture fixture(root / "validation", part, boundaries);
            for (const auto& name : {"", ".", "..", "../x.prtz", "x/y", "x\\y", "x.", "x "})
                rejects([&] { static_cast<void>(workspace::prepare_document_file_rename(fixture.live, part.document_id, name, fixture.work)); }, "invalid_filename");
            rejects([&] { static_cast<void>(workspace::prepare_document_file_rename(fixture.live, "missing", "new.prtz", fixture.work)); }, "document_not_found");
            rejects([&] { static_cast<void>(workspace::prepare_document_file_rename(fixture.live, part.document_id, "new.asmz", fixture.work)); }, "document_type_mismatch");
            const auto generation = fixture.live.open_part(part.document_id)->session.data_generation();
            auto same = workspace::prepare_document_file_rename(fixture.live, part.document_id, document::path_to_utf8(fixture.source.filename()), fixture.work);
            same.stage(); const auto result = same.commit(fixture.live);
            require(result.ok() && !result.changed && fixture.live.open_part(part.document_id)->session.data_generation() == generation, "Same-name rename changed the model");
            fixture.unchanged(); fixture.clean_staging();
        }
        {
            Fixture fixture(root / "invalid_dependency", part, boundaries);
            const auto invalid = fixture.assembly_file;
            const auto damaged = "not a native Assembly: " + part.document_id;
            write(invalid, damaged); fixture.original[invalid] = damaged;
            auto directory = fixture.work;
            command_host::Host host(fixture.live, kernel, directory);
            const auto result = host.execute({{"command","rename_file"},{"arguments",{{"name","new.prtz"}}}});
            require(!result.ok && result.code == "rename_rejected" && !host.change(),
                "Unreadable native dependency was silently skipped");
            fixture.unchanged(); fixture.clean_staging();
            require(read(invalid) == damaged, "Rename rewrote an unreadable dependency");
        }
        {
            Fixture fixture(root / "unrelated_document", part, boundaries);
            const auto unrelated = fixture.work / "nested" / "old-test.asmz";
            const std::string bytes = "[Document]\nformat_version=22\ntype=assembly\ndocument_id=unrelated-test\nsource=díl.prtz\n";
            write(unrelated, bytes);
            auto job = fixture.job(); job.stage();
            require(job.commit(fixture.live).ok(), "Unrelated unsupported file blocked native rename");
            require(read(unrelated) == bytes, "Rename changed an unrelated unsupported file");
        }
        for (const std::string kind : {"model", "file", "history_conflict"}) {
            Fixture fixture(root / kind, part, boundaries);
            if (kind == "history_conflict") {
                auto* state = fixture.live.open_assembly(fixture.group.document_id);
                auto wrong = state->session.document(); wrong.components[0].source_document_id = "wrong-source";
                state->session.commit(wrong); state->session.commit(fixture.group);
            }
            {
                auto job = fixture.job(); job.stage();
                if (kind == "model") {
                    auto* state = fixture.live.open_part(part.document_id);
                    auto changed = state->session.document(); changed.user_parameters["AFTER_STAGE"] = "changed";
                    state->session.commit(changed, boundaries);
                    fixture.cached = &state->session.calculated_boundaries().back();
                    require(job.commit(fixture.live).code == "stale_document" &&
                        state->session.document().user_parameters.at("AFTER_STAGE") == "changed",
                        "Changed live state accepted old rename or lost the newer user edit");
                } else if (kind == "file") {
                    write(fixture.source, fixture.original.at(fixture.source) + "changed");
                    require(job.commit(fixture.live).code == "stale_file", "Changed input accepted old rename");
                    write(fixture.source, fixture.original.at(fixture.source));
                } else {
                    bool denied = false;
                    try { static_cast<void>(job.commit(fixture.live)); }
                    catch (const std::invalid_argument&) { denied = true; }
                    require(denied, "Historical identity conflict was accepted");
                }
                fixture.unchanged();
            }
            fixture.clean_staging();
        }
#ifdef _WIN32
        for (const std::string kind : {"locked_source", "locked_dependency", "locked_stage"}) {
            Fixture fixture(root / kind, part, boundaries);
            {
                auto job = fixture.job(); job.stage();
                fs::path locked = kind == "locked_source" ? fixture.source : fixture.assembly_file;
                if (kind == "locked_stage") {
                    locked.clear();
                    for (const auto& entry : fs::recursive_directory_iterator(fixture.root))
                        if (entry.is_regular_file() && entry.path().filename() == fixture.target.filename() &&
                            entry.path().parent_path().filename() == "new") locked = entry.path();
                    require(!locked.empty(), "No staged native source was found");
                }
                const auto handle = CreateFileW(locked.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
                require(handle != INVALID_HANDLE_VALUE, "Cannot lock rename fixture");
                const auto result = job.commit(fixture.live);
                CloseHandle(handle);
                require(!result.ok() && result.code == "file_io_error" && result.recovery_paths.empty() && !result.changed,
                    "Locked rename input did not roll back cleanly");
                fixture.unchanged();
            }
            fixture.clean_staging();
        }
#endif

        {
            Fixture fixture(root / "host", part, boundaries);
            auto directory = fixture.work; bool editing = true; int io_calls = 0;
            command_host::Options options;
            options.interaction = [&] { command_host::Interaction state; state.editing = editing; return state; };
            options.run_io = [&](std::function<void()> task) { ++io_calls; task(); };
            command_host::Host host(fixture.live, kernel, directory, options);
            const auto request = commands::Json{{"command","rename_file"},{"arguments",{{"name",document::path_to_utf8(fixture.target.filename())}}}};
            require(host.execute(request).code == "editing_in_progress" && io_calls == 0, "Rename command interrupted Properties");
            editing = false;
            require(!host.execute({{"command","rename_file"},{"arguments",{{"name",5}}}}).ok && io_calls == 0,
                "Invalid rename argument entered the I/O phase");
            require(host.execute({{"command","rename_file"},{"arguments",{{"document","missing"},{"name","new.prtz"}}}}).code == "document_not_found",
                "Rename accepted a stale document ID");
            const auto result = host.execute(request);
            const auto json = commands::Json::parse(result.json().dump());
            require(result.ok && io_calls == 1 && host.change() && host.change()->kind == command_host::ChangeKind::Rename &&
                json.at("data").at("document") == part.document_id && json.at("data").at("changed") == true &&
                json.at("data").at("updated_paths").size() == 3 && fs::exists(fixture.target) && !fs::exists(fixture.source),
                "Typed rename command lost file effects, Unicode or presentation change");
        }
        {
            Fixture fixture(root / "io_reentry", part, boundaries);
            auto directory = fixture.work;
            command_host::Options options; options.run_io = [&](std::function<void()> task) {
                task();
                auto* state = fixture.live.open_part(part.document_id);
                auto changed = state->session.document(); changed.user_parameters["AFTER_IO"] = "preserved";
                state->session.commit(changed, boundaries);
                fixture.cached = &state->session.calculated_boundaries().back();
            };
            command_host::Host host(fixture.live, kernel, directory, options);
            const auto result = host.execute({{"command","rename_file"},{"arguments",{{"name","new.prtz"}}}});
            require(!result.ok && result.code == "stale_document" && !host.change() &&
                fixture.live.open_part(part.document_id)->session.document().user_parameters.at("AFTER_IO") == "preserved",
                "I/O event-loop reentry let rename overwrite a newer edit");
            fixture.unchanged(); fixture.clean_staging();
        }
        // The same-name Drawing follows the filename; unrelated pending owner edits survive.
        {
            Fixture fixture(root / "companion_owner", part, boundaries);
            auto* state = fixture.live.open_drawing(fixture.drawing.document_id);
            auto changed = state->document(); changed.source_document_id = "other-model";
            changed.source_path = fixture.root / "other.prtz"; state->commit(changed);
            {
                auto job = fixture.job(); job.stage(); const auto result = job.commit(fixture.live);
                require(result.ok() && !fs::exists(fixture.companion) && fs::exists(fixture.renamed_companion) &&
                    state->path == fixture.renamed_companion && state->document().source_document_id == "other-model" &&
                    state->document().sheets.front().views[0].source_path == fixture.target &&
                    drawing::DrawingDocument::load(fixture.renamed_companion).source_path == fixture.target,
                    "Companion filename overrode live ownership or saved unrelated owner edits");
            }
            fixture.clean_staging();
        }
        {
            const auto folder=root/"skeleton";fs::create_directory(folder);
            const auto source=folder/"design_skeleton.prtz", target=folder/"renamed_skeleton.prtz";
            part.save(source,boundaries);
            auto owner=assembly::AssemblyDocument::create_default();
            owner.components.push_back(assembly::AssemblyDocument::create_part_occurrence("Internal alias",part.document_id,source,boundaries.back()));
            owner.save(folder/"owner.asmz");
            auto drawing=drawing::DrawingDocument::create_default();
            drawing.source_document_id=part.document_id;drawing.source_path=source;drawing.source_name=part.name;
            drawing.save(folder/"design_skeleton.drwz");
            workspace::Workspace live;
            live.add_part(part,boundaries,source);live.add_assembly(owner,folder/"owner.asmz");live.add_drawing(drawing,folder/"design_skeleton.drwz");
            auto job=workspace::prepare_document_file_rename(live,part.document_id,"renamed.prtz",folder);
            job.stage();const auto result=job.commit(live);
            require(result.ok()&&fs::exists(target)&&!fs::exists(source)&&fs::exists(folder/"renamed_skeleton.drwz"),
                "Skeleton rename did not preserve its suffix and Drawing companion");
            require(live.open_assembly(owner.document_id)->session.document().components.front().source_path==target&&
                live.open_drawing(drawing.document_id)->document().source_path==target&&
                live.open_drawing(drawing.document_id)->path==folder/"renamed_skeleton.drwz",
                "Skeleton rename left stale Assembly or Drawing references");
        }
        {
            Fixture fixture(root / "drawing-only", part, boundaries);
            const auto closed_bytes=read(fixture.closed_file);
            auto job=workspace::prepare_document_file_rename(fixture.live,fixture.drawing.document_id,"drawing-only.drwz",fixture.work);
            job.stage();require(job.commit(fixture.live).ok(),"Drawing/model rename failed");
            const auto destination=fixture.companion.parent_path()/"drawing-only.drwz";
            const auto model=fixture.source.parent_path()/"drawing-only.prtz";
            require(fs::exists(destination)&&!fs::exists(fixture.companion)&&fs::exists(model)&&!fs::exists(fixture.source)&&read(fixture.closed_file)==closed_bytes,
                "Drawing rename did not rename its Part or rewrote a closed dependency");
            const auto saved=drawing::DrawingDocument::load(destination);
            require(saved.document_id==fixture.drawing.document_id&&saved.source_document_id==part.document_id&&saved.source_path==model&&
                fixture.live.open_drawing(saved.document_id)->path==destination&&fixture.live.open_part(part.document_id)->path==model&&
                fixture.cached==&fixture.live.open_part(part.document_id)->session.calculated_boundaries().back()&&
                fixture.live.open_part(part.document_id)->session.document().user_parameters.at("LIVE_ONLY")=="one",
                "Drawing rename lost source identity, unsaved edits, cache or tab path");
            for(const auto& component:fixture.live.open_assembly(fixture.group.document_id)->session.document().components)
                require(component.source_path==model&&component.name=="drawing-only","Drawing rename missed open Assembly occurrences");
            require(fixture.live.open_part(part.document_id)->session.undo()&&fixture.live.open_part(part.document_id)->session.redo()&&
                fixture.live.open_part(part.document_id)->session.document().name=="drawing-only","Model Undo restored its old file name");
        }
        {
            Fixture fixture(root / "drawing-assembly",part,boundaries);
            auto* state=fixture.live.open_drawing(fixture.drawing.document_id);auto drawing=state->document();
            drawing.source_document_id=fixture.group.document_id;drawing.source_path=fixture.assembly_file;state->commit(drawing);
            auto parent=assembly::AssemblyDocument::create_default();
            const auto occurrence=assembly::AssemblyDocument::create_assembly_occurrence("Child",fixture.group.document_id,fixture.assembly_file,fixture.group);
            parent.components={occurrence};const auto parent_path=fixture.root/"parent.asmz";parent.save(parent_path);fixture.live.add_assembly(parent,parent_path);
            state=fixture.live.open_drawing(fixture.drawing.document_id);
            auto job=workspace::prepare_document_file_rename(fixture.live,fixture.drawing.document_id,"renamed-group.drwz",fixture.work);
            job.stage();require(job.commit(fixture.live).ok(),"Drawing did not rename its Assembly source");
            const auto target=fixture.assembly_file.parent_path()/"renamed-group.asmz";
            require(!fs::exists(fixture.assembly_file)&&fs::exists(target)&&read(fixture.source)==fixture.original.at(fixture.source)&&
                fixture.live.open_assembly(parent.document_id)->session.document().components.front().source_path==target&&
                state->document().source_path==target&&state->document().sheets.front().views.front().source_path==fixture.source,
                "Assembly Drawing rename changed an unrelated view source or missed its parent Assembly");
        }
        {
            Fixture fixture(root/"drawing-collision",part,boundaries);write(fixture.target,"occupied");
            rejects([&]{static_cast<void>(workspace::prepare_document_file_rename(fixture.live,fixture.drawing.document_id,
                document::path_to_utf8(fixture.renamed_companion.filename()),fixture.work));},"destination_exists");
            for(const auto& [path,bytes]:fixture.original)require(read(path)==bytes,"Rejected paired rename changed an original");
        }
        {
            Fixture fixture(root/"drawing-closed-model",part,boundaries);
            require(fixture.live.remove(part.document_id),"Cannot close the primary model fixture");
            auto job=workspace::prepare_document_file_rename(fixture.live,fixture.drawing.document_id,"closed-model.drwz",fixture.work);
            job.stage();require(job.commit(fixture.live).ok(),"Drawing rename requires an already-open model tab");
            const auto model=fixture.source.parent_path()/"closed-model.prtz";
            require(fs::exists(model)&&!fs::exists(fixture.source)&&
                fixture.live.open_assembly(fixture.group.document_id)->session.document().components.front().source_path==model,
                "Closed primary model rename missed open Assembly references");
        }
        {
            const auto folder=root/"blank-drawing";fs::create_directory(folder);
            auto drawing=drawing::DrawingDocument::create_default();const auto source=folder/"blank.drwz";drawing.save(source);
            workspace::Workspace live;live.add_drawing(drawing,source);
            auto job=workspace::prepare_document_file_rename(live,drawing.document_id,"renamed.drwz",folder);job.stage();
            require(job.commit(live).ok()&&fs::exists(folder/"renamed.drwz"),"Drawing without a primary model cannot be renamed");
        }
        {
            const auto folder=root/"case-only";fs::create_directory(folder);
            const auto source=folder/"part.prtz",target=folder/"PART.prtz";
            part.save(source,boundaries);workspace::Workspace live;live.add_part(part,boundaries,source);
            auto job=workspace::prepare_document_file_rename(live,part.document_id,"PART.prtz",folder);
            job.stage();require(job.commit(live).ok(),"Case-only filename rename failed");
            require(live.open_part(part.document_id)->path==target&&document::PartDocument::load(target).name=="PART","Case-only rename lost native name or path");
            bool exact=false;for(const auto& entry:fs::directory_iterator(folder))exact|=entry.path().filename()=="PART.prtz";
            require(exact,"Filesystem retained the old filename case");
        }
        require(fs::canonical(root).parent_path() == fs::canonical(fs::temp_directory_path()), "Unsafe fixture cleanup");
        fs::remove_all(root);
        std::cout << "Native rename, saved/live dependencies, staging, rollback and cache/history passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
