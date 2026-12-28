#include <zima/workspace/template_operations.hpp>
#include <zima/workspace/template_object_operations.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/drawing/balloon.hpp>
#include <zima/sketcher/text_geometry.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/kernel/stable_id.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <set>
#include <tuple>

using namespace zima;
namespace fs=std::filesystem;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
const std::array<std::string,5> languages{"CS","EN","DE","FR","RU"};
bool repeats(const sketcher::Sketch& s,const sketcher::SketchSegment& line) {
    const auto* a=s.find_point(line.first_point_id);const auto* b=s.find_point(line.second_point_id);
    for(const auto& r:s.drawing_template->repeat_regions) {
        const auto in=[&](const auto* p){return p->x>=r.x-1e-6&&p->x<=r.x+r.width+1e-6&&p->y>=r.y-1e-6&&p->y<=r.y+r.height+1e-6;};
        if(in(a)&&in(b))return true;
    }
    return false;
}
document::PartDocument make_family() {
    std::vector<sketcher::Sketch> sources;
    for(const auto& language:languages)sources.push_back(drawing::load_template_sketch(fs::path("tests/fixtures/drawing-library")/("ZE-TITLE-BLOCK-"+language+".tblz"),[](auto&){}));
    std::set<std::string> common;
    for(const auto& line:sources.front().segments) {
        if(repeats(sources.front(),line))continue;
        const auto* a=sources.front().find_point(line.first_point_id);const auto* b=sources.front().find_point(line.second_point_id);
        const bool shared=std::ranges::all_of(sources,[&](const auto& s){
            const auto found=std::ranges::find(s.segments,line.id,&sketcher::SketchSegment::id);
            if(found==s.segments.end()||repeats(s,*found))return false;
            const auto* x=s.find_point(found->first_point_id);const auto* y=s.find_point(found->second_point_id);
            return a->x==x->x&&a->y==x->y&&b->x==y->x&&b->y==y->y&&line.construction==found->construction&&line.centerline==found->centerline;
        });
        if(shared)common.insert(line.id);
    }
    check(!common.empty(),"No common title-block frame found");
    auto part=document::PartDocument::create_default();part.document_id="ze-title-block-family";part.name="ZE-TITLE-BLOCK";
    document::BodyHistoryGraph bodies;static_cast<void>(bodies.create_body("Title Block"));
    const auto add=[&](sketcher::Sketch sketch,const std::string& name,bool suppressed) {
        auto container=document::PartDocument::create_sketch_container();container.name=name;container.suppressed=suppressed;
        sketch.id="ze-title-block-sketch-"+name;sketch.name=name;sketch.owner_container_id=container.id;
        for(auto& region:sketch.drawing_template->repeat_regions)region.id=sketch.id+":"+region.id;
        for(auto& image:sketch.drawing_template->images)image.id=sketch.id+":"+image.id;
        sketch.drawing_template->sections["TitleBlock"]["Name"]=name;
        bodies.insert({document::PartHistoryKind::Feature,container.id});part.history.push_back(container);part.sketches.push_back(std::move(sketch));
    };
    auto base=sources.front();base.texts.clear();base.symbols.clear();base.drawing_template->field_ids.clear();base.drawing_template->images.clear();base.drawing_template->repeat_regions.clear();
    base.drawing_template->sections["TitleBlock"].erase("Locale");
    std::vector<std::string> remove;for(const auto& line:base.segments)if(!common.contains(line.id))remove.push_back(line.id);
    for(const auto& id:remove)base.remove_geometry(id);
    check(base.circles.empty()&&base.arcs.empty()&&base.bsplines.empty()&&base.ellipses.empty(),"Factory frame contains unsupported shared curves");
    std::set<std::string> used;for(const auto& line:base.segments){used.insert(line.first_point_id);used.insert(line.second_point_id);}
    std::erase_if(base.points,[&](const auto& p){return !used.contains(p.id);});
    base.constraints.clear();base.dimensions.clear();base.validate();add(std::move(base),"Frame",false);
    for(std::size_t i=0;i<languages.size();++i) {
        auto sketch=std::move(sources[i]);for(const auto& id:common)sketch.remove_geometry(id);
        add(std::move(sketch),languages[i],true);
    }
    part.set_body_history(bodies);
    document::FamilyTable table;
    for(const auto& container:part.history){table.columns.push_back(container.name);table.bindings[container.name]={"feature",container.id,{}};}
    for(const auto& language:languages) {
        document::FamilyInstance row;row.name=language;row.id="ze-title-block-variant-"+language;
        for(const auto& column:table.columns)row.values[column]=column=="Frame"||column==language?"yes":"no";
        table.instances.push_back(std::move(row));
    }
    document::validate_family_table(table,part.name);part.family_table=document::serialize_family_table(table);
    part.resolve_constructions();part.validate_body_ownership();return part;
}
// Author ordinary frame sketches in right-to-left paper coordinates. Keep
// the ZE title block's bottom/right inset and use a nominal two-inch zone grid.
void add_ansi_frames(document::PartDocument& part) {
    auto table=document::parse_family_table(part.family_table);
    auto graph=part.body_history;
    for(const auto& size:drawing::sheet_sizes) {
        const std::string name=size.name;
        if(!name.starts_with("ANSI "))continue;
        const auto key="ANSI_"+name.substr(5);
        if(table.bindings.contains(key))continue;
        auto container=document::PartDocument::create_sketch_container();
        container.name=name;container.suppressed=true;
        auto sketch=drawing::create_template_sketch(false,name);
        sketch.id="ze-frame-sketch-"+key;sketch.owner_container_id=container.id;
        auto& data=*sketch.drawing_template;
        data.sections["Format"]["SheetFormat"]=name;
        data.sections["Format"]["Orientation"]=size.width_mm>size.height_mm?"landscape":"portrait";
        data.sections["Frame"]["TrimmingMarks"]="true";
        const auto point=[&](double x,double y) {
            const auto id="p"+std::to_string(sketch.points.size()+1);
            sketch.points.push_back({id,x,y});return id;
        };
        const auto line=[&](double a,double b,double c,double d,const char* pen="GREEN") {
            const auto id="s"+std::to_string(sketch.segments.size()+1);
            sketch.segments.push_back({id,point(a,b),point(c,d)});data.pens[id]=pen;
        };
        const auto label=[&](double x,double y,const std::string& value) {
            sketcher::SketchText t;
            t.id="t"+std::to_string(sketch.texts.size()+1);t.modeling_geometry=false;
            t.value=value;t.height=3.0;t.flipped=true;t.anchor_x=x;t.anchor_y=y;
            t.horizontal=sketcher::TextHorizontalAlignment::Center;
            t.vertical=sketcher::TextVerticalAlignment::Middle;t.anchor_point_id=point(x,y);
            sketcher::rebuild_text_contours(t,true);sketch.texts.push_back(std::move(t));
        };
        const double left=size.width_mm-20,top=size.height_mm-10;
        for(double margin:{0.,5.}) {
            const auto pen=margin==0?"WHITE":"GREEN";
            const auto start=10-margin;
            line(start,start,left+margin,start,pen);line(left+margin,start,left+margin,top+margin,pen);
            line(left+margin,top+margin,start,top+margin,pen);line(start,top+margin,start,start,pen);
        }
        const int nx=static_cast<int>(std::round(size.width_mm/50.8));
        const int ny=static_cast<int>(std::round(size.height_mm/50.8));
        const double dx=(left-10)/nx,dy=(top-10)/ny;
        for(int i=0;i<nx;++i) {
            const double x=left-i*dx;
            if(i){line(x,5,x,10);line(x,top,x,top+5);}
            for(double y:{7.5,top+2.5})label(x-dx/2,y,std::to_string(i+1));
        }
        constexpr std::string_view letters="ABCDEFGHJKLMNPQRSTUVWXYZ";
        for(int j=0;j<ny;++j) {
            const double y=top-j*dy;
            if(j){line(5,y,10,y);line(left,y,left+5,y);}
            for(double x:{7.5,left+2.5})label(x,y-dy/2,std::string(1,letters.at(j)));
        }
        sketch.validate();
        graph.insert({document::PartHistoryKind::Feature,container.id});
        part.history.push_back(container);part.sketches.push_back(std::move(sketch));
        for(auto& row:table.instances)row.values[key]="no";
        table.columns.push_back(key);table.bindings[key]={"feature",container.id,{}};
        document::FamilyInstance variant;variant.name=name;variant.id="ze-frame-variant-"+key;
        for(const auto& column:table.columns)variant.values[column]=column==key?"yes":"no";
        table.instances.push_back(std::move(variant));
    }
    part.set_body_history(std::move(graph));document::validate_family_table(table,part.name);
    part.family_table=document::serialize_family_table(table);
    part.resolve_constructions();part.validate_body_ownership();
}

// Retain the localized ZE lettering, geometry, projection symbol and BOM.
// Resolve units from the actual source, including mixed-unit BOM rows.
void make_inch_title(document::PartDocument& part) {
    part.name="ZE-TITLE-BLOCK-IN";part.document_id="ze-title-block-family-in";
    auto table=document::parse_family_table(part.family_table);
    for(auto& row:table.instances)row.id="ze-title-block-in-variant-"+row.name;
    part.family_table=document::serialize_family_table(table);
    for(auto& sketch:part.sketches) {
        auto& data=*sketch.drawing_template;
        for(auto& t:sketch.texts) {
            const auto old=t.value;
            if(old=="&sheet.format")t.value="&sheet.format  &document.length_unit";
            else if(old=="ISO 2768-m"||old=="ISO 8015:2011")t.value="-";
            else if(old=="&hmotnost"&&t.anchor_y>60) {
                t.value="&hmotnost &document.mass_unit";t.height=2;
            } else if(old=="[Kg]"||old=="[kg]")t.value="–";
            else for(const std::string unit:{"[Kg]","[kg]"}) {
                if(auto pos=t.value.find(unit);pos!=std::string::npos)
                    t.value.replace(pos,unit.size(),"[&document.mass_unit]");
            }
            if(t.value==old)continue;
            if(auto it=data.field_ids.find(t.id);it!=data.field_ids.end()) {
                auto& field=data.sections.at("Field."+it->second);
                field["Text"]=t.value;field["Default"]=it->second=="SHEET_FORMAT"?"ANSI A":t.value;
            }
            sketcher::rebuild_text_contours(t,true);
        }
        sketch.validate();
    }
    part.resolve_constructions();part.validate_body_ownership();
}

document::PartDocument make_frames() {
    auto part=document::PartDocument::create_default();part.document_id="ze-drawing-frame-family";part.name="ZE-DRAWING-FRAME";
    document::BodyHistoryGraph bodies;static_cast<void>(bodies.create_body("Frame"));document::FamilyTable table;
    for(const auto* format:{"A4","A3","A2","A1","A0"}) {
        auto sketch=drawing::load_template_sketch(fs::path("tests/fixtures/drawing-library")/(std::string("ZE-")+format+".frmz"),[](auto& text){sketcher::rebuild_text_contours(text,true);});
        auto container=document::PartDocument::create_sketch_container();container.name=format;container.suppressed=std::string(format)!="A4";
        sketch.id=std::string("ze-frame-sketch-")+format;sketch.name=format;sketch.owner_container_id=container.id;
        bodies.insert({document::PartHistoryKind::Feature,container.id});part.history.push_back(container);part.sketches.push_back(std::move(sketch));
        table.columns.push_back(format);table.bindings[format]={"feature",container.id,{}};
    }
    part.set_body_history(bodies);
    for(const auto& column:table.columns) {
        document::FamilyInstance row;row.name=column;row.id="ze-frame-variant-"+column;
        for(const auto& name:table.columns)row.values[name]=name==column?"yes":"no";
        table.instances.push_back(std::move(row));
    }
    document::validate_family_table(table,part.name);part.family_table=document::serialize_family_table(table);
    part.resolve_constructions();part.validate_body_ownership();return part;
}
void verify_frames_and_bom(const fs::path& directory) {
    const auto frames=document::PartDocument::load("config/formats/ZE-DRAWING-FRAME.frmz");const auto frame_path=directory/"ZE-DRAWING-FRAME.frmz";frames.save(frame_path);
    workspace::Workspace live;auto pin=document::PartDocument::create_default(),plate=document::PartDocument::create_default();
    live.add_part(pin);live.add_part(plate);auto assembly=assembly::AssemblyDocument::create_default();kernel::BodyResult empty;
    auto a=assembly::AssemblyDocument::create_part_occurrence("Pin",pin.document_id,{},empty);a.occurrence_id="a";
    auto b=a;b.occurrence_id="b";auto c=assembly::AssemblyDocument::create_part_occurrence("Plate",plate.document_id,{},empty);c.occurrence_id="c";
    assembly.components={a,b,c};live.add_assembly(assembly);
    auto doc=drawing::DrawingDocument::create_default();doc.source_document_id=assembly.document_id;auto& sheet=doc.sheets.front();
    workspace::load_drawing_template(doc,sheet.id,directory/"ZE-TITLE-BLOCK.tblz",true,&live,{},"ze-title-block-variant-CS");
    check(sheet.bom_rows.size()==2&&sheet.bom_rows.front().quantity==2,"Assembly Drawing lost grouped BOM quantities");
    kernel::ViewerMesh mesh;mesh.edges={{{{0,0,0},{20,0,0}},{"pin-solid","edge","1:a"}},{{{0,10,0},{20,10,0}},{"plate-solid","edge","1:c"}}};
    auto view=drawing::DrawingDocument::create_view(assembly.document_id,{},mesh,drawing::ViewOrientation::Top);
    view.camera={{1,0,0},{0,1,0},{0,0,1}};drawing::refresh_view_geometry(view,mesh);sheet.views.push_back(view);
    drawing::show_all_balloons(sheet,view.id);check(sheet.balloons.size()==2,"Automatic positions missing from Assembly Drawing");
    const auto balloons=sheet.balloons;
    for(const auto& row:document::parse_family_table(frames.family_table).instances) {
        workspace::load_drawing_template(doc,sheet.id,frame_path,false,nullptr,{},row.id);
        if(row.name.starts_with("ANSI ")) {
            check(!sheet.frame_lines.empty()&&!sheet.frame_texts.empty()&&row.name==drawing::sheet_size(sheet.format).name,"Invalid ANSI family member");
            check(sheet.title_block_variant=="ze-title-block-variant-CS"&&sheet.balloons==balloons,"ANSI frame changed the title block or positions");
            continue;
        }
        drawing::DrawingSheet legacy;legacy.format=sheet.format;drawing::load_frame_template(legacy,fs::path("tests/fixtures/drawing-library")/("ZE-"+row.name+".frmz"));
        check(sheet.frame_lines.size()==legacy.frame_lines.size()&&sheet.frame_texts.size()==legacy.frame_texts.size(),"Frame family geometry differs from original format");
        check(sheet.title_block_variant=="ze-title-block-variant-CS"&&sheet.balloons==balloons,"Frame replacement changed title block or positions");
    }
    for(const auto& language:languages) {
        workspace::set_title_block_variant(doc,sheet.id,"ze-title-block-variant-"+language);
        const auto layout=drawing::title_block_layout(sheet,{});
        const auto number=std::ranges::find_if(sheet.title_block_texts,[](const auto& text){return text.text=="&bom.item_number";});
        check(number!=sheet.title_block_texts.end(),"Title block lacks the automatic item-number expression");
        const auto binding=sheet.title_block_repeat_bindings.at("texts").at(number-sheet.title_block_texts.begin());
        const auto region=std::ranges::find(sheet.repeat_regions,binding,&sketcher::SketchRepeatRegion::id);
        check(region!=sheet.repeat_regions.end(),"Item-number expression has no repeat region");
        for(const auto& balloon:sheet.balloons) {
            const auto row=std::ranges::find(sheet.bom_rows,balloon.item_number,&drawing::BomRow::item_number);
            check(row!=sheet.bom_rows.end(),"Balloon references a missing BOM row");
            auto position=number->position;const double offset=(row-sheet.bom_rows.begin())*region->step;
            if(region->direction=="up")position.y+=offset;else if(region->direction=="down")position.y-=offset;
            else if(region->direction=="left")position.x+=offset;else position.x-=offset;
            const bool matched=!balloon.unresolved&&std::ranges::any_of(layout.texts,[&](const auto& text){
                return text.text==std::to_string(balloon.item_number)&&text.position==position;});
            check(matched,"Automatic position does not match the title-block BOM");
        }
        check(sheet.balloons==balloons,"Language variant changed automatic positions");
    }
    doc.save(directory/"assembly-drawing.drwz");auto reopened=drawing::DrawingDocument::load(directory/"assembly-drawing.drwz");
    check(reopened.sheets.front().balloons==balloons&&reopened.sheets.front().frame_definition==sheet.frame_definition,"Drawing persistence lost frame or positions");
    workspace::set_frame_variant(reopened,sheet.id,"ze-frame-variant-A4");
    check(reopened.sheets.front().format==drawing::SheetFormat::A4&&reopened.sheets.front().balloons==balloons,"Embedded frame replacement failed");
}
void add_localized_variant(document::PartDocument& part, bool italian) {
    const std::string code=italian?"IT":"PL";
    const std::string locale=italian?"it":"pl";
    auto table=document::parse_family_table(part.family_table);
    if(table.bindings.contains(code))return;
    const auto source=std::ranges::find(part.sketches,"EN",&sketcher::Sketch::name);
    check(source!=part.sketches.end()&&source->drawing_template,"English title block is missing");
    auto sketch=*source;
    auto container=document::PartDocument::create_sketch_container();
    container.name=code;container.suppressed=true;
    const auto previous=sketch.id;
    sketch.id="ze-title-block-sketch-"+code;sketch.name=code;sketch.owner_container_id=container.id;
    auto& data=*sketch.drawing_template;
    data.sections["TitleBlock"]["Locale"]=locale;
    data.sections["TitleBlock"]["Name"]=code;
    for(auto& region:data.repeat_regions)region.id=sketch.id+region.id.substr(previous.size());
    for(auto& image:data.images)image.id=sketch.id+image.id.substr(previous.size());
    using Labels = std::map<std::string,std::string>;
    const Labels labels = italian ? Labels{
        {"STOCK","SEMILAVORATO"},{"item","pos."},{"Number","Numero"},
        {"DRAWING – STANDARD","DISEGNO – NORMA"},{"MATERIAL","MATERIALE"},{"[pcs]","[pz]"},
        {"Mass:","Massa:"},{"Quantity:","Quantità:"},{"Mass [Kg]:","Massa [kg]:"},
        {"Quantity [pcs]:","Quantità [pz]:"},{"Format:","Formato:"},{"Projection:","Proiezione:"},
        {"Accuracy:","Precisione:"},{"Surface roughness:","Rugosità:"},{"Edges:","Spigoli:"},
        {"Scale:","Scala:"},{"Tolerancing:","Tolleranze:"},{"Drawn by:","Disegnato da:"},
        {"Title:","Titolo:"},{"Approved by:","Approvato da:"},{"Date:","Data:"},
        {"Protected per ISO 16016","Tutela ISO 16016"},{"Drawing number:","N. disegno:"},
        {"Sheet: &sheet.position","Foglio: &sheet.position"},{"NAME – DESIGNATION","NOME – DESIGNAZIONE"}} : Labels{
        {"STOCK","PÓŁFABRYKAT"},{"item","poz."},{"Number","Numer"},
        {"DRAWING – STANDARD","RYSUNEK – NORMA"},{"MATERIAL","MATERIAŁ"},{"[pcs]","[szt.]"},
        {"Mass:","Masa:"},{"Quantity:","Ilość:"},{"Mass [Kg]:","Masa [kg]:"},
        {"Quantity [pcs]:","Ilość [szt.]:"},{"Format:","Format:"},{"Projection:","Rzutowanie:"},
        {"Accuracy:","Dokładność:"},{"Surface roughness:","Chropowatość:"},{"Edges:","Krawędzie:"},
        {"Scale:","Podziałka:"},{"Tolerancing:","Tolerowanie:"},{"Drawn by:","Rysował:"},
        {"Title:","Nazwa:"},{"Approved by:","Zatwierdził:"},{"Date:","Data:"},
        {"Protected per ISO 16016","Ochrona wg ISO 16016"},{"Drawing number:","Nr rysunku:"},
        {"Sheet: &sheet.position","Arkusz: &sheet.position"},{"NAME – DESIGNATION","NAZWA – OZNACZENIE"}};
    for(auto& text:sketch.texts) {
        const auto label=labels.find(text.value);
        if(label==labels.end())continue;
        text.value=label->second;
        sketcher::rebuild_text_contours(text,true);
    }
    auto graph=part.body_history;
    graph.insert({document::PartHistoryKind::Feature,container.id});
    part.history.push_back(container);part.sketches.push_back(std::move(sketch));
    part.set_body_history(std::move(graph));
    for(auto& row:table.instances)row.values[code]="no";
    table.columns.push_back(code);table.bindings[code]={"feature",container.id,{}};
    document::FamilyInstance variant;variant.name=code;variant.id="ze-title-block-variant-"+code;
    for(const auto& name:table.columns)variant.values[name]=name=="Frame"||name==code?"yes":"no";
    table.instances.push_back(std::move(variant));
    document::validate_family_table(table,part.name);
    part.family_table=document::serialize_family_table(table);
    part.user_parameter_values["name"].try_emplace(locale,italian?"Cartiglio":"Tabliczka rysunkowa");
    part.user_parameter_labels["name"].try_emplace(locale,italian?"Nome":"Nazwa");
    part.resolve_constructions();part.validate_body_ownership();
}

void verify(const document::PartDocument& part,const fs::path& directory) {
    const auto path=directory/"ZE-TITLE-BLOCK.tblz";part.save(path);
    auto reopened=document::PartDocument::load(path);check(reopened.sketches.size()==8,"Native title block lost Sketches");
    check(reopened.user_parameter_values.contains("name")&&reopened.user_parameter_values.at("name").size()==8,
        "Factory title block lost its shared and seven-language name values");
    for(const auto* language:{"","cs","en","de","fr","ru","pl","it"})check(!reopened.user_parameter_values.at("name").at(language).empty(),
        "Factory title-block name value is empty");
    check(reopened.body_history.bodies().size()==1&&!reopened.body_history.active_body_id().empty(),"Title block must open with an active Body");
    for(const auto& sketch:reopened.sketches)check(reopened.body_owner_for_object(sketch.owner_container_id)!=nullptr,"Title-block Sketch is outside a Body");
    for(const auto& sketch:reopened.sketches) {
        for(const auto* id:{"g1","g2","g5","g7","g8","g9","g10","g11","g14","g15","g16","g17","g18","g19","g20","g22"})
            check(std::ranges::find(sketch.segments,std::string(id),&sketcher::SketchSegment::id)==sketch.segments.end(),"Title block contains superseded edge-symbol lines");
        if(sketch.name!="Frame")check(std::ranges::count_if(sketch.symbols,[](const auto& instance){
            return nlohmann::json::parse(instance.definition).value("id","")=="ze:general-edges:iso13715";
        })==1,"Language Sketch must contain exactly one ISO 13715 instance");
    }
    workspace::Workspace live;const auto id=workspace::open_drawing_template(live,path);
    check(live.open_part(id)->native_drawing_template&&workspace::family_references(live,id).size()>=6,"Native editor or Sketch presence is unavailable");
    auto text=live.open_part(id)->session.document().sketches.at(1);text.texts.front().value="Edited";
    check(workspace::commit_template_sketch(live,id,text),"Language Sketch edit failed");
    check(live.open_part(id)->session.undo(),"Language Sketch Undo failed");
    const auto table=document::parse_family_table(part.family_table);
    {
        auto drawing=drawing::DrawingDocument::create_default();
        auto& sheet=drawing.sheets.front();
        workspace::load_drawing_template(drawing,sheet.id,path,true,nullptr,{},"ze-title-block-variant-PL");
        check(sheet.title_block_locale=="pl"&&!sheet.title_block_images.empty()&&
              std::ranges::any_of(sheet.title_block_texts,[](const auto& text){return text.text=="Rysował:";}),
              "Polish title block lost its language, logo or labels");
        workspace::load_drawing_template(drawing,sheet.id,path,true,nullptr,{},"ze-title-block-variant-IT");
        check(sheet.title_block_locale=="it"&&!sheet.title_block_images.empty()&&
              std::ranges::any_of(sheet.title_block_texts,[](const auto& text){return text.text=="Disegnato da:";}),
              "Italian title block lost its language, logo or labels");
    }
    for(std::size_t i=0;i<languages.size();++i) {
        auto doc=drawing::DrawingDocument::create_default();const auto sheet_id=doc.sheets.front().id;
        workspace::load_drawing_template(doc,sheet_id,path,true,nullptr,{},table.instances[i].id);
        auto& sheet=doc.sheets.front();sheet.bom_rows.resize(3);
        for(std::size_t n=0;n<sheet.bom_rows.size();++n){sheet.bom_rows[n].item_number=int(n+1);sheet.bom_rows[n].quantity=2;}
        const auto result=drawing::title_block_layout(sheet,{});
        drawing::DrawingSheet legacy;legacy.bom_rows=sheet.bom_rows;
        drawing::load_title_block_template(legacy,fs::path("tests/fixtures/drawing-library")/("ZE-TITLE-BLOCK-"+languages[i]+".tblz"));
        const auto expected=drawing::title_block_layout(legacy,{});
        check(result.lines.size()==expected.lines.size(),"Family variant changed frame/repeated line count");
        check(result.texts.size()==expected.texts.size(),"Family variant changed text/BOM count");
        const auto names=[](const auto& texts){std::multiset<std::string> values;for(const auto& t:texts)values.insert(t.text);return values;};
        check(names(result.texts)==names(expected.texts),"Family variant changed localized text or parameter values");
        const auto geometry=[](const auto& lines){
            std::multiset<std::tuple<double,double,double,double,drawing::DrawingPen,bool>> values;
            for(const auto& line:lines)values.emplace(line.first.x,line.first.y,line.second.x,line.second.y,line.pen,line.centerline);
            return values;
        };
        check(geometry(result.lines)==geometry(expected.lines),"Family variant changed line coordinates or styles");
        const auto typography=[](const auto& texts){
            std::multiset<std::tuple<std::string,double,double,double,double,bool,std::string,std::string,std::string,drawing::DrawingPen>> values;
            for(const auto& t:texts)values.emplace(t.text,t.position.x,t.position.y,t.height,t.angle,t.flipped,t.font,t.alignment,t.vertical_alignment,t.pen);
            return values;
        };
        check(typography(result.texts)==typography(expected.texts),"Family variant changed text placement or orientation");
        const auto initial_symbols=sheet.title_block_symbols;
        const auto initial_texts=typography(sheet.title_block_texts);
        const auto initial_field_count=sheet.title_block_fields.size();
        workspace::load_drawing_template(doc,sheet_id,"config/formats/ZE-DRAWING-FRAME.frmz",false,nullptr,{},"ze-frame-variant-A4");
        auto settings=workspace::sheet_settings(sheet);settings.format=drawing::SheetFormat::A3;
        workspace::set_drawing_sheet(doc,sheet_id,settings);
        check(sheet.title_block_symbols==initial_symbols,"Sheet format change modified title-block symbols");
        const auto verification_bom_rows=sheet.bom_rows;
        workspace::load_drawing_template(doc,sheet_id,path,true,nullptr,{},table.instances[i].id);
        sheet.bom_rows=verification_bom_rows;
        const auto replaced=drawing::title_block_layout(sheet,{});
        check(sheet.title_block_symbols==initial_symbols,"Reinserting title block duplicated symbol instances");
        check(geometry(replaced.lines)==geometry(result.lines),"Reinserting title block after format change duplicated lines");
        // Resolved system fields intentionally change from A4 to A3. Compare
        // authored texts and field counts rather than their resolved values.
        check(typography(sheet.title_block_texts)==initial_texts&&sheet.title_block_fields.size()==initial_field_count,
            "Reinserting title block after format change duplicated authored text or fields");
        doc.save(directory/"inserted.drwz");auto saved=drawing::DrawingDocument::load(directory/"inserted.drwz");
        check(saved.sheets.front().title_block_definition==sheet.title_block_definition&&saved.sheets.front().title_block_variant==table.instances[i].id,
            "Drawing lost embedded definition or selected variant");
        workspace::set_title_block_variant(saved,sheet_id,table.instances[(i+1)%5].id);
        check(saved.sheets.front().title_block_variant==table.instances[(i+1)%5].id,"Embedded variant switch failed");
    }
    // A region in a language Sketch must not repeat the separate base Sketch.
    auto scoped=drawing::DrawingDocument::create_default();const auto sheet_id=scoped.sheets.front().id;
    workspace::load_drawing_template(scoped,sheet_id,path,true,nullptr,{},table.instances.front().id);
    check(scoped.sheets.front().title_block_repeat_bindings.at("lines").front().empty(),"Base frame inherited a language repeat region");
    verify_frames_and_bom(directory);
}

document::PartDocument regenerate_library(const fs::path& output,const fs::path& metadata_source={}) {
    check(metadata_source.empty()||fs::exists(metadata_source),"The authored metadata source does not exist");
    const bool frame=output.extension()==".frmz";
    auto part=frame?make_frames():make_family();
    const auto source=!metadata_source.empty()?metadata_source:fs::exists(output)?output:
        fs::path("config/formats")/(frame?"ZE-DRAWING-FRAME.frmz":"ZE-TITLE-BLOCK.tblz");
    if(fs::exists(source)) {
        const auto authored=document::PartDocument::load(source);
        part.user_parameters=authored.user_parameters;
        part.user_parameter_order=authored.user_parameter_order;
        part.user_parameter_labels=authored.user_parameter_labels;
        part.user_parameter_values=authored.user_parameter_values;
    }
    if(frame)add_ansi_frames(part);
    else {
        add_localized_variant(part,false);add_localized_variant(part,true);
        if(output.filename()=="ZE-TITLE-BLOCK-IN.tblz")make_inch_title(part);
    }
    return part;
}
}
int main(int argc,char** argv){try{
    if(argc==3&&std::string_view(argv[1])=="--inch-library") {
        const auto dest=fs::path(argv[2]);
        auto frame=document::PartDocument::load("config/formats/ZE-DRAWING-FRAME.frmz");
        auto title=document::PartDocument::load("config/formats/ZE-TITLE-BLOCK.tblz");
        add_ansi_frames(frame);make_inch_title(title);
        fs::create_directories(dest);
        check(!fs::exists(dest/"ZE-DRAWING-FRAME.frmz")&&!fs::exists(dest/"ZE-TITLE-BLOCK-IN.tblz"),"Choose a fresh output directory");
        frame.save(dest/"ZE-DRAWING-FRAME.frmz");title.save(dest/"ZE-TITLE-BLOCK-IN.tblz");
        return 0;
    }
    if(argc==3&&(std::string(argv[1])=="--add-polish"||std::string(argv[1])=="--add-italian")) {
        const bool italian=std::string(argv[1])=="--add-italian";
        const bool frame=fs::path(argv[2]).extension()==".frmz";
        auto part=document::PartDocument::load(frame?"config/formats/ZE-DRAWING-FRAME.frmz":"config/formats/ZE-TITLE-BLOCK.tblz");
        if(frame) {
            part.user_parameter_values["name"].try_emplace(italian?"it":"pl",italian?"Squadratura":"Ramka rysunkowa");
            part.user_parameter_labels["name"].try_emplace(italian?"it":"pl",italian?"Nome":"Nazwa");
        }else add_localized_variant(part,italian);
        part.save(fs::path(argv[2]));
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--verify") {
        const auto directory=fs::temp_directory_path()/("zima-title-family-"+kernel::make_stable_id());fs::create_directory(directory);
        const auto original=document::PartDocument::load("config/formats/ZE-TITLE-BLOCK.tblz");
        verify(original,directory);
        auto authored=original;authored.user_parameters["custom_field"]="Preserved custom value";authored.user_parameter_order.push_back("custom_field");
        authored.user_parameter_values["custom_field"]={{"","Preserved custom value"},{"fr","Custom French value"}};
        authored.user_parameter_labels["custom_field"]={{"en","Custom label"}};
        const auto custom=directory/"metadata-preservation.tblz";authored.save(custom);
        auto generated=regenerate_library(custom);generated.save(custom);const auto saved=document::PartDocument::load(custom);
        check(saved.user_parameters==authored.user_parameters&&saved.user_parameter_order==authored.user_parameter_order&&
            saved.user_parameter_values==authored.user_parameter_values&&saved.user_parameter_labels==authored.user_parameter_labels,
            "Regeneration lost authored parameter values, order or localized labels");
        std::cout<<"Native eight-Sketch title block, seven Family variants and metadata preservation verified at "<<directory<<'\n';
    } else {
        check(argc==2||(argc==4&&std::string(argv[2])=="--metadata-from"),"Specify the output tblz path or --verify");
        const auto part=regenerate_library(fs::path(argv[1]),argc==4?fs::path(argv[3]):fs::path{});part.save(fs::path(argv[1]));
        std::cout<<"Wrote native Part title block with seven shared-name variants\n";
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
