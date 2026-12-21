#include "gear_alignment_fixture.hpp"
#include <iostream>
#include <set>
using namespace zima;
using namespace zima::test::alignment;
#include <zima/assembly/gear_alignment.hpp>
#include <zima/workspace/component_properties.hpp>
#include <zima/kernel/rigid_transform.hpp>
using namespace assembly;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main() try {
    kernel::OcctKernel k;
    auto part=make_gear(20);
    part.resolve_constructions();
    const auto packets=k.evaluate_history(part.kernel_operations());
    const auto& final=packets.back();
    auto doc=AssemblyDocument::create_default();
    auto fixed=AssemblyDocument::create_part_occurrence("Driver",part.document_id,{},{});
    auto moving=AssemblyDocument::create_part_occurrence("Wheel",part.document_id,{},{});
    fixed.grounded=true;
    moving.placement={40,0,0,0,0,5};
    doc.components={fixed,moving};doc.synchronize_history();
    std::array<std::optional<ToothFlank>,2> found;
    std::set<std::string> seen;
    for(auto ref:final.mesh.triangle_references) {
        if(!ref.valid()||!seen.insert(ref.owner_id+" "+ref.semantic_key).second)continue;
        for(int i:{0,1}) {
            ref.instance_path=InstancePath{}.child(doc.components[i].occurrence_id).encoded();
            const auto f=resolve_tooth_flank(doc,part,ref);
            if(!f)continue;
            if(f->copy==10*i&&f->right&&f->positive_width)found[i]=f;
        }
    }
    require(found[0]&&found[1],"Could not resolve two actual named involute faces");
    auto a=*found[0],b=*found[1];
    const auto fit=align_tooth_flanks(a,b);
    std::cout<<"phase "<<fit.turn_degrees<<" start "<<fit.start.x<<" "<<fit.start.y<<" "<<fit.start.z<<std::endl;
    require(fit.issue==ToothFitIssue::None&&std::abs(fit.turn_degrees+5)<1e-8,"Incorrect driver phase");
    require(std::abs(fit.start.x-20)<1e-8&&std::abs(fit.start.y)<1e-8&&
        std::abs(fit.start.z)<1e-8&&std::abs(fit.end.z-5)<1e-8,"Wrong contact segment");
    auto bad=b;bad.right=false;
    require(align_tooth_flanks(a,bad).issue==ToothFitIssue::OppositeFlanks,"Wrong side");
    bad=b;bad.positive_width=false;
    require(align_tooth_flanks(a,bad).issue==ToothFitIssue::DifferentWidths,"Partial width");
    bad=a;bad.copy=1;
    require(align_tooth_flanks(bad,b).issue==ToothFitIssue::OutsideContact,"Selected tooth lost");
    bad=b;bad.gear.center.x=39.9;
    require(align_tooth_flanks(a,bad).pitch.issue==PitchTransmissionIssue::NegativeBacklash,"Overclosure");
    bad=b;std::get<document::MechGearParameters>(bad.gear.parameters).module=3;
    require(align_tooth_flanks(a,bad).pitch.gear_issue==document::gear_geometry::PairPitchIssue::ModuleMismatch,"Module mismatch");
    bad=b;bad.gear.axis={0,1,0};
    require(align_tooth_flanks(a,bad).pitch.issue==PitchTransmissionIssue::NonparallelAxes,"Shaft angle");
    bad=b;bad.gear.center.z=11;
    require(align_tooth_flanks(a,bad).pitch.issue==PitchTransmissionIssue::NoAxialOverlap,"Axial overlap");
    for(double angle:{-4.,-1.,0.,2.,4.}) {
        auto shifted=a;
        const double r=angle*std::numbers::pi/180.;
        shifted.gear.radial_x={std::cos(r),std::sin(r),0};
        shifted.gear.radial_y={-std::sin(r),std::cos(r),0};
        const auto solution=align_tooth_flanks(shifted,b);
        require(solution.issue==ToothFitIssue::None&&std::abs(solution.turn_degrees+5+angle)<1e-8,"Conjugate motion");
        const auto p=solution.start;
        const double alpha=std::numbers::pi/9,rb=20*std::cos(alpha);
        // Both independently parameterized flanks must pass through the same point.
        for(int i:{0,1}) {
            const double x=i?40-p.x:p.x,y=i?-p.y:p.y;
            const auto t=std::acos(rb/std::hypot(x,y));
            require(std::abs(std::atan2(y,x)-((i?-r:r)+std::tan(alpha)-alpha-std::tan(t)+t))<1e-9,"Contact point off involute");
        }
    }
    // The contact is on an actual half-width, also when the shafts are
    // anti-parallel. Mirroring the second frame exchanges its transverse hand.
    auto reverse=b;
    reverse.gear.axis={0,0,-1};reverse.gear.radial_y={b.gear.radial_x.y,-b.gear.radial_x.x,0};
    reverse.positive_width=false;reverse.right=false;
    const auto turned=align_tooth_flanks(a,reverse);
    require(turned.issue==ToothFitIssue::None&&std::abs(turned.turn_degrees+4)<1e-8,"Opposite shafts");
    auto ring=b;
    auto& internal=std::get<document::MechGearParameters>(ring.gear.parameters);
    internal.kind=Kind::Internal;internal.teeth=60;
    ring.gear.radius=60;ring.copy=30;ring.right=false;
    auto pinion=a;pinion.copy=10;
    const auto inside=align_tooth_flanks(pinion,ring);
    require(inside.issue==ToothFitIssue::None&&std::abs(inside.turn_degrees+8)<1e-8&&
        std::abs(inside.start.x+20)<1e-9,"Internal mesh");
    auto loose=b;loose.gear.center.x=40.1;
    const auto gap=align_tooth_flanks(a,loose);
    require(gap.issue==ToothFitIssue::None&&gap.pitch.transverse_backlash>0&&
        std::abs(gap.turn_degrees+5)>0.01,"Working backlash");
    const double beta=std::numbers::pi/12;
    auto h1=a,h2=b;
    std::get<document::MechGearParameters>(h1.gear.parameters).helix_degrees=15;
    std::get<document::MechGearParameters>(h2.gear.parameters).helix_degrees=-15;
    h1.gear.radius=h2.gear.radius=20/std::cos(beta);
    h2.gear.center.x=2*h1.gear.radius;
    const auto screw=align_tooth_flanks(h1,h2);
    require(screw.issue==ToothFitIssue::None&&std::abs(screw.turn_degrees+5)<1e-8&&
        screw.end.z-screw.start.z>9.99&&screw.end.y-screw.start.y>2,"Helical contact");
    for(auto p:{screw.start,screw.end}){
        const auto angle=std::atan(std::tan(std::numbers::pi/9)/std::cos(beta));
        const auto rb=h1.gear.radius*std::cos(angle);
        const auto pressure=std::acos(rb/std::hypot(p.x,p.y));
        require(std::abs(std::atan2(p.y,p.x)-p.z*std::tan(beta)/h1.gear.radius-
            (std::tan(angle)-angle-std::tan(pressure)+pressure))<1e-9,"Helical flank mismatch");
    }
    const auto value=rotate_gear(moving.placement,b.gear,fit.turn_degrees);
    require(std::abs(value.x-40)<1e-10&&std::abs(value.rotation_z)<1e-9,"Wheel pivot");
    std::cout<<"Tooth contact and rejection checks passed"<<std::endl;
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
