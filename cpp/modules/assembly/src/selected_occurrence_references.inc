// Included in zima::assembly. Only immutable source data are traversed here.
static kernel::ViewerReferenceGeometry selected_occurrence_references(
        const PartOccurrence& component,const std::vector<document::ConstructionReference>& requested) {
    std::map<std::string,std::vector<document::ConstructionReference>> children;
    std::vector<document::ConstructionReference> local;
    const auto* local_references=component.calculated_source.composed_scene_local_references();
    bool descend=component.source_kind==ComponentSourceKind::Assembly&&local_references;
    for(auto reference:requested) {
        if(reference.instance_path.empty()){local.push_back(std::move(reference));continue;}
        if(!descend)break;
        const auto path=InstancePath::decode(reference.instance_path);
        const auto child=std::ranges::find(component.nested_snapshot,path.occurrence_ids.front(),&OccurrenceSnapshot::occurrence_id);
        const auto& outputs=component.calculated_source.scene_independent_data().body_outputs;
        if(child==component.nested_snapshot.end()||!outputs.contains(child->occurrence_id)){descend=false;break;}
        auto remaining=path;remaining.occurrence_ids.erase(remaining.occurrence_ids.begin());
        reference.instance_path=remaining.encoded();children[child->occurrence_id].push_back(std::move(reference));
    }
    kernel::ViewerMesh selected;
    const auto select=[&](const auto& input,auto references) {
        for(auto& reference:references)if(const auto edge=kernel::edge_midpoint_source(reference);
                edge&&std::ranges::none_of(input.points,[&](const auto& point) {
                    const auto& r=point.reference;
                    return r.owner_id==reference.owner_id&&r.semantic_key==reference.semantic_key&&r.instance_path==reference.instance_path;
                })) {
            // Derive synthetic midpoints after the exact native occurrence
            // transforms, retaining the original tolerance/branch behavior.
            reference.owner_id=edge->owner_id;reference.semantic_key=edge->semantic_key;
        }
        auto geometry=document::PlacementReferenceGeometryIndex(input,references).select(references);
        for(auto& edge:geometry.edges)complete_line_endpoints(edge,input);
        return geometry;
    };
    if(!descend)return select(component.calculated_source->mesh.original_references,requested);
    if(!local.empty()) {
        selected.original_references=select(*local_references,local);
    }
    for(const auto& [id,references]:children) {
        const auto& child=*std::ranges::find(component.nested_snapshot,id,&OccurrenceSnapshot::occurrence_id);
        if(!child.visible||child.manually_suppressed||child.dependency_suppressed)continue;
        PartOccurrence occurrence;occurrence.occurrence_id=id;occurrence.source_document_id=child.source_document_id;
        occurrence.source_kind=child.source_kind;occurrence.placement=child.placement;occurrence.nested_snapshot=child.children;
        occurrence.calculated_source=component.calculated_source.scene_independent_data().body_outputs.at(id);
        kernel::ViewerMesh input;input.original_references=selected_occurrence_references(occurrence,references);
        if(occurrence.source_kind==ComponentSourceKind::Part) {
            document::PartDocument origin;origin.document_id=occurrence.source_document_id;
            kernel::ViewerMesh origins;origins.original_references=select(origin.origin_viewer_mesh().original_references,references);
            document::append_component_mesh(input,origins);
        }
        append_occurrence_mesh(selected,input,occurrence);
    }
    return std::move(selected.original_references);
}
