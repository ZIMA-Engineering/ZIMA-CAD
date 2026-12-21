#include <zima/document/unified_profile.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <cmath>
#include <iostream>
#include <set>
using namespace zima;
using namespace zima::document;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
auto references(const kernel::BodyResult& body) {
    std::set<std::string> ids;
    for(const auto& face:body.mesh.triangle_references)
        if(face.valid())ids.insert("face:"+face.owner_id+":"+face.semantic_key);
    for(const auto& edge:body.mesh.edges)
        if(edge.reference.valid())ids.insert("edge:"+edge.reference.owner_id+":"+edge.reference.semantic_key);
    return ids;
}
void compare(const kernel::BodyResult& before,const kernel::BodyResult& after) {
    const auto near=[](double a,double b){return std::abs(a-b)<=1.e-8*std::max(1.,std::abs(a));};
    require(before.calculation_errors.empty()&&after.calculation_errors.empty(),"Unresolved calculation");
    require(near(before.volume,after.volume)&&near(before.surface_area,after.surface_area),"Geometry mismatch");
    const auto a=references(before),b=references(after);
    if(a!=b) {
        for(const auto& id:a)if(!b.contains(id)){std::cerr<<" missing "<<id;break;}
        for(const auto& id:b)if(!a.contains(id)){std::cerr<<" added "<<id;break;}
        throw std::runtime_error("Topology identity mismatch");
    }
}
void check_part(const kernel::OcctKernel& engine,const fs::path& input,const fs::path& output) {
    auto part=PartDocument::load(input);
    part.resolve_constructions();
    auto old=engine.evaluate_history(part.kernel_operations());
    require(!old.empty(),"Empty input");
    part.synchronize_dimension_identifiers();
    std::vector<std::pair<std::string,std::string>> dimensions;
    for(auto& c:part.history)if(ordinary_profile(c)) {
        const auto key=c.feature_kind==FeatureKind::Extrusion?"parameter:length_forward":"parameter:angle";
        dimensions.emplace_back(c.id,part.dimension_identifiers.identifier(c.id,key));
        unify_profile_metadata(part,c);
        unify_profile(c);
    }
    require(!dimensions.empty(),"No ordinary profiles");
    part.synchronize_dimension_identifiers();
    part.resolve_constructions();
    auto updated=engine.evaluate_history(part.kernel_operations());
    require(updated.size()==old.size(),"History size");
    for(std::size_t i=0;i<old.size();++i)compare(old[i],updated[i]);
    require(!fs::exists(output),"Refusing to overwrite an existing file");
    fs::create_directories(output.parent_path());
    part.save(output,updated);
    std::vector<kernel::BodyResult> saved;
    auto loaded=PartDocument::load(output,&saved);
    for(const auto& [id,number]:dimensions) {
        const auto* c=loaded.find_container(id);
        require(c&&c->feature_kind==FeatureKind::Feature,"Profile persistence");
        const auto key=c->feature.sides[0].operation==FeatureSideOperation::Extrusion?"parameter:side0_length":"parameter:side0_angle";
        require(!number.empty()&&loaded.dimension_identifiers.identifier(id,key)==number,"Dimension identity");
    }
    require(!saved.empty(),"Missing native result");
    compare(updated.back(),saved.back());
    loaded.resolve_constructions();
    compare(updated.back(),engine.evaluate_history(loaded.kernel_operations()).back());
}
void edit_profiles(const kernel::OcctKernel& engine) {
    for(bool rotate:{false,true})for(bool reversed:{false,true})
    for(auto extent:{ProfileExtentMode::OneSide,ProfileExtentMode::TwoSides,ProfileExtentMode::Symmetric}) {
        auto sketch=sketcher::Sketch::create_default();
        static_cast<void>(sketch.add_rectangle(4,-3,7,3));
        auto c=rotate?PartDocument::create_revolution_container(sketch.id):
            PartDocument::create_extrusion_container(sketch.id);
        const auto direction=reversed?ExtrusionDirection::Reverse:ExtrusionDirection::Forward;
        if(rotate) {
            const auto axis=sketch.add_segment(0,-10,0,10);
            sketch.set_segment_centerline(axis,true);
            auto& p=c.revolution;
            p.axis_segment_id=axis;p.direction=direction;p.extent_mode=extent;
            p.angle_degrees=65;p.angle_reverse=25;
        } else {
            auto& p=c.extrusion;
            p.direction=direction;p.extent_mode=extent;p.length_forward=12;p.length_reverse=5;
        }
        sketch.owner_container_id=c.id;
        auto part=PartDocument::create_default();part.history={c};part.sketches={sketch};
        BodyHistoryGraph graph;static_cast<void>(graph.create_body("Part"));
        graph.insert({PartHistoryKind::Feature,c.id});part.set_body_history(graph);
        part.resolve_constructions();part.synchronize_dimension_identifiers();
        const auto old=engine.evaluate_history(part.kernel_operations());
        const auto number=part.dimension_identifiers.identifier(c.id,rotate?"parameter:angle":"parameter:length_forward");
        workspace::Workspace live;
        live.add_part(part,old);
        auto& session=live.open_part(part.document_id)->session;
        auto draft=c;
        unify_profile(draft);
        require(session.document().history.front()==c,"Conversion modified the live profile");
        auto copy=part;copy.history.front()=draft;copy.synchronize_dimension_identifiers();
        compare(old.back(),engine.evaluate_history(copy.kernel_operations()).back());
        for(int i:{1,2}) {
            if(rotate)draft.feature.sides[0].angle_degrees=65+i;
            else draft.feature.sides[0].length=12+i;
            workspace::commit_profile(live,engine,part.document_id,draft,workspace::ProfileEditMode::Replace);
            const auto& doc=session.document();
            const auto key=rotate?"parameter:side0_angle":"parameter:side0_length";
            require(doc.history.front().feature_kind==FeatureKind::Feature&&
                doc.dimension_identifiers.identifier(c.id,key)==number&&doc.sketches.front().id==sketch.id,"Profile edit identity");
            const double forward=(rotate?65.:12.)+i;
            const double total=forward+(extent==ProfileExtentMode::Symmetric?forward:
                extent==ProfileExtentMode::TwoSides?(rotate?25.:5.):0.);
            const double expected=rotate?6.*(49.-16.)*std::acos(-1.)*total/360.:18.*total;
            auto body=session.calculated_boundaries().back();
            engine.ensure_body_properties(body);
            require(std::abs(body.volume-expected)<1.e-6,"Profile edit volume");
        }
        require(session.undo()&&session.undo()&&session.document().history.front()==c,"Profile Undo");
        require(session.redo()&&session.redo()&&session.document().history.front().feature_kind==FeatureKind::Feature,"Profile Redo");
    }
}
void definitions() {
    auto c=PartDocument::create_extrusion_container("profile");
    auto& p=c.extrusion;
    p.extent_mode=ProfileExtentMode::TwoSides;p.direction=ExtrusionDirection::Reverse;
    p.length_forward=7;p.length_reverse=11;p.profile_plane_offset=5;
    p.end_condition_forward=EndCondition::UpTo;p.end_targets_forward.emplace_back().reference={"part","plane"};
    p.end_condition_reverse=EndCondition::ThroughAll;
    c.value_locks.insert("length_forward");
    auto sheet=c;sheet.extrusion.sheet_cut=true;sheet.extrusion.sheet_cut_clearance=true;
    const auto original=sheet;unify_profile(sheet);require(original==sheet,"Sheet cut changed");
    const auto old=c;unify_profile(c);
    require(c.id==old.id&&c.feature_id==old.feature_id&&c.placement==old.placement&&
        c.feature.reversed_sides&&c.feature.profile_plane_offset==5&&c.feature.sketch_id=="profile"&&
        c.feature.sides[0].length==7&&c.feature.sides[1].length==11&&c.value_locks.contains("side0_length")&&
        c.feature.sides[0].targets==old.extrusion.end_targets_forward&&
        c.feature.sides[1].extrusion_extent==EndCondition::ThroughAll,"Extrusion mapping");
    auto r=PartDocument::create_revolution_container("profile");
    r.revolution.angle_degrees=65;r.revolution.axis_segment_id="axis";r.revolution.extent_mode=ProfileExtentMode::Symmetric;
    auto metal=r;metal.revolution.sheet_metal=true;unify_profile(metal);
    require(metal.feature_kind==FeatureKind::Revolution,"Sheet revolution changed");
    unify_profile(r);require(r.feature.axis_segment_id=="axis"&&r.feature.symmetric&&
        r.feature.effective_side(1).angle_degrees==65,"Revolution mapping");
}
}
int main(int argc,char** argv) try {
    definitions();
    kernel::OcctKernel engine;
    edit_profiles(engine);
    int failures=0;
    for(int i=1;i<argc;i+=2) {
        require(i+1<argc,"Expected source and copy pairs");
        try {check_part(engine,fs::u8path(argv[i]),fs::u8path(argv[i+1]));std::cout<<"OK "<<argv[i]<<std::endl;}
        catch(const std::exception& e){++failures;std::cerr<<" FAIL "<<argv[i]<<" "<<e.what()<<std::endl;}
    }
    return failures?1:0;
} catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
