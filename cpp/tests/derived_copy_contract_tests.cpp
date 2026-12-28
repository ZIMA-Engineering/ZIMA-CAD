#include "profile_solid_fixture.hpp"
#include <set>
#include <tuple>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/mirror_geometry.hpp>
#include <zima/kernel/pattern_geometry.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/placement_surface.hpp>
#include <zima/document/derived_copy_json.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/workspace/workspace.hpp>
#include <iostream>
#include <set>
#include <filesystem>
#include <sstream>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <zima/document/viewer_packet_json.hpp>
using namespace zima;
static void require(bool b,const char* m){if(!b)throw std::runtime_error(m);}
static void close(double a,double b){if(std::abs(a-b)>=1e-7){std::cerr<<"Measure: actual="<<a<<" expected="<<b<<'\n';throw std::runtime_error("Mirror changed a geometric measure");}}
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}require(rejected,"Invalid Mirror accepted");}
static zima::test::ProfilePrism box(double length){zima::test::ProfilePrism result{length,5,7};result.translation={4,2,1};return result;}
struct HistoryTrace {
    std::ostringstream log;
    std::streambuf* previous_stream=std::cerr.rdbuf(log.rdbuf());
    std::string previous_flag=std::getenv("ZIMA_CPP_PROFILE_COMMAND")?std::getenv("ZIMA_CPP_PROFILE_COMMAND"):"";
    static void flag(const std::string& value) {
#ifdef _WIN32
        _putenv_s("ZIMA_CPP_PROFILE_COMMAND",value.c_str());
#else
        if(value.empty())unsetenv("ZIMA_CPP_PROFILE_COMMAND");else setenv("ZIMA_CPP_PROFILE_COMMAND",value.c_str(),1);
#endif
    }
    HistoryTrace(){flag("1");}
    ~HistoryTrace(){std::cerr.rdbuf(previous_stream);flag(previous_flag);}
};
static void same_packet(const nlohmann::json& a,const nlohmann::json& b,const std::string& path={}) {
    if(a.is_number()&&b.is_number()) {
        const double x=a.get<double>(),y=b.get<double>();
        if(std::abs(x-y)>1e-9*std::max({1.,std::abs(x),std::abs(y)})) {
            std::cerr<<"Packet mismatch "<<path<<": "<<x<<" / "<<y<<'\n';
            throw std::runtime_error("Incremental copy changed calculated geometry/properties");
        }return;
    }
    require(a.type()==b.type()&&a.size()==b.size(),"Incremental copy changed packet structure");
    if(a.is_object())for(auto it=a.begin();it!=a.end();++it) {
        require(b.contains(it.key()),"Incremental copy lost a packet field");same_packet(it.value(),b.at(it.key()),path+"/"+it.key());
    }else if(a.is_array())for(std::size_t i=0;i<a.size();++i)same_packet(a[i],b[i],path+"/"+std::to_string(i));
    else require(a==b,"Incremental copy changed persisted reference identity");
}
static void compare_calculation(const kernel::BodyResult& a,const kernel::BodyResult& b) {
    auto packet=[](auto body) {
        // OCCT archive addresses are private to an individual calculation.
        body.kernel_shape.clear();body.kernel_faces.clear();body.kernel_edges.clear();body.kernel_vertices.clear();
        auto value=document::serialize_body_result(body,false,false);
        const auto scrub=[](auto&& self,nlohmann::json& item)->void {
            if(item.is_object()) {
                for(const auto* key:{"kernel_shape","kernel_faces","kernel_edges","kernel_vertices"})item.erase(key);
                for(auto& [key,child]:item.items())self(self,child);
            } else if(item.is_array())for(auto& child:item)self(self,child);
        };
        scrub(scrub,value);
        return value;
    };
    same_packet(packet(a),packet(b));
}
static void incremental_copy_sources() {
    kernel::HistoryOperation stock{"cache-stock",zima::test::ProfilePrism{20,20,20}};
    zima::test::ProfilePrism hole{4,4,1};hole.translation={2,2,-2};
    auto through=static_cast<kernel::ExtrusionRequest>(hole);through.extent=kernel::ExtrusionRequest::Extent::ThroughAll;
    kernel::HistoryOperation source{"cache-source",through,kernel::BooleanOperation::Subtract};
    kernel::HistoryOperation copy;copy.owner_id="cache-pattern";copy.operation=kernel::BooleanOperation::Subtract;
    kernel::BodyHistoryScope scope;scope.source_feature_id=source.owner_id;scope.combination=kernel::BodyCombination::Pattern;
    scope.pattern.count=2;scope.pattern.linear[0].count=2;scope.pattern.linear[0].spacing=8;copy.feature_copy=scope;
    zima::test::ProfilePrism tail{2,2,20};tail.translation={16,16,0};
    kernel::HistoryOperation last{"cache-last",tail,kernel::BooleanOperation::Subtract};
    std::vector<kernel::HistoryOperation> operations{stock,source,copy,last};kernel::OcctKernel warm;
    auto result=warm.evaluate_history(operations);close(result.back().volume,7280);
    const auto verify=[&](bool expect_prefix=false) {
        std::vector<kernel::BodyResult> next;
        {HistoryTrace trace;next=warm.evaluate_history_incremental(operations,result);
            if(expect_prefix)require(trace.log.str().find("operations=4 reused=3 calculated=1 copy_sources=1")!=std::string::npos,
                "A final edit recalculated the unchanged copy/source history");}
        kernel::OcctKernel fresh;
        const auto expected=fresh.evaluate_history(operations);
        require(next.size()==expected.size(),"Incremental copy lost a history boundary");
        for(std::size_t i=0;i<next.size();++i)compare_calculation(next[i],expected[i]);
        result=next;
    };
    std::get<kernel::ExtrusionRequest>(operations.back().primitive).direction.z=19;verify(true);
    // Restore operands from live cache after a native packet round trip.
    for(auto& boundary:result)boundary=document::load_body_result(document::serialize_body_result(boundary));
    std::get<kernel::ExtrusionRequest>(operations.back().primitive).direction.z=18;verify(true);
    for(const double extent:{17.,16.,15.,14.,13.,12.,11.,10.,9.,8.}) {
        std::get<kernel::ExtrusionRequest>(operations.back().primitive).direction.z=extent;verify(true);
    }
    // Changed source, Through All input and copy transform/count invalidate reuse.
    std::get<kernel::ExtrusionRequest>(operations[1].primitive).direction.z=2;verify();
    std::get<kernel::ExtrusionRequest>(operations[0].primitive).direction.z=24;verify();
    operations[2].feature_copy->pattern.linear[0].spacing=6;verify();
    operations[2].feature_copy->pattern.count=3;operations[2].feature_copy->pattern.linear[0].count=3;verify();
    operations[2].feature_copy->combination=kernel::BodyCombination::Mirror;
    operations[2].feature_copy->mirror_plane={{10,0,0},{1,0,0}};verify();
    auto& limited=std::get<kernel::ExtrusionRequest>(operations[1].primitive);
    limited.extent=kernel::ExtrusionRequest::Extent::UpToPlane;limited.target_is_datum=true;
    limited.target_face={"cache-limit","plane",{}};
    limited.target_plane_origin={0,0,12};verify();
    limited.target_plane_origin.z=14;verify();
    std::get<kernel::ExtrusionRequest>(operations.back().primitive).direction.z=17;verify();
    kernel::OcctKernel cold;const auto rebuilt=cold.evaluate_history_incremental(operations,result);
    compare_calculation(rebuilt.back(),result.back());
    // A separate Body requesting one feature must receive that operand, not stock.
    for(auto& operation:operations)operation.body.id="cache-main";
    auto external=copy;external.owner_id="cache-external";external.feature_copy.reset();external.operation=kernel::BooleanOperation::Add;
    external.body.id="cache-copy-body";external.body.source_id="cache-main";
    external.body.source_feature_id=source.owner_id;external.body.combination=kernel::BodyCombination::Pattern;
    external.body.pattern.count=2;external.body.pattern.linear[0].count=2;external.body.pattern.linear[0].spacing=30;operations.push_back(external);
    result=warm.evaluate_history(operations);
    std::get<kernel::ExtrusionRequest>(operations[3].primitive).direction.z=16;verify();
    close(result.back().body_outputs.at("cache-copy-body")->volume,256);
}
static void copied_construction_axes() {
    for(const bool circular:{false,true})for(const bool extra:{false,true}) {
        kernel::OcctKernel engine;
        auto profile=static_cast<kernel::ExtrusionRequest>(test::CircularExtrusion{2,8});
        std::get<kernel::ExtrusionRequest::CircleProfile>(profile.outer_profile).center={12,0,0};
        profile.centerlines.origin_enabled=profile.centerlines.centroid_enabled=extra;
        profile.centerlines.origin={12,0,0};profile.centerlines.profile_id="profile";profile.centerlines.origin_id="origin";
        kernel::HistoryOperation source{"axis-source",profile};
        kernel::HistoryOperation copy;copy.owner_id="axis-pattern";
        kernel::BodyHistoryScope scope;scope.source_feature_id=source.owner_id;
        scope.combination=kernel::BodyCombination::Pattern;
        scope.pattern.circular=circular;scope.pattern.count=3;
        scope.pattern.angle_degrees=90;scope.pattern.full_circle=false;
        scope.pattern.linear[0].count=3;scope.pattern.linear[0].spacing=10;
        copy.feature_copy=scope;
        std::vector<kernel::HistoryOperation> operations{source,copy};
        const auto result=engine.evaluate_history(operations);
        const auto source_axes=std::ranges::count_if(result.back().mesh.original_references.axes,
            [](const auto& a){return a.reference.owner_id=="axis-source";});
        require(source_axes>0,"Source construction fixture has no axes");
        const auto verify=[&](const kernel::BodyResult& body) {
            const auto& axes=body.mesh.original_references.axes;
            require(std::ranges::count_if(axes,[](const auto& a){return a.reference.owner_id=="axis-source";})==source_axes,
                "Pattern changed the original axis");
            require(std::ranges::count_if(axes,[](const auto& a){return a.reference.owner_id=="axis-pattern";})==2*source_axes,
                "Pattern omitted or duplicated copied axes");
            require(std::ranges::count_if(body.mesh.axes,[](const auto& a){return a.reference.owner_id=="axis-pattern";})==2*source_axes,
                "Pattern copied its axes only as hidden references instead of normal View geometry");
            for(unsigned index=1;index<3;++index) {
                const auto expected=kernel::pattern_point({12,0,4},scope.pattern,index);
                const auto found=std::ranges::find_if(axes,[&](const auto& a){
                    return a.reference.owner_id==copy.owner_id &&
                        a.reference.semantic_key.starts_with("pattern:"+kernel::pattern_copy_id(scope.pattern,index)+":")&&
                        a.reference.semantic_key.ends_with("axis:primary");});
                require(found!=axes.end(),"Pattern axis lost its copy identity");
                close(found->point.x,expected.x);close(found->point.y,expected.y);close(found->point.z,expected.z);
                close(found->direction.z,1);
                close(kernel::axis_display_length(*found),found->display_length);
            }
            for(const auto& point:body.mesh.original_references.points)if(point.reference.owner_id==copy.owner_id) {
                const auto parent=kernel::axis_endpoint_parent_key(point.reference.semantic_key);
                if(!parent.empty())require(std::ranges::any_of(axes,[&](const auto& a){return a.reference.owner_id==copy.owner_id&&a.reference.semantic_key==parent;}),
                    "Copied endpoint lost its parent axis identity");
                if(!parent.empty())require(std::ranges::any_of(body.mesh.points,[&](const auto& shown){return shown.reference==point.reference&&shown.display_owner_id==copy.owner_id;}),
                    "Pattern copied an axis endpoint only as a hidden reference");
            }
            const auto source_edges=std::ranges::count_if(body.mesh.original_references.edges,[](const auto& e){return e.construction&&e.reference.owner_id=="axis-source";});
            const auto copied_edges=std::ranges::count_if(body.mesh.original_references.edges,[](const auto& e){return e.construction&&e.reference.owner_id=="axis-pattern";});
            require(copied_edges==2*source_edges,"Pattern lost enabled origin/centroid centerlines");
            require(std::ranges::count_if(body.mesh.edges,[](const auto& e){return e.construction&&e.reference.owner_id=="axis-pattern";})==copied_edges,
                "Pattern copied a centerline only as a hidden reference");
        };
        verify(result.back());
        verify(document::load_body_result(document::serialize_body_result(result.back())));
        kernel::OcctKernel cold;verify(cold.evaluate_history(operations).back());
        auto toggled=operations;
        auto& settings=std::get<kernel::ExtrusionRequest>(toggled.front().primitive).centerlines;
        settings.origin_enabled=settings.centroid_enabled=!extra;
        kernel::OcctKernel fresh;
        compare_calculation(engine.evaluate_history_incremental(toggled,result).back(),fresh.evaluate_history(toggled).back());
        // A copy of a copy must retain the construction packet as its source.
        auto nested=copy;nested.owner_id="nested-pattern";
        nested.feature_copy->source_feature_id=copy.owner_id;
        nested.feature_copy->pattern.circular=false;
        nested.feature_copy->pattern.linear[0].spacing=60;
        operations.push_back(nested);
        const auto chained=engine.evaluate_history(operations).back();
        require(std::ranges::count_if(chained.mesh.original_references.axes,[](const auto& a){return a.reference.owner_id=="nested-pattern";})==4*source_axes,
            "Nested Pattern dropped construction axes");
    }
    {
        kernel::RevolutionRequest revolution;
        revolution.axis_direction={0,0,1};
        revolution.profile_normal={0,1,0};
        revolution.profile_region_id="revolution-region";
        revolution.outer_profile=kernel::ExtrusionRequest::CircleProfile{{12,0,0},2};
        revolution.outer_edge_source_ids={"revolution-circle"};
        kernel::FeatureGroupRequest feature;
        feature.children.emplace_back(revolution);
        kernel::HistoryOperation source{"group-revolution-axis",feature};
        kernel::HistoryOperation copy;copy.owner_id="group-revolution-pattern";
        kernel::BodyHistoryScope scope;scope.source_feature_id=source.owner_id;
        scope.combination=kernel::BodyCombination::Pattern;
        scope.pattern.count=3;scope.pattern.linear[0].count=3;
        scope.pattern.linear[0].spacing=10;copy.feature_copy=scope;
        const std::vector<kernel::HistoryOperation> operations{source,copy};
        kernel::OcctKernel engine;
        const auto verify=[&](const kernel::BodyResult& body) {
            const auto& axes=body.mesh.original_references.axes;
            require(std::ranges::count_if(axes,[](const auto& axis) {
                return axis.reference.owner_id=="group-revolution-axis"&&
                    axis.reference.semantic_key=="axis:primary";
            })==1,"Feature group lost its Revolution axis");
            require(std::ranges::count_if(axes,[](const auto& axis) {
                return axis.reference.owner_id=="group-revolution-pattern"&&
                    axis.reference.semantic_key.ends_with("axis:primary");
            })==2,"Pattern omitted or duplicated a Feature Revolution axis");
            for(unsigned index=1;index<3;++index) {
                const auto expected=kernel::pattern_point({0,0,0},
                    scope.pattern,index);
                const auto found=std::ranges::find_if(axes,[&](const auto& axis) {
                    return axis.reference.owner_id==copy.owner_id&&
                        axis.reference.semantic_key.starts_with("pattern:"+
                            kernel::pattern_copy_id(scope.pattern,index)+":")&&
                        axis.reference.semantic_key.ends_with("axis:primary");
                });
                require(found!=axes.end(),
                    "Patterned Feature Revolution axis lost its copy identity");
                close(found->point.x,expected.x);close(found->point.y,expected.y);
                close(found->point.z,expected.z);close(found->direction.z,1);
            }
        };
        const auto result=engine.evaluate_history(operations);
        verify(result.back());
        verify(document::load_body_result(
            document::serialize_body_result(result.back())));
        kernel::OcctKernel cold;verify(cold.evaluate_history(operations).back());
    }
    std::cout<<"Linear/circular and nested Pattern construction axes passed\n";
}
static void mirrored_construction_axes() {
    kernel::OcctKernel engine;
    auto profile=static_cast<kernel::ExtrusionRequest>(test::CircularExtrusion{2,8});
    std::get<kernel::ExtrusionRequest::CircleProfile>(profile.outer_profile).center={12,0,0};
    profile.centerlines.origin_enabled=profile.centerlines.centroid_enabled=true;
    profile.centerlines.origin={12,0,0};profile.centerlines.profile_id="profile";profile.centerlines.origin_id="origin";
    kernel::HistoryOperation source{"mirror-axis-source",profile};
    kernel::HistoryOperation copy;copy.owner_id="axis-mirror";
    kernel::BodyHistoryScope scope;scope.source_feature_id=source.owner_id;
    scope.combination=kernel::BodyCombination::Mirror;scope.mirror_plane={{5,0,0},{1,0,0}};
    copy.feature_copy=scope;
    const std::vector<kernel::HistoryOperation> operations{source,copy};
    const auto verify=[&](const kernel::BodyResult& body) {
        const auto& references=body.mesh.original_references;
        const auto source_axes=std::ranges::count_if(references.axes,[](const auto& axis) {
            return axis.reference.owner_id=="mirror-axis-source";
        });
        require(source_axes>0,"Mirror axis fixture has no source axes");
        require(std::ranges::count_if(references.axes,[](const auto& axis) {
            return axis.reference.owner_id=="axis-mirror";
        })==source_axes,"Mirror omitted or duplicated copied axes");
        require(std::ranges::count_if(body.mesh.axes,[](const auto& axis) {
            return axis.reference.owner_id=="axis-mirror";
        })==source_axes,"Mirror copied its axes only as hidden references instead of normal View geometry");
        const auto source_cylinders=std::ranges::count_if(
            references.triangle_references,[](const auto& face) {
                return face.owner_id=="mirror-axis-source"&&face.surface&&
                    face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;
            });
        require(source_cylinders>0,"Mirror axis fixture has no analytic cylindrical face");
        require(std::ranges::count_if(references.triangle_references,[](const auto& face) {
            return face.owner_id=="axis-mirror"&&face.surface&&
                face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;
        })==source_cylinders,"Mirror omitted or duplicated analytic cylinder axes");
        for(const auto& face:references.triangle_references)
            if(face.owner_id=="axis-mirror"&&face.surface&&
                    face.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder) {
                const auto parent=kernel::mirror_parent_reference(
                    face.semantic_key);
                require(parent&&parent->owner_id=="mirror-axis-source",
                    "Mirrored cylinder lost its source face identity");
                const auto source=std::ranges::find_if(
                    references.triangle_references,[&](const auto& candidate) {
                        return candidate.owner_id==parent->owner_id&&
                            candidate.semantic_key==parent->semantic_key&&
                            candidate.instance_path==parent->instance_path;
                    });
                require(source!=references.triangle_references.end()&&
                    source->surface&&document::placement_surface_has_axis(
                        *source->surface),
                    "Mirrored cylinder has no usable source axis");
                const auto expected_origin=kernel::mirrored_point(
                    source->surface->origin,scope.mirror_plane);
                const auto expected_axis=kernel::mirrored_vector(
                    source->surface->axis,scope.mirror_plane);
                close(face.surface->origin.x,expected_origin.x);
                close(face.surface->origin.y,expected_origin.y);
                close(face.surface->origin.z,expected_origin.z);
                const double parallel=face.surface->axis.x*expected_axis.x+
                    face.surface->axis.y*expected_axis.y+
                    face.surface->axis.z*expected_axis.z;
                close(std::abs(parallel),1.0);
                document::ConstructionReference reference{{},face.owner_id,
                    face.semantic_key};
                reference.use_axis=true;
                document::Placement placement;
                placement.references={reference};
                require(document::resolve_placement(placement,references),
                    "Mirrored analytic cylinder cannot be reused as an axis reference");
                const kernel::Vec3 solved{placement.x,placement.y,placement.z};
                const kernel::Vec3 delta{solved.x-face.surface->origin.x,
                    solved.y-face.surface->origin.y,
                    solved.z-face.surface->origin.z};
                const auto& axis=face.surface->axis;
                const double along=delta.x*axis.x+delta.y*axis.y+
                    delta.z*axis.z;
                const kernel::Vec3 radial{delta.x-along*axis.x,
                    delta.y-along*axis.y,delta.z-along*axis.z};
                close(radial.x,0);close(radial.y,0);close(radial.z,0);
            }
        const auto mirrored_plane=std::ranges::find_if(
            references.triangle_references,[](const auto& face) {
                return face.owner_id=="axis-mirror"&&face.surface&&
                    face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            });
        require(mirrored_plane!=references.triangle_references.end(),
            "Mirror omitted the selectable planar faces of its solid");
        const auto plane_parent=kernel::mirror_parent_reference(
            mirrored_plane->semantic_key);
        require(plane_parent&&plane_parent->owner_id=="mirror-axis-source",
            "Mirrored planar face lost its source identity");
        document::ConstructionReference face_reference{{},
            mirrored_plane->owner_id,mirrored_plane->semantic_key};
        face_reference.supports_offset=true;
        document::Placement face_placement;
        face_placement.references={face_reference};
        require(document::resolve_placement(face_placement,references),
            "A mirrored solid face cannot be reused as a downstream reference");
        const kernel::Vec3 placed{face_placement.x,face_placement.y,
            face_placement.z};
        const auto projected=document::project_placement_surface(
            *mirrored_plane->surface,placed);
        require(projected.has_value(),
            "Mirrored planar face lost its exact analytic support");
        close(placed.x,projected->point.x);close(placed.y,projected->point.y);
        close(placed.z,projected->point.z);
        for(const auto& axis:references.axes)if(axis.reference.owner_id=="axis-mirror") {
            const auto parent=kernel::mirror_parent_reference(axis.reference.semantic_key);
            require(parent&&parent->owner_id=="mirror-axis-source","Mirror axis lost its source identity");
            const auto original=std::ranges::find_if(references.axes,[&](const auto& candidate) {
                return candidate.reference.owner_id==parent->owner_id&&
                    candidate.reference.semantic_key==parent->semantic_key&&
                    candidate.reference.instance_path==parent->instance_path;
            });
            require(original!=references.axes.end(),"Mirror axis source is missing");
            const auto point=kernel::mirrored_point(original->point,scope.mirror_plane);
            const auto direction=kernel::mirrored_vector(original->direction,scope.mirror_plane);
            close(axis.point.x,point.x);close(axis.point.y,point.y);close(axis.point.z,point.z);
            close(axis.direction.x,direction.x);close(axis.direction.y,direction.y);close(axis.direction.z,direction.z);
        }
        for(const auto& point:references.points)if(point.reference.owner_id==copy.owner_id&&
                !kernel::axis_endpoint_parent_key(point.reference.semantic_key).empty())
            require(std::ranges::any_of(body.mesh.points,[&](const auto& shown){return shown.reference==point.reference&&shown.display_owner_id==copy.owner_id;}),
                "Mirror copied an axis endpoint only as a hidden reference");
    };
    const auto calculated_history=engine.evaluate_history(operations);
    const auto& calculated=calculated_history.back();verify(calculated);
    verify(document::load_body_result(document::serialize_body_result(calculated)));
    kernel::OcctKernel cold;verify(cold.evaluate_history(operations).back());
    auto changed=operations;
    auto& changed_profile=std::get<kernel::ExtrusionRequest>(changed.front().primitive);
    std::get<kernel::ExtrusionRequest::CircleProfile>(changed_profile.outer_profile).center.x=14;
    changed_profile.centerlines.origin.x=14;
    const auto incremental=engine.evaluate_history_incremental(changed,calculated_history);
    kernel::OcctKernel fresh;
    const auto expected=fresh.evaluate_history(changed);
    compare_calculation(incremental.back(),expected.back());
    const auto moved_axis=std::ranges::find_if(incremental.back().mesh.axes,[](const auto& axis) {
        return axis.reference.owner_id=="axis-mirror"&&axis.reference.semantic_key.ends_with("axis:primary");
    });
    require(moved_axis!=incremental.back().mesh.axes.end(),"Mirror lost its axis after the source changed");
    close(moved_axis->point.x,-4);
    std::cout<<"Mirror construction axes and endpoints passed\n";
}
static void derived_container_origins() {
    auto part=document::PartDocument::create_default();
    auto source=zima::test::rectangular_feature(part,{4,4,4});
    source.name="Origin source";source.placement.x=3;source.placement.y=4;
    source.placement.z=5;
    const auto copy=[](std::string name) {
        auto result=document::PartDocument::create_sketch_container();
        result.feature_kind=document::FeatureKind::DerivedCopy;
        result.name=std::move(name);return result;
    };
    auto pattern=copy("Pattern origins");pattern.placement.x=100;
    pattern.derived_copy.source_ids={source.id};
    pattern.derived_copy.reference={{},pattern.container_origin.id,
        "origin:axis:z"};
    pattern.derived_copy.pattern=kernel::PatternRequest{};
    pattern.derived_copy.pattern->count=3;
    pattern.derived_copy.pattern->linear[0].count=3;
    pattern.derived_copy.pattern->linear[0].spacing=10;

    auto nested=copy("Nested Pattern origins");nested.placement.x=200;
    nested.derived_copy.source_ids={pattern.id};
    nested.derived_copy.reference={{},nested.container_origin.id,
        "origin:axis:z"};
    nested.derived_copy.pattern=kernel::PatternRequest{};
    nested.derived_copy.pattern->count=2;
    nested.derived_copy.pattern->linear[0].count=2;
    nested.derived_copy.pattern->linear[0].spacing=100;

    auto mirror=copy("Mirror origins");
    mirror.derived_copy.source_ids={source.id};
    mirror.derived_copy.reference={{},mirror.container_origin.id,
        "origin:plane:yz"};
    mirror.derived_copy.resolved_plane={{0,0,0},{1,0,0}};

    part.history={source,pattern,nested,mirror};
    document::BodyHistoryGraph graph;
    static_cast<void>(graph.create_body("Derived origin Body"));
    for(const auto& feature:part.history)
        graph.insert({document::PartHistoryKind::Feature,feature.id});
    part.set_body_history(std::move(graph));

    const auto verify=[&](const document::PartDocument& value) {
        const auto geometry=value.history_origin_reference_geometry_before({});
        const auto points=[&](const std::string& owner) {
            std::vector<const kernel::ViewerPoint*> result;
            for(const auto& point:geometry.points)
                if(point.reference.owner_id==owner)result.push_back(&point);
            return result;
        };
        const auto generated=[&](const std::string& owner) {
            auto result=points(owner);
            std::erase_if(result,[](const auto* point) {
                return point->reference.semantic_key=="origin:point";
            });
            for(const auto* point:result) {
                std::string storage;
                require(kernel::construction_source_key(
                    point->reference.semantic_key,storage)=="origin:point",
                    "Derived Origin point lost its source semantic identity");
            }
            return result;
        };
        require(points(source.container_origin.id).size()==1,
            "Pattern changed the source container Origin");
        const auto patterned=generated(pattern.container_origin.id);
        require(points(pattern.container_origin.id).size()==3&&
            patterned.size()==2,
            "Pattern did not publish one Origin for every generated copy");
        for(unsigned index=1;index<3;++index) {
            const auto expected=kernel::pattern_point({3,4,5},
                *pattern.derived_copy.pattern,index);
            const auto found=std::ranges::find_if(patterned,[&](const auto* point) {
                return point->reference.semantic_key.starts_with("pattern:"+
                    kernel::pattern_copy_id(*pattern.derived_copy.pattern,index)+":");
            });
            require(found!=patterned.end(),
                "Pattern Origin lost its stable occurrence identity");
            close((*found)->position.x,expected.x);
            close((*found)->position.y,expected.y);
            close((*found)->position.z,expected.z);
        }
        const auto nested_points=generated(nested.container_origin.id);
        require(points(nested.container_origin.id).size()==3&&
            nested_points.size()==2,
            "Nested Pattern copied its definition Origin or lost source Origins");
        std::set<int> nested_x;
        for(const auto* point:nested_points)
            nested_x.insert(static_cast<int>(std::lround(point->position.x)));
        require(nested_x==std::set<int>{113,123},
            "Nested Pattern did not transform only generated source Origins");

        const auto mirrored=generated(mirror.container_origin.id);
        require(points(mirror.container_origin.id).size()==2&&
            mirrored.size()==1,
            "Mirror did not publish exactly one transformed source Origin");
        close(mirrored.front()->position.x,-3);
        close(mirrored.front()->position.y,4);
        close(mirrored.front()->position.z,5);
        const auto parent=kernel::mirror_parent_reference(
            mirrored.front()->reference.semantic_key);
        require(parent&&parent->owner_id==source.container_origin.id&&
            parent->semantic_key=="origin:point",
            "Mirror Origin lost its exact source identity");

        auto route_point=document::PartDocument::create_construction(
            document::ConstructionKind::Point);
        route_point.references.push_back({{},pattern.container_origin.id,
            patterned.front()->reference.semantic_key});
        require(document::resolve_construction(route_point,geometry),
            "3D Sweep Point cannot use a patterned Origin point");
        close(route_point.origin.x,patterned.front()->position.x);
        close(route_point.origin.y,patterned.front()->position.y);
        close(route_point.origin.z,patterned.front()->position.z);
    };
    verify(part);
    verify(document::PartDocument::from_serialized(part.serialized()));
    std::cout<<"Pattern/Mirror generated Origin references and native readback passed\n";
}
static void multiple_copy_sources() {
    kernel::HistoryOperation stock{"multi-stock",
        zima::test::ProfilePrism{20,20,10}};
    zima::test::ProfilePrism tab{3,2,10};
    tab.translation={20,0,0};
    kernel::HistoryOperation additive{"multi-add",tab,
        kernel::BooleanOperation::Add};
    zima::test::ProfilePrism hole{2,2,10};
    hole.translation={4,4,0};
    kernel::HistoryOperation subtractive{"multi-cut",hole,
        kernel::BooleanOperation::Subtract};

    kernel::HistoryOperation pattern;
    pattern.owner_id="multi-pattern";
    pattern.operation=kernel::BooleanOperation::Add;
    kernel::BodyHistoryScope pattern_scope;
    pattern_scope.combination=kernel::BodyCombination::Pattern;
    pattern_scope.pattern.count=2;
    pattern_scope.pattern.linear[0].count=2;
    pattern_scope.pattern.linear[0].spacing=5;
    pattern_scope.copy_sources={
        {{},additive.owner_id,kernel::BooleanOperation::Add},
        {{},subtractive.owner_id,kernel::BooleanOperation::Subtract}};
    pattern.feature_copy=pattern_scope;

    kernel::HistoryOperation nested;
    nested.owner_id="multi-nested-mirror";
    nested.operation=kernel::BooleanOperation::Add;
    kernel::BodyHistoryScope mirror_scope;
    mirror_scope.combination=kernel::BodyCombination::Mirror;
    mirror_scope.mirror_plane={{12,0,0},{1,0,0}};
    mirror_scope.copy_sources={
        {{},pattern.owner_id,kernel::BooleanOperation::Add}};
    nested.feature_copy=mirror_scope;

    kernel::OcctKernel engine;
    const auto calculated=engine.evaluate_history(
        {stock,additive,subtractive,pattern,nested});
    require(calculated.size()==5,
        "A multi-source copy lost a history boundary");
    close(calculated[2].volume,4020);
    close(calculated[3].volume,4040);
    close(calculated[4].volume,4060);
    const auto& references=calculated.back().mesh.original_references;
    require(std::ranges::any_of(references.triangle_references,
        [](const auto& reference) {
            return reference.owner_id=="multi-pattern"&&
                reference.semantic_key.starts_with("pattern:copy-");
        }),"Multi-source Pattern lost its copied topology identity");
    require(std::ranges::any_of(references.triangle_references,
        [](const auto& reference) {
            return reference.owner_id=="multi-nested-mirror"&&
                kernel::mirror_parent_reference(reference.semantic_key)
                    .has_value();
        }),"Nested Mirror lost the multi-source Pattern ancestry");

    document::DerivedCopyParameters parameters;
    parameters.source_ids={additive.owner_id,subtractive.owner_id};
    parameters.reference={{},"multi-pattern:origin","origin:axis:x"};
    parameters.resolved_plane={{},{1,0,0}};
    parameters.pattern=pattern_scope.pattern;
    const nlohmann::json persisted=parameters;
    require(persisted.get<document::DerivedCopyParameters>()==parameters,
        "Ordered multi-source Pattern parameters did not round-trip");
    auto duplicate=persisted;
    duplicate["source_ids"]={additive.owner_id,additive.owner_id};
    rejects([&] {
        static_cast<void>(
            duplicate.get<document::DerivedCopyParameters>());
    });
    std::cout<<"Multi-source Pattern/Mirror contracts passed\n";
}
static std::set<kernel::HistoryReferenceIdentity> unique_face_identities(
    const kernel::BodyResult& body);
static void edge_treatment_copies() {
    const kernel::HistoryOperation first_stock{"treatment-stock-a",
        zima::test::ProfilePrism{10,10,10}};
    zima::test::ProfilePrism second_box{10,10,10};
    second_box.translation.x=20;
    const kernel::HistoryOperation second_stock{"treatment-stock-b",
        second_box};
    kernel::OcctKernel engine;
    const auto untreated=engine.evaluate_history(
        {first_stock,second_stock}).back();
    const auto edge_at=[&](double x) {
        const auto found=std::ranges::find_if(
            untreated.mesh.original_references.edges,
            [&](const auto& edge) {
                if(edge.points.size()<2)return false;
                double low=1e100,high=-1e100;
                for(const auto& point:edge.points) {
                    if(std::abs(point.x-x)>1e-7||
                            std::abs(point.y)>1e-7)return false;
                    low=std::min(low,point.z);high=std::max(high,point.z);
                }
                return low<1e-7&&high>10-1e-7;
            });
        require(found!=untreated.mesh.original_references.edges.end(),
            "Treatment-copy fixture edge is missing");
        return found->reference;
    };
    const auto source_edge=edge_at(0);
    for(const bool fillet:{true,false}) {
        const std::string source_id=fillet?"copy-fillet":"copy-chamfer";
        const auto treatment=[&](std::string id,
                std::vector<kernel::EdgeReference> edges) {
            kernel::HistoryOperation result;result.owner_id=std::move(id);
            if(fillet)result.primitive=kernel::FilletRequest{
                std::move(edges),1.};
            else result.primitive=kernel::ChamferRequest{
                std::move(edges),1.};
            return result;
        };
        const auto source=treatment(source_id,{source_edge});
        for(const bool pattern:{false,true}) {
            const auto target_edge=edge_at(pattern?20:30);
            const auto direct=treatment("direct-treatment",
                {source_edge,target_edge});
            const auto expected=engine.evaluate_history(
                {first_stock,second_stock,direct}).back();
            kernel::HistoryOperation copy;copy.owner_id=pattern?
                "treatment-pattern":"treatment-mirror";
            kernel::BodyHistoryScope scope;scope.source_feature_id=source_id;
            scope.combination=pattern?kernel::BodyCombination::Pattern:
                kernel::BodyCombination::Mirror;
            if(pattern) {
                scope.pattern.count=2;
                scope.pattern.linear[0].count=2;
                scope.pattern.linear[0].spacing=20;
            } else scope.mirror_plane={{15,0,0},{1,0,0}};
            copy.feature_copy=scope;
            const std::vector<kernel::HistoryOperation> history{
                first_stock,second_stock,source,copy};
            const auto calculated=engine.evaluate_history(history);
            close(calculated.back().volume,expected.volume);
            require(std::ranges::any_of(
                calculated.back().mesh.original_references.
                    triangle_references,
                [&](const auto& reference) {
                    return reference.owner_id==copy.owner_id&&
                        (pattern?reference.semantic_key.starts_with(
                            "pattern:copy-"):
                            kernel::mirror_parent_reference(
                                reference.semantic_key).has_value());
                }),"Copied edge treatment lost its topology ancestry");
            const auto restored=document::load_body_result(
                document::serialize_body_result(calculated.back()));
            require(unique_face_identities(restored)==
                    unique_face_identities(calculated.back()),
                "Copied edge-treatment identities changed after native readback");
            auto changed=history;
            if(fillet)
                std::get<kernel::FilletRequest>(
                    changed[2].primitive).radius_start=0.75;
            else
                std::get<kernel::ChamferRequest>(
                    changed[2].primitive).distance_a=0.75;
            const auto incremental=engine.evaluate_history_incremental(
                changed,calculated);
            kernel::OcctKernel cold;
            const auto rebuilt=cold.evaluate_history(changed).back();
            close(incremental.back().volume,rebuilt.volume);
            close(incremental.back().surface_area,rebuilt.surface_area);
            require(unique_face_identities(incremental.back())==
                    unique_face_identities(rebuilt),
                "Incremental treatment copy changed copied identities");
        }
    }
    std::cout<<"Fillet/Chamfer Pattern/Mirror material and identity contracts passed\n";
}
static std::set<kernel::HistoryReferenceIdentity> unique_face_identities(
        const kernel::BodyResult& body) {
    std::set<kernel::HistoryReferenceIdentity> result;
    for(const auto& face:body.mesh.original_references.triangle_references)
        if(face.valid())result.emplace(face.owner_id,face.semantic_key,
            face.instance_path);
    return result;
}
static void parallel_copy_identity_matrix() {
    document::BodyHistoryGraph graph;
    const auto source_body=graph.create_body("Parallel copy source");
    const std::string source_feature="parallel-copy-source-feature";
    graph.insert({document::PartHistoryKind::Feature,source_feature});
    const auto add_copy=[&](std::string id,bool pattern,double station) {
        document::BodyHistory copy;copy.scope.id=std::move(id);
        copy.name=pattern?"Parallel Pattern":"Parallel Mirror";
        copy.derived_copy=document::DerivedCopyParameters{};
        copy.derived_copy->source_ids={source_body};
        copy.derived_copy->resolved_plane={{station,0,0},{1,0,0}};
        if(pattern) {
            kernel::PatternRequest request;
            request.count=3;request.linear[0].count=3;
            request.linear[0].spacing=std::abs(station);
            request.linear[0].direction={station>0?1.:-1.,0,0};
            copy.derived_copy->pattern=request;
        }
        return graph.create_derived_copy(std::move(copy));
    };
    const auto mirror_a=add_copy("parallel-mirror-a",false,20);
    const auto mirror_b=add_copy("parallel-mirror-b",false,40);
    const auto pattern_a=add_copy("parallel-pattern-a",true,25);
    const auto pattern_b=add_copy("parallel-pattern-b",true,-35);
    const std::array copy_ids{mirror_a,mirror_b,pattern_a,pattern_b};
    require(document::BodyHistoryGraph::from_serialized(graph.serialized())==
            graph,"Parallel copy Body identities did not round-trip");

    kernel::OcctKernel engine;
    const auto calculate=[&](double length) {
        return engine.evaluate_history(graph.compile(
            [&](const document::PartHistoryEntry& entry)
                    ->std::optional<kernel::HistoryOperation> {
                if(entry.id!=source_feature)return std::nullopt;
                return kernel::HistoryOperation{entry.id,box(length)};
            })).back();
    };
    const auto calculated=calculate(6);
    require(calculated.body_outputs.size()==5&&
            calculated.body_outputs.contains(source_body)&&
            std::ranges::all_of(copy_ids,[&](const auto& id) {
                return calculated.body_outputs.contains(id);
            }),"Parallel Mirror/Pattern bodies do not have independent output identities");
    const auto& source=calculated.body_outputs.at(source_body).get();
    const auto source_faces=unique_face_identities(source).size();
    require(source_faces>0,"Parallel copy source has no selectable faces");

    std::set<kernel::HistoryReferenceIdentity> all_copy_faces;
    std::map<std::string,std::set<std::string>> semantic_keys;
    kernel::ViewerReferenceGeometry combined;
    const auto append=[&](const kernel::ViewerReferenceGeometry& geometry) {
        combined.triangle_references.insert(
            combined.triangle_references.end(),
            geometry.triangle_references.begin(),
            geometry.triangle_references.end());
        combined.edges.insert(combined.edges.end(),geometry.edges.begin(),
            geometry.edges.end());
        combined.points.insert(combined.points.end(),geometry.points.begin(),
            geometry.points.end());
        combined.axes.insert(combined.axes.end(),geometry.axes.begin(),
            geometry.axes.end());
    };
    for(const auto& id:copy_ids) {
        const auto& output=calculated.body_outputs.at(id).get();
        append(output.mesh.original_references);
        const auto faces=unique_face_identities(output);
        require(faces.size()==(id==mirror_a||id==mirror_b?
                    source_faces:2*source_faces),
            "Parallel Mirror/Pattern lost or merged a copied face identity");
        for(const auto& identity:faces) {
            require(std::get<0>(identity)==id,
                "Parallel copy face is owned by another copy command");
            require(all_copy_faces.insert(identity).second,
                "Parallel copy commands share one complete face identity");
            semantic_keys[id].insert(std::get<1>(identity));
        }
        if(id==pattern_a||id==pattern_b) {
            const auto& request=*graph.find(id)->derived_copy->pattern;
            for(unsigned index=1;index<3;++index) {
                const auto prefix="pattern:"+
                    kernel::pattern_copy_id(request,index)+":";
                require(std::ranges::count_if(faces,[&](const auto& identity) {
                    return std::get<1>(identity).starts_with(prefix);
                })==source_faces,
                    "One Pattern occurrence lost its independent face identities");
            }
        }
    }
    require(semantic_keys.at(mirror_a)==semantic_keys.at(mirror_b),
        "Equivalent Mirrors changed source topology ancestry instead of only ownership");
    require(semantic_keys.at(pattern_a)==semantic_keys.at(pattern_b),
        "Equivalent Pattern layouts changed source topology ancestry instead of only ownership");

    for(const auto& id:copy_ids) {
        const auto& faces=calculated.body_outputs.at(id)->mesh.
            original_references.triangle_references;
        const auto face=std::ranges::find_if(faces,[](const auto& value) {
            return value.valid()&&value.surface&&
                value.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
        });
        require(face!=faces.end(),
            "Parallel copy has no planar face for downstream binding");
        require(std::ranges::count_if(combined.triangle_references,
                [&](const auto& candidate) {
                    return candidate.owner_id==face->owner_id&&
                        candidate.semantic_key==face->semantic_key&&
                        candidate.instance_path==face->instance_path;
                })>0,"Downstream face identity is absent from its copy object");
        document::ConstructionReference reference{{},face->owner_id,
            face->semantic_key};reference.supports_offset=true;
        document::Placement placement;placement.references={reference};
        require(document::resolve_placement(placement,combined),
            "A face of one parallel copy cannot be used as a downstream reference");
        const auto projected=document::project_placement_surface(*face->surface,
            {placement.x,placement.y,placement.z});
        require(projected.has_value(),
            "A downstream copy reference lost its exact surface support");
        close(placement.x,projected->point.x);
        close(placement.y,projected->point.y);
        close(placement.z,projected->point.z);
    }

    const auto restored=document::load_body_result(
        document::serialize_body_result(calculated));
    for(const auto& id:copy_ids)
        require(unique_face_identities(restored.body_outputs.at(id).get())==
                unique_face_identities(calculated.body_outputs.at(id).get()),
            "Parallel copy face identities changed after native result readback");
    const auto regenerated=calculate(9);
    for(const auto& id:copy_ids)
        require(unique_face_identities(regenerated.body_outputs.at(id).get())==
                unique_face_identities(calculated.body_outputs.at(id).get()),
            "Changing source geometry renumbered a parallel copy face identity");
    std::cout<<"Parallel Mirror/Pattern body, occurrence and face identities passed\n";
}
static void parallel_feature_copy_identity_matrix() {
    const auto operations=[&](double length) {
        kernel::HistoryOperation source{"parallel-feature-source",box(length)};
        const auto mirror=[&](std::string id,kernel::MirrorPlane plane) {
            kernel::HistoryOperation copy;copy.owner_id=std::move(id);
            copy.operation=kernel::BooleanOperation::Add;
            kernel::BodyHistoryScope scope;
            scope.source_feature_id=source.owner_id;
            scope.combination=kernel::BodyCombination::Mirror;
            scope.mirror_plane=plane;copy.feature_copy=scope;return copy;
        };
        const auto pattern=[&](std::string id,kernel::Vec3 direction,
                double spacing) {
            kernel::HistoryOperation copy;copy.owner_id=std::move(id);
            copy.operation=kernel::BooleanOperation::Add;
            kernel::BodyHistoryScope scope;
            scope.source_feature_id=source.owner_id;
            scope.combination=kernel::BodyCombination::Pattern;
            scope.pattern.count=3;scope.pattern.linear[0].count=3;
            scope.pattern.linear[0].direction=direction;
            scope.pattern.linear[0].spacing=spacing;
            copy.feature_copy=scope;return copy;
        };
        return std::vector<kernel::HistoryOperation>{source,
            mirror("parallel-feature-mirror-a",{{20,0,0},{1,0,0}}),
            mirror("parallel-feature-mirror-b",{{0,20,0},{0,1,0}}),
            pattern("parallel-feature-pattern-a",{1,0,0},50),
            pattern("parallel-feature-pattern-b",{0,1,0},50)};
    };
    const std::array<std::string,4> copy_ids{
        "parallel-feature-mirror-a","parallel-feature-mirror-b",
        "parallel-feature-pattern-a","parallel-feature-pattern-b"};
    kernel::OcctKernel engine;
    const auto calculated=engine.evaluate_history(operations(6)).back();
    const auto owner_faces=[&](const kernel::BodyResult& body,
            const std::string& owner) {
        auto identities=unique_face_identities(body);
        std::erase_if(identities,[&](const auto& identity) {
            return std::get<0>(identity)!=owner;
        });
        return identities;
    };
    const auto source_faces=owner_faces(calculated,
        "parallel-feature-source").size();
    require(source_faces>0,
        "Parallel in-Body copy source has no selectable faces");
    std::set<kernel::HistoryReferenceIdentity> all_copy_faces;
    for(const auto& id:copy_ids) {
        const auto faces=owner_faces(calculated,id);
        const bool pattern=id.find("pattern")!=std::string::npos;
        require(faces.size()==(pattern?2*source_faces:source_faces),
            "Parallel in-Body copy lost or merged an authored face identity");
        for(const auto& identity:faces)
            require(all_copy_faces.insert(identity).second,
                "Parallel in-Body copies share one complete face identity");
        const auto face=std::ranges::find_if(
            calculated.mesh.original_references.triangle_references,
            [&](const auto& value) {
                return value.owner_id==id&&value.surface&&
                    value.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            });
        require(face!=calculated.mesh.original_references.
                triangle_references.end(),
            "Parallel in-Body copy has no face for downstream binding");
        document::ConstructionReference reference{{},face->owner_id,
            face->semantic_key};reference.supports_offset=true;
        document::Placement placement;placement.references={reference};
        require(document::resolve_placement(placement,
                calculated.mesh.original_references),
            "A parallel in-Body copy face cannot drive a later feature");
    }
    const auto restored=document::load_body_result(
        document::serialize_body_result(calculated));
    for(const auto& id:copy_ids)
        require(owner_faces(restored,id)==owner_faces(calculated,id),
            "Parallel in-Body copy identities changed after native readback");
    const auto regenerated=engine.evaluate_history(operations(9)).back();
    for(const auto& id:copy_ids)
        require(owner_faces(regenerated,id)==owner_faces(calculated,id),
            "A source edit renumbered parallel in-Body copy identities");
    std::cout<<"Parallel in-Body Mirror/Pattern face identities passed\n";
}
#include "pattern_exclusion_contract.inc"
int main(int argc,char** argv){try{
    pattern_exclusion_contract();
    if(argc==2&&std::string_view(argv[1])=="--exclusions")return 0;
    copied_construction_axes();
    incremental_copy_sources();
    mirrored_construction_axes();
    derived_container_origins();
    multiple_copy_sources();
    edge_treatment_copies();
    parallel_copy_identity_matrix();
    parallel_feature_copy_identity_matrix();
    kernel::HistoryOperation zero;zero.owner_id="signed-zero";zero.body.id="body";zero.primitive=zima::test::rectangular_request();
    auto signed_zero=zero;signed_zero.body.translation.y=-0.0;
    // Profile direction carries modeling intent; test only placement zero here.
    require(kernel::history_fingerprint({zero},1)==kernel::history_fingerprint({signed_zero},1),
        "Geometrically identical signed zeros must have the same cache identity");
    kernel::HistoryOperation directed;directed.owner_id="directed";
    kernel::ExtrusionRequest extrusion;extrusion.wall=kernel::ProfileWall{};
    directed.primitive=extrusion;auto opposite=directed;
    std::get<kernel::ExtrusionRequest>(opposite.primitive).wall->first_offset=-0.0;
    require(kernel::history_fingerprint({directed},1)!=kernel::history_fingerprint({opposite},1),
        "Authored offset signed zero must retain its cache identity");
    directed.body.id="pattern";directed.body.combination=kernel::BodyCombination::Pattern;
    directed.body.pattern.linear[0].direction={1,0,0};opposite=directed;
    opposite.body.pattern.linear[0].direction={-1,0,0};
    require(kernel::history_fingerprint({directed},1)!=kernel::history_fingerprint({opposite},1),
        "Opposite Pattern directions must retain distinct cache identities");
    kernel::OcctKernel kernel;
    const auto source=kernel.evaluate_history({{"box",box(3)}}).back();
    for(auto plane:{kernel::MirrorPlane{{0,0,0},{1,0,0}},kernel::MirrorPlane{{3,-2,5},{1,2,3}},kernel::MirrorPlane{{4,0,0},{0,1,0}}}) {
        const auto result=kernel.mirror_body(source,plane,"mirror");close(result.volume,source.volume);close(result.surface_area,source.surface_area);
        close(kernel.compound_bodies({{result,{},{}}}).volume,source.volume);
        const auto twice=kernel.mirror_body(kernel.mirror_body(source,plane),plane);
        require(twice.mesh.vertices.size()==source.mesh.vertices.size(),"Reflection changed tessellation identity");
        for(std::size_t i=0;i<source.mesh.vertices.size();++i){const auto a=source.mesh.vertices[i],b=twice.mesh.vertices[i];close(a.x,b.x);close(a.y,b.y);close(a.z,b.z);}
        require(result.mesh.triangles[1]==source.mesh.triangles[2],"Mirror did not reverse winding");
        for(const auto& ref:result.mesh.original_references.triangle_references)if(ref.valid()){
            require(ref.owner_id=="mirror","Mirror reused the original body owner");
            const auto parent=kernel::mirror_parent_reference(ref.semantic_key);require(parent&&parent->owner_id=="box","Mirror lost its persisted topology parent");}
    }
    document::BodyHistoryGraph graph;const auto source_id=graph.create_body("Zdroj");graph.insert({document::PartHistoryKind::Feature,"box"});
    document::BodyHistory body;body.name="Zrcadlo";body.scope.id="mirror-body";body.derived_copy=document::DerivedCopyParameters{{source_id},{{},"mirror-body:origin","origin:plane:yz"}};
    body.scope.placement.x=2;document::PartDocument::resolve_copy_reference(*body.derived_copy,body.scope.id,body.scope.placement,{});close(body.derived_copy->resolved_plane.point.x,2);
    const auto mirrored_id=graph.create_derived_copy(body);
    const auto compile=[&](double length){return graph.compile([&](const auto& e)->std::optional<kernel::HistoryOperation>{return kernel::HistoryOperation{e.id,box(length)};});};
    auto result=kernel.evaluate_history(compile(3));close(result.back().volume,210);
    close(result.back().body_outputs.at(mirrored_id)->volume,105);
    result=kernel.evaluate_history_incremental(compile(6),result);close(result.back().body_outputs.at(mirrored_id)->volume,210);
    require(graph.available_before(graph.order().size()).size()==2,"Mirror consumed its source");
    rejects([&]{graph.activate(mirrored_id);});rejects([&]{graph.move_step(mirrored_id,0);});
    auto restored=document::BodyHistoryGraph::from_serialized(graph.serialized());require(restored.find(mirrored_id)->derived_copy==body.derived_copy,"Mirror parameters lost on reload");
    auto boolean_graph=graph;const auto joined=boolean_graph.create_boolean("Součet",kernel::BodyCombination::Add,source_id,mirrored_id);
    const auto boolean_operations=boolean_graph.compile([&](const auto& e)->std::optional<kernel::HistoryOperation>{return kernel::HistoryOperation{e.id,box(3)};});
    const auto boolean_body=kernel.evaluate_history(boolean_operations).back().body_outputs.at(joined);
    const auto mirrored_boolean=kernel.mirror_body(boolean_body,{{20,0,0},{1,0,0}},"copy-of-boolean");
    close(kernel.compound_bodies({{mirrored_boolean,{},{}}}).volume,210);
    require(std::ranges::all_of(mirrored_boolean.mesh.triangle_references,[](const auto& ref){return ref.owner_id=="copy-of-boolean";}),"Boolean copy has no whole-container display ownership");
    require(std::ranges::none_of(mirrored_boolean.mesh.original_references.triangle_references,[](const auto& ref){return ref.semantic_key=="container:display";}),"Display ownership leaked into original topology");
    assembly::AssemblyDocument assembly=assembly::AssemblyDocument::create_default();
    auto component=assembly::AssemblyDocument::create_part_occurrence("Zdroj","source-part",{},source);component.placement.x=10;
    auto mirror=assembly::AssemblyDocument::create_part_occurrence("Zrcadlo","source-part",{},{});
    mirror.derived_copy=document::DerivedCopyParameters{{component.occurrence_id},{{},mirror.occurrence_id+":origin","origin:plane:yz"}};
    mirror.copy_placement.x=1;assembly.components={component,mirror};assembly.calculate_derived_copies(kernel);
    const auto& reflected=assembly.components.back();close(reflected.calculated_source->volume,source.volume);
    close(reflected.calculated_source->mesh.vertices.front().x,2-(source.mesh.vertices.front().x+10));
    require(assembly.derived_source(mirror.occurrence_id)->occurrence_id==component.occurrence_id,"Mirror did not resolve its source occurrence");
    const auto snapshot=reflected.calculated_source->mesh.vertices;
    assembly.components.front().placement.x=20;static_cast<void>(assembly.build_scene());require(assembly.components.back().calculated_source->mesh.vertices==snapshot,"Scene refresh recalculated Mirror");
    assembly.calculate_derived_copies(kernel);close(assembly.components.back().calculated_source->mesh.vertices.front().x,2-(source.mesh.vertices.front().x+20));
    const auto file=std::filesystem::temp_directory_path()/"zima-mirror-contract.asmz";assembly.save(file);auto loaded=assembly::AssemblyDocument::load(file);std::filesystem::remove(file);
    require(loaded.components.back().derived_copy==assembly.components.back().derived_copy,"Assembly reload lost Mirror source/plane");
    auto cycle=assembly;cycle.components.front().derived_copy=document::DerivedCopyParameters{{mirror.occurrence_id},{{},component.occurrence_id+":origin","origin:plane:yz"}};
    rejects([&]{cycle.calculate_derived_copies(kernel);});
    auto followed=assembly;auto follower=component;follower.occurrence_id="follower";follower.placement={};follower.grounded=false;
    const auto vertex=source.mesh.original_references.points.front().reference;
    follower.placement_references.push_back({assembly::MateKind::PointCoincident,
        {assembly::MateReferenceKind::Point,assembly::InstancePath{}.child(follower.occurrence_id),vertex.owner_id,vertex.semantic_key},
        {assembly::MateReferenceKind::Point,assembly::InstancePath{}.child(mirror.occurrence_id),vertex.owner_id,vertex.semantic_key}});
    followed.components.push_back(follower);followed.calculate_derived_copies(kernel);
    followed.components.front().placement.x+=13;followed.calculate_derived_copies(kernel);
    const auto& row=followed.components.back().placement_references.front();
    const auto moving=followed.resolve_point(row.component_reference),target=followed.resolve_point(row.target_reference);
    require(moving.status==assembly::MateStatus::Valid&&target.status==assembly::MateStatus::Valid,"Follower lost its copied reference");
    close(moving.point.x,target.point.x);close(moving.point.y,target.point.y);close(moving.point.z,target.point.z);
    auto driven_source=followed;driven_source.components.front().placement_references=driven_source.components.back().placement_references;
    driven_source.components.front().grounded=false;rejects([&]{driven_source.calculate_derived_copies(kernel);});
    // Independent linear/circular checks: position, volume, identity, mode
    // changes, persistence and explicit source ownership inside a nested group.
    kernel::PatternRequest pattern;pattern.count=4;pattern.linear[0].spacing=20;
    auto copies=kernel.pattern_body(source,pattern,"pattern");close(copies.volume,3*source.volume);
    close(kernel.compound_bodies({{copies,{},{}}}).volume,3*source.volume);
    const auto v=source.mesh.vertices.front();close(copies.mesh.vertices.front().x,v.x+20);
    for(const auto& r:copies.mesh.original_references.triangle_references)if(r.valid())
        require(r.owner_id=="pattern"&&r.semantic_key.starts_with("pattern:copy-"),"Pattern lost copy topology identity");
    {
        auto linear=pattern;
        auto& row=linear.linear[0];row.local_axis=2;row.direction={0,0,1};
        row.count=9;row.spacing=75;row.twist_degrees=90;linear.origin={3,4,0};
        auto circular=pattern;circular.circular=true;circular.full_circle=false;circular.count=9;
        circular.origin=linear.origin;circular.angle_degrees=90;circular.axial_step=75;
        const auto check_step=[](const auto& p,unsigned i,int step) {
            const auto pt=kernel::pattern_point({5,4,3},p,i),dir=kernel::pattern_vector({1,0,0},p,i);
            const double a=std::acos(-1.)*.5*step;
            close(pt.x,3+2*std::cos(a));close(pt.y,4+2*std::sin(a));close(pt.z,3+75*step);
            close(dir.x,std::cos(a));close(dir.y,std::sin(a));close(dir.z,0);
        };
        for(auto p:{kernel::validated_pattern(linear),kernel::validated_pattern(circular)}) {
            for(unsigned i=1;i<=8;++i)check_step(p,i,int(i));
            p.excluded_copies.insert(kernel::pattern_copy_id(p,2));
            const auto screw=kernel.pattern_body(source,p,"screw");
            close(screw.volume,7*source.volume);
            close(kernel.compound_bodies({{screw,{},{}}}).volume,7*source.volume);
            const auto first=screw.mesh.vertices.front();
            close(first.x,7-v.y);close(first.y,1+v.x);close(first.z,v.z+75);
            document::DerivedCopyParameters params;params.source_ids={source_id};params.pattern=p;
            nlohmann::json encoded=params;
            require(encoded.get<document::DerivedCopyParameters>().pattern==p,"Screw steps or exclusions lost");
            encoded["pattern"]["screw"]["version"]=2;
            rejects([&]{(void)encoded.get<document::DerivedCopyParameters>();});
        }
        row.distribution=kernel::PatternDistribution::Reverse;check_step(linear,1,-1);
        row.distribution=kernel::PatternDistribution::Both;check_step(linear,9,-1);
        circular.angle_degrees=-90;circular.axial_step=-75;check_step(circular,5,-5);
        circular.angle_degrees=360;close(kernel::pattern_point({},kernel::validated_pattern(circular),2).z,-150);
        circular.axial_step=0;rejects([&]{(void)kernel::validated_pattern(circular);});
        row.twist_degrees=361;rejects([&]{(void)kernel::validated_pattern(linear);});
        document::DerivedCopyParameters old;old.source_ids={source_id};old.pattern=pattern;
        const nlohmann::json legacy=old;
        require(!legacy.at("pattern").contains("screw")&&legacy.get<document::DerivedCopyParameters>().pattern==pattern,
            "Ordinary Pattern encoding changed");
    }
    auto grid=pattern;
    grid.linear[0].count=3;grid.linear[0].distribution=kernel::PatternDistribution::Symmetric;
    grid.linear[1].local_axis=1;grid.linear[1].direction={0,1,0};grid.linear[1].count=2;grid.linear[1].spacing=30;
    grid.linear[2].local_axis=2;grid.linear[2].direction={0,0,1};grid.linear[2].count=2;grid.linear[2].spacing=40;grid.linear[2].distribution=kernel::PatternDistribution::Reverse;
    require(kernel::pattern_instance_count(grid)==12,"3D grid total is incorrect");
    auto grid_result=kernel.pattern_body(source,grid,"grid");close(grid_result.volume,11*source.volume);
    std::set<std::tuple<int,int,int>> positions;
    for(unsigned index=0;index<12;++index){const auto p=kernel::pattern_point({},grid,index);positions.emplace(std::lround(p.x),std::lround(p.y),std::lround(p.z));}
    require(positions.size()==12&&positions.contains({0,0,0})&&positions.contains({-20,30,-40})&&positions.contains({20,0,0}),"Grid lost origin or a symmetric/reverse corner");
    const auto stable_id=kernel::pattern_copy_id(grid,3); // First Y copy, no X/Z displacement.
    auto resized_grid=grid;resized_grid.linear[0].count=5;
    require(kernel::pattern_copy_id(resized_grid,5)==stable_id,"Resizing X changed the identity of an existing Y copy");
    auto both=grid;both.linear[0].distribution=kernel::PatternDistribution::Both;both.linear[0].count=2;both.linear[0].reverse_count=2;
    require(kernel::pattern_instance_count(both)==16,"Independent reverse count is ignored");
    auto invalid=grid;invalid.linear[1].local_axis=0;rejects([&]{static_cast<void>(kernel::validated_pattern(invalid));});
    invalid=grid;invalid.linear[0].count=4;rejects([&]{static_cast<void>(kernel::validated_pattern(invalid));});
    invalid=grid;invalid.linear[1].count=1000;rejects([&]{static_cast<void>(kernel::validated_pattern(invalid));});
    auto grid_graph=graph;document::BodyHistory grid_body;grid_body.name="Mřížka";
    grid_body.derived_copy=document::DerivedCopyParameters{};grid_body.derived_copy->source_ids={source_id};grid_body.derived_copy->pattern=grid;
    const auto grid_id=grid_graph.create_derived_copy(grid_body);
    require(document::BodyHistoryGraph::from_serialized(grid_graph.serialized()).find(grid_id)->derived_copy==grid_body.derived_copy,"Grid directions did not round-trip");
    pattern.circular=true;pattern.origin={2,3,4};pattern.axis={0,0,1};
    copies=kernel.pattern_body(source,pattern,"pattern");
    close(copies.mesh.vertices.front().x,2-(v.y-3));close(copies.mesh.vertices.front().y,3+(v.x-2));close(copies.mesh.vertices.front().z,v.z);
    pattern.full_circle=false;pattern.angle_degrees=180;rejects([&]{static_cast<void>(kernel.pattern_body(source,pattern));});
    pattern.full_circle=true;pattern.count=1;rejects([&]{static_cast<void>(kernel.pattern_body(source,pattern));});
    pattern.count=4;
    document::DerivedCopyParameters parameters{{source_id},{{},"pattern-body:origin","origin:axis:z"}};parameters.pattern=pattern;
    document::Placement frame;frame.rotation_y=90;parameters.pattern->linear[0].local_axis=1;
    document::PartDocument::resolve_copy_reference(parameters,"pattern-body",frame,{});
    close(parameters.pattern->axis.x,1);close(parameters.pattern->axis.z,0);
    // A displayed own Origin is stale after a pending placement edit. Resolve
    // all own axes/planes from the new frame without modifying that input.
    document::PartDocument stale_origin;stale_origin.document_id="pattern-body";
    const auto displayed_origin=stale_origin.origin_viewer_mesh().original_references;
    const auto displayed_before=document::serialize_viewer_reference_geometry(displayed_origin);
    for(double angle:{-90.,0.,90.,37.}) {
        document::Placement pending;pending.x=17;pending.y=-13;pending.z=7;pending.rotation_y=angle;
        const double radians=angle*std::acos(-1.)/180.;
        const std::array<kernel::Vec3,3> directions{{
            {std::cos(radians),0,-std::sin(radians)},{0,1,0},
            {std::sin(radians),0,std::cos(radians)}}};
        const std::array<const char*,3> axes{{"origin:axis:x","origin:axis:y","origin:axis:z"}};
        const std::array<const char*,3> planes{{"origin:plane:yz","origin:plane:xz","origin:plane:xy"}};
        for(std::size_t axis=0;axis<3;++axis) {
            auto resolved=parameters;resolved.reference={{},"pattern-body:origin",axes[axis]};
            document::PartDocument::resolve_copy_reference(resolved,"pattern-body",pending,displayed_origin);
            close(resolved.pattern->origin.x,pending.x);close(resolved.pattern->origin.y,pending.y);close(resolved.pattern->origin.z,pending.z);
            close(resolved.pattern->axis.x,directions[axis].x);close(resolved.pattern->axis.y,directions[axis].y);close(resolved.pattern->axis.z,directions[axis].z);
            resolved.pattern.reset();resolved.reference.semantic_key=planes[axis];
            document::PartDocument::resolve_copy_reference(resolved,"pattern-body",pending,displayed_origin);
            const auto& plane=resolved.resolved_plane;
            close(std::abs(plane.normal.x*directions[axis].x+plane.normal.y*directions[axis].y+plane.normal.z*directions[axis].z),1);
            close((plane.point.x-pending.x)*plane.normal.x+(plane.point.y-pending.y)*plane.normal.y+(plane.point.z-pending.z)*plane.normal.z,0);
        }
    }
    require(document::serialize_viewer_reference_geometry(displayed_origin)==displayed_before,
        "Resolving pending copy references modified the displayed input packet");
    for(const bool patterned:{false,true}) {
        auto own=parameters;if(!patterned)own.pattern.reset();
        own.reference={{},"pattern-body:origin",patterned?"origin:axis:z":"origin:plane:yz"};
        for(const auto& ref:{
            document::ConstructionReference{"other-occurrence","pattern-body:origin",own.reference.semantic_key},
            document::ConstructionReference{{},"pattern-body:origin",own.reference.semantic_key,2}}) {
            auto invalid=own;invalid.reference=ref;
            rejects([&]{document::PartDocument::resolve_copy_reference(invalid,"pattern-body",frame,{});});
        }
    }
    document::PartDocument reference_carrier;
    auto datum_plane=document::PartDocument::create_construction(
        document::ConstructionKind::Plane);
    datum_plane.origin={7,8,9};datum_plane.entity_origin=datum_plane.origin;
    reference_carrier.constructions={datum_plane};
    auto external_mirror=parameters;external_mirror.pattern.reset();
    external_mirror.reference={{},datum_plane.entity_id,"plane"};
    document::PartDocument::resolve_copy_reference(external_mirror,
        "external-mirror",{},reference_carrier.construction_viewer_mesh().original_references);
    const kernel::Vec3 datum_delta{
        datum_plane.entity_origin.x-external_mirror.resolved_plane.point.x,
        datum_plane.entity_origin.y-external_mirror.resolved_plane.point.y,
        datum_plane.entity_origin.z-external_mirror.resolved_plane.point.z};
    close(datum_delta.x*external_mirror.resolved_plane.normal.x+
        datum_delta.y*external_mirror.resolved_plane.normal.y+
        datum_delta.z*external_mirror.resolved_plane.normal.z,0);
    const auto persisted_external_plane=external_mirror.resolved_plane;
    document::PartDocument::resolve_copy_reference(external_mirror,
        "external-mirror",{},{});
    require(external_mirror.resolved_plane==persisted_external_plane,
        "Mirror did not retain its resolved external plane for native calculation");
    auto datum_axis=document::PartDocument::create_construction(
        document::ConstructionKind::Axis);
    datum_axis.origin={3,4,5};datum_axis.entity_origin=datum_axis.origin;
    datum_axis.direction={0,1,0};reference_carrier.constructions={datum_axis};
    auto external_pattern=parameters;external_pattern.pattern->circular=true;
    external_pattern.reference={{},datum_axis.entity_id,"axis"};
    document::PartDocument::resolve_copy_reference(external_pattern,
        "external-pattern",{},reference_carrier.construction_viewer_mesh().original_references);
    close(external_pattern.pattern->origin.x,3);
    close(external_pattern.pattern->origin.y,4);
    close(external_pattern.pattern->origin.z,5);
    close(external_pattern.pattern->axis.y,1);
    const auto persisted_external_axis=*external_pattern.pattern;
    document::PartDocument::resolve_copy_reference(external_pattern,
        "external-pattern",{},{});
    require(*external_pattern.pattern==persisted_external_axis,
        "Pattern did not retain its resolved external axis for native calculation");
    parameters.pattern->circular=false;const auto retained=parameters.reference;
    document::PartDocument::resolve_copy_reference(parameters,"pattern-body",frame,{});
    close(parameters.pattern->linear[0].direction.y,1);require(parameters.reference==retained,"Linear mode discarded the stored circular axis");
    auto pattern_graph=graph;document::BodyHistory patterned;patterned.name="Pole";patterned.scope.id="pattern-body";patterned.derived_copy=parameters;
    const auto pattern_id=pattern_graph.create_derived_copy(patterned);
    auto operations=pattern_graph.compile([&](const auto& e)->std::optional<kernel::HistoryOperation>{return kernel::HistoryOperation{e.id,box(3)};});
    const auto patterned_result=kernel.evaluate_history(operations).back();close(patterned_result.body_outputs.at(pattern_id)->volume,315);
    require(patterned_result.body_inputs.contains(pattern_id),"Pattern has no selectable body result");
    require(document::BodyHistoryGraph::from_serialized(pattern_graph.serialized()).find(pattern_id)->derived_copy==patterned.derived_copy,"Pattern mode/axis not persisted");
    auto patterned_assembly=assembly;
    patterned_assembly.components.front().appearance.body.color="#5A7FC2";
    patterned_assembly.components.front().body_color="#5A7FC2";
    auto group=mirror;group.occurrence_id="pattern-group";group.name="Pole";
    group.derived_copy->pattern=kernel::PatternRequest{};
    group.derived_copy->pattern->linear[0].twist_degrees=30;
    group.derived_copy->reference={{},"pattern-group:origin","origin:axis:z"};
    patterned_assembly.components.push_back(group);patterned_assembly.calculate_derived_copies(kernel);
    const auto* calculated_group=patterned_assembly.find_occurrence(group.occurrence_id);
    require(calculated_group->nested_snapshot.size()==3,"Pattern does not persist its individual occurrences");
    const auto scene=patterned_assembly.build_scene();std::set<std::string> copy_paths;
    for(const auto& r:scene.triangle_references)if(r.instance_path.starts_with(assembly::InstancePath{}.child(group.occurrence_id).encoded()))copy_paths.insert(r.instance_path);
    require(copy_paths.size()==3,"Pattern copies share one selectable occurrence path");
    workspace::Workspace workspace;workspace.add_assembly(patterned_assembly);
    const auto appearance_revision=workspace.open_assembly(patterned_assembly.document_id)->session.revision();
    const auto appearance_generation=workspace.open_assembly(patterned_assembly.document_id)->session.data_generation();
    for(const auto& path:copy_paths) {
        const auto appearance=workspace.occurrence_appearance(
            patterned_assembly.document_id,assembly::InstancePath::decode(path));
        require(appearance&&appearance->body.color=="#5A7FC2",
            "Pattern occurrence did not inherit its source Part appearance");
    }
    require(workspace.open_assembly(patterned_assembly.document_id)->session.revision()==appearance_revision&&
        workspace.open_assembly(patterned_assembly.document_id)->session.data_generation()==appearance_generation,
        "Pattern appearance lookup changed the Assembly");
    require(workspace.derived_source_path(patterned_assembly.document_id,assembly::InstancePath{}.child(group.occurrence_id).child("copy-x1-y0-z0"))==assembly::InstancePath{}.child(component.occurrence_id),"Pattern edit did not return to its exact source");
    const auto pattern_file=std::filesystem::temp_directory_path()/"zima-pattern-contract.asmz";patterned_assembly.save(pattern_file);
    const auto reloaded=assembly::AssemblyDocument::load(pattern_file);std::filesystem::remove(pattern_file);
    close(reloaded.find_occurrence(group.occurrence_id)->derived_copy->pattern->linear[0].twist_degrees,30);
    require(reloaded.find_occurrence(group.occurrence_id)->nested_snapshot==calculated_group->nested_snapshot,"Pattern occurrence snapshot did not round-trip");
    std::cout<<"Mirror and Pattern contracts passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}}
