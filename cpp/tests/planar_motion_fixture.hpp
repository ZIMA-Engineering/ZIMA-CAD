#pragma once
#include "profile_solid_fixture.hpp"
#include <zima/assembly/planar_motion.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/inertia.hpp>
#include <numbers>

namespace zima::test::motion_fixture {
using namespace zima::assembly;
using kernel::Vec3;
using kernel::Matrix3;
constexpr double pi=std::numbers::pi;
inline void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
inline Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 sub(Vec3 a,Vec3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline double norm(Vec3 p){return std::hypot(p.x,p.y,p.z);}
inline void near(Vec3 a,Vec3 b,const char* text){check(norm(sub(a,b))<2e-7,text);}
inline Matrix3 multiply(const Matrix3& a,const Matrix3& b){Matrix3 out{};for(int i=0;i<3;++i)for(int j=0;j<3;++j)for(int k=0;k<3;++k)out[3*i+j]+=a[3*i+k]*b[3*k+j];return out;}
inline void pose(PartOccurrence& item,Vec3 p,const Matrix3& rotation) {
    auto& out=item.placement;out.x=p.x;out.y=p.y;out.z=p.z;
    out.rotation_y=std::atan2(-rotation[6],std::hypot(rotation[0],rotation[3]))*180/pi;
    out.rotation_x=std::atan2(rotation[7],rotation[8])*180/pi;
    out.rotation_z=std::atan2(rotation[3],rotation[0])*180/pi;
}
struct Fixture {AssemblyDocument document;std::array<std::string,4> tips;Matrix3 frame;Vec3 origin;double size;int branch;bool axes;};
inline std::array<mechanisms::PlanarPose,4> oracle(double theta,double size,int branch) {
    const mechanisms::Point2 a{20*size*std::cos(theta),20*size*std::sin(theta)},d{80*size,0};
    const double dx=d[0]-a[0],dy=d[1]-a[1],distance=std::hypot(dx,dy),b_length=70*size,c_length=60*size;
    const double along=(b_length*b_length-c_length*c_length+distance*distance)/(2*distance);
    const double h=branch*std::sqrt(b_length*b_length-along*along);
    const mechanisms::Point2 b{a[0]+(along*dx-h*dy)/distance,a[1]+(along*dy+h*dx)/distance};
    return {{{},{ {},theta},{a,std::atan2(b[1]-a[1],b[0]-a[0])},{d,std::atan2(b[1],b[0]-d[0])}}};
}
inline MateReference reference(const Fixture& f,std::size_t body,bool tip,bool axis=false,const char* axis_key="origin:axis:z") {
    const auto& c=f.document.components[body];return {axis?MateReferenceKind::Axis:MateReferenceKind::Point,
        InstancePath{}.child(c.occurrence_id),tip?f.tips[body]:c.source_document_id+":origin",
        tip?(axis?"axis":"point"):(axis?axis_key:"origin:point")};
}
inline Fixture fixture(const std::filesystem::path& directory,double size,int branch,bool rotated,bool axes) {
    Fixture f{AssemblyDocument::create_default(),{},kernel::inertia_frame(rotated?Vec3{17,23,31}:Vec3{}),rotated?Vec3{123,-87,49}:Vec3{},size,branch,axes};
    kernel::OcctKernel kernel;const double lengths[]{80,20,70,60};
    for(std::size_t i=0;i<4;++i) {
        auto part=document::PartDocument::create_default();part.name="Motion link "+std::to_string(i);
        auto feature=test::rectangular_feature(part,{(lengths[i]+8)*size,8*size,4*size});feature.placement.x=lengths[i]*size/2;
        auto tip=document::PartDocument::create_construction(axes?document::ConstructionKind::Axis:document::ConstructionKind::Point);tip.origin={lengths[i]*size,0,0};tip.direction={0,0,1};
        f.tips[i]=axes?tip.entity_id:tip.container_origin.id;part.history={feature};part.constructions={tip};
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Link"));
        graph.insert({document::PartHistoryKind::Feature,feature.id});graph.insert({document::PartHistoryKind::Construction,tip.id});
        part.set_body_history(graph);part.resolve_constructions();const auto calculated=kernel.evaluate_history(part.kernel_operations());
        const auto path=directory/(std::to_string(i)+".prtz");part.save(path,calculated);
        auto occurrence=AssemblyDocument::create_part_occurrence(part.name,part.document_id,path,calculated.back());occurrence.grounded=i==0;
        const auto initial=oracle(.7,size,branch)[i];
        pose(occurrence,add(f.origin,kernel::inertia_transform(f.frame,{initial.origin[0],initial.origin[1],0})),
            multiply(f.frame,kernel::inertia_frame({0,0,initial.angle*180/pi})));
        f.document.components.push_back(occurrence);
    }
    f.document.synchronize_history();const auto path=directory/"linkage.asmz";f.document.save(path);f.document=AssemblyDocument::load(path);
    PlanarMechanismDefinition definition;definition.name="Exact native four-bar";definition.origin=f.origin;
    definition.x_axis=kernel::inertia_transform(f.frame,{1,0,0});definition.y_axis=kernel::inertia_transform(f.frame,{0,1,0});
    for(std::size_t i=0;i<4;++i)definition.components.push_back({f.document.components[i].occurrence_id,i==0,false});
    const std::array<MechanismReferencePair,4> pairs{{{reference(f,1,false,axes),reference(f,0,false,axes)},
        {reference(f,1,true,axes),reference(f,2,false,axes)},{reference(f,2,true,axes),reference(f,3,true,axes)},
        {reference(f,0,true,axes),reference(f,3,false,axes)}}};
    for(std::size_t i=0;i<4;++i) {
        MechanismJoint joint;joint.name="Joint "+std::to_string(i);
        if(i==0) {
            ComponentPlacementReference row{axes?MateKind::AxisCoincident:MateKind::PointCoincident,pairs[i].first,pairs[i].second};
            f.document.components[1].placement_references.push_back(row);
            joint.placement_reference=PlacementReferenceBinding{f.document.components[1].occurrence_id,row.id};
        }else joint.references=pairs[i];
        definition.joints.push_back(joint);
    }
    definition.driven_joint_id=definition.joints[0].id;
    definition.branches.push_back({{{{definition.joints[1].id,false},{definition.joints[3].id,false},{definition.joints[2].id,false}}},branch});
    f.document.mechanisms={definition};f.document.save(path);f.document=AssemblyDocument::load(path);
    return f;
}
} // namespace zima::test::motion_fixture
