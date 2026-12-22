#include "../app/tunnel_air_mesh.hpp"
#include "../app/airfoil_mesh.hpp"
#include <zima/kernel/planar_profile.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <set>
#include <zima/flow/sketch_airfoil.hpp>
#include <zima/document/part_document.hpp>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <cmath>

using namespace zima;
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void uniform_tunnel() {
    flow::AirMesh cube;
    for(int i=0;i<8;++i)cube.nodes_mm.push_back({double(i&1),double(i>>1&1),double(i>>2&1)});
    cube.cells={{0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7}};
    const flow::TunnelBox box{{1,0,0},{0,1,0},{0,0,1},{0,0,0},{1,1,1}};
    const auto r=flow::solve_air(cube,box);
    check(r.velocity.size()==6&&r.skin.empty()&&std::abs(r.air_mm3-1.)<1.e-14&&
          std::abs(r.inlet_m2-1.e-6)<1.e-17&&r.max_flux_error_mm2==0.,"Empty tunnel");
    for(auto v:r.velocity)check(v==box.x&&flow::relative_pressure(v,20.,1.225)==0.,"Uniform air");
    for(unsigned count:{3u,7u,11u}) {
        const auto lines=flow::streamlines(cube,r,box,count);
        check(lines.size()==count*count,"Inlet grid");
        for(const auto& line:lines) {
            check(line.points_mm.size()==line.cells.size()+1&&line.points_mm.front().x==0.
                  &&std::abs(line.points_mm.back().x-1.)<1.e-12,"Through flow");
            for(std::size_t i=0;i<line.cells.size();++i) {
                const auto a=line.points_mm[i],b=line.points_mm[i+1];
                check(a.x<b.x&&a.y==b.y&&a.z==b.z&&r.velocity.at(line.cells[i])==box.x,"Straight uniform streamline");
            }
        }
    }
    flow::AirMesh sample;
    sample.nodes_mm={{0.,0.,0.},{1000.,0.,0.},{0.,1000.,0.}};
    flow::VolumeFlow field;
    field.velocity={{0.,0.,0.}};field.skin={{{0,1,2},0}};
    const auto l=flow::pressure_load(sample,field,10.,1.2,{0.,0.,0.});
    const auto shifted=flow::pressure_load(sample,field,20.,1.2,{1000.,0.,0.});
    check(l.force_n.z==30.&&l.moment_nm.x==10.&&l.moment_nm.y==-10.&&
          shifted.force_n.z==120.&&shifted.moment_nm.y==80.,"Pressure force, speed scaling and lever arm");
    const auto area=[&](flow::Vec3 normal,double d) {
        const auto cut=flow::cut_air(cube,normal,d);
        double sum=0.;
        for(std::size_t j=0;j<cut.owners.size();++j) {
            const auto a=cut.vertices.at(cut.triangles.at(3*j)),b=cut.vertices.at(cut.triangles.at(3*j+1)),
                       c=cut.vertices.at(cut.triangles.at(3*j+2));
            const double twice=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            const double side=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
            check(cut.owners[j]<6&&std::abs(a.x*normal.x+a.z*normal.z-d)<1.e-13,"Slice plane");
            sum+=.5*(twice*normal.z+side*normal.x);
        }
        return sum;
    };
    const double n=std::sqrt(.5);
    check(std::abs(area(box.z,.5)-1.)<1.e-14&&std::abs(area({n,0,-n},0.)-2.*n)<1.e-14&&
          area(box.z,1.1)==0.,"Tetrahedron cut area including coplanar faces");
    std::ostringstream bytes;flow::write_air_vtu(bytes,cube,r,20.,1.225);
    check(bytes.str().find("NumberOfCells=\"6\"")!=std::string::npos,"VTU size");
    bool rejected=false;
    cube.cells.push_back(cube.cells.front());
    try{(void)flow::solve_air(cube,box);}catch(const std::exception&){rejected=true;}
    check(rejected,"Reject repeated air cells");
}
int main(int argc,char** argv) try {
    uniform_tunnel();
    flow::TunnelSettings s;
    kernel::BodyResult source;
    if(argc>1) {
        std::vector<kernel::BodyResult> boundaries;
        auto part=document::PartDocument::load(std::filesystem::u8path(argv[1]),&boundaries);
        check(!boundaries.empty(),"Missing calculated wing");
        const auto& packet=boundaries.back();
        source=packet.body_outputs.at(packet.kernel_compound_bodies.front()).get();
        if(argc>5&&std::string_view(argv[4])=="--inlet") {
            const auto& sketch=part.sketches.at(std::stoul(argv[5]));
            const auto* owner=part.body_owner_for_object(sketch.id);
            check(owner,"Missing inlet Body");
            s.inlet=flow::tunnel_inlet(document::cam_sketch_request(sketch,owner->scope.placement,{},true),1.);
            s.length_mm=7000.;
        }
        if(argc>2&&std::string_view(argv[2])=="--contour") {
            kernel::OcctKernel engine;
            workspace::Workspace live;
            live.add_part(part,boundaries);live.activate(part.document_id);
            const auto body=packet.kernel_compound_bodies.front();
            for(double offset:{0.,50.,-50.}) {
                auto sketch=sketcher::Sketch::create_default();
                sketch.owner_container_id="pending-sketch";
                sketch.plane_offset=offset;sketch.refresh_default_frame();
                std::set<std::string> seen;
                for(const auto& face:packet.mesh.original_references.triangle_references) {
                    if(!face.valid()||!seen.insert(face.semantic_key).second)continue;
                    if(face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane)continue;
                    const auto refs=workspace::prepare_sketch_intersection_branches(live,engine,part.document_id,sketch,face,face,body);
                    std::cout<<offset<<" face "<<face.semantic_key<<" branches "<<refs.size()<<std::endl;
                    for(const auto& branch:refs) {
                        if(sketcher::is_external_point_kind(branch.kind))continue;
                        if(!sketch.bsplines.empty()&&offset==0.)continue;
                        sketch.add_external_reference(branch);
                        (void)sketch.add_external_profile_geometry(branch.id);
                    }
                }
                check(!sketch.bsplines.empty(),"No wing intersection");
                std::cout<<"Curves "<<sketch.bsplines.size()<<std::endl;
                const auto foil=flow::sketch_airfoil(sketch,1.);
                check(std::abs(foil.chord_m-1.)<1.e-6,"Contour length");
            }
            return 0;
        }
        if(argc>2&&std::string_view(argv[2])=="--quadratic") {
            document::FemDefinition def;
            def.mesh.maximum_size_mm=55.;def.mesh.minimum_size_mm=1.;
            def.mesh.order=document::FemElementOrder::Quadratic;
            const document::SectionFrame frame{{},{1,0,0},{0,1,0},{0,0,1}};
            const auto foil=flow::section_airfoil(kernel::planar_profile(source,frame.origin,frame.horizontal,frame.vertical,frame.normal),1.);
            const auto result=flow::PanelFlow(foil).solve(5.);
            for(int i=0;i<5;++i) {
                const auto mesh=app::generate_fem_volume_mesh(source,def);
                const auto load=app::map_airfoil_pressure(mesh,frame,result,1.225,20.);
                check(load.force_N.y>0.&&load.forces_N.size()==mesh.surface.vertices.size(),"Curved wing mesh");
                std::cout<<mesh.tetrahedra.size()<<" T10 tetrahedra, lift "<<load.force_N.y<<std::endl;
            }
            return 0;
        }
    } else {
        std::ostringstream bytes;
        BRepTools::Write(BRepPrimAPI_MakeSphere(100.).Shape(),bytes);
        source.kernel_shape=bytes.str();
        source.physical_properties_current=false;
        source.solid_present=true;
        s={0.,0.,false,650.,650.,650.,650.};
    }
    std::optional<flow::WingWake> wake;
    if(argc>3) {
        s.azimuth_deg=std::stod(argv[3]);
        wake=flow::wing_wake(source,1.,s);
        double integral=0.;
        for(auto g:wake->gamma_mm)integral+=g*wake->span_mm/wake->gamma_mm.size();
        check(std::abs(2.e-6*integral/wake->area_m2-wake->cl)<1.e-12,"Shed circulation lost lift");
    } else if(argc==1) {
        bool rejected=false;
        try{(void)flow::wing_wake(source,1.,s);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Sphere accepted as a lifting wing");
    }
    if(argc==1) {
        flow::TunnelSettings pipe;
        pipe.inlet=flow::TunnelInlet{"inlet",{-450,0,0},{1,0,0},{0,1,0},600.,600.,true};
        pipe.length_mm=950.;
        const auto fluid=flow::calculate_tunnel(source,1.,pipe);
        check(fluid.box.circular&&std::abs(fluid.air_mm3+fluid.material_mm3-950.*90000.*std::acos(-1.))<.01,"Circular domain");
        const auto grid=app::mesh_tunnel(fluid,pipe,18.,60.);
        const auto field=flow::solve_air(grid,fluid.box);
        check(std::abs(field.material_mm3/fluid.material_mm3-1.)<.03&&
              std::abs(field.inlet_m2-.09*std::acos(-1.))<.003&&
              std::abs(field.inlet_m2-field.outlet_m2)<1.e-6,"Circular wall and obstacle separation");
    }
    const auto domain=flow::calculate_tunnel(source,1.,s);
    const auto start=std::chrono::steady_clock::now();
    const auto elapsed=[&]{return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();};
    const double size=argc>2?std::stod(argv[2]):argc>1?80.:20.;
    const auto mesh=app::mesh_tunnel(domain,s,size,argc>1?480.:200.);
    std::cout<<std::setprecision(10)<<mesh.nodes_mm.size()<<" nodes, "<<mesh.cells.size()<<" cells, "
             <<elapsed()<<" s mesh"<<std::endl;
    const auto result=flow::solve_air(mesh,domain.box,[&](unsigned i,double residual){
        if(i%256==0)std::cout<<i<<" iterations, residual "<<residual<<" at "<<elapsed()<<std::endl;
    },wake?&*wake:nullptr);
    check(bool(result.lift)==bool(wake),"Incorrect lift mode");
    if(wake) {
        const auto lift=*result.lift;
        std::cout<<"angle "<<s.azimuth_deg<<" area "<<lift.area_m2<<" CL "<<lift.circulation_cl
                 <<" pressure CL "<<lift.pressure_cl<<" force "<<245.*lift.area_m2*lift.circulation_cl<<" N"<<std::endl;
        check(std::abs(lift.circulation_cl-lift.pressure_cl)<.15,"Check integral of skin pressures");
    }
    const auto ratio=result.material_mm3/domain.material_mm3;
    std::cout<<"total "<<elapsed()<<" s, residual "<<result.residual<<", iterations "<<result.iterations
             <<", flux "<<result.inlet_m2*20.<<" / "<<result.outlet_m2*20.<<" m3/s, worst local flux error "
             <<result.max_flux_error_mm2<<", displaced volume ratio "<<ratio<<", skin "<<result.skin.size()<<std::endl;
    check(!result.skin.empty()&&std::abs(ratio-1.)<.08&&result.residual<1.1e-7,"Air mesh or solver");
    if(argc==1) {
        double error=0.,weight=0.;
        for(std::size_t i=0;i<mesh.cells.size();++i) {
            double x=0.,y=0.,z=0.;
            for(auto j:mesh.cells[i]) {
                const auto& n=mesh.nodes_mm[j];x+=n.x/4.;y+=n.y/4.;z+=n.z/4.;
            }
            const double rr=x*x+y*y+z*z;
            if(rr>300.*300.)continue;
            const double scale=.5e6/(rr*std::sqrt(rr));
            const auto v=result.velocity[i];
            const double dx=v.x-(1.+scale*(1.-3.*x*x/rr)),dy=v.y+3.*scale*x*y/rr,dz=v.z+3.*scale*x*z/rr;
            error+=dx*dx+dy*dy+dz*dz;
            weight+=1.;
        }
        std::cout<<"Sphere RMS "<<std::sqrt(error/weight)<<std::endl;
        check(weight>0.&&std::sqrt(error/weight)<.12,"Sphere flow error");
    }
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
