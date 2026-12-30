#include <zima/workspace/import_job.hpp>
#include <zima/workspace/import_operations.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/interchange/neu.hpp>
#include <zima/interchange/freecad.hpp>
#include <zima/interchange/solidworks.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/symbols/definition.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/stable_id.hpp>
#include <algorithm>
#include <set>

namespace zima::workspace {
PreparedSketchImport prepare_sketch_dxf(const sketcher::Sketch& before,const std::filesystem::path& source,double scale,std::size_t maximum) {
    if(interchange::format_from_path(source)!=interchange::Format::Dxf)throw ImportOperationError("unsupported_format","Only DXF can be imported into a Sketch.");
    if(!std::filesystem::is_regular_file(source))throw ImportOperationError("file_not_found","The import source file does not exist.");
    PreparedSketchImport result;result.sketch=before;
    apply_sketch_geometry(result.sketch,[&](auto& draft){result.report=interchange::import_dxf(source,draft,scale,maximum);});
    if(!result.report.imported_entities)throw std::runtime_error("DXF neobsahuje podporovanou 2D geometrii");
    return result;
}
PreparedSketchDxfBlock prepare_sketch_dxf_block(const std::filesystem::path& source,double scale,std::size_t maximum) {
    auto imported=prepare_sketch_dxf(sketcher::Sketch::create_default(),source,scale,maximum);
    // The instance owns grouping; native geometry has no source-file dependency.
    imported.sketch.import_blocks.clear();
    symbols::Definition definition;
    definition.id="dxf:"+kernel::make_stable_id();
    definition.name=document::path_to_utf8(source.filename());
    definition.default_variant=definition.name;
    definition.variants[definition.default_variant].sketches={imported.sketch.id};
    definition.sketches.push_back(std::move(imported.sketch));
    PreparedSketchDxfBlock result;
    result.instance.id=kernel::make_stable_id();
    result.instance.definition=definition.serialized();
    result.instance.variant=definition.default_variant;
    result.report=std::move(imported.report);
    result.instance.validate();
    return result;
}
PartImportReport import_sketch(Workspace& live,const std::string& id,const std::filesystem::path& source,
    const PartImportOptions& options,const std::function<void(std::function<void()>)>& runner) {
    const auto* part=live.open_part(id);const auto* assembly=live.open_assembly(id);
    if(!part&&!assembly)throw SketchOperationError("unsupported_document","Sketch operations require an open Part or Assembly.");
    const auto input=document_sketch(live,id,options.sketch_id);
    const auto identity=part?part->runtime_identity:assembly->runtime_identity;
    const auto revision=part?part->session.revision():assembly->session.revision();
    const auto generation=part?part->session.data_generation():assembly->session.data_generation();
    const auto active_body=part?part->session.document().body_history.active_body_id():std::string{};
    std::optional<PreparedSketchImport> result;
    const auto task=[input,source=std::filesystem::absolute(source),options,&result]{result=prepare_sketch_dxf(input,source,options.unitless_scale_mm,options.maximum_entities);};
    if(runner)runner(task);else task();
    if(!result)throw ImportOperationError("incomplete_import","The import runner did not complete the calculation.");
    const auto* current_part=live.open_part(id);const auto* current_assembly=live.open_assembly(id);
    const bool unchanged=part?(current_part&&current_part->runtime_identity==identity&&current_part->session.revision()==revision&&current_part->session.data_generation()==generation&&current_part->session.document().body_history.active_body_id()==active_body)
        :(current_assembly&&current_assembly->runtime_identity==identity&&current_assembly->session.revision()==revision&&current_assembly->session.data_generation()==generation);
    if(!unchanged)throw ImportOperationError("document_changed","The target document changed while importing the Sketch; its current data was preserved.");
    static_cast<void>(mutate_document_sketch(live,id,options.sketch_id,[&](auto& draft){draft=std::move(result->sketch);}));
    PartImportReport report;report.sketch_id=options.sketch_id;report.dxf=std::move(result->report);return report;
}
PartImportReport import_part(Workspace& live, const std::string& document_id,
    const std::filesystem::path& source, const PartImportOptions& options,
    const std::function<void(std::function<void()>)>& runner) {
    if(!options.sketch_id.empty()&&interchange::format_from_path(source)==interchange::Format::Dxf){
        if(!live.open_part(document_id))throw ImportOperationError("unsupported_document", "This import requires an open Part.");
        return import_sketch(live,document_id,source,options,runner);
    }
    auto job=prepare_part_import(live,document_id,source,options);
    if(runner)runner(std::move(job.calculate));else job.calculate();
    return job.commit(live);
}

ImportJob<PartImportReport> prepare_part_import(const Workspace& live,std::string document_id,
        const std::filesystem::path& source,const PartImportOptions& options) {
    const auto* part = live.open_part(document_id);
    if (!part) throw ImportOperationError("unsupported_document", "This import requires an open Part.");
    const auto format = interchange::format_from_path(source);
    if (format != interchange::Format::Dxf &&
        format != interchange::Format::Step &&
        format != interchange::Format::Iges &&
        format != interchange::Format::Neu &&
        format != interchange::Format::SolidWorks &&
        format != interchange::Format::FreeCad &&
        format != interchange::Format::Stl)
        throw ImportOperationError("unsupported_format",
            "Part import supports STEP, IGES, STL, DXF, NEU, FreeCAD and SolidWorks.");
    if (!std::filesystem::is_regular_file(source))
        throw ImportOperationError("file_not_found", "The import source file does not exist.");
    if (!options.sketch_id.empty() && format != interchange::Format::Dxf)
        throw ImportOperationError("invalid_arguments", "Only DXF can be imported into a Sketch.");
    if(!options.sketch_id.empty())throw ImportOperationError("invalid_arguments","The requested Sketch does not exist.");
    const auto& before = part->session.document();
    if (format == interchange::Format::Dxf) {
        const auto* body = before.body_history.find(before.body_history.active_body_id());
        if (body && body->derived_copy)
            throw ImportOperationError("read_only_body", "A derived Body cannot be edited directly.");
    }
    const auto generation = part->session.data_generation();
    const auto revision = part->session.revision();
    const auto identity = part->runtime_identity;
    const auto active_body = before.body_history.active_body_id();
    std::set<std::string> old_bodies, old_containers;
    for (const auto& body : before.body_history.bodies()) old_bodies.insert(body.scope.id);
    for (const auto& container : before.history) old_containers.insert(container.id);
    struct Result {
        std::optional<interchange::StepImportedPart> imported;
        PartImportReport report;
    };
    auto result=std::make_shared<Result>();
    ImportJob<PartImportReport> job;
    job.calculate = [document=before, previous=part->session.calculated_boundaries(),
                       source=std::filesystem::absolute(source), options, format, state=result]() mutable {
        auto& [imported,report]=*state;
        if (format == interchange::Format::Dxf) {
            auto result = interchange::import_dxf_part(std::move(document), previous, source,
                options.sketch_id, options.unitless_scale_mm, options.maximum_entities);
            report.dxf = std::move(result.report); report.sketch_id = std::move(result.sketch_id);
            imported = std::move(result.part);
        } else if (format == interchange::Format::Step) {
            imported = interchange::import_step_part(std::move(document), previous, source, options.mesh_deflection, options.allow_invalid_step_geometry, options.step_stop, options.transfer_source,
                options.recover_history&&!options.transfer_source.empty()?&report.recovery:nullptr,options.step_progress.get());
            report.body_calculated = true;
        } else if(format==interchange::Format::SolidWorks) {
            imported=interchange::import_solidworks_part(std::move(document),previous,source,
                options.mesh_deflection,options.step_stop,options.recover_history?&report.recovery:nullptr);
            report.body_calculated=true;
        } else if(format==interchange::Format::FreeCad) {
            imported=interchange::import_freecad_part(std::move(document), previous, source,
                options.mesh_deflection,options.step_stop,options.recover_history?&report.recovery:nullptr);
            report.body_calculated=true;
        } else if(format==interchange::Format::Neu) {
            imported=interchange::import_neu_part(std::move(document), previous, source,
                options.mesh_deflection, options.step_stop,options.recover_history?&report.recovery:nullptr);
            report.body_calculated=true;
        } else if(format==interchange::Format::Iges) {
            imported = interchange::import_iges_part(std::move(document), previous, source, options.mesh_deflection);
            report.body_calculated = true;
        } else {
            imported=interchange::import_stl_part(std::move(document),
                previous,source,options.mesh_deflection);
            report.body_calculated=true;
        }
    };
    job.commit=[result,format,options,document_id,identity,revision,generation,active_body,
                old_bodies=std::move(old_bodies),old_containers=std::move(old_containers)](Workspace& live) {
        auto& [imported,report]=*result;
        if(format==interchange::Format::Step || format==interchange::Format::Neu ||
           format==interchange::Format::SolidWorks || format==interchange::Format::FreeCad)kernel::check_step_cancelled(options.step_stop);
        if (!imported) throw ImportOperationError("incomplete_import", "The import runner did not complete the calculation.");
        for (const auto& body : imported->document.body_history.bodies())
            if (!old_bodies.contains(body.scope.id)) report.body_ids.push_back(body.scope.id);
        for (const auto& container : imported->document.history)
            if (!old_containers.contains(container.id)) report.container_ids.push_back(container.id);
        auto* target = live.open_part(document_id);
        if (!target || target->runtime_identity != identity || target->session.revision() != revision ||
            target->session.data_generation() != generation || target->session.document().body_history.active_body_id() != active_body)
            throw ImportOperationError("document_changed", "The target Part changed while importing; its current data was preserved.");
        if (imported->document.document_id != document_id)
            throw ImportOperationError("identity_changed", "Import cannot replace the target document identity.");
        target->session.commit(std::move(imported->document), std::move(imported->calculated));
        return std::move(report);
    };
    return job;
}
}
