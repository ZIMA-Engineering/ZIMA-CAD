#include "print_fixture.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/cam/print_job.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <sstream>
#include <source_location>

using namespace zima;
using namespace cam::printing;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
template<typename F> void reject(Issue expected,F run,std::source_location where=std::source_location::current()){
    try{run();}catch(const Failure& failure){require(expected==failure.issue,"Wrong failure code");return;}
    throw std::runtime_error("Invalid job accepted at "+std::to_string(where.line()));
}
kernel::BodyResult source(const TopoDS_Shape& solid){
    std::ostringstream data;
    BRepTools::Write(solid,data);
    kernel::BodyResult body;
    body.kernel_shape=data.str();
    body.solid_present=true;
    return body;
}
std::string verify(const Job& job){
    std::ostringstream buffer;
    write_gcode(job,buffer);
    auto text=buffer.str();
    require(text.find("G90\nM83\nG92 E0")!=std::string::npos&&text.ends_with("M400\nM104 S0\nM140 S0\nM107\n"),"Modal or heater commands");
    auto steps=job.timeline.segments();
    std::istringstream lines(text);
    std::string line;
    std::size_t next=0,layers=0;
    double retraction=0,filament=0;
    while(std::getline(lines,line)){
        if(line.starts_with(";LAYER:")){require(std::stoul(line.substr(7))==layers,"Layer order");++layers;}
        if(!layers||!line.starts_with("G1 "))continue;
        if(line[3]=='E'){retraction+=std::stod(line.substr(4));continue;}
        if(line[3]=='Z'){require(next==steps.size(),"Unexpected lift");continue;}
        require(next<steps.size(),"Extra motion");
        const auto& step=steps[next++];
        const auto& m=step.move;
        std::istringstream fields(line.substr(3));
        const auto read=[&](char key){
            char c;double x;require((fields>>c>>x)&&c==key&&std::isfinite(x),"Malformed motion");
            return x;
        };
        require(layers==step.layer+1&&std::abs(read('X')-m.end.x)<.000006&&
            std::abs(read('Y')-m.end.y)<.000006&&std::abs(read('Z')-m.end.z)<.000006,"Motion differs");
        if(m.role!=Role::Travel){
            double e=read('E');
            require(e>0&&retraction==0,"Unbalanced retraction");
            filament+=e;
        }
        require(read('F')==m.feed_mm_min,"Motion feed");
        require(std::abs(filament*std::numbers::pi*.875*.875-step.total.part_mm3-step.total.support_mm3)<.000001,"Cumulative extrusion");
    }
    require(next==steps.size()&&layers==job.layer_count&&retraction==0,"Incomplete G-code");
    return text;
}
// Two solids in a single calculated result. Inspect the deposited strips,
// including the support paths, across every layer of a coaxial pin and bush.
void verify_annular_clearance(double clearance) {
    const auto cylinder=[](double radius) { return BRepPrimAPI_MakeCylinder(radius,2.).Shape(); };
    BRep_Builder builder;
    TopoDS_Compound solids;builder.MakeCompound(solids);
    builder.Add(solids,cylinder(5.));
    builder.Add(solids,BRepAlgoAPI_Cut(cylinder(9.),cylinder(5.+clearance)).Shape());
    Inputs pair{source(cylinder(5.)),source(BRepAlgoAPI_Cut(cylinder(9.),cylinder(5.+clearance)).Shape())};
    Settings settings;settings.height=.2;settings.plate=suggested_plate(pair);settings.minimum_gap=clearance;
    const auto job=slice_bodies(pair,settings);
    require(verify(job)==verify(slice_body(source(solids),{Up::Z,.2})),"Body placement changed printed paths");
    settings.minimum_gap+=.001;
    reject(Issue::Clearance,[&]{(void)slice_bodies(pair,settings);});
    require(job.layer_count==10&&!job.unresolved_support,"Pin or bush missing");
    const auto radius=[](cam::Point p) { return std::hypot(p.x-print_volume.x*.5,p.y-print_volume.y*.5); };
    auto from=print_start;
    std::size_t layers=0;
    double pin=0.,bore=print_volume.x,z=0.;
    const auto check=[&] {
        require(std::abs(pin-5.)<.015&&std::abs(bore-5.-clearance)<.015,
            "Missing material or extrusion inside the annular clearance");
        ++layers;
    };
    for(const auto& step:job.timeline.segments()){
        const auto& move=step.move;
        const auto to=move.end;
        if(move.role!=Role::Travel){
            if(to.z!=z){
                if(z>0.)check();
                z=to.z;pin=0.;bore=print_volume.x;
            }
            const auto dx=to.x-from.x,dy=to.y-from.y;
            const auto t=std::clamp(((print_volume.x*.5-from.x)*dx+(print_volume.y*.5-from.y)*dy)/(dx*dx+dy*dy),0.,1.);
            const double closest=radius({from.x+t*dx,from.y+t*dy,z});
            const double farthest=std::max(radius(from),radius(to));
            if(farthest<=5.+clearance*.5)pin=std::max(pin,farthest+move.width_mm*.5);
            else bore=std::min(bore,closest-move.width_mm*.5);
        }
        from=to;
    }
    check();
    require(layers==job.layer_count,"Empty pin or bush layer");
}
}
int main(int argc,char** argv)try{
    for(double gap:{.1,.2,.3,.4,.5})verify_annular_clearance(gap);
    auto box=source(BRepPrimAPI_MakeBox(gp_Pnt(-203,501,-7),20,12,4).Shape());
    Inputs sources{box,source(BRepPrimAPI_MakeBox(gp_Pnt(-170,501,-5),6,9,4).Shape())};
    Settings setup;setup.plate=suggested_plate(sources);
    const auto rigid=slice_bodies(sources,setup);
    require(rigid.layer_count==24&&rigid.size.x==39,"Lost relative height or spacing");
    setup.plate->rotation_degrees.z=90;
    setup.centres=arrange(sources,*setup.plate,3);
    const auto offsets=body_offsets(sources,setup);
    require(offsets.size()==2&&std::abs(offsets[1].z+2)<1.e-6,"Separate seating");
    const auto seated=slice_bodies(sources,setup);
    require(seated.layer_count==16&&std::abs(seated.size.x-24.)<1.e-6,"Separate footprint");
    verify(seated);
    setup.volume={22,40,6};
    reject(Issue::Envelope,[&]{(void)slice_bodies(sources,setup);});
    setup.centres=arrange(sources,*setup.plate,3,setup.volume);
    const auto narrow=slice_bodies(sources,setup);
    require(narrow.size.y>28&&narrow.size.x<13,"Ignored printer dimensions");
    reject(Issue::Unsupported,[&]{(void)verify(narrow);});
    setup.centres[1]=setup.centres[0];
    reject(Issue::Clearance,[&]{(void)slice_bodies(sources,setup);});
    reject(Issue::Geometry,[&]{(void)slice_bodies({});});
    Inputs touching{box,box};
    reject(Issue::Clearance,[&]{(void)slice_bodies(touching);});
    Inputs adjacent{source(BRepPrimAPI_MakeBox(4,4,1).Shape()),
        source(BRepPrimAPI_MakeBox(gp_Pnt(0,0,1.05),4,4,.95).Shape())};
    reject(Issue::Clearance,[&]{(void)slice_bodies(adjacent);});
    auto regular=slice_body(box);
    auto a=verify(regular);
    require(regular.layer_count==16&&regular.size==cam::Point{20,12,4}&&!regular.unresolved_support,"Bounds");
    require(a==verify(slice_body(box)),"Non-repeatable slicing");
    Settings placed;
    placed.plate=suggested_plate(box);
    auto& p=*placed.plate;
    require(p.origin==cam::Point{-193,507,-7},"Suggested plate offset");
    const auto translated=slice_body(box,placed);
    verify(translated);
    require(translated.layer_count==regular.layer_count&&translated.timeline.road_count()==regular.timeline.road_count(),"Explicit plate changed build");
    p.rotation_degrees.z=90;
    const auto basis=model_frame(p);
    auto world=basis.model({90.,54.,3.});
    require(std::abs(world.x+191.)<1e-8&&std::abs(world.y-517.)<1e-8&&std::abs(world.z+4.)<1e-8,"Plate transform");
    auto spun=slice_body(box,placed);
    require(std::abs(spun.size.x-12)<1e-6&&std::abs(spun.size.y-20)<1e-6,"Ignoring plate angle");
    placed.feed_percent=70;
    auto slow=slice_body(box,placed);
    require(slow.timeline.duration()>spun.timeline.duration()&&verify(slow)!=verify(spun),"Feed ignored");
    p.origin.x+=100;
    reject(Issue::Envelope,[&]{static_cast<void>(slice_body(box,placed));});
    p.origin.x-=100;p.origin.z+=1;
    reject(Issue::Envelope,[&]{static_cast<void>(slice_body(box,placed));});
    p.origin.z-=3;placed.supports=false;
    const auto raised=slice_body(box,placed);
    require(raised.layer_count==24&&raised.unresolved_support,"Unsupported air gap lost");
    const auto dense=slice_body(box,{Up::Z,.25,100});
    require(dense.timeline.segments().back().total.part_mm3>regular.timeline.segments().back().total.part_mm3,"Infill ignored");
    for(auto up:{Up::X,Up::MinusX,Up::Y,Up::MinusY,Up::MinusZ}){
        auto rotated=slice_body(box,{up,.3});
        require(rotated.size.z==(up==Up::MinusZ?4.:up==Up::Y||up==Up::MinusY?12.:20.),"Orientation");
        verify(rotated);
    }
    auto plate=BRepPrimAPI_MakeBox(gp_Pnt(-16,-16,0),32,32,5).Shape();
    auto hole=BRepPrimAPI_MakeCylinder(gp_Ax2({0,0,-1},{0,0,1}),7,8).Shape();
    auto bored=slice_body(source(BRepAlgoAPI_Cut(plate,hole).Shape()));
    verify(bored);
    auto from=print_start;
    for(const auto& step:bored.timeline.segments()){
        auto to=step.move.end;
        if(step.move.role!=Role::Travel){
            const auto dx=to.x-from.x,dy=to.y-from.y;
            const auto t=std::clamp(((80-from.x)*dx+(56-from.y)*dy)/(dx*dx+dy*dy),0.,1.);
            require(std::hypot(from.x+t*dx-80,from.y+t*dy-56)>7.23,"Material inside bore");
        }
        from=to;
    }
    auto ball=slice_body(source(BRepPrimAPI_MakeSphere(10.).Shape()));
    require(ball.layer_count==80&&ball.timeline.road_count()>1000,"Missing curved layers");
    reject(Issue::Geometry,[]{static_cast<void>(slice_body({}));});
    reject(Issue::Envelope,[]{static_cast<void>(slice_body(source(BRepPrimAPI_MakeBox(161,20,20).Shape())));});
    reject(Issue::TooThin,[]{static_cast<void>(slice_body(source(BRepPrimAPI_MakeBox(.3,10,5).Shape())));});
    BRep_Builder builder;
    TopoDS_Compound pair;builder.MakeCompound(pair);
    builder.Add(pair,plate);
    builder.Add(pair,BRepPrimAPI_MakeBox(gp_Pnt(20,0,0),.3,10,5).Shape());
    reject(Issue::TooThin,[&]{static_cast<void>(slice_body(source(pair)));});
    std::stop_source stop;stop.request_stop();
    reject(Issue::Cancelled,[&]{static_cast<void>(slice_body(box,{},stop.get_token()));});
    auto part=test::print_bracket();
    const auto cache=kernel::OcctKernel{}.evaluate_history(part.kernel_operations());
    const auto& body=cache.back();
    auto start=std::chrono::steady_clock::now();
    auto job=slice_body(body);
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"Bracket: "<<job.layer_count<<" layers, "<<job.timeline.road_count()<<" roads, "<<ms<<" ms"<<std::endl;
    require(job.layer_count==208&&!job.unresolved_support,"Bracket unsupported");
    bool bridge=false,base=false,contact=false;
    for(const auto& s:job.timeline.segments()){
        const auto& m=s.move;
        if(m.role==Role::Bridge)bridge=true;
        if(m.role==Role::Support||m.role==Role::Interface){
            require(m.end.x>94.&&m.end.z<=39.75,"Support inside bridge or contact gap");
            if(m.role==Role::Support)base=true;
            else contact=true;
        }
    }
    require(bridge&&base&&contact,"Missing bridge or supports");
    auto text=verify(job);
    auto no_support=slice_body(body,{Up::Z,.25,20,false});
    reject(Issue::Unsupported,[&]{std::ostringstream o;write_gcode(no_support,o);});
    auto flipped=slice_body(body,{Up::MinusZ,.25,20,false});
    require(!flipped.unresolved_support&&flipped.timeline.segments().back().total.support_mm3==0,"Flip still needs support");
    verify(flipped);
    if(argc==2){
        std::filesystem::path dir(argv[1]);
        std::filesystem::create_directories(dir);
        part.save(dir/"Drzak.prtz",cache);
        std::ofstream out(dir/"Drzak.gcode",std::ios::binary);
        out<<text;out.close();require(bool(out),"Example write failed");
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
