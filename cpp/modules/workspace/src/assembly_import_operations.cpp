#include <zima/workspace/import_job.hpp>
#include <zima/workspace/assembly_import_operations.hpp>
#include <zima/assembly/scene_composition.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/interchange/neu.hpp>
#include <zima/interchange/freecad.hpp>
#include <zima/interchange/solidworks.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/precision.hpp>
#include <set>
#include <algorithm>
#include <cctype>
#include <type_traits>

namespace zima::workspace {
namespace {
void import_parameters(document::PartDocument& doc,const document::PartDocument& defaults) {
    doc.user_parameters=defaults.user_parameters;
    doc.user_parameter_order=defaults.user_parameter_order;
    doc.user_parameter_labels=defaults.user_parameter_labels;
    doc.user_parameter_values=defaults.user_parameter_values;
    doc.relations=defaults.relations;
    // These describe the imported product, not the start document. STEP's
    // product name is available; material/stock/standard are not extracted by
    // the current importer and must not masquerade as verified source data.
    for(const auto* key:{"name","standard","stock","material","mass"}) {
        if(!doc.user_parameters.contains(key)&&!doc.user_parameter_values.contains(key))continue;
        const std::string value=std::string_view(key)=="name"?doc.name:std::string{};
        doc.user_parameters[key]=value;
        doc.user_parameter_values[key]={{"",value}};
    }
    doc.physical_parameters.clear();
    doc.physical_parameter_units.clear();
    doc.material_parameter_descriptions.clear();
}
struct ImportDirectory {
    std::filesystem::path path;
    std::vector<std::filesystem::path> files;
    std::map<std::filesystem::path,std::filesystem::path> stages;
    std::vector<std::filesystem::path> published;
    bool keep{};
    bool created{};
    ImportDirectory(const std::filesystem::path& requested,const std::filesystem::path& base) {
        if(!requested.empty()) {
            path=std::filesystem::absolute(requested).lexically_normal();
            if(!std::filesystem::is_directory(path.parent_path()))
                throw ImportOperationError("invalid_directory","The import destination parent directory does not exist.");
            if(!std::filesystem::create_directory(path))
                throw ImportOperationError("file_exists","Assembly import requires a new destination directory.");
            created=true;
        } else {
            if(!std::filesystem::is_directory(base))
                throw ImportOperationError("invalid_directory","The import destination parent directory does not exist.");
            path=std::filesystem::absolute(base).lexically_normal();
        }
    }
    ImportDirectory(const ImportDirectory&)=delete;
    ~ImportDirectory() {
        std::error_code error;
        if(!keep)for(const auto& file:published)std::filesystem::remove(file,error);
        for(const auto& file:files)std::filesystem::remove(file,error);
        if(created&&!keep)std::filesystem::remove(path,error); // Never remove a pre-existing directory.
    }
    void track(const std::filesystem::path& file) {
        if(file.lexically_normal().parent_path()!=path)
            throw ImportOperationError("invalid_destination","An imported native file escaped its destination directory.");
        const auto temporary=path/(".zima-import-"+kernel::make_stable_id()+".tmp");
        stages.emplace(file,temporary);
        files.push_back(temporary);files.push_back(temporary);files.back()+=".tmp";
    }
    void publish() {
        // Never overwrite a file created in another tab during calculation or I/O.
        published.reserve(stages.size());
        for(const auto& [target,stage]:stages) {
            std::error_code error;
            std::filesystem::create_hard_link(stage,target,error);
            if(error)std::filesystem::copy_file(stage,target);
            published.push_back(target);
        }
    }
};
}
AssemblyImportReport import_assembly(Workspace& live,const std::string& owner,
    const std::filesystem::path& source,const AssemblyImportOptions& options,
    const std::function<void(std::function<void()>)>& runner) {
    auto job=prepare_assembly_import(live,owner,source,options);
    if(runner)runner(std::move(job.calculate));else job.calculate();
    job.prepare_write(live);
    if(runner)runner(std::move(job.write));else job.write();
    return job.commit(live);
}

ImportJob<AssemblyImportReport> prepare_assembly_import(const Workspace& live,std::string owner,
        const std::filesystem::path& source,const AssemblyImportOptions& options) {
    const auto* target=live.open_assembly(owner);
    if(!target)throw ImportOperationError("unsupported_document","This import requires an open Assembly.");
    const auto format=interchange::format_from_path(source);
    if(format!=interchange::Format::Step &&
       format!=interchange::Format::Iges &&
       format!=interchange::Format::Neu &&
       format != interchange::Format::SolidWorks &&
       format!=interchange::Format::FreeCad &&
       format!=interchange::Format::Stl &&
       format!=interchange::Format::Dxf)
        throw ImportOperationError("unsupported_format",
            "Assembly import supports STEP, IGES, STL, DXF, NEU, FreeCAD and SolidWorks.");
    if(!std::filesystem::is_regular_file(source))
        throw ImportOperationError("file_not_found","The import source file does not exist.");
    if(!options.geometry.sketch_id.empty())
        throw ImportOperationError("invalid_arguments","Assembly file import creates a new component; it cannot append to an existing Sketch.");
    auto before=target->session.document();
    const auto identity=target->runtime_identity;
    const auto revision=target->session.revision(),generation=target->session.data_generation();
    const auto unchanged=[owner,identity,revision,generation](const Workspace& live) {
        const auto* current=live.open_assembly(owner);
        if(!current || current->runtime_identity!=identity || current->session.revision()!=revision ||
           current->session.data_generation()!=generation)
            throw ImportOperationError("document_changed","The target Assembly changed while importing; its current data was preserved.");
    };
    const auto base=options.working_directory;
    struct Result {
        std::shared_ptr<ImportDirectory> output;
        AssemblyImportReport report;
        std::optional<interchange::StepAssemblyImport> imported;
        Workspace prepared;
        std::set<std::string> ids;
        bool saved{};
    };
    auto state=std::make_shared<Result>();
    state->output=std::make_shared<ImportDirectory>(options.output_directory,base.empty()?std::filesystem::current_path():base);
    state->report.directory=state->output->path;
    ImportJob<AssemblyImportReport> job;
    job.calculate=[state,format,source=std::filesystem::absolute(source),precision=before.document_precision,
                                     units=before.document_units,geometry=options.geometry,templates=options.templates] {
        auto& directory=*state->output;auto& imported=state->imported;auto& report=state->report;
        const double cut_tolerance=templates?templates->sheet_cut_tolerance:.05;
        document::validate_sheet_cut_tolerance(cut_tolerance);
        char tolerance[64];const auto encoded=std::to_chars(tolerance,tolerance+sizeof(tolerance),cut_tolerance);
        if(encoded.ec!=std::errc{})throw std::invalid_argument("Cannot encode Sheet Cut tolerance.");
        const std::string cut_tolerance_text(tolerance,encoded.ptr);
        std::optional<document::PartDocument> defaults;
        if(templates && (format==interchange::Format::Step || format==interchange::Format::SolidWorks ||
                format==interchange::Format::Iges ||
                format==interchange::Format::Neu ||
                format==interchange::Format::FreeCad ||
                format==interchange::Format::Stl)) {
            defaults=part_from_template(*templates);
        }
        // An IFC reference is one component, with a separate imported Body
        // per STEP product. Never create a native Part per building element.
        auto extension=geometry.transfer_source.extension().string();
        std::ranges::transform(extension,extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        const bool grouped_ifc=format==interchange::Format::Step&&extension==".ifc";
        if(format==interchange::Format::Neu && interchange::neutral_assembly(source)) {
            imported=interchange::import_neu_assembly(source,directory.path,precision,geometry.mesh_deflection,geometry.step_stop);
            for(auto& part:imported->parts)part.document.document_units=units;
            for(auto& assembly:imported->assemblies)assembly.document.document_units=units;
        } else if((format==interchange::Format::Step&&!grouped_ifc) || format==interchange::Format::SolidWorks) {
            imported=format==interchange::Format::SolidWorks?
                interchange::import_solidworks_assembly(source,directory.path,precision,geometry.mesh_deflection,geometry.step_stop):
                interchange::import_step_assembly(source,directory.path,precision,geometry.mesh_deflection,geometry.allow_invalid_step_geometry,geometry.step_stop,geometry.transfer_source,geometry.step_progress.get());
            report.skipped_step_parts=imported->skipped_parts;
            for(auto& part:imported->parts)part.document.document_units=units;
            for(auto& assembly:imported->assemblies)assembly.document.document_units=units;
        } else {
            auto doc=templates?part_from_template(*templates):document::PartDocument::create_default();
            doc.name=document::path_to_utf8(interchange::exchange_stem(source));doc.document_precision=precision;doc.document_units=units;
            interchange::StepImportedPart part;
            if(grouped_ifc)
                part=interchange::import_step_part(std::move(doc),{},source,geometry.mesh_deflection,false,geometry.step_stop,geometry.transfer_source,nullptr,geometry.step_progress.get());
            else if(format==interchange::Format::Iges)
                part=interchange::import_iges_part(std::move(doc),{},source,
                    geometry.mesh_deflection);
            else if(format==interchange::Format::FreeCad)
                part=interchange::import_freecad_part(std::move(doc),{},source,geometry.mesh_deflection,geometry.step_stop);
            else if(format==interchange::Format::Neu)
                part=interchange::import_neu_part(std::move(doc),{},source,geometry.mesh_deflection,geometry.step_stop);
            else if(format==interchange::Format::Stl)
                part=interchange::import_stl_part(std::move(doc),{},source,
                    geometry.mesh_deflection);
            else {
                auto result=interchange::import_dxf_part(std::move(doc),{},source,{},geometry.unitless_scale_mm,geometry.maximum_entities);
                part=std::move(result.part);report.dxf=std::move(result.report);report.sketch_id=std::move(result.sketch_id);
            }
            part.path=directory.path/"part-1.prtz";
            imported.emplace();imported->parts.push_back(std::move(part));
        }
        if(geometry.step_progress)geometry.step_progress->publish(kernel::StepImportProgress::Phase::Preparing);
        // Imported definitions are new Parts; retain inherited precision while
        // snapshotting the configured Part-only calculation default.
        for(auto& part:imported->parts) {
            part.document.document_precision["sheet_cut_tolerance"]=cut_tolerance_text;
            if(defaults) {
                import_parameters(part.document,*defaults);
            }
        }
    };
    const auto check_cancelled=[format,options] {
        if(format==interchange::Format::Step || format==interchange::Format::Neu ||
           format==interchange::Format::SolidWorks || format==interchange::Format::FreeCad)kernel::check_step_cancelled(options.geometry.step_stop);
    };
    job.prepare_write=[state,check_cancelled,unchanged,source,options,owner,before=std::move(before)](Workspace& live) {
        auto& directory=*state->output;auto& imported=state->imported;auto& report=state->report;
        auto& prepared=state->prepared;auto& ids=state->ids;
        check_cancelled();
        if(!imported)throw ImportOperationError("incomplete_import","The import runner did not complete the calculation.");
        unchanged(live);
        std::vector<assembly::PartOccurrence> insertions;
        const bool hierarchy=!imported->assemblies.empty();
        if(hierarchy) {
            if(options.insert_components_directly) {
                // import_step_assembly always supplies an identity root, wrapping
                // nonidentity STEP roots inside it. Removing precisely that level
                // preserves every authored placement and repeated-product identity.
                if(imported->root_occurrence.placement!=assembly::ComponentPlacement{})
                    throw std::logic_error("STEP import produced a nonidentity document root");
                auto root=imported->assemblies.begin()+imported->root_index;
                insertions=std::move(root->document.components);
                imported->assemblies.erase(root);
            } else insertions.push_back(std::move(imported->root_occurrence));
        }
        // Remap every definition before insertion so all dependency links point to
        // collision-free native files in the selected working directory.
        if(options.output_directory.empty()) {
            std::map<std::string,std::filesystem::path> paths;
            std::set<std::filesystem::path> reserved;
            const auto allocate=[&](const std::string& id,const std::filesystem::path& original) {
                const auto stem=document::path_to_utf8(interchange::exchange_stem(source))+"_"+document::path_to_utf8(original.stem());
                for(std::size_t suffix=0;;++suffix) {
                    auto candidate=directory.path/std::filesystem::u8path(stem+(suffix?"_"+std::to_string(suffix):"")+document::path_to_utf8(original.extension()));
                    auto temporary=candidate;temporary += ".tmp";
                    if(std::filesystem::exists(candidate)||std::filesystem::exists(temporary)||live.document_id_for_path(candidate)||reserved.contains(candidate))continue;
                    reserved.insert(candidate);paths.emplace(id,candidate);return candidate;
                }
            };
            for(auto& part:imported->parts)part.path=allocate(part.document.document_id,part.path);
            for(auto& assembly:imported->assemblies)assembly.path=allocate(assembly.document.document_id,assembly.path);
            for(auto& assembly:imported->assemblies)for(auto& component:assembly.document.components)
                component.source_path=paths.at(component.source_document_id);
            for(auto& occurrence:insertions)
                occurrence.source_path=paths.at(occurrence.source_document_id);
        }
        // Build the complete insertion privately through existing model contracts.
        prepared.documents().reserve(1+imported->parts.size()+imported->assemblies.size());
        prepared.add_assembly(before);
        ids.insert(owner);
        const auto check_source=[&](const std::string& id,const std::filesystem::path& path) {
            if(id.empty() || !ids.insert(id).second || live.find(id) || live.document_id_for_path(path))
                throw ImportOperationError("identity_conflict","An imported source conflicts with an open document.");
            directory.track(path);report.files.push_back(path);
        };
        for(auto& part:imported->parts) {
            check_source(part.document.document_id,part.path);report.part_ids.push_back(part.document.document_id);
            prepared.add_part(std::move(part.document),std::move(part.calculated),part.path);
            prepared.open_part(report.part_ids.back())->background_import_source=true;
        }
        for(auto& assembly:imported->assemblies) {
            check_source(assembly.document.document_id,assembly.path);report.assembly_ids.push_back(assembly.document.document_id);
            prepared.add_assembly(std::move(assembly.document),assembly.path);
            prepared.open_assembly(report.assembly_ids.back())->background_import_source=true;
        }
        if(hierarchy) {
            auto next=before;
            for(auto& occurrence:insertions) {
                report.occurrence_ids.push_back(occurrence.occurrence_id);
                if(report.occurrence_id.empty()) {
                    report.occurrence_id=occurrence.occurrence_id;
                    report.source_document_id=occurrence.source_document_id;
                }
                next.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Component,occurrence.occurrence_id);
                next.components.push_back(std::move(occurrence));
            }
            // Preflight the immutable sources and their topology. Building a full
            // flattened mesh here would discard it before the live view is ready.
            assembly::validate_scene_input(next);
            prepared.open_assembly(owner)->session.commit(std::move(next));
        } else {
            report.source_document_id=report.part_ids.at(0);
            report.occurrence_id=prepared.insert_open_part(owner,report.source_document_id,prepared.open_part(report.source_document_id)->session.document().name);
            report.occurrence_ids.push_back(report.occurrence_id);
        }
    };
    job.write=[state,check_cancelled,progress=options.geometry.step_progress] {
        auto& report=state->report;auto& prepared=state->prepared;
        const auto count=report.part_ids.size()+report.assembly_ids.size();
        std::size_t done=0;
        const auto update=[&]{
            if(progress)progress->publish(kernel::StepImportProgress::Phase::Writing,done,count);
        };
        update();
        for(const auto& id:report.part_ids) {
            check_cancelled();
            const auto& part=*prepared.open_part(id);part.session.document().save(state->output->stages.at(part.path),part.session.calculated_boundaries());
            ++done;update();
        }
        for(const auto& id:report.assembly_ids) {
            check_cancelled();
            const auto& assembly=*prepared.open_assembly(id);assembly.session.document().save(state->output->stages.at(assembly.path),{},assembly.path);
            ++done;update();
        }
        if(progress)progress->publish(kernel::StepImportProgress::Phase::Publishing);
        state->saved=true;
    };
    job.commit=[state,check_cancelled,unchanged,owner](Workspace& live) {
        auto& report=state->report;auto& prepared=state->prepared;
        auto& ids=state->ids;
        check_cancelled();
        if(!state->saved)throw ImportOperationError("incomplete_import","The import runner did not finish writing the native documents.");
        unchanged(live);
        // Prepare the owner's Undo step before touching the live document list.
        auto committed=live.open_assembly(owner)->session;
        committed.commit(prepared.open_assembly(owner)->session.document());
        for(const auto& path:report.files)if(live.document_id_for_path(path))
            throw ImportOperationError("identity_conflict","An imported source conflicts with an open document.");
        for(const auto& id:ids)if(id!=owner && live.find(id))
            throw ImportOperationError("identity_conflict","An imported source conflicts with an open document.");
        state->output->publish();
        auto& documents=live.documents();documents.reserve(documents.size()+prepared.size()-1);
        const auto previous_size=documents.size();
        static_assert(std::is_nothrow_move_assignable_v<assembly::AssemblySession>);
        try { for(auto& pending:prepared.documents()) {
            const auto& id=std::visit([](const auto& value)->const std::string& {
                if constexpr(std::is_same_v<std::decay_t<decltype(value)>,DrawingState>)return value.document().document_id;
                else return value.session.document().document_id;
            },pending);
            if(id!=owner)documents.push_back(std::move(pending));
        }} catch(...) {
            while(documents.size()>previous_size)documents.pop_back();
            throw;
        }
        live.open_assembly(owner)->session=std::move(committed);
        state->output->keep=true;
        return std::move(report);
    };
    return job;
}
}
