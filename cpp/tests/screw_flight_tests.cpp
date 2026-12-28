#include <zima/workspace/screw_flight.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include "body_measurement_fixture.hpp"
#include <fstream>
#include <iostream>
#include <numbers>
#include <chrono>

using namespace zima;
namespace fs=std::filesystem;
namespace {
constexpr double pi=std::numbers::pi;
void check(bool ok,const char* why) {if(!ok)throw std::runtime_error(why);}
void near(double a,double b,double tolerance=1e-8) {
    if(!(std::abs(a-b)<tolerance))throw std::runtime_error(std::format("{} vs {}",a,b));
}
double volume(const kernel::ScrewFlight& p) {
    const double h=p.pitch/(2*pi);
    // Integrate the exact normal-coordinate Jacobian (1+K z²) dA dz.
    const auto integral=[&](double r) {
        const double q=std::hypot(r,h),t=p.thickness;
        return t*(r*q+h*h*std::asinh(r/h))/2-t*t*t*r/(12*q);
    };
    return (integral(p.diameter/2)-integral(p.bore/2))*pi*p.sweep/180;
}
void run(const fs::path& dir) {
    kernel::OcctKernel engine;
    using Flight=kernel::ScrewFlight;
    Flight p;
    auto b=kernel::develop_flight(p);
    near(b.inside,70.2378005943);near(b.outside,252.7378005943);
    near(b.gap_degrees,32.3731122692);
    near(2*b.outside*std::sin(b.outer_half_angle),140.9092978728);
    const auto generate=[&](const char* name,bool flat) {
        const auto start=std::chrono::steady_clock::now();
        auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph bodies;
        (void)bodies.create_body("Body 1");part.set_body_history(bodies);
        part.name=name;
        workspace::generate_flight(part,p,flat,name);
        const auto calc=workspace::calculate_part(engine,part);
        check(!calc.empty()&&calc.back().calculation_errors.empty(),"Calculation failed");
        auto blank=kernel::develop_flight(p);
        const auto area=[](double r,double a) {
            return r*r*(pi-a-std::sin(a)*std::cos(a));
        };
        const double expected=flat?p.thickness*(blank.slit?
            area(blank.outside,blank.outer_half_angle)-area(blank.inside,blank.inner_half_angle)
            :(blank.outside*blank.outside-blank.inside*blank.inside)*(pi-blank.inner_half_angle)):volume(p);
        const auto measured=test::measured_volume(engine,calc.back());
        std::cout<<name<<" measured "<<measured<<" expected "<<expected<<std::endl;
        near(measured,expected,expected*2e-6);
        const auto file=dir/(std::string(name)+".prtz");
        part.save(file,calc);
        auto loaded=document::PartDocument::load(file);
        check(loaded.history.front().id==part.history.front().id,"Lost identity");
        if(flat)check(loaded.sketches.at(0).arcs.size()==2&&loaded.sketches.at(0).segments.size()==2,"Flat lost native curves");
        else check(loaded.history.front().imported_step.topology.size()==26,"Missing screw topology");
        const auto recovered=workspace::flight_inputs(loaded);
        near(recovered.pitch,p.pitch);near(recovered.kerf,p.kerf);near(recovered.sweep,p.sweep);
        check(recovered.left==p.left&&recovered.cut==p.cut,"Lost hand or cut");
        near(kernel::develop_flight(recovered).gap_degrees,blank.gap_degrees);
        const auto cold=workspace::calculate_part(engine,loaded);
        near(test::measured_volume(engine,cold.back()),expected,expected*2e-6);
        const auto dxf=workspace::flight_dxf(p);
        const auto count=[&](const std::string& value) {
            std::size_t n=0;for(auto i=dxf.find(value);i!=std::string::npos;i=dxf.find(value,i+1))++n;
            return n;
        };
        check(count("\nLINE\n")==1+!blank.slit&&count("\nCIRCLE\n")==2*blank.slit&&
              count("\nARC\n")==2*!blank.slit,"Wrong cut paths");
        if(flat)std::ofstream(dir/(std::string(name)+".dxf"),std::ios::binary)<<dxf;
        std::cout<<"Generate, check, save, reopen and recalculate "<<
            std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s"<<std::endl;
    };
    generate("Flight",false);generate("Blank",true);
    p.cut=Flight::Cut::Slit;generate("Slit",true);
    p.cut=Flight::Cut::Angle;
    for(double k:{.1,.2,.5}) {
        p.kerf=k;b=kernel::develop_flight(p);
        near(2*b.inside*std::sin(b.inner_half_angle),k);
        near(2*b.outside*std::sin(b.outer_half_angle),k);
    }
    p.gap=12;p.bore_correction=.4;p.diameter_correction=-.3;
    generate("Custom",true);
    p.left=true;p.sweep=180;p.cut=Flight::Cut::Automatic;
    p.bore_correction=p.diameter_correction=0;
    generate("HalfLeft",false);generate("HalfBlank",true);
    for(bool left:{false,true}) {
        p.left=left;p.sweep=90;
        auto part=document::PartDocument::create_default();
        document::BodyHistoryGraph bodies;
        (void)bodies.create_body("Body 1");part.set_body_history(bodies);
        workspace::generate_flight(part,p,false,"Quarter");
        const auto calc=workspace::calculate_part(engine,part);
        check(!calc.empty()&&calc.back().calculation_errors.empty(),"Quarter flight failed");
        kernel::PatternRequest helix;helix.circular=true;helix.count=8;helix.full_circle=false;
        helix.angle_degrees=left?-90:90;helix.axial_step=p.pitch/4;
        const auto result=engine.pattern_body(calc.back(),helix,"flights");
        near(test::measured_volume(engine,result),7*volume(p),volume(p)*2.e-5);
        // Every start corner of the next flight coincides with the preceding end corner.
        for(double r:{p.bore/2,p.diameter/2})for(double side:{-.5,.5}) {
            const double h=p.pitch/(2*pi),k=side*p.thickness/std::hypot(r,h);
            const auto corner=kernel::pattern_point({r,(left?1:-1)*h*k,r*k},helix,1);
            near(corner.x,h*k);near(corner.y,left?-r:r);near(corner.z,p.pitch/4+r*k);
            const auto has_corner=[&](const auto& mesh) {
                return std::ranges::any_of(mesh.vertices,[&](auto v){
                    return std::hypot(v.x-corner.x,v.y-corner.y,v.z-corner.z)<1.e-5;
                });
            };
            check(has_corner(calc.back().mesh)&&has_corner(result.mesh),"Gap between adjacent flight ends");
        }
    }
    for(double sweep:{30.,90.,180.,270.,360.}) {
        p.sweep=sweep;
        auto blank=kernel::develop_flight(p);
        const auto kept=(360-blank.gap_degrees)*pi/180;
        near(blank.inside*kept,blank.inner_length);
        near(blank.outside*kept,blank.outer_length);
    }
    for(int i=0;i<5;++i) {
        auto bad=p;bad.cut=Flight::Cut::Angle;
        if(!i)bad.bore=bad.diameter;
        if(i==1)bad.gap=360;
        if(i==2){bad.gap=0;bad.kerf=0;}
        if(i==3)bad.pitch=0;
        if(i==4)bad.pitch=bad.thickness;
        try{(void)kernel::develop_flight(bad);}catch(const std::invalid_argument&){continue;}
        throw std::runtime_error("Invalid flight accepted");
    }
}
}
int main(int argc,char** argv) {
    try {
        const auto dir=argc>1?fs::absolute(argv[1]):fs::temp_directory_path()/kernel::make_stable_id();
        if(!fs::create_directories(dir))throw std::runtime_error("Use an empty new directory.");
        run(dir);
        if(argc==1)fs::remove_all(dir);
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
