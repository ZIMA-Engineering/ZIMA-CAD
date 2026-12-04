#pragma once
#include <zima/kernel/geometry_kernel.hpp>

// Vary 32 face-reference slots separately across limits, datums, threading,
// surfaces, FORM, projection, wrapping and drilling, including all three texts.
// The golden stream was captured from the pre-change kernel API library, with
// its original std::string FaceReference layout, not from the new encoder.
inline std::vector<std::string> face_identity_fingerprints() {
    using namespace zima::kernel;
    std::vector<std::string> result;
    int count=0;
    for(int changed=-1;changed<count*3;++changed) {
        int slot=0;
        const auto face=[&] {
            const int index=slot++;
            FaceReference ref{"owner:"+std::to_string(index),
                "surface:side:+0:"+std::to_string(index),"/assembly/part:"+std::to_string(index)};
            if(changed==index*3)ref.owner_id=std::string("owner:\0changed",14);
            if(changed==index*3+1)ref.semantic_key="surface:side:-0:\xC5\xBE";
            if(changed==index*3+2)ref.instance_path="/assembly/another-part";
            return ref;
        };
        std::vector<HistoryOperation> operations;
        const auto add=[&](auto request) {
            HistoryOperation op;op.owner_id="operation:"+std::to_string(operations.size());
            op.primitive=std::move(request);operations.push_back(std::move(op));
        };
        const auto ordered=[&] {
            OrderedUpToLimit limit;limit.primary_cap_source=face();limit.path_correction=-0.;
            OrderedUpToPatch patch;patch.source_reference=face();patch.target.reference=face();
            patch.keep_previous_positive=true;patch.keep_next_positive=false;
            auto source=std::make_shared<OrderedUpToSource>();source->reference=face();
            BodyResult body;body.source_fingerprint="source-fingerprint";
            source->body=std::move(body);patch.native_source=std::move(source);
            limit.patches.push_back(std::move(patch));return limit;
        };
        ExtrusionRequest extrusion;extrusion.target_face=face();
        extrusion.reverse_limit=ExtrusionLimit{};extrusion.reverse_limit->reference=face();
        extrusion.ordered_end_limit=ordered();add(std::move(extrusion));
        RevolutionRequest revolution;revolution.end_limit=ExtrusionLimit{};
        revolution.end_limit->reference=face();revolution.ordered_end_limit=ordered();add(std::move(revolution));
        FeatureGroupRequest group;group.reference_planes.push_back({face(),{}});add(std::move(group));
        ThreadSurfaceRequest thread;thread.shaft_face=face();thread.shaft_start=face();
        thread.shaft_chamfer=face();thread.shaft_end=face();thread.end_plane_reference=face();add(std::move(thread));
        SurfaceSewingRequest sew;sew.faces={face(),face()};add(std::move(sew));
        SurfaceIntersectionRequest intersection;intersection.faces={face(),face()};add(std::move(intersection));
        SheetFormRequest form;form.definition_id="form";form.support=face();form.surface=face();
        form.solid_opening_faces={face()};add(std::move(form));
        SurfaceThickenRequest thicken;thicken.face=face();add(std::move(thicken));
        SurfaceTrimRequest trim;trim.target=face();trim.tools={{{"edge-owner","edge-key","/edge-occurrence"},false}};
        add(std::move(trim));
        DrillPointRequest drill;drill.bottom_faces={face(),face()};add(std::move(drill));
        ProjectionRequest projection;projection.targets={face(),face()};add(std::move(projection));
        WrappingRequest wrapping;wrapping.target=face();wrapping.continuations={face()};add(std::move(wrapping));
        count=slot;
        result.push_back(history_fingerprint(operations,operations.size()));
    }
    return result;
}
