#include <zima/workspace/press_brake_profile.hpp>
#include <zima/workspace/sheet_profile_operations.hpp>
#include <zima/document/part_document.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <iostream>
#include <zima/cam/press_brake_geometry.hpp>
#include <BRepPrimAPI_MakeBox.hxx>
#include <gp_Trsf.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <TopLoc_Location.hxx>
#include <numbers>
#include <cmath>
#include <stdexcept>
using namespace zima;
using namespace zima::cam::brake;
namespace {
void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
void near(double a,double b){require(std::abs(a-b)<1.e-8,"Material equation mismatch");}
document::PartDocument make_profile(){
    auto doc=document::PartDocument::create_default();
    document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Strip"));
    doc.set_body_history(std::move(graph));
    auto driver=sketcher::Sketch::create_default();
    auto p=document::PartDocument::create_sheet_profile_container(driver.id);
    driver.owner_container_id=p.id;driver.name=p.name;
    p.sheet_profile.width.symmetric=true;p.sheet_profile.width.sides[0].length=10.;
    p.sheet_profile.thickness=1.;p.sheet_profile.thickness_override=true;
    static_cast<void>(driver.add_segment(0,0,20,0));
    static_cast<void>(driver.add_arc(20,5,20,0,25,5));
    static_cast<void>(driver.add_segment(25,5,25,25));
    static_cast<void>(driver.add_arc(20,25,25,25,20,30));
    static_cast<void>(driver.add_segment(20,30,0,30));
    return workspace::prepare_sheet_profile(doc,p,driver).document;
}
void motion_checks(){
    const auto angle=std::numbers::pi/2;
    const Strip part{"p",1.,20.,{{"left",32.},{"bend",4.4*angle,angle,4.},{"right",32.}}};
    const Setup set{"punch","die",16.,.5,2.,35.};
    const Operation op{"bend",0,false};
    const auto initial=part.fractions(false);
    // A previous turn puts the rear lip at 60 degrees. At 120 degrees
    // first contact moves from the lip corner inside the outer bend arc.
    for(const double turn:{std::numbers::pi/3.,2.*std::numbers::pi/3.}){
        auto folded=part;folded.width_mm=80.;
        folded.bands.push_back({"rear",4.4*turn,turn,4.});
        folded.bands.push_back({"lip",18.});
        auto state=folded.fractions(false);state[3]=1.;
        const auto stop=locate_backgauge(folded,state,op,set);
        const double x=32.+2.2*angle;
        near(stop.x,x+(turn<angle?5.*std::sin(turn)+18.*std::cos(turn):5.));
        near(stop.y,turn<angle?5.-5.*std::cos(turn)+18.*std::sin(turn):5.);
        near(stop.offset_z,28.);
        near(stop.position(.5),stop.x);near(stop.position(0.),stop.position(1.));
        near(locate_backgauge(folded,state,{"bend",0,true},set).x,x);
    }
    const auto at=[&](double f){return stroke(part,initial,op,set,Phase::Bend,f);};
    Tooling tools;
    const auto inspect=[&](bool forward){
        return verify_stroke(part,initial,op,set,tools,{},forward);
    };
    for(bool forward:{false,true})require(inspect(forward).verdict==Verdict::Clear,"Unobstructed L did not clear");
    {
        tools.backgauge=prototype_gauge;
        require(inspect(true).verdict==Verdict::Blocked,"Narrow blank accepted two wide stops");
        auto wide=part;wide.width_mm=80.;
        const auto g=locate_backgauge(wide,initial,op,set);
        near(g.y,.5);near(g.offset_z,28.);
        near(prototype_gauge.pitch(44.),20.);near(prototype_gauge.pitch(1000.),900.);
        auto alternate=prototype_gauge;alternate.bar_width=8.;alternate.max_pitch=50.;
        near(locate_backgauge(wide,initial,op,set,alternate).offset_z,25.);
        const auto blocks=g.blocks(g.x);
        near(blocks[0].low.z,-36.);near(blocks[1].high.z,36.);
        near(blocks[1].high.x,blocks[2].low.x);near(blocks[2].low.z,-500.);
        const auto run=[&]{return verify_stroke(wide,initial,op,set,tools,{},true).verdict;};
        require(run()==Verdict::Clear,"Mechanical gauge rejected flat blank");
        for(bool reverse:{false,true}){
            Operation step{"bend",0,reverse};
            const auto checked=verify_stroke(wide,initial,step,set,tools,{},true);
            require(checked.verdict==Verdict::Clear,"Front transfer failed");
            step.front=checked.front;
            const auto rear=reverse?0u:2u;
            const auto start=stroke(wide,initial,step,set,Phase::Insert,0.);
            const auto seated=stroke(wide,initial,step,set,Phase::Insert,1.);
            const auto pulled=stroke(wide,initial,step,set,Phase::Withdraw,1.);
            near(seated.point(rear,reverse?0.:1.,0.,0.).x,g.x);
            for(unsigned n=0;n<3;++n){
                near(start.point(n,0.,0.,0.).z,0.);
                near(pulled.point(n,0.,0.,0.).z,0.);
                near(start.point(n,0.,0.,0.).x+step.front.feed_mm,seated.point(n,0.,0.,0.).x);
            }
            // Check the underside of the rear cut through first contact,
            // including the very small angles where the skin initially
            // advances past the mid-surface. The stop stays at X.
            for(int j=0;j<=1000;++j){
                const double t=j/1000.;
                const auto p=stroke(wide,initial,step,set,Phase::Bend,t);
                near(p.stations[0].mid_length+p.stations[2].mid_length,64.);
                near(g.position(Phase::Bend,t),g.x);
                for(double d:{-.5,.5})
                    require(p.point(rear,reverse?0.:1.,d,0.).x<=g.x+1.e-9,"Rear edge penetrated stop");
                for(unsigned n=0;n<2;++n){
                    const auto a=p.point(n,1.,0.,0.),b=p.point(n+1,0.,0.,0.);
                    near(a.x,b.x);near(a.y,b.y);
                }
                if(!j||j==1000)near(p.stations[rear].mid_length,32.);
            }
            step.front.feed_mm-=1.;
            require(verify_stroke(wide,initial,step,set,tools,{},false).verdict!=Verdict::Clear,"Accepted a stale front path");
        }
        // This fixture misses both the blank at the start and the seated
        // blank. It intersects the incoming sheet between those poses.
        tools.bed={{"front",BRepPrimAPI_MakeBox(gp_Pnt(-46.,.3,-1.),1.,.4,2.).Shape()}};
        const auto blocked=verify_stroke(wide,initial,op,set,tools,{},true);
        require(blocked.verdict==Verdict::Blocked&&blocked.witness&&blocked.witness->phase==Phase::Insert&&
                blocked.witness->second=="front"&&blocked.witness->fraction>0.&&blocked.witness->fraction<1.,
                "Missed a front loading obstruction");
        tools.bed.clear();
        tools.backgauge->max_x=g.park_x-1.;
        require(run()==Verdict::Blocked,"Gauge retracted past travel limit");
        tools.backgauge=prototype_gauge;
        // Outside the workpiece, between the two extreme beam positions.
        tools.bed={{"fixture",BRepPrimAPI_MakeBox(gp_Pnt(150.,1.,200.),2.,2.,2.).Shape()}};
        require(run()==Verdict::Blocked,"Missed obstruction in carrier sweep");
        tools={};
    }
    // Interference confined to the last 0.2 mm of material in Z, midway
    // through forming. The same geometry beyond the end must not collide.
    const auto p=at(.5).stations[0].frame(.05).origin;
    for(double z:{11.,9.8}){
        tools.bed={{"stop",BRepPrimAPI_MakeBox(gp_Pnt(p.x-.5,p.y-.5,z),1.,1.,1.).Shape()}};
        for(bool forward:{false,true}){
            const auto v=inspect(forward);
            if(z>10.)require(v.verdict==Verdict::Clear,"Fixture beyond axial end blocked bend");
            else require(v.verdict==Verdict::Blocked&&v.witness&&v.witness->second=="stop"&&
                v.witness->first=="left"&&v.witness->phase==Phase::Bend&&
                v.witness->fraction>0.&&v.witness->fraction<1.,"Missed intermediate 3D obstruction");
        }
    }
    const auto finish=at(1.).stations.front().frame(.1).origin;
    tools.bed={{"catch",BRepPrimAPI_MakeBox(gp_Pnt(finish.x-.5,finish.y-.5,-20.),1.,1.,1.).Shape()}};
    const auto trap=inspect(true);
    require(trap.verdict==Verdict::Blocked&&trap.witness&&trap.witness->phase==Phase::Withdraw,
            "Missed trapped part outside the working station");
    const auto preview=preview_tooling(part,set,{});
    require(!preview.ram.triangles.empty()&&!preview.bed.triangles.empty(),"Missing tool visuals");
    const auto model=geometry(part,set,{},at(0.));
    gp_Trsf home;home.SetTranslation(gp_Vec(0.,-at(0.).punch_y,0.));
    tools={};
    tools.punch=Solid{"upper",model.ram[0].shape.Moved(TopLoc_Location(home))};
    tools.die=model.bed[0];
    require(inspect(true).verdict==Verdict::Clear,"Complete 3D tool pair rejected");
    TopoDS_Compound end_die;
    BRep_Builder builder;
    builder.MakeCompound(end_die);builder.Add(end_die,tools.die->shape);
    builder.Add(end_die,BRepPrimAPI_MakeBox(gp_Pnt(p.x-.5,p.y-.5,9.8),1.,1.,1.).Shape());
    tools.die=Solid{"end-die",end_die};
    const auto end_hit=inspect(true);
    require(end_hit.verdict==Verdict::Blocked&&end_hit.witness&&end_hit.witness->second=="end-die",
        "Solid end feature on die not checked");
    tools.die=model.bed[0];
    const auto notch=BRepPrimAPI_MakeBox(gp_Pnt(-1.,15.,-10.5),2.,18.,4.).Shape();
    tools.punch->shape=BRepAlgoAPI_Cut(tools.punch->shape,notch).Shape();
    require(inspect(true).verdict==Verdict::Clear,"Axially relieved punch failed");
    tools.punch->shape=BRepPrimAPI_MakeBox(gp_Pnt(-1.,8.,-10.),2.,8.,20.).Shape();
    require(inspect(true).verdict==Verdict::Unknown,"Nonworking punch accepted");
    const auto reversed=verify_stroke(part,initial,op,set,{},Limits{.05,1.e-6,0},false);
    require(reversed.verdict!=Verdict::Clear,"Unresolved interval accepted");
    auto short_leg=part;short_leg.bands.front().developed_mm=2.;
    require(verify_stroke(short_leg,initial,op,set,{},{},true).verdict==Verdict::Blocked,
            "Unsupported flange accepted");
    auto plus=part;
    plus.bands.back().developed_mm=145.;
    plus.bands.push_back({"bend2",4.4*angle,angle,4.});
    plus.bands.push_back({"end",22.});
    for(double sign:{1.,-1.}){
        plus.bands[3].turn_rad=sign*angle;
        Search search;search.setups={set};
        const auto plan=solve(plus,search,[&](const auto& state,const Operation& step,bool forward){
            return verify_stroke(plus,state,step,set,{},{},forward);
        });
        require(plan.operations.size()==2,sign>0?"U profile failed":"Z profile failed");
    }
    // A short flange needs the narrow V. A larger second bend does not
    // fit that opening and must be formed with the other station.
    auto varied=plus;
    varied.bands[0].developed_mm=5.1;
    varied.bands[3]={"large",12.4*angle,-angle,12.};
    auto narrow=set,wide=set;narrow.opening_mm=13.;wide.opening_mm=24.;
    const auto plan_for=[&](const Strip& input,std::vector<Setup> setups){
        Search search;search.setups=std::move(setups);
        return solve(input,search,[&](const auto& state,const Operation& step,bool forward){
            return verify_stroke(input,state,step,search.setups.at(step.setup),{},{},forward);
        });
    };
    require(plan_for(varied,{narrow}).status==Status::Infeasible&&
            plan_for(varied,{wide}).status==Status::Infeasible,"One unsuitable station accepted");
    const auto switched=plan_for(varied,{narrow,wide});
    require(switched.operations.size()==2&&switched.operations[0].setup!=switched.operations[1].setup,
            "Missing required tooling change");
    const Strip hat{"hat",1.,20.,{{"flange",32.},{"a",4.4*angle,angle,4.},{"web",85.},
        {"b",4.4*angle,-angle,4.},{"crown",145.},{"c",4.4*angle,-angle,4.},
        {"return",85.},{"d",4.4*angle,angle,4.},{"foot",32.}}};
    const auto path=plan_for(hat,{set});
    require(path.operations.size()==4,"Hat profile was not formed");
}
void run(){
    using namespace kernel::sheet_material;
    const auto doc=make_profile();
    const auto original=doc.serialized();
    const auto copy=document::PartDocument::from_serialized(original);
    const auto body=copy.body_history.active_body_id();
    const auto read=workspace::brake_profile(copy,body);
    require(read&&read->bands.size()==5,"Did not recognize a complete native U Profile");
    auto multi=copy;
    auto graph=multi.body_history;
    static_cast<void>(graph.create_body("Tool"));
    multi.set_body_history(graph);
    auto tool=document::PartDocument::create_imported_step_container("tool.step");
    multi.insert_history_entry(document::PartHistoryKind::Feature,tool.id);
    multi.history.push_back(tool);
    graph=multi.body_history;
    graph.activate(body);
    multi.set_body_history(graph);
    require(workspace::brake_profile(multi,body).value().bands==read->bands,
            "Tool Body after the active sheet hid its profile");
    graph.set_history_cursor(body,0);
    multi.set_body_history(graph);
    require(!workspace::brake_profile(multi,body),"Rolled-back sheet treated as complete");
    const auto& strip=*read;
    near(strip.width_mm,20.);near(strip.gauge_mm,1.);
    require(strip.bands==workspace::brake_profile(doc,body).value().bands,"Unstable bend identities");
    const auto a=strip.bands[1].id,b=strip.bands[3].id;
    const Setup set{"punch","die",16.,.5,2.,35.};
    for(int n=0;n<=100;++n){
        auto t=strip.fractions(false);t[3]=1.;
        const double f=n/100.;
        const auto placement=stroke(strip,t,{a,0,false},set,Phase::Bend,f);
        require(placement.supported,"V support missing");
        const auto& active=placement.stations[1];
        const auto& band=strip.bands[1];
        const double offset=band.inside_mm+.5*strip.gauge_mm-band.developed_mm/std::abs(band.turn_rad);
        near(active.mid_length-offset*std::abs(active.turn),band.developed_mm);
        near(active.frame(.5).origin.x,0.);
        near(active.frame(.5).origin.y+strip.gauge_mm/2,placement.punch_y);
        for(std::size_t j=1;j<placement.stations.size();++j){
            const auto end=placement.stations[j-1].frame(1.);
            const auto start=placement.stations[j].frame(0.);
            near(end.origin.x,start.origin.x);near(end.origin.y,start.origin.y);near(end.heading,start.heading);
        }
        const auto shoulder=active.frame(1.).at(placement.shoulder_run,-.5*strip.gauge_mm-set.shoulder_mm);
        near(shoulder.x,.5*set.opening_mm);near(shoulder.y,-set.shoulder_mm);
        const auto flipped=stroke(strip,t,{a,0,true},set,Phase::Bend,f);
        for(std::size_t j=0;j<strip.bands.size();++j){
            near(flipped.stations[j].start.origin.x,-placement.stations[j].start.origin.x);
            near(flipped.stations[j].start.origin.y,placement.stations[j].start.origin.y);
        }
    }
    const auto formed=pose(strip,strip.fractions(true));
    near(formed.back().frame(1.).origin.x,0.);
    near(std::abs(formed.back().frame(1.).origin.y),20.+2.*strip.bands[1].inside_mm+strip.gauge_mm);
    Search options;options.setups={set};options.first_valid=false;
    const auto feasible=[&](const auto& state,const Operation& step,bool forward)->Trial{
        // Withdrawal test available only during the forward pass. The first
        // backward solution fails and the planner must try the other order.
        if(forward&&step.bend==b&&state[1]==0.)return {Verdict::Blocked,Witness{b,"punch",Phase::Retract}};
        return {Verdict::Clear};
    };
    const auto result=solve(strip,options,feasible);
    require(result.status==Status::Optimal&&result.operations.size()==2&&result.operations[0].bend==a&&
            result.operations[1].bend==b&&!result.obstruction,"Did not backtrack after failed withdrawal");
    auto parallel=options;
    parallel.forward_workers=4;
    const auto concurrent=solve(strip,parallel,feasible);
    require(concurrent.status==result.status&&concurrent.operations==result.operations&&
            concurrent.cost==result.cost&&!concurrent.obstruction,"Concurrent checks changed the chosen route");
    options.locked={Operation{b,0,false},std::nullopt};
    const auto blocked=solve(strip,options,feasible);
    require(blocked.status==Status::Infeasible&&blocked.obstruction&&
            blocked.obstruction->before==strip.fractions(false)&&blocked.obstruction->operation.bend==b&&
            blocked.obstruction->contact.phase==Phase::Retract,"Lost the rejected trial or ignored locked order");
    parallel.locked=options.locked;
    const auto concurrent_blocked=solve(strip,parallel,feasible);
    require(concurrent_blocked.status==blocked.status&&concurrent_blocked.obstruction&&
            concurrent_blocked.obstruction->operation==blocked.obstruction->operation&&
            concurrent_blocked.obstruction->before==blocked.obstruction->before&&
            concurrent_blocked.obstruction->contact.phase==blocked.obstruction->contact.phase,
            "Concurrent checks changed the first obstruction");
    parallel.max_trials=3;
    const auto limited=solve(strip,parallel,feasible);
    require(limited.status==Status::Timeout&&limited.operations.empty()&&limited.trials<=parallel.max_trials,
            "Concurrent forward checks exceeded their budget");
    options.max_trials=1;
    require(solve(strip,options,feasible).status==Status::Timeout,"Budget exhaustion reported infeasible");
    options.max_trials=100;
    require(solve(strip,options,[](const auto&,const auto&,bool){return Trial{};}).status==Status::Unsupported,
            "An indeterminate collision test passed");
    auto modified=copy;
    for(auto& sketch:modified.sketches)if(sketch.owner_container_id==strip.bands.front().id)
        for(auto& point:sketch.points)if(!point.construction&&point.y>0.){point.x+=.1;break;}
    require(!workspace::brake_profile(modified,body),"Modified width silently treated as rectangular");
    auto stored=copy;
    document::BrakeStation station{"s1",{{"punch","ideal-punch","",-10.,20.,false}},
        {{"die","ideal-die","",-10.,20.,false}},16.,.5,2.,35.};
    document::BrakeStudy study{"first","Brake 01",body,"",.05,{station},{{a,"s1",false,true},{b,"s1",true,false}}};
    stored.brake_studies.push_back(study);
    study.id="second";study.name="Brake 02";study.order[0].reverse=true;
    stored.brake_studies.push_back(study);
    const auto checked=document::PartDocument::from_serialized(stored.serialized());
    require(checked.brake_studies==stored.brake_studies,"Study round trip failed");
    stored.brake_studies.push_back(study);
    bool rejected=false;
    try{static_cast<void>(stored.serialized());}catch(const std::invalid_argument&){rejected=true;}
    require(rejected,"Duplicate study IDs accepted");
    motion_checks();
    require(copy.serialized()==original,"Simulation changed source Part");
}
}
int main(){
    try{run();std::cout<<"Native brake strip, neutral layer, support, reversal and order checks passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
