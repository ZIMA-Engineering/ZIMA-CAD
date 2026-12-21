#include "../app/tunnel_air_mesh.hpp"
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
        (void)document::PartDocument::load(std::filesystem::u8path(argv[1]),&boundaries);
        check(!boundaries.empty(),"Missing calculated wing");
        const auto& packet=boundaries.back();
        source=packet.body_outputs.at(packet.kernel_compound_bodies.front()).get();
    } else {
        std::ostringstream bytes;
        BRepTools::Write(BRepPrimAPI_MakeSphere(100.).Shape(),bytes);
        source.kernel_shape=bytes.str();
        source.physical_properties_current=false;
        source.solid_present=true;
        s={0.,0.,false,650.,650.,650.,650.};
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
    });
    const auto ratio=(domain.box.volume_mm3()-result.air_mm3)/domain.material_mm3;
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
