#include "../research/transition_tab.hpp"
#include <zima/document/bend.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <filesystem>
#include <zima/kernel/occt_kernel.hpp>
#include <iostream>
using namespace zima::kernel;
using namespace zima::kernel::transition_tab;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
double distance(Vec3 a,Vec3 b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
void example(OcctKernel& engine,const std::filesystem::path& dir){
    // A real open cylinder section meeting the circular end of the strip.
    const Strip transition{10,10,5,1};
    auto rim=transition;rim.width=25;
    ExtrusionRequest barrel;
    barrel.direction={0,0,-12};
    barrel.profile_region_id="sheet";barrel.outer_boundary_id="rim";
    barrel.outer_profile=solid(rim).sections.front().profile.outer_profile;
    barrel.outer_edge_source_ids={"outer","end","inner","start"};
    barrel.outer_vertex_source_ids={"a","b","c","d"};
    const auto parent=engine.evaluate_history({{"cylinder",barrel}}).back();
    const auto tab=engine.evaluate_history({{"tab",solid(transition)}}).back();
    check(std::abs(parent.volume-300)<1e-5,"Rolled sheet reference volume");
    std::filesystem::create_directories(dir);
    const auto file=(dir/"Transition-tab-R10-W10-H5.step").string();
    engine.export_step(std::vector<PlacedBody>{{parent},{tab}},file);
    OcctKernel reader;
    const auto received=reader.evaluate_history({{"step",StepRequest{file}}}).back();
    check(received.has_solid()&&std::abs(received.volume-350)<1e-2,"STEP volume after reopening");
}
void parent_contacts() {
    using namespace sheet_material;
    for(bool positive:{false,true})for(double side:{-1.,1.})for(double factor:{.32,.5}) {
        SheetMaterialDefinition source;
        source.kind=SheetMaterialDefinition::Kind::Cylinder;
        source.origin={13,25,-33};source.radius=side>0?19:20;
        source.thickness_sign=side;source.thickness=1;source.neutral_radius=19+factor;
        source.angle=1.5;
        const double station=12,axial=positive?30.:0.;
        bool rejected=false;
        try {static_cast<void>(at_rim(source,5,20,8,axial,positive,8,7));}
        catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Trimmed rim was not respected");
        const auto initial=at_rim(source,5,20,station,axial,positive,8,7);
        for(bool flat:{false,true,false}) {
            source.unfolded=flat;
            const auto tab=at_rim(source,5,20,station,axial,positive,8,7);
            for(double s:{-4.,-2.,0.,2.,4.})for(double d:{-.5,.5}){
                const auto p=point(source,{axial,station+s,d+.5*side,false});
                check(distance(tab.point(s,0,d,flat),p)<1e-10,"Gap on the parent rim");
                if(!flat)check(distance(tab.point(s,4,d),initial.point(s,4,d))<1e-10,"Changed on return");
            }
        }
    }
}
int main(int argc,char** argv) try {
    parent_contacts();
    OcctKernel engine;
    for(const auto& bad:{Strip{0,10,5,1},Strip{10,0,5,1},Strip{10,5,0,1},
        Strip{10,5,5,0},Strip{10,5,5,20},Strip{10,32,5,1}}) {
        bool rejected=false;
        try {static_cast<void>(solid(bad));}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Invalid input accepted");
    }
    for(double radius:{10.,50.,500.})for(double width:{5.,10.})for(double height:{5.,10.}) {
        Strip strip{radius,width,height,1.};
        if(width==5) {strip.anchor={42,58,-32};strip.rise={-1,0,0};strip.across={0,0,1};}
        strip.validate();
        // Compare both side fibres against a separately integrated reference.
        if(radius==10&&width==10&&height==5) {
            for(int side:{-1,1}){
                const double s=side*width*.5;
                double length=0;
                for(int i=1;i<=2000;++i)
                    length+=distance(strip.point(s,height*(i-1)/2000,0),strip.point(s,height*i/2000,0));
                check(std::abs(length-5.214018)<1e-6,"Incorrect edge development");
            }
        }
        for(double s:{-.5*width,0.,.5*width})for(double d:{-.5,0.,.5}) {
            const auto axis=sheet_material::sub(strip.anchor,sheet_material::mul(strip.outward,radius));
            check(std::abs(distance(strip.point(s,0,d),axis)-radius-d)<1e-10,"Circular entry");
            check(distance(strip.point(s,height,d),strip.point(s,height,d,true))<1e-10,"Straight exit");
            for(int i=0;i<=100;++i) {
                const double z=i*height/100;
                const auto p=strip.point(s,z,d);
                const auto a=strip.coordinates(p);
                check(distance(a,{s,z,d})<1e-10,"Inverse map");
                const auto flat=strip.point(a.x,a.y,a.z,true);
                const auto b=strip.coordinates(flat,true);
                check(distance(strip.point(b.x,b.y,b.z),p)<1e-10,"Return to formed material");
            }
        }
        for(bool flat:{false,true}){
            std::cout<<"Testing R="<<radius<<" W="<<width<<" H="<<height<<" flat="<<flat<<std::endl;
            HistoryOperation op{"tab",solid(strip,flat)};
            op.sheet_operation=SheetOperation::Bend;op.sheet_thickness=strip.thickness;
            const auto body=engine.evaluate_history({op}).back();
            check(body.has_solid(),"No transition solid");
            std::cout<<"Volume "<<body.volume<<std::endl;
            check(std::abs(body.volume-width*height)<width*height*1e-4,"Wrong volume");
            const auto geometry=zima::document::sheet_attachment_reference_geometry(body.mesh);
            int boundary=0;
            for(const auto& edge:body.mesh.edges) {
                if(sheet_edge_role(edge)!=SheetEdgeRole::Boundary||edge.points.size()<2)continue;
                const auto u=strip.coordinates(edge.points.front(),flat),v=strip.coordinates(edge.points.back(),flat);
                if(std::abs(u.y-height)>1e-7||std::abs(v.y-height)>1e-7)continue;
                if(std::abs(std::abs(u.x-v.x)-width)>=1e-7||edge.edge_treatment_endpoint_references.size()!=2)continue;
                for(int anchor:{0,1,2}) {
                    const auto origin=anchor==2?sheet_edge_midpoint_reference(edge.reference):
                        edge.edge_treatment_endpoint_references[anchor];
                    const auto refs=zima::document::bend_sheet_references(edge,origin);
                    const auto* found=zima::document::current_sheet_attachment_edge(refs,geometry);
                    check(found&&found->reference==edge.reference,"Straight attachment lost its identity");
                    check(zima::document::bend_attachment_profile_direction(refs,geometry).has_value(),"Missing joining face");
                }
                ++boundary;
            }
            check(boundary==2,"Missing sheet boundary at the straight end");
        }
    }
    if(argc==2)example(engine,argv[1]);
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
