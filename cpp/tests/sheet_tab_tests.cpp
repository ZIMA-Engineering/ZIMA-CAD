#include <zima/document/bend.hpp>
#include <zima/document/sheet_tab.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/workspace/sheet_state_operations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <TopExp_Explorer.hxx>
#include <sstream>
#include <cmath>
#include <iostream>

using namespace zima;
namespace {
void require(bool ok,const char* text) {if(!ok)throw std::runtime_error(text);}
void single_solid(const kernel::BodyResult& body) {
    if(body.kernel_shape==kernel::kernel_body_compound) {
        unsigned count=0;
        for(const auto& [id,child]:body.body_outputs)if(child->has_solid()) {
            ++count;single_solid(child.get());
        }
        require(count==1,"Tab pattern split the Body");
        return;
    }
    TopoDS_Shape shape;
    BRep_Builder builder;
    std::istringstream input(body.kernel_shape);
    BRepTools::Read(shape,input,builder);
    require(!shape.IsNull()&&BRepCheck_Analyzer(shape).IsValid(),"Invalid patterned sheet B-Rep");
    unsigned count=0;
    for(TopExp_Explorer it(shape,TopAbs_SOLID);it.More();it.Next())++count;
    require(count==1,"Copies must join the sheet");
}
void run(bool end,double offset,bool patterned=false) {
    auto part=document::PartDocument::create_default();
    const auto id=part.document_id;
    auto graph=part.body_history;
    if(graph.bodies().empty()) {
        auto body=graph.create_body("Sheet");graph.activate(body);
        part.set_body_history(std::move(graph));
    }
    workspace::Workspace live;
    live.add_part(part);
    kernel::OcctKernel engine;
    auto& session=live.open_part(id)->session;
    auto sk=sketcher::Sketch::create_default();
    auto roll=document::PartDocument::create_revolution_container(sk.id);
    document::initialize_sheet_revolution(roll,sk,document::sheet_metal_defaults(part));
    workspace::commit_profile(live,engine,id,roll,workspace::ProfileEditMode::Create,sk);
    const auto measured=[&] {
        auto body=session.calculated_boundaries().back();
        for(const auto& [key,reason]:body.calculation_errors)std::cerr<<key<<" "<<reason<<"\n";
        require(body.calculation_errors.empty(),"Calculation error");
        engine.ensure_body_properties(body);return body.volume;
    };
    const auto before=measured();
    auto tab=document::PartDocument::create_sketch_container();
    tab.feature_kind=document::FeatureKind::SheetTab;tab.name="Tab";
    tab.sheet_tab={roll.id,end,offset,patterned?3.:6.,8.};
    auto region=workspace::sheet_state_regions(session.document(),{}).at(0);
    const auto strip=document::sheet_tab_strip(session.document(),tab.sheet_tab,region);
    const auto generator=document::sheet_tab_generator(session.document(),region);
    for(const auto& endpoint:{generator.first,generator.second})for(const auto* skin:{"first","second"}) {
        const auto key=std::string{"generated:thin:"}+skin+":from:"+endpoint;
        const auto& edges=session.calculated_boundaries().back().mesh.edges;
        const auto matches=[&](const auto& e){
            return e.reference.owner_id==roll.id&&e.reference.semantic_key==key&&
                kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary;
        };
        require(std::ranges::count_if(edges,matches)==1,"Missing or ambiguous rolled sheet rim");
        auto merged=*std::ranges::find_if(edges,matches);
        auto& sides=merged.edge_treatment_side_references;
        if(sides[0].sheet_role!=kernel::SheetFaceRole::ThicknessFace)std::swap(sides[0],sides[1]);
        sides[0].sheet_owner="preceding-flat";
        sides[0].semantic_key="flat-end";
        for(int order=0;order<2;++order) {
            const auto selected=document::sheet_tab_edge(merged,generator,region);
            require(selected&&selected->second==(endpoint==generator.second)&&
                selected->rim.edge.semantic_key==key,"Merged cap lost the authored rim");
            std::swap(sides[0],sides[1]);
        }
        merged.reference.semantic_key="unrelated";
        require(!document::sheet_tab_edge(merged,generator,region),"Unrelated arc accepted");
        merged.reference.semantic_key=key;
        auto plane=std::make_shared<kernel::SurfaceGeometry>(*sides[0].surface);
        sides[0].surface=plane;
        plane->origin=kernel::sheet_material::add(plane->origin,region.along);
        require(!document::sheet_tab_edge(merged,generator,region),"Offset cap accepted");
    }
    if(patterned) {
        const auto key=std::string{"generated:thin:first:from:"}+(end?generator.second:generator.first);
        const auto& mesh=session.calculated_boundaries().back().mesh;
        for(const auto& edge:mesh.edges)if(edge.reference.semantic_key==key) {
            const auto selected=document::sheet_tab_edge(edge,generator,region);
            require(selected&&selected->second==end,"Incorrect generator end");
            tab.sheet_tab.rim=selected->rim;
            // Keep the edge identity while a cut shortens its angular interval.
            auto trimmed=edge;
            const double arc=region.angle*region.neutral_radius;
            const auto start=kernel::sheet_material::coordinates(region,edge.points.front());
            auto stop=kernel::sheet_material::coordinates(region,edge.points.back());
            stop.length=.5*arc;
            trimmed.points.back()=kernel::sheet_material::point(region,stop);
            *trimmed.measured_length*=.5;
            kernel::ViewerMesh input;
            input.edges.push_back(trimmed);
            auto copy=tab.sheet_tab;
            copy.rim=document::resolve_sheet_tab_rim(copy,input,generator,region);
            require(copy.rim.has_value(),"Surviving half rim missing");
            copy.offset=.25;
            const auto local=document::sheet_tab_strip(session.document(),copy,region);
            const auto centre=kernel::sheet_material::coordinates(region,local.anchor).length;
            require(std::abs(centre-(start.length*.5+.25*arc+.25))<1e-6,"Tab ignores trimmed midpoint");
            input.edges.push_back(trimmed);
            require(!document::resolve_sheet_tab_rim(copy,input,generator,region),"Ambiguous rim guessed");
        }
        require(tab.sheet_tab.rim.has_value(),"Missing bound edge");
    }
    std::cout<<"R "<<strip.radius<<" angle "<<region.angle<<" base "<<before<<std::endl;
    require(workspace::commit_sheet_tab(live,engine,id,tab),"No tab");
    auto formed=measured();
    require(formed>before,"Tab did not add sheet material");
    {
        auto shifted=strip;
        shifted.anchor=kernel::sheet_material::add(strip.anchor,strip.rise);
        auto operations=session.document().kernel_operations();
        operations.back().primitive=kernel::transition_tab::solid(shifted);
        bool rejected=false;
        try {
            const auto detached=engine.evaluate_history(operations);
            rejected=!detached.back().calculation_errors.empty();
        } catch(const std::exception&){rejected=true;}
        require(rejected,"Accepted a tab with no surviving material under its inlet");
    }
    const auto terminal=[&] {
        using namespace kernel::sheet_material;
        const auto& edges=session.calculated_boundaries().back().mesh.edges;
        for(const auto& e:edges) {
            if(e.points.size()<2)continue;
            const auto a=strip.coordinates(e.points.front()),b=strip.coordinates(e.points.back());
            if(std::abs(a.y-strip.height)>1.e-5||std::abs(b.y-strip.height)>1.e-5||
               std::abs(std::abs(a.x-b.x)-strip.width)>1.e-5)continue;
            if(kernel::sheet_edge_role(e)==kernel::SheetEdgeRole::Boundary)return e;
            for(const auto& face:e.edge_treatment_side_references)std::cerr<<face.semantic_key<<" side "<<int(face.sheet_role)<<std::endl;
        }
        throw std::runtime_error("No straight terminal boundary");
    };
    const auto edge=terminal();
    const auto rev=session.revision();
    require(!workspace::commit_sheet_tab(live,engine,id,*session.document().find_container(tab.id))&&
        session.revision()==rev,"Unchanged OK changed the Part");
    require(workspace::step_part_document_history(live,id,false)&&std::abs(measured()-before)<1.e-6,"Undo tab");
    require(workspace::step_part_document_history(live,id,true)&&std::abs(measured()-formed)<1.e-6,"Redo tab");
    std::string pattern_id;
    if(patterned) {
        // The three dialog presets must also work at exact seam contact,
        // without using the displayed chord or trimming a numerical gap.
        for(int sign:{-1,0,1}) {
            auto aligned=session.document();
            auto& t=aligned.find_container(tab.id)->sheet_tab;
            const auto limits=*t.rim;
            t.offset=sign*(limits.upper-limits.lower-t.width)*.5;
            const auto body=workspace::calculate_part_with_resolved_references(engine,aligned);
            require(!body.empty()&&body.back().calculation_errors.empty(),"Tab failed to attach at a rim preset");
            single_solid(body.back());
            const auto& placed=aligned.find_container(tab.id)->sheet_tab;
            const auto inlet=document::sheet_tab_strip(aligned,placed,region);
            const auto edgePoint=inlet.point(sign*placed.width*.5,0.,0.);
            const double station=kernel::sheet_material::coordinates(region,edgePoint).length;
            const auto target=sign<0?limits.lower:sign>0?limits.upper:(limits.lower+limits.upper)*.5;
            require(std::abs(station-.5*region.angle*region.neutral_radius-target)<1.e-7&&
                placed.second_end==end&&placed.rim==tab.sheet_tab.rim,"Tab changed its rim or missed the selected station");
        }
        auto check=session.document();
        auto& rim=*check.find_container(tab.id)->sheet_tab.rim;
        const auto original=rim;
        rim.lower+=.5;
        auto update=workspace::calculate_part_with_resolved_references(engine,check);
        require(check.find_container(tab.id)->sheet_tab.rim==original&&update.back().calculation_errors.empty(),
            "Native regeneration failed to restore current rim limits");
        check.find_container(tab.id)->sheet_tab.rim->edge.semantic_key+=":missing";
        update=workspace::calculate_part_with_resolved_references(engine,check);
        const auto broken=check.find_container(tab.id)->sheet_tab.rim;
        require(broken&&broken->missing&&broken->lower==original.lower&&broken->upper==original.upper&&
            update.back().calculation_errors.contains(tab.id),"Lost rim jumped to another arc");
        check.find_container(tab.id)->sheet_tab.rim->edge=original.edge;
        update=workspace::calculate_part_with_resolved_references(engine,check);
        require(check.find_container(tab.id)->sheet_tab.rim==original&&update.back().calculation_errors.empty(),
            "Repaired rim not resolved");
        const auto edit=workspace::prepare_derived_copy_edit(live,id,{},true);
        require(!edit.sources.body_id.empty()&&std::ranges::any_of(edit.sources.items,
            [&](const auto& source){return source.id==tab.id;}),"Missing in-Body tab Pattern source");
        auto value=edit.initial;
        pattern_id=value.id;
        value.parameters.source_ids={tab.id};
        value.parameters.reference.semantic_key="origin:axis:x";
        value.placement.y=10.;
        auto& pattern=*value.parameters.pattern;
        pattern.circular=true;pattern.full_circle=false;pattern.count=3;
        pattern.angle_degrees=end?-28.:28.;
        require(workspace::commit_derived_copy(live,engine,edit,value),"Tab Pattern commit");
        const auto one=formed;
        formed=measured();
        require(std::abs(formed-(before+3.*(one-before)))<.005,"Pattern did not add two copies");
        single_solid(session.calculated_boundaries().back());
        const auto regions=workspace::sheet_state_regions(session.document(),{});
        std::set<std::string> occurrences;
        for(const auto& m:regions)if(m.feature_owner_id==pattern_id) {
            require(m.parent_owner_id==roll.id&&m.curved_source_id=="tab:inlet","Copy lost its roll");
            const auto c=kernel::sheet_material::coordinates(region,m.origin);
            require(std::abs(std::abs(c.along)-(end?40.:0.))<1.e-6,"Copy switched rim");
            occurrences.insert(m.owner_id);
        }
        require(occurrences.size()==2,"Pattern lost material identities");
        require(workspace::step_part_document_history(live,id,false)&&std::abs(measured()-one)<1.e-6,"Undo Pattern");
        require(workspace::step_part_document_history(live,id,true)&&std::abs(measured()-formed)<1.e-6,"Redo Pattern");
        const auto check_invalid=[&](double angle,double y) {
            auto invalid=session.document();
            auto* feature=invalid.find_container(pattern_id);
            feature->derived_copy.pattern->angle_degrees=angle;
            feature->placement.y=y;
            bool failed=false;
            try {
                const auto calculated=engine.evaluate_history(invalid.kernel_operations());
                failed=calculated.back().calculation_errors.contains(pattern_id);
            } catch(const std::exception&) {failed=true;}
            require(failed,"Accepted unsupported or overlapping tab copy");
        };
        check_invalid(pattern.angle_degrees,11.);
        check_invalid(pattern.angle_degrees*2.,10.);
        check_invalid(pattern.angle_degrees*.2,10.);
    }
    auto state=document::PartDocument::create_sketch_container();
    state.name="Unbend";state.feature_kind=document::FeatureKind::Unbend;
    state.sheet_state.all=false;state.sheet_state.owners={roll.id};
    require(workspace::commit_sheet_state(live,engine,id,state),"No unbend");
    const auto flat=measured();
    const auto& vertices=session.calculated_boundaries().back().mesh.vertices;
    require(!vertices.empty(),"Missing developed vertices");
    for(auto pt:vertices) {
        const auto depth=kernel::sheet_material::dot(kernel::sheet_material::sub(pt,region.origin),region.radial);
        require(depth*region.thickness_sign>=-1.e-5&&depth*region.thickness_sign<=strip.thickness+1.e-5,
            "Tab or parent left the flat slab");
    }
    const double area=region.angle*region.neutral_radius*40.+strip.width*strip.height*(patterned?3.:1.);
    if(patterned)single_solid(session.calculated_boundaries().back());
    std::cout<<"Volumes "<<formed<<" "<<flat<<" expected "<<area*strip.thickness<<std::endl;
    require(std::abs(flat-area*strip.thickness)<.01,"Flat blank lost material");
    const auto file=std::filesystem::current_path()/
        (patterned?(end?"tab-pattern-second.prtz":"tab-pattern-first.prtz"):(end?"tab-second.prtz":"tab-first.prtz"));
    session.document().save(file,session.calculated_boundaries());
    auto round=document::PartDocument::load(file);
    require(round.find_container(tab.id)->sheet_tab==tab.sheet_tab,"Tab roundtrip");
    const auto cold=workspace::calculate_part_with_resolved_references(engine,round);
    require(!cold.empty()&&cold.back().calculation_errors.empty(),"Tab cold calculation");
    if(patterned) {
        require(round.find_container(pattern_id)!=nullptr,"Missing Pattern after reopen");
        single_solid(cold.back());
    }
    state=document::PartDocument::create_sketch_container();
    state.name="Bend back";state.feature_kind=document::FeatureKind::BendBack;
    state.sheet_state.all=true;
    require(workspace::commit_sheet_state(live,engine,id,state),"No bend back");
    require(std::abs(measured()-formed)<1.e-5,"Bend back changed formed volume");
    if(patterned) {
        single_solid(session.calculated_boundaries().back());
        return;
    }
    require(workspace::step_part_document_history(live,id,false)&&workspace::step_part_document_history(live,id,false),
        "Could not roll back state tests");
    auto flange=document::PartDocument::create_sketch_container();
    auto start=sketcher::Sketch::create_default();
    flange.feature_kind=document::FeatureKind::Bend;start.owner_container_id=flange.id;
    document::initialize_bend_start_profile(start,strip.width);
    flange.bend.sketch_id=start.id;flange.bend.sheet_attachment=true;flange.bend.angle_degrees=90.;
    flange.bend.radius=2.;flange.bend.radius_follows_thickness=false;
    flange.placement.references=document::bend_sheet_references(edge);
    require(workspace::commit_bend(live,engine,id,flange,start),"Bend cannot use straight terminal boundary");
    require(measured()>formed,"Bend on terminal edge lost material");
}
}
int main()try {run(true,1.);run(false,-1.);run(true,-4.6,true);run(false,4.6,true);return 0;}
catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
