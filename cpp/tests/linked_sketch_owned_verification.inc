#include <zima/document/general_surface.hpp>
#include <zima/document/loft.hpp>

namespace {
void native_owned_profiles() {
    for(bool loft:{false,true})for(bool external:{false,true})for(unsigned plane=0;plane<3;++plane) {
        auto source=make_part();const auto source_id=add_profile(source,(plane+1)%3);
        auto part=external?make_part():source;
        auto parent=loft?document::create_loft():document::create_general_surface();
        parent.placement.x=31;parent.placement.y=-17;parent.placement.z=5;parent.placement.rotation_z=37;
        if(loft)for(int i=0;i<2;++i) {
            auto row=document::create_loft_sketch(parent);
            row.sketch_feature->placement.references.clear();row.sketch_feature->placement.z=i*10.;
            parent.loft.profiles.push_back(row.sketch_feature->id);parent.loft.sketches.push_back(std::move(row));
        }
        const auto rows=[&](auto& value)->auto&{return loft?value.loft.sketches:value.general_surface.boundaries;};
        auto& boundary=rows(parent).front();auto sketch=sketcher::Sketch::from_serialized(boundary.sketch_serialized);
        sketch.plane=static_cast<sketcher::SketchPlane>(plane);sketch.plane_auto=false;
        boundary.sketch_serialized=sketch.serialized();
        document::resolve_general_surface_sketch(boundary,{});
        const auto initial=sketcher::Sketch::from_serialized(boundary.sketch_serialized);
        const auto child=boundary.sketch_feature->id;
        document::LinkedSketchSource binding;
        binding.document_id=source.document_id;binding.sketch_id=profile(source,source_id).id;
        if(external) {binding.source_file="owned-source.prtz";binding.context_assembly_id="context";
            binding.dependent_instance_path="dependent";binding.source_instance_path="source";}
        boundary.sketch_feature->feature.linked_sketch=binding;
        auto graph=part.body_history;graph.insert({document::PartHistoryKind::Feature,parent.id});
        part.history.push_back(parent);part.set_body_history(graph);
        const auto resolver=[&](const auto&)->const document::PartDocument*{return &source;};
        check(document::refresh_linked_sketch_profiles(part,resolver,parent.id),"Owned link did not refresh through its parent");
        const auto target=[&]() -> auto& {return rows(*part.find_container(parent.id)).front();};
        auto copied=sketcher::Sketch::from_serialized(target().sketch_serialized);
        check(copied.id==initial.id&&copied.owner_container_id==child&&copied.plane==initial.plane&&
            copied.world_point(0,0)==initial.world_point(0,0)&&copied.normal()==initial.normal(),"Owned link replaced the target's local frame");
        check(copied.circles==profile(source,source_id).circles,"Owned link did not retain the exact native source curves");
        check(!document::refresh_linked_sketch_profiles(part,resolver,parent.id),"Unchanged owned source dirtied the document");
        for(double radius:{8.,3.,5.}) {
            change_radius(external?source:part,source_id,radius);
            check(document::refresh_linked_sketch_profiles(part,resolver,parent.id)&&
                sketcher::Sketch::from_serialized(target().sketch_serialized).circles.front().radius==radius,
                "Repeated source changes did not reach an owned profile");
        }
        const auto serialized=part.serialized();auto reopened=document::PartDocument::from_serialized(serialized);
        check(rows(*reopened.find_container(parent.id)).front().sketch_feature->feature==target().sketch_feature->feature,
            "Native save lost an owned source binding");
        document::DocumentSession session(part);auto detached=part;
        rows(*detached.find_container(parent.id)).front().sketch_feature->feature.linked_sketch.reset();
        session.commit_metadata(detached);check(session.undo()&&
            rows(*session.document().find_container(parent.id)).front().sketch_feature->feature.linked_sketch.has_value(),"Owned binding did not undo");
        check(session.redo()&&!rows(*session.document().find_container(parent.id)).front().sketch_feature->feature.linked_sketch,"Owned binding did not redo");
        const auto retained=target().sketch_serialized;
        (external?source:part).find_container(source_id)->suppressed=true;
        check(document::refresh_linked_sketch_profiles(part,resolver,parent.id)&&!target().sketch_feature->feature.linked_sketch->available&&
            target().sketch_serialized==retained,"Missing owned source lost its last valid profile or frame");
        reopened=document::PartDocument::from_serialized(part.serialized());
        check(!rows(*reopened.find_container(parent.id)).front().sketch_feature->feature.linked_sketch->available,"Owned unresolved state did not reopen");
        (external?source:part).find_container(source_id)->suppressed=false;
        check(document::refresh_linked_sketch_profiles(part,resolver,parent.id)&&target().sketch_feature->feature.linked_sketch->available,"Owned source repair failed");
        if(!external) {
            const auto future=add_profile(part,0);
            target().sketch_feature->feature.linked_sketch->sketch_id=profile(part,future).id;
            rejected([&]{document::validate_linked_sketch_sources(part);});
        }
    }
}
}
