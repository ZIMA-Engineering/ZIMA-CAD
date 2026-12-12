// Offline authoring of editable native examples. No alternate modeling or
// motion implementation: use the same commands and prepared solver as the UI.
#include <zima/workspace/mech_gear_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/face_milled_gear_parameters.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/face_milled_gear_domain.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/assembly/spatial_motion.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <numbers>
#include <chrono>
#include <algorithm>
#include <array>
#include <cmath>

using namespace zima;
namespace fs=std::filesystem;
namespace {
constexpr double pi=std::numbers::pi;
using Frame=kernel::RigidTransform;
using Kind=document::gear_geometry::Kind;
void check(bool yes,const char* why){if(!yes)throw std::runtime_error(why);}
Frame spin(double angle){return {kernel::inertia_frame({0,0,angle*180/pi}),{}};}
kernel::Vec3 angles(const Frame& f) {
    const auto& r=f.rotation;const double y=std::asin(std::clamp(-r[6],-1.,1.));
    const bool singular=std::abs(std::cos(y))<1e-10;
    kernel::Vec3 a{singular?0:std::atan2(r[7],r[8]),y,
        singular?std::atan2(-r[1],r[4]):std::atan2(r[3],r[0])};
    a={a.x*180/pi,a.y*180/pi,a.z*180/pi};
    const auto rebuilt=kernel::inertia_frame(a);
    for(unsigned i=0;i<9;++i)check(std::abs(rebuilt[i]-r[i])<1e-10,"Euler conversion changed the native frame");
    return a;
}
gp_Trsf transform(const Frame& f) {
    const auto& r=f.rotation;const auto& t=f.translation;gp_Trsf out;
    out.SetValues(r[0],r[1],r[2],t.x,r[3],r[4],r[5],t.y,r[6],r[7],r[8],t.z);return out;
}
document::HistoryContainer specimen(int example,unsigned member) {
    auto gear=workspace::create_mech_gear();auto& g=gear.mech_gear;
    if(example<2) {
        g.kind=Kind::Herringbone;g.teeth=member?40:20;g.helix_degrees=member?-25:25;
        document::assign_gear_parameter(gear,"gear_width",20);
        if(example==1){g.herringbone_groove=true;g.herringbone_groove_width=4;g.herringbone_groove_depth=.5;}
    }else if(example==2) {
        g.kind=member?Kind::InternalHelical:Kind::External;g.teeth=member?60:30;g.helix_degrees=25;
        if(member)g.tip_shortening=.1;else {g.cutter_radius=.25;g.thickness_reduction=.04;}
        for(auto& side:gear.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=4;}
    }else {
        const bool bevel=example==3;g.kind=bevel?Kind::SpiralBevel:Kind::Hypoid;
        g.module=bevel?2:2.96179995294723;g.teeth=bevel?20:5;g.mating_teeth=bevel?40:96;
        g.helix_degrees=bevel?35:65;g.cutter_depth=1.75;g.cutter_radius=.38;
        g.face_mill_offset=bevel?0:90;g.face_mill_radius=bevel?50:95.25;g.face_mill_point_width=bevel?1.5:2.1;
        if(member)document::assign_gear_parameter(gear,"gear_face_milled_wheel",1);
        for(auto& side:gear.feature.sides){side.operation=document::FeatureSideOperation::Extrusion;side.length=2.5;}
    }
    gear.name=member?"Driven gear":"Driving gear";return gear;
}
struct Member {document::PartDocument doc;std::vector<kernel::BodyResult> boundaries;TopoDS_Shape shape;double phase{};fs::path path;};
Member make_member(const fs::path& directory,int example,unsigned member) {
    const auto gear=specimen(example,member);Member out;
    out.path=directory/(std::string("GEX-")+std::to_string(example+1)+(member?"-driven.prtz":"-driver.prtz"));
    std::cout<<"Preparing "<<out.path.filename()<<std::endl;
    if(fs::exists(out.path)) {
        out.doc=document::PartDocument::load(out.path,&out.boundaries);
        const auto found=std::ranges::find(out.doc.history,document::FeatureKind::MechGear,&document::HistoryContainer::feature_kind);
        check(found!=out.doc.history.end()&&found->mech_gear==gear.mech_gear&&found->feature.sides==gear.feature.sides,
            "Existing example does not match the requested authored parameters");
    }else {
        auto part=document::PartDocument::create_default();part.name=gear.name;
        part.body_color=member?"#E7A53D":"#4B9FD6";part.document_units["Mass"]="kg";
        part.physical_parameters["MASS_DENSITY"]="7850";part.physical_parameter_units["MASS_DENSITY"]="kg/m^3";
        part.user_parameters["material"]="Steel";part.relations="mass = model.mass\n";
        static_cast<void>(part.body_history.create_body("Gear body"));
        part=workspace::prepare_mech_gear(part,gear,{});
        workspace::Workspace live;const auto id=part.document_id;live.add_part(std::move(part),{},out.path);
        workspace::PartCalculationPolicy policy;policy.refresh_physical_properties=true;
        static_cast<void>(workspace::regenerate_part(live,kernel::OcctKernel{},id,policy));
        out.doc=live.open_part(id)->session.document();out.boundaries=live.open_part(id)->session.calculated_boundaries();
        check(!out.boundaries.empty()&&out.boundaries.back().calculation_errors.empty()&&out.doc.reference_errors.empty(),"Example Part regeneration failed");
        out.doc.save(out.path,out.boundaries);
    }
    const auto values=document::physical_values(out.doc,out.boundaries);
    check(values.contains("model.mass")&&values.at("model.mass")>0,"Part mass/density is unavailable");
    out.shape=kernel::read_calculated_body_shape(out.boundaries.back());
    check(BRepCheck_Analyzer(out.shape,true,true).IsValid(),"Invalid example Part solid");
    out.phase=workspace::resolve_mech_gear_draft(gear,{}).sections.phase_degrees*pi/180;
    std::vector<kernel::BodyResult> cache;const auto reloaded=document::PartDocument::load(out.path,&cache);
    check(reloaded.serialized()==out.doc.serialized()&&!cache.empty(),"Part save/reopen changed authored state");
    return out;
}
std::array<Frame,2> construction(int example,const std::array<Member,2>& parts,double& ratio) {
    std::array<Frame,2> frames;
    if(example<2) {
        frames={spin(-pi/2-parts[0].phase),spin(pi/2-parts[1].phase-pi/40)};
        frames[1].translation.x=60/std::cos(25*pi/180);ratio=-.5;
    }else if(example==2) {
        frames={spin(-pi/2-parts[0].phase-pi/30),spin(-pi/2-parts[1].phase)};
        frames[0].translation.x=30/std::cos(25*pi/180);ratio=.5;
    }else {
        const auto params=document::gear_geometry::face_milled_parameters(specimen(example,0).mech_gear);
        const kernel::gearing::HypoidPitch pitch(params);ratio=pitch.ratio[1]/pitch.ratio[0];
        for(unsigned i=0;i<2;++i) {
            const auto& r=pitch.frame[i];const auto& a=pitch.apex[i];const double z=(i?pitch.R2:pitch.R1)*std::cos(i?pitch.delta2:pitch.delta1);
            frames[i]={{r[0][0],r[1][0],r[2][0],r[0][1],r[1][1],r[2][1],r[0][2],r[1][2],r[2][2]},
                {a[0]+r[2][0]*z,a[1]+r[2][1]*z,a[2]+r[2][2]*z}};
        }
        // Present the toothed side in the default isometric View. This common
        // rigid frame moves both bearings and preserves the conjugate pair.
        const Frame presentation{kernel::inertia_frame({180,0,0}),{}};
        for(auto& frame:frames)frame=presentation*frame;
    }
    for(const auto& f:frames)check(f.valid(),"Invalid construction frame");return frames;
}
void generate(const fs::path& root,int example) {
    const std::array names{"01-CNC-herringbone","02-Grooved-double-helical","03-Internal-helical","04-Spiral-bevel","05-Hypoid"};
    const auto directory=root/names.at(example);fs::create_directories(directory);
    const auto file=directory/(std::string("GEX-")+std::to_string(example+1)+"-mechanism.asmz");
    check(!fs::exists(file),"Refusing to overwrite an existing example Assembly");
    const auto start=std::chrono::steady_clock::now();std::cout<<"Authoring "<<directory<<std::endl;
    std::array<Member,2> parts{make_member(directory,example,0),make_member(directory,example,1)};
    double ratio{};const auto frames=construction(example,parts,ratio);
    auto doc=assembly::AssemblyDocument::create_default();doc.name=names.at(example);doc.relations="mass = model.mass\n";
    doc.document_units["Mass"]="kg";
    assembly::PlanarMechanismDefinition mechanism;mechanism.name="Gear pair motor";
    mechanism.kinematics=assembly::MechanismKinematics::Spatial;mechanism.drive_speed=pi/12;
    for(unsigned i=0;i<2;++i) {
        const auto& p=parts[i];auto c=assembly::AssemblyDocument::create_part_occurrence(p.doc.name,p.doc.document_id,p.path.filename(),p.boundaries.back());
        c.body_color=p.doc.body_color;c.density_kg_mm3=document::material_density_kg_mm3(p.doc);
        c.mass_volume_mm3=p.boundaries.back().volume;
        const auto a=angles(frames[i]);const auto t=frames[i].translation;
        c.placement.x=t.x;c.placement.y=t.y;c.placement.z=t.z;
        c.placement.rotation_x=a.x;c.placement.rotation_y=a.y;c.placement.rotation_z=a.z;
        auto axis=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Axis);
        axis.name=i?"Driven bearing axis":"Driving bearing axis";
        axis.origin=axis.entity_origin=t;axis.rotation=axis.absolute_rotation=a;
        axis.direction_axis="z";axis.direction=frames[i].direction({0,0,1});axis.display_size=12;
        doc.constructions.push_back(axis);doc.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Construction,axis.id);
        assembly::MechanismJoint joint;joint.name=i?"Driven bearing":"Driving bearing";
        joint.references=assembly::MechanismReferencePair{
            {assembly::MateReferenceKind::Axis,assembly::InstancePath{}.child(c.occurrence_id),p.doc.document_id+":origin","origin:axis:z"},
            {assembly::MateReferenceKind::Axis,{},axis.entity_id,"axis"}};
        mechanism.joints.push_back(joint);mechanism.components.push_back({c.occurrence_id,false,false});
        doc.components.push_back(std::move(c));
    }
    mechanism.driven_joint_id=mechanism.joints[0].id;
    assembly::MechanismCoupling coupling;coupling.first_joint=mechanism.joints[0].id;coupling.second_joint=mechanism.joints[1].id;coupling.value=ratio;
    mechanism.couplings.push_back(coupling);doc.mechanisms.push_back(mechanism);doc.synchronize_history();
    workspace::Workspace live;
    for(auto& p:parts)live.add_part(p.doc,p.boundaries,p.path);
    const auto id=doc.document_id;live.add_assembly(doc,file);
    workspace::PartCalculationPolicy policy;policy.refresh_physical_properties=true;
    workspace::regenerate_assembly(live,kernel::OcctKernel{},id,policy);
    doc=live.open_assembly(id)->session.document();
    const double mass=document::physical_values(parts[0].doc,parts[0].boundaries).at("model.mass")+
        document::physical_values(parts[1].doc,parts[1].boundaries).at("model.mass");
    check(std::abs(assembly::physical_values(doc).at("model.mass")-mass)<1e-10,"Assembly mass does not equal source masses");
    const auto candidate=directory/(std::string("GEX-")+std::to_string(example+1)+"-verification-candidate.asmz");
    check(!fs::exists(candidate),"An earlier unaccepted Assembly candidate needs review");
    doc.save(candidate);auto reopened=assembly::AssemblyDocument::load(candidate);
    check(reopened.mechanisms==doc.mechanisms,"Native mechanism did not reopen");
    assembly::AssemblySession session(reopened);assembly::PreparedSpatialMotion motion(session,mechanism.id);
    const auto stored=session.document().serialized();const auto calls=kernel::body_calculation_count.load();
    for(int step=-720;step<=720;++step) {
        const double q=step*pi/180;check(motion.move_to(session,q).valid(),"Motor motion failed");
        check(std::abs(motion.coordinate(1)-ratio*q)<1e-10,"Incorrect gear ratio or direction");
        for(unsigned i=0;i<2;++i) {
            const auto expected=frames[i]*spin(i?ratio*q:q);const auto& actual=motion.body_poses()[i];
            for(unsigned k=0;k<9;++k)check(std::abs(actual.rotation[k]-expected.rotation[k])<1e-10,"Motor changed native gear orientation");
            check(std::hypot(actual.translation.x-expected.translation.x,actual.translation.y-expected.translation.y,actual.translation.z-expected.translation.z)<1e-8,"Motor moved bearing position");
        }
    }
    motion.reset();check(session.document().serialized()==stored&&session.revision()==0&&kernel::body_calculation_count.load()==calls,
        "Transient motion changed native data or calculated geometry");
    double worst=0,negative=0;const double module=specimen(example,0).mech_gear.module;
    const double budget=example>=3?1e-4*std::pow(module,3):example==0?.003:1e-6;
    const auto overlap=[&](double q,double wrong) {
        std::array<TopoDS_Shape,2> shapes;
        for(unsigned i=0;i<2;++i)shapes[i]=BRepBuilderAPI_Transform(parts[i].shape,transform(frames[i]*spin(i?ratio*q+wrong:q)),true).Shape();
        BRepAlgoAPI_Common common;NCollection_List<TopoDS_Shape> a,b;a.Append(shapes[0]);b.Append(shapes[1]);
        common.SetArguments(a);common.SetTools(b);common.SetNonDestructive(true);common.SetRunParallel(true);common.SetFuzzyValue(1e-7);common.Build();
        check(common.IsDone()&&!common.HasErrors(),"Pair interference calculation failed");
        GProp_GProps v;BRepGProp::VolumeProperties(common.Shape(),v,1e-10);return std::abs(v.Mass());
    };
    const unsigned teeth=specimen(example,0).mech_gear.teeth;
    for(int step=-8;step<=8;++step) {
        const double v=overlap(step*pi/(8*teeth),0);worst=std::max(worst,v);
        std::cout<<"Pair phase "<<step<<" overlap="<<v<<std::endl;
        check(v<budget,"Gear pair exceeds its interference budget");
    }
    negative=overlap(0,.05);check(negative>10*budget,"Wrong-phase negative control failed to detect interference");
    nlohmann::json result{{"assembly",file.filename().string()},{"source_parts",{parts[0].path.filename().string(),parts[1].path.filename().string()}},
        {"ratio",ratio},{"driver_speed_rad_s",mechanism.drive_speed},{"motion_poses",1441},{"motion_body_calculations",0},
        {"interference_phases",17},{"maximum_overlap_mm3",worst},{"overlap_budget_mm3",budget},{"wrong_phase_overlap_mm3",negative},
        {"mass_kg",mass},{"density_kg_m3",7850},{"elapsed_seconds",std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()}};
    fs::rename(candidate,file);
    std::ofstream(directory/"verification.json")<<result.dump(2)<<'\n';std::cout<<result.dump()<<std::endl;
}
}
int main(int argc,char** argv){try{
    check(argc==3,"Usage: author_gear_mechanisms OUTPUT_DIRECTORY EXAMPLE_0_TO_4");
    generate(fs::absolute(argv[1]),std::stoi(argv[2]));
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}}
