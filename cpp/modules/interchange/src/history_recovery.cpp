#include "history_recovery.hpp"
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/file_path.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <GProp_GProps.hxx>
#include <TopExp_Explorer.hxx>
#include <sstream>

namespace zima::interchange::recovery {
Candidate::Candidate(const PartDocument& target,const std::filesystem::path& source,std::stop_token token)
    : stop(token),doc(target.history_order.empty()?target:PartDocument::create_default()) {
    doc.document_id=target.document_id;
    doc.document_precision=target.document_precision;
    auto graph=doc.body_history;
    body=create_origin_bound_body(graph,doc.document_id,path_to_utf8(exchange_stem(source)));
    graph.move_body(body,0);
    doc.set_body_history(std::move(graph));
}

void Candidate::append(HistoryContainer c,std::optional<Sketch> sketch) {
    kernel::check_step_cancelled(stop);
    if(sketch) {
        sketch->owner_container_id=c.id;
        sketch->plane_auto=false;
        sketch->refresh_default_frame();
        // Authored numeric drivers survive direct dragging. Intentional
        // changes through the ordinary dimension editor remain available.
        for(auto& d:sketch->dimensions) d.locked=d.driving;
        sketch->validate();
        const auto result=sketch->solve();
        require((result.status==SolveStatus::Solved || result.status==SolveStatus::UnderConstrained)
            && result.maximum_residual<=1e-7);
        doc.sketches.push_back(std::move(*sketch));
        ++report.sketches;
    }
    auto graph=doc.body_history;
    graph.insert({PartHistoryKind::Feature,c.id});
    doc.history.push_back(std::move(c));
    doc.set_body_history(std::move(graph));
    ++report.features;
}

const kernel::BodyResult& Candidate::calculate() {
    kernel::check_step_cancelled(stop);
    doc.resolve_constructions();
    boundaries=kernel::OcctKernel{}.evaluate_history_incremental(doc.kernel_operations(),boundaries);
    require(!boundaries.empty() && boundaries.back().calculation_errors.empty());
    return current();
}

const kernel::BodyResult& Candidate::current() const {
    const auto& outputs=boundaries.back().body_outputs;
    return outputs.empty()?boundaries.back():outputs.at(body).get();
}

void Candidate::verify(const TopoDS_Shape& saved) {
    const auto& result=calculate();
    require(!result.kernel_shape.empty() && result.kernel_placements.empty());
    BRepTools_ShapeSet set(false);
    std::istringstream input(result.kernel_shape.get());
    input.imbue(std::locale::classic());
    set.Read(input);
    TopoDS_Shape actual;
    set.Read(actual,input);
    require(input && !actual.IsNull() && BRepCheck_Analyzer(actual,true,false,true).IsValid());
    GProp_GProps a,b;
    BRepGProp::VolumeProperties(actual,a,1e-10);
    BRepGProp::VolumeProperties(saved,b,1e-10);
    require(a.Mass()>0 && b.Mass()>0 &&
        std::abs(a.Mass()-b.Mass())<=1e-7+1e-8*b.Mass() &&
        a.CentreOfMass().Distance(b.CentreOfMass())<=1e-6);
    // Volumes and centroids alone cannot distinguish opposite handed features.
    // Reject even a small residual solid in either direction.
    for(const bool reverse:{false,true}) {
        kernel::check_step_cancelled(stop);
        BRepAlgoAPI_Cut cut(reverse?saved:actual,reverse?actual:saved);
        require(cut.IsDone() && !cut.HasErrors() && !cut.Shape().IsNull() &&
            !TopExp_Explorer(cut.Shape(),TopAbs_SOLID).More());
    }
}

StepImportedPart Candidate::finish(const PartDocument& target,const std::vector<kernel::BodyResult>& previous,
        const TopoDS_Shape& saved,HistoryRecovery& out) {
    require(report.features>0);
    verify(saved);
    if(target.history_order.empty()) {
        out=std::move(report);
        return {std::move(doc),std::move(boundaries),{}};
    }
    // Retain every pre-existing Body and its own calculation state. Resolving
    // references above must never refresh unrelated features in the target.
    auto combined=target;
    auto graph=combined.body_history;
    const auto id=create_origin_bound_body(graph,target.document_id,doc.body_history.find(body)->name);
    for(auto& c:doc.history) {
        graph.insert({PartHistoryKind::Feature,c.id});
        combined.history.push_back(std::move(c));
    }
    graph.move_body(id,0);
    for(auto& s:doc.sketches) combined.sketches.push_back(std::move(s));
    combined.set_body_history(std::move(graph));
    auto calculated=kernel::OcctKernel{}.evaluate_history_incremental(combined.kernel_operations(),previous);
    kernel::check_step_cancelled(stop);
    require(!calculated.empty() && calculated.back().calculation_errors.empty());
    out=std::move(report);
    return {std::move(combined),std::move(calculated),{}};
}
}
