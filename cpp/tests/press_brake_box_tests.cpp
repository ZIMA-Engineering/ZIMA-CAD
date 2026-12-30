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
#include <BRepAdaptor_Surface.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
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
        if(tools.backgauge){
            check(step.front.feed_mm>stops.x&&step.front.pull_mm>0.,"Missing front transfer");
            for(double f:{0.,.25,.5,.75,1.}){
                const auto load=stroke(strip,before,step,setup,Phase::Insert,f);
                const auto exit=stroke(strip,before,step,setup,Phase::Withdraw,f);
                const auto end=stroke(strip,before,step,setup,Phase::Bend,1.);
                for(std::size_t n=0;n<strip.bands.size();++n){
                    auto expected=p.point(n,.2,.1,1.);
                    expected.x-=(1.-f)*step.front.feed_mm;
                    near(distance(expected,load.point(n,.2,.1,1.)),0.);
                    auto out=end.point(n,.2,.1,1.);
                    out.y+=step.front.raise_mm*std::min(1.,2.*f);
                    out.x-=step.front.pull_mm*std::max(0.,2.*f-1.);
                    near(distance(out,exit.point(n,.2,.1,1.)),0.);
                }
            }
        }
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
    for(double t:{0.,.04,.08,.12,.20,.32,.45,.5,.61,.64,.70,.74,.84,.97,1.}){
        const auto frame=prototype_cycle(t);
        const auto stops=locate_backgauge(strip,blank,first,setup);
        const double x=stops.position(t);
        if(t<.12){
            check(frame.positioning&&frame.phase==Phase::Insert&&frame.fraction==0.,"Loading before positioning");
            near(x,std::lerp(stops.park_x,stops.x,t/.12));
        }else if(t<=.64)near(x,stops.x);
        else if(t>=.74)near(x,stops.park_x);
        else near(x,std::lerp(stops.x,stops.park_x,(t-.64)/.1));
    }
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
// Independently intersect the actual finger and beam solids with the
// moving box. Sample closely after first contact when the rear skin
// would penetrate the stationary fingers without tangent sliding.
void check_front_contacts(const Strip& strip,Search search,Tooling tools){
    for(auto& station:search.setups)station.lift_mm=89.6;
    search.setups.back().opening_mm=16.;
    search.forward_workers=4;
    const auto at=[&](const Setup& setup){
        auto t=tools;
        t.die_half_width_mm=std::max(20.,setup.opening_mm*.5+10.);
        return t;
    };
    const auto plan=solve(strip,search,[&](const auto& state,const Operation& step,bool forward){
        const auto& setup=search.setups.at(step.setup);
        return verify_stroke(strip,state,step,setup,at(setup),{},forward);
    });
    check(plan.operations.size()==5,"Incomplete front-loading plan");
    auto before=strip.fractions(false);
    for(const auto& step:plan.operations){
        const auto& setup=search.setups.at(step.setup);
        const auto stops=locate_backgauge(strip,before,step,setup);
        for(double t:{0.,.06,.12,.19,.3,.32,.4,.46,.4601,.461,.463,.465,.47,.48,
                      .51,.55,.59,.63,.64,.65,.69,.74,.78,.79,.84,.9,.95,1.}){
            const auto frame=prototype_cycle(t);
            const auto p=stroke(strip,before,step,setup,frame.phase,frame.fraction);
            const auto g=geometry(strip,setup,at(setup),p);
            const auto blocks=stops.blocks(stops.position(t));
            for(std::size_t n=0;n<blocks.size();++n){
                const auto& [a,b]=blocks[n];
                Solid obstacle{"gauge",BRepPrimAPI_MakeBox(gp_Pnt(a.x,a.y,a.z),gp_Pnt(b.x,b.y,b.z)).Shape()};
                bool contact=false;
                for(const auto& band:g.sheet){
                    Bnd_Box bounds;BRepBndLib::AddOptimal(band.shape,bounds,false,false);
                    if(bounds.CornerMax().X()<a.x-.1||bounds.CornerMax().Z()<a.z-.1||
                       bounds.CornerMin().Z()>b.z+.1)continue;
                    BRepExtrema_DistShapeShape dist(band.shape,obstacle.shape);
                    check(dist.IsDone(),"Cannot check rear finger clearance");
                    if(dist.Value()>1.e-6)continue;
                    contact=true;
                    near(overlap(band,obstacle),0.);
                }
                if(t==.32&&n<2)check(contact,"Blank failed to seat against both stops");
            }
        }
        before[strip.index(step.bend)]=1.;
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
    if(argc==3&&std::string(argv[2])=="profile-return"){
        auto part=PartDocument::load(std::filesystem::path(argv[1]));
        key=part.body_history.order().front();
        const auto src=workspace::brake_profile(part,key);
        check(src&&src->converted&&src->returns.size()==1&&src->bands.size()==11,
              "Missing converted box with an attached return Profile");
        const auto& strip=*src;
        const auto* bend=part.find_container(strip.bands[9].id);
        auto* lip=part.find_container(strip.bands[10].id);
        check(bend&&lip&&bend->sheet_profile_binding.parent_id==lip->sheet_profile_binding.parent_id,
              "Return lost one of its authored children");
        const auto* parent=part.find_container(bend->sheet_profile_binding.parent_id);
        check(parent&&parent->sheet_profile.master_feature_id==bend->id&&
              parent->placement.references.front().owner_id==strip.bands[strip.root_bend(9)+1].id,
              "Return lost its wall");
        near(strip.bands[10].developed_mm,40.);
        Search search;
        for(auto n:{1,3,9})search.setups.push_back({"p","d",24.,.5,3.,80.,1000.,strip.punch_span(n)});
        const auto plan=solve(strip,search,[&](const auto&,const Operation& op,bool){
            const auto length=search.setups.at(op.setup).punch_length_mm;
            return Trial{length==strip.punch_span(strip.index(op.bend))?Verdict::Clear:Verdict::Blocked};
        });
        check(plan.operations.size()==5,"Missing return operation");
        auto state=strip.fractions(false);
        for(const auto& op:plan.operations){
            const auto i=strip.index(op.bend);
            if(i==strip.root_bend(9))check(state[9]==1.,"Wall formed before return");
            for(bool rev:{false,true}){
                const auto p=stroke(strip,state,{op.bend,op.setup,rev},search.setups.at(op.setup),Phase::Bend,.5);
                near(std::abs(p.stations[i].turn),std::numbers::pi*.25);
                near(p.width(strip,9,.5),strip.punch_span(9));
            }
            state[i]=1.;
        }
        auto before=strip.fractions(true);
        const auto root=strip.root_bend(9);
        before[root]=0.;
        const Operation wall{strip.bands[root].id,1,false};
        auto setup=search.setups[1];
        setup.lift_mm=89.6;
        for(auto type:{DeepPunch::H163,DeepPunch::H250}){
            Tooling tools;tools.deep=type;tools.die78=true;tools.die_half_width_mm=22.;
            tools.backgauge=prototype_gauge;
            check_front_contacts(strip,search,tools);
            Limits straight;straight.allow_shift=false;
            const auto trial=verify_stroke(strip,before,wall,setup,tools,straight,false);
            check(trial.verdict==Verdict::Blocked&&trial.witness&&trial.witness->phase==Phase::Retract&&
                  trial.witness->first==lip->id&&trial.witness->second==setup.punch,"Lost lip contact on retract");
            const auto& w=*trial.witness;
            const auto g=geometry(strip,setup,tools,stroke(strip,before,wall,setup,w.phase,w.fraction));
            check(overlap(g.sheet.at(10),g.ram.front())>1.e-6,"Missing real punch intersection on retract");
            auto low=setup;low.lift_mm=54.;
            const auto hit=verify_stroke(strip,before,wall,low,tools,{},false);
            check(hit.verdict==Verdict::Blocked&&hit.witness,"Missing low-lift contact");
            auto rejected=wall;rejected.front=hit.front;rejected.withdrawal=hit.withdrawal;
            verify_witness(strip,{rejected,before,*hit.witness},low,tools);
            const auto clear=verify_stroke(strip,before,wall,setup,tools,{},true);
            check(clear.verdict==Verdict::Clear&&clear.withdrawal.shift_mm>0.&&clear.withdrawal.raise_mm>0.,
                  "Missing coordinated retraction");
            auto op=wall;op.withdrawal=clear.withdrawal;op.front=clear.front;
            const auto reverse=verify_stroke(strip,before,op,setup,tools,{},false);
            check(reverse.verdict==Verdict::Clear&&reverse.withdrawal==clear.withdrawal,"Reverse verification changed the exit");
            auto tampered=op;tampered.withdrawal.pull_mm=0.;
            check(verify_stroke(strip,before,tampered,setup,tools,{},true).verdict!=Verdict::Clear,
                  "An unchecked exit was accepted");
            const auto first=stroke(strip,before,op,setup,Phase::Bend,1.);
            const auto& exit=clear.withdrawal;
            const auto gauge=locate_backgauge(strip,before,op,setup);
            for(auto phase:{Phase::Retract,Phase::Withdraw})for(double t:{0.,.125,.25,.375,.5,.625,.75,.875,1.}){
                const auto p=stroke(strip,before,op,setup,phase,t);
                const bool pull=phase==Phase::Withdraw;
                near(p.punch_y-first.punch_y,setup.lift_mm*(pull?1.:t));
                const double dx=pull?exit.shift_mm-t*exit.pull_mm:exit.shift_mm*std::clamp(4.*t-2.,0.,1.);
                const double dy=exit.raise_mm*(pull?1.:std::clamp(4.*t-1.,0.,1.));
                for(std::size_t n=0;n<strip.bands.size();++n)for(double u:{0.,.5,1.}){
                    const auto a=first.point(n,u,1.,2.),b=p.point(n,u,1.,2.);
                    near(b.x-a.x,dx);near(b.y-a.y,dy);near(b.z,a.z);
                }
                if(!pull&&t<.5)continue;
                const auto solids=geometry(strip,setup,tools,p);
                for(const auto& band:solids.sheet){
                    Bnd_Box bounds;BRepBndLib::AddOptimal(band.shape,bounds,false,false);
                    check(bounds.CornerMax().X()+.05<gauge.park_x&&bounds.CornerMin().Y()>.05,
                          "The shifted sheet did not clear the die or parked gauge");
                    BRepExtrema_DistShapeShape dist(band.shape,solids.ram.front().shape);
                    check(dist.IsDone()&&dist.Value()>.05,"Shifted sheet touched the punch");
                    if(pull&&t==1.)check(bounds.CornerMax().X()<-50.,"Sheet did not fully exit");
                }
            }
        }
        lip->sheet_profile_binding.reversed=!lip->sheet_profile_binding.reversed;
        check(!workspace::brake_profile(part,key),"Accepted reversed return binding");
        lip->sheet_profile_binding.reversed=!lip->sheet_profile_binding.reversed;
        lip->suppressed=true;
        check(!workspace::brake_profile(part,key),"Accepted incomplete return");
        std::cout<<"Attached Profile, five bends and both orientations verified\n";
        return 0;
    }
    if(argc==4&&std::string(argv[2])=="returns"){
        const auto dest=std::filesystem::path(argv[3]);
        check(!std::filesystem::exists(dest),"Refusing to overwrite the return example");
        auto part=PartDocument::load(std::filesystem::path(argv[1]));
        // The example can stay open alongside the source Part.
        part=PartDocument::from_serialized(part.serialized({},DocumentCopyIdentity{uid(),argv[1],dest}));
        part.name="Box-10";
        key=part.body_history.order().front();

        near(part.history.front().feature.sides[0].length,50.);
        part.history.front().feature.sides[0].length=44.;

        auto result=workspace::calculate_part_with_resolved_references(engine,part);
        check(!result.empty()&&result.back().calculation_errors.empty(),"Shorter walls failed");
        const auto id=part.document_id;
        workspace::Workspace live;
        live.add_part(std::move(part),std::move(result));live.activate(id);
        auto cwd=std::filesystem::current_path();command_host::Host host(live,engine,cwd);
        auto session=[&]()->auto&{return live.open_part(id)->session;};
        session().activate_body(key);
        auto edge=[&](double z,double y){
            const auto* input=workspace::calculated_operation_input(session(),{});
            check(input,"No active geometry");
            const auto g=sheet_attachment_reference_geometry(input->mesh);

            for(const auto& e:g.edges){
                if(e.points.empty()||kernel::sheet_edge_role(e)!=kernel::SheetEdgeRole::Boundary)continue;
                const auto a=e.points.front(),b=e.points.back();
                if(std::abs(a.x-b.x)<280.)continue;

                if(std::abs(a.z-z)+std::abs(b.z-z)+std::abs(a.y-y)+std::abs(b.y-y)<1.e-6)return e.reference;
            }
            throw std::runtime_error("Missing top edge");
        };
        auto run=[&](const char* command,commands::Json args){
            const auto r=host.execute({{"command",command},{"arguments",args}});
            check(r.ok,std::string(command)+" "+r.message);
        };
        for(int i:{0,1}){
            const auto a=edge(44.,i?200.:0.);
            run("bend.create",{{"name",i?"Return 2":"Return 1"},{"edge_owner",a.owner_id},{"edge_key",a.semantic_key},
                {"origin_midpoint",true},{"width_mm",294.},{"radius_mm",3.},{"angle_degrees",90.},{"k_factor",.5}});
            const auto b=edge(50.,i?194.:6.);
            run("flat.create",{{"name",i?"Lip 2":"Lip 1"},{"edge_owner",b.owner_id},{"edge_key",b.semantic_key},{"height_mm",7.}});
        }
        check(session().calculated_boundaries().back().calculation_errors.empty(),"Invalid returned sheet");
        session().document().save(dest,session().calculated_boundaries());
        return 0;
    }
    if(argc>=3&&std::string(argv[2])=="simulate-returns"){
        auto part=PartDocument::load(std::filesystem::path(argv[1]));
        key=part.body_history.order().front();
        const auto src=workspace::brake_profile(part,key);
        check(src&&src->returns.size()==2,"Return conversion failed");
        const auto& strip=*src;
        near(strip.bands[2].developed_mm,38.);
        near(strip.bands[10].developed_mm,7.);
        const auto gooseneck=argc>=4&&std::string(argv[3])=="goose";
        Search search;
        BrakeStudy study{uid(),gooseneck?"Box 10 - Gooseneck":"Box 10 - Straight",key,prototype_id,.05,{},{}};
        for(auto n:{1,3,9}){
            const auto w=strip.punch_span(n);
            BrakeStation st{uid(),{{uid(),gooseneck&&n==1?"gooseneck-78":"slim-punch","",-.5*w,w,false}},
                {{uid(),"die-78","",-500.,1000.,false}},n==9?16.:24.,.5,3.,80.};
            study.stations.push_back(st);
            search.setups.push_back(workspace::brake_station::setup(st));
        }
        const auto plan=solve(strip,search,[&](const auto& state,const Operation& step,bool forward){
            Tooling tools;tools.gooseneck=gooseneck&&step.setup==0;tools.slim_punch=!tools.gooseneck;
            tools.die78=true;tools.backgauge=prototype_gauge;
            tools.die_half_width_mm=std::max(20.,search.setups[step.setup].opening_mm*.5+10.);
            return verify_stroke(strip,state,step,search.setups[step.setup],tools,{},forward);
        });
        check(plan.operations.size()==6,"Return stroke failed");
        for(const auto& op:plan.operations)
            study.order.push_back({op.bend,study.stations.at(op.setup).id,op.reversed,false});
        const auto& op=plan.operations.back();
        const auto& setup=search.setups.at(op.setup);
        auto state=strip.fractions(true);
        state[strip.index(op.bend)]=0.;
        Tooling tools;tools.gooseneck=gooseneck;tools.slim_punch=!gooseneck;
        tools.die78=true;tools.backgauge=prototype_gauge;tools.die_half_width_mm=22.;
        const auto p=stroke(strip,state,op,setup,Phase::Retract,1.);
        const auto edge=[&](std::size_t n){return p.point(n+1,strip.root_bend(n)==p.active_bend?1.:0.,0.,0.);};
        near(distance(edge(9),edge(11)),174.);
        const auto mid=p.stations[0].frame(.5);
        const auto a=edge(9);
        near(std::abs((a.y-mid.origin.y)*std::cos(mid.heading)-(a.x-mid.origin.x)*std::sin(mid.heading)),47.);
        near(distance(p.point(4,1.,0.,0.),p.point(8,1.,0.,0.)),297.);
        for(auto phase:{Phase::Retract,Phase::Withdraw})for(double t:{.1,.5,1.}){
            const auto g=geometry(strip,setup,tools,stroke(strip,state,op,setup,phase,t));
            check(g.sheet.size()==13&&BRepCheck_Analyzer(g.ram.front().shape).IsValid(),"Invalid tool or missing lip");
            for(std::size_t i=9;i<13;++i){
                check(BRepCheck_Analyzer(g.sheet[i].shape).IsValid(),"Invalid return");
                near(overlap(g.sheet[i],g.ram.front()),0.);
            }
        }
        auto low=setup;low.lift_mm=25.;
        const Operation plain{op.bend,op.setup,op.reversed};
        const auto collision=verify_stroke(strip,state,plain,low,tools,{},true);
        check(collision.verdict==Verdict::Blocked&&collision.witness,"Missed obstruction with short lift");
        check(collision.witness->phase==Phase::Withdraw,"Expected front withdrawal interference");
        const auto& w=*collision.witness;
        auto rejected=op;rejected.front=collision.front;rejected.withdrawal=collision.withdrawal;
        const auto blocked=geometry(strip,low,tools,stroke(strip,state,rejected,low,w.phase,w.fraction));
        check(overlap(blocked.sheet.at(strip.index(w.first)),blocked.ram.front())>1.e-5,"Missing solid intersection");
        low.lift_mm=48.;
        Limits axial;axial.allow_tilt=false;
        const auto trapped=verify_stroke(strip,state,plain,low,tools,axial,true);
        check(trapped.verdict==Verdict::Blocked&&trapped.witness,"Expected a trapped box");
        rejected.front=trapped.front;rejected.withdrawal=trapped.withdrawal;
        verify_witness(strip,{rejected,state,*trapped.witness},low,tools);
        check(!op.withdrawal.tilt_rad,"Unexpected tilt at 80 mm");
        search.setups.front()=low;
        const auto tilted=solve(strip,search,[&](const auto& fractions,const Operation& step,bool forward){
            auto tool=tools;
            tool.gooseneck=gooseneck&&step.setup==0;tool.slim_punch=!tool.gooseneck;
            const auto& station=search.setups.at(step.setup);
            tool.die_half_width_mm=std::max(20.,station.opening_mm*.5+10.);
            return verify_stroke(strip,fractions,step,station,tool,{},forward);
        });
        check(tilted.operations.size()==6&&tilted.operations.back().withdrawal.tilt_rad>0.,"Missing rotated exit");
        const auto original=study;
        state=strip.fractions(false);
        study.order.clear();
        study.name+=" 48";
        study.stations.front().lift_mm=48.;
        for(const auto& step:tilted.operations){
            study.order.push_back({step.bend,study.stations.at(step.setup).id,step.reversed,false});
            const auto& path=step.withdrawal;
            if(path.tilt_rad>0.){
                std::cout<<"Bend "<<strip.index(step.bend)<<" raise "<<path.raise_mm<<" tilt "
                         <<path.tilt_rad*180./std::numbers::pi<<" pull "<<path.pull_mm<<std::endl;
                const auto start=stroke(strip,state,step,low,Phase::Retract,1.);
                for(double u:{0.,.125,.25,.375,.5,.625,.75,1.}){
                    const auto p=stroke(strip,state,step,low,Phase::Withdraw,u);
                    const auto g=geometry(strip,low,tools,p);
                    for(std::size_t n=0;n<g.sheet.size();++n){
                        const auto a=p.point(n,.5,0.,0.);
                        if(!u)near(distance(a,start.point(n,.5,0.,0.)),0.);
                        near(distance(a,p.point(0,.5,0.,0.)),distance(start.point(n,.5,0.,0.),start.point(0,.5,0.,0.)));
                        near(overlap(g.sheet[n],g.ram.front()),0.);
                        if(u>0.)near(overlap(g.sheet[n],g.bed.front()),0.);
                        if(u==1.)check(a.x<-tools.die_half_width_mm,"Incomplete front exit");
                    }
                }
            }
            state[strip.index(step.bend)]=1.;
        }
        if(argc>5&&std::string(argv[5])=="tilt"){
            const auto path=std::filesystem::path(argv[4]);
            check(!std::filesystem::exists(path),"Refusing to overwrite example");
            part.brake_studies={study};
            part.save(path,workspace::calculate_part_with_resolved_references(engine,part),
                      DocumentCopyIdentity{uid(),argv[1],path});
            const auto cold=PartDocument::load(path);
            check(cold.brake_studies==part.brake_studies&&workspace::brake_profile(cold,key).has_value(),"Lost tilted study");
            return 0;
        }
        study=original;
        if(argc>4){
            const auto path=std::filesystem::path(argv[4]);
            check(!std::filesystem::exists(path),"Refusing to overwrite example");
            part.brake_studies.push_back(study);
            DocumentSession session(part,workspace::calculate_part_with_resolved_references(engine,part));
            session.document().save(path,session.calculated_boundaries());
            const auto cold=PartDocument::load(path);
            check(cold.brake_studies==part.brake_studies&&workspace::brake_profile(cold,key).has_value(),"Lost returns");
        }
        return 0;
    }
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
    for(const auto deep:{DeepPunch::H163,DeepPunch::H250}){
        const bool tall=deep==DeepPunch::H250;
        Tooling tools;tools.deep=deep;tools.die78=true;
        Setup setup{"p","d",16.,.5,3.,35.,1000.,116.};
        const auto p=stroke(strip,strip.fractions(false),{strip.bands[1].id,0,false},setup,Phase::Insert,1.);
        const auto g=geometry(strip,setup,tools,p);
        const auto& shape=g.ram.front().shape;
        Bnd_Box b;BRepBndLib::AddOptimal(shape,b,false,false);
        near(b.CornerMin().X(),-50.);near(b.CornerMax().X(),10.);
        near(b.CornerMin().Y(),p.punch_y);near(b.CornerMax().Y()-p.punch_y,tall?250.:163.);
        near(b.CornerMax().Z()-b.CornerMin().Z(),116.);
        const double throat=tall?22.:21.;
        BRepClass3d_SolidClassifier solid(shape);
        for(double delta:{-.01,.01}){
            solid.Perform(gp_Pnt(-throat+delta,p.punch_y+80.,0.),1.e-7);
            check(solid.State()==(delta<0.?TopAbs_IN:TopAbs_OUT),"Incorrect relief on the feed side");
        }
        int noses=0;
        for(TopExp_Explorer face(shape,TopAbs_FACE);face.More();face.Next()){
            const BRepAdaptor_Surface s(TopoDS::Face(face.Current()));
            if(s.GetType()!=GeomAbs_Cylinder)continue;
            ++noses;
            near(s.Cylinder().Radius(),3.);
            near(s.Cylinder().Location().Y()-p.punch_y,3.);
            near(s.LastUParameter()-s.FirstUParameter(),(tall?95.:100.)*std::numbers::pi/180.);
        }
        check(noses==1,"Missing circular nose");
        setup.nose_mm=2.;
        bool rejected=false;
        try{(void)geometry(strip,setup,tools,p);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Accepted a different radius on a fixed R3 tool");
    }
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
        r.returns={{1,292.},{5,292.}};
        r.bands.insert(r.bands.end(),{{"r1",2.4*angle,angle,2.},{"lip1",7.},
                                     {"r2",2.4*angle,angle,2.},{"lip2",7.}});
        r.validate();
        Search search;
        for(auto n:{1,3,9})search.setups.push_back({"p","d",16.,.5,2.,55.,1000.,r.punch_span(n)});
        const auto plan=solve(r,search,[&](const auto&,const Operation& op,bool){
            const auto length=search.setups.at(op.setup).punch_length_mm;
            return Trial{length==r.punch_span(r.index(op.bend))?Verdict::Clear:Verdict::Blocked};
        });
        check(plan.operations.size()==6,"Missing return operation");
        auto state=r.fractions(false);
        Tooling neck;neck.gooseneck=true;neck.die78=true;
        const auto& setup=search.setups.front();
        check(verify_stroke(r,state,{r.bands[1].id,0,false},setup,neck,{},true).verdict==Verdict::Unknown,
              "Certified a wall before forming its lip");
        int group=0;
        for(const auto& op:plan.operations){
            const auto i=r.index(op.bend);
            check(r.forming_group(i)==group++/2,"Unsafe return order");
            for(bool rev:{false,true}){
                const auto p=stroke(r,state,{op.bend,op.setup,rev},search.setups.at(op.setup),Phase::Bend,.5);
                near(std::abs(p.stations[i].turn),angle*.5);
                for(auto j:{9,11}){
                    const bool opposite=r.root_bend(j)==(p.active_bend+4)%8;
                    const auto end=opposite?0.:1.;
                    near(distance(p.point(j,end,0.,0.),p.point(j+1,1.-end,0.,0.)),0.);
                    near(distance(p.point(j,1.-end,0.,0.),p.point(r.root_bend(j)+1,end,0.,0.)),0.);
                    near(p.width(r,j,.5),292.);
                }
            }
            state[i]=1.;
        }
        const auto& last=plan.operations.back();
        state[r.index(last.bend)]=0.;
        auto low=setup;low.lift_mm=12.;
        const auto hit=verify_stroke(r,state,last,low,neck,{},true);
        check(hit.verdict==Verdict::Blocked&&hit.witness,"Missing low-lift collision");
        auto wide=search.setups.back();wide.opening_mm=24.;
        check(verify_stroke(r,r.fractions(false),plan.operations.front(),wide,neck,{},true).verdict==Verdict::Blocked,
              "Unsupported short lip accepted");
        auto invalid=r;invalid.returns.back().parent=3;
        check(solve(invalid,search,[](const auto&,const auto&,bool){return Trial{Verdict::Clear};}).operations.empty(),
              "Accepted adjacent returns");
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
        // The tall end wall crossed the punch in the 27 mm side exit.
        // On the prototype it stays outside the tool ends throughout.
        if(lift==35.||use_press){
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
