#include <zima/document/bend.hpp>
#include <zima/document/sheet_tab.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <cmath>
#include <iostream>

using namespace zima;
namespace {
void require(bool ok,const char* text) {if(!ok)throw std::runtime_error(text);}
void run(bool end,double offset) {
    auto part=document::PartDocument::create_default();
    const auto id=part.document_id;
    auto graph=part.body_history;
    if(graph.bodies().empty()) {
        auto body=graph.create_body("Sheet");graph.activate(body);
        part.set_body_history(std::move(graph));
    }
    workspace::Workspace live;
    live.add_part(part);
    kernel::OcctKernel engine;
    auto& session=live.open_part(id)->session;
    auto sk=sketcher::Sketch::create_default();
    auto roll=document::PartDocument::create_revolution_container(sk.id);
    document::initialize_sheet_revolution(roll,sk,document::sheet_metal_defaults(part));
    workspace::commit_profile(live,engine,id,roll,workspace::ProfileEditMode::Create,sk);
    const auto measured=[&] {
        auto body=session.calculated_boundaries().back();
        for(const auto& [key,reason]:body.calculation_errors)std::cerr<<key<<" "<<reason<<"\n";
        require(body.calculation_errors.empty(),"Calculation error");
        engine.ensure_body_properties(body);return body.volume;
    };
    const auto before=measured();
    auto tab=document::PartDocument::create_sketch_container();
    tab.feature_kind=document::FeatureKind::SheetTab;tab.name="Tab";
    tab.sheet_tab={roll.id,end,offset,6.,8.};
    auto region=workspace::sheet_state_regions(session.document(),{}).at(0);
    const auto strip=document::sheet_tab_strip(session.document(),tab.sheet_tab,region);
    std::cout<<"R "<<strip.radius<<" angle "<<region.angle<<" base "<<before<<std::endl;
    require(workspace::commit_sheet_tab(live,engine,id,tab),"No tab");
    const auto formed=measured();
    require(formed>before,"Tab did not add sheet material");
    {
        auto shifted=strip;
        shifted.anchor=kernel::sheet_material::add(strip.anchor,strip.rise);
        auto operations=session.document().kernel_operations();
        operations.back().primitive=kernel::transition_tab::solid(shifted);
        bool rejected=false;
        try {
            const auto detached=engine.evaluate_history(operations);
            rejected=!detached.back().calculation_errors.empty();
        } catch(const std::exception&){rejected=true;}
        require(rejected,"Accepted a tab with no surviving material under its inlet");
    }
    const auto terminal=[&] {
        using namespace kernel::sheet_material;
        const auto& edges=session.calculated_boundaries().back().mesh.edges;
        for(const auto& e:edges) {
            if(e.points.size()<2)continue;
            const auto a=strip.coordinates(e.points.front()),b=strip.coordinates(e.points.back());
            if(std::abs(a.y-strip.height)>1.e-5||std::abs(b.y-strip.height)>1.e-5||
               std::abs(std::abs(a.x-b.x)-strip.width)>1.e-5)continue;
            if(kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary)return e;
            for(const auto& face:e.edge_treatment_side_references)std::cerr<<face.semantic_key<<" side "<<int(face.sheet_role)<<std::endl;
        }
        throw std::runtime_error("No straight terminal boundary");
    };
    const auto edge=terminal();
    const auto rev=session.revision();
    require(!workspace::commit_sheet_tab(live,engine,id,*session.document().find_container(tab.id))&&
        session.revision()==rev,"Unchanged OK changed the Part");
    require(workspace::step_part_document_history(live,id,false)&&std::abs(measured()-before)<1.e-6,"Undo tab");
    require(workspace::step_part_document_history(live,id,true)&&std::abs(measured()-formed)<1.e-6,"Redo tab");
    auto state=document::PartDocument::create_sketch_container();
    state.name="Unbend";state.feature_kind=document::FeatureKind::Unbend;
    state.sheet_state.all=false;state.sheet_state.owners={roll.id};
    require(workspace::commit_sheet_state(live,engine,id,state),"No unbend");
    const auto flat=measured();
    const auto& vertices=session.calculated_boundaries().back().mesh.vertices;
    require(!vertices.empty(),"Missing developed vertices");
    for(auto pt:vertices) {
        const auto depth=kernel::sheet_material::dot(kernel::sheet_material::sub(pt,region.origin),region.radial);
        require(depth*region.thickness_sign>=-1.e-5&&depth*region.thickness_sign<=strip.thickness+1.e-5,
            "Tab or parent left the flat slab");
    }
    const double area=region.angle*region.neutral_radius*40.+6.*8.;
    std::cout<<"Volumes "<<formed<<" "<<flat<<" expected "<<area*strip.thickness<<std::endl;
    require(std::abs(flat-area*strip.thickness)<.01,"Flat blank lost material");
    const auto file=std::filesystem::current_path()/(end?"tab-second.prtz":"tab-first.prtz");
    session.document().save(file,session.calculated_boundaries());
    auto round=document::PartDocument::load(file);
    require(round.find_container(tab.id)->sheet_tab==tab.sheet_tab,"Tab roundtrip");
    const auto cold=workspace::calculate_part_with_resolved_references(engine,round);
    require(!cold.empty()&&cold.back().calculation_errors.empty(),"Tab cold calculation");
    state=document::PartDocument::create_sketch_container();
    state.name="Bend back";state.feature_kind=document::FeatureKind::BendBack;
    state.sheet_state.all=true;
    require(workspace::commit_sheet_state(live,engine,id,state),"No bend back");
    require(std::abs(measured()-formed)<1.e-5,"Bend back changed formed volume");
    require(workspace::step_part_document_history(live,id,false)&&workspace::step_part_document_history(live,id,false),
        "Could not roll back state tests");
    auto flange=document::PartDocument::create_sketch_container();
    auto start=sketcher::Sketch::create_default();
    flange.feature_kind=document::FeatureKind::Bend;start.owner_container_id=flange.id;
    document::initialize_bend_start_profile(start,strip.width);
    flange.bend.sketch_id=start.id;flange.bend.sheet_attachment=true;flange.bend.angle_degrees=90.;
    flange.bend.radius=2.;flange.bend.radius_follows_thickness=false;
    flange.placement.references=document::bend_sheet_references(edge);
    require(workspace::commit_bend(live,engine,id,flange,start),"Bend cannot use straight terminal boundary");
    require(measured()>formed,"Bend on terminal edge lost material");
}
}
int main()try {run(true,1.);run(false,-1.);return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
