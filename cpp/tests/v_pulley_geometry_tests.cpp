#include <zima/document/v_pulley_geometry.hpp>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <limits>
#include <set>
using namespace zima::document::v_pulley_geometry;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(double value,double expected,double tolerance=1e-10){check(std::isfinite(value)&&std::abs(value-expected)<=tolerance,"V-pulley equation mismatch");}
void invalid(Parameters p){try{static_cast<void>(dimensions(p));}catch(const std::invalid_argument&){return;}throw std::runtime_error("Invalid pulley accepted");}
}
int main(){try{
    unsigned cases=0;
    for(auto profile:{Profile::SPZ,Profile::SPA,Profile::SPB,Profile::SPC}) {
        const auto& row=catalogue_row(profile);
        for(double diameter:{row.minimum_datum_diameter-5,row.minimum_datum_diameter,
                row.angle_transition_diameter-1e-6,row.angle_transition_diameter,
                row.angle_transition_diameter+1e-6,2*row.angle_transition_diameter})
        for(unsigned count:{1u,2u,12u})for(double bore:{0.,10.,20.}) {
            Parameters p{profile,diameter,bore,count};const auto d=dimensions(p);const auto points=meridian(p);
            near(d.angle_degrees,diameter<=row.angle_transition_diameter?34:38);
            near(2*d.outer_radius,diameter+2*row.height_above_datum);
            near(d.width,(count-1)*row.spacing+2*row.edge_distance);
            check(d.meets_catalogue_minimum==(diameter>=row.minimum_datum_diameter),"Minimum advice became a geometry restriction");
            check(points.size()==4*count+4,"Meridian point count");
            std::set<std::string> identities;long double moment=0;
            for(std::size_t i=0;i<points.size();++i) {
                const auto& a=points[i];const auto& b=points[(i+1)%points.size()];
                check(identities.insert(a.role).second,"Duplicate authored point role");
                check(std::hypot(a.radius-b.radius,a.axial-b.axial)>1e-9,"Degenerate meridian edge");
                moment+=(static_cast<long double>(a.radius)+b.radius)*
                    (static_cast<long double>(a.radius)*b.axial-static_cast<long double>(b.radius)*a.axial)/6;
            }
            // Green's theorem independently integrates the meridian's radial
            // first moment; it does not reuse the trapezoid volume formula.
            const double integrated=static_cast<double>(2*std::numbers::pi_v<long double>*moment);
            near(nominal_volume(p),integrated,1e-10*integrated);check(integrated>0,"Nonpositive material volume");
            for(unsigned i=0;i<count;++i) {
                const auto& top=points[2+4*i];const auto& bottom=points[3+4*i];
                const auto& other=points[4+4*i];const auto& end=points[5+4*i];
                const double centre=(top.axial+end.axial)/2;
                near(centre,i*row.spacing);
                const double slope=(bottom.axial-top.axial)/(top.radius-bottom.radius);
                near(std::atan(slope)*360/std::numbers::pi,d.angle_degrees);
                near(end.axial-top.axial-2*row.height_above_datum*slope,row.datum_width);
                near((bottom.axial+other.axial)/2,centre);
            }
            auto edited=p;edited.datum_diameter+=12;const auto changed=meridian(edited);
            near(points.front().axial,-row.edge_distance);
            near(points.back().axial, (count-1)*row.spacing+row.edge_distance);
            const auto legacy=meridian(p,row.edge_distance);
            for(std::size_t i=0;i<points.size();++i) {
                near(legacy[i].radius,points[i].radius);
                near(legacy[i].axial-points[i].axial,row.edge_distance);
                check(legacy[i].role==points[i].role,"Anchoring renamed a profile reference");
            }
            for(std::size_t i=0;i<points.size();++i)check(changed[i].role==points[i].role,"Diameter edit renamed authored point");
            if(count<12){edited.grooves++;const auto extended=meridian(edited);
                for(const auto& point:points)check(std::ranges::any_of(extended,[&](const auto& q){return q.role==point.role;}),"Groove-count edit renamed a surviving point");}
            ++cases;
        }
        auto p=Parameters{profile,100,0,1};p.bore_diameter=2*(50+row.height_above_datum-row.depth);invalid(p);
        p.bore_diameter-=1e-6;check(nominal_volume(p)>0,"Thin positive root wall rejected");
    }
    for(double value:{-1.,0.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()})invalid({Profile::SPA,value,0,1});
    invalid({Profile::SPA,100,-1,1});invalid({Profile::SPA,100,10,0});invalid({Profile::SPA,100,10,1001});invalid({static_cast<Profile>(12),100,10,1});
    // Observation only: this is mathematical preparation, not UI/model timing.
    const auto begin=std::chrono::steady_clock::now();double checksum=0;
    for(unsigned i=0;i<10000;++i){auto p=Parameters{Profile::SPA,100.+i*.001,20,12};const auto profile=meridian(p);checksum+=profile.back().axial+nominal_volume(p);}
    check(std::isfinite(checksum)&&checksum>0,"Timing loop lost its output");
    const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    std::cout<<cases<<" exact nominal cases; validation, surviving IDs and independent revolved volume passed; 10000 preparations "<<ms<<" ms\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
