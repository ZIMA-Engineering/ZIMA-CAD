#include <zima/workspace/sheet_transform_operations.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/command_host/host.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace zima;
void require(bool value,const std::string& text) {if(!value)throw std::runtime_error(text);}
commands::Json definition(commands::Json value) {
    // The session deliberately retains allocated dimension numbers across
    // Undo. A type conversion exposes additional parameter identifiers.
    value.erase("dimension_identifiers");value.erase("calculation_definition_fingerprint");return value;
}
commands::Result command(command_host::Host& host,const char* name,commands::Json args=commands::Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",args}});
    require(result.ok,std::string(name)+": "+result.message);return result;
}
void run() {
    kernel::OcctKernel engine;workspace::Workspace live;
    command_host::Options options;
    options.settings=[] {command_host::Settings s;s.templates={std::filesystem::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"};return s;};
    auto directory=std::filesystem::absolute("build/sheet-transform-contract");
    std::filesystem::create_directories(directory);
    command_host::Host host(live,engine,directory,options);
    command(host,"new",{{"type","part"},{"name","Sheet conversion chain"}});
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    const auto flat=command(host,"flat.create",{{"width_mm",40.},{"height_mm",30.},{"thickness_mm",1.}}).data.at("container").get<std::string>();
    const auto edge_key=[&](const std::string& owner,bool bend) {
        const auto geometry=document::sheet_attachment_reference_geometry(state->session.calculated_boundaries().back().mesh);
        for(const auto& edge:geometry.edges)if(edge.reference.owner_id==owner&&edge.points.size()==2) {
            try {
                const auto refs=document::flat_sheet_references(edge);
                if((!bend||refs[1].semantic_key.starts_with("sweep:cap:end:from:"))&&
                    std::ranges::any_of(edge.edge_treatment_side_references,[](const auto& face){return face.sheet_role==kernel::SheetFaceRole::SideA;}))
                    return edge.reference.semantic_key;
            }catch(const std::exception&){}
        }
        throw std::runtime_error("Missing attachment edge");
    };
    const auto bend=command(host,"bend.create",{{"edge_owner",flat},{"edge_key",edge_key(flat,false)},
        {"radius_mm",2.},{"radius_follows_thickness",false},{"angle_degrees",90.}}).data.at("container").get<std::string>();
    const auto end=command(host,"flat.create",{{"edge_owner",bend},{"edge_key",edge_key(bend,true)},
        {"height_mm",20.}}).data.at("container").get<std::string>();
    const auto second=command(host,"bend.create",{{"edge_owner",end},{"edge_key",edge_key(end,false)},
        {"radius_mm",1.},{"angle_degrees",45.}}).data.at("container").get<std::string>();
    const auto original_feature=state->session.document().find_container(bend)->feature_id;
    const auto original_sketch=state->session.document().find_container(bend)->bend.sketch_id;
    state->session.document().save(directory/"chain.prtz",state->session.calculated_boundaries());
    for(int iteration=0;iteration<4;++iteration) {
        const auto before=state->session.document().serialized();
        require(workspace::transform_sheet_feature(live,engine,id,bend),"Conversion did not commit");
        const auto& after=state->session.document();const auto* feature=after.find_container(bend);
        require(feature->feature_id==original_feature,"Conversion changed feature identity");
        const bool revolution=iteration%2==0;
        require(feature->feature_kind==(revolution?document::FeatureKind::Revolution:document::FeatureKind::Bend),"Wrong converted type");
        require((revolution?feature->revolution.sketch_id:feature->bend.sketch_id)==original_sketch,"Conversion changed Sketch identity");
        require((revolution?feature->revolution.angle_degrees:feature->bend.angle_degrees)==90.,"Conversion changed angle");
        if(!revolution)require(feature->bend.radius_follows_thickness&&feature->bend.radius==1.,"Return Bend radius is not sheet thickness");
        for(const auto& f:after.history)require(f.placement.reference_valid,"Lost placement: "+f.name);
        const auto& result=state->session.calculated_boundaries().back();
        for(const auto& [owner,error]:result.calculation_errors)std::cerr<<owner<<": "<<error<<'\n';
        require(result.calculation_errors.empty(),"Converted chain calculation failed");
        const auto saved=after.serialized();
        auto reopened=document::PartDocument::from_serialized(saved);
        workspace::PartCalculationPolicy policy;policy.reject_errors=true;
        auto calculated=workspace::calculate_part_with_resolved_references(engine,reopened,nullptr,policy);
        require(calculated.back().calculation_errors.empty(),"Reopened chain failed");
        require(state->session.undo(),"Conversion Undo unavailable");
        require(definition(state->session.document().serialized())==definition(before),"Conversion Undo changed definitions");
        require(state->session.redo(),"Conversion Redo unavailable");
        require(definition(state->session.document().serialized())==definition(saved),"Conversion Redo changed definitions");
        std::cout<<"Sheet chain conversion "<<iteration<<" passed\n";
    }
    require(state->session.document().find_container(second),"Conversion deleted downstream Bend");
    require(workspace::transform_sheet_feature(live,engine,id,bend),"Axis-edit conversion failed");
    const auto old_frame=state->session.document().find_container(end)->placement;
    auto rotated=*state->session.document().find_container(bend);
    auto profile=*std::ranges::find(state->session.document().sketches,rotated.revolution.sketch_id,&sketcher::Sketch::id);
    const auto axis=*std::ranges::find(profile.segments,rotated.revolution.axis_segment_id,&sketcher::SketchSegment::id);
    for(auto& point:profile.points) {
        if(point.id==axis.first_point_id){point.x+=1;point.y+=2;}
        if(point.id==axis.second_point_id){point.y+=3;}
    }
    rotated.revolution.angle_degrees=65.;
    workspace::commit_profile(live,engine,id,rotated,workspace::ProfileEditMode::Replace,profile);
    const auto moved_frame=state->session.document().find_container(end)->placement;
    require(moved_frame.reference_valid&&moved_frame!=old_frame,"Downstream Flat did not follow the edited axis");
    require(state->session.document().find_container(second)->placement.reference_valid,"Downstream Bend lost the tilted axis chain");
    require(workspace::transform_sheet_feature(live,engine,id,bend),"Tilted-axis return conversion failed");
    require(state->session.document().find_container(bend)->bend.angle_degrees==65.,"Return conversion lost the edited angle");
    std::cout<<"Edited rotation axis, downstream frames and return angle passed\n";
}
}
int main() {try{run();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
