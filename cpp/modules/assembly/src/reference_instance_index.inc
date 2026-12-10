// Included in zima::assembly: reuses the ordinary occurrence transformation
// and analytic-support frame conversion, without constructing component scenes.
struct ReferenceInstanceIndex::Data {
    struct Source {
        kernel::BodySnapshot owner;
        mutable const kernel::ViewerReferenceGeometry* geometry_;
        mutable std::unique_ptr<document::PlacementReferenceGeometryIndex> index_;
        Source(kernel::BodySnapshot source,const kernel::ViewerReferenceGeometry* input)
            :owner(std::move(source)),geometry_(input) {}
        const kernel::ViewerReferenceGeometry& geometry() const {
            if(!geometry_)geometry_=&owner->mesh.original_references;
            return *geometry_;
        }
        const document::PlacementReferenceGeometryIndex& index() const {
            if(!index_)index_=std::make_unique<document::PlacementReferenceGeometryIndex>(geometry());
            return *index_;
        }
    };
    struct Frame { std::string id; ComponentPlacement placement; };
    struct Instance {
        std::shared_ptr<Source> source;
        std::string prefix;
        std::vector<Frame> frames; // Outer to inner, applied in reverse order.
    };
    std::map<const kernel::BodyResult*,std::shared_ptr<Source>> sources;
    std::map<std::string,kernel::BodySnapshot> origins;
    std::vector<Instance> instances;
    std::map<std::string,std::vector<std::size_t>> paths;
    std::vector<OccurrenceSnapshot> surface_frames;

    void add(kernel::BodySnapshot owner,const kernel::ViewerReferenceGeometry* geometry,
            const std::string& prefix,const std::vector<Frame>& frames) {
        auto [entry,created]=sources.try_emplace(&owner.scene_independent_data());
        if(created)entry->second=std::make_shared<Source>(std::move(owner),geometry);
        paths[prefix].push_back(instances.size());
        instances.push_back({entry->second,prefix,frames});
    }
    void visit(const kernel::BodySnapshot& body,const OccurrenceSnapshot& item,
            std::string prefix,std::vector<Frame> frames) {
        if(frames.size()>=256)throw std::runtime_error("Assembly calculation nesting is too deep");
        prefix+=InstancePath{}.child(item.occurrence_id).encoded();
        frames.push_back({item.occurrence_id,item.placement});
        const auto* local=body.composed_scene_local_references();
        if(item.source_kind==ComponentSourceKind::Assembly&&local) {
            add(body,local,prefix,frames);
            const auto& outputs=body.scene_independent_data().body_outputs;
            for(const auto& child:item.children) {
                if(!child.visible||child.manually_suppressed||child.dependency_suppressed)continue;
                visit(outputs.at(child.occurrence_id),child,prefix,frames);
            }
        } else {
            add(body,nullptr,prefix,frames);
            if(item.source_kind==ComponentSourceKind::Part) {
                auto [entry,created]=origins.try_emplace(item.source_document_id);
                if(created) {
                    document::PartDocument origin;origin.document_id=item.source_document_id;
                    kernel::BodyResult packet;packet.mesh=origin.origin_viewer_mesh();
                    entry->second=std::move(packet);
                }
                add(entry->second,nullptr,prefix,frames);
            }
        }
    }
    auto locate(const std::string& encoded) const {
        auto path=InstancePath::decode(encoded);
        while(true) {
            const auto found=paths.find(path.encoded());
            if(found!=paths.end())return found;
            if(path.occurrence_ids.empty())return paths.end();
            path.occurrence_ids.pop_back();
        }
    }
};

ReferenceInstanceIndex::ReferenceInstanceIndex(const AssemblyDocument& source)
    :data_(std::make_shared<Data>()) {
    detail::validate_serialization_scene(source);
    data_->surface_frames=source.occurrence_snapshot();
    kernel::BodyResult local;local.mesh=source.origin_viewer_mesh();
    append_viewer_mesh(local.mesh,source.construction_viewer_mesh());
    kernel::BodySnapshot owned(std::move(local));
    data_->add(owned,&owned->mesh.original_references,{},{});
    const auto suppressed=source.effectively_suppressed_occurrences();
    for(std::size_t i=0;i<source.components.size();++i) {
        const auto& item=source.components[i];
        if(item.visible&&!suppressed.contains(item.occurrence_id))
            data_->visit(item.calculated_source,data_->surface_frames.at(i),{},{});
    }
}

bool ReferenceInstanceIndex::contains(const document::ConstructionReference& reference) const {
    std::map<std::string,std::vector<std::size_t>>::const_iterator found;
    try {found=data_->locate(reference.instance_path);}
    catch(const std::invalid_argument&) {return false;}
    if(found==data_->paths.end())return false;
    auto local=reference;local.instance_path.erase(0,found->first.size());
    return std::ranges::any_of(found->second,[&](auto index) {
        return data_->instances[index].source->index().contains(local);
    });
}

kernel::ViewerReferenceGeometry ReferenceInstanceIndex::select(
        const std::vector<document::ConstructionReference>& references,bool retain_local_annotations) const {
    std::map<std::size_t,std::vector<document::ConstructionReference>> requests;
    for(auto reference:references) {
        std::map<std::string,std::vector<std::size_t>>::const_iterator found;
        try {found=data_->locate(reference.instance_path);}
        catch(const std::invalid_argument&) {continue;}
        if(found==data_->paths.end())continue;
        reference.instance_path.erase(0,found->first.size());
        for(const auto index:found->second)requests[index].push_back(reference);
    }
    kernel::ViewerMesh result;
    if(retain_local_annotations)result.original_references=data_->instances.front().source->geometry();
    for(const auto& [index,requested]:requests) {
        if(index==0&&retain_local_annotations)continue;
        const auto& instance=data_->instances[index];
        auto native=requested;
        for(auto& reference:native)if(const auto edge=kernel::edge_midpoint_source(reference);
                edge&&std::ranges::none_of(instance.source->geometry().points,[&](const auto& point) {
                    const auto& r=point.reference;
                    return r.owner_id==reference.owner_id&&r.semantic_key==reference.semantic_key&&r.instance_path==reference.instance_path;
                })) {
            // Synthetic midpoints are derived from the transformed exact curve,
            // preserving the established world-frame branch/tolerance behavior.
            reference.owner_id=edge->owner_id;reference.semantic_key=edge->semantic_key;
        }
        kernel::ViewerMesh packet;packet.original_references=instance.source->index().select(native);
        for(auto frame=instance.frames.rbegin();frame!=instance.frames.rend();++frame) {
            PartOccurrence placed;placed.occurrence_id=frame->id;placed.placement=frame->placement;
            kernel::ViewerMesh transformed;append_occurrence_mesh(transformed,packet,placed);
            packet=std::move(transformed);
        }
        append_viewer_mesh(result,std::move(packet));
    }
    copy_surface_frames(result,data_->surface_frames,true,true);
    if(retain_local_annotations)return std::move(result.original_references);
    // Keep source-order identity/geometry and create synthetic points only after
    // the complete occurrence transform, through the ordinary native selector.
    return document::PlacementReferenceGeometryIndex(result.original_references,references).select(references);
}
std::size_t ReferenceInstanceIndex::source_count() const {return data_->sources.size();}
std::size_t ReferenceInstanceIndex::occurrence_count() const {return data_->instances.size();}
