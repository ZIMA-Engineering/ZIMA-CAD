#include "profile_request_fixture.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <Standard_Failure.hxx>
#include <chrono>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace zima;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
double radius_at(double phase,double major,double minor,double pitch,bool external,bool whitworth) {
    const double x=std::abs(std::remainder(phase,pitch));
    if(whitworth) {
        const double alpha=27.5*std::numbers::pi/180;
        const double radius=(pitch/(2*std::tan(alpha))-(major-minor))/(2*(1/std::sin(alpha)-1));
        const double width=radius*std::cos(alpha);
        if(x<width)return major-radius+std::sqrt(radius*radius-x*x);
        if(x>pitch/2-width)return minor+radius-std::sqrt(radius*radius-std::pow(pitch/2-x,2));
        return major-radius*(1-std::sin(alpha))-(x-width)/std::tan(alpha);
    }
    if(x<pitch/16)return major;
    if(external) {
        const double radius=7*std::sqrt(3.)*pitch/16-(major-minor);
        if(x>pitch/2-std::sqrt(3.)*radius/2)
            return minor+radius-std::sqrt(radius*radius-std::pow(pitch/2-x,2));
    }
    return std::max(minor,major-std::sqrt(3.)*(x-pitch/16));
}
void verify(bool external,bool whitworth,bool left,double runout) {
    const double major=5,pitch=1.5,length=7.15;
    const double minor=major-(whitworth?.640327:(external?17*std::sqrt(3.)/48:5*std::sqrt(3.)/16))*pitch;
    kernel::ThreadSurfaceRequest request;
    request.modeled=true;request.left_hand=left;request.pitch=pitch;
    request.profile=whitworth?kernel::ThreadSurfaceRequest::Profile::Whitworth:kernel::ThreadSurfaceRequest::Profile::Metric;
    request.nominal_radius=major;request.root_radius=minor;request.length=length;
    request.runout_start=runout;request.runout_end=runout;
    request.side=external?kernel::ThreadSurfaceRequest::Side::External:kernel::ThreadSurfaceRequest::Side::Internal;
    const double stock_radius=external?major:major+3;
    std::vector<kernel::HistoryOperation> operations{
        {"stock",static_cast<kernel::ExtrusionRequest>(test::CircularExtrusion{stock_radius,length})},
        {"thread",request}};
    const auto start=std::chrono::steady_clock::now();
    kernel::OcctKernel kernel;
    std::cout<<"begin external="<<external<<" whitworth="<<whitworth<<" left="<<left<<" runout="<<runout<<std::endl;
    const auto result=kernel.evaluate_history(operations);
    require(result.size()==2&&result.back().calculation_errors.empty(),"Modeled thread calculation failed");
    auto final=result.back();kernel.ensure_body_properties(final);
    const auto shape=kernel::read_calculated_body_shape(final);
    require(BRepCheck_Analyzer(shape,true).IsValid(),"Modeled thread produced invalid material");
    BRepClass3d_SolidClassifier classifier(shape);
    for(double z:{.35,1.8,3.8,6.8})for(double angle:{.4,1.9,4.1})for(double fraction:{.2,.7}) {
        const double phase=z-(left?-1:1)*pitch*angle/(2*std::numbers::pi);
        double radius=radius_at(phase,major,minor,pitch,external,whitworth);
        if(runout>0) {
            const double factor=std::min({1.,z/runout,(length-z)/runout});
            radius=external?std::max(radius,major-factor*(major-minor)):
                std::min(radius,minor+factor*(major-minor));
        }
        const double sample=minor+fraction*(major-minor);
        if(std::abs(sample-radius)<1e-5)continue;
        classifier.Perform(gp_Pnt(sample*std::cos(angle),sample*std::sin(angle),z),1e-7);
        if(classifier.State()!=((external?sample<radius:sample>radius)?TopAbs_IN:TopAbs_OUT))
            std::cerr<<"sample z="<<z<<" angle="<<angle<<" r="<<sample<<" boundary="<<radius<<" state="<<int(classifier.State())<<std::endl;
        require(classifier.State()==((external?sample<radius:sample>radius)?TopAbs_IN:TopAbs_OUT),
            "Modeled thread does not match its pitch, hand, profile or runout equation");
    }
    if(runout==0) {
        double mean_square=0;
        constexpr int count=100000;
        for(int i=0;i<count;++i) {
            const double r=radius_at((i+.5)*pitch/count,major,minor,pitch,external,whitworth);
            mean_square+=r*r/count;
        }
        const double expected=std::numbers::pi*length*(external?mean_square:stock_radius*stock_radius-mean_square);
        require(std::abs(final.volume-expected)<expected*2e-7,"Modeled thread volume differs from its axial equation");
    } else {
        double mean_square=0;
        constexpr int axial_count=1000,phase_count=4000;
        for(int zi=0;zi<axial_count;++zi) {
            const double z=(zi+.5)*length/axial_count;
            const double factor=std::min({1.,z/runout,(length-z)/runout});
            for(int pi=0;pi<phase_count;++pi) {
                double r=radius_at((pi+.5)*pitch/phase_count,major,minor,pitch,external,whitworth);
                r=external?std::max(r,major-factor*(major-minor)):
                    std::min(r,minor+factor*(major-minor));
                mean_square+=r*r/(axial_count*phase_count);
            }
        }
        const double expected=std::numbers::pi*length*(external?mean_square:stock_radius*stock_radius-mean_square);
        require(std::abs(final.volume-expected)<expected*2e-6,"Modeled runout volume differs from its independent axial integral");
    }
    const auto reopened=document::load_body_result(document::serialize_body_result(final));
    require(reopened.source_fingerprint==final.source_fingerprint,"Thread calculated persistence changed identity");
    require(std::ranges::any_of(final.mesh.triangle_references,[](const auto& face) {
        return face.owner_id=="thread"&&face.semantic_key.starts_with("thread:modeled:");
    }),"Modeled thread faces have no authored profile identity");
    const auto physical_fingerprint=kernel::history_fingerprint(operations,2);
    std::get<kernel::ThreadSurfaceRequest>(operations.back().primitive).modeled=false;
    const auto cosmetic=kernel.evaluate_history_incremental(operations,result);
    auto plain=cosmetic.back();kernel.ensure_body_properties(plain);
    require(std::abs(plain.volume-std::numbers::pi*stock_radius*stock_radius*length)<1e-6,
        "Unchecked standalone thread changed material");
    require(physical_fingerprint!=plain.source_fingerprint,"Thread mode did not invalidate material reuse");
    std::cout<<"external="<<external<<" whitworth="<<whitworth<<" left="<<left<<" runout="<<runout
        <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<std::endl;
}
void verify_placed_limit(bool external,bool left) {
    kernel::ThreadSurfaceRequest request;
    request.modeled=true;request.left_hand=left;request.pitch=1.5;
    request.nominal_radius=5;request.root_radius=5-(external?17*std::sqrt(3.)/48:5*std::sqrt(3.)/16)*request.pitch;
    request.length=8;request.runout_end=0;request.start_offset=2;
    request.origin={11,12,13};request.axis_direction={0,1,0};request.radial_direction={0,0,1};
    request.end_plane_origin=kernel::Vec3{11,18,13};request.end_plane_normal={1,3,2};
    request.side=external?kernel::ThreadSurfaceRequest::Side::External:kernel::ThreadSurfaceRequest::Side::Internal;
    auto stock=static_cast<kernel::ExtrusionRequest>(test::CircularExtrusion{external?5.:8.,12});
    std::get<kernel::ExtrusionRequest::CircleProfile>(stock.outer_profile).center=request.origin;
    stock.direction={0,12,0};
    kernel::OcctKernel engine;
    auto final=engine.evaluate_history({{"stock",stock},{"thread",request}}).back();
    const auto shape=kernel::read_calculated_body_shape(final);
    require(BRepCheck_Analyzer(shape,true).IsValid(),"Placed thread is invalid");
    BRepClass3d_SolidClassifier classifier(shape);
    // Radial +Z, tangent +X, axis +Y: evaluate the independent local screw
    // equation and the authored oblique halfspace in world coordinates.
    for(double z:{.35,2.1,3.8,5.6,7.2})for(double angle:{.4,1.9,4.1})for(double fraction:{.2,.7}) {
        const double r=request.root_radius+fraction*(5-request.root_radius);
        const double x=11+r*std::sin(angle),y=14+z,w=13+r*std::cos(angle);
        const double phase=z-(left?-1:1)*request.pitch*angle/(2*std::numbers::pi);
        const double surface=radius_at(phase,5,request.root_radius,request.pitch,external,false);
        const double end=(x-11)+3*(y-18)+2*(w-13);
        if(std::abs(end)<1e-5||std::abs(r-surface)<1e-5)continue;
        const bool cut=end<0&&(external?r>surface:r<surface);
        classifier.Perform(gp_Pnt(x,y,w),1e-7);
        require(classifier.State()==(cut?TopAbs_OUT:TopAbs_IN),"Placed thread changed handedness, start or Up To side");
    }
    std::cout<<"placed external="<<external<<" left="<<left<<" oblique end passed\n";
}
}
int main(){try{
    for(bool external:{false,true})for(bool whitworth:{false,true})for(bool left:{false,true})
        verify(external,whitworth,left,0);
    for(bool external:{false,true})for(bool whitworth:{false,true})for(bool left:{false,true})
        for(double runout:{.7,1.5})verify(external,whitworth,left,runout);
    for(bool external:{false,true})for(bool left:{false,true})verify_placed_limit(external,left);
    std::cout<<"Modeled thread kernel contracts passed\n";
}catch(const Standard_Failure& error){std::cerr<<typeid(error).name()<<": "<<error.GetMessageString()<<std::endl;return 1;}
catch(const std::exception& error){std::cerr<<error.what()<<std::endl;return 1;}}
