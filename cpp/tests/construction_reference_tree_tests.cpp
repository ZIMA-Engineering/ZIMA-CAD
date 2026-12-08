#include "../app/part_reference_index.hpp"
#include "../app/reference_tree_policy.hpp"
#include "../app/tree_reference_state.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <QApplication>
#include <iostream>
#include <stdexcept>

using namespace zima;
void require(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
template<class Document,class Index> void verify(Document document,Index index) {
    auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
    auto first=document::create_owned_point(curve.id),second=document::create_owned_point(curve.id);
    first.origin={10,0,0};second.origin={10,20,0};
    // One plane constrains only one translation direction; this is valid.
    second.definition=document::ConstructionDefinition::PointReference;
    second.references={{{},first.container_origin.id,"origin:plane:yz"}};
    curve.curve_points={first,second};document.constructions={curve};document.resolve_constructions();
    auto issue=[&]{return app::construction_reference_issue(document.constructions.front(),index(document));};
    require(document.constructions.front().reference_valid,"Fixture reference did not resolve");
    require(issue().empty(),"Hidden child Origin falsely marks an underconstrained curve as missing");
    QTreeWidgetItem row;app::TreeReferenceState state;
    auto& reference=document.constructions.front().curve_points[1].references.front();
    const auto original=reference;
    reference.semantic_key="origin:plane:missing";
    state.apply(&row,"document",curve.id,issue());
    require(row.data(0,app::missing_reference_role).toBool(),"Unknown datum key was accepted");
    reference=original;reference.owner_id="deleted-origin";
    require(!issue().empty(),"Deleted datum owner was accepted");
    reference=original;
    state.apply(&row,"document",curve.id,issue());
    require(!row.data(0,app::missing_reference_role).toBool()&&row.toolTip(0).isEmpty()&&row.background(0).style()==Qt::NoBrush,"Repaired reference retained the red state");
    document.constructions.front().curve_points.front().reference_valid=false;
    require(!issue().empty(),"Invalid source point was accepted");
    document.constructions.front().curve_points.front().reference_valid=true;
    document.constructions.front().curve_points.front().suppressed=true;
    require(!issue().empty(),"Suppressed source point was accepted");
}
void verify_lazy_assembly_tree_index() {
    kernel::OcctKernel kernel;
    const auto body=kernel.evaluate_history({
        {"tree-source",test::ProfilePrism{4,5,6},kernel::BooleanOperation::Add}}).back();
    auto document=assembly::AssemblyDocument::create_default();
    auto component=assembly::AssemblyDocument::create_part_occurrence("Tree source","tree-part",{},body);
    component.placement={17,-9,23,21,32,-14};
    document.components={component};
    auto nested=assembly::AssemblyDocument::create_assembly_occurrence("Nested",document.document_id,{},document);
    nested.placement={-10,27,9,-45,15,32};document.components.push_back(nested);
    nested.occurrence_id="repeated-tree-input";nested.placement.x+=150;document.components.push_back(nested);
    auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
    curve.curve_points={document::create_owned_point(curve.id),document::create_owned_point(curve.id)};
    curve.curve_points[1].origin={10,20,30};document.constructions={curve};
    std::size_t comparisons=0;
    for(int variant=0;variant<8;++variant) {
        auto current=document;
        current.components.front().visible=(variant&1)==0;
        current.components.front().suppressed=(variant&2)!=0;
        current.constructions.front().curve_points.front().reference_valid=(variant&4)==0;
        const auto stored=current.serialized();
        const auto calculations=kernel::body_calculation_count.load();
        const auto complete=app::assembly_reference_index(current);
        app::AssemblyTreeReferenceIndex lazy(current);
        for(const auto& [path,owner,key]:complete.keys)if(!path.empty()&&!key.starts_with(kernel::edge_midpoint_prefix)) {
            require(lazy.contains(owner,key,path)&&!lazy.full_index_materialized(),"Component Tree identity rebuilt the complete scene");
            require(!lazy.contains(owner+"-missing",key,path)&&!lazy.full_index_materialized(),"Missing component identity rebuilt the complete scene");
        }
        document::Placement placement;
        require(app::placement_reference_issue(placement,lazy).empty()&&!lazy.full_index_materialized(),
            "Unreferenced Tree row built the complete Assembly scene");
        placement.references={{{},current.document_id+":origin","origin:plane:xy"}};
        require(app::placement_reference_issue(placement,lazy).empty()&&!lazy.full_index_materialized(),
            "Owning Assembly datum lookup built the complete scene");
        workspace::HistoryReferenceStatus history;
        history.requested.add(placement.references.front());
        require(!app::placement_reference_issue(placement,lazy,&history).empty()&&!lazy.full_index_materialized(),
            "Missing input-boundary reference fell back to the final Tree scene");
        history.available.add(placement.references.front());
        require(app::placement_reference_issue(placement,lazy,&history).empty(),
            "Available input-boundary reference was rejected");
        for(const auto& [path,owner,key]:complete.keys) {
            for(const auto& query:std::array<std::tuple<std::string,std::string,std::string>,4>{{
                    {path,owner,key},{path,owner+"-missing",key},
                    {path,owner,key+"-missing"},{path+"/wrong-occurrence",owner,key}}}) {
                const auto& [p,o,k]=query;
                require(lazy.contains(o,k,p)==complete.contains(o,k,p),
                    "Lazy Assembly Tree reference differs from complete scene identity");
                ++comparisons;
            }
        }
        require(lazy.full_index_materialized(),"Nonlocal Tree queries did not use the full builder");
        require(current.serialized()==stored&&kernel::body_calculation_count.load()==calculations,
            "Tree reference lookup modified or calculated the document");
    }
    // A fresh Tree publication after source replacement must not retain an old
    // local-origin positive result or an old complete negative result.
    const auto old=document.constructions.front().curve_points.front().container_origin.id;
    document.constructions.front().curve_points.front()=document::create_owned_point(curve.id);
    app::AssemblyTreeReferenceIndex replaced(document);
    require(!replaced.contains(old,"origin:point"),"Tree index retained a replaced datum identity");
    require(replaced.contains(document.constructions.front().curve_points.front().container_origin.id,"origin:point"),
        "Tree index missed a replacement datum");
    {
        auto changed=document;auto packet=changed.components[1].calculated_source.get();
        const auto selected=std::ranges::find_if(packet.mesh.original_references.points,[](const auto& point) {
            return !point.reference.instance_path.empty()&&!point.reference.owner_id.ends_with(":origin");
        });
        require(selected!=packet.mesh.original_references.points.end(),"Nested Tree replacement fixture has no leaf points");
        auto& point=*selected;
        const auto old=point.reference;point.reference.semantic_key+="-replaced";
        const auto current=point.reference;
        changed.components[1].calculated_source=std::move(packet);
        auto prefix=assembly::InstancePath{}.child(changed.components[1].occurrence_id);
        const auto suffix=assembly::InstancePath::decode(old.instance_path);
        prefix.occurrence_ids.insert(prefix.occurrence_ids.end(),suffix.occurrence_ids.begin(),suffix.occurrence_ids.end());
        const auto path=prefix.encoded();
        app::AssemblyTreeReferenceIndex index(changed);
        const auto complete=app::assembly_reference_index(changed);
        require(index.contains(old.owner_id,old.semantic_key,path)==complete.contains(old.owner_id,old.semantic_key,path)&&
            index.contains(current.owner_id,current.semantic_key,path)==complete.contains(current.owner_id,current.semantic_key,path),
            "Tree descended into stale child metadata of an independently replaced source packet");
    }
    std::cout<<"Lazy Assembly Tree index: "<<comparisons<<" exact positive/negative lookups passed\n";
}
int main(int argc,char** argv) {QApplication app(argc,argv);try {
    if(argc==3&&(std::string(argv[1])=="--inspect"||std::string(argv[1])=="--resolve")) {
        std::vector<kernel::BodyResult> cache;
        auto part=document::PartDocument::load(argv[2],&cache);
        if(std::string(argv[1])=="--resolve") {
            kernel::OcctKernel kernel;
            cache=workspace::calculate_part_with_resolved_references(kernel,part,&cache);
            require(part.history.back().placement.reference_valid,"User Sketch remains unresolved after regeneration");
            std::vector<kernel::BodyResult> reopened_cache;
            auto reopened=document::PartDocument::from_serialized(part.serialized(cache),&reopened_cache);
            require(reopened.history.back().placement==part.history.back().placement,"Reopen changed recovered Sketch placement");
        }
        auto geometry=workspace::construction_reference_source_geometry(cache);
        document::append_cached_external_placement_geometry(part,geometry);
        const auto index=app::part_reference_index(part,geometry);
        const auto statuses=workspace::cached_history_placement_reference_status(part,cache);
        workspace::Workspace live;
        live.add_part(part,cache);
        kernel::OcctKernel kernel;
        if(!cache.empty())for(const auto& [id,error]:cache.back().calculation_errors)
            std::cout<<"calculation error "<<id<<": "<<error<<'\n';
        for(const auto& feature:part.history) {
            auto placement=feature.placement;
            const auto status=statuses.find(feature.id);
            std::cout<<feature.name<<" stored="<<placement.reference_valid
                <<" resolved="<<document::resolve_placement(placement,geometry)
                <<" issue="<<app::feature_reference_issue(feature,part,index,nullptr,
                    status==statuses.end()?nullptr:&status->second)<<'\n';
            if(feature.feature_kind==document::FeatureKind::Feature&&feature.feature.type==document::FeatureType::Plane) {
                auto& session=live.open_part(part.document_id)->session;
                const auto before=session.rollback_boundary(feature.id);
                if(before&&before->input_body) {
                    const auto& input=*before->input_body;
                    std::set<std::string> faces;
                    for(const auto& face:input.mesh.triangle_references)faces.insert(face.owner_id+"/"+face.semantic_key);
                    std::cout<<"  input shape="<<input.kernel_shape.size()<<" faces="<<input.kernel_faces.size()
                        <<" displayed_faces="<<faces.size()<<" provenance="<<bool(input.calculation_provenance)
                        <<" solid="<<input.has_solid()<<" volume="<<input.volume<<'\n';
                }
                const bool changed=workspace::materialize_part_history_input_boundary(live,kernel,part.document_id,feature.id);
                const auto after=session.rollback_boundary(feature.id);
                auto context=part.body_history;
                if(const auto* owner=context.owner(feature.id)) {
                    context.activate(owner->scope.id);
                    context.set_history_cursor(owner->scope.id,context.rollback_before(feature.id).entry_count);
                }
                std::cout<<"  rollback materialized="<<changed
                    <<" before="<<(before&&before->input_body?before->input_body->mesh.triangles.size():0)
                    <<" after="<<(after&&after->input_body?after->input_body->mesh.triangles.size():0)
                    <<" context="<<session.body_context_mesh(&context).triangles.size()<<'\n';
            }
            if(!feature.placement.reference_valid)for(std::size_t i=0;i<feature.placement.references.size();++i) {
                auto single=feature.placement;single.references={single.references[i]};
                std::cout<<"  reference "<<i<<" exists="<<index.missing(single.references.front()).empty()
                    <<" resolves="<<document::resolve_placement(single,geometry)<<'\n';
            }
        }
        return 0;
    }
    {
        auto part=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=document::FeatureType::Sketch;
        sketch.owner_container_id=feature.id;sketch.plane_reference_owner_id=feature.container_origin.id;
        part.sketches={sketch};part.history={feature};
        const auto issue=[&]{return app::feature_reference_issue(part.history.back(),part,app::part_reference_index(part));};
        require(issue().empty(),"A Sketch's own container Origin is incorrectly treated as a missing construction Plane");
        auto broken=document::PartDocument::create_sketch_container();broken.placement.reference_valid=false;
        part.history.insert(part.history.begin(),broken);
        require(issue().empty(),"An unrelated preceding failure marks a valid Sketch red");
        part.sketches.front().plane_reference_owner_id="missing-plane";
        require(!issue().empty(),"A genuinely missing Sketch plane was accepted");
        part.sketches.front()=sketch;part.history.back().placement.reference_valid=false;
        require(!issue().empty(),"A broken owner placement was accepted");
        part.history.back().placement.reference_valid=true;
        auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
        reference.broken=true;part.sketches.front().external_references.push_back(reference);
        require(!issue().empty(),"A broken external Sketch reference was accepted");
    }
    {
        auto part=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=document::FeatureType::Point;sketch.owner_container_id=feature.id;
        part.sketches={sketch};
        document::ExternalPlacementSource source;
        source.document_id="source";source.source_file="source.prtz";
        source.dependent_document_id=part.document_id;source.context_assembly_id="assembly";
        source.dependent_instance_path="3:dep";source.source_instance_path="3:src";
        auto packet=std::make_shared<kernel::ViewerReferenceGeometry>();
        kernel::ViewerPoint point;point.reference={"source-point","point",document::external_placement_instance_key(source)};
        point.position={12,23,34};packet->points.push_back(point);source.reference_geometry=packet;
        document::ConstructionReference ref{point.reference.instance_path,point.reference.owner_id,point.reference.semantic_key};
        ref.external_source=source;feature.placement.references={ref};part.history={feature};
        const auto issue=[&] { return app::placement_reference_issue(part.history.front().placement,app::part_reference_index(part)); };
        require(issue().empty(),"Available exact external placement support marks Tree red");
        auto& stored=part.history.front().placement.references.front();
        stored.external_source->available=false;
        require(!issue().empty(),"Unavailable retained repair packet marks Tree valid");
        stored.external_source->available=true;stored.semantic_key="missing-point";
        require(!issue().empty(),"External availability substitutes for the selected exact identity");
        stored.semantic_key=ref.semantic_key;stored.external_source->dependent_document_id="other-part";
        require(!issue().empty(),"Another dependent Part's packet validates the Tree");
        stored=ref;const auto before=part.serialized();
        const auto reopened=document::PartDocument::from_serialized(before);
        require(app::placement_reference_issue(reopened.history.front().placement,app::part_reference_index(reopened)).empty(),
            "Native reopening loses external Tree support");
        require(part.serialized()==before,"Reference Tree validation modified the document");
    }
    {
        auto part=document::PartDocument::create_default();
        auto curve=document::PartDocument::create_construction(document::ConstructionKind::Curve3D);
        auto a=document::create_owned_point(curve.id),b=document::create_owned_point(curve.id),c=document::create_owned_point(curve.id);
        a.origin={0,0,0};b.origin={100,0,0};c.origin={154,0,36};curve.curve_points={a,b,c};part.constructions={curve};
        auto sketch=sketcher::Sketch::create_default();
        auto feature=document::PartDocument::create_feature_container(sketch.id);feature.feature.type=document::FeatureType::Point;
        sketch.owner_container_id=feature.id;part.sketches={sketch};
        feature.placement.references={{{},curve.entity_id,"placement-route:3d"}};part.history={feature};
        const auto stored=part.serialized();
        require(app::feature_reference_issue(part.history.front(),part,app::part_reference_index(part)).empty(),"Valid whole 3D route marks Point red");
        require(part.serialized()==stored,"Tree route validation changed the document");
        part.constructions.clear();require(!app::feature_reference_issue(part.history.front(),part,app::part_reference_index(part)).empty(),"Deleted 3D route was accepted");
        part.constructions={curve};part.history.front().placement.references.front().instance_path="missing-occurrence";
        require(!app::feature_reference_issue(part.history.front(),part,app::part_reference_index(part)).empty(),"Route from another occurrence was accepted");
        part.history.front().placement.references.front().instance_path.clear();
        part.history.front().placement.references.front().semantic_key="placement-route:missing";
        require(!app::feature_reference_issue(part.history.front(),part,app::part_reference_index(part)).empty(),"Unknown route was accepted");
        part.history.front().placement.references.front().semantic_key="placement-route:3d";
        auto reopened=document::PartDocument::from_serialized(part.serialized());
        QTreeWidgetItem row;app::TreeReferenceState state;
        state.apply(&row,reopened.document_id,feature.id,"missing");
        state.apply(&row,reopened.document_id,feature.id,app::feature_reference_issue(reopened.history.front(),reopened,app::part_reference_index(reopened)));
        require(!row.data(0,app::missing_reference_role).toBool(),"Reopened valid route retained red Tree state");
    }
    if(argc>1) {
        const auto part=document::PartDocument::load(argv[1]);
        const auto index=app::part_reference_index(part);
        for(const auto& object:part.constructions){const auto issue=app::construction_reference_issue(object,index);if(!issue.empty())throw std::runtime_error(issue);}
        for(const auto& feature:part.history){const auto issue=app::feature_reference_issue(feature,part,index);if(!issue.empty())throw std::runtime_error(feature.name+": "+issue);}
    }
    verify(document::PartDocument::create_default(),[](const auto& d){return app::part_reference_index(d);});
    verify(assembly::AssemblyDocument{},[](const auto& d){return app::assembly_reference_index(d);});
    verify(assembly::AssemblyDocument{},[](const auto& d){return app::AssemblyTreeReferenceIndex(d);});
    verify_lazy_assembly_tree_index();
    std::cout<<"Construction Tree: hidden child origins, partial constraints, missing/invalid sources and repair passed\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
