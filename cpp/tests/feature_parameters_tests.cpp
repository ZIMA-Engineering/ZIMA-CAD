#include <zima/document/feature_serialization.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/feature_rotation_limit.hpp>
#include <zima/document/feature_rotation_span.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <iostream>
#include <limits>

using namespace zima::document;
namespace {
void check(bool value,const char* message) { if(!value)throw std::runtime_error(message); }
template<class Action> void rejected(Action action) {
    try { action(); } catch(const std::exception&) { return; }
    throw std::runtime_error("Invalid Feature definition was accepted");
}
FeatureParameters fixture() {
    FeatureParameters p;
    p.automatic_name="Axis 003";
    p.sketch_id="sketch:source";p.axis_segment_id="axis:source";
    p.profile_source=ProfileSource::External;p.profile_plane_offset=-0.0;
    p.thin_thickness=.75;p.thin_mode=ThinMode::OtherSide;
    p.origin_centerline=p.centroid_centerline=true;
    p.sides[0].length=23.456789;p.sides[0].angle_degrees=135;
    p.sides[1].length=7.25;p.sides[1].angle_degrees=37;
    p.sides[0].draft_angle_degrees=5.123456789;
    p.sides[1].draft_angle_degrees=-3.987654321;
    ExtrusionParameters::EndTarget target;
    target.kind=EndTargetKind::Face;target.reference={"parent","end:from:source","sub/part"};
    target.label="User target";target.fallback_origin={-0.0,4,8};target.fallback_normal={0,0,-1};
    target.fallback_triangles={{0,0,8},{10,0,8},{0,10,8}};
    p.sides[1].targets.push_back(target);
    return p;
}
}
int main() { try {
    for(auto output:{WrappingOutput::Curves,WrappingOutput::Surface,WrappingOutput::Relief,WrappingOutput::Split})
    for(bool reverse_u:{false,true})for(bool reverse_v:{false,true}) {
        auto p=fixture();p.type=FeatureType::Wrapping;p.wrapping.output=output;
        p.wrapping.reverse_u=reverse_u;p.wrapping.reverse_v=reverse_v;p.wrapping.height=2.75;
        p.wrapping.target=p.sides[1].targets.front();
        p.wrapping.continuations={*p.wrapping.target,*p.wrapping.target};
        p.wrapping.continuations.back().reference.semantic_key="next-support";
        const auto encoded=serialize_feature_parameters(p);const auto restored=load_feature_parameters(encoded);
        check(restored==p,"Wrap native definition changed on round-trip");
        check(restored.uses_sketch()&&!restored.sketch_only()&&!restored.shows_sketch(),"Wrap lost its source/output distinction");
        check(std::signbit(restored.wrapping.target->fallback_origin.x),"Wrap normalized signed zero");
        unsigned visited=0;visit_feature_targets(restored,[&](const auto&){++visited;});
        check(visited==4,"Wrap target bypassed the common reference lifecycle");
        auto invalid=encoded;invalid.erase("wrapping");rejected([&]{load_feature_parameters(invalid);});
        invalid=encoded;invalid["wrapping"]["height"]=0;rejected([&]{load_feature_parameters(invalid);});
        invalid=encoded;invalid["wrapping"]["output"]="unwrap";rejected([&]{load_feature_parameters(invalid);});
        p.wrapping.target.reset();p.wrapping.continuations.clear();check(load_feature_parameters(serialize_feature_parameters(p))==p,"Wrap cannot retain an unresolved target");
        p.type=FeatureType::Modeling;check(!serialize_feature_parameters(p).contains("wrapping"),"Wrap changed other Feature definitions");
    }
    // Projection adds a required discriminated definition without changing
    // existing Feature payloads or the planar source Sketch's ownership.
    for(const auto output:{ProjectionOutput::Curves,ProjectionOutput::Split,ProjectionOutput::Surface,ProjectionOutput::Relief})
    for(const auto direction:{ProjectionDirection::SketchNormal,ProjectionDirection::Reference})
    for(bool reverse:{false,true}) {
        FeatureParameters p;p.type=FeatureType::Projection;p.sketch_id="source-sketch";
        auto& projection=p.projection;projection.output=output;projection.direction=direction;projection.reverse=reverse;
        if(output==ProjectionOutput::Relief)projection.height=2.123456789;
        projection.direction_reference={"axis-owner","axis:authored","occurrence/part"};
        ExtrusionParameters::EndTarget target;target.reference={"target-owner","face:from:profile","occurrence/target"};
        target.label="User-authored target";target.fallback_origin={-0.,2,8};target.fallback_normal={0,0,-1};
        target.fallback_triangles={{0,0,8},{4,0,8},{0,4,8}};projection.targets={target};
        projection.regions.push_back({target.reference,{1,1,-0.},"region:from:authored-boundaries"});
        const auto encoded=serialize_feature_parameters(p);
        const auto restored=load_feature_parameters(encoded);
        check(restored==p,"Projection definition changed on native round-trip");
        check(encoded["projection"].contains("height")== (output==ProjectionOutput::Relief),"Projection height escaped its relief definition");
        if(output==ProjectionOutput::Relief) {
            for(const auto depth_direction:{ProjectionReliefDirection::Projection,ProjectionReliefDirection::SurfaceNormal}) {
                auto variant=p;variant.projection.relief_direction=depth_direction;
                check(load_feature_parameters(serialize_feature_parameters(variant))==variant,"Relief depth direction did not persist");
            }
            auto invalid_direction=encoded;invalid_direction["projection"]["relief_direction"]="unknown";
            rejected([&]{load_feature_parameters(invalid_direction);});
            auto missing=encoded;missing["projection"].erase("height");rejected([&]{load_feature_parameters(missing);});
            for(double height:{0.,-1.,std::numeric_limits<double>::infinity()}) {
                auto invalid=p;invalid.projection.height=height;rejected([&]{serialize_feature_parameters(invalid);});
            }
        }
        check(restored.uses_sketch()&&!restored.sketch_only()&&!restored.shows_sketch(),"Projection confused its planar input with derived output");
        check(std::signbit(restored.projection.targets[0].fallback_origin.x)&&std::signbit(restored.projection.regions[0].seed.z),
            "Projection normalized signed zero");
        auto invalid=encoded;invalid.erase("projection");rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
        invalid=encoded;invalid["projection"]["output"]="solid";rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
        invalid=encoded;invalid["projection"]["direction"]="nearest";rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
        invalid=encoded;invalid["projection"]["targets"].push_back(invalid["projection"]["targets"][0]);
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
        invalid=encoded;invalid["projection"]["regions"][0]["target"]["key"]="unselected";
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
        auto previous=p;previous.type=FeatureType::Modeling;
        check(!serialize_feature_parameters(previous).contains("projection"),"Projection changed another Feature's persisted definition");
    }
    for(std::size_t edited:{0u,1u}) {
        FeatureParameters p;for(auto& side:p.sides){side.operation=FeatureSideOperation::Revolution;side.angle_degrees=90;}
        p.sides[edited].angle_degrees=300;normalize_feature_rotations(p,edited);
        check(p.sides[edited].angle_degrees==300&&p.sides[1-edited].angle_degrees==60,"Edited rotation did not retain priority");
        validate_feature_parameters(p);
        p.sides[edited].rotation_extent=FeatureRotationExtent::Full;normalize_feature_rotations(p,edited);
        check(p.sides[1-edited].operation==FeatureSideOperation::None,"Full rotation did not retire opposite rotation");
        p.sides[1-edited].operation=FeatureSideOperation::Extrusion;
        const auto mixed=p;normalize_feature_rotations(p,edited);
        check(p==mixed,"Full rotation modified opposite extrusion");validate_feature_parameters(p);
        p.sides[1-edited].operation=FeatureSideOperation::Revolution;
        rejected([&]{validate_feature_parameters(p);});
        p.symmetric=true;p.sides[0].operation=FeatureSideOperation::Revolution;
        p.sides[0].rotation_extent=FeatureRotationExtent::Angle;p.sides[0].angle_degrees=250;
        normalize_feature_rotations(p,0);check(p.sides[0].angle_degrees==180,"Symmetric rotation exceeded a half turn");
        validate_feature_parameters(p);
        p.sides[0].rotation_extent=FeatureRotationExtent::Full;normalize_feature_rotations(p,0);
        check(!p.symmetric&&p.sides[1].operation==FeatureSideOperation::None,"Symmetric full turn remained duplicated");
    }
    ExtrusionParameters::EndTarget limit;limit.kind=EndTargetKind::Plane;limit.fallback_normal={1,0,0};
    const auto angle=[&](zima::kernel::Vec3 axis){return feature_rotation_limit_angle({0,0,0},axis,{0,0,1},limit);};
    check(std::abs(angle({0,1,0})-90)<1e-9,"Forward rotation plane angle is wrong");
    check(std::abs(angle({0,-1,0})-270)<1e-9,"Reverse rotation lost its directed side");
    limit.fallback_normal={-1,0,0};
    check(std::abs(angle({0,1,0})-270)<1e-9,"Opposite plane side was merged");
    limit.fallback_origin={1,0,0};rejected([&]{angle({0,1,0});});
    limit.fallback_origin={0,0,0};limit.fallback_normal={0,1,0};rejected([&]{angle({0,1,0});});
    limit.fallback_normal={0,0,1};check(std::abs(angle({0,1,0})-360)<1e-9,"Coincident plane must finish a full turn");
    limit.kind=EndTargetKind::Face;rejected([&]{angle({0,1,0});});
    for(const auto first:{FeatureSideOperation::None,FeatureSideOperation::Extrusion,FeatureSideOperation::Revolution})
    for(const auto second:{FeatureSideOperation::None,FeatureSideOperation::Extrusion,FeatureSideOperation::Revolution})
    for(const auto result:{ProfileResultType::Solid,ProfileResultType::Thin,ProfileResultType::Surface})
    for(const auto extent:{EndCondition::Length,EndCondition::UpTo,EndCondition::ThroughAll})
    for(const bool symmetric:{false,true})for(const bool reversed:{false,true}) {
        auto p=fixture();p.result_type=result;p.symmetric=symmetric;p.reversed_sides=reversed;
        p.sides[0].operation=first;p.sides[1].operation=second;
        p.sides[1].extrusion_extent=extent;
        const auto saved=serialize_feature_parameters(p);
        const auto restored=load_feature_parameters(nlohmann::json::parse(saved.dump()));
        check(restored==p,"Feature parameters lost stored independent-side settings");
        check(std::signbit(restored.profile_plane_offset),"Feature serialization normalized signed zero");
        check(std::signbit(restored.sides[1].targets[0].fallback_origin.x),"Reference serialization normalized signed zero");
        check(restored.effective_side(1)==restored.sides[symmetric?0:1],"Stored symmetry changed side ownership");
        check(restored.side_direction_reversed(0)==reversed&&restored.side_direction_reversed(1)!=reversed,
            "Direction reversal changed logical side indices");
        check(saved.contains("reversed_sides")==reversed,"Neutral Feature definitions must retain their existing serialized identity");
    }
    for(const auto extent:{FeatureRotationExtent::Angle,FeatureRotationExtent::Full,FeatureRotationExtent::UpTo}) {
        auto p=fixture();p.sides[0].rotation_extent=extent;
        check(load_feature_parameters(serialize_feature_parameters(p))==p,"Rotation extent did not round-trip");
    }
    for(const auto type:{FeatureType::Point,FeatureType::Axis,FeatureType::Plane,FeatureType::Sketch,FeatureType::Modeling}) {
        const FeatureParameters defaults;
        check(!defaults.show_point&&!defaults.show_text,"New Features must default to hidden Point and Text annotations");
        auto p=fixture();const auto stored=p;p.type=type;
        const auto restored=load_feature_parameters(serialize_feature_parameters(p));
        check(restored==p,"Feature type or inactive settings did not round-trip");
        p.type=FeatureType::Modeling;check(p==stored,"Switching Feature type destroyed stored settings");
        if(type!=FeatureType::Modeling)check(restored.sketch_only(),"Datum Feature attempted material calculation");
        if(type==FeatureType::Axis) {
            check(restored.effective_side(1).operation==FeatureSideOperation::Extrusion&&
                restored.effective_side(1).length==p.sides[1].length&&restored.effective_side(1).targets.empty()&&
                restored.effective_side(1).draft_angle_degrees==0,
                "Axis must use lengths while preserving inactive rotation/limit settings");
        }
        auto part=PartDocument::create_default();
        auto sketch=zima::sketcher::Sketch::create_default();
        auto feature=PartDocument::create_feature_container(sketch.id);
        feature.feature=restored;feature.feature.sketch_id=sketch.id;feature.feature.profile_source=ProfileSource::Internal;
        feature.feature.profile_plane_offset=7;feature.placement.x=11;feature.placement.y=-3;
        sketch.owner_container_id=feature.id;sketch.plane=zima::sketcher::SketchPlane::YZ;sketch.plane_auto=false;sketch.plane_offset=7;
        part.history={feature};part.sketches={sketch};part.resolve_constructions();
        const auto result=part.feature_result_mesh(part.history.front());
        check(!result.points.empty(),"Feature result lost its origin");
        const auto& origin=result.points.front();
        check(std::abs(origin.position.x-18)<1e-9&&std::abs(origin.position.y+3)<1e-9&&
              std::abs(origin.position.z)<1e-9&&origin.label==(feature.feature.show_text?feature.name:std::string{}),"Feature name/origin is not anchored on the offset plane");
        auto follower=create_owned_point("downstream-sweep:path");
        check(follower.parent_construction_id=="downstream-sweep:path","Owned point lost its parent");
        follower.definition=ConstructionDefinition::PointReference;
        follower.references={{"",feature.id,"point"}};
        check(resolve_construction(follower,result.original_references),"Downstream Point cannot bind the Feature origin");
        check(std::abs(follower.origin.x-origin.position.x)<1e-9&&std::abs(follower.origin.y-origin.position.y)<1e-9,
            "Downstream Point lost the Feature work frame");
        if(type==FeatureType::Axis) {
            auto axis=PartDocument::create_construction(ConstructionKind::Axis);axis.definition=ConstructionDefinition::AxisReference;
            axis.references={{"",feature.id,"axis"}};
            check(resolve_construction(axis,result.original_references),"Downstream Axis cannot use Feature Axis");
            check(std::abs(axis.direction.x-1)<1e-9,"Downstream Axis lost the selected plane normal");
        }
        if(type==FeatureType::Plane) {
            const auto& reference=result.original_references.triangle_references.front();
            check(reference.contour_surface&&reference.contour_surface->kind==zima::kernel::SurfaceGeometry::Kind::Plane,
                "Feature Plane must publish its exact authored support for downstream Assembly references");
            const auto& support=*reference.contour_surface;
            check(std::abs(support.origin.x-18)<1e-9&&std::abs(support.origin.y+3)<1e-9&&
                std::abs(support.origin.z)<1e-9&&std::abs(support.axis.x-1)<1e-9&&
                std::abs(support.axis.y)<1e-9&&std::abs(support.axis.z)<1e-9,
                "Feature Plane analytic support differs from its authored offset work frame");
            Placement placement;placement.references={{"",feature.id,"plane",3}};
            check(resolve_placement(placement,result.original_references),"A following container cannot use Feature Plane");
            check(std::abs(placement.x-21)<1e-9,"Referenced Feature Plane offset is incorrect");
        }
        check(result.points.size()==(type==FeatureType::Axis?3:1),"Feature result has unexpected point markers");
        check(result.edges.size()==(type==FeatureType::Axis||type==FeatureType::Plane?1:0),"Feature result has extra geometry");
        check(origin.always_visible==(type==FeatureType::Point||feature.feature.show_point),"Feature point visibility differs from its setting");
        for(bool point:{false,true})for(bool text:{false,true}) {
            auto changed=feature;changed.feature.show_point=point;changed.feature.show_text=text;
            const auto shown=part.feature_result_mesh(changed);
            check(shown.points.front().always_visible==(type==FeatureType::Point||point)&&shown.points.front().label.empty()==!text,
                "Feature point and text switches are not independent");
            check(shown.original_references.points.front().reference==result.original_references.points.front().reference,
                "Visibility changed point reference identity");
        }
        check(result.axes.size()==(type==FeatureType::Axis?1:0),"Feature Axis is absent from the rendering packet");
        if(type==FeatureType::Axis) {
            check(result.axes.front().reference==result.original_references.axes.front().reference,
                "Axis presentation and reference identities differ");
            const auto& edge=result.edges.front();
            check(edge.dash_dot&&!edge.infinite,"Feature Axis must remain a finite native axis");
            check(std::abs(edge.points.front().x-(18-restored.sides[1].length))<1e-9&&
                  std::abs(edge.points.back().x-(18+restored.sides[0].length))<1e-9,"Axis endpoints do not follow the offset-plane normal");
            auto changed=part.history.front();changed.feature.symmetric=true;
            const auto symmetric=part.feature_result_mesh(changed);
            check(std::abs(symmetric.edges.front().points.front().x-(18-restored.sides[0].length))<1e-9,
                "Symmetric Axis failed to mirror its first length");
            check(symmetric.points.back().reference==result.points.back().reference,
                "Axis extent changed endpoint identity");
        }
        if(type==FeatureType::Plane) {
            check(result.original_references.triangle_references.size()==2,"Plane lost its selectable native reference");
            for(const auto& point:result.edges.front().points)check(std::abs(point.x-18)<1e-9,"Plane is not at its signed offset");
        }
    }
    // Ordinary Feature Axis, independently of the older Construction editor.
    for(const auto plane:{zima::sketcher::SketchPlane::XY,zima::sketcher::SketchPlane::XZ,zima::sketcher::SketchPlane::YZ}) {
        auto part=PartDocument::create_default();auto sketch=zima::sketcher::Sketch::create_default();
        auto axis=PartDocument::create_feature_container(sketch.id);
        axis.feature.type=FeatureType::Axis;sketch.owner_container_id=axis.id;
        sketch.plane=plane;sketch.plane_auto=false;part.history={axis};part.sketches={sketch};
        part.resolve_constructions();axis=part.history.front();
        const auto origin=part.sketches.front().world_point(0,0),normal=part.sketches.front().normal();
        const auto original=part.feature_result_mesh(axis);
        for(std::size_t side:{0u,1u})for(double length:{17.25,31.5,9.125}) {
            auto changed=axis;
            changed.feature.sides[1-side].axis_enabled=false;
            auto& end=changed.feature.sides[side];end.extrusion_extent=EndCondition::UpTo;
            ExtrusionParameters::EndTarget target;target.kind=EndTargetKind::Plane;
            target.reference={"target","plane",{}};target.fallback_normal=normal;
            const double signed_length=side?-length:length;
            target.fallback_origin={origin.x+normal.x*signed_length,origin.y+normal.y*signed_length,origin.z+normal.z*signed_length};
            end.targets={target};
            const auto output=part.feature_result_mesh(changed);
            check(output.axes.size()==1&&std::abs(output.axes.front().display_length-length)<1e-9,"Feature Axis Up-to did not trim the selected side");
            check(output.points.back().reference==original.points.back().reference&&output.points[1].reference==original.points[1].reference,
                "Feature Axis termination replaced endpoint identities");
            check(load_feature_parameters(serialize_feature_parameters(changed.feature))==changed.feature,"Axis Up-to/disabled side did not round-trip");
            end.targets.front().fallback_origin=origin;
            check(part.feature_result_mesh(changed).axes.empty(),"Axis accepted a zero-distance target");
            end.targets.front().fallback_origin={origin.x-normal.x*signed_length,origin.y-normal.y*signed_length,origin.z-normal.z*signed_length};
            check(part.feature_result_mesh(changed).axes.empty(),"Axis accepted a target on the other side");
            end.targets.clear();check(part.feature_result_mesh(changed).axes.empty(),"Incomplete Axis draft emitted a false preview");
        }
        axis.feature.sides[0].axis_enabled=axis.feature.sides[1].axis_enabled=false;
        rejected([&]{validate_feature_parameters(axis.feature);});
    }
    auto p=fixture();
    for(const double value:{0.,-1.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        auto invalid=p;invalid.sides[1].length=value;
        invalid.sides[1].operation=FeatureSideOperation::Extrusion;
        rejected([&]{static_cast<void>(serialize_feature_parameters(invalid));});
    }
    const auto valid=serialize_feature_parameters(p);
    for(const double value:{-90.,90.,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        auto invalid=p;invalid.sides[0].draft_angle_degrees=value;
        rejected([&]{static_cast<void>(serialize_feature_parameters(invalid));});
    }
    {
        auto invalid=valid;invalid["sides"][0].erase("draft_angle_degrees");
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    }
    for(const auto* field:{"type","sides","sketch_id","thin_mode","origin_centerline"}) {
        auto invalid=valid;invalid.erase(field);
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    }
    for(const auto* field:{"operation","extrusion_extent","rotation_extent"}) {
        auto invalid=valid;invalid["sides"][1][field]="unknown";
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    }
    for(const int count:{0,1,3}) {
        auto invalid=valid;invalid["sides"]=nlohmann::json::array();
        for(int i=0;i<count;++i)invalid["sides"].push_back(valid["sides"][0]);
        rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    }
    auto invalid=valid;invalid["sides"][1]["targets"][0]["triangles"].push_back({1,2,3});
    rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    invalid=valid;invalid["symmetric"]=1;
    rejected([&]{static_cast<void>(load_feature_parameters(invalid));});
    std::cout<<"Feature parameter persistence contracts passed\n";
    return 0;
} catch(const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; } }
