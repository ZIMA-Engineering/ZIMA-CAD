#include "profile_solid_fixture.hpp"
#include <zima/mechanisms/planar_mechanism.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QTemporaryDir>
#include <array>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
}
int main(int argc,char** argv) {
    try {
        QTemporaryDir temporary;
        check(temporary.isValid(),"Cannot create isolated native mechanism directory");
        // An explicitly supplied path preserves the independent construction
        // example for inspection. Never overwrite an existing authored model.
        const auto directory=argc>1?std::filesystem::path(argv[1]):std::filesystem::path(temporary.path().toStdString());
        std::filesystem::create_directories(directory);
        check(!std::filesystem::exists(directory/"four-bar.asmz"),"Native fixture destination already exists");
        const std::array<double,4> lengths{80,20,70,60};
        const std::array<const char*,4> names{"ground","crank","coupler","rocker"};
        const std::array<const char*,4> colors{"#888888","#E05040","#40A8D0","#E0B040"};
        auto assembly=assembly::AssemblyDocument::create_default();assembly.name="Four-bar construction example";
        kernel::OcctKernel kernel;
        for(std::size_t i=0;i<4;++i) {
            const auto path=directory/(std::string(names[i])+".prtz");
            check(!std::filesystem::exists(path),"Part fixture destination already exists");
            auto part=document::PartDocument::create_default();part.name=names[i];
            auto feature=test::rectangular_feature(part,{lengths[i]+8,8,4});feature.placement.x=lengths[i]/2;
            part.history={feature};document::BodyHistoryGraph graph;static_cast<void>(graph.create_body(names[i]));
            graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
            const auto calculated=kernel.evaluate_history(part.kernel_operations());part.save(path,calculated);
            auto occurrence=assembly::AssemblyDocument::create_part_occurrence(names[i],part.document_id,path.filename(),calculated.back());
            occurrence.body_color_override=colors[i];occurrence.grounded=i==0;
            assembly.components.push_back(std::move(occurrence));
        }
        constexpr double theta=.7;
        const mechanisms::Point2 a{20*std::cos(theta),20*std::sin(theta)},d{80,0};
        const double dx=d[0]-a[0],dy=d[1]-a[1],distance=std::hypot(dx,dy);
        const double along=(70*70-60*60+distance*distance)/(2*distance),height=std::sqrt(70*70-along*along);
        const mechanisms::Point2 b{a[0]+(along*dx-height*dy)/distance,a[1]+(along*dy+height*dx)/distance};
        const std::array<mechanisms::PlanarPose,4> construction{{{},{{},theta},{a,std::atan2(b[1]-a[1],b[0]-a[0])},{d,std::atan2(b[1],b[0]-80)}}};
        for(std::size_t i=0;i<4;++i) {
            auto& place=assembly.components[i].placement;
            place.x=construction[i].origin[0];place.y=construction[i].origin[1];place.rotation_z=construction[i].angle*180/std::numbers::pi;
        }
        assembly.synchronize_history();const auto path=directory/"four-bar.asmz";assembly.save(path);
        auto loaded=assembly::AssemblyDocument::load(path);
        check(loaded.components.size()==4,"Native four-bar did not reopen");
        assembly::AssemblySession session(loaded);const auto revision=session.revision();const auto dirty=session.is_dirty();
        mechanisms::PlanarDefinition definition;
        for(std::size_t i=0;i<4;++i)definition.bodies.push_back({loaded.components[i].occurrence_id,construction[i],i==0});
        definition.joints={{"O",mechanisms::JointKind::Revolute,{0,{}},{1,{}}},
            {"A",mechanisms::JointKind::Revolute,{1,{20,0}},{2,{}}},
            {"B",mechanisms::JointKind::Revolute,{2,{70,0}},{3,{60,0}}},
            {"D",mechanisms::JointKind::Revolute,{0,{80,0}},{3,{}}}};
        definition.branches={{{1,{20,0}},{0,{80,0}},{2,{70,0}}}};
        mechanisms::PlanarMechanism motion(definition);
        const auto count=kernel::body_calculation_count.load();
        for(int frame=1;frame<=720;++frame)check(motion.move_to(theta+frame*std::numbers::pi/180).valid(),"Native source motion failed");
        check(kernel::body_calculation_count.load()==count,"Motion recalculated material");
        check(session.revision()==revision&&session.is_dirty()==dirty&&!session.can_undo(),"Transient motion changed document history");
        for(std::size_t i=0;i<4;++i) {
            const auto& original=loaded.components[i];const auto& current=session.document().components[i];
            check(current.placement==original.placement&&current.occurrence_id==definition.bodies[i].id&&
                current.calculated_source.shares_with(original.calculated_source),"Motion changed construction or source sharing");
        }
        const auto reopened=assembly::AssemblyDocument::load(path);
        for(std::size_t i=0;i<4;++i)check(reopened.components[i].placement==loaded.components[i].placement,"Saved construction contains motion pose");
        std::cout<<"Native four-bar: four authored Parts, current-format Assembly reopen, 720 transient poses, zero per-frame body calculations, unchanged construction/IDs/source sharing/revision/Undo passed\n";
        if(argc>1)std::cout<<"Construction-only example: "<<path.string()<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
