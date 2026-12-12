#include "profile_solid_fixture.hpp"
#include <zima/document/document_session.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <nlohmann/json.hpp>
#include <cstdlib>
#include <filesystem>
#include <iostream>

using namespace zima;
namespace {
void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}
void near(double actual,double expected) {
    if(!std::isfinite(actual)||std::abs(actual-expected)>=1e-8)
        throw std::runtime_error("Expected "+std::to_string(expected)+", got "+std::to_string(actual));
}
void full_reference_input(bool full) {
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT",full?"1":"");
#else
    if(full)setenv("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT","1",1);
    else unsetenv("ZIMA_CPP_TEST_FULL_CONSTRUCTION_INPUT");
#endif
}
void verify(double rotation,bool flip,const std::filesystem::path& directory) {
    kernel::OcctKernel kernel;
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;
    const auto body_id=graph.create_body("Body");
    for(int row=0;row<4;++row) {
        auto feature=test::rectangular_feature(doc,row==0?kernel::Vec3{20,20,20}:kernel::Vec3{4,4,4});
        if(row==1)feature.placement.x=40;
        if(row==2) {
            document::ConstructionReference ref{{},doc.history.front().id,
                test::profile_key(doc,doc.history.front().id,"z_max"),1,flip};
            ref.supports_offset=true;ref.flip=flip;
            feature.placement.references={ref};
        }
        if(row==3) {
            feature.placement.y=30;
            document::ConstructionReference ref{{},doc.history.back().id+":origin","origin:plane:xy",2,false};
            ref.supports_offset=true;
            feature.placement.references={ref};
        }
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        doc.history.push_back(std::move(feature));
    }
    auto body=*graph.find(body_id);
    body.scope.placement.rotation_y=body.scope.placement.absolute_rotation_y=rotation;
    body.scope.placement.x=12;
    graph.update_body(body);
    doc.set_body_history(std::move(graph));
    auto initial=workspace::calculate_part_with_resolved_references(kernel,doc);
    require(initial.size()==4&&initial.back().calculation_errors.empty(),"Initial fixture failed");
    document::DocumentSession session(doc,initial);
    for(const double depth:{15.,8.,12.}) {
        auto changed=session.document();
        changed.history.front().extrusion.length_forward=depth;
        auto baseline=changed;
        full_reference_input(true);
        const auto count=kernel::history_operation_calculation_count.load();
        auto baseline_bodies=workspace::calculate_part_with_resolved_references(
            kernel,baseline,&session.calculated_boundaries());
        const auto baseline_count=kernel::history_operation_calculation_count.load()-count;
        full_reference_input(false);
        workspace::PartCalculationPolicy policy;
        policy.edited_document_id=changed.document_id;policy.edited_history_limit=0;
        const auto prepared_count_before=kernel::history_operation_calculation_count.load();
        auto prepared=workspace::calculate_part_with_resolved_references(
            kernel,changed,&session.calculated_boundaries(),policy);
        const auto prepared_count=kernel::history_operation_calculation_count.load()-prepared_count_before;
        require(prepared.back().calculation_errors.empty(),"Prepared calculation failed");
        require(changed.serialized()==baseline.serialized(),"Scheduling changed native definitions");
        require(prepared.back().source_fingerprint==baseline_bodies.back().source_fingerprint,
            "Scheduling changed the calculated definition");
        require(document::serialize_viewer_reference_geometry(prepared.back().mesh.original_references)==
            document::serialize_viewer_reference_geometry(baseline_bodies.back().mesh.original_references),
            "Scheduling changed exact reference geometry or identity");
        require(prepared_count<baseline_count,"Dependent material was still calculated twice");
        near(changed.history[2].placement.z,depth+1);
        near(changed.history[3].placement.z,changed.history[2].placement.z+2);
        for(std::size_t row=0;row<changed.history.size();++row) {
            require(changed.history[row].placement.references==session.document().history[row].placement.references,
                "Scheduling changed authored references or side");
        }
        auto analyzed=prepared.back(),expected=baseline_bodies.back();
        kernel.ensure_body_properties(analyzed);kernel.ensure_body_properties(expected);
        near(analyzed.volume,expected.volume);
        const auto before=session.document().serialized();
        const auto after=changed.serialized();
        session.commit(std::move(changed),std::move(prepared));
        require(session.undo()&&session.document().serialized()==before,"Undo changed the original definition");
        require(session.redo()&&session.document().serialized()==after,"Redo changed the accepted definition");
        const auto file=directory/"prepared.prtz";
        session.document().save(file,session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_bodies;
        auto reopened=document::PartDocument::load(file,&reopened_bodies);
        require(reopened.serialized()==after,"Native reopening changed resolved references");
        require(reopened_bodies.size()==4,"Native reopening lost calculated history");
        std::cout<<"rotation="<<rotation<<" flip="<<flip<<" depth="<<depth
            <<" baseline="<<baseline_count<<" prepared="<<prepared_count<<'\n';
    }
    // Losing an authored support still retains the last valid frame for
    // repair. A narrower packet must not turn a missing reference into an
    // unconstrained placement or silently fall back to another face.
    auto missing=session.document();
    missing.history[2].placement.references.front().semantic_key="missing-face";
    auto complete=missing;
    full_reference_input(true);
    const auto expected=workspace::calculate_part_with_resolved_references(
        kernel,complete,&session.calculated_boundaries());
    full_reference_input(false);
    const auto actual=workspace::calculate_part_with_resolved_references(
        kernel,missing,&session.calculated_boundaries());
    require(missing.serialized()==complete.serialized(),"Narrow input changed missing-reference repair state");
    require(!missing.history[2].placement.reference_valid,"Missing support became valid");
    near(missing.history[2].placement.z,session.document().history[2].placement.z);
    require(actual.back().calculation_errors==expected.back().calculation_errors,
        "Narrow input changed missing-reference diagnostics");
}
}
int main() {
    try {
        const auto parent=std::filesystem::canonical(std::filesystem::temp_directory_path());
        const auto directory=parent/("zima-edited-placement-"+document::PartDocument::create_default().document_id);
        std::filesystem::create_directory(directory);
        for(const auto rotation:{0.,35.})for(const bool flip:{false,true})verify(rotation,flip,directory);
        require(std::filesystem::canonical(directory).parent_path()==parent,"Unexpected temporary directory");
        std::filesystem::remove_all(directory);
        std::cout<<"Edited placement calculation scheduling passed\n";
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
