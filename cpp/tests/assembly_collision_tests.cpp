#include "profile_request_fixture.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_collisions.hpp>
#include <chrono>
#include <iostream>

using namespace zima;
using namespace assembly;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main() try {
    kernel::OcctKernel k;
    const auto body=test::profile_body(k,{10,10,10});
    auto doc=AssemblyDocument::create_default();
    const auto add=[&](AssemblyDocument& target,double x){
        auto part=AssemblyDocument::create_part_occurrence("Box","box",{},body);
        part.placement.x=x;
        part.grounded=true;
        target.components.push_back(std::move(part));
        target.synchronize_history();
    };
    add(doc,0);add(doc,10);
    std::atomic_bool stop{};
    const auto run=[&]{return workspace::check_collisions(workspace::collision_input(doc),stop);};
    auto result=run();
    check(result.overlaps.empty()&&result.objects==2&&result.unavailable.empty(),"Face contact");
    doc.components.back().placement.x=10.01;
    check(run().candidates==0,"Separated bounds");
    doc.components.back().placement.x=8.5;
    doc.components.back().visible=false;
    const auto frozen=workspace::collision_input(doc);
    doc.components.back().suppressed=true;
    check(run().objects==1,"Suppression");
    result=workspace::check_collisions(frozen,stop);
    check(result.overlaps.size()==1&&std::abs(result.overlaps.front().volume_mm3-150)<1.e-7&&
          result.overlaps.front().first!=result.overlaps.front().second,"Hidden or repeated instance");
    doc.components.back().suppressed=false;
    doc.components.back().placement.x=0;
    check(std::abs(run().overlaps.at(0).volume_mm3-1000)<1.e-7,"Full overlap");
    doc.components.back().source_missing=true;
    check(run().unavailable.size()==1,"Missing source");
    doc.components.back().source_missing=false;
    doc.components.back().placement_valid=false;
    check(run().unavailable.size()==1,"Invalid placement");
    doc.components.back().placement_valid=true;
    doc.components.back().placement.x=100;
    auto child=AssemblyDocument::create_default();
    add(child,5);
    auto sub=AssemblyDocument::create_assembly_occurrence("Sub",child.document_id,{},child);
    sub.placement.rotation_z=90;
    sub.placement.x=10;
    doc.components.push_back(std::move(sub));
    doc.synchronize_history();
    result=run();
    check(result.objects==3&&result.overlaps.size()==1&&result.unavailable.empty()&&
          std::abs(result.overlaps.front().volume_mm3-500)<1.e-7,"Nested rotation or units");
    const auto by_id=workspace::check_collisions(workspace::collision_input(doc,workspace::CollisionPaths::InstanceIds),stop);
    const auto first=InstancePath{}.child(doc.components.front().occurrence_id).encoded();
    const auto nested=InstancePath{}.child(doc.components.back().occurrence_id).child(child.components.front().occurrence_id).encoded();
    const auto& pair=by_id.overlaps.at(0);
    check((pair.first==first&&pair.second==nested)||(pair.first==nested&&pair.second==first),"Collision paths");
    doc.history_cursor=1;
    check(run().objects==1,"Rolled back components");
    doc.history_cursor=doc.history_order.size();
    stop=true;
    check(run().overlaps.empty(),"Cancellation");
    stop=false;
    doc=AssemblyDocument::create_default();
    const auto cylinder=k.evaluate_history({{"cylinder",test::CircularExtrusion{5,10},kernel::BooleanOperation::Add}}).back();
    for(int i=0;i<2;++i)doc.components.push_back(AssemblyDocument::create_part_occurrence("Cylinder","cylinder",{},cylinder));
    doc.synchronize_history();
    doc.components.back().placement.x=10;
    result=run();
    check(result.unavailable.empty()&&result.overlaps.empty(),"Line contact");
    doc.components.back().placement.x=8;
    doc.components.back().placement.y=8;
    result=run();
    check(result.candidates==1&&result.unavailable.empty()&&result.overlaps.empty(),"Overlapping boxes, separate cylinders");
    doc.components.back().placement.y=0;
    result=run();
    check(std::abs(result.overlaps.at(0).volume_mm3-10*(50*std::acos(.8)-24))<1.e-6,"Curved overlap volume");
    doc=AssemblyDocument::create_default();
    for(int i=0;i<100;++i)add(doc,i*20.);
    const auto start=std::chrono::steady_clock::now();
    result=run();
    check(result.objects==100&&result.overlaps.empty()&&result.candidates==0,"Separated pattern");
    std::cout<<"100 components, zero Boolean operations, "<<
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms\n";
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
