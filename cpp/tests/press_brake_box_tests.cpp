#include <zima/workspace/press_brake_profile.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/history_operations.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/flat.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/command_host/host.hpp>
#include <zima/cam/press_brake_geometry.hpp>
#include <QTemporaryDir>
#include <zima/workspace/press_brake_station.hpp>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace zima;
using namespace cam::brake;
using namespace document;
void check(bool valid,const std::string& msg){if(!valid)throw std::runtime_error(msg);}
std::string uid(){return kernel::make_stable_id();}
PartDocument box(kernel::OcctKernel& engine,std::string& key){
    auto part=PartDocument::create_default();
    BodyHistoryGraph bodies;
    key=bodies.create_body("Box");
    part.set_body_history(bodies);
    workspace::Workspace live;
    live.add_part(part);live.activate(part.document_id);
    auto directory=std::filesystem::current_path();
    command_host::Host host(live,engine,directory);
    const auto run=[&](const char* command,commands::Json args){
        const auto result=host.execute({{"command",command},{"arguments",args}});
        check(result.ok,std::string(command)+" "+result.message);
        return result.data.at("container").get<std::string>();
    };
    const auto base=run("flat.create",{{"name","Base"},{"width_mm",120.},{"height_mm",120.},{"thickness_mm",1.}});
    const auto edge=[&](const std::string& owner,int side,double z){
        const auto g=sheet_attachment_reference_geometry(workspace::calculated_operation_input(
            live.open_part(part.document_id)->session,{})->mesh);
        const auto found=std::ranges::find_if(g.edges,[&](const auto& e){
            if(e.reference.owner_id!=owner||kernel::sheet_edge_role(e)!=kernel::SheetEdgeRole::Boundary)return false;
            const auto test=[&](kernel::Vec3 p){
                return std::abs(p.z-z)<1.e-7&&(z!=0.||std::abs((side%2?p.y:p.x)-(side<2?120.:0.))<1.e-7);
            };
            return test(e.points.front())&&test(e.points.back());
        });
        if(found==g.edges.end()){
            throw std::runtime_error("Missing edge on side "+std::to_string(side));
        }
        return found->reference.semantic_key;
    };
    for(int i=0;i<4;++i){
        auto bend=run("bend.create",{{"name","Bend "+std::to_string(i+1)},{"edge_owner",base},
            {"edge_key",edge(base,i,0.)},{"origin_midpoint",true},{"width_mm",116.},
            {"radius_mm",2.},{"angle_degrees",90.},{"k_factor",.4}});
        run("flat.create",{{"name","Wall "+std::to_string(i+1)},{"edge_owner",bend},
            {"edge_key",edge(bend,i,3.)},{"height_mm",22.}});
    }
    return live.open_part(part.document_id)->session.document();
}
double volume(const TopoDS_Shape& s){
    GProp_GProps properties;
    BRepGProp::VolumeProperties(s,properties,1.e-10,true,false);
    return properties.Mass();
}
double overlap(const Solid& a,const Solid& b){
    BRepAlgoAPI_Common common(a.shape,b.shape);
    check(common.IsDone()&&!common.HasErrors(),"Cannot verify overlap");
    return volume(common.Shape());
}
double distance(kernel::Vec3 a,kernel::Vec3 b){
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
void near(double a,double b){check(std::abs(a-b)<1.e-6,"Box dimension mismatch "+std::to_string(a)+" vs "+std::to_string(b));}
constexpr double angle=std::numbers::pi*.5;
constexpr double formed_volume=120.*120.+4.*116.*(22.+2.5*angle);
void poses(const Strip& strip,const Plan& plan,const Setup& setup,const Tooling& tools){
    auto before=strip.fractions(false);
    for(const auto& step:plan.operations){
        const auto i=strip.index(step.bend);
        auto p=stroke(strip,before,step,setup,Phase::Bend,0.);
        const auto stops=locate_backgauge(strip,before,step,setup);
        std::cout<<"Step "<<(i+1)/2<<" reverse "<<step.reversed<<" X "<<stops.x<<" Y "<<stops.y<<std::endl;
        auto g=geometry(strip,setup,tools,p);
        check(g.sheet.size()==9,"Missing a flap");
        if(step==plan.operations.front()){
            double sum=0.;
            for(const auto& solid:g.sheet)sum+=volume(solid.shape);
            near(sum,120.*120.+4.*116.*(22.+2.4*angle));
            Bnd_Box b;BRepBndLib::AddOptimal(g.ram.front().shape,b,false,false);
            near(b.CornerMax().X()-b.CornerMin().X(),12.);
            b.SetVoid();BRepBndLib::AddOptimal(g.bed.front().shape,b,false,false);
            near(b.CornerMax().Y()-b.CornerMin().Y(),90.);
        }
        for(double f:{0.,.5,1.}){
            const auto pose=stroke(strip,before,step,setup,Phase::Bend,f);
            near(std::abs(pose.stations[i].turn),angle*f);
            near(distance(pose.point(0,0.,0.,0.),pose.point(0,1.,0.,0.)),120.);
            for(std::size_t n=1;n<9;n+=2){
                near(distance(pose.point(n+1,0.,0.,0.),pose.point(n+1,1.,0.,0.)),22.);
                near(distance(pose.point(n,0.,0.,-58.),pose.point(n,0.,0.,58.)),116.);
                // Independent seam checks, including reverse traversal of
                // the wall across the base from the active one.
                const bool opposite=n==(i+4)%8;
                near(distance(pose.point(n,opposite?0.:1.,0.,0.),pose.point(n+1,opposite?1.:0.,0.,0.)),0.);
                const auto join=pose.point(n,opposite?1.:0.,0.,0.);
                near(distance(join,pose.point(0,.5,0.,0.)),60.);
                if(n!=i)near(std::abs(pose.stations[n].turn),before[n]*angle);
            }
        }
        if(step==plan.operations.back()){
            auto final=geometry(strip,setup,tools,stroke(strip,before,step,setup,Phase::Bend,1.));
            double sum=0.;
            for(const auto& solid:final.sheet){
                check(BRepCheck_Analyzer(solid.shape).IsValid(),"Invalid box solid");
                sum+=volume(solid.shape);
            }
            near(sum,formed_volume);
            for(double f:{.1,.25,.5,.75,.9}){
                const auto crossing=geometry(strip,setup,tools,stroke(strip,before,step,setup,Phase::Withdraw,f));
                for(const auto& s:crossing.sheet){
                    near(overlap(s,crossing.ram.front()),0.);
                    near(overlap(s,crossing.bed.front()),0.);
                }
            }
        }
        before[i]=1.;
    }
}
void prototype(const Strip& strip,const Setup& setup,const Tooling& tools){
    using namespace workspace::brake_station;
    const auto layout=suggest_punch(116.);
    near(layout.gap_mm,1.);near(layout.span(),116.);
    check(layout.valid()&&layout.stock.size()==3,"Invalid suggested set");
    check(suggest_punch(80.).gap_mm==0.&&suggest_punch(508.).stock==std::vector<std::size_t>{0},"Unneeded gap");
    check(!PunchLayout{{2,2}}.valid()&&!PunchLayout{{2,1}}.valid()&&
          !PunchLayout{{10,2}}.valid()&&!PunchLayout{{0,3}}.valid(),"Impossible combination");
    PunchLayout pair{{2,3},1.,1};
    check(pair.valid(),"Lost second 25");
    Tools items;
    arrange(items,pair,51.);
    check(items.size()==2&&items[0].id!=items[1].id&&read(items)==pair,"Lost duplicate identity");
    auto prior=items;arrange(items,pair,51.);
    check(items==prior,"ID churn");
    items[1].start_mm-=2.;check(!read(items),"Overlap accepted");
    auto g=geometry(strip,setup,tools,{});
    check(g.ram.size()==3,"Combined segments");
    Bnd_Box b;BRepBndLib::AddOptimal(g.bed.front().shape,b,false,false);
    near(b.CornerMin().Z(),-500.);near(b.CornerMax().Z(),500.);
    double length=0.;
    for(auto& solid:g.ram){
        b.SetVoid();BRepBndLib::AddOptimal(solid.shape,b,false,false);
        length+=b.CornerMax().Z()-b.CornerMin().Z();
    }
    near(length,115.);
    auto ends=tools;
    ends.layout={{1,10}};ends.segment_ids={"L","R"};
    auto test=strip;test.width_mm=200.;
    const auto cut=geometry(test,setup,ends,{});
    auto window=[](double z){return Solid{"sample",BRepPrimAPI_MakeBox(gp_Pnt(-1.,15.,z),2.,25.,10.).Shape()};};
    near(overlap(cut.ram[0],window(-99.)),0.);near(overlap(cut.ram[1],window(89.)),0.);
    near(overlap(cut.ram[0],window(-15.)),500.);near(overlap(cut.ram[1],window(5.)),500.);
    const auto blank=strip.fractions(false);
    Operation first{strip.bands[1].id};
    const auto p=stroke(strip,blank,first,setup,Phase::Insert,0.);
    check(p.travel_mm>585.,"Load does not clear long die");
    auto wrong=tools;wrong.layout.gap_mm=0.;
    check(verify_stroke(strip,blank,first,setup,wrong,{},true).verdict!=Verdict::Clear,"Short set accepted");
    for(bool reverse:{false,true}){
        first.reversed=reverse;
        auto stops=locate_backgauge(strip,blank,first,setup);
        const double x=reverse?120.+3.6*angle+22.:22.+1.2*angle;
        near(stops.x,x);near(stops.position(.5),x);
        near(stops.offset_z,46.);near(stops.y,.5);
        near(stops.position(0.),stops.park_x);near(stops.position(1.),stops.park_x);
    }
}
void verify_witness(const Strip& strip,const Obstruction& hit,const Setup& setup,const Tooling& tools){
    const auto& w=hit.contact;
    check(w.phase==Phase::Withdraw&&w.fraction>0.&&w.fraction<1.,"Expected mid-withdrawal collision");
    const auto pose=stroke(strip,hit.before,hit.operation,setup,w.phase,w.fraction);
    const auto g=geometry(strip,setup,tools,pose);
    const auto n=strip.index(w.first);
    const auto common=overlap(g.sheet.at(n),g.ram.front());
    std::cout<<"Withdrawal fraction "<<w.fraction<<", solid intersection "<<common<<" mm3\n";
    check(common>1.e-5,"Projected contact did not reach actual 3D solids");
    for(double f:{0.,1.}){
        auto end=geometry(strip,setup,tools,stroke(strip,hit.before,hit.operation,setup,w.phase,f));
        near(overlap(end.sheet.at(n),end.ram.front()),0.);
    }
}
}
int main(int argc,char** argv)try{
    kernel::OcctKernel engine;
    std::string key;
    if(argc>=3&&std::string(argv[2])=="converted"){
        auto part=PartDocument::load(std::filesystem::path(argv[1]));
        key=part.body_history.order().front();
        const auto src=workspace::brake_profile(part,key);
        check(src&&src->converted,"Converted box not recognized");
        const auto& strip=*src;
        std::cout<<"Spans "<<strip.base_span(1)<<" "<<strip.base_span(3)<<", wall "<<strip.bands[2].developed_mm<<std::endl;
        near(strip.width_mm,288.);near(strip.gauge_mm,3.);
        near(std::min(strip.base_span(1),strip.base_span(3)),188.);
        Tooling tools;tools.slim_punch=true;tools.die78=true;tools.backgauge=prototype_gauge;
        Search search;
        BrakeStudy study{uid(),"Box 01",key,prototype_id,.05,{},{}};
        for(auto n:{1,3}){
            const auto w=strip.punch_span(n);
            BrakeStation st{uid(),{{uid(),"slim-punch","",-.5*w,w,false}},{{uid(),"die-78","",-500.,1000.,false}},24.,.5,3.,80.};
            study.stations.push_back(st);
            search.setups.push_back(workspace::brake_station::setup(st));
        }
        const auto plan=solve(strip,search,[&](const auto& state,const Operation& step,bool forward){
            return verify_stroke(strip,state,step,search.setups[step.setup],tools,{},forward);
        });
        std::cout<<"Box trials "<<plan.trials<<" operations "<<plan.operations.size()<<" status "<<int(plan.status)<<std::endl;
        check(plan.operations.size()==4,"Converted box sequence failed");
        auto state=strip.fractions(false);
        for(const auto& op:plan.operations){
            const auto& st=study.stations.at(op.setup);
            const auto& setup=search.setups.at(op.setup);
            const auto n=strip.index(op.bend);
            study.order.push_back({op.bend,st.id,op.reversed,false});
            near(setup.punch_length_mm,strip.punch_span(n));
            const auto p=stroke(strip,state,op,setup,Phase::Bend,1.);
            near(p.width(strip,n,1.),strip.base_span(n)+6.);
            near(p.width(strip,n,.5),strip.base_span(n)+3.*std::sqrt(2.));
            const auto shapes=geometry(strip,setup,tools,p);
            for(const auto& band:shapes.sheet)check(BRepCheck_Analyzer(band.shape).IsValid(),"Invalid converted sheet");
            state[n]=1.;
        }
        if(argc>3){
            const std::filesystem::path path(argv[3]);
            check(!std::filesystem::exists(path),"Refusing to overwrite box");
            part.brake_studies.push_back(study);
            DocumentSession session(part,workspace::calculate_part_with_resolved_references(engine,part));
            session.document().save(path,session.calculated_boundaries());
            const auto cold=PartDocument::load(path);
            check(cold.brake_studies==part.brake_studies&&workspace::brake_profile(cold,key).has_value(),"Lost converted study");
        }
        return 0;
    }
    auto part=box(engine,key);
    auto src=workspace::brake_profile(part,key);
    check(src.has_value(),"Box not recognized");
    auto& strip=*src;
    check(strip.four_wall_box&&strip.bands.size()==9,"Expected four branches");
    near(strip.width_mm,116.);near(strip.gauge_mm,1.);
    for(std::size_t n=1;n<9;n+=2){
        near(strip.bands[n].inside_mm,2.);
        near(strip.bands[n].developed_mm,2.4*angle);
    }
    {
        auto r=strip;
        r.converted=Strip::ConvertedBox{288.,188.,2.};
        r.width_mm=288.;r.bands[0].developed_mm=188.;r.validate();
        for(auto n:{1,3,5,7})for(bool flip:{false,true}){
            const auto span=n%4==1?288.:188.;
            near(r.punch_span(n),span-2.);
            const Setup s{"p","d",16.,.5,2.,55.,1000.,span-2.};
            const auto p=stroke(r,r.fractions(false),{r.bands[n].id,0,flip},s,Phase::Bend,.5);
            near(p.width(r,0,0.),span);
            near(p.width(r,n,0.),span);near(p.width(r,n,1.),span+4.);
            const auto opposite=(n+4)%8;
            near(p.width(r,opposite,1.),span);near(p.width(r,opposite,0.),span+4.);
            near(p.width(r,n+1,0.),span+4.);
            near(p.width(r,(n+2)%8+1,0.),(n%4==1?188.:288.)+4.);
        }
    }
    auto changed=part;
    changed.history.back().suppressed=true;
    check(!workspace::brake_profile(changed,key),"Accepted a missing wall");
    changed=part;
    changed.history[1].bend.corner[0]=1.;
    check(!workspace::brake_profile(changed,key),"Accepted a modified corner");
    Tooling tools;tools.slim_punch=true;tools.die78=true;
    for(bool use_press:{false,true}){
    if(argc==2&&use_press)continue;
    if(argc==3&&!use_press)continue;
    for(double lift:{35.,27.}){
        BrakeStation st{uid(),{{uid(),"slim-punch","",-58.,116.,false}},{{uid(),"die-78","",-58.,116.,false}},16.,.5,2.,lift};
        if(use_press){
            tools.backgauge=prototype_gauge;
            tools.layout={{8,6,2},1.,1};
            workspace::brake_station::arrange(st.punches,tools.layout,strip.width_mm);
            workspace::brake_station::fit(st,strip.width_mm,true);
            tools.segment_ids.clear();
            for(auto& segment:st.punches)tools.segment_ids.push_back(segment.id);
        }
        const auto setup=workspace::brake_station::setup(st);
        if(use_press&&lift==35.)prototype(strip,setup,tools);
        Search options;options.setups={setup};
        const auto start=std::chrono::steady_clock::now();
        auto plan=solve(strip,options,[&](const auto& state,const Operation& step,bool forward){
            return verify_stroke(strip,state,step,setup,tools,{},forward);
        });
        std::cout<<"Lift "<<lift<<" trials "<<plan.trials<<" operations "<<plan.operations.size()
            <<" status "<<int(plan.status)<<" ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<std::endl;
        BrakeStudy study{uid(),lift==35.?"Box 35":"Box 27",key,use_press?prototype_id:"",.05,{st},{}};
        if(lift==35.){
            check(plan.operations.size()==4,"No box sequence");
            poses(strip,plan,setup,tools);
            for(const auto& op:plan.operations)study.order.push_back({op.bend,st.id,op.reversed,false});
        }else{
            check(plan.obstruction&&plan.operations.empty(),"No interference");
            verify_witness(strip,*plan.obstruction,setup,tools);
            auto lower=setup;lower.lift_mm=18.;
            const auto& trial=*plan.obstruction;
            const auto contact=verify_stroke(strip,trial.before,trial.operation,lower,tools,{},true);
            check(contact.witness&&contact.witness->phase==Phase::Insert,"Missed a loading collision");
            for(const auto& step:part.brake_studies.front().order)study.order.push_back({step.bend_id,st.id,step.reverse,false});
        }
        part.brake_studies.push_back(study);
    }
    }
    auto calc=workspace::calculate_part_with_resolved_references(engine,part);
    DocumentSession session(part,calc);
    QTemporaryDir tmp;
    check(tmp.isValid(),"Missing output directory");
    const auto path=argc>=2?std::filesystem::path(argv[1]):std::filesystem::path(tmp.path().toStdWString())/"Box.prtz";
    check(!std::filesystem::exists(path),"Refusing to overwrite an existing example");
    session.document().save(path,session.calculated_boundaries());
    auto reopened=PartDocument::load(path);
    auto restored=workspace::brake_profile(reopened,key);
    check(restored&&restored->bands==strip.bands&&reopened.brake_studies==part.brake_studies,"Box identity lost");
    kernel::OcctKernel cold;
    auto again=workspace::calculate_part_with_resolved_references(cold,reopened);
    check(!again.empty()&&std::ranges::all_of(again,[](const auto& v){return v.calculation_errors.empty();}),"Regeneration");
    const auto shape=kernel::read_calculated_body_shape(again.back());
    check(BRepCheck_Analyzer(shape).IsValid(),"Invalid native box");
    near(volume(shape),formed_volume);
    std::cout<<"Four-wall box, clearance, interference and reopening passed\n";
    return 0;
}catch(std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
