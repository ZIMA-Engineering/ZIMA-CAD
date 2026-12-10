#include <zima/command_host/host.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/drawing_projection.hpp>
#include "profile_command_fixture.hpp"
#include "drawing_rounded_boundary_fixture.hpp"
#include "drawing_rotational_dimension_fixture.hpp"
#include <cmath>
#include <iostream>
#include <numbers>
#include <cstdlib>
#include <fstream>
using namespace zima;
using commands::Json;
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
#include "drawing_surface_contour_tests.inc"
#include "drawing_symmetric_dimension_tests.inc"
void repair_copied_annotations(const std::filesystem::path& input,const std::string& previous,const std::filesystem::path& output,bool local_primary=false) {
    require(std::filesystem::absolute(input).lexically_normal()!=std::filesystem::absolute(output).lexically_normal(),"Repair output must be an independent file");
    auto document=drawing::DrawingDocument::load(input);unsigned repaired=0;
    for(auto& sheet:document.sheets)for(auto& view:sheet.views) {
        std::set<drawing::ModelAnnotationReference> authored;
        for(const auto& item:view.model_annotations)if(item.source.document_id==previous) {
            auto source=item.source;source.document_id=view.source_document_id;authored.insert(std::move(source));
        }
        // Retain the authored visibility/layout, replacing only the fresh
        // default duplicate produced when its old owner became unresolved.
        std::erase_if(view.model_annotations,[&](const auto& item){return item.source.document_id!=previous&&authored.contains(item.source);});
        for(auto& item:view.model_annotations)if(item.source.document_id==previous){item.source.document_id=view.source_document_id;++repaired;}
    }
    if(local_primary) {
        const auto local=document.source_path.filename();
        require(!local.empty()&&std::filesystem::exists(output.parent_path()/local),"Local primary model is unavailable beside Drawing output");
        document.source_path=local;
        for(auto& source:document.sources)if(source.document_id==document.source_document_id)source.source_path=local;
        for(auto& sheet:document.sheets) {
            for(auto& view:sheet.views)if(view.source_document_id==document.source_document_id)view.source_path=local;
            for(auto& row:sheet.bom_rows)if(row.source_document_id==document.source_document_id)row.source_path=local;
        }
    }
    require(repaired>0,"No requested copied-source annotations found");document.save(output);
    require(drawing::DrawingDocument::load(output).document_id==document.document_id,"Annotation repair changed Drawing identity");
    std::cout<<"Rebound "<<repaired<<" authored model annotations without changing Drawing layout\n";
}
void compare_authored_parts(const std::filesystem::path& first,const std::filesystem::path& second) {
    if(first.extension()==".asmz") {
        auto original=assembly::AssemblyDocument::load(first);const auto updated=assembly::AssemblyDocument::load(second);
        workspace::apply_relation_parameters(original,assembly::physical_values(updated));
        const auto before=original.serialized(),after=updated.serialized();
        if(before!=after)throw std::runtime_error("Assembly template definition changed: "+Json::diff(before,after).dump());
        std::cout<<"Assembly template authored definition preserved; Relations evaluated\n";return;
    }
    std::vector<kernel::BodyResult> old_geometry,new_geometry;
    auto original=document::PartDocument::load(first,&old_geometry);const auto updated=document::PartDocument::load(second,&new_geometry);
    workspace::apply_relation_parameters(original,document::physical_values(original,new_geometry));
    auto before=original.serialized(),after=updated.serialized();unsigned refreshed_bounds=0;
    before.erase("calculation_definition_fingerprint");after.erase("calculation_definition_fingerprint");
    for(std::size_t i=0;i<original.history.size()&&i<updated.history.size();++i)
        if(original.history[i].feature_kind==document::FeatureKind::ShaftThread&&updated.history[i].feature_kind==document::FeatureKind::ShaftThread) {
            const auto& previous=original.history[i].shaft_thread.cylinder;const auto& current=updated.history[i].shaft_thread.cylinder;
            if(previous==current&&previous.surface&&current.surface) {
                auto old_support=*previous.surface,new_support=*current.surface;
                new_support.axial_min=old_support.axial_min;new_support.axial_max=old_support.axial_max;
                if(old_support==new_support)for(const auto* field:{"min","max"}) {
                    auto& value=after["history"][i]["cylinder"]["surface"][field];
                    const auto& old=before["history"][i]["cylinder"]["surface"][field];
                    if(value!=old){value=old;++refreshed_bounds;}
                }
            }
        }
    if(before!=after)throw std::runtime_error("Authored Part definitions differ: "+Json::diff(before,after).dump());
    if(!old_geometry.empty()&&!new_geometry.empty()) {
        const auto& a=old_geometry.back();const auto& b=new_geometry.back();
        require(std::abs(a.volume-b.volume)<1e-8*std::max(1.,std::abs(a.volume))&&
            std::abs(a.surface_area-b.surface_area)<1e-8*std::max(1.,std::abs(a.surface_area)),"Calculated volume or area changed");
        const auto identities=[](const auto& geometry) {
            std::set<std::tuple<std::string,std::string,std::string>> faces,edges;
            for(const auto& face:geometry.triangle_references)if(face.valid())faces.emplace(face.owner_id,face.semantic_key,face.instance_path);
            for(const auto& edge:geometry.edges)if(edge.reference.valid())edges.emplace(edge.reference.owner_id,edge.reference.semantic_key,edge.reference.instance_path);
            return std::pair{faces,edges};
        };
        require(identities(a.mesh.original_references)==identities(b.mesh.original_references),"Original face or edge reference identities changed");
    }
    std::cout<<"Authored fields and original references preserved; Relations evaluated; "<<refreshed_bounds<<" derived Thread support bounds refreshed\n";
}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.message);return result;
}
void verify_actual_shaft_rounding(const kernel::OcctKernel& kernel,std::filesystem::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {return command_host::Settings{{std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/templates","START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","rounded-shaft"}});
    test::circular_commands([&](const char* command,Json arguments){return run(host,command,std::move(arguments));},{{"radius_mm",10},{"height_mm",40}});
    const auto part_id=live.active_document_id();
    const auto& input=live.open_part(part_id)->session.calculated_boundaries().back().mesh;
    const auto ring=std::ranges::find_if(input.edges,[](const auto& edge){return edge.reference.valid()&&edge.points.size()>5&&std::ranges::all_of(edge.points,[](const auto& p){return std::abs(p.z-40)<1e-7;});});
    require(ring!=input.edges.end(),"Actual shaft has no native top rim");
    const auto fillet=run(host,"fillet.create",{{"radius_mm",1},{"routes",Json::array({Json{{"edges",Json::array({Json{{"owner",ring->reference.owner_id},{"key",ring->reference.semantic_key}}})}}})}}).data.at("container").get<std::string>();
    std::set<std::pair<std::string,std::string>> expected;
    drawing::DrawingDocument saved;
    unsigned measurements{},shaft_diameters{};
    for(double radius:{1.,2.5,1.5}) {
        run(host,"fillet.set",{{"container",fillet},{"radius_mm",radius}});
        require(live.open_part(part_id)->session.calculated_boundaries().back().calculation_errors.empty(),"Actual shaft rounding did not calculate");
        for(int facing:{1,-1}) {
            drawing::DrawingView view;view.id="actual-shaft-view";view.name="Rounded shaft";view.source_document_id=part_id;
            view.source_path=directory/"rounded-shaft.prtz";view.camera={{double(facing),0,0},{0,0,1},{0,double(facing),0}};
            workspace::DrawingProjection projection(&live,{});projection.project(view,{.interactive=true});
            std::set<std::pair<std::string,std::string>> references;
            std::vector<drawing::DrawingDimension> dimensions;
            for(const auto& curve:drawing::projected_measurement_curves(view))if(curve.source.semantic_key.starts_with("drawing-contour:")&&curve.circular) {
                references.emplace(curve.source.owner_id,curve.source.semantic_key);
                for(auto kind:{drawing::DrawingDimensionKind::Radius,drawing::DrawingDimensionKind::Diameter}) {
                    auto dimension=drawing::make_drawing_dimension(view.id,kind);
                    dimension.attachments={{drawing::DimensionAttachmentKind::CurvePoint,curve.source,{},.5}};
                    for(auto delta:std::array{drawing::Point2{1,2},drawing::Point2{-2,-1},drawing::Point2{1,-1}}) {
                        drawing::refresh_drawing_dimension(view,dimension);drawing::drag_drawing_dimension(view,dimension,0,0,delta);
                        const auto result=drawing::evaluate_drawing_dimension(view,dimension);
                        require(result.state==drawing::MeasurementState::Resolved&&std::abs(result.presentations.front().value-radius*(kind==drawing::DrawingDimensionKind::Diameter?2:1))<1e-7,"Actual shaft fillet arc lost its exact R/diameter during editing");
                    }
                    dimensions.push_back(std::move(dimension));++measurements;
                }
            }
            require(references.size()==2,"Actual rounded shaft has no two exact selectable fillet arcs");
            unsigned generators{};
            for(const auto& curve:drawing::projected_measurement_curves(view))
                if(curve.source.semantic_key.starts_with("drawing-contour:")&&curve.diameter_offset) {
                    drawing::MeasurementPickRequest request;request.circles_only=true;request.cylinder_diameters=true;
                    const auto middle=curve.points[curve.points.size()/2];
                    const auto picks=drawing::measurement_candidates(view,middle,.01,request);
                    const auto pick=std::ranges::find_if(picks,[&](const auto& p){return p.attachment.reference==curve.source;});
                    require(pick!=picks.end(),"Rounded shaft cylinder silhouette cannot be selected for diameter");
                    auto dimension=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Diameter);
                    dimension.attachments[0]=pick->attachment;
                    for(auto delta:std::array{drawing::Point2{1,2},drawing::Point2{-2,-1},drawing::Point2{1,-1}}) {
                        drawing::refresh_drawing_dimension(view,dimension);drawing::drag_drawing_dimension(view,dimension,0,0,delta);
                        const auto result=drawing::evaluate_drawing_dimension(view,dimension);
                        require(result.state==drawing::MeasurementState::Resolved&&std::abs(result.presentations.front().value-20)<1e-7&&
                            drawing::drawing_dimension_text(dimension,result.presentations.front())=="⌀20",
                            "Cylinder diameter was confused with its end fillet diameter");
                    }
                    dimensions.push_back(std::move(dimension));++generators;++shaft_diameters;
                }
            require(generators==2,"Rounded shaft lost either cylindrical diameter silhouette");
            if(expected.empty())expected=references;else require(references==expected,"Changing actual shaft rounding replaced its contour identities");
            saved=drawing::DrawingDocument::create_default();saved.source_document_id=part_id;saved.source_path=view.source_path;
            saved.sheets.front().views={view};saved.sheets.front().dimensions=std::move(dimensions);
        }
    }
    run(host,"save");
    const auto file=directory/"rounded-shaft.drwz";saved.save(file);
    const auto reopened=drawing::DrawingDocument::load(file);
    for(const auto& dimension:reopened.sheets.front().dimensions) {
        const auto result=drawing::evaluate_drawing_dimension(reopened.sheets.front().views.front(),dimension);
        if(result.state!=drawing::MeasurementState::Resolved) {
            std::cerr<<"Reopen failed: "<<dimension.attachments.front().reference.semantic_key<<" "<<result.message<<'\n';
            for(const auto& c:drawing::projected_measurement_curves(reopened.sheets.front().views.front()))
                if(c.source.semantic_key.starts_with("drawing-"))std::cerr<<"Reopened curve "<<c.source.semantic_key<<" line="<<c.line<<" diameter="<<bool(c.diameter_offset)<<'\n';
        }
        require(result.state==drawing::MeasurementState::Resolved,"Actual shaft fillet dimension did not reopen");
    }
    std::cout<<"Actual native shaft Fillet: "<<measurements<<" R/diameter checks, repeated radius changes, label drags, stable references and native reopen passed\n";
    std::cout<<"Rounded shaft cylinder diameter: "<<shaft_diameters<<" side/facing/fillet-radius checks passed\n";
}
void verify(const kernel::OcctKernel& kernel,std::filesystem::path directory) {
    verify_symmetric_dimensions(directory);
    verify_surface_contours(directory);
    verify_actual_shaft_rounding(kernel,directory);
    for(const auto kind:{drawing::DrawingDimensionKind::Linear,drawing::DrawingDimensionKind::Chain})
    for(const bool vertical:{false,true})for(const int side:{-1,1}) {
        const kernel::EdgeReference reference{"clearance","datum",{}};
        const auto make=[&](double length,double radius) {
            kernel::ViewerMesh m;
            m.edges={{{{0,-radius,0},{length,-radius,0},{length,radius,0},{0,radius,0},{0,-radius,0}},{"clearance","outline",{}}},
                {vertical?std::vector<kernel::Vec3>{{0,-radius,0},{0,radius,0}}:std::vector<kernel::Vec3>{{0,0,0},{length,0,0}},reference}};
            auto v=drawing::DrawingDocument::create_view("clearance","unavailable.prtz",m);v.camera={{1,0,0},{0,1,0},{0,0,1}};v.scale=2;
            drawing::capture_measurement_geometry(v,m);v.projected_edges=drawing::project_edges(m,v.camera);return v;
        };
        auto view=make(10,1);auto dimension=drawing::make_drawing_dimension(view.id,kind);
        dimension.direction=vertical?drawing::DimensionDirection::Vertical:drawing::DimensionDirection::Horizontal;
        dimension.attachments={{drawing::DimensionAttachmentKind::CurvePoint,reference,{},0},{drawing::DimensionAttachmentKind::CurvePoint,reference,{},1}};
        drawing::place_drawing_dimension(view,dimension,0,vertical?drawing::Point2{side<0?-2.5:12.5,0}:drawing::Point2{5,side*3.5});
        for(const auto [length,radius]:std::array{std::pair{20.,2.},std::pair{40.,4.},std::pair{12.,1.}}) {
            auto next=make(length,radius);next.id=view.id;
            drawing::retain_drawing_dimension_clearance(view,next,dimension);drawing::refresh_drawing_dimension(next,dimension);
            const auto result=drawing::evaluate_drawing_dimension(next,dimension);require(result.state==drawing::MeasurementState::Resolved,"Resized view lost dimension reference");
            const auto& value=result.presentations.front();const double actual=vertical?value.line_first.x:value.line_first.y;
            const double expected=vertical?(side<0?-2.5:length+2.5):side*(radius+2.5);
            require(std::abs(actual-expected)<1e-8,"Resized view did not preserve 5 mm paper clearance");
            require(std::abs(value.value-(vertical?2*radius:length))<1e-8,"Resized dimension value is incorrect");
            auto copy=dimension;drawing::retain_drawing_dimension_clearance(next,next,copy);require(copy==dimension,"Unchanged view moved a dimension");
            view=std::move(next);
        }
    }
    auto doc=drawing::DrawingDocument::create_default();kernel::ViewerMesh mesh;
    const kernel::EdgeReference first{"profile","first","assembly/one"},second{"profile","second","assembly/one"},circle{"profile","circle","assembly/one"};
    mesh.edges={{{{0,0,0},{20,0,0}},first},{{{0,0,0},{10,10*std::sqrt(3.),0}},second}};
    kernel::ViewerEdge circular;circular.reference=circle;
    for(int i=0;i<=96;++i){const auto angle=i*2*std::numbers::pi/96;circular.points.push_back({5*std::cos(angle),5*std::sin(angle),0});}mesh.edges.push_back(circular);
    auto view=drawing::DrawingDocument::create_view("source","missing.prtz",mesh,drawing::ViewOrientation::Top);
    view.camera={{1,0,0},{0,1,0},{0,0,1}};
    auto angle=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Angular);
    angle.attachments={{drawing::DimensionAttachmentKind::Line,first,{},.5},{drawing::DimensionAttachmentKind::Line,second,{},.5}};
    drawing::refresh_drawing_dimension(view,angle);
    auto broken=drawing::make_drawing_dimension(view.id,drawing::DrawingDimensionKind::Angular);
    broken.attachments=angle.attachments;drawing::refresh_drawing_dimension(view,broken);broken.attachments[1].reference.instance_path="assembly/missing";
    auto tilted=drawing::DrawingDocument::create_view("source","missing.prtz",mesh,drawing::ViewOrientation::Front);tilted.camera={{1,0,0},{0,0,1},{0,1,0}};
    auto hidden=drawing::make_drawing_dimension(tilted.id,drawing::DrawingDimensionKind::Radius);hidden.attachments={{drawing::DimensionAttachmentKind::CurvePoint,circle,{},.5}};
    doc.sheets.front().views={view,tilted};doc.sheets.front().dimensions={angle,broken,hidden};
    workspace::Workspace live;live.add_drawing(doc,directory/"dimensions.drwz");live.activate(doc.document_id);live.display_top_level(doc.document_id);
    command_host::Host host(live,kernel,directory);auto* state=live.open_drawing(doc.document_id);
    const auto revision=state->revision(),generation=state->data_generation();const auto cache=state->document().find_view(view.id)->measurement_geometry;
    const auto listed=run(host,"drawing.dimension.list",{{"limit",2}}).data;
    require(listed.at("total")==3&&listed.at("items").size()==2,"Dimension query limit changed total");
    const auto valid=run(host,"drawing.dimension.get",{{"dimension",angle.id}}).data;
    require(valid.at("state")=="resolved"&&std::abs(valid.at("measurements")[0].at("value").get<double>()-60)<1e-6&&valid.at("measurements")[0].at("text")=="60°","Angular query lost exact value or units");
    require(valid.at("attachments")[0].at("reference").at("instance_path")=="assembly/one","Query lost occurrence reference");
    const auto invalid=run(host,"drawing.dimension.get",{{"dimension",broken.id}}).data;
    require(invalid.at("state")=="unresolved"&&invalid.at("measurements")[0].at("last_valid")==true&&invalid.at("measurements")[0].at("text")=="60°"&&!invalid.at("resolved_attachments")[1].get<bool>(),"Broken query lost last value or reported a valid reference");
    const auto concealed=run(host,"drawing.dimension.get",{{"dimension",hidden.id}}).data;
    require(concealed.at("state")=="hidden"&&concealed.at("measurements").empty(),"Hidden radial projection reported a visible measurement");
    require(state->revision()==revision&&state->data_generation()==generation&&state->document().find_view(view.id)->measurement_geometry==cache,"Read query changed document or geometry");
    require(run(host,"drawing.dimension.list",{{"view",view.id}}).data.at("total")==2,"View filter lost dimensions");
    require(!host.execute({{"command","drawing.dimension.delete"},{"arguments",{{"dimension","missing"}}}}).ok&&state->revision()==revision,"Invalid delete changed history");
    const auto allocations=state->document().dimension_identifiers.allocation_count();
    run(host,"drawing.dimension.delete",{{"dimension",broken.id}});
    require(state->document().sheets.front().dimensions.size()==2&&state->document().sheets.front().dimensions.front()==angle&&state->document().dimension_identifiers.allocation_count()==allocations,"Delete affected another dimension or recycled identifiers");
    run(host,"undo");require(state->document().sheets.front().dimensions[1]==broken,"Undo lost invalid reference, layout or last value");
    run(host,"redo");run(host,"save");const auto loaded=drawing::DrawingDocument::load(directory/"dimensions.drwz");
    require(loaded.sheets.front().dimensions.size()==2&&loaded.sheets.front().dimensions.front()==angle,"Deletion did not persist");
    const auto attach=[](kernel::EdgeReference r,const char* kind="line",double parameter=.5){return Json{{"kind",kind},{"reference",{{"owner",r.owner_id},{"key",r.semantic_key},{"instance_path",r.instance_path}}},{"parameter",parameter}};};
    const auto created=run(host,"drawing.dimension.create",{{"view",view.id},{"kind","angular"},{"attachments",Json::array({attach(first),attach(second)})}}).data;
    const auto created_id=created.at("dimension").get<std::string>(),segment_id=created.at("segments")[0].at("segment").get<std::string>();
    require(created.at("measurements")[0].at("text")=="60°","CLI create did not calculate angle");
    const auto sector=run(host,"drawing.dimension.set",{{"dimension",created_id},{"placements",Json::array({Json::array({-10,10})})},{"style",{{"decimals",2},{"prefix","A="}}}}).data;
    require(sector.at("measurements")[0].at("text")=="A=120°"&&sector.at("segments")[0].at("segment")==segment_id,"Angle placement lost sector or stable identity");
    const auto no_op_revision=state->revision();require(run(host,"drawing.dimension.set",{{"dimension",created_id}}).data.at("changed")==false&&state->revision()==no_op_revision,"Empty dimension edit created history");
    const auto before_bad=state->document();auto absent=second;absent.instance_path="assembly/wrong";
    require(!host.execute({{"command","drawing.dimension.set"},{"arguments",{{"dimension",created_id},{"attachments",Json::array({attach(first),attach(absent)})}}}}).ok&&state->revision()==no_op_revision,"Invalid reference edit committed");
    require(!host.execute({{"command","drawing.dimension.set"},{"arguments",{{"dimension",created_id},{"style",{{"decimals",13}}}}}}).ok,"Invalid text precision accepted");
    require(!host.execute({{"command","drawing.dimension.set"},{"arguments",{{"dimension",created_id},{"layouts",Json::array({Json{{"unknown",2}}})}}}}).ok,"Unknown layout field accepted");
    require(!host.execute({{"command","drawing.dimension.create"},{"arguments",{{"view",view.id},{"kind","angular"},{"attachments",Json::array({attach(first),attach(first)})}}}}).ok,"Duplicate angular references accepted");
    require(state->document().sheets.front().dimensions==before_bad.sheets.front().dimensions,"Failed edit modified the document");
    auto broken_doc=state->document();auto& damaged=broken_doc.sheets.front().dimensions.back();damaged.attachments[1].reference=absent;state->commit(std::move(broken_doc));
    const auto repaired=run(host,"drawing.dimension.set",{{"dimension",created_id},{"attachments",Json::array({attach(first),attach(second)})}}).data;
    require(repaired.at("state")=="resolved"&&repaired.at("dimension")==created_id,"Reference repair lost identity");
    const auto chain=run(host,"drawing.dimension.create",{{"view",view.id},{"attachments",Json::array({attach(first,"curve_point",0),attach(first,"curve_point",.5)})}}).data;
    const auto chain_id=chain.at("dimension").get<std::string>(),old_segment=chain.at("segments")[0].at("segment").get<std::string>();
    const auto extended=run(host,"drawing.dimension.extend",{{"dimension",chain_id},{"attachment",attach(first,"curve_point",1)}}).data;
    require(extended.at("kind")=="chain"&&extended.at("segments").size()==2&&extended.at("segments")[0].at("segment")==old_segment,"Appending chain changed existing segment");
    const auto prepended=run(host,"drawing.dimension.extend",{{"dimension",chain_id},{"attachment",attach(second,"curve_point",1)},{"at_first",true}}).data;
    require(prepended.at("segments").size()==3&&prepended.at("segments")[1].at("segment")==old_segment&&prepended.at("anchor_attachment")==1,"Prepending chain lost original segment or anchor");
    run(host,"undo");require(run(host,"drawing.dimension.get",{{"dimension",chain_id}}).data.at("segments").size()==2,"Chain extension Undo failed");
    run(host,"redo");run(host,"save");
    const auto edited=drawing::DrawingDocument::load(directory/"dimensions.drwz");require(edited.sheets.front().dimensions==state->document().sheets.front().dimensions,"Created/edited dimensions did not roundtrip");

}
}
int main(int argc,char** argv) {
    try {
        if(argc==4&&std::string_view(argv[1])=="--verify-drawing-files") {
            std::ifstream input(std::filesystem::u8path(argv[2]));nlohmann::json files;input>>files;
            const auto directory=std::filesystem::u8path(argv[3]);std::filesystem::create_directories(directory);unsigned count{},dimensions{};
            for(const auto& item:files) {
                const auto document=drawing::DrawingDocument::load(std::filesystem::u8path(item.get<std::string>()));
                const auto output=directory/"roundtrip.drwz";document.save(output);
                const auto loaded=drawing::DrawingDocument::load(output);
                require(document.sheets.size()==loaded.sheets.size(),"Factory Drawing lost sheets");
                for(std::size_t s=0;s<document.sheets.size();++s) {
                    require(document.sheets[s].dimensions==loaded.sheets[s].dimensions,"Factory Drawing dimension identity/layout changed");
                    for(const auto& dimension:document.sheets[s].dimensions) {
                        const auto a=drawing::evaluate_drawing_dimension(*document.find_view(dimension.view_id),dimension);
                        const auto b=drawing::evaluate_drawing_dimension(*loaded.find_view(dimension.view_id),dimension);
                        require(a.state==b.state&&a.presentations==b.presentations,"Factory Drawing measurement changed on reopen");++dimensions;
                    }
                }
                std::cout<<"Drawing roundtrip "<<++count<<" "<<item.get<std::string>()<<std::endl;
            }
            std::cout<<count<<" factory Drawings and "<<dimensions<<" dimensions preserved through native save/reopen\n";return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--verify-shaft-drawing") {
            const auto doc=drawing::DrawingDocument::load(std::filesystem::u8path(argv[2]));
            unsigned sides{},circles{};
            for(const auto& sheet:doc.sheets)for(const auto& view:sheet.views) {
                for(const auto& curve:drawing::projected_measurement_curves(view))if(curve.diameter_offset||curve.source.semantic_key=="gear:pitch-circle") {
                    const auto fragments=drawing::measurement_reference_geometry(view,curve.source);
                    if(curve.diameter_offset&&std::abs(std::hypot(curve.diameter_offset->x,curve.diameter_offset->y)-100.)>1e-8)continue;
                    require(!fragments.empty(),"User shaft/pitch reference has no pickable displayed fragment");
                    for(const auto& fragment:fragments)if(fragment.size()>1)for(double fraction:{.23,.51,.79}) {
                        drawing::MeasurementPickRequest request;request.automatic_dimension=true;
                        const auto p=curve.circular?fragment[std::size_t(fraction*(fragment.size()-1))]:drawing::Point2{
                            (1-fraction)*fragment.front().x+fraction*fragment.back().x,(1-fraction)*fragment.front().y+fraction*fragment.back().y};
                        const auto picks=drawing::measurement_candidates(view,p,.1,request);
                        const auto found=std::ranges::find_if(picks,[&](const auto& c){return c.attachment.reference==curve.source;});
                        require(found!=picks.end(),"User shaft/pitch cannot be picked by the automatic dimension command");
                        if(curve.circular)require(drawing::automatic_dimension_kind(view,found->attachment)==drawing::DrawingDimensionKind::Diameter,"User pitch circle did not select diameter");
                    }
                    if(curve.circular)++circles;else ++sides;
                }
            }
            require(sides>=8&&circles>=1,"User drawing is missing expected shaft sides/pitch circle");
            std::cout<<"User drawing: "<<sides<<" shaft sides and "<<circles<<" pitch circles pickable at three locations each\n";
            return 0;
        }
        if(argc==3&&std::string_view(argv[1])=="--verify-bolt-head") {
            const auto path=std::filesystem::u8path(argv[2]);auto doc=drawing::DrawingDocument::load(path);
            auto& view=doc.sheets.front().views.front();
            require(bool(view.output_source),"Bolt drawing has no embedded calculated source");
            unsigned head=0;
            for(const auto& curve:drawing::projected_measurement_curves(view))
                if(curve.source.semantic_key.starts_with("drawing-contour:")&&curve.line&&curve.points.front().x<-.1) {
                    const auto p=curve.points.front(),q=curve.points.back();
                    drawing::MeasurementPickRequest request;request.lines_only=true;
                    drawing::MeasurementPicker picker;
                    for(int mode=0;mode<2;++mode)for(int step=1;step<100;++step) {
                        request.lines_only=mode==0;
                        const double t=step/100.;
                        const drawing::Point2 cursor{p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t};
                        const auto picks=picker.candidates(view,cursor,.01,request);
                        if(!std::ranges::any_of(picks,[&](const auto& pick){return pick.attachment.reference==curve.source;}))
                            throw std::runtime_error("Head contour hover rejected at fraction "+std::to_string(t)+" mode "+std::to_string(mode));
                    }
                    ++head;std::cout<<"Head contour "<<p.x<<","<<p.y<<" -> "<<q.x<<","<<q.y<<"\n";
                }
            require(head==2,"Both exact head chamfer contours are missing");
            std::cout<<"Actual bolt head: "<<head<<" exact selectable contours; source file unchanged\n";return 0;
        }
        if(argc==4&&std::string_view(argv[1])=="--compare-authored-parts") {
            compare_authored_parts(std::filesystem::u8path(argv[2]),std::filesystem::u8path(argv[3]));return 0;
        }
        if((argc==5||argc==6)&&std::string_view(argv[1])=="--repair-copied-annotations") {
            require(argc==5||std::string_view(argv[5])=="--local-primary","Unknown annotation repair option");
            repair_copied_annotations(std::filesystem::u8path(argv[2]),argv[3],std::filesystem::u8path(argv[4]),argc==6);return 0;
        }
        kernel::OcctKernel kernel;
        const auto root=std::filesystem::canonical(std::filesystem::temp_directory_path());
        const auto dir=root/("zima-dimensions-"+document::PartDocument::create_default().document_id);
        std::filesystem::create_directory(dir);verify(kernel,dir);
        require(dir.parent_path()==root,"Unsafe cleanup");
        if(std::getenv("ZIMA_RETAIN_SHAFT_FIXTURE"))std::cout<<"Retained native shaft GUI fixture: "<<dir.string()<<"\n";
        else std::filesystem::remove_all(dir);
        std::cout<<"Measured dimension queries, original references, unresolved values, deletion and history passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
