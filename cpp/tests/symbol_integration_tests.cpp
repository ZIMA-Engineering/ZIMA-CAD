#include <zima/kernel/stable_id.hpp>
#include <zima/symbols/definition.hpp>
#include <zima/assembly/weld_layout.hpp>
#include <zima/symbols/placement.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/template_operations.hpp>
#include <zima/sketcher/text_geometry.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <nlohmann/json.hpp>
#include <iostream>
#include <algorithm>
#include <cmath>
using namespace zima;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class F>void rejects(F f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid symbol accepted");}
sketcher::SymbolInstance projection() {
    const auto definition=symbols::projection_method();sketcher::SymbolInstance i;
    i.id="test-projection";i.definition=definition.serialized();i.variant=definition.default_variant;i.use_cad_variant=true;return i;
}
void check_weld_layout() {
    using namespace sketcher;
    for(double angle:{0.,90.,-135.,180.}) {
        auto draft=Sketch::create_default();
        const assembly::WeldSketchRow row{12,17,angle,5,30,3};
        check(row.append_to(draft),"Spot row rejected");
        auto s=Sketch::from_serialized(draft.serialized());
        const double a=angle*std::acos(-1.)/180.;
        for(unsigned i=0;i<3;++i) {
            const auto& c=s.circles.at(i);const auto* p=s.find_point(c.center_point_id);
            check(p&&std::abs(p->x-(12.+30.*i*std::cos(a)))<1e-8&&std::abs(p->y-(17.+30.*i*std::sin(a)))<1e-8&&
                !p->fixed&&!c.construction&&c.radius==2.5,"Incorrect spot centre, size or freedom");
        }
        auto runs=s;
        const assembly::WeldSketchRow run{25,12,angle,40,70,4,assembly::WeldSketchRow::Kind::Segments};
        check(run.append_to(runs)&&runs.circles==s.circles,"Segment insertion damaged spot layout");
        runs=Sketch::from_serialized(runs.serialized());
        for(unsigned i=0;i<4;++i) {
            const auto& segment=runs.segments.at(i);
            for(bool tail:{false,true}) {
                const double station=i*70.+(tail?40.:0.);
                const auto* p=runs.find_point(tail?segment.second_point_id:segment.first_point_id);
                check(p&&!p->fixed&&!segment.construction&&std::abs(p->x-(25.+station*std::cos(a)))<1e-8&&
                    std::abs(p->y-(12.+station*std::sin(a)))<1e-8,"Incorrect weld segment endpoint");
            }
        }
        const auto& first=runs.segments.front();
        for(bool reverse:{false,true}) {
            const auto id=reverse?first.first_point_id:first.second_point_id;
            auto moved=runs;
            auto reference=moved.create_segment_dimension(first.id);reference.driving=false;
            moved.apply_dimension(reference);
            for(double d:{4.,-7.,2.}) {
                check(moved.move_point(id,26+d,14-d),"Free weld endpoint cannot be dragged");
                const auto* p=moved.find_point(id);
                const auto* q=moved.find_point(reverse?first.second_point_id:first.first_point_id);
                check(std::hypot(p->x-26-d,p->y-14+d)<1e-8&&
                    std::abs(moved.dimensions.front().value-std::hypot(q->x-p->x,q->y-p->y))<1e-7,"Reference weld length drifted");
            }
        }
        for(const auto kind:{DimensionKind::Distance,DimensionKind::DistanceX,DimensionKind::DistanceY}) {
            if(kind==DimensionKind::DistanceX&&std::abs(std::cos(a))<1e-8)continue;
            if(kind==DimensionKind::DistanceY&&std::abs(std::sin(a))<1e-8)continue;
            auto varied=runs;
            auto length=varied.create_segment_dimension(first.id,kind);
            const auto adjacent=runs.segments[1].first_point_id;
            for(double v:{25.,35.,40.}) {
                length.value=v;varied.apply_dimension(length);
                const auto* p=varied.find_point(first.first_point_id);
                const auto* q=varied.find_point(first.second_point_id);
                const double dx=q->x-p->x,dy=q->y-p->y;
                const double actual=kind==DimensionKind::Distance?std::hypot(dx,dy):
                    std::abs(kind==DimensionKind::DistanceX?dx:dy);
                check(std::abs(actual-v)<1e-7&&*varied.find_point(adjacent)==*runs.find_point(adjacent),
                    "Segment dimension missed its target or moved another segment");
            }
        }
        for(const bool reverse:{false,true}) {
            for(const auto kind:{DimensionKind::Distance,DimensionKind::DistanceX,DimensionKind::DistanceY}) {
                if(kind==DimensionKind::DistanceX&&std::abs(std::cos(a))<1e-8)continue;
                if(kind==DimensionKind::DistanceY&&std::abs(std::sin(a))<1e-8)continue;
                auto positioned=s;
                const auto p=s.circles[reverse?1:0].center_point_id,q=s.circles[reverse?0:1].center_point_id;
                auto pitch=positioned.create_point_dimension(p,q,kind);
                for(double v:{25.,35.,30.}) {
                    pitch.value=v;positioned.apply_dimension(pitch);
                    const auto* l=positioned.find_point(p);const auto* r=positioned.find_point(q);
                    double dx=l->x-r->x,dy=l->y-r->y;
                    const double measured=kind==DimensionKind::Distance?std::hypot(dx,dy):
                        std::abs(kind==DimensionKind::DistanceX?dx:dy);
                    check(std::abs(measured-v)<1e-7,"Centre spacing edit missed its target");
                }
            }
        }
        for(bool diameter:{true,false}) {
            auto sized=s;
            const auto id=s.circles[0].id,center=s.circles[0].center_point_id;
            auto size=diameter?sized.create_circle_diameter_dimension(id):sized.create_circle_radius_dimension(id);
            auto reference=s;auto ref=size;ref.driving=false;reference.apply_dimension(ref);
            for(double r:{2.,3.5,2.5}) {
                size.value=diameter?2*r:r;sized.apply_dimension(size);
                check(std::abs(sized.circles[0].radius-r)<1e-8&&sized.circles[1]==s.circles[1],"Spot size lost its owner");
                check(reference.move_point(center,15+r,24-r),"Free spot centre drag failed");
                const auto* p=reference.find_point(center);
                check(std::abs(p->x-(15+r))<1e-8&&std::abs(p->y-(24-r))<1e-8&&
                    std::abs(reference.dimensions.front().value-(diameter?5.:2.5))<1e-8,"Spot reference or centre drifted");
            }
            size.locked=true;sized.apply_dimension(size);
            for(auto kind:{DimensionKind::DistanceX,DimensionKind::DistanceY}) {
                auto coordinate=sized.create_point_dimension(center,"sketch_origin",kind);
                coordinate.locked=true;sized.apply_dimension(coordinate);
            }
            const auto frozen=sized.serialized();
            check(!sized.move_point(center,100,100)&&sized.serialized()==frozen,"Locked spot centre escaped");
            rejects([&]{sized.apply_dimension(sized.create_circle_radius_dimension(id));});
            check(sized.serialized()==frozen,"Redundant spot size changed the sketch");
        }
    }
    auto blank=Sketch::create_default();
    for(double pitch:{0.,35.,40.})
        check(!assembly::WeldSketchRow{1,2,0,40,pitch,2,assembly::WeldSketchRow::Kind::Segments}.append_to(blank)&&
            blank.segments.empty()&&blank.points.empty(),"Invalid intermittent layout appended");
    for(auto invalid:{assembly::WeldSketchRow{0,0,0,5,4,2},assembly::WeldSketchRow{0,0,0,-1},
            assembly::WeldSketchRow{0,0,0,5,20,0},assembly::WeldSketchRow{0,0,0,5,20,1001}})
        check(!invalid.append_to(blank)&&blank.points.empty()&&blank.circles.empty(),"Invalid spot row changed the sketch");
    check(assembly::WeldSketchRow{1,2,0,6}.append_to(blank)&&blank.circles.size()==1,"Single spot needs no pitch");
}
void factory(const std::filesystem::path& root,bool edge_geometry_only=false) {
    for(const auto* language:{"CS","EN","DE","FR","RU"}) {
        const auto path=root/"tests/fixtures/drawing-library"/(std::string("ZE-TITLE-BLOCK-")+language+".tblz");
        auto sketch=drawing::load_template_sketch(path,[](auto& text){sketcher::rebuild_text_contours(text,true);});
        // These authored lines are the superseded edge indication, not frame
        // geometry. The editable ISO 13715 instance now owns that indication.
        bool removed_edges=false;
        for(const auto* id:{"g1","g2","g5","g7","g8","g9","g10","g11","g14","g15","g16","g17","g18","g19","g20","g22"})
            if(std::ranges::find(sketch.segments,std::string(id),&sketcher::SketchSegment::id)!=sketch.segments.end()){sketch.remove_geometry(id);removed_edges=true;}
        if(edge_geometry_only){if(removed_edges)drawing::save_template_sketch(sketch,path);continue;}
        std::erase_if(sketch.points,[](const auto& v){return v.id.starts_with("projection:");});
        std::erase_if(sketch.segments,[](const auto& v){return v.id.starts_with("projection:");});
        std::erase_if(sketch.constraints,[](const auto& v){return v.id.starts_with("projection:");});
        std::erase_if(sketch.dimensions,[](const auto& v){return v.id.starts_with("projection:");});
        std::erase_if(sketch.circles,[](const auto& v){return v.id.starts_with("projection:");});
        std::erase_if(sketch.drawing_template->pens,[](const auto& v){return v.first.starts_with("projection:");});
        auto symbol=projection();symbol.id="ze:title-block:projection";symbol.x=45.8;symbol.y=42.5;symbol.scale=.5;
        if(std::ranges::find(sketch.symbols,symbol.id,&sketcher::SymbolInstance::id)!=sketch.symbols.end())sketch.update_symbol(symbol);else sketch.add_symbol(symbol);
        for(auto& instance:sketch.symbols) {
            const auto definition=symbols::Definition::from_serialized(instance.definition);
            if(definition.id=="ze:general-edges:iso13715")instance.definition=symbols::Definition::load(root/"config/symbols/general/ZE-GENERAL-EDGES-ISO13715.symz").serialized();
            if(definition.id=="ze:general-surface-texture:iso21920")instance.definition=symbols::Definition::load(root/"config/symbols/general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz").serialized();
        }
        for(auto& text:sketch.texts)if(text.id=="field10:text"||text.id=="field11:text") {
            text.value=text.id=="field10:text"?"ISO 2768-m":"ISO 8015:2011";
            sketcher::rebuild_text_contours(text,true);
            auto& field=sketch.drawing_template->sections[text.id=="field10:text"?"Field.ACCURACY":"Field.TOLERANCING"];
            field["Text"]=text.value;field["Default"]=text.value;field["WriteBack"]="no";
            sketch.drawing_template->sections["TextAction."+text.id]={{"kind","none"}};
            if(text.id=="field10:text") {
                const std::vector<std::string> choices{"ISO 2768-f","ISO 2768-m","ISO 2768-c","ISO 2768-v"};
                sketch.drawing_template->sections["TextAction."+text.id]={{"kind","list"},{"choices",nlohmann::json(choices).dump()},{"allow_custom","yes"}};
            }
        }
        drawing::save_template_sketch(sketch,path);
    }
    if(edge_geometry_only)return;
    for(const auto* filename:{"START_PART_mm.prtz","START_SKELETON_mm.prtz"}) {
        const auto path=root/"config/templates"/filename;auto part=document::PartDocument::load(path);
        for(const auto* key:{"general_tolerance","tolerancing"}){part.user_parameters.erase(key);part.user_parameter_values.erase(key);part.user_parameter_labels.erase(key);std::erase(part.user_parameter_order,key);}
        part.save(path);
    }
    const auto path=root/"config/templates/START_ASSEMBLY_mm.asmz";auto assembly=assembly::AssemblyDocument::load(path);
    for(const auto* key:{"general_tolerance","tolerancing"}){assembly.user_parameters.erase(key);assembly.user_parameter_values.erase(key);assembly.user_parameter_labels.erase(key);std::erase(assembly.user_parameter_order,key);}
    assembly.save(path);
}
}
int main(int argc,char** argv) {
    try {
        check_weld_layout();
        const auto root=std::filesystem::current_path();
        {
            const auto definition=symbols::Definition::load(root/"config/symbols/annotations/ZE-TEXT.symz");
            symbols::Placement note;note.symbol.id="text-shelf";note.symbol.definition=definition.serialized();note.symbol.variant=definition.default_variant;
            note.leader=true;note.symbol.x=40;note.symbol.y=20;
            double previous=0;
            for(const auto* text:{"A","Long text 123456789"}) {
                note.symbol.text_values["Text"]=text;const auto mesh=note.viewer_mesh(0.,true);
                const auto shelf=std::ranges::find_if(mesh.edges,[](const auto& edge){return edge.annotation&&edge.annotation->role==3;});
                check(shelf!=mesh.edges.end()&&shelf->points.size()==2,"Text shelf missing");
                const auto a=shelf->points.front(),b=shelf->points.back();const double length=std::hypot(b.x-a.x,b.y-a.y,b.z-a.z);
                check(std::abs(length-(shelf->annotation->right-shelf->annotation->left))<1e-8&&length>previous,
                    "Under-symbol shelf does not follow actual text bounds");previous=length;
            }
            note.short_shelf=true;note.shelf_length=3.;const auto mesh=note.viewer_mesh(0.,true);
            const auto shelf=std::ranges::find_if(mesh.edges,[](const auto& edge){return edge.annotation&&edge.annotation->role==3;});
            const auto a=shelf->points.front(),b=shelf->points.back();
            check(std::abs(std::hypot(b.x-a.x,b.y-a.y,b.z-a.z)-3.)<1e-8,"Fixed shelf followed text instead of its chosen length");
        }
        const auto historical_path=root/"config/symbols/surface-texture/ZE-SURFACE-TEXTURE-ISO1302-1978.symz";
        if(argc==1) {
            for(const auto* asset:{"surface-texture/ZE-SURFACE-TEXTURE-ISO1302-1978.symz","surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz","general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz"}) {
                auto edited=symbols::Definition::load(root/"config/symbols"/asset);
                const auto& field=edited.fields.at("Specification");
                auto& source=*std::ranges::find(edited.sketches,field.sketch_id,&sketcher::Sketch::id);
                auto& text=*std::ranges::find(source.texts,field.text_id,&sketcher::SketchText::id);
                text.value="Ra 6.3";sketcher::rebuild_text_contours(text,true);
                for(const auto& [key,row]:edited.variants) {
                    const auto sketches=edited.evaluate(key);
                    if(edited.id=="ze:general-surface-texture:iso21920"&&key=="empty") {check(sketches.empty(),"Empty roughness exposes a text Sketch");continue;}
                    const auto source=std::ranges::find(sketches,field.sketch_id,&sketcher::Sketch::id);
                    check(source!=sketches.end(),"Visible roughness variant lost its text Sketch");const auto& shown=*source;
                    check(std::ranges::find(shown.texts,field.text_id,&sketcher::SketchText::id)->value=="Ra 6.3","A redundant roughness row override masks the authored text");
                }
            }
            const auto historical=symbols::Definition::load(historical_path);
            check(historical.variants.size()==2,"Historical roughness must have two process variants");
            for(const auto* variant:{"any_process","material_removal"}) {
                const auto sketches=historical.evaluate(variant);std::size_t lines=0;for(const auto& sketch:sketches)lines+=sketch.segments.size();
                check(lines==(std::string(variant)=="any_process"?2:3),"Historical roughness is not ordinary editable segments");
                check(sketches.front().texts.front().drawing_keep_readable,"Historical roughness text is not marked readable");
                check(sketches.front().texts.front().value=="3,2","Historical default must omit Ra");
                for(const auto& value:historical.fields.at("Specification").choices) {
                    const auto sample=historical.evaluate(variant,{{"Specification",value}});
                    for(const auto& contour:sample.front().texts.front().contours)for(const auto& p:contour)
                        check(p[1]>3.031&&p[0]<p[1]*3.5/6.062-.2,"Historical text intersects the bar or long arm");
                }
            }
        }

        if(argc==2&&std::string(argv[1])=="--update-factory"){factory(root);return 0;}
        if(argc==2&&std::string(argv[1])=="--update-edge-geometry"){factory(root,true);return 0;}
        {
            // An arbitrary user-authored definition exercises the same policy;
            // no catalog ID or roughness-specific rendering is involved.
            symbols::Definition d;d.id="user:readable";d.name="User text";d.default_variant="default";
            auto sketch=sketcher::Sketch::create_default();sketch.id="readable-sketch";
            auto text=sketcher::Sketch::create_text();text.id="readable-text";text.value="Ra 3.2";text.modeling_geometry=false;
            text.anchor_x=4;text.anchor_y=9;text.angle_degrees=15;text.horizontal=sketcher::TextHorizontalAlignment::Center;
            text.vertical=sketcher::TextVerticalAlignment::Middle;text.drawing_keep_readable=true;
            sketcher::rebuild_text_contours(text,true);sketch.texts={text};
            sketch.points={{"p",0,0,true},{"q",5,3,true}};sketch.segments={{"segment","p","q"}};
            d.sketches={sketch};d.variants["default"].sketches={sketch.id};
            d=symbols::Definition::from_serialized(d.serialized());check(d.sketches.front().texts.front().drawing_keep_readable,"Text readability flag lost on save/reopen");
            sketcher::SymbolInstance instance;instance.id="instance";instance.definition=d.serialized();instance.variant="default";instance.scale=1.7;
            for(double total:{-450.,-270.,-180.,-90.001,-90.,-89.999,0.,89.999,90.,90.001,135.,180.,270.,450.}) {
                const double frame_angle=25;instance.angle_degrees=total-text.angle_degrees-frame_angle;
                const auto spatial=symbols::instance_mesh(instance),paper=symbols::instance_mesh(instance,{},frame_angle);
                check(spatial.edges.size()==paper.edges.size(),"Readability changed symbol topology");
                const double normalized=std::remainder(total,360.);const bool flip=normalized>90.||normalized<=-90.;
                double xmin=1e100,xmax=-1e100,ymin=1e100,ymax=-1e100;
                // The pivot is authored in symbol coordinates, then transformed with the instance.
                // A rotated axis-aligned bounding box has a different center for asymmetric glyphs.
                for(const auto& contour:text.contours)for(auto p:contour){xmin=std::min(xmin,p[0]);xmax=std::max(xmax,p[0]);ymin=std::min(ymin,p[1]);ymax=std::max(ymax,p[1]);}
                const double a=instance.angle_degrees*std::acos(-1.)/180.;
                const double cx=(xmin+xmax)*.5*instance.scale,cy=(ymin+ymax)*.5*instance.scale;
                const double pivot_x=instance.x+std::cos(a)*cx-std::sin(a)*cy,pivot_y=instance.y+std::sin(a)*cx+std::cos(a)*cy;
                for(std::size_t i=0;i<spatial.edges.size();++i)for(std::size_t j=0;j<spatial.edges[i].points.size();++j) {
                    const auto before=spatial.edges[i].points[j],after=paper.edges[i].points[j];
                    const bool turn=flip&&spatial.edges[i].filled_text;
                    check(std::abs(after.x-(turn?2*pivot_x-before.x:before.x))<1e-7&&std::abs(after.y-(turn?2*pivot_y-before.y:before.y))<1e-7,"Paper readability moved text center or symbol geometry");
                }
            }
            d.sketches.front().texts.front().drawing_keep_readable=false;instance.definition=d.serialized();
            const auto ordinary=symbols::instance_mesh(instance),unchanged=symbols::instance_mesh(instance,{},180);
            check(ordinary.edges.size()==unchanged.edges.size(),"Disabled readability changed geometry");
            for(std::size_t i=0;i<ordinary.edges.size();++i)check(ordinary.edges[i].points==unchanged.edges[i].points,"Disabled readability changed text");
        }
        for(const auto* language:{"CS","EN","DE","FR","RU"}) {
            drawing::DrawingSheet sheet;drawing::load_title_block_template(sheet,root/"tests/fixtures/drawing-library"/(std::string("ZE-TITLE-BLOCK-")+language+".tblz"));
            for(const auto* id:{"ACCURACY","TOLERANCING"}) {
                const auto f=std::ranges::find(sheet.title_block_fields,id,&drawing::TitleBlockField::id);
                check(f!=sheet.title_block_fields.end()&&f->editable&&!f->write_back&&f->expression.empty(),"Tolerance field still writes a model parameter");
                check(f->value==(std::string(id)=="ACCURACY"?"ISO 2768-m":"ISO 8015:2011"),"Factory tolerance default differs");
                if(std::string(id)=="ACCURACY")check(nlohmann::json::parse(f->action_settings.at("choices")).size()==4&&f->action_settings.at("allow_custom")=="yes","Tolerance choices are incomplete");
            }
            const auto layout=drawing::title_block_layout(sheet,{});
            check(std::ranges::all_of(layout.lines,[](const auto& line){return line.field_id!="symbol:ze:title-block:projection"||line.pen==drawing::DrawingPen::Green;}),"Projection outline must be thin green");
            const auto i=std::ranges::find(sheet.title_block_symbols,"ze:title-block:projection",&sketcher::SymbolInstance::id);
            check(i!=sheet.title_block_symbols.end()&&i->x==45.8,"Projection did not move right in title-block coordinates");
        }
        const auto directory=std::filesystem::temp_directory_path()/("zima-symbols-"+document::PartDocument::create_default().document_id);
        std::filesystem::create_directory(directory);
        auto symbol=projection();symbol.x=20;symbol.y=10;
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_rectangle(0,0,10,10));
        auto part=document::PartDocument::create_default();
        auto container=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=container.id;
        part.history.push_back(container);part.sketches.push_back(sketch);
        document::BodyHistoryGraph graph;static_cast<void>(graph.create_body("Symbol test"));graph.insert({document::PartHistoryKind::Feature,container.id});part.set_body_history(graph);part.resolve_constructions();
        kernel::OcctKernel kernel;const auto before=kernel.evaluate_history(part.kernel_operations());
        part.sketches.front().add_symbol(symbol);
        const auto after=kernel.evaluate_history(part.kernel_operations());
        check(!before.empty()&&before.size()==after.size(),"Annotation changed calculated bodies");
        check(std::abs(before.back().volume-after.back().volume)<1e-9,"Symbol changed Extrusion volume");
        check(before.back().mesh.triangles==after.back().mesh.triangles,"Symbol altered Extrusion tessellation");
        part.save(directory/"part.prtz",after);
        const auto reopened=document::PartDocument::load(directory/"part.prtz");
        check(reopened.sketches.front().symbols==part.sketches.front().symbols,"Part lost embedded symbol");
        auto definition=symbols::projection_method();
        auto text=sketcher::Sketch::create_text();text.value="Ra 3.2";text.modeling_geometry=false;sketcher::rebuild_text_contours(text,true);
        const auto text_id=text.id;definition.sketches.front().texts.push_back(text);
        definition.fields["roughness"]={definition.sketches.front().id,text_id,{"Ra 3.2","Ra 6.3"},false};
        definition.variants.at("first_angle").text_values["roughness"]="Ra 3.2";
        check(definition.evaluate("first_angle",{{"roughness","Ra 6.3"}}).front().texts.front().value=="Ra 6.3","Text override ignored");
        rejects([&]{static_cast<void>(definition.evaluate("first_angle",{{"roughness","bad"}}));});
        definition.variants.at("first_angle").hidden_texts={"roughness"};
        check(definition.evaluate("first_angle").front().texts.empty(),"Hidden field remained visible");
        check(definition.evaluate("third_angle").front().texts.empty(),"Text leaked from hidden Sketch");
        auto invalid=definition;invalid.sketches.front().plane_offset=2;rejects([&]{invalid.validate();});
        invalid=definition;invalid.sketches.front().symbols.push_back(symbol);rejects([&]{invalid.validate();});
        invalid=definition;invalid.pens[invalid.sketches.front().id]["missing-curve"]="yellow";rejects([&]{invalid.validate();});
        auto title=drawing::create_template_sketch(true,"Symbols");title.add_symbol(symbol);
        drawing::save_template_sketch(title,directory/"title.tblz");
        auto drawing=drawing::DrawingDocument::create_default();drawing::load_title_block_template(drawing.sheets.front(),directory/"title.tblz");
        check(drawing.sheets.front().title_block_lines.empty(),"Symbol was baked into fixed template geometry");
        const auto first=drawing::title_block_layout(drawing.sheets.front(),{});check(!first.lines.empty(),"Embedded symbol not rendered");
        check(std::abs(first.lines.front().first.x-symbol.x-7.2)<1e-9,"First-angle cone is mirrored by paper coordinates");
        for(const auto* frame:{"ZE-A0.frmz","ZE-A4.frmz"}) {
            drawing.sheets.front().format=std::string(frame)=="ZE-A0.frmz"?drawing::SheetFormat::A0:drawing::SheetFormat::A4;
            drawing::load_frame_template(drawing.sheets.front(),root/"tests/fixtures/drawing-library"/frame);
            const auto resized=drawing::title_block_layout(drawing.sheets.front(),{});
            check(resized.lines.size()==first.lines.size(),"Frame replacement changed the title-block symbol");
            for(std::size_t i=0;i<first.lines.size();++i) {
                const auto& a=first.lines[i];const auto& b=resized.lines[i];
                check(a.first.x==b.first.x&&a.first.y==b.first.y&&a.second.x==b.second.x&&a.second.y==b.second.y,
                    "Frame replacement moved the right-anchored title block");
            }
        }
        drawing.sheets.front().projection_method=drawing::ProjectionMethod::ThirdAngle;
        const auto third=drawing::title_block_layout(drawing.sheets.front(),{});
        check(first.lines.front().first.x!=third.lines.front().first.x,"Projection did not follow owning sheet");
        drawing.save(directory/"drawing.drwz");std::filesystem::remove(directory/"title.tblz");
        const auto reopened_drawing=drawing::DrawingDocument::load(directory/"drawing.drwz");
        check(reopened_drawing.sheets.front().title_block_symbols==drawing.sheets.front().title_block_symbols,"Drawing needs source template to reopen");
        check(drawing::title_block_layout(reopened_drawing.sheets.front(),{}).lines.size()==third.lines.size(),"Reopened symbol did not render");
        auto manual=drawing.sheets.front();manual.title_block_symbols.front().use_cad_variant=false;
        check(drawing::title_block_layout(manual,{}).lines.front().first.x==first.lines.front().first.x,"Manual variant followed CAD settings");
        for(const auto* asset:{"surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz","general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz","general/ZE-GENERAL-EDGES-ISO13715.symz"}) {
            const auto definition=symbols::Definition::load(root/"config/symbols"/asset);
            auto instance=symbol;instance.use_cad_variant=false;instance.definition=definition.serialized();instance.variant=definition.default_variant;
            drawing::DrawingSheet sheet;sheet.title_block_symbols={instance};const auto layout=drawing::title_block_layout(sheet,{});
            std::size_t expected_texts=0;for(const auto& sketch:definition.evaluate(definition.default_variant))expected_texts+=sketch.texts.size();
            check(layout.texts.size()==expected_texts,"Symbol text not rendered as readable template text");
            check(layout.texts.front().flipped,"Title-block text is mirrored");
            std::size_t expected_lines=0;
            for(const auto& edge:symbols::instance_mesh(instance).edges)
                if(!edge.filled_text && !edge.points.empty())expected_lines+=edge.points.size()-1;
            check(layout.lines.size()==expected_lines,"Text outlines were stroked as template lines");
            if(definition.id=="ze:surface-texture:iso21920"||definition.id=="ze:general-surface-texture:iso21920") {
                const bool local=definition.id=="ze:surface-texture:iso21920";
                for(const auto& sketch:definition.sketches)for(const auto& text:sketch.texts)if(text.id=="roughness:value") {
                    double top=-1e100;for(const auto& contour:text.contours)for(const auto& point:contour)top=std::max(top,point[1]);
                    check(std::abs(6.062-top-1.)<1e-6&&std::abs(text.anchor_x-5.)<1e-9,"New roughness text lost its 1 mm top gap/right shift");
                    auto maximum=text;maximum.value="Ra 12,5";sketcher::rebuild_text_contours(maximum,true);
                    double right=-1e100;for(const auto& contour:maximum.contours)for(const auto& point:contour)right=std::max(right,point[0]);
                    const auto end=std::ranges::find(sketch.points,std::string("roughness:top:b"),&sketcher::SketchPoint::id);
                    check(end!=sketch.points.end()&&std::abs(end->x-right-1.)<1e-6&&end->x<19.,"Roughness top line does not fit Ra 12,5 with 1 mm reserve");
                }
                check(std::ranges::all_of(layout.lines,[](const auto& line){return line.pen==drawing::DrawingPen::Yellow;}),"Surface texture strokes must be yellow");
                check(std::ranges::all_of(layout.texts,[&](const auto& text){return text.pen==drawing::DrawingPen::Green;}),"Surface texture text pen differs");
                for(const auto& [variant,row]:definition.variants) {
                    auto candidate=instance;candidate.variant=variant;
                    for(const auto& edge:symbols::instance_mesh(candidate).edges)
                        check(edge.color==(edge.filled_text?"#4DD811":"#F5CD50"),"Surface texture mesh lost its text/stroke color");
                }
            }
            if(definition.id=="ze:general-edges:iso13715") {
                check(std::ranges::count_if(layout.lines,[](const auto& line){return line.pen==drawing::DrawingPen::Yellow;})==8,"Edge leaders/reference lines did not retain thin yellow pens");
                check(drawing::drawing_pen_width_mm(sheet,drawing::DrawingPen::Yellow)==sheet.thin_line_mm,"Yellow leader is not thin on paper");
                check(std::ranges::all_of(layout.texts,[](const auto& text){return text.pen==drawing::DrawingPen::Green;}),"Edge specification text must be green");
                check(std::ranges::none_of(layout.lines,[](const auto& line){return line.pen==drawing::DrawingPen::White;}),"Edge symbol retained a thick white stroke");
            }
            check(std::ranges::all_of(layout.lines,[&](const auto& line){return line.field_id=="symbol:"+instance.id;}),"Symbol strokes have no common editing identity");
            for(const auto& [key,row]:definition.variants) {
                const bool empty=definition.id=="ze:general-surface-texture:iso21920"&&key=="empty";
                check(definition.evaluate(key).empty()==empty,"Catalog variant has unexpected sketch visibility");
                if(empty) {
                    auto blank=instance;blank.variant=key;
                    check(symbols::instance_mesh(blank).edges.empty(),"Empty roughness variant emitted geometry");
                    auto empty_sheet=sheet;empty_sheet.title_block_symbols={blank};
                    const auto blank_layout=drawing::title_block_layout(empty_sheet,{});
                    check(blank_layout.lines.empty()&&blank_layout.texts.empty(),"Empty roughness left brackets, marks or text in the title block");
                }
            }
        }
        const auto tolerance_root=root/"config/symbols/geometric-tolerances";int tolerance_count=0;
        for(const auto& entry:std::filesystem::directory_iterator(tolerance_root))if(entry.path().extension()==".symz") {
            const auto d=symbols::Definition::load(entry.path());check(d.frame_layout.has_value(),"Tolerance frame has fixed borders");
            if(d.id.starts_with("ze:geometric-tolerance:"))for(const auto& [key,row]:d.variants) {
                sketcher::SymbolInstance colored;colored.id="tolerance-colors";colored.definition=d.serialized();colored.variant=key;
                for(const auto& edge:symbols::instance_mesh(colored).edges)
                    check(edge.color==(edge.filled_text?"#4DD811":"#F5CD50"),"Tolerance geometry/frame must be yellow and text green");
            }
            for(const auto& [key,row]:d.variants)for(const auto& cell:d.evaluate(key, d.id=="ze:datum-feature"?std::map<std::string,std::string>{{"Datum","A"}}:std::map<std::string,std::string>{{"Primary datum","A"},{"Secondary datum","B"},{"Tertiary datum","C"}})) {
                double ymin=1e100,ymax=-1e100;
                for(const auto& edge:cell.viewer_mesh().edges) {
                    const auto& semantic=edge.reference.semantic_key;
                    if(semantic.starts_with("sketch_axis:")||semantic.starts_with("dimension:")||semantic.find(":frame:")!=std::string::npos)continue;
                    for(auto point:edge.points){ymin=std::min(ymin,point.y);ymax=std::max(ymax,point.y);}
                }
                if(ymin<=ymax)check(std::abs(ymin+ymax)<1e-7,"Frame contents are not vertically centered");
            }
            if(d.id=="ze:datum-feature"){check(d.leader_ending==symbols::LeaderEnding::Triangle,"Datum default is not a triangle");continue;}
            tolerance_count+=static_cast<int>(d.variants.size());
            sketcher::SymbolInstance i;i.id="frame-test";i.definition=d.serialized();i.variant="PERPENDICULARITY/default";
            const auto width=[&](const auto& instance){double a=1e100,b=-1e100;for(const auto& edge:symbols::instance_mesh(instance).edges)for(auto p:edge.points){a=std::min(a,p.x);b=std::max(b,p.x);}return b-a;};
            const auto initial=width(i);i.text_values["Tolerance"]="0.000000123456789";check(width(i)>initial+5,"Tolerance frame did not grow with text");
            if(d.fields.contains("Secondary datum")) {i.text_values["Secondary datum"]="B";const auto two=width(i);i.text_values["Tertiary datum"]="C";check(width(i)>=two+6.9,"Datum cells overlap or fail to grow");}
            const auto roundtrip=symbols::Definition::from_serialized(d.serialized());check(roundtrip.serialized()==d.serialized(),"Dynamic frame layout lost on save");
        }
        check(tolerance_count==14,"Geometric tolerance library incomplete");
        const auto bilateral=[&](const symbols::Definition& d,const std::string& variant) {
            symbols::Placement a;a.symbol.id="bilateral";a.symbol.definition=d.serialized();a.symbol.variant=variant;
            a.leader=true;a.symbol.x=40;a.symbol.y=15;
            auto b=a;b.symbol.id="bilateral-other";b.symbol.x=-40;
            const auto left=a.viewer_mesh(0.,true),right=b.viewer_mesh(0.,true);
            check(left.edges.size()==right.edges.size(),"Changing leader end changed symbol topology");
            for(std::size_t e=0;e<left.edges.size();++e) {
                check(left.edges[e].filled_text==right.edges[e].filled_text,"Leader end changed text semantics");
                if(left.edges[e].annotation&&left.edges[e].annotation->role==0) {
                    check(left.edges[e].points.size()==right.edges[e].points.size(),"Leader end changed glyph size");
                    for(std::size_t i=0;i<left.edges[e].points.size();++i) {
                        const auto p=left.edges[e].points[i],q=right.edges[e].points[i];
                        check(std::abs(p.x-q.x-80)<1e-8&&std::abs(p.y-q.y)<1e-8,"Leader end mirrored glyphs or changed weld side");
                    }
                }
            }
            const auto& l=std::ranges::find_if(left.edges,[](const auto& e){return e.annotation&&e.annotation->role==1;})->points;
            const auto& r=std::ranges::find_if(right.edges,[](const auto& e){return e.annotation&&e.annotation->role==1;})->points;
            check(l.front()==a.frame.origin&&r.front()==b.frame.origin,"Arrow contact moved");
            check(l.back().x<40&&r.back().x>-40,"Leader did not join the nearest side");
            check(std::abs(l.back().y-15)<1e-8&&std::abs(r.back().y-15)<1e-8,"Leader did not meet frame centre/reference line");
            const auto saved=symbols::placements_json({a,b});check(symbols::placements_from_json(saved)==std::vector<symbols::Placement>{a,b},"Bilateral symbol did not round trip");
        };
        for(const auto& entry:std::filesystem::directory_iterator(tolerance_root))if(entry.path().extension()==".symz") {
            const auto d=symbols::Definition::load(entry.path());bilateral(d,d.default_variant);
        }
        int weld_count=0;
        for(const auto& entry:std::filesystem::directory_iterator(root/"config/symbols/welding"))if(entry.path().extension()==".symz") {
            const auto d=symbols::Definition::load(entry.path());check(d.reference_line_layout.has_value(),"Weld lacks reference-line layout");weld_count+=static_cast<int>(d.variants.size());
            check(d.reference_line_layout->other_side_y==-1.,"Factory weld identification-line gap is not 1 mm");
            symbols::Placement around;around.symbol.id="all-around";around.symbol.definition=d.serialized();around.symbol.variant=d.default_variant;
            around.leader=true;around.weld_all_around=true;around.symbol.x=40;around.symbol.y=15;
            for(double side:{-1.,1.}) {
                around.symbol.x=40*side;const auto mesh=around.viewer_mesh(0.,true);
                check(std::ranges::count_if(mesh.edges,[](const auto& e){return e.annotation&&e.annotation->role==6&&!e.filled_text;})==1,"Weld all-around ring missing or filled");
            }
            for(const auto& [variant,row]:d.variants) {
                bilateral(d,variant);
                const auto prefix=variant.ends_with("/other_side")?"Other":"Arrow";
                const auto measure=[&](const auto& overrides){double left=1e100,right=-1e100;for(const auto& s:d.evaluate(variant,overrides))for(const auto& edge:s.viewer_mesh().edges) {
                    if(edge.reference.semantic_key.starts_with("sketch_axis:"))continue;
                    for(auto p:edge.points){left=std::min(left,p.x);right=std::max(right,p.x);}
                }return right-left;};
                const auto original=measure(std::map<std::string,std::string>{});
                if(variant=="SEAM/interface") {
                    const auto seam=d.evaluate(variant,{{"Seam width","3.5"},{"Seam length","120"}});
                    check(seam.size()==4&&seam[0].texts.at(0).value=="3.5"&&seam[1].circles.size()==1&&
                          seam[1].segments.size()==2&&seam[2].texts.at(0).value=="120"&&seam[3].segments.size()==1,
                          "Seam geometry or size fields missing");
                    auto drawing=drawing::DrawingDocument::create_default();
                    auto& marks=drawing.sheets.front().symbol_annotations;
                    for(const auto& type:{"SEAM/interface","SPOT/interface"}) {
                        symbols::Placement mark;
                        mark.symbol.id=kernel::make_stable_id();mark.symbol.variant=type;
                        mark.symbol.definition=d.serialized();mark.symbol.x=40;mark.symbol.y=15;
                        if(mark.symbol.variant==variant)mark.symbol.text_values={{"Seam width","3.5"},{"Seam length","120"}};
                        mark.frame.origin={50.,40.+25*marks.size(),0};mark.leader=true;
                        marks.push_back(std::move(mark));
                    }
                    const auto file=directory/"resistance.drwz";drawing.save(file);
                    const auto read=drawing::DrawingDocument::load(file);
                    check(read.sheets.front().symbol_annotations==marks&&
                          !read.sheets.front().symbol_annotations.front().viewer_mesh(0.,true).edges.empty(),
                          "Seam or spot indication changed after drawing reopen");
                }else if(variant=="SPOT/interface") {
                    const auto single=d.evaluate(variant);
                    check(single.size()==4&&single[1].circles.size()==1&&single[1].points.size()==1&&
                        single[1].points.front().y==0&&single[1].points.front().x>single[1].circles.front().radius&&
                        single[2].texts.empty()&&single.back().segments.size()==1,"Spot is not a single centered circle on the solid line");
                    const std::map<std::string,std::string> values{{"Spot diameter","5.5"},{"Spot series","125 (1234.5)"}};
                    const auto series=d.evaluate(variant,values);
                    check(series[0].texts.at(0).value=="5.5"&&series[2].texts.at(0).value=="125 (1234.5)"&&
                        measure(values)>original,"Spot diameter or series did not update the reference line");
                    auto spot=around;spot.symbol.variant=variant;
                    const auto placed=spot.viewer_mesh(0.,true);
                    check(std::ranges::none_of(placed.edges,[](const auto& e){return e.annotation&&e.annotation->role==6;}),
                        "A spot weld inherited the all-around ring");
                } else check(measure(std::map<std::string,std::string>{{std::string(prefix)+" length","12 x 123456789 (123456789)"}})>original+10,"Weld reference line did not grow with text");
                auto invalid=d;invalid.reference_line_layout->columns.front().push_back("missing");rejects([&]{invalid.validate();});
            }
            check(symbols::Definition::from_serialized(d.serialized()).serialized()==d.serialized(),"Weld layout persistence changed");
        }
        check(weld_count==74,"Expected 72 arc weld variants and both resistance welds");

        workspace::Workspace live;auto carrier=workspace::template_part_from_sketch(title,"Symbols");const auto id=carrier.document_id;
        live.add_part(std::move(carrier),{},directory/"undo.tblz");auto* state=live.open_part(id);const auto original=state->session.document().sketches.front();
        auto edited=original;auto moved_symbol=edited.symbols.front();moved_symbol.x=99;edited.update_symbol(moved_symbol);
        check(workspace::commit_template_sketch(live,id,edited),"Symbol edit did not commit");
        check(state->session.undo(),"Symbol edit has no Undo");check(state->session.document().sketches.front().symbols==original.symbols,"Undo lost symbol");
        check(state->session.redo(),"Symbol edit has no Redo");check(state->session.document().sketches.front().symbols==edited.symbols,"Redo lost symbol");
        std::filesystem::remove_all(directory);
        std::cout<<"Symbol embedding, variants, text choices, CAD binding, profile isolation and Undo/Redo passed\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

