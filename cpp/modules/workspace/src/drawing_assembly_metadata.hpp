#pragma once
#include <zima/workspace/drawing_sources.hpp>

namespace zima::workspace::detail {
// Captured before removing motion handles, skeletons or sheet seams.
// This belongs to one source entry, never to a later model revision.
struct AssemblyDrawingMetadata {
    std::string id;
    kernel::ModelEnvelope envelope;
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> frames;
    std::vector<kernel::ViewerDimension> dimensions;

    void capture(const std::string& document_id,const kernel::ViewerMesh& scene) {
        id=document_id;
        envelope=kernel::model_envelope(scene);
        for(const auto& [key,frame]:scene.annotation_frames)
            if(key.second.empty())frames.emplace(key,frame);
        for(const auto& dim:scene.dimensions)
            if(dim.reference.owner_id==id&&dim.reference.instance_path.empty())dimensions.push_back(dim);
    }
};
std::pair<std::string,kernel::ViewerMesh> read_projection_source(
    const Workspace*,const std::filesystem::path&,const std::string&,AssemblyDrawingMetadata*,
    const drawing::DrawingView* view=nullptr);
std::vector<drawing::ModelAnnotationSource> projection_annotations(
    const Workspace*,const std::string&,const std::filesystem::path&,
    const document::NativeReadCapture*,const AssemblyDrawingMetadata*);
}
