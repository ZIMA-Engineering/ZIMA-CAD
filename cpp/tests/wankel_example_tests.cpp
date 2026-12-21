#include <zima/mechanisms/load_history.hpp>
#include <zima/mechanisms/wankel_chamber.hpp>
#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/native_pitch_reference.hpp>
#include <zima/assembly/pitch_transmission_geometry.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/part_document.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <zima/sketcher/equation_curve.hpp>

#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <gp_Ax1.hxx>

#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>

namespace {
using namespace zima;
using namespace assembly;
using namespace document;
using kernel::Vec3;
namespace fs=std::filesystem;
constexpr double pi=std::numbers::pi,R=105.,ecc=15.,width=80.,rise=21.;
constexpr double halfChord=R*.5*std::numbers::sqrt3;
constexpr double arcRadius=(halfChord*halfChord+rise*rise)/(2*rise);
constexpr double centerDistance=arcRadius-rise-R*.5;

void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
Vec3 polar(double r,double t){return {r*std::cos(t),r*std::sin(t),0};}
Vec3 plus(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 wall(double t){return plus(polar(R,t),polar(ecc,3*t));}
void near(Vec3 a,Vec3 b) {
    check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1.e-7,"Orbit or contact error");
}

void verify_loads() {
    using namespace zima::analysis;
    using Axis=LoadAxis;
    using Q=LoadQuantity;
    const auto time=LoadHistory::create(Axis::Seconds,Q::ForceN,{{0,0},{.5,50},{2,-10}});
    check(time&&time->evaluate(-1)==0.&&time->evaluate(.25)==25.&&time->evaluate(1.25)==20.&&
        time->evaluate(3)==-10.&&!time->evaluate(NAN),"Time history or endpoint hold");
    const auto fixed=LoadHistory::create(Axis::Seconds,Q::HeatPowerW,{{1,37}});
    check(fixed&&fixed->evaluate(-1)==37.&&fixed->evaluate(10)==37.,"Constant power");
    const auto repeat=LoadHistory::create(Axis::Degrees,Q::CurrentA,{{-10,0},{10,20},{90,0}},true);
    check(repeat&&!repeat->evaluate(1)&&repeat->evaluate(0,-90)==20.&&repeat->evaluate(33,50)==10.&&
        repeat->evaluate(1000,190)==0.&&repeat->evaluate(4,200)==10.,"Signed angle or cycle boundary");
    check(!LoadHistory::create(Axis::Seconds,Q::ForceN,{})&&
        !LoadHistory::create(Axis::Seconds,Q::ForceN,{{2,1},{2,2}})&&
        !LoadHistory::create(Axis::Seconds,Q::ForceN,{{3,1},{2,2}})&&
        !LoadHistory::create(Axis::Seconds,Q::ForceN,{{3,1},{4,2}},true)&&
        !LoadHistory::create(Axis::Seconds,Q::ForceN,{{0,NAN}})&&
        !LoadHistory::create(Axis::Seconds,Q::ForceN,{{INFINITY,0}}),"Invalid history accepted");

    using Chamber=mechanisms::WankelChamber;
    const auto pressure=LoadHistory::create(Axis::Degrees,Q::PressureMPa,
        {{0,0},{90,.1},{225,.1},{360,0},{1080,0}},true);
    check(pressure&&pressure->evaluate(0,-855)==.1,"Pressure pulse");
    const auto dead=Chamber::evaluate(pi/2,.1),peak=Chamber::evaluate(5*pi/4,.1);
    check(std::abs(dead.torque_nm)<1.e-10&&std::abs(peak.inward_force_n-1454.92267836)<1.e-6&&
        std::abs(peak.torque_nm-21.82384018)<1.e-6,"Projected force or moment arm");
    for(int n=-360;n<=1080;n+=5) {
        const auto theta=n*pi/180.,p=*pressure->evaluate(0,n);
        const auto state=Chamber::evaluate(theta,p);
        constexpr double h=1.e-5;
        const double dv=(Chamber::evaluate(theta+h,0.).volume_cm3-Chamber::evaluate(theta-h,0.).volume_cm3)/(2*h);
        check(state.volume_cm3>0&&std::abs(state.torque_nm-p*dv)<1.e-7,"Virtual work mismatch");
        double total=0.;
        for(int k=0;k<3;++k) total+=Chamber::evaluate(theta+2*k*pi,.1).torque_nm;
        check(std::abs(total)<1.e-10,"Uniform pressure did net work");
        if(n%45)continue;
        // Independent polygon integral along the authored wall and the rotor arc.
        double area=0.;
        const auto alpha=theta/3+pi/3,half=std::asin(halfChord/arcRadius);
        const auto center=plus(polar(ecc,theta),polar(-centerDistance,alpha));
        auto last=wall(theta/3);
        auto edge=[&](Vec3 v){area+=.5*(last.x*v.y-last.y*v.x);last=v;};
        constexpr int count=8192;
        for(int i=1;i<=count;++i)edge(wall(theta/3+2*pi*i/(3*count)));
        for(int i=1;i<=count;++i)edge(plus(center,polar(arcRadius,alpha+half*(1.-2.*i/count))));
        check(std::abs(area*width/1000.-state.volume_cm3)<.0001,"Chamber volume mismatch");
    }
}

void frame(sketcher::Sketch& s) {
    static_cast<void>(sketcher::set_equation(s,{},
        {"radius*cos(t)+ecc*cos(3*t)","radius*sin(t)+ecc*sin(3*t)","0","2*pi","radius = 105\necc = 15"}));
    constexpr double x=121,y=92,r=20;
    (void)s.add_segment(-x,-y-r,x,-y-r);
    (void)s.add_arc(x,-y,x,-y-r,x+r,-y);
    (void)s.add_segment(x+r,-y,x+r,y);
    (void)s.add_arc(x,y,x+r,y,x,y+r);
    (void)s.add_segment(x,y+r,-x,y+r);
    (void)s.add_arc(-x,y,-x,y+r,-x-r,y);
    (void)s.add_segment(-x-r,y,-x-r,-y);
    (void)s.add_arc(-x,-y,-x-r,-y,-x,-y-r);
    for(double a:{-x,x})for(double b:{-y,y})(void)s.add_circle(a,b,7.);
    for(double a:{-1.,1.}) {
        (void)s.add_circle(a*131.,0.,5.);
        (void)s.add_circle(0.,a*101.,5.);
    }
}
void rotor(sketcher::Sketch& s,bool geared) {
    for(int k=0;k<3;++k) {
        const double t=k*2*pi/3;
        const auto first=polar(R,t),last=polar(R,t+2*pi/3);
        const auto center=polar(-centerDistance,t+pi/3);
        (void)s.add_arc(center.x,center.y,first.x,first.y,last.x,last.y);
        const auto port=polar(geared?66:58,t);
        (void)s.add_circle(port.x,port.y,12.);
    }
    (void)s.add_circle(0.,0.,32.);
}

void bind_gears(AssemblyDocument& doc,const fs::path& dir) {
    auto& motion=doc.mechanisms.front();
    auto& pair=motion.couplings.front();
    auto& pitch=pair.pitch_transmission.emplace();
    std::array<NativePitchCircle,2> circles;
    for(int i=0;i<2;++i) {
        const auto& member=doc.components[i?2:3];
        const auto part=PartDocument::load(dir/(i?"Rotor.prtz":"Pinion.prtz"));
        const auto gear=std::ranges::find_if(part.history,[](const auto& f){return f.feature_kind==FeatureKind::MechGear;});
        check(gear!=part.history.end(),"Missing native gear");
        auto& support=i?pitch.second:pitch.first;
        support={part.document_id,{gear->id,std::string(gear_pitch_centerline_key),InstancePath{{member.occurrence_id}}.encoded()}};
        const auto resolved=resolve_occurrence_pitch_circle(doc,part,support.reference);
        check(bool(resolved.value),"Unavailable Wankel pitch circle");
        circles[i]=resolved.value->circle;
    }
    const auto geometry=inspect_pitch_transmission(pitch.kind,circles[0],circles[1]);
    check(geometry.issue==PitchTransmissionIssue::None,"Wankel gears cannot mesh");
    const auto match=match_gear_joints(doc,motion,pitch,circles);
    check(match&&match->reverse_relative_rate,"Cannot infer shaft and rotor from Wankel gears");
    pair.first_joint=match->first;
    pair.second_joint=match->second;
    pair.value=-geometry.same_axis_rate_ratio;
}

// Write only into a new directory. The regular regression reads committed files.
void write(const fs::path& dir,bool geared) {
    check(fs::create_directories(dir),"Output directory already exists");
    kernel::OcctKernel kernel;
    auto doc=AssemblyDocument::create_default();
    doc.name=geared?"Wankel-Geared":"Wankel";
    PlanarMechanismDefinition motion;
    motion.name="Wankel 3:1";
    motion.kinematics=MechanismKinematics::Spatial;
    std::string journal;
    for(int i=0;i<(geared?4:3);++i) {
        auto part=PartDocument::create_default();
        part.name=i==0?"Housing":i==1?"Eccentric":i==3?"Pinion":"Rotor";
        part.body_color=i==0?"#658299":i==1?"#E59D44":i==3?"#497D91":"#B9D2D7";
        document::BodyHistoryGraph graph;
        (void)graph.create_body(part.name);
        const auto extrude=[&](const char* name,double depth,auto draw,bool subtract=false) {
            auto s=sketcher::Sketch::create_default();
            s.name=name;
            draw(s);
            auto feature=PartDocument::create_extrusion_container(s.id);
            feature.name=name;
            if(subtract)feature.combine_mode=CombineMode::Subtract;
            feature.extrusion.extent_mode=ProfileExtentMode::Symmetric;
            feature.extrusion.length_forward=depth*.5;
            s.owner_container_id=feature.id;
            graph.insert({PartHistoryKind::Feature,feature.id});
            part.sketches.push_back(std::move(s));
            part.history.push_back(std::move(feature));
        };
        if(i==0)extrude("Epitrochoid",width,frame);
        if(i==2)extrude("Three flanks",width,[&](auto& sketch){rotor(sketch,geared);});
        if(geared&&(i==2||i==3)) {
            part.set_body_history(graph);
            auto gear=workspace::create_mech_gear();
            auto& p=gear.mech_gear;
            p.module=1.5;
            if(i==2) {
                gear.name="Internal ring";
                gear.placement.z=width/2;
                p.kind=gear_geometry::Kind::Internal;
                p.teeth=60;
                p.tip_shortening=.1;
                p.rim_thickness=5.;
            } else {
                gear.name="Stationary pinion";
                gear.feature.sides[0].length=9.;
                p.teeth=40;
                p.cutter_radius=.25;
                p.thickness_reduction=.04;
            }
            part=workspace::prepare_mech_gear(part,gear,{});
            graph=part.body_history;
            if(i==3)extrude("Shaft clearance and witness hole",24.,[](auto& s){
                (void)s.add_circle(0.,0.,14.);
                (void)s.add_circle(0.,21.,2.5);
            },true);
        }
        if(i==1) {
            extrude("Journal",width,[](auto& s){(void)s.add_circle(ecc,0.,31.8);});
            extrude("Shaft",118.,[](auto& s){(void)s.add_circle(0.,0.,13.);});
            // The round shaft would look stationary in a front view. The two
            // witness holes make relative motion visible without a display overlay.
            if(geared)extrude("Shaft witness hole",120.,[](auto& s){
                (void)s.add_circle(8.,0.,2.5);
            },true);
            auto axis=PartDocument::create_construction(ConstructionKind::Axis);
            axis.name="Journal axis";
            axis.origin={ecc,0,0};
            axis.direction={0,0,1};
            journal=axis.entity_id;
            graph.insert({PartHistoryKind::Construction,axis.id});
            part.constructions.push_back(axis);
        }
        part.set_body_history(graph);
        part.resolve_constructions();
        std::cout<<"Calculating "<<part.name<<std::endl;
        auto calculated=geared&&i>=2?workspace::calculate_part_with_resolved_references(kernel,part)
                                     :kernel.evaluate_history(part.kernel_operations());
        check(!calculated.empty()&&calculated.back().calculation_errors.empty(),"Part did not regenerate");
        auto& current=calculated.back();
        auto solid=current.body_boundaries.empty()?current:current.body_boundaries.at(graph.active_body_id()).back();
        kernel.ensure_body_properties(solid);
        check(solid.volume>0.,"Empty body");
        const auto path=dir/(part.name+".prtz");
        part.save(path,calculated);
        auto item=AssemblyDocument::create_part_occurrence(part.name,part.document_id,path,calculated.back());
        item.body_color=part.body_color;
        item.grounded=i==0||i==3;
        if(i==3) {
            item.placement.z=width/2+.5;
            // Each generated gear has a reference flank on +X. Offset the
            // stationary member by half a tooth for tooth-to-space alignment.
            item.placement.rotation_z=-180./40;
        }
        if(i==2)item.placement.x=ecc;
        motion.components.push_back({item.occurrence_id,item.grounded,false});
        doc.components.push_back(std::move(item));
    }
    const auto axis=[&](int i,bool offset=false) {
        const auto& c=doc.components[i];
        return MateReference{MateReferenceKind::Axis,InstancePath{{c.occurrence_id}},
            offset?journal:c.source_document_id+":origin",offset?"axis":"origin:axis:z"};
    };
    for(int i=1;i<=2;++i) {
        MechanismJoint j;
        j.kind=MechanismJointKind::Revolute;
        j.name=i==1?"Shaft":"Rotor";
        j.references=MechanismReferencePair{axis(i),axis(i-1,i==2)};
        motion.joints.push_back(j);
    }
    MechanismCoupling pair;
    pair.first_joint=motion.driven_joint_id=motion.joints[0].id;
    pair.second_joint=motion.joints[1].id;
    // The second pivot rides on the shaft. Its coordinate is relative to that shaft.
    if(!geared)pair.value=-2./3.;
    motion.couplings.push_back(pair);
    doc.mechanisms={motion};
    if(geared)bind_gears(doc,dir);
    doc.synchronize_history();
    doc.save(dir/(doc.name+".asmz"));
}

// For R>3e the polar angle along the wall increases strictly. Bisect around
// the radial direction with no reference to the CAD spline or a display mesh.
double radial_gap(Vec3 p) {
    const auto theta=std::atan2(p.y,p.x);
    double lo=theta-pi/2,hi=theta+pi/2;
    for(int n=0;n<40;++n) {
        const auto mid=(lo+hi)*.5;
        const auto w=wall(mid);
        (p.x*w.y-p.y*w.x<0?lo:hi)=mid;
    }
    const auto w=wall((hi+lo)*.5);
    return std::hypot(w.x,w.y)-std::hypot(p.x,p.y);
}

TopoDS_Shape regenerate_solid(const fs::path& path) {
    auto part=PartDocument::load(path);
    kernel::OcctKernel engine;
    auto result=workspace::calculate_part_with_resolved_references(engine,part);
    check(!result.empty()&&result.back().calculation_errors.empty(),"Gear regeneration failed");
    auto shape=kernel::read_calculated_body_shape(result.back().body_boundaries.at(part.body_history.active_body_id()).back());
    check(BRepCheck_Analyzer(shape).IsValid(),"Invalid gear body");
    return shape;
}

void check_engagement(const fs::path& dir,AssemblySession& session,PreparedSpatialMotion& player) {
    auto ring=regenerate_solid(dir/"Rotor.prtz");
    auto pinion=regenerate_solid(dir/"Pinion.prtz");
    const auto overlap=[&](double angle,double error) {
        check(player.move_to(session,angle).valid(),"Cannot evaluate gear position");
        const auto place=[&](int i,const TopoDS_Shape& part,double correction) {
            const auto& pose=player.body_poses().at(i);
            const auto o=pose.point({}),x=pose.point({1,0,0});
            gp_Trsf transform;
            transform.SetRotation(gp_Ax1({},gp_Dir(0,0,1)),std::atan2(x.y-o.y,x.x-o.x)+correction);
            transform.SetTranslationPart(gp_Vec(o.x,o.y,o.z));
            return BRepBuilderAPI_Transform(part,transform,true).Shape();
        };
        BRepAlgoAPI_Common common(place(2,ring,0),place(3,pinion,error));
        check(common.IsDone()&&!common.HasErrors(),"Cannot intersect meshing teeth");
        GProp_GProps props;
        BRepGProp::VolumeProperties(common.Shape(),props);
        return std::abs(props.Mass());
    };
    // Nine shaft degrees advance both gears one pitch in the carrier frame.
    for(int i=0;i<=12;++i) {
        const double volume=overlap(2*pi*i/(40*12),0.);
        std::cout<<"phase "<<i<<" interference (mm3) "<<volume<<std::endl;
        check(volume<1e-6,"Pinion intersects rotor");
    }
    check(overlap(0.,pi/40)>.1,"Half-tooth error must cause solid interference");
}

void verify(const fs::path& dir,bool geared) {
    const auto housing=PartDocument::load(dir/"Housing.prtz");
    const auto& s=housing.sketches.at(0);
    check(s.bsplines.at(0).equation.has_value(),"Missing editable housing equation");
    const auto surface=sketcher::sketch_curve_geometry(s,s.bsplines.front().id);
    const auto doc=AssemblyDocument::load(dir/(geared?"Wankel-Geared.asmz":"Wankel.asmz"));
    check(doc.components.size()==(geared?4:3)&&doc.mechanisms.size()==1,"Missing components");
    const auto& m=doc.mechanisms.front();
    const auto& pair=m.couplings.at(0);
    check(bool(pair.pitch_transmission)==geared,"Wrong drive type");
    std::optional<DocumentSession> pinion,ring;
    std::vector<PitchMotionSource> sources;
    if(geared) {
        auto matched=doc;
        bind_gears(matched,dir);
        check(matched.mechanisms==doc.mechanisms,"Persisted pitch references or bearing identities changed");
        pinion.emplace(PartDocument::load(dir/"Pinion.prtz"));
        ring.emplace(PartDocument::load(dir/"Rotor.prtz"));
        sources={{pair.id,false,&*pinion},{pair.id,true,&*ring}};
        auto stale=doc;
        stale.mechanisms.front().couplings.front().value=123.;
        AssemblySession old(stale);
        PreparedSpatialMotion current(old,m.id,{},false,sources);
        check(current.move_to(old,.6).valid()&&std::abs(current.coordinate(1)+.4)<1.e-10,"Cached ratio drove the rotor");
        auto reversed=stale;
        auto& c=reversed.mechanisms.front().couplings.front();
        std::swap(c.first_joint,c.second_joint);
        std::swap(c.pitch_transmission->first,c.pitch_transmission->second);
        AssemblySession swapped(reversed);
        std::array<PitchMotionSource,2> opposite{{{pair.id,true,&*pinion},{pair.id,false,&*ring}}};
        PreparedSpatialMotion inverse(swapped,m.id,{},false,opposite);
        check(inverse.move_joint(swapped,1,-.4).valid()&&std::abs(inverse.coordinate(0)-.6)<1.e-10,"Reverse gear order failed");
        bool missing=false;
        try {PreparedSpatialMotion broken(old,m.id);}catch(const MotionPreparationError&){missing=true;}
        check(missing,"Missing Wankel gear source was ignored");
    }
    AssemblySession session(doc);
    PreparedSpatialMotion player(session,m.id,{},false,sources);
    if(geared)check_engagement(dir,session,player);
    for(int n=-36;n<=1080;++n) {
        const auto theta=n*pi/180.;
        check(player.move_to(session,theta).valid(),"Cannot drive shaft");
        const auto& poses=player.body_poses();
        const auto center=polar(ecc,theta);
        near(poses.at(1).point({ecc,0,0}),center);
        if(geared) {
            near(poses.at(1).point({}),{});
            near(poses.at(1).point({8.,0.,59.}),plus(polar(8.,theta),{0.,0.,59.}));
            near(poses.at(3).point({}),{0.,0.,width/2+.5});
            near(poses.at(3).point({0.,21.,0.}),plus(polar(21.,pi/2-pi/40),{0.,0.,width/2+.5}));
        }
        near(poses.at(2).point({}),center);
        for(int k=0;k<3;++k) {
            const auto angle=2*k*pi/3;
            const auto apex=poses.at(2).point(polar(R,angle));
            const auto t=theta/3+angle;
            near(apex,wall(t));
            const auto u=t/(2*pi);
            near(apex,kernel::bspline_value(surface,u-std::floor(u)));
            if(n%3)continue;
            for(int j=-39;j<=39;++j) {
                const auto a=angle+pi/3;
                const auto p=plus(polar(-centerDistance,a),polar(arcRadius,a+j*std::asin(halfChord/arcRadius)/40.));
                check(radial_gap(poses.at(2).point(p))>0.,"Rotor flank intersects housing");
            }
        }
    }
    std::cout<<"Wankel shaft, orbit, housing equation and all three tips passed\n";
}
}
int main(int argc,char** argv) {
    try {
        check(argc>=2,"Expected example directory [--geared] [--write]");
        const bool geared=argc>=3&&std::string_view(argv[2])=="--geared";
        const bool create=std::string_view(argv[argc-1])=="--write";
        check(argc==2+geared+create,"Unexpected option");
        const auto dir=fs::absolute(fs::u8path(argv[1]));
        if(create)write(dir,geared);
        verify_loads();
        verify(dir,geared);
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
