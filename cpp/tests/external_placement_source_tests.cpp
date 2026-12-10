#include <zima/document/part_document.hpp>
#include <zima/document/placement_json.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/document/placement_reference_visit.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/document_session.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace zima;
namespace {
void require(bool condition,const char* message) {if(!condition)throw std::runtime_error(message);}
template<class Action> void rejected(Action action) {
    bool failed=false;try{action();}catch(const std::exception&){failed=true;}
    require(failed,"Malformed external binding was accepted");
}
document::ExternalPlacementSource source() {
    document::ExternalPlacementSource result;
    result.document_id="source";result.source_file=std::filesystem::u8path("parts/prvek-žluťoučký.prtz");
    result.dependent_document_id="dependent";result.context_assembly_id="assembly";
    result.dependent_instance_path="3:one3:dep";result.source_instance_path="3:two3:src";
    result.source_to_part={{{1.25,-2.5,4.75},{13.5,27.25,-36.125}},{{-3.,5.,8.},{0.,0.,90.}}};
    auto packet=std::make_shared<kernel::ViewerReferenceGeometry>();
    kernel::ViewerEdge edge;
    edge.reference={"edge-owner","line",document::external_placement_instance_key(result)};
    edge.points={{-900,-900,-900},{900,900,900}}; // Deliberately unrelated display samples.
    kernel::BSplineGeometry exact;
    exact.degree=1;exact.knots={0,0,1,1};exact.weights={1,1};exact.poles={{2.,4.,6.},{10.,16.,22.}};
    edge.exact_spline=std::move(exact);packet->edges.push_back(std::move(edge));
    result.reference_geometry=std::move(packet);
    return result;
}
void verify() {
    auto binding=source();
    const auto copied=binding;
    require(copied.reference_geometry==binding.reference_geometry&&copied==binding,"Pending definitions copied the support packet");
    const auto json=document::serialize_external_placement_source(binding);
    const auto loaded=document::load_external_placement_source(nlohmann::json::parse(json.dump()));
    require(loaded==binding,"Native binding roundtrip changed exact source or transform data");
    auto identity=kernel::edge_midpoint_reference(loaded.reference_geometry->edges.front().reference);
    const auto midpoint=kernel::find_edge_midpoint(*loaded.reference_geometry,identity);
    require(midpoint&&midpoint->position==kernel::Vec3{6.,10.,14.},"Midpoint used display samples instead of the exact source curve");
    document::ConstructionReference ref{identity.instance_path,identity.owner_id,identity.semantic_key};
    ref.external_source=binding;ref.offset=-3.25;ref.flip=true;ref.solution_branch=-1;
    ref.branch_sources={{ref.instance_path,ref.owner_id,ref.semantic_key}};
    const nlohmann::json reference=ref;
    const auto read=reference.get<document::ConstructionReference>();
    require(ref==read,"Reference roundtrip changed offset, branch, side or binding");
    require(document::PlacementReferenceGeometryIndex(*loaded.reference_geometry).contains(read),"Exact source midpoint identity did not resolve");
    auto missing=binding;missing.available=false;
    require(document::load_external_placement_source(document::serialize_external_placement_source(missing))==missing,
        "Missing-source repair packet lost its diagnostic state");
    for(unsigned field=0;field<5;++field) {
        auto other=binding;
        auto* text=field==0?&other.context_assembly_id:field==1?&other.dependent_document_id:
            field==2?&other.dependent_instance_path:field==3?&other.document_id:&other.source_instance_path;
        *text+="another";
        require(document::external_placement_instance_key(other)!=document::external_placement_instance_key(binding),
            "Different source/dependent occurrences alias the same support");
    }
    auto collision=binding;collision.context_assembly_id="a";collision.dependent_document_id="bc";
    auto collision2=collision;collision2.context_assembly_id="ab";collision2.dependent_document_id="c";
    require(document::external_placement_instance_key(collision)!=document::external_placement_instance_key(collision2),
        "Binding key has ambiguous field boundaries");
    for(const char* field:{"document","source_file","dependent_document","assembly","dependent_instance_path",
            "source_instance_path","source_to_part","available","reference_geometry"}) {
        auto broken=json;broken.erase(field);
        rejected([&]{static_cast<void>(document::load_external_placement_source(broken));});
    }
    auto bad=binding;bad.document_id=bad.dependent_document_id;
    rejected([&]{static_cast<void>(document::serialize_external_placement_source(bad));});
    bad=binding;bad.source_to_part.front().translation.x=std::numeric_limits<double>::quiet_NaN();
    rejected([&]{static_cast<void>(document::serialize_external_placement_source(bad));});
    bad=binding;bad.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>();
    rejected([&]{static_cast<void>(document::serialize_external_placement_source(bad));});
    auto broken=reference;broken["instance_path"]="wrong-occurrence";
    rejected([&]{static_cast<void>(broken.get<document::ConstructionReference>());});
    document::ConstructionReference local{{},"local-owner","point"};
    const nlohmann::json local_json=local;
    require(!local_json.contains("external_source")&&local_json.get<document::ConstructionReference>()==local,
        "Ordinary local references gained an external dependency");
}
void verify_owned_definition_visitation() {
    document::PartDocument part;
    auto binding=source();document::ConstructionReference reference;
    reference.external_source=binding;
    for(const auto kind:{document::FeatureKind::GeneralSurface,document::FeatureKind::Loft}) {
        document::HistoryContainer parent;parent.feature_kind=kind;parent.suppressed=true;
        document::GeneralSurfaceBoundary boundary;
        boundary.sketch_feature.emplace();boundary.sketch_feature->placement.references={reference};
        boundary.curve.emplace();boundary.curve->references={reference};
        boundary.curve->curve_points.emplace_back();boundary.curve->curve_points.back().references={reference};
        (kind==document::FeatureKind::GeneralSurface?parent.general_surface.boundaries:parent.loft.sketches).push_back(std::move(boundary));
        part.history.push_back(std::move(parent));
    }
    unsigned visited=0;
    document::visit_part_placement_references(part,[&](const auto& ref){require(ref.external_source==binding,"Owned source changed");++visited;});
    require(visited==6,"Suppressed owned Sketch/Curve dependencies were omitted");
    document::edit_part_external_placement_references(part,[](auto& ref){ref.external_source->available=false;});
    visited=0;document::visit_part_placement_references(part,[&](const auto& ref){require(!ref.external_source->available,"Owned source refresh was omitted");++visited;});
    require(visited==6,"Editing owned references changed their count");
}
void verify_native_resolution() {
    auto part=document::PartDocument::create_default();
    auto binding=source();binding.dependent_document_id=part.document_id;
    binding.source_file=std::filesystem::absolute(binding.source_file).lexically_normal();
    auto geometry=*binding.reference_geometry;
    geometry.edges.front().reference.instance_path=document::external_placement_instance_key(binding);
    binding.reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(geometry);
    const auto midpoint=kernel::edge_midpoint_reference(geometry.edges.front().reference);
    auto object=document::PartDocument::create_construction(document::ConstructionKind::Point);
    object.name="External midpoint";object.origin={7,8,9};
    document::ConstructionReference ref{midpoint.instance_path,midpoint.owner_id,midpoint.semantic_key};
    ref.external_source=binding;object.references={ref};
    const auto id=object.id;
    part.insert_history_entry(document::PartHistoryKind::Construction,id);
    part.constructions.push_back(std::move(object));
    part.resolve_constructions();
    require(part.find_construction(id)->reference_valid&&part.find_construction(id)->origin==kernel::Vec3{6,10,14},
        "Native Part did not resolve the exact external midpoint");
    auto reopened=document::PartDocument::from_serialized(nlohmann::json::parse(part.serialized().dump()));
    reopened.resolve_constructions();
    require(reopened.find_construction(id)->origin==kernel::Vec3{6,10,14},"Reopened Part lost its external frame");
    document::edit_part_external_placement_references(reopened,[](auto& reference){reference.external_source->available=false;});
    reopened.resolve_constructions();
    require(!reopened.find_construction(id)->reference_valid&&reopened.find_construction(id)->origin==kernel::Vec3{6,10,14},
        "Missing external source changed the last valid frame");
    reopened=document::PartDocument::from_serialized(nlohmann::json::parse(reopened.serialized().dump()));
    require(!reopened.find_construction(id)->reference_valid&&reopened.find_construction(id)->origin==kernel::Vec3{6,10,14},
        "Native save/reopen lost missing-source diagnostics or retained frame");
    document::edit_part_external_placement_references(reopened,[](auto& reference) {
        auto support=*reference.external_source->reference_geometry;
        auto exact=*support.edges.front().exact_spline;
        for(auto& pole:exact.poles)pole.x+=12;
        support.edges.front().exact_spline=std::move(exact);
        reference.external_source->reference_geometry=std::make_shared<const kernel::ViewerReferenceGeometry>(std::move(support));
        reference.external_source->available=true;
    });
    reopened.resolve_constructions();
    require(reopened.find_construction(id)->reference_valid&&reopened.find_construction(id)->origin==kernel::Vec3{18,10,14},
        "Replacement source did not update the exact frame");
    require(part.find_construction(id)->origin==kernel::Vec3{6,10,14},"Repair mutated an earlier shared source snapshot");
    auto copy_json=part.serialized();
    document::remap_document_identity(copy_json,part.document_id,"independent-copy");
    auto independent=document::PartDocument::from_serialized(copy_json);
    independent.resolve_constructions();
    const auto& copied_reference=independent.find_construction(id)->references.front();
    require(copied_reference.external_source->dependent_document_id=="independent-copy"&&
        copied_reference.external_source->document_id==binding.document_id&&
        copied_reference.instance_path!=ref.instance_path&&independent.find_construction(id)->origin==kernel::Vec3{6,10,14},
        "Independent native copy rebound the external source or lost its placement");
    auto side=ref;side.solution_branch=-1;side.branch_sources={{ref.instance_path,ref.owner_id,ref.semantic_key}};
    document::PerpendicularDistance distance;distance.tangent={1,0,0};distance.direction={0,1,0};
    distance.plane_source=std::array{ref.instance_path,std::string("plane-owner"),std::string("plane")};
    side.perpendicular_distance=distance;
    nlohmann::json side_json=side;
    document::remap_document_identity(side_json,part.document_id,"independent-copy");
    const auto copied_side=side_json.get<document::ConstructionReference>();
    require(copied_side.branch_sources.front()[0]==copied_reference.instance_path&&
        (*copied_side.perpendicular_distance->plane_source)[0]==copied_reference.instance_path&&
        copied_side.solution_branch==-1,"Save Copy lost branch or perpendicular support identity");
    document::DocumentSession session(part);
    auto changed=part;changed.find_construction(id)->name="Renamed datum";session.commit(std::move(changed),{});
    const auto renamed=binding.source_file.parent_path()/"renamed-source.prtz";
    const std::array relocations{document::FileRelocation{binding.document_id,binding.source_file,renamed}};
    session.rebase_native_files(relocations);
    const auto verify_file=[&] {
        require(session.document().find_construction(id)->references.front().external_source->source_file==renamed,
            "Native source rename left a stale reference path");
    };
    verify_file();session.undo();verify_file();session.redo();verify_file();
}
}
int main() {
    try {verify();verify_owned_definition_visitation();verify_native_resolution();std::cout<<"External placement storage: exact midpoint, context identity, sharing, native roundtrip, missing-source repair and invalid definitions passed\n";return 0;}
    catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
