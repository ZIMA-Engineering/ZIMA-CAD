#include "profile_request_fixture.hpp"
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/assembly/assembly_session.hpp>
#include <zima/assembly/assembly_measurement.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <chrono>
#include <numbers>
using namespace zima;
using namespace assembly;
namespace {
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
void near(double a,double b){if(std::abs(a-b)>1e-7*std::max(1.,std::abs(b)))throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
template<class F> void reject(F operation) {
    try{operation();}catch(const std::exception&){return;}
    throw std::runtime_error("Invalid weld accepted");
}
WeldFace face(const PartOccurrence& part,unsigned coordinate,double location) {
    for(const auto& ref:part.calculated_source->mesh.triangle_references) {
        if(!ref.surface||ref.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        const auto n=ref.surface->axis,p=ref.surface->origin;
        if(std::abs(coordinate?n.z:n.y)>.999999&&std::abs((coordinate?p.z:p.y)-location)<1e-7)
            return {part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
    }
    throw std::runtime_error("Missing fixture face");
}
WeldFace round_face(const PartOccurrence& part) {
    for(const auto& ref:part.calculated_source->mesh.triangle_references)
        if(ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)
            return {part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
    throw std::runtime_error("Missing fixture radius");
}

void hydrate(AssemblyDocument& restored,const AssemblyDocument& doc) {
    restored.hydrate_sources({},[&](auto& part){
        const auto* src=doc.find_occurrence(part.occurrence_id);
        if(!src)return false;
        part.calculated_source=src->calculated_source;part.density_kg_mm3=src->density_kg_mm3;
        return true;
    });
}

AssemblyDocument reopen(const AssemblyDocument& input) {
    const auto file=std::filesystem::temp_directory_path()/("zima-weld-"+kernel::make_stable_id()+".asmz");
    input.save(file);
    auto restored=AssemblyDocument::load(file,{},false);
    std::filesystem::remove(file);
    hydrate(restored,input);
    return restored;
}

void flare_joints(kernel::OcctKernel& kernel) {
    // Cylinders parallel to Z. The flat face ends at y=50.
    const auto plane=kernel.evaluate_history({{"plane",test::ProfilePrism{300,50,50},kernel::BooleanOperation::Add}}).back();
    const auto round=kernel.evaluate_history({{"round",test::CircularExtrusion{10,50},kernel::BooleanOperation::Add}}).back();
    for(bool pair:{false,true})for(double gap:{0.,1.5}) {
        auto doc=AssemblyDocument::create_default();
        auto a=AssemblyDocument::create_part_occurrence("first","first",{},pair?round:plane);
        auto b=AssemblyDocument::create_part_occurrence("last","last",{},round);
        if(pair)a.placement={100,40,0};
        b.placement={100,60+gap,5};
        a.grounded=b.grounded=true;
        doc.components={a,b};doc.synchronize_history();
        Weld w;w.id=kernel::make_stable_id();
        auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;
        d.faces={pair?round_face(a):face(a,0,50),round_face(b)};
        d.kind=pair?WeldDefinition::Kind::FlareV:WeldDefinition::Kind::FlareBevel;
        d.size=3;
        const double segment=10*3-.5*(3*std::sqrt(91.)+100*std::asin(.3));
        const double expected=45*(gap*3+(pair?2:1)*segment);
        for(bool flip:{false,true}) {
            d.opposite=flip;
            workspace::calculate_weld(doc,w);
            near(w.route->span,45);near(w.route->gap,gap);
            near(w.solid->get().volume,expected);near(w.mass_kg(),expected*7.85e-6);
            check(workspace::weld_preview(w).size()>45&&workspace::weld_contacts(w).empty(),"Curved bond reported as planar");
            d.crown=.05;workspace::calculate_weld(doc,w);
            check(w.solid->get().volume>expected,"Missing convex cap");
            d.crown=-.05;workspace::calculate_weld(doc,w);
            check(w.solid->get().volume<expected,"Missing concave cap");
            d.crown=0;
        }
        d.count=2;d.full=false;d.offset=2;d.length=12;d.pitch=21;d.reverse=true;
        workspace::calculate_weld(doc,w);
        near(w.solid->get().volume,expected*24/45.);
        AssemblySession history(doc);
        auto authored=doc;authored.welds={w};authored.synchronize_history();
        history.commit(authored);
        check(history.undo()&&history.document().welds.empty()&&history.redo(),"Flare history lost");
        auto encoded=history.document().serialized();
        auto loaded=reopen(history.document());
        check(loaded.welds.front().definition==d&&loaded.welds.front().calculated(),"Saved flare definition changed");
        workspace::regenerate_welds(loaded);
        const auto& restored=loaded.welds.front();
        check(restored.definition==d&&restored.calculated(),"Flare references or side changed");
        near(restored.solid->get().volume,expected*24/45.);
        near(restored.route->radii[0],pair?10.:0.);near(restored.route->radii[1],10);
        auto failed=loaded;
        auto& pending=failed.welds.front();
        pending.definition.kind=WeldDefinition::Kind::Fillet;
        workspace::regenerate_welds(failed);
        auto repair=reopen(failed);
        check(!repair.welds.front().calculated()&&repair.welds.front().route&&
              repair.welds.front().route->radii==restored.route->radii,"Repair frame lost after changing weld type");
        encoded["format_version"]=76;
        reject([&]{static_cast<void>(AssemblyDocument::from_serialized(encoded));});
        auto skewed=doc;skewed.components.back().placement.rotation_x=15;
        reject([&]{workspace::calculate_weld(skewed,w);});
        d.size=11;reject([&]{workspace::calculate_weld(doc,w);});
        if(!pair) {
            // The plane stops 2 mm short of the tangent. Its end projects
            // to the actual cylinder, not to the tangent's imaginary extension.
            d.full=true;d.opposite=false;d.size=3;
            doc.components.back().placement.x=302;
            workspace::calculate_weld(doc,w);
            near(w.route->gap,gap+10-std::sqrt(96.));
            doc.components.back().placement.x=311;
            reject([&]{workspace::calculate_weld(doc,w);});
        }
    }
}
void perimeter_joints(kernel::OcctKernel& kernel) {
    const auto plate=kernel.evaluate_history({{"base",test::ProfilePrism{100,80,10},kernel::BooleanOperation::Add}}).back();
    const auto block=kernel.evaluate_history({{"post",test::ProfilePrism{30,20,24},kernel::BooleanOperation::Add}}).back();
    const auto tube=kernel.evaluate_history({{"tube",test::CircularExtrusion{10,24},kernel::BooleanOperation::Add}}).back();
    for(bool circular:{false,true}) {
        auto doc=AssemblyDocument::create_default();
        auto a=AssemblyDocument::create_part_occurrence("plate","plate",{},plate);
        auto b=AssemblyDocument::create_part_occurrence("upright","upright",{},circular?tube:block);
        b.placement={30,30,10};
        a.grounded=b.grounded=true;
        doc.components={a,b};doc.synchronize_history();
        Weld w;w.id=kernel::make_stable_id();
        auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;d.size=2;
        d.faces={face(a,1,10),circular?round_face(b):face(b,0,0)};
        d=workspace::weld_perimeter(doc,d);
        check(d.continuation.size()==(circular?0:3),"Unexpected perimeter");
        const auto guide=workspace::weld_guide(doc,d);
        const double pi=std::acos(-1.),leg=std::sqrt(8.),length=circular?20*pi:100.;
        near(workspace::weld_path_length(guide),length);
        check(guide.closed,"Unrecognized closed perimeter");
        workspace::calculate_weld(doc,w);
        near(w.solid->get().volume,4*(length+2*pi*leg/3));
        if(!circular) {
            d.pointed={0,1,2,3};
            workspace::calculate_weld(doc,w);
            near(w.solid->get().volume,400+4*leg*leg*leg/3);
            d.pointed.clear();
        }
        d.full=false;d.offset=circular?1.:25.;d.length=10;d.count=2;d.pitch=circular?25:20;
        workspace::calculate_weld(doc,w);
        near(w.solid->get().volume,circular?80*(1.+leg/30.):80+4*pi*leg/3);
        check(!workspace::weld_preview(w).empty(),"Missing intermittent preview");
        d.reverse=true;d.offset=1;d.count=1;
        workspace::calculate_weld(doc,w);
        near(w.solid->get().volume,circular?40*(1.+leg/30.):40.);
        d.reverse=false;d.centred=true;
        workspace::calculate_weld(doc,w);
        near(d.offset,(length-10)/2);
        AssemblySession history(doc);doc.welds={w};doc.synchronize_history();history.commit(doc);
        check(history.undo()&&history.document().welds.empty()&&history.redo(),"Chain history lost");
        auto loaded=reopen(history.document());workspace::regenerate_welds(loaded);
        const auto& restored=loaded.welds.at(0);
        check(restored.definition==d&&restored.calculated()&&restored.route->closed,"Saved perimeter lost");
        near(restored.solid->get().volume,w.solid->get().volume);
        d.count=4;d.pitch=length;reject([&]{workspace::calculate_weld(doc,w);});
    }
    for(double gap:{0.,1.})for(bool blend:{false,true}) {
        auto doc=AssemblyDocument::create_default();
        auto a=AssemblyDocument::create_part_occurrence("plate","plate",{},plate);
        auto b=AssemblyDocument::create_part_occurrence("upright","upright",{},block);
        b.placement={35,30,10+gap};a.grounded=b.grounded=true;
        doc.components={a,b};doc.synchronize_history();
        Weld w;w.id=kernel::make_stable_id();
        auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;
        d.faces={face(a,1,10),face(b,1,0)};d.kind=WeldDefinition::Kind::Butt;d.to_rim=true;d.blend=blend;
        if(blend&&!gap){reject([&]{workspace::calculate_weld(doc,w);});continue;}
        workspace::calculate_weld(doc,w);
        check(w.calculated()&&w.interface_only==(gap==0)&&!workspace::weld_preview(w).empty(),"Missing end junction");
        if(gap)near(w.solid->get().volume,blend?8000.-(70.*80.+60.*100.)/2+70.*60./3.:600.);
        else near(w.mass_kg(),0);
        const auto patches=workspace::weld_contact_patches(doc,w);
        check(patches.size()==(gap?2:1),"Incorrect number of bonded interfaces");
        near(patches.front().area,blend?8000:600);
        doc.welds={w};doc.synchronize_history();auto loaded=reopen(doc);
        check(loaded.welds.front().calculated(),"Saved end junction lost");
        workspace::regenerate_welds(loaded);
        check(loaded.welds.front().calculated()&&loaded.welds.front().definition==d,"Regenerated end junction lost");
    }
}

void bevel_joints(kernel::OcctKernel& kernel) {
    // Extrude the actual cut ends, leaving a 1 mm land below the slopes.
    for(const bool half:{false,true})for(double gap:{0.,1.}) {
        auto doc=AssemblyDocument::create_default();
        const auto operand=[&](bool right) {
            auto req=test::rectangular_request(10,5,20);
            if(!half||right) {
                auto& v=std::get<kernel::ExtrusionRequest::PolygonProfile>(req.outer_profile).vertices;
                if(right)v={{0,0,0},{10,0,0},{10,5,0},{4,5,0},{0,1,0}};
                else v={{0,0,0},{10,0,0},{10,1,0},{6,5,0},{0,5,0}};
                req.outer_edge_source_ids.push_back("fifth");
                req.outer_vertex_source_ids.push_back("fifth");
            }
            const std::string id=right?"right":"left";
            auto body=kernel.evaluate_history({{id,req,kernel::BooleanOperation::Add}}).back();
            auto part=AssemblyDocument::create_part_occurrence(id,id,{},body);
            part.placement={right?gap:-10.,0,0};
            part.grounded=true;
            doc.components.push_back(part);
            for(const auto& ref:part.calculated_source->mesh.triangle_references) {
                if(!ref.surface||ref.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
                const auto n=ref.surface->axis;
                if(half&&!right?std::abs(n.x)>.99&&std::abs(ref.surface->origin.x-10)<1e-7:
                    std::abs(n.x*n.y)>.49)
                    return WeldFace{part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
            }
            throw std::runtime_error("Missing bevel face");
        };
        Weld w;w.id=kernel::make_stable_id();
        auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;
        d.faces={operand(false),operand(true)};
        d.kind=half?WeldDefinition::Kind::SingleBevel:WeldDefinition::Kind::SingleV;
        d.size=2;
        doc.synchronize_history();
        workspace::calculate_weld(doc,w);
        near(w.solid->get().volume,20*(2*gap+(half?2:4)));
        near(w.route->start.y,1);near(w.route->span,20);near(w.route->gap,gap);
        near(w.route->slopes[0],half?0.:1.);near(w.route->slopes[1],1.);
        check(workspace::weld_contacts(w).size()==1,"Missing bevel strip");
        d.size=5;reject([&]{workspace::calculate_weld(doc,w);});
        d.to_rim=true;
        const double volume=20*(4*gap+(half?8:16));
        for(double cap:{.25,-.25,0.}) {
            d.crown=cap;
            workspace::calculate_weld(doc,w);
            near(d.size,4);
            if(cap==0)near(w.solid->get().volume,volume);
            else check((w.solid->get().volume-volume)*cap>0,"Reversed groove contour");
            const auto contacts=workspace::weld_contact_patches(doc,w);
            check(contacts.size()==2&&!workspace::weld_preview(w).empty(),"Missing bevel contact");
            for(const auto& c:contacts)near(c.area,80*(half&&c.side==0?1.:std::sqrt(2.)));
        }
        AssemblySession history(doc);
        doc.welds={w};doc.synchronize_history();history.commit(doc);
        check(history.undo()&&history.document().welds.empty()&&history.redo(),"Bevel history lost");
        auto loaded=reopen(history.document());
        near(loaded.welds.front().route->slopes[1],1.);
        workspace::regenerate_welds(loaded);
        const auto& restored=loaded.welds.front();
        check(restored.definition==d&&restored.calculated(),"Bevel regeneration failed");
        near(restored.solid->get().volume,volume);
    }
}
void double_bevel(kernel::OcctKernel& kernel) {
    auto doc=AssemblyDocument::create_default();
    for(bool right:{false,true}) {
        auto req=test::rectangular_request(10,10,20);
        if(right) {
            auto& v=std::get<kernel::ExtrusionRequest::PolygonProfile>(req.outer_profile).vertices;
            v={{4,0,0},{10,0,0},{10,10,0},{4,10,0},{0,6,0},{0,4,0}};
            for(auto name:{"fifth","sixth"}) {
                req.outer_edge_source_ids.push_back(name);
                req.outer_vertex_source_ids.push_back(name);
            }
        }
        const std::string id=right?"bevel":"land";
        auto body=kernel.evaluate_history({{id,req,kernel::BooleanOperation::Add}}).back();
        auto part=AssemblyDocument::create_part_occurrence(id,id,{},body);
        part.placement={right?2.:-10.,0,0};part.grounded=true;
        doc.components.push_back(part);
    }
    doc.synchronize_history();
    std::array<WeldFace,3> refs{};
    for(const auto& part:doc.components)for(const auto& f:part.calculated_source->mesh.triangle_references) {
        if(!f.surface||f.surface->kind!=kernel::SurfaceGeometry::Kind::Plane)continue;
        const auto n=f.surface->axis;
        const int index=part.name=="land"?(std::abs(n.x)>.99&&std::abs(f.surface->origin.x-10)<1e-7?0:-1):
            std::abs(n.x*n.y)>.49?(n.x*n.y>0?1:2):-1;
        if(index!=-1)refs[index]={part.occurrence_id,part.source_document_id,f.owner_id,f.semantic_key};
    }
    for(int i:{1,2}) {
        Weld w;w.id=kernel::make_stable_id();auto& d=w.definition;
        d.material="S235JR";d.density_kg_m3=7850;d.kind=WeldDefinition::Kind::SingleBevel;
        d.faces={refs[0],refs[i]};d.to_rim=true;
        workspace::calculate_weld(doc,w);near(w.solid->get().volume,320);
        check(!workspace::weld_both_sides(*w.route),"One side counted twice");
        d.continuation.push_back({refs[0],refs[3-i]});
        workspace::calculate_weld(doc,w);near(w.solid->get().volume,640);
        check(workspace::weld_both_sides(*w.route)&&workspace::weld_contact_patches(doc,w).size()==4,
              "Missing double bevel contacts");
        AssemblySession history(doc);auto both=doc;both.welds={w};both.synchronize_history();history.commit(both);
        check(history.undo()&&history.document().welds.empty()&&history.redo(),"Double bevel history");
        auto loaded=reopen(history.document());auto& saved=loaded.welds.front();
        check(saved.definition==d&&workspace::weld_both_sides(*saved.route)&&!workspace::weld_preview(saved).empty(),"Lost bevel preview");
        workspace::regenerate_welds(loaded);near(loaded.welds.front().solid->get().volume,640);
        d.continuation[0]=d.faces;reject([&]{workspace::calculate_weld(doc,w);});
    }
}
void pattern_weld(AssemblyDocument doc,kernel::OcctKernel& k) {
    auto rib=face(doc.components[1],0,10);
    auto group=AssemblyDocument::create_part_occurrence("Pattern",rib.document,{},{});
    group.derived_copy=document::DerivedCopyParameters{{rib.occurrence},{{},group.occurrence_id+":origin","origin:axis:z"}};
    auto& p=group.derived_copy->pattern.emplace();
    p.linear[0].local_axis=1;p.linear[0].count=3;p.linear[0].spacing=16;
    doc.components.push_back(group);doc.synchronize_history();doc.calculate_derived_copies(k);
    const auto copy=doc.components.back().nested_snapshot.front().occurrence_id;
    rib.occurrence=group.occurrence_id;rib.pattern_path=InstancePath{{copy}}.encoded();
    Weld w;w.id=kernel::make_stable_id();auto& d=w.definition;
    d.material="S235JR";d.density_kg_m3=7850;d.size=2;
    d.faces={face(doc.components[0],1,10),rib};
    workspace::calculate_weld(doc,w);
    near(w.route->start.y,26);near(w.solid->get().volume,1200);
    check(workspace::weld_contact_patches(doc,w).size()==2,"Pattern contacts");
    doc.welds.push_back(w);doc.synchronize_history();doc=reopen(doc);
    check(doc.welds[0].definition==d,"Pattern path lost on reopen");
    AssemblySession history(doc);
    const auto update=[&] {
        doc.calculate_derived_copies(k);workspace::regenerate_welds(doc);history.commit(doc);
    };
    doc.components.back().derived_copy->pattern->linear[0].spacing=18;
    update();near(doc.welds.at(0).route->start.y,28);
    doc.components.back().derived_copy->pattern->excluded_copies.insert(copy);update();
    check(!doc.welds[0].calculated()&&doc.welds[0].definition==d,"Switched to sibling");
    near(doc.welds[0].route->start.y,28);
    check(history.undo()&&history.document().welds[0].calculated()&&history.redo()&&
          !history.document().welds[0].calculated(),"Excluded copy lost on Undo/Redo");
    doc=reopen(doc);
    doc.components.back().derived_copy->pattern->excluded_copies.clear();update();
    check(doc.welds.at(0).calculated()&&doc.welds[0].definition==d,"Restored copy not found");
    near(doc.welds[0].route->start.y,28);
}
WeldFace x_face(const PartOccurrence& part,double x) {
    for(const auto& ref:part.calculated_source->mesh.triangle_references)
        if(ref.surface&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
           std::abs(ref.surface->axis.x)>.999999&&std::abs(ref.surface->origin.x-x)<1e-7)
            return {part.occurrence_id,part.source_document_id,ref.owner_id,ref.semantic_key};
    throw std::runtime_error("Missing transverse plane");
}
void rib_joint(kernel::OcctKernel& k) {
    const auto box=k.evaluate_history({{"box",test::ProfilePrism{10,30,50},kernel::BooleanOperation::Add}}).back();
    for(const auto radius:{62.,85.,130.}) {
        const auto tube=k.evaluate_history({{"arc",test::CircularExtrusion{radius,50},kernel::BooleanOperation::Add}}).back();
        auto doc=AssemblyDocument::create_default();
        auto a=AssemblyDocument::create_part_occurrence("rib","rib",{},box);
        auto b=AssemblyDocument::create_part_occurrence("arc","arc",{},tube);
        a.placement={-5,radius,0};a.grounded=b.grounded=true;
        doc.components={a,b};doc.synchronize_history();
        double first_volume=0;
        for(bool swap:{false,true}) {
            Weld w;w.id=kernel::make_stable_id();auto& d=w.definition;
            d.material="S235JR";d.density_kg_m3=7850;d.size=3;
            d.faces={x_face(a,0),round_face(b)};d.continuation.push_back({x_face(a,10),round_face(b)});
            if(swap) {std::swap(d.faces[0],d.faces[1]);std::swap(d.continuation[0][0],d.continuation[0][1]);}
            workspace::calculate_weld(doc,w);
            check(workspace::weld_both_sides(*w.route),"Rib sides not paired");
            const double gap=25/(radius+std::sqrt(radius*radius-25));
            near(w.route->gap,gap);near(w.route->following.front().gap,gap);
            if(!swap)first_volume=w.solid->get().volume;
            else near(w.solid->get().volume,first_volume);
            check(workspace::weld_contact_patches(doc,w).size()==4&&workspace::weld_contacts(w).empty(),"Incorrect cylinder bonds");
            AssemblySession history(doc);auto joined=doc;joined.welds={w};joined.synchronize_history();
            history.commit(joined);check(history.undo()&&history.document().welds.empty()&&history.redo(),"Cylinder history");
            auto copy=reopen(history.document());workspace::regenerate_welds(copy);
            check(copy.welds.front().calculated()&&copy.welds.front().definition==d,"Cylinder joint lost");
            near(copy.welds.front().solid->get().volume,first_volume);
            d.size=gap*.99;reject([&]{workspace::calculate_weld(doc,w);});
        }
    }
}
void limit_weld(AssemblyDocument doc,kernel::OcctKernel& k) {
    auto plate=k.evaluate_history({{"stop",test::ProfilePrism{200,10,5},kernel::BooleanOperation::Add}}).back();
    auto stop=AssemblyDocument::create_part_occurrence("stop","stop",{},plate);
    stop.placement={50,0,90};stop.grounded=true;
    doc.components.push_back(stop);doc.synchronize_history();
    Weld w;w.id=kernel::make_stable_id();auto& d=w.definition;
    d.material="S235JR";d.density_kg_m3=7850;d.size=2;
    d.faces={face(doc.components[0],1,10),face(doc.components[1],0,10)};
    const bool positive=workspace::weld_guide(doc,d).tangent.x>0;
    d.end_faces[positive?0:1]=x_face(stop,0);d.end_faces[positive?1:0]=x_face(stop,200);
    workspace::calculate_weld(doc,w);
    near(w.solid->get().volume,800);near(workspace::weld_path_length(*w.route),200);
    check(workspace::weld_contacts(w).empty()&&!workspace::weld_preview(w).empty(),"Bad limited weld preview");
    auto patches=workspace::weld_contact_patches(doc,w);check(patches.size()==2,"Extra stop bond");
    for(const auto& patch:patches)near(patch.area,200*std::sqrt(8.));
    AssemblySession history(doc);doc.welds={w};doc.synchronize_history();history.commit(doc);
    check(history.undo()&&history.document().welds.empty()&&history.redo(),"Weld limit history");
    auto copy=reopen(history.document());
    check(copy.welds[0].definition==d&&copy.welds[0].route->end_planes[0],"Weld limit lost");
    copy.components.back().placement.rotation_z=15;
    workspace::regenerate_welds(copy);
    check(copy.welds[0].calculated(),"Oblique limits failed");
    const auto length=200/std::cos(std::numbers::pi/12);
    near(copy.welds[0].solid->get().volume,4*length);
    near(workspace::weld_path_length(*copy.welds[0].route),length);
    for(const auto& patch:workspace::weld_contact_patches(copy,copy.welds[0]))near(patch.area,length*std::sqrt(8.));
    copy.components.back().suppressed=true;workspace::regenerate_welds(copy);
    check(!copy.welds[0].calculated()&&copy.welds[0].route,"Lost stop did not preserve the repair frame");
    copy=reopen(copy);near(workspace::weld_path_length(*copy.welds[0].route),length);
    copy.components.back().suppressed=false;workspace::regenerate_welds(copy);
    check(copy.welds[0].calculated(),"Restored stop was ignored");
    auto two=doc;two.components[1].placement.y=10;two.components.back().placement.rotation_z=15;
    auto& paired=two.welds.front();
    paired.definition.continuation.push_back({d.faces[0],face(two.components[1],0,0)});
    workspace::calculate_weld(two,paired);
    check(workspace::weld_both_sides(*paired.route),"Opposite sides with common end planes");
    near(workspace::weld_path_length(*paired.route),2*length);
    near(paired.solid->get().volume,8*length);
    auto both=reopen(two);workspace::regenerate_welds(both);
    check(workspace::weld_contact_patches(both,both.welds.front()).size()==4,"Oblique two-sided weld contacts");
    std::swap(d.end_faces[0],d.end_faces[1]);reject([&]{workspace::calculate_weld(doc,w);});
    std::swap(d.end_faces[0],d.end_faces[1]);
    // The projected and inclined ends share a root station. They do
    // different work at the toe of the fillet.
    auto tilted=doc;tilted.welds.clear();tilted.synchronize_history();
    tilted.components.back().placement.rotation_z=15;
    d.end_faces[positive?0:1]->mode=WeldLimit::Mode::PlaneStation;
    workspace::calculate_weld(tilted,w);
    const auto toe=std::sqrt(8.);
    near(w.solid->get().volume,4*(length-toe/3*std::tan(std::numbers::pi/12)));
    check(workspace::weld_contact_patches(tilted,w).size()==2,"Single inclined end bonds");
    d.end_faces[positive?1:0].reset();
    workspace::calculate_weld(tilted,w);
    near(workspace::weld_path_length(*w.route),250+10*std::tan(std::numbers::pi/12));
    auto endpoint=[&](const auto& ref,WeldLimit::Mode mode) {
        return WeldLimit{{stop.occurrence_id,stop.source_document_id,ref.owner_id,ref.semantic_key},mode};
    };
    bool picked_vertex=false,picked_edge=false,rejected_parallel=false;
    for(const auto& v:stop.calculated_source->mesh.points)if(v.reference.valid()&&std::abs(v.position.x)<1e-8) {
        d.end_faces[positive?0:1]=endpoint(v.reference,WeldLimit::Mode::Vertex);
        picked_vertex=true;break;
    }
    for(const auto& e:stop.calculated_source->mesh.edges)if(e.reference.valid()&&e.points.size()>=2) {
        const auto x=e.points.front().x;
        if(std::abs(x-e.points.back().x)>199) {
            d.end_faces[positive?1:0]=endpoint(e.reference,WeldLimit::Mode::Edge);
            auto plain=doc;plain.welds.clear();plain.synchronize_history();
            reject([&]{workspace::calculate_weld(plain,w);});rejected_parallel=true;
        }
    }
    for(const auto& e:stop.calculated_source->mesh.edges)if(e.reference.valid()&&e.points.size()>=2&&
        std::abs(e.points.front().x-200)<1e-8&&std::abs(e.points.back().x-200)<1e-8) {
        d.end_faces[positive?1:0]=endpoint(e.reference,WeldLimit::Mode::Edge);picked_edge=true;break;
    }
    check(picked_edge&&picked_vertex&&rejected_parallel,"Missing edge or vertex reference fixture");
    doc.welds.clear();doc.synchronize_history();workspace::calculate_weld(doc,w);
    near(w.solid->get().volume,800);
    doc.welds={w};doc.synchronize_history();auto mixed=reopen(doc);
    check(mixed.welds[0].definition==d,"Edge/vertex limit identity lost");
    mixed.components.back().placement.x+=10;
    workspace::regenerate_welds(mixed);
    check(mixed.welds[0].calculated(),"Moved edge/vertex weld did not regenerate");
    const auto& route=*mixed.welds[0].route;
    near(route.end_planes[positive?0:1]->origin.x,60);
    near(route.end_planes[positive?1:0]->origin.x,260);
    near(workspace::weld_path_length(route),200);
    auto malformed=mixed.serialized();
    malformed["welds"][0]["start_face"]["mode"]=123;
    reject([&]{static_cast<void>(AssemblyDocument::from_serialized(malformed));});
}
void run() {
    kernel::OcctKernel k;
    double_bevel(k);
    bevel_joints(k);
    perimeter_joints(k);
    flare_joints(k);
    auto doc=AssemblyDocument::create_default();
    const auto add=[&](std::string id,double width,double height,ComponentPlacement placement) {
        auto body=k.evaluate_history({{id,test::ProfilePrism{300,width,height},kernel::BooleanOperation::Add}}).back();
        auto part=AssemblyDocument::create_part_occurrence(id,id,{},body);
        part.placement=placement;part.grounded=true;part.density_kg_mm3=7.85e-6;
        doc.components.push_back(std::move(part));
    };
    add("plate",50,10,{0,0,-10});add("rib",10,20,{});
    doc.synchronize_history();
    pattern_weld(doc,k);
    rib_joint(k);
    limit_weld(doc,k);
    const double base=(300*50*10+300*10*20)*7.85e-6;
    near(measure_assembly(doc).mass_kg.value(),base);
    {
        auto joint=doc;
        auto sketch=sketcher::Sketch::create_default();sketch.plane=sketcher::SketchPlane::XY;sketch.refresh_default_frame();
        static_cast<void>(sketch.add_segment(25,5,85,5));
        joint.insert_sketch(sketch);
        Weld seam;seam.id=kernel::make_stable_id();
        auto& spec=seam.definition;spec.kind=WeldDefinition::Kind::Seam;
        spec.seam_sketch=sketch.id;spec.size=4;
        spec.faces={face(joint.components[0],1,10),face(joint.components[1],1,0)};
        workspace::calculate_weld(joint,seam);
        check(seam.calculated()&&seam.interface_only&&!seam.solid&&!seam.spots&&seam.route->outline.size()==4,
              "Seam contact missing");
        near(seam.mass_kg(),0);near(seam.route->span,60);
        const double expected=240+4*std::numbers::pi;
        near(workspace::weld_contact_patches(joint,seam).at(0).area,expected);
        auto invalid=seam;invalid.definition.size=11;reject([&]{workspace::calculate_weld(joint,invalid);});
        invalid=seam;invalid.definition.seam_sketch="missing";reject([&]{workspace::calculate_weld(joint,invalid);});
        joint.welds.push_back(seam);joint.synchronize_history();
        auto encoded=joint.serialized();
        auto reopened=AssemblyDocument::from_serialized(encoded);
        hydrate(reopened,joint);
        check(reopened.welds.at(0).definition==spec,"Seam settings changed");
        near(workspace::weld_contact_patches(reopened,reopened.welds.at(0)).at(0).area,expected);
        workspace::regenerate_welds(reopened);
        check(reopened.welds[0].calculated(),"Seam regeneration");
        near(measure_assembly(reopened).mass_kg.value(),base);
        AssemblySession lap(reopened);
        auto changed=reopened;
        auto& path=changed.sketches.at(0);
        static_cast<void>(path.add_arc(85,8,85,5,88,8));
        lap.commit(changed);
        check(!lap.document().welds[0].calculated()&&lap.document().welds[0].route&&lap.undo()&&
              lap.document().welds[0].calculated()&&lap.redo(),"Stale seam after Sketch edit or Undo/Redo");
        workspace::regenerate_welds(changed);
        check(changed.welds[0].calculated(),"Seam with a tangent arc");
        near(changed.welds[0].route->span,60+1.5*std::numbers::pi);
        near(workspace::weld_contact_patches(changed,changed.welds[0]).at(0).area,expected+6*std::numbers::pi);
        static_cast<void>(changed.sketches[0].add_segment(85,5,85,3));
        workspace::regenerate_welds(changed);
        check(!changed.welds[0].calculated(),"Branched seam accepted");
        auto detached=reopened;
        detached.sketches.clear();
        workspace::regenerate_welds(detached);
        check(!detached.welds.front().calculated()&&detached.welds.front().route&&
              !detached.welds.front().seam_patch,"Detached weld kept a live patch or lost its frame");
        auto ring=doc;
        auto closed=sketcher::Sketch::create_default();
        closed.plane=sketcher::SketchPlane::XY;closed.refresh_default_frame();
        static_cast<void>(closed.add_rectangle(25,2,85,8));
        ring.insert_sketch(closed);
        auto loop=seam;loop.definition.seam_sketch=closed.id;loop.definition.size=2;
        workspace::calculate_weld(ring,loop);
        near(loop.route->span,132.);
        near(workspace::weld_contact_patches(ring,loop).at(0).area,260+std::numbers::pi);
        ring.welds.push_back(loop);ring.synchronize_history();
        auto duplicate=loop;duplicate.id=kernel::make_stable_id();
        std::swap(duplicate.definition.faces[0],duplicate.definition.faces[1]);
        reject([&]{workspace::calculate_weld(ring,duplicate);});
    }
    {
        auto joint=doc;
        Weld spots;spots.id=kernel::make_stable_id();
        auto& spec=spots.definition;spec.kind=WeldDefinition::Kind::Spot;
        spec.faces={face(joint.components[0],1,10),face(joint.components[1],1,0)};
        spec.size=5;spec.pitch=30;spec.count=4;spec.full=false;
        spec.spot_x=10;spec.spot_y=-1;
        workspace::calculate_weld(joint,spots);
        check(spots.calculated()&&spots.spots->size()==4&&!spots.solid,"Spot contact missing");
        near(spots.mass_kg(),0);
        const auto verify_spots=[&](const Weld& group){
            for(unsigned i=0;i<4;++i) {
                const auto& spot=group.spots->at(i);
                near(spot.radius,2.5);near(spot.centre.x,115+30*i);near(spot.centre.y,4);near(spot.centre.z,0);
            }
        };
        verify_spots(spots);
        joint.welds.push_back(spots);joint.synchronize_history();
        {
            auto trimmed=joint;
            auto sketch=sketcher::Sketch::create_default();
            static_cast<void>(sketch.add_rectangle(0,0,115,10));
            auto feature=document::PartDocument::create_extrusion_container(sketch.id);
            feature.combine_mode=document::CombineMode::Subtract;
            sketch.owner_container_id=feature.id;
            trimmed.sketches.push_back(sketch);
            trimmed.cuts.push_back({feature,{spots.id}});
            trimmed.synchronize_history();
            test::ProfilePrism tool{115,10,20};tool.translation={0,0,-10};
            const auto update=[&]{
                trimmed.cuts.front().calculated_tool=kernel::BodySnapshot(
                    k.evaluate_history({{"tool",tool,kernel::BooleanOperation::Add}}).back());
                workspace::regenerate_welds(trimmed);
            };
            update();
            const auto& clipped=trimmed.welds.front();
            check(clipped.trimmed_spots&&clipped.trimmed_spots->size()==4,"Lost clipped spot patches");
            double area=0;for(const auto& p:*clipped.trimmed_spots)area+=p.area;
            near(area,3.5*std::numbers::pi*6.25);
            const auto copy=AssemblyDocument::from_serialized(trimmed.serialized());
            check(copy.welds.front().trimmed_spots&&copy.welds.front().trimmed_spots->size()==4,"Lost cut contact on reopen");
            tool.length=300;update();
            check(clipped.removed()&&spot_wires(clipped).empty(),"Removed spots still visible");
            trimmed.cuts.front().definition.suppressed=true;
            workspace::regenerate_welds(trimmed);
            verify_spots(clipped);
        }
        near(measure_assembly(joint).mass_kg.value(),base);
        near(physical_values(joint).at("model.mass"),base);
        check(workspace::weld_preview(spots).size()==4,"Missing spot wire preview");
        auto invalid=spots;invalid.definition.spot_y=4;
        reject([&]{workspace::calculate_weld(joint,invalid);});
        invalid=spots;invalid.definition.pitch=4;
        reject([&]{workspace::calculate_weld(joint,invalid);});
        invalid=spots;invalid.id=kernel::make_stable_id();
        reject([&]{workspace::calculate_weld(joint,invalid);});
        auto encoded=joint.serialized();
        check(AssemblyDocument::from_serialized(encoded).welds.at(0).spots->size()==4,"Spot round trip");
        encoded["format_version"]=67;
        reject([&]{static_cast<void>(AssemblyDocument::from_serialized(encoded));});
        AssemblySession lap(joint);
        auto detached=joint;detached.components[1].placement.z=1;
        lap.commit(detached);
        check(!lap.document().welds.at(0).calculated()&&lap.document().welds.at(0).route&&
            lap.undo()&&lap.document().welds[0].calculated(),"Detached spot remained active");
        workspace::regenerate_welds(detached);
        check(!detached.welds[0].calculated()&&detached.welds[0].route,"Gap was bridged");
        detached.components[1].placement.z=0;
        workspace::regenerate_welds(detached);verify_spots(detached.welds[0]);
        for(auto& c:joint.components) {
            c.placement.rotation_z=90;c.placement.x=1;c.placement.y=2;
        }
        workspace::regenerate_welds(joint);
        check(joint.welds[0].calculated(),"Rotated spot group invalid");
        near(joint.welds[0].spots->front().centre.x,-3);
        near(joint.welds[0].spots->front().centre.y,117);
    }
    Weld w;w.id=kernel::make_stable_id();
    auto& d=w.definition;d.material="S235JR";d.density_kg_m3=7850;
    d.faces={face(doc.components[0],1,10),face(doc.components[1],0,10)};
    d.full=false;d.offset=25;d.count=4;d.length=40;d.pitch=70;
    auto guide=workspace::weld_guide(doc,d);
    near(guide.first.y,1);near(guide.second.z,1);
    near(guide.start.y,10);near(guide.start.z,0);
    const auto start=std::chrono::steady_clock::now();
    workspace::calculate_weld(doc,w);
    std::cout<<"Four fillet segments in ms "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<'\n';
    near(w.route->span,300);near(w.solid->get().volume,2560);near(w.mass_kg(),.020096);
    check(!workspace::weld_preview(w).empty(),"Missing authored wire");
    {
        auto trimmed=doc;trimmed.welds={w};
        test::ProfilePrism tool{150,100,100};tool.translation={0,-25,-25};
        trimmed.cuts.emplace_back().target_occurrence_ids={w.id};
        trimmed.cuts.front().calculated_tool=kernel::BodySnapshot(
            k.evaluate_history({{"tool",tool,kernel::BooleanOperation::Add}}).back());
        workspace::regenerate_welds(trimmed);
        check(trimmed.welds.front().trimmed_solid&&trimmed.welds.front().solid,"Missing cut weld");
        near(trimmed.welds.front().solid->get().volume,1280);
    }
    for(bool reverse:{true,false}) {
        auto convex=w;convex.definition.reverse=reverse;convex.definition.crown=1.;
        workspace::calculate_weld(doc,convex);
        const double radius=8.5,theta=2*std::asin(4./radius);
        near(convex.solid->get().volume,160*(16+radius*radius*(theta-std::sin(theta))/2));
        auto legacy=doc;legacy.welds={convex};legacy.synchronize_history();
        auto packet=legacy.serialized();packet["format_version"]=76;
        check(AssemblyDocument::from_serialized(packet).serialized()==legacy.serialized(),"Legacy crown conversion");
        packet["welds"][0]["crown"]=-1.;
        reject([&]{static_cast<void>(AssemblyDocument::from_serialized(packet));});
        auto concave=convex;concave.definition.crown=-1.;
        workspace::calculate_weld(doc,concave);
        const double r=13.,angle=2*std::asin(5./r);
        near(concave.solid->get().volume,160*(25-r*r*(angle-std::sin(angle))/2));
        const auto contacts=workspace::weld_contacts(concave);
        near(std::abs(contacts.at(0)[0].across.y),std::sqrt(50.));
        AssemblySession history(legacy);
        legacy.welds={concave};history.commit(legacy);
        check(history.undo()&&history.document().welds.front().definition==convex.definition&&history.redo(),
              "Undo lost the convex profile");
        auto restored=reopen(history.document());
        check(restored.welds.front().definition==concave.definition,"Saved concave profile changed");
        workspace::regenerate_welds(restored);
        near(restored.welds.at(0).solid->get().volume,concave.solid->get().volume);
    }
    {
        auto row=w;
        auto& run=row.definition;
        run.centred=true;run.count=2;run.length=10;run.pitch=10;
        reject([&]{workspace::calculate_weld(doc,row);});
        run.pitch=9;reject([&]{workspace::calculate_weld(doc,row);});
        run.pitch=20;workspace::calculate_weld(doc,row);
        near(run.offset,135);near(row.solid->get().volume,320);
        auto copy=doc;copy.welds.push_back(row);copy.synchronize_history();
        AssemblySession history(copy);
        copy.components.at(1).placement.x+=10;
        workspace::regenerate_welds(copy);
        const auto inspect=[](const Weld& value,double offset) {
            check(value.calculated()&&value.definition.centred,"Lost centred weld");
            near(value.definition.offset,offset);
            const auto strips=workspace::weld_contacts(value);
            check(strips.size()==2,"Wrong number of segments");
            near(std::abs(strips[1][0].start.x-strips[0][0].start.x),20);
            near(std::abs(strips[0][0].along.x),10);
            near(std::abs(strips[0][0].start.x-value.route->start.x),offset);
        };
        inspect(copy.welds.front(),130);
        inspect(AssemblyDocument::from_serialized(copy.serialized()).welds.front(),130);
        history.commit(copy);check(history.undo(),"Centred weld Undo");inspect(history.document().welds.front(),135);
        check(history.redo(),"Centred weld Redo");inspect(history.document().welds.front(),130);
    }
    auto over=w;over.definition.offset=51;reject([&]{workspace::calculate_weld(doc,over);});
    over=w;over.definition.size=100;reject([&]{workspace::calculate_weld(doc,over);});
    over=w;over.definition.density_kg_m3=0;reject([&]{workspace::calculate_weld(doc,over);});
    const auto before=doc.build_scene().triangles.size();
    AssemblySession session(doc);
    doc.welds.push_back(w);doc.synchronize_history();
    session.commit(doc);check(session.undo()&&session.document().welds.empty(),"Undo lost input");
    check(session.redo()&&session.document().welds.size()==1,"Redo lost deposit");
    auto displaced=doc;displaced.components.at(1).placement.z=5.;
    session.commit(displaced);
    check(!session.document().welds.at(0).solid&&session.document().welds.at(0).route&&
        !measure_assembly(session.document()).mass_kg,"Moving a support retained detached metal");
    check(session.undo()&&session.document().welds.at(0).solid,"Undo did not restore attached metal");
    auto muted=doc;muted.components.at(1).suppressed=true;
    session.commit(muted);
    check(!session.document().welds.at(0).solid&&session.undo(),"Suppressed support retained its weld");
    auto clash=w;clash.id=kernel::make_stable_id();reject([&]{workspace::calculate_weld(doc,clash);});
    const auto verify=[&](const AssemblyDocument& current) {
        const auto measured=measure_assembly(current);
        check(measured.complete&&measured.count==2&&measured.inertia_kg_mm2&&measured.mass_center,"Missing mass properties");
        near(measured.mass_kg.value(),base+.020096);
        near(physical_values(current).at("model.mass"),base+.020096);
        near(measured.volume,212560.);
        near(measured.mass_center->x,150);
        near(measured.mass_center->y,(150000*25.+60000*5.+2560*(10.+4.*std::sqrt(2.)/3.))/212560.);
        near(measured.mass_center->z,(-150000*5.+60000*10.+2560*4.*std::sqrt(2.)/3.)/212560.);
        check(current.build_scene().triangles.size()>before,"Deposit missing from scene");
    };
    verify(doc);
    auto restored=AssemblyDocument::from_serialized(doc.serialized());
    hydrate(restored,doc);
    check(restored.welds.at(0).definition==d,"Weld input round trip");verify(restored);
    workspace::regenerate_welds(restored);verify(restored);
    auto parent=AssemblyDocument::create_default();
    for(double x:{0.,500.}){
        auto child=AssemblyDocument::create_assembly_occurrence("Child",doc.document_id,{},restored);
        child.placement.x=x;capture_nested_mass(child,restored);parent.components.push_back(child);
    }
    parent.synchronize_history();
    near(measure_assembly(parent).mass_kg.value(),2*(base+.020096));
    near(physical_values(parent).at("model.mass"),2*(base+.020096));
    near(measure_assembly(parent).mass_center->x,measure_assembly(restored).mass_center->x+250);
    auto& first=restored.welds.front();
    first.definition.density_kg_m3=2700;near(measure_assembly(restored).mass_kg.value(),base+.006912);
    first.suppressed=true;near(measure_assembly(restored).mass_kg.value(),base);
    first.suppressed=false;first.definition.faces[0].key="missing";
    workspace::regenerate_welds(restored);
    check(!first.solid&&first.route&&!measure_assembly(restored).mass_kg&&
        !physical_values(restored).contains("model.mass"),"Stale mass after losing a face");
    first.definition=d;workspace::regenerate_welds(restored);verify(restored);
    doc.welds.clear();doc.components[1].placement={0,52,-10};doc.synchronize_history();
    d.kind=WeldDefinition::Kind::Butt;d.full=true;d.size=8;
    d.faces={face(doc.components[0],0,50),face(doc.components[1],0,0)};
    for(bool flip:{false,true}) {
        d.opposite=flip;workspace::calculate_weld(doc,w);near(w.solid->get().volume,4800);
        d.crown=.4;workspace::calculate_weld(doc,w);check(w.solid->get().volume>4800,"Butt reinforcement missing");
        d.crown=-.4;workspace::calculate_weld(doc,w);check(w.solid->get().volume<4800,"Butt concavity missing");
        d.crown=0;
    }
    auto rotated=doc;
    for(auto& component:rotated.components) {
        component.placement.rotation_z=180;
        component.placement.y=-component.placement.y;
    }
    auto turned=w;workspace::calculate_weld(rotated,turned);
    near(turned.route->tangent.x,-w.route->tangent.x);
    near(turned.route->start.x,-w.route->start.x);
    near(turned.route->start.z,w.route->start.z);
    near(turned.solid->get().volume,4800);
    d.size=12;reject([&]{workspace::calculate_weld(doc,w);});
    auto empty=AssemblyDocument::create_default().serialized();
    auto old=empty;old["format_version"]=65;old.erase("welds");
    check(AssemblyDocument::from_serialized(old).serialized()==empty,"51/65 conversion");
    old["welds"]=empty["welds"];reject([&]{static_cast<void>(AssemblyDocument::from_serialized(old));});
}
}
int main(int argc,char** argv)try{
    if(argc==2) {
        auto doc=AssemblyDocument::load(argv[1]);
        check(!doc.welds.empty(),"Missing saved weld");
        for(bool rim:{false,true}) {
            doc.welds.front().definition.to_rim=rim;
            workspace::regenerate_welds(doc);
            const auto& weld=doc.welds.front();
            check(bool(weld.solid),"Failed saved weld");
            std::cout<<"Depth "<<weld.definition.size<<" volume "<<weld.solid->get().volume<<std::endl;
            auto copy=reopen(doc);
            workspace::regenerate_welds(copy);
            check(copy.welds.front().calculated(),"Lost saved weld");
            near(copy.welds.front().mass_kg(),weld.mass_kg());
        }
        return 0;
    }
    run();std::cout<<"Assembly welds passed\n";return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
