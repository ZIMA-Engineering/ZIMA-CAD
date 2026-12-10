#include "profile_solid_fixture.hpp"
#include "../app/fem_linear_statics.hpp"
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/document/fem_presentation.hpp>
#include <zima/document/document_session.hpp>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopoDS_Face.hxx>
#include <gp_Cylinder.hxx>
#include <nlohmann/json.hpp>
#include <iostream>
#include <numbers>
#include <numeric>

using namespace zima;
namespace {
using V=kernel::Vec3;
void check(bool v,const char* message){if(!v)throw std::runtime_error(message);}
double norm(V a){return std::hypot(a.x,a.y,a.z);}
V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V mul(V a,double k){return {a.x*k,a.y*k,a.z*k};}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
void near(double a,double b,double tolerance,const char* m){if(std::abs(a-b)>tolerance){std::cerr<<m<<": "<<a<<" != "<<b<<'\n';throw std::runtime_error(m);}}
kernel::FaceReference cylindrical_face(const kernel::ViewerMesh& mesh) {
    for(const auto& r:mesh.triangle_references)if(r.surface&&r.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)return r;
    throw std::runtime_error("Cylinder fixture has no exact cylindrical face");
}
kernel::FaceReference cap(const kernel::ViewerMesh& mesh,double z) {
    for(std::size_t t=0;t<mesh.triangle_references.size();++t) {
        bool same=true;for(unsigned i=0;i<3;++i)same&=std::abs(mesh.vertices.at(mesh.triangles[3*t+i]).z-z)<1e-7;
        if(same)return mesh.triangle_references[t];
    }
    throw std::runtime_error("Cylinder fixture cap missing");
}
void bind(document::FemCondition& c,const kernel::FaceReference& f){c.references={{f.owner_id,f.semantic_key,f.instance_path}};}
void balance(const app::FemVolumeMesh& mesh,const app::FemStaticResult& result,V force,V torque,double tolerance) {
    V f{},m{};for(std::size_t i=0;i<result.reaction.size();++i){f=add(f,result.reaction[i]);m=add(m,cross(mesh.surface.vertices[i],result.reaction[i]));}
    check(norm(add(f,force))<tolerance,"Shaft force balance failed");
    check(norm(add(m,torque))<tolerance*30,"Shaft moment balance failed");
}
void shaft_contracts() {
    kernel::OcctKernel kernel;auto doc=document::PartDocument::create_default();
    doc.history={test::circular_feature(doc,5,20)};
    const auto solid=kernel.evaluate_history(doc.kernel_operations()).back();
    document::FemCondition band;band.id="band";band.name="Band";band.region=document::FemRegionKind::Surface;
    band.cylindrical_region.emplace();band.cylindrical_region->offset_mm=8;band.cylindrical_region->length_mm=4;
    bind(band,cylindrical_face(solid.mesh));document::refresh_fem_cylindrical_region(band,solid.mesh);
    const auto c=*band.cylindrical_region;check(c.reference_valid,"Cylindrical band did not resolve");
    near(c.radius,5,1e-10,"Band did not inherit exact radius");near(c.origin.z,8,1e-10,"Band offset is not relative to placement");
    const auto exact=kernel::read_calculated_body_topology(solid,{cylindrical_face(solid.mesh)});
    for(bool reversed:{false,true}) {
        const auto patches=kernel::cylindrical_calculated_mesh_region(exact.referenced_shapes.front(),c.origin,c.axis,c.radius,c.length_mm,reversed);
        double area{};for(const auto& patch:patches){GProp_GProps props;BRepGProp::SurfaceProperties(patch,props);area+=props.Mass();}
        near(area,2*std::numbers::pi*5*4,1e-7,"Cylinder band exact area failed");
    }
    const auto half=BRepBuilderAPI_MakeFace(gp_Cylinder(gp_Ax3(gp_Pnt(0,0,0),gp_Dir(0,0,1)),5),0,std::numbers::pi,0,20).Face();
    const auto half_band=kernel::cylindrical_calculated_mesh_region({half},c.origin,c.axis,5,4,false);
    double half_area{};for(const auto& patch:half_band){GProp_GProps p;BRepGProp::SurfaceProperties(patch,p);half_area+=p.Mass();}
    near(half_area,std::numbers::pi*5*4,1e-7,"Band discarded the selected face's angular boundary");
    bool outside=false;try{static_cast<void>(kernel::cylindrical_calculated_mesh_region(exact.referenced_shapes.front(),{0,0,0},c.axis,5,4,true));}
    catch(const std::invalid_argument&){outside=true;}check(outside,"Reversed zero-offset band outside the shaft was accepted");
    auto planar=band;bind(planar,cap(solid.mesh,0));check(!document::fem_cylindrical_support(planar,solid.mesh),"Planar face accepted as cylinder");
    const auto persisted=nlohmann::json(band);check(persisted.get<document::FemCondition>()==band,"Cylinder band native roundtrip failed");
    auto missing=band;document::refresh_fem_cylindrical_region(missing,{});
    check(!missing.cylindrical_region->reference_valid&&missing.cylindrical_region->origin==c.origin&&missing.cylindrical_region->axis==c.axis,"Lost cylinder reset its last valid frame");
    auto larger=doc;test::circular_radius(larger,larger.history.front())=7;
    const auto changed=kernel.evaluate_history(larger.kernel_operations()).back();
    auto linked=band;document::refresh_fem_cylindrical_region(linked,changed.mesh);
    check(linked.cylindrical_region->reference_valid,"Changed cylinder reference identity was lost");
    near(linked.cylindrical_region->radius,7,1e-10,"Band did not follow cylinder radius edit");
    document::FemCondition moment;moment.id="moment";moment.name="Moment";moment.kind=document::FemConditionKind::Moment;moment.region=document::FemRegionKind::Surface;moment.moment_Nm=1;
    moment.moment_frame=document::FemMomentFrame::Container;moment.moment_components_Nm={0,0,1};
    bind(moment,cap(solid.mesh,20));
    document::FemCondition clamp;clamp.id="clamp";clamp.name="Clamp";clamp.region=document::FemRegionKind::Surface;bind(clamp,cap(solid.mesh,0));
    document::FemDefinition def;def.source_id="source";def.mesh.maximum_size_mm=2;def.mesh.minimum_size_mm=.1;
    for(auto order:{document::FemElementOrder::Linear,document::FemElementOrder::Quadratic}) {
        def.mesh.order=order;def.conditions={clamp,moment,band};
        // The band is a load region first, so it partitions the mesh without
        // restraining torsion. Its zero pressure changes no mechanical load.
        def.conditions[2].kind=document::FemConditionKind::Pressure;def.conditions[2].pressure_MPa=0;
        const auto mesh=app::generate_fem_volume_mesh(solid,def);
        const auto& region=mesh.condition_regions.at("band");check(region.cylinder.has_value()&&!region.nodes.empty(),"Meshed cylinder band lost its analytical support");
        for(auto node:region.nodes) {
            const auto p=mesh.surface.vertices.at(node);check(p.z>=8-1e-6&&p.z<=12+1e-6,"Cylinder region includes nodes outside its axial limits");
            near(std::hypot(p.x,p.y),5,1e-6,"Band nodes do not lie on the authored cylinder");
        }
        for(bool reverse:{false,true}) {
            def.conditions[1].moment_reversed=reverse;
            const auto solution=app::solve_fem_linear_statics(mesh,def,{210000,.3});
            balance(mesh,solution,{},V{0,0,reverse?-1000.:1000.},.005);
            double rotation{};std::size_t count{};
            for(auto node:mesh.condition_regions.at("moment").nodes) {
                const auto p=mesh.surface.vertices[node],u=solution.displacement[node];const double r2=p.x*p.x+p.y*p.y;
                if(r2>20){rotation+=(p.x*u.y-p.y*u.x)/r2;++count;}
            }
            check(count>0,"Shaft cap has no outer sampling nodes");rotation/=count;
            const double expected=(reverse?-1:1)*1000*20/((210000/2.6)*(std::numbers::pi*625/2));
            near(rotation,expected,std::abs(expected)*(order==document::FemElementOrder::Quadratic?.04:.18),"Shaft torsion does not match the analytical twist");
        }
        def.conditions[1].moment_reversed=false;
        // Simultaneous signed components must obey linear superposition,
        // preserve torque/force equilibrium and use the selected frame.
        auto mixed_def=def;mixed_def.conditions[1].moment_frame=document::FemMomentFrame::Global;
        mixed_def.conditions[1].moment_components_Nm={.7,-.4,1.2};
        const auto mixed=app::solve_fem_linear_statics(mesh,mixed_def,{210000,.3});
        balance(mesh,mixed,{},V{700,-400,1200},.005);
        std::vector<V> summed(mesh.surface.vertices.size());
        for(unsigned axis=0;axis<3;++axis) {
            auto single=mixed_def;single.conditions[1].moment_components_Nm={axis==0?.7:0,axis==1?-.4:0,axis==2?1.2:0};
            const auto response=app::solve_fem_linear_statics(mesh,single,{210000,.3});
            for(std::size_t i=0;i<summed.size();++i)summed[i]=add(summed[i],response.displacement[i]);
        }
        for(std::size_t i=0;i<summed.size();++i)check(norm(add(summed[i],mul(mixed.displacement[i],-1)))<2e-9,"Combined XYZ moments violated superposition");
        auto local=mixed_def;local.conditions[1].moment_frame=document::FemMomentFrame::Container;
        local.conditions[1].placement.rotation_y=90;local.conditions[1].moment_components_Nm={-1.2,-.4,.7};
        const auto local_response=app::solve_fem_linear_statics(mesh,local,{210000,.3});
        for(std::size_t i=0;i<summed.size();++i)check(norm(add(local_response.displacement[i],mul(mixed.displacement[i],-1)))<2e-9,"Local XYZ moment frame changed its global vector");
        mixed_def.conditions[1].moment_reversed=true;
        const auto reversed=app::solve_fem_linear_statics(mesh,mixed_def,{210000,.3});
        for(std::size_t i=0;i<summed.size();++i)check(norm(add(reversed.displacement[i],mixed.displacement[i]))<2e-9,"Reversing the combined moment did not reverse every component");
        auto cylinder_load=def;cylinder_load.conditions[1].references=band.references;
        cylinder_load.conditions[1].moment_frame=document::FemMomentFrame::Cylinder;
        auto cylinder_mesh=mesh;cylinder_mesh.condition_regions["moment"]=region;
        const auto cylinder_response=app::solve_fem_linear_statics(cylinder_mesh,cylinder_load,{210000,.3});
        balance(cylinder_mesh,cylinder_response,{},V{0,0,1000},.005);
        def.conditions[2]=band;def.conditions[2].radial_support=true;
        const auto bearing=app::solve_fem_linear_statics(mesh,def,{210000,.3});
        double tangential{};
        for(auto node:region.nodes) {
            const auto p=mesh.surface.vertices[node],u=bearing.displacement[node];
            near((p.x*u.x+p.y*u.y)/5,0,1e-10,"Radial support allowed radial displacement");
            tangential=std::max(tangential,std::abs((p.x*u.y-p.y*u.x)/5));
        }
        check(tangential>1e-6,"Radial support incorrectly locked shaft rotation");
        balance(mesh,bearing,{},V{0,0,1000},.005);
        auto axial_def=def;axial_def.conditions[1].kind=document::FemConditionKind::Force;axial_def.conditions[1].force_N=100;
        const auto free_axial=app::solve_fem_linear_statics(mesh,axial_def,{210000,.3});
        double movement{};for(auto node:region.nodes)movement=std::max(movement,std::abs(free_axial.displacement[node].z));
        check(movement>1e-6,"Radial-only support incorrectly restrained axial displacement");
        axial_def.conditions[2].axially_restrained=true;
        const auto fixed_axial=app::solve_fem_linear_statics(mesh,axial_def,{210000,.3});
        for(auto node:region.nodes)near(fixed_axial.displacement[node].z,0,1e-10,"Optional axial support allowed axial displacement");
        balance(mesh,fixed_axial,{0,0,100},{},.005);
        // A change of global frame must not turn cylindrical support into an
        // XYZ clamp. This also exercises torque balance far from the origin.
        const auto rotate=[](V p){return V{p.z,p.y,-p.x};};const V translation{10000,-12000,23000};
        auto moved_mesh=mesh;for(auto& p:moved_mesh.surface.vertices)p=add(rotate(p),translation);
        for(auto& [id,r]:moved_mesh.condition_regions)if(r.cylinder) {
            r.cylinder->origin=add(rotate(r.cylinder->origin),translation);
            r.cylinder->axis=rotate(r.cylinder->axis);r.cylinder->radial=rotate(r.cylinder->radial);
        }
        auto moved_def=def;moved_def.conditions[1].placement.rotation_y=90;
        const auto moved=app::solve_fem_linear_statics(moved_mesh,moved_def,{210000,.3});
        for(std::size_t i=0;i<bearing.displacement.size();++i)
            check(norm(add(moved.displacement[i],mul(rotate(bearing.displacement[i]),-1)))<2e-9,"Rotated/translated radial support changed shaft response");
        balance(moved_mesh,moved,{},V{1000,0,0},.005);
        auto floating=def;floating.conditions.erase(floating.conditions.begin());
        bool rejected=false;try{static_cast<void>(app::solve_fem_linear_statics(mesh,floating,{210000,.3}));}
        catch(const std::runtime_error& e){rejected=std::string_view(e.what()).find("rigid-body")!=std::string_view::npos;}
        check(rejected,"A freely rotating unsupported shaft was silently stabilized");
        auto duplicate=def.conditions[2];duplicate.id="duplicate";auto duplicate_mesh=mesh;duplicate_mesh.condition_regions[duplicate.id]=region;
        def.conditions.push_back(duplicate);
        const auto repeated=app::solve_fem_linear_statics(duplicate_mesh,def,{210000,.3});
        for(std::size_t i=0;i<bearing.displacement.size();++i)check(norm(add(bearing.displacement[i],mul(repeated.displacement[i],-1)))<1e-10,"Duplicate radial support changed the solution");
        std::cout<<"Shaft FEM: exact band, conformal mesh, torsion balance/twist and free radial-support rotation; order "<<int(order)<<" passed\n";
    }
    moment.moment_Nm=3.141592653589793;moment.moment_reversed=true;moment.kind=document::FemConditionKind::Force;
    moment.axially_restrained=true;
    check(nlohmann::json(moment).get<document::FemCondition>()==moment,"Inactive moment/support parameters did not survive type switching and native reopen");
}
}
int main(){try{shaft_contracts();return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
