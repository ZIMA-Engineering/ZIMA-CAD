#include "profile_request_fixture.hpp"

#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/feature_side_identity.hpp>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRep_Tool.hxx>
#include <BRep_Builder.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <TopoDS.hxx>
#include <gp_Pln.hxx>
#include <gp_Cylinder.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <TopExp_Explorer.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopoDS_Shape.hxx>
#include <TopTools_ShapeMapHasher.hxx>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace {

using namespace zima::kernel;
#include "../modules/kernel_occt/src/source_topology_correspondence.hpp"

void require(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(message);
}

double material_difference(const TopoDS_Shape& left,
        const TopoDS_Shape& right) {
    BRepAlgoAPI_Cut cut(left,right);
    cut.SetRunParallel(true);
    cut.SetFuzzyValue(1.0e-7);
    cut.Build();
    require(cut.IsDone()&&!cut.Shape().IsNull(),
        "Direct batch comparison Boolean failed");
    GProp_GProps properties;
    BRepGProp::VolumeProperties(cut.Shape(),properties);
    return std::abs(properties.Mass());
}

zima::kernel::FeatureGroupRequest feature(
        const zima::test::ProfilePrism& profile) {
    zima::kernel::FeatureGroupRequest result;
    result.children.push_back(
        static_cast<zima::kernel::ExtrusionRequest>(profile));
    return result;
}

std::array<int,4> topology_counts(const TopoDS_Shape& shape) {
    std::array<int,4> result{};
    for(std::size_t index=0;index<result.size();++index) {
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> members;
        TopExp::MapShapes(shape,std::array{TopAbs_SOLID,TopAbs_FACE,
            TopAbs_EDGE,TopAbs_VERTEX}[index],members);
        result[index]=members.Extent();
    }
    return result;
}

void verify_source_incidence_rebinding() {
    using namespace zima;
    for(const bool cut:{false,true}) {
        kernel::OcctKernel core;
        kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
        test::ProfilePrism stock{40,40,10},first{10,10,20},second{10,10,30};
        first.translation={5,5,-5};second.translation={10,10,-10};
        const auto mode=cut?kernel::BooleanOperation::Subtract:kernel::BooleanOperation::Add;
        std::vector<kernel::HistoryOperation> history{
            {"ancestry-stock",feature(stock)},
            {"ancestry-first",feature(first),mode},
            {"ancestry-second",feature(second),mode}};
        const auto previous=core.evaluate_history(history).back();
        const auto base=core.evaluate_history({history[0]}).back();
        const std::array<std::size_t,2> indices{1,2};
        const std::array<std::string,3> owners{"ancestry-stock","ancestry-first","ancestry-second"};
        for(const double width:{10.,12.,10.}) {
            auto& profile=std::get<kernel::ExtrusionRequest>(
                std::get<kernel::FeatureGroupRequest>(history[2].primitive).children.front());
            auto& points=std::get<kernel::ExtrusionRequest::PolygonProfile>(profile.outer_profile).vertices;
            points[1].x=points[2].x=10.+width;
            kernel::OcctKernel ordinary;
            auto saved=ordinary.evaluate_history(history);
            const auto expected=saved.back();
            std::vector<kernel::BodyResult> tools;
            for(std::size_t i=1;i<history.size();++i) {
                auto standalone=history[i];standalone.operation=kernel::BooleanOperation::Add;
                tools.push_back(core.evaluate_history({standalone}).back());
            }
            const auto result=cut
                ?core.calculate_subtract_block(base,tools,indices,owners,1.e-7,.1,{},true,{}, {},&previous)
                :core.calculate_add_block(base,tools,indices,owners,1.e-7,.1,{}, {},true,{},&previous);
            std::vector<kernel::CalculatedTopologyReference> requested;
            for(const auto& edge:previous.kernel_edges)
                if(std::ranges::any_of(expected.kernel_edges,[&](const auto& current){return current.reference==edge.reference;}))
                    requested.push_back(edge.reference);
            require(!requested.empty(),"Source ancestry fixture has no surviving edges");
            const auto actual=kernel::read_calculated_body_topology(result,requested);
            const auto reference=kernel::read_calculated_body_topology(expected,requested);
            require(material_difference(actual.shape,reference.shape)<1.e-7&&
                    material_difference(reference.shape,actual.shape)<1.e-7,
                "Source reference rebinding changed material");
            for(std::size_t i=0;i<requested.size();++i) {
                require(actual.referenced_shapes[i].size()==reference.referenced_shapes[i].size()&&
                        actual.referenced_shapes[i].size()==1,
                    "A surviving source reference was lost or acquired an extra fragment");
                BRepAdaptor_Curve a(TopoDS::Edge(actual.referenced_shapes[i][0]));
                BRepAdaptor_Curve b(TopoDS::Edge(reference.referenced_shapes[i][0]));
                require(a.GetType()==GeomAbs_Line&&b.GetType()==GeomAbs_Line,
                    "Source ancestry fixture must have analytic straight edges");
                const auto p=a.Value(a.FirstParameter()),q=a.Value(a.LastParameter());
                const auto r=b.Value(b.FirstParameter()),s=b.Value(b.LastParameter());
                require((p.Distance(r)<1.e-7&&q.Distance(s)<1.e-7)||
                        (p.Distance(s)<1.e-7&&q.Distance(r)<1.e-7),
                    "Source ancestry resolved the wrong bounded edge after resizing");
            }
            if(width==10.) {
                const auto picked=std::ranges::find_if(result.mesh.edges,[](const auto& edge) {
                    return edge.reference.semantic_key.starts_with("boundary-union:add:")||
                        edge.reference.semantic_key.starts_with("boundary-composition:signed:");
                });
                require(picked!=result.mesh.edges.end(),"Cold reference fixture has no newly named batch edge");
                kernel::FilletRequest treatment{{picked->reference},.1};
                auto with_treatment=history;with_treatment.push_back({"after-batch-fillet",treatment});
                saved.back()=result;saved.back().source_fingerprint=kernel::history_fingerprint(history,history.size());
                // Force the ordinary evaluator to rebuild every operand. A
                // fresh kernel alone may resume the persisted final boundary.
                for(auto& boundary:saved)boundary.source_fingerprint.clear();
                kernel::HistoryOutputPolicy requested;
                std::vector<kernel::CalculatedTopologyReference> picked_references;
                picked_references.push_back(picked->reference);
                for(const auto& face:result.mesh.triangle_references)
                    if(face.valid()&&(cut||face.semantic_key.starts_with("boundary-union:add:")||
                            face.semantic_key.starts_with("boundary-composition:signed:"))) {
                        picked_references.push_back(face);break;
                    }
                for(const auto& point:result.mesh.points)
                    if(point.reference.valid()&&(cut||point.reference.semantic_key.starts_with("boundary-union:add:")||
                            point.reference.semantic_key.starts_with("boundary-composition:signed:"))) {
                        picked_references.push_back(point.reference);break;
                    }
                require(picked_references.size()==3,"Cold reference fixture must select an edge, face and point");
                auto& demand=requested.reference_output_owners[history.back().owner_id];
                for(const auto& reference:picked_references)std::visit([&](const auto& value) {
                    demand.insert({value.owner_id,value.semantic_key,value.instance_path});
                },reference);
                kernel::OcctKernel dependencies;
                const auto resolved=dependencies.evaluate_history_recovering(history,saved,requested);
                require(resolved.back().calculation_errors.empty(),"Cold reference publication failed");
                const auto& published=resolved.back().mesh.original_references;
                for(const auto& reference:picked_references)std::visit([&](const auto& value) {
                    using T=std::decay_t<decltype(value)>;
                    if constexpr(std::is_same_v<T,kernel::FaceReference>)
                        require(std::ranges::any_of(published.triangle_references,[&](const auto& face){return face==value;}),
                            "Cold calculation lost a requested batch face");
                    else if constexpr(std::is_same_v<T,kernel::EdgeReference>)
                        require(std::ranges::any_of(published.edges,[&](const auto& edge){return edge.reference==value;}),
                            "Cold calculation lost a requested batch edge");
                    else require(std::ranges::any_of(published.points,[&](const auto& point){return point.reference==value;}),
                            "Cold calculation lost a requested batch point");
                },reference);
                const auto located=kernel::read_calculated_body_topology(resolved.back(),picked_references);
                for(const auto& shapes:located.referenced_shapes)
                    require(shapes.size()==1,"Cold source alias became ambiguous in native topology");
                const auto captured=dependencies.capture_reference_face(resolved.back(),
                    std::get<kernel::FaceReference>(picked_references[1]));
                require(!captured.kernel_shape.empty(),"A live kernel hid its restored native face alias");
                kernel::OcctKernel fresh;
                const auto cold=fresh.evaluate_history_incremental(with_treatment,saved);
                require(cold.size()==with_treatment.size()&&cold.back().calculation_errors.empty(),
                    "Cold ordinary calculation lost a newly picked batch edge");
                require(BRepCheck_Analyzer(kernel::read_calculated_body_shape(cold.back()),true,true,false).IsValid(),
                    "Cold reference resolution produced an invalid Fillet");
                require(!picked->edge_treatment_endpoint_references.empty(),"Batch edge lost its authored endpoints");
                for(const bool reverse:{false,true}) {
                    auto& linear=std::get<kernel::FilletRequest>(with_treatment.back().primitive);
                    linear.mode=kernel::FilletRequest::Mode::Linear;
                    linear.radius_start=.1;linear.radius_end=.2;linear.reverse=reverse;
                    linear.contour_start_vertices={picked->edge_treatment_endpoint_references.front()};
                    kernel::OcctKernel next;
                    const auto variable=next.evaluate_history_incremental(with_treatment,saved);
                    require(variable.back().calculation_errors.empty()&&
                            BRepCheck_Analyzer(kernel::read_calculated_body_shape(variable.back()),true,true,false).IsValid(),
                        "Cold variable Fillet lost its persisted R1 endpoint");
                    auto warm=saved;
                    for(std::size_t row=0;row<warm.size();++row)
                        warm[row].source_fingerprint=kernel::history_fingerprint(history,row+1);
                    kernel::OcctKernel direct;
                    const auto on_batch=direct.evaluate_history_incremental(with_treatment,warm);
                    const auto rebuilt_shape=kernel::read_calculated_body_shape(variable.back());
                    const auto retained_shape=kernel::read_calculated_body_shape(on_batch.back());
                    require(material_difference(rebuilt_shape,retained_shape)<1.e-7&&
                            material_difference(retained_shape,rebuilt_shape)<1.e-7,
                        "Cold variable Fillet reversed its R1/R2 endpoints");
                }
                for(int method=0;method<3;++method) {
                    auto consumer=history;
                    if(method==0) {
                        kernel::FilletRequest request{{picked->reference},.1};
                        request.calculation_method=kernel::EdgeTreatmentCalculationMethod::Zima;
                        consumer.push_back({"after-batch-zima-fillet",request});
                    } else {
                        kernel::ChamferRequest request{{picked->reference},.1};
                        request.calculation_method=method==1?kernel::EdgeTreatmentCalculationMethod::Occt:
                            kernel::EdgeTreatmentCalculationMethod::Zima;
                        consumer.push_back({"after-batch-chamfer",request});
                    }
                    kernel::OcctKernel rebuilt_kernel,retained_kernel;
                    auto warm=saved;
                    for(std::size_t row=0;row<warm.size();++row)
                        warm[row].source_fingerprint=kernel::history_fingerprint(history,row+1);
                    const auto rebuilt=rebuilt_kernel.evaluate_history_incremental(consumer,saved);
                    const auto retained=retained_kernel.evaluate_history_incremental(consumer,warm);
                    require(rebuilt.back().calculation_errors.empty()&&retained.back().calculation_errors.empty(),
                        "Cold native edge treatment lost a selected batch source");
                    const auto a=kernel::read_calculated_body_shape(rebuilt.back());
                    const auto b=kernel::read_calculated_body_shape(retained.back());
                    require(BRepCheck_Analyzer(a,true,true,false).IsValid()&&
                            material_difference(a,b)<1.e-7&&material_difference(b,a)<1.e-7,
                        "Cold native edge treatment changed its selected route or side");
                }
            }
        }
    }
}

void verify_source_support_sides() {
    using namespace zima::kernel;
    ViewerReferenceGeometry original;
    SurfaceGeometry plane;plane.kind=SurfaceGeometry::Kind::Plane;
    const auto face=[&](FeatureSide side,const SurfaceGeometry& support,std::string role="outside") {
        FaceReference result{"feature","generated:thin:"+role+":from:"+
            feature_side_parent_key({"profile",side,"curve"}),{}};
        result.surface=std::make_shared<const SurfaceGeometry>(support);
        return result;
    };
    const auto check=[&](const SurfaceGeometry& a,const SurfaceGeometry& b,bool expected) {
        original.triangle_references={face(FeatureSide::Start,a),face(FeatureSide::End,b)};
        require(!source_topology_correspondence::continuous_sources(original,1.e-7).empty()==expected,
            "Two-sided source support proof changed material side or accepted different mathematics");
        original.triangle_references.clear();
        original.triangle_references.append_repeated(1024,face(FeatureSide::Start,a));
        original.triangle_references.append_repeated(1024,face(FeatureSide::End,b));
        require(!source_topology_correspondence::continuous_sources(original,1.e-7).empty()==expected,
            "Packed source support proof changed exact surface or material side");
    };
    check(plane,plane,true);
    auto other=plane;other.origin={17,-8,0};check(plane,other,true);
    other.origin.z=1.e-4;check(plane,other,false);
    other=plane;other.reversed=true;check(plane,other,false);
    other.axis={0,0,-1};check(plane,other,true);
    other=plane;other.axis={0,.6,.8};check(plane,other,false);
    SurfaceGeometry cylinder;cylinder.kind=SurfaceGeometry::Kind::Cylinder;cylinder.radius=8;
    other=cylinder;other.origin={0,0,50};check(cylinder,other,true);
    other.radius=9;check(cylinder,other,false);
    other=cylinder;other.origin={1,0,0};check(cylinder,other,false);
    other=cylinder;other.reversed=true;check(cylinder,other,false);
    original.triangle_references={face(FeatureSide::Start,plane),face(FeatureSide::End,plane,"inside")};
    require(source_topology_correspondence::continuous_sources(original,1.e-7).empty(),
        "Inner and outer wall roles must not share a source-support anchor");
    original.triangle_references={face(FeatureSide::Start,plane)};
    require(source_topology_correspondence::continuous_sources(original,1.e-7).empty(),
        "A missing Feature branch must not prove continuity");
}

void verify_ambiguous_source_branches() {
    using namespace zima;
    struct Face {TopoDS_Shape shape;kernel::FaceReference reference;};
    struct Edge {TopoDS_Shape shape;kernel::EdgeReference reference;};
    struct Vertex {TopoDS_Shape shape;kernel::VertexReference reference;};
    struct Geometry {TopoDS_Shape shape;std::vector<Face> faces;std::vector<Edge> edges;std::vector<Vertex> vertices;};
    const auto geometry=[](const kernel::BodyResult& body) {
        Geometry result;
        std::vector<kernel::CalculatedTopologyReference> requested;
        for(const auto& item:body.kernel_faces)requested.push_back(item.reference);
        for(const auto& item:body.kernel_edges)requested.push_back(item.reference);
        for(const auto& item:body.kernel_vertices)requested.push_back(item.reference);
        const auto native=kernel::read_calculated_body_topology(body,requested);result.shape=native.shape;
        for(std::size_t i=0;i<requested.size();++i)std::visit([&](const auto& reference) {
            using T=std::decay_t<decltype(reference)>;
            for(const auto& shape:native.referenced_shapes[i]) {
                if constexpr(std::is_same_v<T,kernel::FaceReference>)result.faces.push_back({shape,reference});
                else if constexpr(std::is_same_v<T,kernel::EdgeReference>)result.edges.push_back({shape,reference});
                else result.vertices.push_back({shape,reference});
            }
        },requested[i]);
        return result;
    };
    kernel::OcctKernel core;
    const std::string owner="ambiguous-stock";
    const std::array owners{owner};
    test::ProfilePrism box{10,10,10};
    const auto single=geometry(core.evaluate_history({{owner,feature(box)}}).back());
    auto old=single;
    for(auto& edge:old.edges)edge.reference.semantic_key="old-test:"+edge.reference.semantic_key;
    auto current=single;
    const auto accepted=source_topology_correspondence::retain(old,current,owners,1.e-7);
    require(accepted.edges==old.edges.size(),"Unique source incidence did not retain the bounded edges");
    current=single;
    const auto removed=source_topology_correspondence::retain(old,current,{},1.e-7);
    require(removed.edges==0,"A removed feature owner was revived by reference rebinding");
    box.translation={30,0,0};
    const auto second=geometry(core.evaluate_history({{owner,feature(box)}}).back());
    auto ambiguous=single;TopoDS_Compound compound;BRep_Builder builder;builder.MakeCompound(compound);
    builder.Add(compound,single.shape);builder.Add(compound,second.shape);ambiguous.shape=compound;
    ambiguous.faces.insert(ambiguous.faces.end(),second.faces.begin(),second.faces.end());
    ambiguous.edges.insert(ambiguous.edges.end(),second.edges.begin(),second.edges.end());
    ambiguous.vertices.insert(ambiguous.vertices.end(),second.vertices.begin(),second.vertices.end());
    const auto declined=source_topology_correspondence::retain(old,ambiguous,owners,1.e-7);
    require(declined.edges==0,"Ambiguous source branches were matched by position or traversal order");
}

} // namespace

int main() {
    try {
        using namespace zima;
        verify_source_incidence_rebinding();
        verify_source_support_sides();
        verify_ambiguous_source_branches();
        {
            kernel::OcctKernel core;
            kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
            kernel::FaceMeasurementScope measurements(false);
            kernel::HistoryOperation target{"tool-target",feature(test::ProfilePrism{20,20,10})};
            auto source=core.evaluate_history({target}).back();
            const auto cap=std::ranges::find_if(source.kernel_faces,[](const auto& face) {
                return face.reference.semantic_key.starts_with("end:");
            });
            require(cap!=source.kernel_faces.end(),"Tool reuse target has no original end face");
            auto profile=static_cast<kernel::ExtrusionRequest>(test::ProfilePrism{2,3,30});
            profile.extent=kernel::ExtrusionRequest::Extent::UpToPlane;
            profile.target_face=cap->reference;profile.target_is_datum=false;
            profile.target_plane_origin={0,0,10};profile.target_plane_normal={0,0,1};
            kernel::FeatureGroupRequest group;group.children.push_back(profile);
            kernel::HistoryOperation tool{"cached-tool",group};
            auto initial=core.calculate_feature_tool(tool,source,{},source,{});
            core.ensure_body_properties(initial);require(std::abs(initial.volume-60.)<1.e-7,"Initial bounded tool is wrong");
            // A live canonical target and a restored alias may share the same
            // archive while requiring different prepared binding tables.
            auto mixed_source=source;
            auto stored_alias=*cap;stored_alias.reference.semantic_key="stored-test:"+cap->reference.semantic_key;
            auto mixed_bindings=mixed_source.kernel_faces.get();
            mixed_bindings.push_back(stored_alias);mixed_source.kernel_faces=std::move(mixed_bindings);
            auto mixed_group=group;
            auto alias_profile=profile;alias_profile.target_face=stored_alias.reference;
            for(auto& point:std::get<kernel::ExtrusionRequest::PolygonProfile>(alias_profile.outer_profile).vertices)point.x+=4;
            mixed_group.children.push_back(alias_profile);
            auto mixed=core.calculate_feature_tool({"mixed-target-bindings",mixed_group},mixed_source,{},mixed_source,{});
            require(mixed.calculation_errors.empty(),"A canonical target masked a later stored face alias");
            core.ensure_body_properties(mixed);require(std::abs(mixed.volume-120.)<1.e-7,
                "Mixed live/stored targets changed exact bounded tool material");
            const auto before=kernel::history_operation_calculation_count.load();
            auto same_source=source;same_source.source_fingerprint="unrelated-prefix-changed";
            const auto reused=core.calculate_feature_tool(tool,same_source,{},same_source,{});
            require(kernel::history_operation_calculation_count.load()==before,"Unchanged target did not reuse its tool");
            require(reused.kernel_shape==initial.kernel_shape&&std::ranges::equal(reused.kernel_faces,initial.kernel_faces,
                    [](const auto& a,const auto& b){return a.reference==b.reference&&a.locator==b.locator;}),
                "Tool reuse changed exact material or reference bindings");
            auto& target_profile=std::get<kernel::ExtrusionRequest>(std::get<kernel::FeatureGroupRequest>(target.primitive).children.front());
            target_profile.direction.z=20;
            auto moved=core.evaluate_history({target}).back();
            const auto changed_before=kernel::history_operation_calculation_count.load();
            auto changed=core.calculate_feature_tool(tool,moved,{},moved,{});
            require(kernel::history_operation_calculation_count.load()>changed_before,"Changed native target reused a stale tool");
            core.ensure_body_properties(changed);require(std::abs(changed.volume-120.)<1.e-7,"Changed target did not change exact tool extent");
            auto changed_profile=tool;
            auto& moved_profile=std::get<kernel::ExtrusionRequest>(std::get<kernel::FeatureGroupRequest>(changed_profile.primitive).children.front());
            for(auto& point:std::get<kernel::ExtrusionRequest::PolygonProfile>(moved_profile.outer_profile).vertices)point.x+=1;
            const auto moved_before=kernel::history_operation_calculation_count.load();
            const auto moved_tool=core.calculate_feature_tool(changed_profile,moved,{},moved,{});
            require(kernel::history_operation_calculation_count.load()>moved_before,"Changed authored placement reused a stale tool");
            require(material_difference(kernel::read_calculated_body_shape(changed),kernel::read_calculated_body_shape(moved_tool))>1.,
                "Tool placement did not change material");
            kernel::LoftRequest loft;
            auto lower=static_cast<kernel::ExtrusionRequest>(test::ProfilePrism{5,4,1});
            auto upper=lower;
            for(auto& point:std::get<kernel::ExtrusionRequest::PolygonProfile>(upper.outer_profile).vertices)point.z=10;
            loft.profiles={lower,upper};loft.profile_owners={"lower","upper"};
            kernel::HistoryOperation loft_operation{"cached-loft",loft};
            const auto first_loft=core.calculate_feature_tool(loft_operation,{}, {}, {}, {});
            require(first_loft.calculation_errors.empty(),"Initial prepared Loft failed");
            const auto loft_before=kernel::history_operation_calculation_count.load();
            const auto same_loft=core.calculate_feature_tool(loft_operation,{}, {}, {}, {});
            require(kernel::history_operation_calculation_count.load()==loft_before&&same_loft.kernel_shape==first_loft.kernel_shape,
                "Unchanged prepared Loft recalculated or changed geometry");
            for(auto& point:std::get<kernel::ExtrusionRequest::PolygonProfile>(
                    std::get<kernel::LoftRequest>(loft_operation.primitive).profiles.back().outer_profile).vertices)point.x+=3;
            const auto moved_loft=core.calculate_feature_tool(loft_operation,{}, {}, {}, {});
            require(kernel::history_operation_calculation_count.load()>loft_before&&moved_loft.calculation_errors.empty()&&
                material_difference(kernel::read_calculated_body_shape(first_loft),kernel::read_calculated_body_shape(moved_loft))>1.,
                "Changed Loft profile reused stale geometry");
        }
        {
            // Coplanar batch merging has one canonical displayed face, but
            // every authored support must also survive in the native archive.
            kernel::OcctKernel core;
            kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
            std::vector<kernel::HistoryOperation> joined;
            std::vector<kernel::BodyResult> operands;
            std::vector<std::string> owners;
            for(std::size_t index=0;index<3;++index) {
                test::ProfilePrism box{10,10,10};box.translation={10.*index,0,0};
                owners.push_back("coplanar-alias-"+std::to_string(index));
                joined.push_back({owners.back(),feature(box),kernel::BooleanOperation::Add});
                operands.push_back(core.evaluate_history({joined.back()}).back());
            }
            const auto cap=std::ranges::find_if(operands[1].kernel_faces,[](const auto& binding) {
                return binding.reference.semantic_key.starts_with("end:");
            });
            require(cap!=operands[1].kernel_faces.end(),"Coplanar alias fixture has no authored end cap");
            const std::array<std::size_t,2> indices{1,2};
            const std::array tools{operands[1],operands[2]};
            const auto merged=core.calculate_add_block(operands[0],tools,indices,owners,
                1.e-7,0.1,kernel::history_fingerprint(joined,joined.size()));
            const std::vector<kernel::CalculatedTopologyReference> requested{cap->reference};
            const auto reopened=kernel::read_calculated_body_topology(merged,requested);
            require(reopened.referenced_shapes.size()==1&&reopened.referenced_shapes[0].size()==1,
                "Native batch archive lost a coplanar source alias");
            GProp_GProps cap_properties;
            BRepGProp::SurfaceProperties(reopened.referenced_shapes[0][0],cap_properties);
            require(std::abs(cap_properties.Mass()-300.)<1.e-7,
                "Native coplanar alias must address the current merged face, not the original operand cap");
            require(topology_counts(reopened.shape)[1]==6,
                "Persisting coplanar aliases changed canonical boundary topology");
        }
        {
            kernel::AggregatePropertyScope analysis(kernel::AggregatePropertyDemand::Deferred);
            kernel::OcctKernel core;
            test::ProfilePrism stock{100,30,20},cutter{10,10,30};
            cutter.translation={10,10,-5};
            std::vector<kernel::HistoryOperation> operations{
                {"retained-stock",feature(stock),kernel::BooleanOperation::Add},
                {"retained-cutter",feature(cutter),kernel::BooleanOperation::Subtract}};
            const auto base=core.evaluate_history({operations.front()}).back();
            auto independent=operations.back();independent.operation=kernel::BooleanOperation::Add;
            const auto tool=core.evaluate_history({independent}).back();
            auto mirror=operations.back();mirror.owner_id="retained-cutter-mirror";
            kernel::BodyHistoryScope copy;copy.combination=kernel::BodyCombination::Mirror;
            copy.source_feature_id="retained-cutter";copy.mirror_plane={{50,0,0},{1,0,0}};
            mirror.feature_copy=copy;operations.push_back(mirror);
            const std::array<std::string,3> owners{"retained-stock","retained-cutter","retained-cutter-mirror"};
            const std::array fingerprints{kernel::history_fingerprint(operations,1),
                kernel::history_fingerprint(operations,2),kernel::history_fingerprint(operations,3)};
            const std::array<std::size_t,1> indices{1};
            const auto cut=core.calculate_subtract_block(base,std::array{tool},indices,owners,
                1.e-7,0.1,fingerprints[1],true,{},fingerprints);
            const auto before=kernel::history_operation_calculation_count.load();
            const auto continued=core.evaluate_history_incremental(operations,{base,cut});
            require(kernel::history_operation_calculation_count.load()-before==1,
                "A Mirror replayed the already prepared Cut instead of consuming its retained operand");
            kernel::OcctKernel ordinary;
            const auto expected=ordinary.evaluate_history(operations);
            const auto actual_shape=kernel::read_calculated_body_shape(continued.back());
            const auto expected_shape=kernel::read_calculated_body_shape(expected.back());
            require(material_difference(actual_shape,expected_shape)<1.e-7&&
                    material_difference(expected_shape,actual_shape)<1.e-7,
                "Retained Cut operand changed the mirrored subtraction material");
        }
        std::vector<kernel::HistoryOperation> history{
            {"alias-base",feature(test::ProfilePrism{100,100,20}),
                kernel::BooleanOperation::Add}};
        const std::array<double,4> y_positions{8.,30.,52.,74.};
        std::array<std::string,4> tool_owners;
        for(std::size_t index=0;index<tool_owners.size();++index) {
            tool_owners[index]="alias-tool-"+std::to_string(index);
            test::ProfilePrism tool{10,14,10};
            tool.translation={95,y_positions[index],5};
            history.push_back({tool_owners[index],feature(tool),
                kernel::BooleanOperation::Add});
        }

        kernel::OcctKernel serial_kernel;
        auto serial=serial_kernel.evaluate_history(history);
        require(serial.size()==history.size()&&
                serial.back().calculation_errors.empty(),
            "Sequential treatment fixture Add history failed");
        std::array<std::vector<kernel::EdgeReference>,4> routes;
        for(const auto& edge:serial.back().mesh.edges) {
            for(std::size_t index=0;index<tool_owners.size();++index) {
                if(edge.reference.owner_id==tool_owners[index]&&
                   edge.reference.semantic_key.starts_with(
                       "boolean:add:intersection:between:"))
                    routes[index].push_back(edge.reference);
            }
        }
        for(std::size_t index=0;index<routes.size();++index) {
            require(routes[index].size()==4,
                "Sequential treatment fixture did not expose one intersection loop per tool");
            history.push_back({"alias-fillet-"+std::to_string(index),
                kernel::FilletRequest{routes[index],0.5},
                kernel::BooleanOperation::Add});
            serial=serial_kernel.evaluate_history(history);
            require(serial.size()==history.size()&&
                    serial.back().calculation_errors.empty(),
                "Sequential Fillet reference did not calculate");
        }

        kernel::HistoryOutputPolicy policy;
        policy.final_boundary_first=true;
        auto retained_policy=policy;
        retained_policy.input_boundary_consumers.insert(
            tool_owners.back());
        kernel::OcctKernel retained_kernel;
        const auto retained=retained_kernel.evaluate_history_recovering(
            history,{},retained_policy);
        require(retained.size()==history.size()&&
                !retained.at(tool_owners.size()-1).mesh.edges.empty(),
            "Direct batch did not publish a retained consumer input boundary");
        require(std::ranges::any_of(
                    retained.at(tool_owners.size()-1).mesh.edges,
                    [&](const auto& edge) {
                        return edge.reference.owner_id==tool_owners.at(2);
                    }),
            "Retained direct input boundary lost its exact preceding edge identities");
        kernel::OcctKernel direct_kernel;
        const auto direct=direct_kernel.evaluate_history_recovering(
            history,{},policy);
        require(direct.size()==history.size()&&
                direct.back().calculation_errors.empty(),
            "Direct batch did not resolve all four sequential Fillets");
        const auto serial_shape=kernel::read_calculated_body_shape(
            serial.back());
        const auto direct_shape=kernel::read_calculated_body_shape(
            direct.back());
        require(BRepCheck_Analyzer(serial_shape,true,true,false).IsValid()&&
                BRepCheck_Analyzer(direct_shape,true,true,false).IsValid(),
            "Sequential Fillet comparison produced an invalid body");
        require(material_difference(serial_shape,direct_shape)<=1.0e-7&&
                material_difference(direct_shape,serial_shape)<=1.0e-7,
            "Direct batch changed the four-Fillet material result");
        const auto reference_keys=[](const kernel::BodyResult& body) {
            std::set<std::string> result;
            const auto append=[&](const auto& bindings) {
                for(const auto& binding:bindings)
                    result.insert(binding.reference.owner_id+'\x1f'+
                        binding.reference.semantic_key+'\x1f'+
                        binding.reference.instance_path);
            };
            append(body.kernel_faces);
            append(body.kernel_edges);
            append(body.kernel_vertices);
            return result;
        };
        const auto serial_references=reference_keys(serial.back());
        const auto direct_references=reference_keys(direct.back());
        require(serial_references==direct_references,
            "Direct batch changed the four-Fillet stable reference set");

        // Exercise a treatment whose persisted input is an edge generated by
        // an earlier treatment.  Direct Add canonical names must not hide the
        // exact older alias recovered from structural face ancestry.
        std::vector<kernel::EdgeReference> generated_treatment_edges;
        for(const auto& edge:serial.back().mesh.edges)
            if(edge.reference.semantic_key.starts_with("fillet:edge:from:")&&
               std::ranges::find(generated_treatment_edges,
                   edge.reference)==generated_treatment_edges.end())
                generated_treatment_edges.push_back(edge.reference);
        std::ranges::sort(generated_treatment_edges,
            [](const auto& left,const auto& right) {
                return std::tie(left.owner_id,left.semantic_key,
                           left.instance_path)<
                    std::tie(right.owner_id,right.semantic_key,
                           right.instance_path);
            });
        std::vector<kernel::HistoryOperation> chained_history;
        std::vector<kernel::BodyResult> chained_serial;
        for(const auto& reference:generated_treatment_edges) {
            try {
                auto candidate=history;
                candidate.push_back({"alias-fillet-descendant",
                    kernel::FilletRequest{{reference},0.2},
                    kernel::BooleanOperation::Add});
                kernel::OcctKernel candidate_kernel;
                auto calculated=candidate_kernel.evaluate_history(candidate);
                if(calculated.size()==candidate.size()&&
                   calculated.back().calculation_errors.empty()) {
                    chained_history=std::move(candidate);
                    chained_serial=std::move(calculated);
                    break;
                }
            } catch(const std::exception&) {
                // Not every generated edge accepts a second physical Fillet.
                // Continue in stable-reference order until the fixture finds
                // one valid dependent treatment.
            }
        }
        require(!chained_history.empty(),
            "Sequential fixture exposed no fillet-generated edge that accepts a dependent Fillet");
        kernel::OcctKernel chained_direct_kernel;
        const auto chained_direct=
            chained_direct_kernel.evaluate_history_recovering(
                chained_history,{},policy);
        require(chained_direct.size()==chained_history.size()&&
                chained_direct.back().calculation_errors.empty(),
            "Direct batch did not resolve a Fillet on a prior Fillet edge");
        const auto chained_serial_shape=kernel::read_calculated_body_shape(
            chained_serial.back());
        const auto chained_direct_shape=kernel::read_calculated_body_shape(
            chained_direct.back());
        require(material_difference(chained_serial_shape,
                    chained_direct_shape)<=1.0e-7&&
                material_difference(chained_direct_shape,
                    chained_serial_shape)<=1.0e-7,
            "Direct batch changed dependent Fillet material");
        require(reference_keys(chained_serial.back())==
                    reference_keys(chained_direct.back()),
            "Direct batch changed dependent Fillet stable references");

        auto resized_history=history;
        auto& resized_group=std::get<kernel::FeatureGroupRequest>(
            resized_history.at(2).primitive);
        auto& resized_tool=std::get<kernel::ExtrusionRequest>(
            resized_group.children.front());
        auto& resized_profile=std::get<
            kernel::ExtrusionRequest::PolygonProfile>(
                resized_tool.outer_profile);
        resized_profile.vertices.at(2).y+=2.;
        resized_profile.vertices.at(3).y+=2.;
        kernel::OcctKernel resized_kernel;
        const auto resized=resized_kernel.evaluate_history_recovering(
            resized_history,{},policy);
        require(resized.size()==resized_history.size()&&
                resized.back().calculation_errors.empty(),
            "Resized direct batch did not resolve all four sequential Fillets");
        require(reference_keys(resized.back())==direct_references,
            "Resizing a direct Add tool changed its stable reference set");
        require(material_difference(
                kernel::read_calculated_body_shape(resized.back()),
                direct_shape)>1.0,
            "Direct Add dimension test did not change the calculated material");

        std::vector<kernel::HistoryOperation> subtract_history{
            {"subtract-base",feature(test::ProfilePrism{100,100,20}),
                kernel::BooleanOperation::Add}};
        for(std::size_t index=0;index<4;++index) {
            test::ProfilePrism cut{10,10,30};
            cut.translation={10.+20.*static_cast<double>(index),10.,-5.};
            subtract_history.push_back({
                "subtract-tool-"+std::to_string(index),feature(cut),
                kernel::BooleanOperation::Subtract});
        }
        kernel::OcctKernel serial_subtract_kernel;
        const auto serial_subtract=serial_subtract_kernel.evaluate_history(
            subtract_history);
        kernel::OcctKernel direct_subtract_kernel;
        const auto direct_subtract_result=
            direct_subtract_kernel.evaluate_history_recovering(
                subtract_history,{},policy);
        require(serial_subtract.size()==subtract_history.size()&&
                direct_subtract_result.size()==subtract_history.size()&&
                serial_subtract.back().calculation_errors.empty()&&
                direct_subtract_result.back().calculation_errors.empty(),
            "Direct multi-tool Subtract fixture did not calculate");
        for(const auto& operation:subtract_history)
            require(std::ranges::any_of(
                        direct_subtract_result.back().mesh.
                            original_references.triangle_references,
                        [&](const auto& reference) {
                            return reference.owner_id==operation.owner_id;
                        }),
                "Direct multi-tool Subtract lost preceding source reference geometry");
        const auto serial_subtract_shape=kernel::read_calculated_body_shape(
            serial_subtract.back());
        const auto direct_subtract_shape=kernel::read_calculated_body_shape(
            direct_subtract_result.back());
        require(material_difference(serial_subtract_shape,
                    direct_subtract_shape)<=1.0e-7&&
                material_difference(direct_subtract_shape,
                    serial_subtract_shape)<=1.0e-7&&
                topology_counts(serial_subtract_shape)==
                    topology_counts(direct_subtract_shape),
            "Direct multi-tool Subtract changed material or topology");

        auto resized_subtract_history=subtract_history;
        auto& resized_subtract_group=
            std::get<kernel::FeatureGroupRequest>(
                resized_subtract_history.at(2).primitive);
        auto& resized_subtract_tool=
            std::get<kernel::ExtrusionRequest>(
                resized_subtract_group.children.front());
        auto& resized_subtract_profile=
            std::get<kernel::ExtrusionRequest::PolygonProfile>(
                resized_subtract_tool.outer_profile);
        resized_subtract_profile.vertices.at(1).x+=2.;
        resized_subtract_profile.vertices.at(2).x+=2.;
        kernel::OcctKernel resized_subtract_kernel;
        const auto resized_subtract=
            resized_subtract_kernel.evaluate_history_recovering(
                resized_subtract_history,{},policy);
        require(resized_subtract.size()==resized_subtract_history.size()&&
                resized_subtract.back().calculation_errors.empty(),
            "Resized direct multi-tool Subtract did not calculate");
        require(reference_keys(resized_subtract.back())==
                    reference_keys(direct_subtract_result.back()),
            "Resizing a direct Subtract tool changed its stable reference set");
        require(material_difference(direct_subtract_shape,
                    kernel::read_calculated_body_shape(
                        resized_subtract.back()))>1.0,
            "Direct Subtract dimension test did not change the material");
        std::cout<<"Exact direct references matched serial across four "
            "sequential Fillets; Add and Subtract identities survived tool "
            "dimension edits\n";
        return 0;
    } catch(const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
