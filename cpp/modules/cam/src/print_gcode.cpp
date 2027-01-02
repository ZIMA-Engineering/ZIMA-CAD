#include <zima/cam/print_job.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <numbers>
#include <ostream>

namespace zima::cam::printing {
void write_gcode(const Job& job,std::ostream& out) {
    if(job.unresolved_support||job.settings.volume!=print_volume)throw Failure(Issue::Unsupported);
    const auto& path=job.timeline;
    const auto& end=path.segments().back();
    const auto previous_locale=out.imbue(std::locale::classic());
    const auto flags=out.flags();
    const auto precision=out.precision();
    constexpr auto area=std::numbers::pi*filament_diameter*filament_diameter/4.;
    out<<std::fixed<<std::setprecision(5)
       <<"; ZIMA-CAD | ZC Print 01 | offline prototype | PLA 1.75 mm\n"
       <<"; Verify machine, homing, extrusion mode and temperatures before use.\n"
       <<"; Plate 160 x 112 mm, Z 100 mm, nozzle 0.4 mm, line width 0.5 mm\n"
       <<"; Layers: "<<job.layer_count<<" | part mm3: "<<end.total.part_mm3
       <<" | supports mm3: "<<end.total.support_mm3<<'\n'
       <<"G21\nG90\nM83\nM107\nM140 S60\nM190 S60\nG28\n"
       <<"G90\nM83\nG92 E0\nG1 Z5 F300\nG1 X80 Y56 F4800\nM109 S210\n";
    Point prev=print_start;
    std::size_t layer=0;
    Role role=Role::Travel;
    constexpr const char* names[]{"Travel","Wall","Fill","Bridge","Support","Interface"};
    // Accumulate E rounding error instead of losing a fraction of a step
    // on every chord of a curved wall. Retractions are balanced separately.
    long long emitted=0;
    bool retracted=false,started=false;
    for(const auto& step:path.segments()){
        const auto& m=step.move;
        if(step.layer+1!=layer){
            layer=step.layer+1;
            out<<";LAYER:"<<step.layer<<'\n';
            if(layer==2)out<<"M106 S255\n";
        }
        if(role!=m.role){
            role=m.role;
            out<<";TYPE:"<<names[static_cast<int>(role)]<<'\n';
        }
        if(role==Role::Travel){
            if(started&&!retracted&&std::hypot(m.end.x-prev.x,m.end.y-prev.y)>2.){
                out<<"G1 E-0.8 F1800\n";
                retracted=true;
            }
        }else if(retracted){
            out<<"G1 E0.8 F1800\n";
            retracted=false;
        }
        out<<"G1 X"<<m.end.x<<" Y"<<m.end.y<<" Z"<<m.end.z;
        if(role!=Role::Travel){
            const auto target=std::llround((step.total.part_mm3+step.total.support_mm3)*1.e7/area);
            if(target<=emitted)throw Failure(Issue::TooThin);
            out<<" E"<<std::setprecision(7)<<double(target-emitted)/1.e7<<std::setprecision(5);
            emitted=target;
            started=true;
        }
        out<<" F"<<std::setprecision(0)<<m.feed_mm_min<<std::setprecision(5)<<'\n';
        prev=m.end;
    }
    out<<"G1 Z"<<std::min(print_volume.z,prev.z+3.)<<" F300\nM400\nM104 S0\nM140 S0\nM107\n";
    out.flags(flags);out.precision(precision);out.imbue(previous_locale);
    if(!out)throw std::runtime_error("G-code write failed");
}
} // namespace zima::cam::printing
