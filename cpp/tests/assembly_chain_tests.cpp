#include "profile_solid_fixture.hpp"
#include <zima/assembly/component_placement_context.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/workspace.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace zima;
using namespace zima::assembly;
using Clock=std::chrono::steady_clock;

void check(bool valid,const char* message) {
    if(!valid)throw std::runtime_error(message);
}

// Two independent stacks. Each block seats on the previous block's exact top
// plane. A module owns one Skeleton and positions its own Part on that datum.
// A higher-level mate moves the complete module, never the Part inside it.
void run_stack(int count,bool mixed) {
    kernel::OcctKernel kernel;
    workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_feature(part,{10,12,6}));
    auto shape=kernel.evaluate_history(part.kernel_operations());
    const auto& faces=shape.back().mesh.original_references.triangle_references;
    auto face=[&](double z) {
        const auto f=std::ranges::find_if(faces,[&](const auto& item) {
            const auto& plane=item.surface;
            return plane && plane->kind==kernel::SurfaceGeometry::Kind::Plane &&
                std::abs(plane->origin.z-z)<1e-8 && std::abs(plane->axis.z)>0.999999;
        });
        check(f!=faces.end(),"Missing analytic stack support");
        return MateReference{MateReferenceKind::Face,{},f->owner_id,f->semantic_key};
    };
    const auto lower=face(-3),upper=face(3);
    const auto block=AssemblyDocument::create_part_occurrence("Block",part.document_id,"Block.prtz",shape.back());
    live.add_part(part,shape,"Block.prtz");
    auto module=AssemblyDocument::create_default();
    if(mixed) {
        auto skeleton=document::PartDocument::create_default();
        skeleton.history.push_back(test::rectangular_feature(skeleton,{2,2,2}));
        auto datum_shape=kernel.evaluate_history(skeleton.kernel_operations());
        auto datum=AssemblyDocument::create_part_occurrence("Layout",skeleton.document_id,
            "Stack_SKELETON.prtz",datum_shape.back());
        check(is_skeleton(datum),"Invalid Skeleton fixture");
        live.add_part(skeleton,datum_shape,datum.source_path);
        datum.grounded=true;
        auto inner=block;
        const auto xy=[](const PartOccurrence& item) {
            return MateReference{MateReferenceKind::Face,InstancePath{}.child(item.occurrence_id),
                item.source_document_id+":origin","origin:plane:xy"};
        };
        inner.placement_references.push_back({MateKind::PlaneCoincident,xy(inner),xy(datum)});
        module.components={datum,inner};
        live.add_assembly(module,"Module.asmz");
    }
    auto top=AssemblyDocument::create_default();
    const auto ref=[&](const PartOccurrence& item,bool from) {
        auto r=from?lower:upper;
        r.instance_path=InstancePath{}.child(item.occurrence_id);
        if(item.source_kind==ComponentSourceKind::Assembly) {
            const auto& child=module.components[from?0:1];
            r.instance_path=r.instance_path.child(child.occurrence_id);
            if(from) {
                r.owner_id=child.source_document_id+":origin";
                r.semantic_key="origin:plane:xy";
            }
        }
        return r;
    };
    for(int stack=0;stack<2;++stack)for(int i=0;i<count;++i) {
        const bool sub=mixed&&i%2;
        auto item=sub?AssemblyDocument::create_assembly_occurrence("Module",module.document_id,"Module.asmz",module):block;
        item.occurrence_id=kernel::make_stable_id();
        item.grounded=i==0;
        item.placement.x=stack*40.;
        if(i) item.placement_references.push_back({MateKind::PlaneCoincident,
            ref(item,true),ref(top.components.back(),false),sub?3.:0.,!sub});
        top.components.push_back(std::move(item));
    }
    const auto id=top.document_id;
    live.add_assembly(std::move(top),"Stack.asmz");
    auto& session=live.open_assembly(id)->session;
    const auto measure=[&](const char* label,int first,double delta,std::size_t visits) {
        auto full=session.document();
        const auto visits_before=component_placement_visit_count;
        const auto before=kernel::body_calculation_count.load();
        const auto revision=session.revision();
        auto start=Clock::now();
        workspace::regenerate_assembly(live,kernel,id);
        const auto end=Clock::now();
        const auto& doc=session.document();
        const auto visited=component_placement_visit_count-visits_before;
        check(visited==visits,"Unexpected placement traversal size");
        check(session.revision()==revision && before==kernel::body_calculation_count.load(),"Regeneration authored history or calculated material");
        for(int i=0;i<2*count;++i) {
            const auto& item=doc.components[i];
            const double expected=(i%count)*6.+((i>=first && i<count)?delta:0.);
            if(!item.placement_valid || std::abs(item.placement.z-expected)>1e-7 ||
                    std::abs(item.placement.x-(i<count?0.:40.))>1e-7 ||
                    std::abs(item.placement.y)>1e-7)
                throw std::runtime_error(std::string(label)+" stack position "+std::to_string(i)+" got "+std::to_string(item.placement.z)+" expected "+std::to_string(expected));
        }
        // Use the pre-regeneration poses with the refreshed authoritative
        // sources. The full scene path cannot consult the mate checkpoint.
        for(int i=0;i<2*count;++i) {
            full.components[i].calculated_source=doc.components[i].calculated_source;
            full.components[i].nested_snapshot=doc.components[i].nested_snapshot;
            full.components[i].source_name=doc.components[i].source_name;
        }
        ComponentPlacementContext(full).solve(full);
        check(full.occurrence_snapshot()==doc.occurrence_snapshot(),"Incremental and full solutions differ");
        const auto milliseconds=std::chrono::duration<double,std::milli>(end-start).count();
        std::cout<<(mixed?"mixed":"parts")<<" count="<<count<<" "<<label<<" visits="<<visited<<" ms="<<milliseconds<<std::endl;
    };
    measure("initial",0,0,2*count+(mixed?2:0));
    measure("unchanged",0,0,0);
    for(const int index:{0,count/2,count-1}) {
        auto next=session.document();
        if(index==0)next.components.front().placement.z+=2.;
        else next.components[index].placement_references.front().offset+=2.;
        session.commit(std::move(next));
        measure(index==0?"first":index==count-1?"last":"middle",index,2.,count-index);
        check(session.undo(),"Stack edit was not undoable");
        measure("undo",0,0,count-index);
        if(count<=12) {
            check(session.redo(),"Stack edit was not redoable");
            measure("redo",index,2.,count-index);
            check(session.undo(),"Stack redo was not undoable");
            measure("restore",0,0,count-index);
        }
    }
    if(count>12)return;
    // A drag previews only the edited row. Releasing it must include the
    // complete downstream range and leave the other stack untouched.
    auto preview=session.document();
    const auto context=ComponentPlacementContext(preview);
    const auto moving=preview.components[1].occurrence_id;
    preview.components[1].placement_references[0].offset+=1.;
    auto full=preview;
    ComponentPlacementContext(full).solve(full);
    check(context.solve(preview,moving,false)==1 &&
        preview.components[1].placement==full.components[1].placement &&
        preview.components[2].placement==session.document().components[2].placement,
        "An interactive preview moved a follower");
    check(context.solve(preview,moving)==static_cast<std::size_t>(count-1) &&
        preview.occurrence_snapshot()==full.occurrence_snapshot(),"Released drag differs from the full solve");

    // Change the shared unsaved Part without changing its face identities.
    test::resize_rectangular_feature(part,part.history.front(),{10,12,8});
    live.open_part(part.document_id)->session.commit(part,kernel.evaluate_history(part.kernel_operations()));
    workspace::regenerate_assembly(live,kernel,id);
    for(int i=0;i<2*count;++i) {
        const auto level=i%count;
        // A module seats its datum 3 mm above the preceding top. A plain
        // Part seats its bottom face 4 mm below its own origin.
        const auto expected=level*8.-(mixed?(level+1)/2:0);
        const auto& item=session.document().components[i];
        check(item.placement_valid&&std::abs(item.placement.z-expected)<1e-7,"Changed source geometry was ignored");
    }
    check(live.open_part(part.document_id)->session.undo(),"Cannot undo changed source");
    measure("source-undo",0,0,2*count+(mixed?1:0));

    if(mixed) {
        auto& nested=live.open_assembly(module.document_id)->session;
        auto edit=nested.document();
        edit.components[1].placement_references[0].offset=1.;
        nested.commit(std::move(edit));
        workspace::regenerate_assembly(live,kernel,id);
        for(int i=0;i<2*count;++i) {
            const auto level=i%count;
            const auto& item=session.document().components[i];
            check(item.placement_valid&&std::abs(item.placement.z-level*6.-level/2)<1e-7,
                "A nested mate change did not reach the next Part");
        }
        const auto snapshot=session.document().occurrence_snapshot();
        const auto visits=component_placement_visit_count;
        workspace::regenerate_assembly(live,kernel,id);
        check(component_placement_visit_count==visits && session.document().occurrence_snapshot()==snapshot,
            "An unchanged nested seed did not reuse the solved pose");
        check(nested.undo(),"Cannot undo changed nested mate");
        measure("nested-undo",0,0,2*count-2+1);
        return;
    }
    auto broken=session.document();
    auto& row=broken.components[1].placement_references[0];
    const auto target=row.target_reference;
    row.target_reference.semantic_key="unknown";
    broken.calculate_placement_references();
    for(int i=0;i<2*count;++i) {
        const auto& item=broken.components[i];
        check(item.placement_valid==(i==0||i>=count) &&
            item.placement==session.document().components[i].placement,"Lost support changed a frame or unrelated branch");
    }
    row.target_reference=target;
    broken.calculate_placement_references();
    check(broken.occurrence_snapshot()==session.document().occurrence_snapshot(),"Mate recovery failed");
    row.target_reference.instance_path=InstancePath{}.child(broken.components[count].occurrence_id);
    broken.components[count].placement.z=5.;
    broken.calculate_placement_references();
    check(std::abs(broken.components[count-1].placement.z-(6.*(count-1)+5.))<1e-7,"Changed target ignored");
    row.target_reference.instance_path=InstancePath{}.child(broken.components[2].occurrence_id);
    bool rejected=false;
    const auto before=broken.occurrence_snapshot();
    try {broken.calculate_placement_references();} catch(const std::runtime_error&) {rejected=true;}
    check(rejected&&broken.occurrence_snapshot()==before,"Cycle was accepted or partially published");

    namespace fs=std::filesystem;
    const auto folder=fs::temp_directory_path()/("zima-stack-"+id);
    check(fs::create_directory(folder),"Cannot create stack fixture directory");
    const auto file=folder/"Stack.asmz";
    live.open_part(part.document_id)->session.document().save(folder/"Block.prtz",shape);
    session.document().save(file);
    auto reopened=AssemblyDocument::load(file);
    reopened.calculate_placement_references();
    for(int i=0;i<2*count;++i) {
        const auto& a=reopened.components[i];
        const auto& b=session.document().components[i];
        check(a.placement_valid && a.placement==b.placement && a.placement_references==b.placement_references,
            "Native stack lost a placement or support identity");
    }
    fs::remove_all(folder);
}
// The same number of blocks, all driven by the same Skeleton plane. Each
// child owns its offset and has no dependency on neighbouring blocks.
void run_layout(int count) {
    kernel::OcctKernel kernel;
    workspace::Workspace live;
    auto part=document::PartDocument::create_default();
    part.history.push_back(test::rectangular_feature(part,{10,12,6}));
    auto shape=kernel.evaluate_history(part.kernel_operations());
    live.add_part(part,shape,"Block.prtz");
    auto layout=document::PartDocument::create_default();
    layout.history.push_back(test::rectangular_feature(layout,{1,1,1}));
    auto datum=kernel.evaluate_history(layout.kernel_operations());
    live.add_part(layout,datum,"Layout_SKELETON.prtz");
    auto top=AssemblyDocument::create_default();
    auto root=AssemblyDocument::create_part_occurrence("Layout",layout.document_id,"Layout_SKELETON.prtz",datum.back());
    check(is_skeleton(root),"Missing layout Skeleton");
    root.grounded=true;
    top.components.push_back(root);
    const auto xy=[](const PartOccurrence& item) {
        return MateReference{MateReferenceKind::Face,InstancePath{}.child(item.occurrence_id),
            item.source_document_id+":origin","origin:plane:xy"};
    };
    const auto block=AssemblyDocument::create_part_occurrence("Block",part.document_id,"Block.prtz",shape.back());
    for(int i=0;i<2*count;++i) {
        auto item=block;
        item.occurrence_id=kernel::make_stable_id();
        item.placement.x=i<count?0.:40.;
        item.placement_references.push_back({MateKind::PlaneCoincident,xy(item),xy(root),(i%count)*6.});
        top.components.push_back(std::move(item));
    }
    const auto id=top.document_id;
    live.add_assembly(std::move(top),"Direct.asmz");
    auto& session=live.open_assembly(id)->session;
    const auto measure=[&](const char* label,double dz,std::size_t visits,bool compare) {
        auto full=session.document();
        const auto before=kernel::body_calculation_count.load();
        const auto revision=session.revision();
        const auto start_visits=component_placement_visit_count;
        const auto batches=component_placement_parallel_batches;
        const auto start=Clock::now();
        workspace::regenerate_assembly(live,kernel,id);
        const auto end=Clock::now();
        const auto& doc=session.document();
        check(session.revision()==revision && before==kernel::body_calculation_count.load(),"Skeleton update changed history or material");
        check(component_placement_visit_count-start_visits==visits,"Unexpected Skeleton traversal size");
        const bool parallel=visits>=32 && std::thread::hardware_concurrency()>1 &&
            !std::getenv("ZIMA_CPP_SERIAL_COMPONENT_MATES");
        check(component_placement_parallel_batches-batches==static_cast<std::size_t>(parallel),
            "Wrong execution mode for independent Skeleton branches");
        for(int i=0;i<2*count;++i) {
            const auto& item=doc.components[i+1];
            check(item.placement_valid && std::abs(item.placement.z-dz-(i%count)*6.)<1e-7 &&
                item.placement.x==(i<count?0.:40.) && item.placement.y==0. &&
                item.placement.rotation_x==0. && item.placement.rotation_y==0. && item.placement.rotation_z==0.,
                "Invalid direct Skeleton solution");
        }
        if(compare) {
            ComponentPlacementContext(full).solve(full);
            check(full.occurrence_snapshot()==doc.occurrence_snapshot(),"Skeleton differs from the full solve");
        }
        std::cout<<"direct count="<<count<<" "<<label<<" visits="<<visits<<" ms="
            <<std::chrono::duration<double,std::milli>(end-start).count()<<std::endl;
    };
    measure("initial",0,2*count+1,false);
    measure("unchanged",0,0,false);
    for(int step=1;step<=5;++step) {
        auto edit=session.document();
        edit.components.front().placement.z=step*2.;
        session.commit(std::move(edit));
        measure("move",step*2.,2*count+1,step==5);
    }
    check(session.undo(),"Cannot undo Skeleton movement");
    measure("undo",8.,2*count+1,false);
    if(count>32)return;

    // Join two moving branches through independent X and Z constraints.
    // The second target stays upstream even after reversing storage order.
    auto joined=session.document();
    auto& last=joined.components.back();
    auto& left=joined.components[1];
    auto& right=joined.components[count+1];
    const auto yz=[&](const PartOccurrence& item) {
        auto r=xy(item);
        r.semantic_key="origin:plane:yz";
        return r;
    };
    right.placement_references.push_back({MateKind::PlaneCoincident,yz(right),yz(root),47.});
    last.placement_references={{MateKind::PlaneCoincident,xy(last),xy(left),2.},
                               {MateKind::PlaneCoincident,yz(last),yz(right)}};
    joined.components.front().placement.z=13.;
    std::reverse(joined.components.begin(),joined.components.end());
    auto full=joined;
    ComponentPlacementContext(full).solve(full);
    joined.calculate_placement_references();
    const auto& bridge=joined.components.front();
    check(bridge.placement_valid&&std::abs(bridge.placement.z-15.)<1e-7&&std::abs(bridge.placement.x-47.)<1e-7&&
        joined.occurrence_snapshot()==full.occurrence_snapshot(),"Joining independent branches changed the solution");
}

}
int main(int argc,char** argv) {
    try {
        const int n=argc>1?std::stoi(argv[1]):10;
        check(n>=4 && n<=2000,"Invalid stack length");
        if(argc<=2) {
            run_stack(n,false);
            run_stack(n,true);
        }
        run_layout(argc>1?n:32);
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<std::endl;return 1;}
}
