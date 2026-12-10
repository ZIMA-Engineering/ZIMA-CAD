#include "profile_command_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/edge_treatment_operations.hpp>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/command_host/host.hpp>
#include <zima/workspace/primitive_operations.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <BRepTools.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRep_Builder.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <GProp_GProps.hxx>
#include <TopoDS_Shape.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <NCollection_IndexedDataMap.hxx>
#include <NCollection_List.hxx>
#include <TopoDS.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <gp_Circ.hxx>
#include <sstream>
#include <source_location>

using namespace zima;
using commands::Json;
namespace fs = std::filesystem;
namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void near(double value, double expected, double tolerance = 1e-5, const std::source_location where=std::source_location::current()) {
    if (!std::isfinite(value) || std::abs(value - expected) > tolerance)
        throw std::runtime_error("Line "+std::to_string(where.line())+": Expected " + std::to_string(expected) + ", got " + std::to_string(value));
}
using Key = std::pair<std::string, std::string>;
Key key(const kernel::EdgeReference& ref) { return {ref.owner_id, ref.semantic_key}; }
Json ref(const kernel::EdgeReference& value) { return {{"owner", value.owner_id}, {"key", value.semantic_key}}; }
Json ref(const kernel::VertexReference& value) { return {{"owner", value.owner_id}, {"key", value.semantic_key}}; }
bool longitudinal(const kernel::ViewerEdge& edge) {
    if (edge.points.size() < 2) return false;
    const auto a = edge.points.front(), b = edge.points.back();
    return std::abs(a.x - b.x) < 1e-6 && std::abs(a.z - b.z) < 1e-6 && std::abs(a.y - b.y) > 1;
}

struct BoundEdge {
    TopoDS_Edge shape;
    kernel::EdgeReference reference;
};

const kernel::BodyResult& identity_body(const kernel::BodyResult& body) {
    if(body.kernel_shape!=kernel::kernel_body_compound)return body;
    require(body.kernel_compound_bodies.size()==1,
        "Exact edge inspection requires one visible Body");
    const auto found=body.body_outputs.find(body.kernel_compound_bodies.front());
    require(found!=body.body_outputs.end(),
        "Calculated document result lost its visible Body output");
    return found->second.get();
}

std::vector<BoundEdge> bound_edges(const kernel::BodyResult& body) {
    require(!body.kernel_shape.empty() &&
            body.kernel_shape != kernel::kernel_body_compound,
        "Exact edge inspection requires one calculated native Body");
    BRep_Builder builder;
    BRepTools_ShapeSet archive(builder);
    std::istringstream stream(body.kernel_shape.get());
    archive.Read(stream);
    TopoDS_Shape body_shape;
    archive.Read(body_shape,stream);
    require(!body_shape.IsNull(),"Calculated Body archive has no shape");
    NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> members;
    TopExp::MapShapes(body_shape,TopAbs_EDGE,members);
    std::vector<BoundEdge> result;
    result.reserve(body.kernel_edges.size());
    for(const auto& binding:body.kernel_edges) {
        TopoDS_Shape shape;
        std::istringstream address(binding.locator);
        archive.Read(shape,address);
        require(!shape.IsNull()&&shape.ShapeType()==TopAbs_EDGE&&
                members.Contains(shape),
            "Calculated Body contains an invalid exact edge binding");
        result.push_back({TopoDS::Edge(shape),binding.reference});
    }
    return result;
}

double shape_volume(const TopoDS_Shape& shape) {
    if(shape.IsNull())return 0.;
    GProp_GProps properties;
    BRepGProp::VolumeProperties(shape,properties);
    return properties.Mass();
}

std::array<double,6> shape_bounds(const TopoDS_Shape& shape) {
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(shape,bounds,false,false);
    std::array<double,6> result{};
    bounds.Get(result[0],result[1],result[2],result[3],result[4],result[5]);
    return result;
}

TopoDS_Shape shape_difference(const TopoDS_Shape& left,
        const TopoDS_Shape& right,double tolerance) {
    BRepAlgoAPI_Cut cut(left,right);
    cut.SetNonDestructive(true);
    cut.SetRunParallel(false);
    cut.SetFuzzyValue(tolerance);
    cut.Build();
    require(cut.IsDone(),"Actual edge-treatment difference failed");
    return cut.Shape();
}

void actual_edge_treatment_case(const fs::path& path,
        const std::string& owner,bool explicit_cut=false) {
    auto part=document::PartDocument::load(path);
    const auto* treatment=part.find_container(owner);
    require(treatment,"Requested actual edge treatment is absent");
    auto operations=part.kernel_operations();
    const auto operation=std::ranges::find(operations,owner,
        &kernel::HistoryOperation::owner_id);
    require(operation!=operations.end(),
        "Requested actual edge treatment has no native operation");
    const auto operation_index=static_cast<std::size_t>(
        operation-operations.begin());
    require(operation_index>0,"Actual edge treatment has no input boundary");
    if(const auto* request=std::get_if<kernel::ChamferRequest>(
            &operation->primitive))
        std::cout<<"actual Chamfer method="
            <<static_cast<int>(request->calculation_method)
            <<" mode="<<static_cast<int>(request->mode)
            <<" A="<<request->distance_a
            <<" routes="<<request->route_edge_counts.size()
            <<" members="<<request->edges.size()<<'\n';
    if(const auto* request=std::get_if<kernel::FilletRequest>(
            &operation->primitive))
        std::cout<<"actual Fillet method="
            <<static_cast<int>(request->calculation_method)
            <<" mode="<<static_cast<int>(request->mode)
            <<" R="<<request->radius_start
            <<" routes="<<request->route_edge_counts.size()
            <<" members="<<request->edges.size()<<'\n';
    kernel::OcctKernel exact;
    const auto input_results=exact.evaluate_history(
        std::vector<kernel::HistoryOperation>(operations.begin(),operation));
    require(!input_results.empty(),
        "Actual edge treatment did not produce an input calculation boundary");
    const auto& input=input_results.back();
    if(explicit_cut) {
        const auto set_cut=[&](auto& request) {
            request.calculation_method=kernel::EdgeTreatmentCalculationMethod::Zima;
            request.route_end_faces.clear();
            for(const auto& route:treatment->edge_treatment.routes) {
                const auto ends=workspace::edge_treatment_route_endpoints(
                    input.mesh.edges,route);
                require(ends.size()==2,"Actual Cut requires two route endpoints");
                request.route_end_faces.push_back({ends.front(),ends.back()});
            }
        };
        if(auto* request=std::get_if<kernel::FilletRequest>(&operation->primitive))
            set_cut(*request);
        if(auto* request=std::get_if<kernel::ChamferRequest>(&operation->primitive))
            set_cut(*request);
    }

    // Print the exact route topology before validating the treatment result.
    // Failed edge treatments are precisely the cases where this diagnostic is
    // needed, so delaying it until after the error check hides the useful
    // geometry information.
    const auto exact_input_edges=bound_edges(identity_body(input));
    struct ConsumedRound {
        gp_Circ circle;
        kernel::EdgeReference reference;
        std::size_t member_index{};
    };
    std::vector<ConsumedRound> consumed_rounds;
    std::vector<TopoDS_Edge> selected_route_shapes;
    std::size_t persisted_route_member_count{};
    for(std::size_t route_index=0;
            route_index<treatment->edge_treatment.routes.size();
            ++route_index) {
        const auto& route=treatment->edge_treatment.routes[route_index];
        std::cout<<"route "<<route_index<<" members="<<route.size()<<'\n';
        for(std::size_t member_index=0;member_index<route.size();
                ++member_index) {
            const auto& reference=route[member_index];
            ++persisted_route_member_count;
            std::size_t matches{};
            for(const auto& edge:exact_input_edges) {
                if(edge.reference!=reference&&
                   !kernel::edge_reference_matches_or_descends_from(
                       edge.reference,reference))continue;
                if(route_index==0&&matches==0)
                    selected_route_shapes.push_back(edge.shape);
                ++matches;
                const BRepAdaptor_Curve curve(edge.shape);
                GProp_GProps length;
                BRepGProp::LinearProperties(edge.shape,length);
                const auto start=curve.Value(curve.FirstParameter());
                const auto end=curve.Value(curve.LastParameter());
                std::cout<<"  "<<member_index<<' '<<reference.owner_id<<':'
                    <<reference.semantic_key<<" exact="
                    <<edge.reference.owner_id<<':'
                    <<edge.reference.semantic_key<<" type="
                    <<static_cast<int>(curve.GetType())
                    <<" length="<<length.Mass()<<" endpoints=("
                    <<start.X()<<','<<start.Y()<<','<<start.Z()<<")-("
                    <<end.X()<<','<<end.Y()<<','<<end.Z()<<')';
                if(curve.GetType()==GeomAbs_Circle) {
                    const auto circle=curve.Circle();
                    std::cout<<" radius="<<circle.Radius()<<" center=("
                        <<circle.Location().X()<<','<<circle.Location().Y()
                        <<','<<circle.Location().Z()<<") axis=("
                        <<circle.Axis().Direction().X()<<','
                        <<circle.Axis().Direction().Y()<<','
                        <<circle.Axis().Direction().Z()<<')';
                    if(treatment->feature_kind==document::FeatureKind::Chamfer) {
                        if(treatment->edge_treatment.primary_size+
                                operation->boolean_tolerance>=circle.Radius()&&
                           !std::ranges::any_of(consumed_rounds,
                                [&](const ConsumedRound& value) {
                                    return value.reference==reference;
                                }))
                            consumed_rounds.push_back(
                                {circle,reference,member_index});
                    }
                }
                std::cout<<'\n';
            }
        if(matches==0) {
            std::cerr<<"missing route "<<route_index<<" member "
                     <<member_index<<' '<<reference.owner_id<<':'
                     <<reference.semantic_key<<'\n';
        }
        require(matches>0,
                "Actual treatment route member has no exact input edge");
        }
    }
    const auto output_results=exact.evaluate_history(
        std::vector<kernel::HistoryOperation>(operations.begin(),
            operation+1));
    require(!output_results.empty(),
        "Actual edge treatment did not produce an output calculation boundary");
    const auto& output=output_results.back();
    if(!output.calculation_errors.empty()) {
        for(const auto& [failed,message]:output.calculation_errors)
            std::cerr<<"Actual treatment error "<<failed<<": "<<message<<'\n';
        throw std::runtime_error(
            "Actual edge treatment has a calculation error");
    }
    const auto input_shape=kernel::read_calculated_body_shape(input);
    const auto output_shape=kernel::read_calculated_body_shape(output);
    require(BRepCheck_Analyzer(input_shape,true,true,false).IsValid()&&
            BRepCheck_Analyzer(output_shape,true,true,false).IsValid(),
        "Actual edge-treatment boundary is not a valid B-Rep");
    const auto removed=shape_difference(input_shape,output_shape,
        operation->boolean_tolerance);
    const auto added=shape_difference(output_shape,input_shape,
        operation->boolean_tolerance);
    std::cout<<std::setprecision(17)
        <<"Actual treatment "<<path.generic_string()<<" owner="<<owner
        <<" operation="<<operation_index<<'/'<<operations.size()
        <<" input_volume="<<shape_volume(input_shape)
        <<" output_volume="<<shape_volume(output_shape)
        <<" removed_volume="<<shape_volume(removed)
        <<" added_volume="<<shape_volume(added)<<'\n';
    const auto print_bounds=[](std::string_view label,
            const TopoDS_Shape& shape) {
        TopExp_Explorer members(shape,TopAbs_VERTEX);
        if(!members.More()) {
            std::cout<<label<<" bounds=empty\n";
            return;
        }
        const auto bounds=shape_bounds(shape);
        std::cout<<label<<" bounds=("<<bounds[0]<<','<<bounds[1]<<','
            <<bounds[2]<<")-("<<bounds[3]<<','<<bounds[4]<<','
            <<bounds[5]<<")\n";
    };
    print_bounds("input",input_shape);
    print_bounds("output",output_shape);
    print_bounds("removed",removed);
    print_bounds("added",added);

    const double input_volume=shape_volume(input_shape);
    const double output_volume=shape_volume(output_shape);
    if(output_volume<=input_volume+1.0e-6)
        require(shape_volume(added)<=1.0e-6,
            "Subtractive actual edge treatment added material");
    if(output_volume>input_volume+1.0e-6&&
       treatment->edge_treatment.routes.size()==1&&
       persisted_route_member_count==1&&
       selected_route_shapes.size()==1) {
        const BRepAdaptor_Curve source(selected_route_shapes.front());
        if(source.GetType()==GeomAbs_Line) {
            const auto first=source.Value(source.FirstParameter());
            const auto last=source.Value(source.LastParameter());
            const gp_Vec axis(first,last);
            require(axis.SquareMagnitude()>1.0e-18,
                "Additive actual edge treatment has a degenerate source edge");
            const gp_Dir direction(axis);
            const double last_parameter=gp_Vec(first,last).Dot(
                gp_Vec(direction));
            const double minimum=std::min(0.,last_parameter)-1.0e-6;
            const double maximum=std::max(0.,last_parameter)+1.0e-6;
            for(TopExp_Explorer vertex(added,TopAbs_VERTEX);
                    vertex.More();vertex.Next()) {
                const double parameter=gp_Vec(first,BRep_Tool::Pnt(
                    TopoDS::Vertex(vertex.Current()))).Dot(
                        gp_Vec(direction));
                require(parameter>=minimum&&parameter<=maximum,
                    "Additive actual edge treatment extends beyond its source edge");
            }
        }
    }
    if(!consumed_rounds.empty()) {
        const auto exact_output_edges=bound_edges(identity_body(output));
        for(const auto& consumed:consumed_rounds) {
            std::size_t retained{};
            for(const auto& edge:exact_output_edges) {
                const BRepAdaptor_Curve curve(edge.shape);
                if(curve.GetType()!=GeomAbs_Circle)continue;
                const auto circle=curve.Circle();
                if(std::abs(circle.Radius()-consumed.circle.Radius())<=
                        1.0e-6&&
                   circle.Location().Distance(
                        consumed.circle.Location())<=1.0e-6&&
                   circle.Axis().Direction().IsParallel(
                        consumed.circle.Axis().Direction(),1.0e-9)) {
                    ++retained;
                    std::cout<<"retained consumed circle "
                        <<edge.reference.owner_id<<':'
                        <<edge.reference.semantic_key<<'\n';
                }
            }
            require(retained==0,
                "Chamfer exceeding a preceding radius retained that old radius");
        }
        require(selected_route_shapes.size()>=3&&
                selected_route_shapes.size()%2==1,
            "Collapsed actual Chamfer did not resolve an odd round route");
        std::vector<gp_Lin> source_lines;
        source_lines.reserve((selected_route_shapes.size()+1)/2);
        for(std::size_t index=0;index<selected_route_shapes.size();++index) {
            const BRepAdaptor_Curve curve(selected_route_shapes[index]);
            if(index%2==0) {
                require(curve.GetType()==GeomAbs_Line,
                    "Collapsed actual Chamfer route has no straight rail");
                source_lines.push_back(curve.Line());
            } else {
                require(curve.GetType()==GeomAbs_Circle,
                    "Collapsed actual Chamfer route is not line-round-line");
            }
        }
        struct OffsetRail { gp_Pnt first; gp_Pnt last; };
        const auto offset_rails=[&](const gp_Lin& source) {
            std::vector<OffsetRail> rails;
            for(const auto& edge:exact_output_edges) {
                const BRepAdaptor_Curve curve(edge.shape);
                if(curve.GetType()!=GeomAbs_Line||
                   !curve.Line().Direction().IsParallel(source.Direction(),
                        1.0e-9))continue;
                const auto first=curve.Value(curve.FirstParameter());
                const auto last=curve.Value(curve.LastParameter());
                if(std::abs(source.Distance(first)-
                        treatment->edge_treatment.primary_size)<=1.0e-5&&
                   std::abs(source.Distance(last)-
                        treatment->edge_treatment.primary_size)<=1.0e-5)
                    rails.push_back({first,last});
            }
            return rails;
        };
        for(const auto& consumed:consumed_rounds) {
            require(consumed.member_index>0&&
                    consumed.member_index+1<selected_route_shapes.size()&&
                    consumed.member_index%2==1,
                "Collapsed actual Chamfer round has no adjacent rails");
            const auto previous_index=(consumed.member_index-1)/2;
            const auto next_index=(consumed.member_index+1)/2;
            const auto previous_rails=offset_rails(
                source_lines[previous_index]);
            const auto next_rails=offset_rails(source_lines[next_index]);
            std::optional<gp_Pnt> envelope_corner;
            for(const auto& previous:previous_rails)
                for(const auto& next:next_rails)
                    for(const auto& previous_end:
                            {previous.first,previous.last})
                        for(const auto& next_end:{next.first,next.last})
                            if(previous_end.Distance(next_end)<=1.0e-5)
                                envelope_corner=gp_Pnt(
                                    .5*(previous_end.X()+next_end.X()),
                                    .5*(previous_end.Y()+next_end.Y()),
                                    .5*(previous_end.Z()+next_end.Z()));
            require(envelope_corner.has_value(),
                "Chamfer beyond a preceding radius did not extend both straight members to their common Body envelope");
            std::cout<<"collapsed-radius envelope corner "
                <<consumed.member_index<<"=("
                <<envelope_corner->X()<<','<<envelope_corner->Y()<<','
                <<envelope_corner->Z()<<")\n";
        }
        if(consumed_rounds.size()!=1||selected_route_shapes.size()!=3)
            return;
        const auto& consumed_reference=consumed_rounds.front().reference;
        const auto consumed_operation=std::ranges::find(operations,
            consumed_reference.owner_id,&kernel::HistoryOperation::owner_id);
        if(consumed_operation!=operations.end()&&
                consumed_operation+1!=operation) {
            std::cout<<"consumed operation index="
                <<(consumed_operation-operations.begin())
                <<" target index="<<operation_index<<" intervening:";
            for(auto item=consumed_operation+1;item!=operation;++item)
                std::cout<<' '<<item->owner_id;
            std::cout<<'\n';
        }
        if(consumed_operation!=operations.end()&&
                consumed_operation+1==operation) {
            auto reference_operations=operations;
            const auto consumed_index=static_cast<std::size_t>(
                consumed_operation-operations.begin());
            reference_operations.erase(
                reference_operations.begin()+consumed_index);
            auto& reference_operation=
                reference_operations[operation_index-1];
            auto* reference_request=std::get_if<kernel::ChamferRequest>(
                &reference_operation.primitive);
            require(reference_request&&
                    reference_request->route_edge_counts.size()==1,
                "Actual collapsed-radius reference is not one Chamfer route");
            std::erase(reference_request->edges,consumed_reference);
            reference_request->route_edge_counts[0]=
                reference_request->edges.size();
            require(reference_request->edges.size()==2,
                "Actual collapsed-radius reference did not retain its two straight rails");
            const auto reference_results=exact.evaluate_history(
                std::vector<kernel::HistoryOperation>(
                    reference_operations.begin(),
                    reference_operations.begin()+operation_index));
            require(!reference_results.empty()&&
                    reference_results.back().calculation_errors.empty(),
                "Sharp-corner actual Chamfer reference did not calculate");
            const auto reference_shape=kernel::read_calculated_body_shape(
                reference_results.back());
            const auto excess=shape_difference(output_shape,reference_shape,
                operation->boolean_tolerance);
            const auto missing=shape_difference(reference_shape,output_shape,
                operation->boolean_tolerance);
            std::cout<<"collapsed-radius comparison excess="
                <<shape_volume(excess)<<" missing="<<shape_volume(missing)
                <<'\n';
            require(shape_volume(excess)<=1.0e-6&&
                    shape_volume(missing)<=1.0e-6,
                "Chamfer beyond a preceding radius differs from its sharp-corner continuation");
        }
    }
    std::cout<<"Actual edge-treatment exact B-Rep checks passed\n";
}

void list_actual_edge_treatments(const fs::path& path) {
    const auto part = document::PartDocument::load(path);
    for (const auto& operation : part.kernel_operations()) {
        const char* kind = nullptr;
        if (std::holds_alternative<kernel::FilletRequest>(operation.primitive)) {
            kind = "Fillet";
        } else if (std::holds_alternative<kernel::ChamferRequest>(operation.primitive)) {
            kind = "Chamfer";
        }
        if (kind == nullptr) {
            continue;
        }
        const auto* container = part.find_container(operation.owner_id);
        std::cout << kind << '\t' << operation.owner_id << '\t'
                  << (container != nullptr ? container->name : std::string{}) << '\n';
    }
}

struct Fixture {
    kernel::OcctKernel kernel;
    workspace::Workspace live;
    fs::path directory;
    command_host::Host host;
    std::string extrusion, cavity, sketch;
    Fixture(fs::path path) : directory(std::move(path)), host(live, kernel, directory, options()) {}
    static command_host::Options options() {
        command_host::Options value;
        value.settings = [] { command_host::Settings settings;
            settings.templates = {fs::absolute("config/templates"), "START_PART_mm.prtz", "START_ASSEMBLY_mm.asmz", "Body"}; return settings; };
        return value;
    }
    Json run(const char* command, Json args = Json::object()) {
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::cerr<<"Fragment command: "<<command<<'\n';
        const auto result = host.execute({{"command", command}, {"arguments", args}});
        if(std::getenv("ZIMA_CPP_PROFILE_COMMAND"))std::cerr<<"Fragment command completed: "<<command<<" "<<result.code<<'\n';
        if (!result.ok) throw std::runtime_error(std::string(command) + ": " + result.code + ": " + result.message);
        return result.data;
    }
    workspace::PartState& state() { return *live.open_part(live.active_document_id()); }
    const kernel::BodyResult& result() { return state().session.calculated_boundaries().back(); }
    double volume(){auto measured=result();kernel.ensure_body_properties(measured);return measured.volume;}
    void box(double length, double width, double height, double y, double z, bool subtract) {
        auto fixture=state().session.document();
        auto value = zima::test::rectangular_feature(fixture,{length,width,height}); value.placement.y = y; value.placement.z = z;
        value.combine_mode = subtract ? document::CombineMode::Subtract : document::CombineMode::Add;
        if (subtract) cavity = value.id;
        workspace::commit_profile(live,kernel,live.active_document_id(),value,workspace::ProfileEditMode::Create,fixture.sketches.back());
    }
    void create(const std::string& name) {
        run("new", {{"type", "part"}, {"name", name}});
        if (name == "three-solids") {
            for (double y : {-32., 0., 32.}) box(100, 6, 50, y, 0, false);
        } else {
            box(100, 80, 50, 0, 0, false);
            if (name == "shell") {
                const auto source = state().session.document().history.front().id;
                cavity = run("shell.create", {{"thickness_mm", 6}, {"faces", Json::array({Json{{"owner", source}, {"key", test::profile_key(state().session.document(),source,"z_max")}}})}}).at("container");
            } else if (name != "solid") {
                const bool closed = name == "closed";
                box(88, 68, closed ? 38 : 50, name == "offset" ? 2 : 0, closed ? 0 : 6, true);
            }
        }
        near(volume(), name == "three-solids" ? 90000 : name == "solid" ? 400000 : name == "closed" ? 172608 : 136704);
        sketch = run("sketch.create", {{"plane", "XZ"}, {"name", "Through profile"}}).at("sketch");
        // Local XZ Sketch Y is world -Z. Cut world X=-26..26, Z=-4..25.
        run("sketch.rectangle.create", {{"sketch", sketch}, {"first", {-26, -25}}, {"second", {26, 4}}});
        // This fixture exercises disconnected fragments of one kernel sweep.
        // Two independent Default sides own distinct End/Start source identities
        // and would additionally split connected edges at the Sketch plane.
        auto cutter=workspace::profile_from_sketch(state().session.document(),sketch,document::FeatureKind::Extrusion);
        cutter.combine_mode=document::CombineMode::Subtract;
        cutter.extrusion.extent_mode=document::ProfileExtentMode::TwoSides;
        cutter.extrusion.end_condition_forward=document::EndCondition::ThroughAll;
        cutter.extrusion.end_condition_reverse=document::EndCondition::ThroughAll;
        extrusion=cutter.id;
        workspace::commit_profile(live,kernel,live.active_document_id(),cutter,workspace::ProfileEditMode::TransformSketch);
        near(volume(), name == "three-solids" ? 62856 : name == "solid" ? 279360 : name == "closed" ? 133296 : 118608);
    }
    std::vector<kernel::ViewerEdge> longitudinal_edges() {
        std::vector<kernel::ViewerEdge> edges;
        for (const auto& edge : result().mesh.edges)
            if (edge.reference.owner_id == extrusion && longitudinal(edge)) edges.push_back(edge);
        return edges;
    }
};
void unique_edges(const kernel::BodyResult& result) {
    std::set<Key> ids;
    for (const auto& edge : result.mesh.edges) {
        require(edge.reference.valid(), "Boolean output has an anonymous edge");
        require(ids.insert(key(edge.reference)).second, "Distinct Boolean fragments share an edge identity");
        require(edge.edge_treatment_endpoint_references.size() == 2, "Open fragment lacks persisted endpoints");
        require(edge.edge_treatment_endpoint_references[0] != edge.edge_treatment_endpoint_references[1], "Fragment endpoints share identity");
    }
}
void siblings_survive(Fixture& f, const std::vector<kernel::ViewerEdge>& source,
        const kernel::EdgeReference& treated,const char* operation) {
    for (const auto& sibling : source) {
        if (sibling.reference == treated) continue;
        const auto found = std::ranges::find(f.result().mesh.edges, sibling.reference, &kernel::ViewerEdge::reference);
        if(found==f.result().mesh.edges.end())
            throw std::runtime_error(std::string(operation)+
                " consumed or replaced disconnected sibling "+
                sibling.reference.owner_id+":"+
                sibling.reference.semantic_key+" while treating "+
                treated.owner_id+":"+treated.semantic_key);
        const bool same_points=found->points.size()==sibling.points.size()&&
            std::ranges::equal(found->points,sibling.points,[](const auto& a,
                    const auto& b) {
                return std::abs(a.x-b.x)<=1e-9&&
                    std::abs(a.y-b.y)<=1e-9&&
                    std::abs(a.z-b.z)<=1e-9;
            });
        if(!same_points) {
            std::ostringstream message;
            message<<std::setprecision(17)
                <<"Treating one fragment changed another fragment's geometry: "
                <<sibling.reference.owner_id<<':'<<sibling.reference.semantic_key
                <<" before="<<sibling.points.size()<<" after="<<found->points.size();
            if(!sibling.points.empty()&&!found->points.empty())
                message<<" before endpoints=("<<sibling.points.front().x<<','
                    <<sibling.points.front().y<<','<<sibling.points.front().z
                    <<")-("<<sibling.points.back().x<<','<<sibling.points.back().y
                    <<','<<sibling.points.back().z<<") after endpoints=("
                    <<found->points.front().x<<','<<found->points.front().y<<','
                    <<found->points.front().z<<")-("<<found->points.back().x<<','
                    <<found->points.back().y<<','<<found->points.back().z<<')';
            throw std::runtime_error(message.str());
        }
    }
}
void exercise(fs::path directory, const std::string& name) {
    Fixture f(directory); f.create(name); unique_edges(f.result());
    const auto original_volume = f.volume();
    const auto edges = f.longitudinal_edges();
    const std::size_t expected_edges=name=="three-solids"?12:name=="solid"?4:8;
    if(edges.size()!=expected_edges){
        for(const auto& edge:edges){const auto a=edge.points.front(),b=edge.points.back();std::cerr<<name<<" edge ("<<a.x<<","<<a.y<<","<<a.z<<")--("<<b.x<<","<<b.y<<","<<b.z<<") "<<edge.reference.semantic_key<<'\n';}
        throw std::runtime_error(name+": expected "+std::to_string(expected_edges)+" real longitudinal fragments, got "+std::to_string(edges.size()));
    }
    if (name == "three-solids") {
        auto operations = f.state().session.document().kernel_operations();
        std::reverse(operations.begin(), operations.begin() + 3);
        kernel::OcctKernel reordered;
        const auto rebuilt = reordered.evaluate_history(operations);
        near(rebuilt.back().volume, original_volume);
        std::set<Key> before, after;
        for (const auto& edge : f.result().mesh.edges) before.insert(key(edge.reference));
        for (const auto& edge : rebuilt.back().mesh.edges) after.insert(key(edge.reference));
        require(before == after, "Reordering independent solids replaced fragment identities");
    }
    for (const auto& edge : edges) {
        const auto query = f.run("edge_treatment.route", {{"seed", ref(edge.reference)}});
        require(query.at("edges").size() == 1 && query.at("endpoints_complete") == true && query.at("endpoints").size() == 2,
            "A fragment route crossed a cavity or lost its ends");
        for (const bool fillet : {true, false}) {
            const auto id = f.run(fillet ? "fillet.create" : "chamfer.create", {
                {fillet ? "radius_mm" : "distance_a_mm", .5}, {"routes", Json::array({Json{{"edges", Json::array({ref(edge.reference)})}}})}}).at("container");
            require(std::abs(f.volume() - original_volume) > .01, "Treatment did not change the calculated solid");
            siblings_survive(f, edges, edge.reference,
                fillet?"Fillet":"Chamfer");
            f.run("undo"); near(f.volume(), original_volume);
            require(!f.state().session.document().find_container(id), "Treatment did not undo in one step");
        }
    }
    // A saved variable Fillet must resolve an explicit R1 at either wall after
    // a cold rebuild; storage and subsequent dimension changes use those IDs.
    const auto& selected = edges.front();
    const auto start = selected.edge_treatment_endpoint_references.front();
    const auto fillet = f.run("fillet.create", {{"mode", "linear"}, {"radius_mm", .25}, {"radius_end_mm", .5},
        {"routes", Json::array({Json{{"edges", Json::array({ref(selected.reference)})}, {"start", ref(start)}}})}}).at("container").get<std::string>();
    siblings_survive(f, edges, selected.reference,"Variable Fillet");
    for(const auto& [owner,error]:f.result().calculation_errors)throw std::runtime_error(name+" variable Fillet "+owner+": "+error);
    require(f.volume()>0,"Variable Fillet lost its solid result");
    const auto value = f.volume();
    f.run("save");
    std::vector<kernel::BodyResult> saved;
    const auto loaded = document::PartDocument::load(directory / (name + ".prtz"), &saved);
    f.kernel.ensure_body_properties(saved.back());
    near(saved.back().volume, value);
    const auto* treatment = loaded.find_container(fillet);
    require(treatment && treatment->edge_treatment.routes[0][0] == selected.reference && treatment->edge_treatment.route_start_vertices[0] == start,
        "Native save/load lost the fragment or explicit R1 ancestry");
    kernel::OcctKernel cold;
    const auto rebuilt = cold.evaluate_history(loaded.kernel_operations());
    near(rebuilt.back().volume, value);
    f.run("regenerate"); near(f.volume(), value);
    require(f.state().session.document().find_container(fillet)->edge_treatment.routes[0][0] == selected.reference, "Regeneration replaced a selected fragment");
    if (!f.cavity.empty() && name != "shell") {
        const auto input_before = f.run("edge_treatment.edges", {{"container", fillet}}).at("items");
        const auto cavity=*f.state().session.document().find_container(f.cavity);
        auto profile=workspace::document_sketch(f.live,f.live.active_document_id(),cavity.extrusion.sketch_id);
        double low=profile.points.front().y,high=low;
        for(const auto& point:profile.points){low=std::min(low,point.y);high=std::max(high,point.y);}
        const auto center=(low+high)/2;
        for(auto& point:profile.points)point.y=center+(point.y-center)*64/(high-low);
        workspace::commit_profile(f.live,f.kernel,f.live.active_document_id(),cavity,workspace::ProfileEditMode::Replace,profile);
        const auto input_after = f.run("edge_treatment.edges", {{"container", fillet}}).at("items");
        require(input_before.size() == input_after.size(), "Resizing cavity changed fragment count");
        for (std::size_t i = 0; i < input_before.size(); ++i)
            require(input_before[i].at("owner") == input_after[i].at("owner") && input_before[i].at("key") == input_after[i].at("key"),
                "Resizing cavity replaced stable fragment identity");
        const auto* retained = f.state().session.document().find_container(fillet);
        require(retained->edge_treatment.routes[0][0] == selected.reference && retained->edge_treatment.route_start_vertices[0] == start,
            "Source dimension edit replaced the downstream Fillet or R1 reference");
    }
    std::cout << name << ": unique fragments, isolated treatments, R1, save/reload, cold calculation and dimensions passed\n";
}

void split_again(const fs::path& directory) {
    Fixture f(directory); f.create("split-again");
    const auto baseline = f.longitudinal_edges();
    const auto selected = std::ranges::find_if(baseline, [](const auto& edge) {
        return edge.points.front().z < 0 && edge.points.front().y > 0;
    });
    require(selected != baseline.end(), "Missing lower front-wall fragment");
    const auto original = selected->reference;
    const auto a = selected->points.front(), b = selected->points.back();
    auto fixture=f.state().session.document();
    auto cutter = zima::test::rectangular_feature(fixture,{4,2,4}); cutter.combine_mode = document::CombineMode::Subtract;
    cutter.placement.x = a.x; cutter.placement.y = (a.y + b.y) * .5; cutter.placement.z = a.z;
    workspace::commit_profile(f.live,f.kernel,f.live.active_document_id(),cutter,workspace::ProfileEditMode::Create,fixture.sketches.back());
    unique_edges(f.result());
    require(std::ranges::find(f.result().mesh.edges, original, &kernel::ViewerEdge::reference) == f.result().mesh.edges.end(),
        "A split parent still selects an arbitrary surviving child");
    std::vector<kernel::ViewerEdge> children;
    for (const auto& edge : f.result().mesh.edges)
        if (edge.reference.owner_id == cutter.id && longitudinal(edge) &&
            std::abs(edge.points.front().x - a.x) < 1e-6 && std::abs(edge.points.front().z - a.z) < 1e-6) children.push_back(edge);
    require(children.size() == 2, "Second cut did not retain both fragment children");
    for(const auto& child:children)
        require(child.edge_treatment_side_directions.size()==2&&
            std::ranges::all_of(child.edge_treatment_side_directions,
                [&](const auto& directions) {
                    return directions.size()==child.points.size();
                }),
            "A surviving split descendant lacks the two aligned face guides required by the Fillet/Chamfer preview");
    const auto verify_parent_resolution=[&](bool fillet) {
        auto operations=f.state().session.document().kernel_operations();
        const std::string owner=fillet
            ?"split-parent-fillet":"split-parent-chamfer";
        kernel::HistoryOperation treatment;
        if(fillet)
            treatment={owner,
                kernel::FilletRequest{{original},.2},
                kernel::BooleanOperation::Add};
        else
            treatment={owner,
                kernel::ChamferRequest{{original},.2},
                kernel::BooleanOperation::Add};
        treatment.body=operations.back().body;
        treatment.boolean_tolerance=operations.back().boolean_tolerance;
        treatment.mesh_deflection=operations.back().mesh_deflection;
        operations.push_back(std::move(treatment));
        kernel::OcctKernel rebuilt;
        const auto treated=rebuilt.evaluate_history(operations);
        require(treated.size()==operations.size()&&
            treated.back().calculation_errors.empty()&&
            std::abs(treated.back().volume-f.volume())>.001,
            "A persisted split parent did not resolve to its actual surviving intervals");
        require(std::ranges::any_of(
            treated.back().mesh.triangle_references,
            [&](const auto& face) {return face.owner_id==owner;}),
            "A treatment of split-parent descendants lost its feature identity");
    };
    verify_parent_resolution(true);
    verify_parent_resolution(false);
    for (const auto& child : children) {
        near(*child.measured_length, 2);
        require(child.reference.semantic_key.find(original.semantic_key) != std::string::npos, "Second split lost recoverable parent ancestry");
        f.run("fillet.create", {{"radius_mm", .2}, {"routes", Json::array({Json{{"edges", Json::array({ref(child.reference)})}}})}});
        siblings_survive(f, children, child.reference,
            "Repeated split Fillet"); f.run("undo");
    }
    const auto revision = f.state().session.revision();
    const Json stale_args = {{"distance_a_mm", .2}, {"routes", Json::array({Json{{"edges", Json::array({ref(original)})}}})}};
    const auto rejected = f.host.execute({{"command", "chamfer.create"}, {"arguments", stale_args}});
    require(!rejected.ok && rejected.code == "invalid_reference" && f.state().session.revision() == revision,
        "An obsolete Boolean parent selected a child or committed a partial treatment");
    std::cout << "Repeated split: child ancestry, sibling isolation, split-parent Fillet/Chamfer resolution and obsolete Boolean-parent creation rejection passed\n";
}

void bounded_fillet_recovery() {
    const auto additive=[](std::string owner,test::ProfilePrism prism) {
        kernel::FeatureGroupRequest group;
        group.children.emplace_back(
            static_cast<kernel::ExtrusionRequest>(prism));
        return kernel::HistoryOperation{
            std::move(owner),std::move(group),
            kernel::BooleanOperation::Add};
    };
    const auto upper=additive("bounded-upper",
        test::ProfilePrism{100,100,50});
    auto lower_prism=test::ProfilePrism{100,100,-50};
    lower_prism.translation={25,25,0};
    const auto lower=additive("bounded-lower",lower_prism);
    kernel::OcctKernel input_kernel;
    const std::vector<kernel::HistoryOperation> additive_history{upper,lower};
    const auto input=input_kernel.evaluate_history(additive_history);
    require(input.size()==2&&input.back().calculation_errors.empty(),
        "Bounded Fillet fixture did not calculate its Add input");
    const auto vertical=std::ranges::find_if(input.back().mesh.edges,
        [](const auto& edge) {
            if(edge.reference.owner_id!="bounded-lower"||
               edge.points.size()<2)return false;
            const auto& a=edge.points.front();
            const auto& b=edge.points.back();
            return std::abs(a.x-25)<1.0e-6&&
                std::abs(b.x-25)<1.0e-6&&
                std::abs(a.y-125)<1.0e-6&&
                std::abs(b.y-125)<1.0e-6&&
                std::abs(std::abs(a.z-b.z)-50)<1.0e-6;
        });
    require(vertical!=input.back().mesh.edges.end(),
        "Bounded Fillet fixture has no lower source corner");
    auto local_history=additive_history;
    local_history.push_back({"bounded-fillet",
        kernel::FilletRequest{{vertical->reference},30},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel fresh;
    const auto local=fresh.evaluate_history(local_history);
    require(local.size()==3&&local.back().calculation_errors.empty()&&
        local.back().volume>0&&local.back().volume<input.back().volume,
        "A Fillet limited by a later Add endpoint did not recover on its source branch");
    require(std::ranges::any_of(local.back().mesh.triangle_references,
        [](const auto& face) {return face.owner_id=="bounded-fillet";}),
        "Bounded source Fillet lost its generated face identity");
    kernel::OcctKernel incremental_kernel;
    const auto incremental=incremental_kernel.evaluate_history_incremental(
        local_history,input);
    require(incremental.size()==local.size()&&
        incremental.back().calculation_errors.empty(),
        "Bounded source Fillet failed from a reused native prefix");
    near(incremental.back().volume,local.back().volume,1.0e-5);

    std::vector<kernel::EdgeReference> split_route;
    for(const auto& edge:input.back().mesh.edges) {
        if(edge.reference.owner_id!="bounded-lower"||
           edge.points.size()<2)continue;
        const auto& a=edge.points.front();
        const auto& b=edge.points.back();
        if(std::abs(a.x-25)>1.0e-6||std::abs(b.x-25)>1.0e-6||
           std::abs(a.z)>1.0e-6||std::abs(b.z)>1.0e-6||
           std::abs(a.y-b.y)<1.0)continue;
        const double length=edge.measured_length.value_or(0);
        if(std::abs(length-25)<1.0e-5||std::abs(length-75)<1.0e-5)
            split_route.push_back(edge.reference);
    }
    require(split_route.size()==2,
        "Bounded Fillet fixture did not retain the joint and source-edge fragments");
    const auto actual=std::ranges::find_if(split_route,
        zima::kernel::is_boolean_intersection_interval);
    const auto continuation=std::ranges::find_if(split_route,
        [](const auto& edge) {
            return !zima::kernel::is_boolean_intersection_interval(edge);
        });
    require(actual!=split_route.end()&&continuation!=split_route.end()&&
            std::count_if(split_route.begin(),split_route.end(),
                zima::kernel::is_boolean_intersection_interval)==1,
        "Boolean joint classification did not distinguish the cross-feature interval from the original continuation");
    auto multi_history=additive_history;
    multi_history.push_back({"bounded-multi-fillet",
        kernel::FilletRequest{{*actual},6},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel multi_kernel;
    const auto multi=multi_kernel.evaluate_history(multi_history);
    require(multi.size()==3&&multi.back().calculation_errors.empty()&&
        multi.back().volume>0&&
        std::abs(multi.back().volume-input.back().volume)>.01,
        "The bounded Boolean-intersection Fillet did not calculate");
    require(std::ranges::any_of(multi.back().mesh.triangle_references,
        [](const auto& face) {
            return face.owner_id=="bounded-multi-fillet";
        }),"Bounded multi-Fillet lost its public feature identity");
    auto discovered_route=std::vector<kernel::EdgeReference>{
        *actual,*continuation};
    discovered_route.push_back(vertical->reference);
    auto discovered_fillet_history=additive_history;
    discovered_fillet_history.push_back({"bounded-multi-fillet",
        kernel::FilletRequest{discovered_route,6},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel discovered_fillet_kernel;
    const auto discovered_fillet=discovered_fillet_kernel.evaluate_history(
        discovered_fillet_history);
    require(discovered_fillet.size()==3&&
        discovered_fillet.back().calculation_errors.empty()&&
        discovered_fillet.back().mesh.vertices==multi.back().mesh.vertices&&
        discovered_fillet.back().mesh.triangles==multi.back().mesh.triangles,
        "Fillet treated a tangent source edge beside the actual Boolean intersection intervals");
    auto source_fillet_history=additive_history;
    source_fillet_history.push_back({"bounded-source-fragment-fillet",
        kernel::FilletRequest{{*continuation},6},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel source_fillet_kernel;
    const auto source_fillet=source_fillet_kernel.evaluate_history(
        source_fillet_history);
    require(source_fillet.size()==3&&
            source_fillet.back().calculation_errors.empty()&&
            (source_fillet.back().mesh.vertices!=multi.back().mesh.vertices||
             source_fillet.back().mesh.triangles!=multi.back().mesh.triangles),
        "An explicitly selected original edge fragment was replaced by the adjacent Boolean intersection");
    auto chamfer_history=additive_history;
    chamfer_history.push_back({"bounded-multi-chamfer",
        kernel::ChamferRequest{{*actual},.2},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel chamfer_kernel;
    const auto chamfer=chamfer_kernel.evaluate_history(chamfer_history);
    require(chamfer.size()==3&&chamfer.back().calculation_errors.empty(),
        "Bounded Chamfer fixture did not calculate its intersection intervals");
    auto discovered_chamfer_history=additive_history;
    discovered_chamfer_history.push_back({"bounded-multi-chamfer",
        kernel::ChamferRequest{discovered_route,.2},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel discovered_chamfer_kernel;
    const auto discovered_chamfer=
        discovered_chamfer_kernel.evaluate_history(
            discovered_chamfer_history);
    require(discovered_chamfer.size()==3&&
        discovered_chamfer.back().calculation_errors.empty()&&
        discovered_chamfer.back().mesh.vertices==
            chamfer.back().mesh.vertices&&
        discovered_chamfer.back().mesh.triangles==
            chamfer.back().mesh.triangles,
        "Chamfer treated a tangent source edge beside the actual Boolean intersection intervals");
    auto source_chamfer_history=additive_history;
    source_chamfer_history.push_back({"bounded-source-fragment-chamfer",
        kernel::ChamferRequest{{*continuation},.2},
        kernel::BooleanOperation::Add});
    kernel::OcctKernel source_chamfer_kernel;
    const auto source_chamfer=source_chamfer_kernel.evaluate_history(
        source_chamfer_history);
    require(source_chamfer.size()==3&&
            source_chamfer.back().calculation_errors.empty()&&
            (source_chamfer.back().mesh.vertices!=chamfer.back().mesh.vertices||
             source_chamfer.back().mesh.triangles!=chamfer.back().mesh.triangles),
        "An explicitly selected original edge fragment was replaced by the adjacent Boolean intersection for Chamfer");
    std::cout<<"Bounded treatments: source recovery, intersection/source priority, Fillet/Chamfer filtering and reused prefix passed\n";
}

void zima_fragment_survival() {
    const auto prism=[](std::string owner,test::ProfilePrism value,
            kernel::BooleanOperation operation=kernel::BooleanOperation::Add) {
        kernel::FeatureGroupRequest group;
        group.children.emplace_back(
            static_cast<kernel::ExtrusionRequest>(value));
        return kernel::HistoryOperation{
            std::move(owner),std::move(group),operation};
    };
    const auto stock=prism("fragment-stock",{20,20,30});
    kernel::OcctKernel stock_kernel;
    const auto stock_result=stock_kernel.evaluate_history({stock});
    const auto original=std::ranges::find_if(
        stock_result.back().mesh.edges,[](const auto& edge) {
            if(edge.points.size()<2)return false;
            const auto& first=edge.points.front();
            const auto& last=edge.points.back();
            return std::abs(first.x-20)<1.0e-6&&
                std::abs(last.x-20)<1.0e-6&&
                std::abs(first.y)<1.0e-6&&
                std::abs(last.y)<1.0e-6&&
                std::abs(std::abs(first.z-last.z)-30)<1.0e-6;
        });
    require(original!=stock_result.back().mesh.edges.end(),
        "ZIMA fragment fixture has no original vertical edge");
    const auto original_reference=original->reference;
    // This fixture tests route-member survival with perpendicular terminals.
    // An authored Cut row needs real endpoint references; an empty row is invalid.
    kernel::EdgeTreatmentRouteEndFaces perpendicular_ends;
    perpendicular_ends.first_mode=perpendicular_ends.last_mode=
        kernel::EdgeTreatmentRouteEndMode::NoCut;
    const auto treatment=kernel::HistoryOperation{
        "fragment-fillet",
        kernel::FilletRequest{{original_reference},
            kernel::FilletRequest::Mode::Constant,1,1,false,{},
            kernel::EdgeTreatmentCalculationMethod::Zima,{1},{perpendicular_ends}},
        kernel::BooleanOperation::Add};
    const auto chamfer=kernel::HistoryOperation{
        "fragment-chamfer",
        kernel::ChamferRequest{{original_reference},
            kernel::ChamferRequest::Mode::EqualDistance,1,1,
            0.7853981633974483,false,
            kernel::EdgeTreatmentCalculationMethod::Zima,{1},{perpendicular_ends}},
        kernel::BooleanOperation::Add};
    const auto evaluate=[&](double cutter_z,double cutter_height,
            const kernel::HistoryOperation& selected_treatment,
            std::size_t* detected_survivors=nullptr) {
        auto cutter=test::ProfilePrism{5,5,cutter_height};
        cutter.translation={18,-1,cutter_z};
        const auto cut=prism("fragment-cutter",cutter,
            kernel::BooleanOperation::Subtract);
        kernel::OcctKernel incremental_kernel;
        const std::vector<kernel::HistoryOperation> input{stock,cut};
        const auto before=incremental_kernel.evaluate_history(input);
        std::size_t survivors{};
        for(const auto& edge:before.back().mesh.edges)
            if(edge.points.size()>=2&&
                    std::ranges::all_of(edge.points,[](const auto& point) {
                        return std::abs(point.x-20)<1.0e-6&&
                            std::abs(point.y)<1.0e-6;
                    })&&
                    std::abs(edge.points.front().z-
                        edge.points.back().z)>1.0e-6)
                ++survivors;
        if(detected_survivors)*detected_survivors=survivors;
        auto complete=input;
        complete.push_back(selected_treatment);
        const auto incremental=incremental_kernel.evaluate_history_incremental(
            complete,before);
        kernel::OcctKernel cold_kernel;
        const auto cold=cold_kernel.evaluate_history(complete);
        require(incremental.size()==cold.size()&&
                incremental.back().calculation_errors==
                    cold.back().calculation_errors,
            "Adding a ZIMA treatment to a calculated Body changed cold/incremental error state");
        if(incremental.back().calculation_errors.empty()) {
            near(incremental.back().volume,cold.back().volume,1.0e-5);
            const auto references=[](const auto& values) {
                std::set<std::tuple<std::string,std::string,std::string>> result;
                for(const auto& value:values) {
                    require(value.reference.valid(),
                        "ZIMA treatment published anonymous final topology");
                    require(result.emplace(value.reference.owner_id,
                                value.reference.semantic_key,
                                value.reference.instance_path).second,
                        "ZIMA treatment assigned one identity to several final topology items");
                }
                return result;
            };
            require(references(incremental.back().mesh.edges)==
                        references(cold.back().mesh.edges)&&
                    references(incremental.back().mesh.points)==
                        references(cold.back().mesh.points),
                "ZIMA treatment changed final edge or endpoint identity between incremental and cold calculation");
        }
        return std::pair{survivors,incremental};
    };
    const auto [two_fragments,two]=evaluate(10,10,treatment);
    require(two_fragments==2&&two.size()==3&&
            two.back().calculation_errors.empty()&&
            std::ranges::any_of(two.back().mesh.triangle_references,
                [](const auto& face) {
                    return face.owner_id=="fragment-fillet";
                })&&
            std::ranges::any_of(two.back().mesh.edges,[](const auto& edge) {
                return edge.reference.owner_id=="fragment-fillet"&&
                    edge.reference.semantic_key.find(":split-edge:from:")!=
                        std::string::npos;
            }),
        "ZIMA Fillet did not follow both surviving fragments");
    const auto [one_fragment,one]=evaluate(0,20,treatment);
    require(one_fragment==1&&one.size()==3&&
            one.back().calculation_errors.empty()&&
            std::ranges::any_of(one.back().mesh.triangle_references,
                [](const auto& face) {
                    return face.owner_id=="fragment-fillet";
                }),
        "ZIMA Fillet became unresolved after only one fragment disappeared");
    bool all_fragments_unresolved{};
    std::size_t no_fragments=std::numeric_limits<std::size_t>::max();
    try {
        static_cast<void>(evaluate(0,30,treatment,&no_fragments));
    } catch(const std::invalid_argument& error) {
        all_fragments_unresolved=std::string_view(error.what())==
            "Fillet/Chamfer original edge reference is unresolved.";
    }
    require(no_fragments==0&&all_fragments_unresolved,
        "ZIMA Fillet did not become unresolved after every fragment disappeared");
    const auto [chamfer_fragments,chamfer_result]=evaluate(10,10,chamfer);
    require(chamfer_fragments==2&&chamfer_result.size()==3&&
            chamfer_result.back().calculation_errors.empty()&&
            std::ranges::any_of(
                chamfer_result.back().mesh.triangle_references,
                [](const auto& face) {
                    return face.owner_id=="fragment-chamfer";
                })&&
            std::ranges::any_of(chamfer_result.back().mesh.edges,
                [](const auto& edge) {
                    return edge.reference.owner_id=="fragment-chamfer"&&
                        edge.reference.semantic_key.find(
                            ":split-edge:from:")!=std::string::npos;
                }),
        "ZIMA Chamfer did not use the retained original edge supports");
    const kernel::EdgeReference missing{
        "deleted-treatment-source","missing-edge",{}};
    const auto partial_fillet=kernel::HistoryOperation{
        "partial-fillet",
        kernel::FilletRequest{{original_reference,missing},
            kernel::FilletRequest::Mode::Constant,1,1,false,{},
            kernel::EdgeTreatmentCalculationMethod::Zima,{2},{perpendicular_ends}},
        kernel::BooleanOperation::Add};
    const auto partial_chamfer=kernel::HistoryOperation{
        "partial-chamfer",
        kernel::ChamferRequest{{original_reference,missing},
            kernel::ChamferRequest::Mode::EqualDistance,1,1,
            0.7853981633974483,false,
            kernel::EdgeTreatmentCalculationMethod::Zima,{2},{perpendicular_ends}},
        kernel::BooleanOperation::Add};
    for(const auto* partial:{&partial_fillet,&partial_chamfer}) {
        const auto [survivors,result]=evaluate(10,10,*partial);
        require(survivors==2&&result.size()==3&&
                result.back().calculation_errors.empty(),
            "One disappeared route member blocked a calculable ZIMA edge treatment");
    }
    std::cout<<"ZIMA fragment survival: Fillet two/one/zero, Chamfer descendants and automatic missing-member repair passed\n";
}

void assembly_targets(const fs::path& directory) {
    Fixture f(directory);
    f.run("new", {{"type", "part"}, {"name", "assembly-split-source"}});
    f.box(100, 80, 50, 0, 0, false); f.box(88, 68, 50, 0, 6, true);
    const auto source = f.live.active_document_id(); f.run("save");
    const auto source_revision = f.state().session.revision();
    f.run("new", {{"type", "assembly"}, {"name", "assembly-split"}});
    const auto assembly_id = f.live.active_document_id();
    const auto first = f.run("component.insert", {{"source", source}}).at("occurrence").get<std::string>();
    const auto second = f.run("component.insert", {{"source", source}}).at("occurrence").get<std::string>();
    const auto first_path = assembly::InstancePath{}.child(first).encoded();
    const auto second_path = assembly::InstancePath{}.child(second).encoded();
    f.run("component.set", {{"instance_path", second_path}, {"placement", {{"y_mm", 100}}}});
    const auto sketch = f.run("sketch.create", {{"plane", "XZ"}, {"name", "Assembly through profile"}}).at("sketch");
    f.run("sketch.rectangle.create", {{"sketch", sketch}, {"first", {-26, -25}}, {"second", {26, 4}}});
    auto* state = f.live.open_assembly(assembly_id);
    const auto revision=state->session.revision(),generation=state->session.data_generation();
    const auto rejected=f.host.execute({{"command","feature.create"},{"arguments",
        {{"sketch",sketch},{"targets",{first,second}},
         {"parameters",zima::test::through_all_feature_parameters()}}}});
    require(!rejected.ok&&rejected.code=="unsupported_document"&&
            state->session.revision()==revision&&state->session.data_generation()==generation,
        "Assembly material creation must be rejected without a transaction");
    // Existing authored cuts remain supported. Seed that legacy definition,
    // as in assembly_profile_test_support, without enabling new Assembly cuts.
    auto next=f.live.prepare_assembly_calculation(assembly_id);
    const auto sketch_id=sketch.get<std::string>();
    auto definition=workspace::profile_from_sketch(next,sketch_id,document::FeatureKind::Feature);
    const auto cut=definition.id;
    for(auto& side:definition.feature.sides) {
        side.operation=document::FeatureSideOperation::Extrusion;
        side.extrusion_extent=document::EndCondition::ThroughAll;
    }
    definition.combine_mode=document::CombineMode::Subtract;
    auto& owned_sketch=*std::ranges::find(next.sketches,sketch_id,&sketcher::Sketch::id);
    owned_sketch.owner_container_id=cut;
    workspace::normalize_owned_profile_front_references(definition);
    std::erase_if(next.sketch_containers,[&](const auto& row){return row.id==cut;});
    for(auto& row:next.history_order)if(row.id==cut)row.kind=assembly::AssemblyDocument::HistoryKind::Cut;
    next.cuts.push_back({std::move(definition),{first,second}});
    next.synchronize_history();next.validate_sketch_containers();
    workspace::calculate_resolved_assembly_cuts(f.kernel,next,false,&f.live);
    state->session.commit(std::move(next));
    const auto check = [&](const assembly::AssemblyDocument& doc) {
        require(doc.find_occurrence(first)&&doc.find_occurrence(second),"Assembly cut lost a target occurrence");
        require(doc.find_occurrence(first)->calculated_source.operator->()!=nullptr&&doc.find_occurrence(second)->calculated_source.operator->()!=nullptr,"Assembly cut lost calculated target geometry");
        near(doc.find_occurrence(first)->calculated_source->volume, 118608);
        near(doc.find_occurrence(second)->calculated_source->volume, 118608);
        require(doc.find_cut(cut)->target_occurrence_ids.size() == 2, "Assembly cut lost one target");
        std::set<std::string> paths;
        for (const auto& edge : doc.build_scene().original_references.edges)
            if (!edge.reference.instance_path.empty()) paths.insert(edge.reference.instance_path);
        require(paths.contains(first_path) && paths.contains(second_path), "Repeated Part references lost occurrence identity");
    };
    check(state->session.document()); f.run("save");
    check(assembly::AssemblyDocument::load(directory / "assembly-split.asmz"));
    f.run("regenerate");state=f.live.open_assembly(assembly_id);check(state->session.document());
    require(f.live.open_part(source)->session.revision() == source_revision, "Assembly cut changed source Part history");
    near(f.live.open_part(source)->session.calculated_boundaries().back().volume, 136704);
    std::cout << "Assembly: one through cut across two separated hollow occurrences, save/reload and source ownership passed\n";
}
}
namespace {
std::set<Key> form_edges(const kernel::BodyResult& result) {
    std::set<Key> ids;
    for (const auto& edge:result.mesh.edges) {
        require(edge.reference.valid(),"FORM contains an anonymous body edge");
        require(ids.insert(key(edge.reference)).second,"FORM body edges share identity");
    }
    return ids;
}
void form_case(const fs::path& directory) {
    const auto original=document::PartDocument::load("cpp/tests/fixtures/boolean/form.prtz");
    kernel::OcctKernel cold;
    const auto operations=original.kernel_operations();
    const auto calculated=cold.evaluate_history(operations);
    require(calculated.size()==4,"FORM fixture history changed");
    for (std::size_t index=0;index<calculated.size();++index) {
        const auto& boundary=calculated[index];
        require(boundary.calculation_errors.empty(),"FORM calculation reported an error");
        require(std::ranges::all_of(boundary.mesh.triangle_references,[](const auto& face){return face.valid();}),
            "FORM contains an anonymous body face");
        // Intermediate packets deliberately retire their kernel snapshots.
        // Explicitly calculate that prefix to inspect its actual B-Rep.
        const auto prefix=boundary.kernel_shape.empty()
            ? cold.evaluate_history(std::vector<kernel::HistoryOperation>(operations.begin(),operations.begin()+index+1))
            : std::vector<kernel::BodyResult>{};
        const auto& snapshot=prefix.empty()?boundary:prefix.back();
        const auto shape=kernel::read_calculated_body_shape(snapshot);
        if(!BRepCheck_Analyzer(shape).IsValid())
            throw std::runtime_error("FORM boundary " + std::to_string(index) + " is not a valid B-Rep");
        NCollection_IndexedMap<TopoDS_Shape, TopTools_ShapeMapHasher> actual_faces;TopExp::MapShapes(shape,TopAbs_FACE,actual_faces);
        std::set<Key> face_ids;
        for(const auto& face:boundary.mesh.triangle_references)face_ids.emplace(face.owner_id,face.semantic_key);
        require(face_ids.size()==static_cast<std::size_t>(actual_faces.Extent()),"Distinct FORM body faces share an identity");
        GProp_GProps volume,area;BRepGProp::VolumeProperties(shape,volume);BRepGProp::SurfaceProperties(shape,area);
        // Re-reading rational OCCT trims changes the independent integral by
        // up to 3e-5 mm3; this does not change the calculated/persisted result.
        near(volume.Mass(),boundary.volume,1e-4);near(area.Mass(),boundary.surface_area,1e-4);
        static_cast<void>(form_edges(boundary));
    }
    const auto& input=calculated.back();
    const auto is_front=[](const auto& face) {
        return face.surface&&face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
            std::abs(face.surface->origin.y)<1e-6&&std::abs(face.surface->axis.y)>.99;
    };
    const auto oldest=std::ranges::find_if(calculated.front().mesh.triangle_references,is_front);
    const auto merged=std::ranges::find_if(calculated[2].mesh.triangle_references,is_front);
    require(oldest!=calculated.front().mesh.triangle_references.end()&&
        merged!=calculated[2].mesh.triangle_references.end()&&*merged==*oldest,
        "FORM coplanar union replaced its oldest source face identity");
    // Disconnected cap remnants are separate faces. Connected coplanar
    // regions must have no internal Boolean join in the actual B-Rep.
    const auto sweep=cold.evaluate_history({operations.begin(),operations.begin()+3}).back();
    const auto sweep_shape=kernel::read_calculated_body_shape(sweep);
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> adjacency;
    TopExp::MapShapesAndAncestors(sweep_shape,TopAbs_EDGE,TopAbs_FACE,adjacency);
    NCollection_IndexedDataMap<TopoDS_Shape, NCollection_List<TopoDS_Shape>, TopTools_ShapeMapHasher> solids;
    TopExp::MapShapesAndAncestors(sweep_shape,TopAbs_FACE,TopAbs_SOLID,solids);
    for(int i=1;i<=adjacency.Extent();++i) {
        const auto& faces=adjacency.FindFromIndex(i);if(faces.Extent()!=2)continue;
        NCollection_List<TopoDS_Shape>::Iterator it(faces);
        const auto first_face=it.Value();it.Next();
        if(first_face.IsSame(it.Value()))continue;
        const auto& first_solids=solids.FindFromKey(first_face);
        const auto& second_solids=solids.FindFromKey(it.Value());
        if(first_solids.Extent()!=1||second_solids.Extent()!=1||!first_solids.First().IsSame(second_solids.First()))continue;
        const BRepAdaptor_Surface a(TopoDS::Face(first_face));
        const BRepAdaptor_Surface b(TopoDS::Face(it.Value()));
        if(a.GetType()!=GeomAbs_Plane||b.GetType()!=GeomAbs_Plane)continue;
        if(std::abs(a.Plane().Location().Y())>1e-6||std::abs(a.Plane().Axis().Direction().Y())<.99)continue;
        auto normal_a=a.Plane().Axis().Direction(),normal_b=b.Plane().Axis().Direction();
        if(!a.Plane().Position().Direct())normal_a.Reverse();
        if(!b.Plane().Position().Direct())normal_b.Reverse();
        if(first_face.Orientation()==TopAbs_REVERSED)normal_a.Reverse();
        if(it.Value().Orientation()==TopAbs_REVERSED)normal_b.Reverse();
        require(normal_a.Dot(normal_b)<1-1e-12||
            a.Plane().Distance(b.Plane().Location())>1e-7,
            "FORM Sweep retained an internal coplanar join edge");
    }
    for(const auto& edge:input.mesh.edges)if(!edge.parameter_seam&&!edge.overlay&&!edge.construction)for(const auto& point:edge.points) {
        const bool on_mesh=std::ranges::any_of(input.mesh.vertices,[&](const auto& vertex) {
            return std::hypot(point.x-vertex.x,point.y-vertex.y,point.z-vertex.z)<1e-9;
        });
        require(on_mesh,"FORM displayed edge sample does not match its supporting face mesh");
    }
    near(input.volume,18497.263565864777);near(input.surface_area,8563.084389);
    const auto ids=form_edges(input);
    const auto file=directory/"form.prtz";original.save(file,calculated);
    Fixture f(directory);f.run("open",{{"path",file.generic_string()}});
    require(form_edges(f.result())==ids,"FORM native reload replaced edge identities");
    f.run("regenerate");require(form_edges(f.result())==ids,"FORM regeneration replaced edge identities");
    const std::string cutter="01a1128b1f7a74f1b43389f983258e0d";
    const std::array lengths{4.71456615785608,10.,7.83706245628,29.8862466484,18.7992868721026};
    const auto edges=f.result().mesh.edges;
    std::array<int,5> counts{};
    for (const auto& edge:edges) {
        if(edge.reference.owner_id!=cutter||!edge.measured_length)continue;
        const auto length=std::ranges::find_if(lengths,[&](double value){return std::abs(value-*edge.measured_length)<1e-5;});
        if(length==lengths.end())continue;
        ++counts[static_cast<std::size_t>(length-lengths.begin())];
        const auto route=f.run("edge_treatment.route",{{"seed",ref(edge.reference)}});
        require(!route.at("edges").empty(),"FORM edge route is not selectable");
        for(const double radius:{.05,.1}) {
            const auto id=f.run("fillet.create",{{"radius_mm",radius},
                {"routes",Json::array({Json{{"edges",Json::array({ref(edge.reference)})}}})}}).at("container").get<std::string>();
            require(std::abs(f.volume()-input.volume)>1e-6,"FORM Fillet did not alter geometry");
            require(f.result().calculation_errors.empty(),"FORM Fillet calculation failed");
            const auto treated_volume=f.volume();
            f.run("undo");near(f.volume(),input.volume);require(form_edges(f.result())==ids,"Fillet Undo lost input identity");
            f.run("redo");near(f.volume(),treated_volume);
            f.run("save");std::vector<kernel::BodyResult> saved;
            const auto reopened=document::PartDocument::load(file,&saved);
            require(reopened.find_container(id)->edge_treatment.routes[0][0]==edge.reference,"Saved FORM Fillet lost its selected edge");
            near(saved.back().volume,treated_volume);
            const auto revision=f.state().session.revision();
            f.run("regenerate");near(f.volume(),treated_volume);
            if(f.state().session.revision()!=revision)f.run("undo");
            f.run("undo");near(f.volume(),input.volume);
        }
    }
    if(!std::ranges::all_of(counts,[](int count){return count==2;})) {
        std::ostringstream detail;
        detail<<"FORM no longer covers all ten ambiguous edges:";
        for(const auto count:counts)detail<<' '<<count;
        throw std::runtime_error(detail.str());
    }
    std::map<Key,kernel::FaceReference> faces;
    for(const auto& face:input.mesh.triangle_references)
        if(face.semantic_key.starts_with("boolean:subtract:split-face:from:")&&face.surface&&
            face.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
            std::abs(face.surface->origin.y)<1e-6&&std::abs(face.surface->axis.y)>.99)
            faces.emplace(Key{face.owner_id,face.semantic_key},face);
    require(faces.size()==2,"FORM does not expose both disconnected front faces");
    for(const auto& [id,face]:faces) {
        const auto shell=f.run("surface_shell.create",{{"faces",Json::array({Json{{"owner",face.owner_id},{"key",face.semantic_key}}})}}).at("container").get<std::string>();
        near(f.volume(),0);
        require(f.result().surface_area<input.surface_area,"FORM surface extraction did not isolate its selected front face");
        f.run("save");std::vector<kernel::BodyResult> saved;
        const auto reopened=document::PartDocument::load(file,&saved);
        require(reopened.find_container(shell)->shell.selected_faces==std::vector<kernel::FaceReference>{face},"FORM saved the wrong front face");
        const auto area=f.result().surface_area;f.run("undo");near(f.volume(),input.volume);
        f.run("redo");near(f.result().surface_area,area);f.run("undo");
    }
    auto changed=*f.state().session.document().find_container(cutter);
    changed.feature.sides[1].length=51.;
    workspace::commit_profile(f.live,f.kernel,f.live.active_document_id(),changed,workspace::ProfileEditMode::Replace);
    near(f.volume(),input.volume);require(form_edges(f.result())==ids,"Changing cutter length replaced surviving FORM edge identities");
    f.run("undo");require(form_edges(f.result())==ids,"Length Undo changed FORM edge identities");
    std::cout<<"FORM: valid B-Rep, all face/edge identities, ten ambiguous edges at two radii, front-face extraction, native reload, regeneration, Undo/Redo and feature length passed\n";
}
}
int main(int argc, char** argv) { try {
    const auto root = fs::canonical(fs::temp_directory_path());
    const auto directory = root / ("zima-boolean-fragments-" + document::PartDocument::create_default().document_id);
    require(fs::create_directory(directory), "Cannot create test directory");
    if(argc==3&&std::string(argv[1])=="--list-treatments") {
        list_actual_edge_treatments(argv[2]);
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    if(argc==4&&(std::string_view(argv[1])=="--actual-treatment"||
                 std::string_view(argv[1])=="--actual-treatment-cut")) {
        actual_edge_treatment_case(argv[2],argv[3],
            std::string_view(argv[1])=="--actual-treatment-cut");
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    if(argc>1&&std::string(argv[1])=="--assembly-only") {
        assembly_targets(directory);
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    if(argc>1&&std::string(argv[1])=="--form-only") {
        form_case(directory);
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    if(argc>1&&std::string(argv[1])=="--bounded-only") {
        bounded_fillet_recovery();
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    if(argc>1&&std::string(argv[1])=="--zima-fragments-only") {
        zima_fragment_survival();
        require(directory.parent_path()==root,"Invalid test cleanup path");fs::remove_all(directory);return 0;
    }
    for (const auto* name : {"open", "closed", "offset", "shell", "three-solids", "solid"}) exercise(directory, name);
    split_again(directory);
    bounded_fillet_recovery();
    zima_fragment_survival();
    if(argc<2||std::string(argv[1])!="--part-only")assembly_targets(directory);
    require(directory.parent_path() == root, "Invalid test cleanup path"); fs::remove_all(directory);
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; } }
