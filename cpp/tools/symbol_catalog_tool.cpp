#include <zima/symbols/definition.hpp>
#include <zima/symbols/native_document.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/document/mech_groove.hpp>
#include <nlohmann/json.hpp>
#include <QFile>
#include <zima/sketcher/text_geometry.hpp>
#include <QGuiApplication>
#include <QImage>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <iostream>
#include <set>
#include <cmath>
#include <limits>
using namespace zima;
namespace {
sketcher::Sketch sketch(const std::string& id){auto s=sketcher::Sketch::create_default();s.id=id;s.name=id;return s;}
void line(sketcher::Sketch& s,const std::string& id,double x,double y,double u,double v) {
    s.points.push_back({id+":a",x,y,true});s.points.push_back({id+":b",u,v,true});s.segments.push_back({id,id+":a",id+":b"});
}
void text(sketcher::Sketch& s,const std::string& id,const std::string& value,double x,double y,double height=2.5) {
    auto t=sketcher::Sketch::create_text();t.id=id;t.value=value;t.anchor_x=x;t.anchor_y=y;t.height=height;t.modeling_geometry=false;t.color=sketcher::SketchTextColor::White;
    sketcher::rebuild_text_contours(t,true);s.texts.push_back(std::move(t));
}
void bracket(sketcher::Sketch& s,const std::string& id,double x,double bottom,double height,bool opening) {
    const double radius=height,cy=bottom+height/2,pi=std::acos(-1.0);
    const double cx=x+(opening?radius:-radius);
    const double start=opening?5*pi/6:-pi/6,end=start+pi/3;
    s.points.push_back({id+":center",cx,cy,true});
    s.points.push_back({id+":start",cx+radius*std::cos(start),cy+radius*std::sin(start),true});
    s.points.push_back({id+":end",cx+radius*std::cos(end),cy+radius*std::sin(end),true});
    s.arcs.push_back({id,id+":center",id+":start",id+":end",radius,start,end,false});
}
void texture_colors(symbols::Definition& d,sketcher::SketchTextColor text_color) {
    for(auto& s:d.sketches) {
        for(const auto& curve:s.segments)d.pens[s.id][curve.id]="yellow";
        for(const auto& curve:s.arcs)d.pens[s.id][curve.id]="yellow";
        for(const auto& curve:s.circles)d.pens[s.id][curve.id]="yellow";
        for(auto& t:s.texts)t.color=text_color;
    }
}
symbols::Definition annotation_text() {
    symbols::Definition d;d.id="ze:annotation:text";d.name="ZE-TEXT";
    auto base=sketch(d.id+":base");text(base,"annotation:text","Text",0,0);
    d.fields["Text"]={base.id,"annotation:text",{},true};
    d.variants["text"].sketches={base.id};d.variants["text"].text_values["Text"]="Text";
    d.sketches={std::move(base)};d.default_variant="text";d.insertion_point={0,0};
    d.validate();return d;
}
symbols::Definition manual_bend_note() {
    symbols::Definition d;d.id="ze:sheetm:bend-note";d.name="ZE-BEND-NOTE";
    auto base=sketch(d.id+":text");base.name="Text";
    text(base,"bend:note","Ohyb 90° nahoru",0,0);
    base.texts.back().drawing_keep_readable=true;
    sketcher::rebuild_text_contours(base.texts.back(),true);
    d.fields["Text"]={base.id,"bend:note",{},true};
    const std::map<std::string,std::string> examples{
        {"cs","Ohyb 90° nahoru"},{"en","Bend 90° up"},{"de","Biegung 90° nach oben"},
        {"fr","Pli 90° vers le haut"},{"ru","Гиб 90° вверх"}};
    for(const auto& [language,value]:examples) {
        d.variants[language].sketches={base.id};d.variants[language].text_values["Text"]=value;
    }
    d.sketches={std::move(base)};d.default_variant="cs";d.insertion_point={0,0};
    d.validate();return d;
}
symbols::Definition historical_roughness() {
    symbols::Definition d;d.id="ze:surface-texture:iso1302-1978";d.name="ZE-SURFACE-TEXTURE-ISO1302-1978";
    auto base=sketch(d.id+":base");
    line(base,"roughness:left",-1.75,3.031,0,0);
    line(base,"roughness:right",0,0,3.5,6.062);
    text(base,"roughness:value","3,2",-1.75,7.062);
    base.texts.back().horizontal=sketcher::TextHorizontalAlignment::Right;
    base.texts.back().vertical=sketcher::TextVerticalAlignment::Middle;
    base.texts.back().anchor_x=1.5;base.texts.back().anchor_y=4.781;
    base.texts.back().drawing_keep_readable=true;sketcher::rebuild_text_contours(base.texts.back(),true);
    auto bar=sketch(d.id+":removal-required");line(bar,"roughness:removal",-1.75,3.031,1.75,3.031);
    base.name="Base";bar.name="Material removal required";
    d.sketches={base,bar};d.fields["Specification"]={base.id,"roughness:value",{"0,4","0,8","1,6","3,2","6,3","12,5","Ra 0,4","Ra 0,8","Ra 1,6","Ra 3,2","Ra 6,3","Ra 12,5"},true};
    for(const auto* kind:{"any_process","material_removal"}) {
        auto& row=d.variants[kind];row.sketches={base.id};
        if(std::string(kind)=="material_removal")row.sketches.push_back(bar.id);
    }
    d.default_variant="material_removal";texture_colors(d,sketcher::SketchTextColor::Green);
    d.validate();return d;
}
symbols::Definition roughness() {
    symbols::Definition d;d.id="ze:surface-texture:iso21920";d.name="ZE-SURFACE-TEXTURE-ISO21920";
    auto base=sketch(d.id+":base");
    line(base,"roughness:left",-1.75,3.031,0,0);line(base,"roughness:right",0,0,3.5,6.062);
    line(base,"roughness:standard-bar",-1.2,4.55,1.2,4.55);
    text(base,"roughness:value","Ra 3.2",5.0,5.062);
    base.texts.back().vertical=sketcher::TextVerticalAlignment::Top;
    base.texts.back().drawing_keep_readable=true;
    sketcher::rebuild_text_contours(base.texts.back(),true);
    auto longest=base.texts.back();longest.value="Ra 12,5";sketcher::rebuild_text_contours(longest,true);
    double right=0;for(const auto& contour:longest.contours)for(const auto& point:contour)right=std::max(right,point[0]);
    line(base,"roughness:top",3.5,6.062,right+1.,6.062);
    auto required=sketch(d.id+":removal-required");line(required,"roughness:removal",-1.75,3.031,1.75,3.031);
    auto forbidden=sketch(d.id+":removal-forbidden");forbidden.points.push_back({"roughness:circle-center",0,1.85,true});
    forbidden.circles.push_back({"roughness:circle","roughness:circle-center",.925,false});
    base.name="Base";required.name="Material removal required";forbidden.name="Material removal prohibited";
    d.sketches={base,required,forbidden};d.fields["Specification"]={base.id,"roughness:value",{"Ra 0.4","Ra 0.8","Ra 1.6","Ra 3.2","Ra 6.3","Ra 12.5","Rz 6.3","Rz 12.5"},true};
    d.variants["any_process"].sketches={base.id};d.variants["material_removal"].sketches={base.id,required.id};
    d.variants["no_material_removal"].sketches={base.id,forbidden.id};d.default_variant="material_removal";
    texture_colors(d,sketcher::SketchTextColor::Green);
    d.validate();return d;
}
void arrow(sketcher::Sketch& s,const std::string& id,double x,double y,double u,double v) {
    line(s,id+":line",x,y,u,v);const double n=std::hypot(x-u,y-v),dx=(x-u)/n,dy=(y-v)/n;
    line(s,id+":left",u,v,u+1.5*dx+.3*dy,v+1.5*dy-.3*dx);
    line(s,id+":right",u,v,u+1.5*dx-.3*dy,v+1.5*dy+.3*dx);
}
symbols::Definition general_roughness() {
    auto d=roughness();d.id="ze:general-surface-texture:iso21920";d.name="ZE-GENERAL-SURFACE-TEXTURE-ISO21920";
    for(auto& [key,row]:d.variants) {
        auto extra=sketch(d.id+":"+key);
        extra.name=key=="material_removal"?"General material removal":key=="no_material_removal"?"General no material removal":"General any process";
        const double x=26;
        line(extra,key+":left",x-1.75,3.031,x,0);line(extra,key+":right",x,0,x+3.5,6.062);
        line(extra,key+":top",x+3.5,6.062,x+5.5,6.062);line(extra,key+":standard-bar",x-1.2,4.55,x+1.2,4.55);
        if(key=="material_removal")line(extra,key+":removal",x-1.75,3.031,x+1.75,3.031);
        if(key=="no_material_removal") {extra.points.push_back({key+":center",x,1.85,true});extra.circles.push_back({key+":circle",key+":center",.925,false});}
        bracket(extra,key+":open",22,-.7,7.5,true);bracket(extra,key+":close",34,-.7,7.5,false);
        row.sketches.push_back(extra.id);d.sketches.push_back(std::move(extra));
    }
    texture_colors(d,sketcher::SketchTextColor::Green);
    d.variants["empty"]={};
    d.validate();return d;
}
symbols::Definition edges() {
    symbols::Definition d;d.id="ze:general-edges:iso13715";d.name="ZE-GENERAL-EDGES-ISO13715";
    const auto make=[&](const std::string& kind,double x,const std::string& field,const std::string& value,bool corner) {
        auto s=sketch(d.id+":"+kind);const auto key="edges:"+kind;
        line(s,key+":vertical",x+4,4,x+4,8.5);line(s,key+":bottom",x+4,4,x+15,4);
        line(s,key+":reference",x+3.5,3.5,x+15,3.5);arrow(s,key+":leader",x+3.5,3.5,x,0);
        for(const auto* suffix:{":reference",":leader:line",":leader:left",":leader:right"})d.pens[s.id][key+suffix]="yellow";
        if(corner) {const bool internal=kind=="internal";line(s,key+":corner-x",x,0,x+(internal?3:-3),0);line(s,key+":corner-y",x,0,x,internal?3:-3);}
        text(s,key+":value",value,x+5,4.8);
        d.fields[field]={s.id,key+":value",{"-0.1","-0.2","-0.5","+0.1","+0.2","+0.5","±0.2"},true};
        const auto id=s.id;d.sketches.push_back(std::move(s));return id;
    };
    const auto external=make("external",0,"External edges","-0.2",true);
    const auto internal=make("internal",19,"Internal edges","+0.2",true);
    const auto all=make("all",0,"All edges","-0.2",false);
    const auto exception=make("exception",42,"Exception","-0.1",false);
    auto brackets=sketch(d.id+":brackets");bracket(brackets,"edges:open",38,-.5,9.5,true);bracket(brackets,"edges:close",61,-.5,9.5,false);
    const auto brackets_id=brackets.id;d.sketches.push_back(std::move(brackets));
    const std::map<std::string,std::vector<std::string>> scopes{{"general",{external,internal}},{"external",{external}},{"internal",{internal}},{"all",{all}}};
    for(const auto& [scope,sketches]:scopes) {
        auto& row=d.variants[scope];row.sketches=sketches;
        auto one=row;one.sketches.push_back(exception);one.sketches.push_back(brackets_id);d.variants[scope+"_exception"]=one;
        one.hidden_texts={"Exception"};d.variants[scope+"_exceptions"]=one;
    }
    for(auto& s:d.sketches) {
        for(auto& t:s.texts)t.color=sketcher::SketchTextColor::Green;
        for(const auto& c:s.segments)if(!d.pens[s.id].contains(c.id))d.pens[s.id][c.id]="green";
        for(const auto& c:s.arcs)if(!d.pens[s.id].contains(c.id))d.pens[s.id][c.id]="green";
    }
    d.default_variant="general";d.validate();return d;
}
symbols::Definition geometric_tolerance(const std::string& kind) {
    symbols::Definition d;d.id="ze:geometric-tolerance:"+kind;d.name="ZE-"+kind+"-ISO1101";
    auto glyph=sketch(d.id+":characteristic");const auto ln=[&](const char* id,double x,double y,double u,double v){line(glyph,id,x,y,u,v);};
    const auto circle=[&](const std::string& id,double r){glyph.points.push_back({id+":center",3.5,3.5,true});glyph.circles.push_back({id,id+":center",r,false});};
    if(kind=="STRAIGHTNESS")ln("line",1.5,3.5,5.5,3.5);
    if(kind=="FLATNESS"){ln("bottom",1,2.2,4.8,2.2);ln("right",4.8,2.2,6,4.8);ln("top",6,4.8,2.2,4.8);ln("left",2.2,4.8,1,2.2);}
    if(kind=="CIRCULARITY"||kind=="CYLINDRICITY"||kind=="POSITION"||kind=="COAXIALITY")circle("circle",1.7);
    if(kind=="CYLINDRICITY"){ln("left",.8,1.2,2,5.8);ln("right",5,1.2,6.2,5.8);}
    if(kind=="COAXIALITY")circle("inner",.9);
    if(kind=="POSITION"){ln("horizontal",1,3.5,6,3.5);ln("vertical",3.5,1,3.5,6);}
    if(kind=="LINE-PROFILE"||kind=="SURFACE-PROFILE") {
        glyph.points.push_back({"center",3.5,2.5,true});glyph.points.push_back({"start",5.5,2.5,true});glyph.points.push_back({"end",1.5,2.5,true});
        glyph.arcs.push_back({"profile","center","start","end",2,0,std::acos(-1.0),false});
        if(kind=="SURFACE-PROFILE")ln("base",1.5,2.5,5.5,2.5);
    }
    if(kind=="PARALLELISM"){ln("first",1.5,1.5,3.5,5.5);ln("second",3.5,1.5,5.5,5.5);}
    if(kind=="PERPENDICULARITY"){ln("horizontal",1.3,1.7,5.7,1.7);ln("vertical",3.5,1.7,3.5,5.3);}
    if(kind=="ANGULARITY"){ln("bottom",1.2,1.7,5.8,1.7);ln("slant",1.2,1.7,4.8,5.3);}
    if(kind=="SYMMETRY"){ln("middle",1,3.5,6,3.5);ln("bottom",1.8,2.2,5.2,2.2);ln("top",1.8,4.8,5.2,4.8);}
    if(kind=="CIRCULAR-RUNOUT"||kind=="TOTAL-RUNOUT")arrow(glyph,"first",1.5,1.5,5.2,5.2);
    if(kind=="TOTAL-RUNOUT"){arrow(glyph,"second",3.2,1.5,6.9,5.2);ln("join",1.5,1.5,3.2,1.5);}
    const auto glyph_id=glyph.id;d.sketches.push_back(glyph);d.frame_layout=symbols::FrameLayout{};d.frame_layout->cells={glyph_id};
    auto tolerance=sketch(d.id+":tolerance");text(tolerance,"value","0.1",1,2.2);
    d.fields["Tolerance"]={tolerance.id,"value",{"0.01","0.02","0.05","0.1","0.2","0.5"},true};
    const auto tolerance_id=tolerance.id;d.sketches.push_back(tolerance);d.frame_layout->cells.push_back(tolerance_id);
    const bool form=kind=="STRAIGHTNESS"||kind=="FLATNESS"||kind=="CIRCULARITY"||kind=="CYLINDRICITY";
    auto& row=d.variants["default"];row.sketches={glyph_id,tolerance_id};row.text_values["Tolerance"]="0.1";
    if(!form)for(int i=0;i<3;++i) {
        const std::string field=i==0?"Primary datum":i==1?"Secondary datum":"Tertiary datum";
        auto datum=sketch(d.id+":datum-"+std::to_string(i));text(datum,"value",std::string(1,char('A'+i)),1,2.2);
        d.fields[field]={datum.id,"value",{"","A","B","C","D","E","F"},true};row.text_values[field]=i==0?"A":"";
        row.sketches.push_back(datum.id);d.frame_layout->cells.push_back(datum.id);d.sketches.push_back(datum);
    }
    for(auto& s:d.sketches){for(auto& p:s.points)p.y-=3.5;for(auto& t:s.texts){t.anchor_y-=3.5;sketcher::rebuild_text_contours(t,true);}}
    texture_colors(d,sketcher::SketchTextColor::Green);
    d.default_variant="default";d.insertion_point={0,0};d.validate();return d;
}
symbols::Definition welding(const std::string& kind) {
    symbols::Definition d;d.id="ze:welding:iso2553:"+kind;d.name="ZE-"+kind+"-WELD-ISO2553";
    d.reference_line_layout=symbols::ReferenceLineLayout{};
    d.reference_line_layout->other_side_y=-1.; // Factory drafting style, in mm.
    std::vector<std::string> sizes,glyphs,lengths;
    for(bool other:{false,true}) {
        const std::string side=other?"other_side":"arrow_side",prefix=other?"Other":"Arrow";
        const double y=other?d.reference_line_layout->other_side_y:0.,sign=other?-1.:1.;
        auto glyph=sketch(d.id+":"+side+":glyph");
        const auto ln=[&](const char* id,double x,double a,double u,double b){line(glyph,id,x,y+sign*a,u,y+sign*b);};
        if(kind=="FILLET"){ln("vertical",0,0,0,4);ln("slope",0,4,4,0);}
        if(kind=="SQUARE-BUTT"){ln("first",0,0,0,4);ln("second",2,0,2,4);}
        if(kind=="V-BUTT"){ln("first",0,4,2,0);ln("second",2,0,4,4);}
        if(kind=="BEVEL-BUTT"){ln("first",0,0,0,4);ln("second",0,0,3,4);}
        auto size=sketch(d.id+":"+side+":size"),length=sketch(d.id+":"+side+":length");
        const double text_y=other?y-3.5:y+1.;
        const std::string size_field=prefix+" size",length_field=prefix+" length";
        text(size,"value",kind=="FILLET"?"a3":"s5",0,text_y);
        text(length,"value","50",0,text_y);
        d.fields[size_field]={size.id,"value",kind=="FILLET"?std::vector<std::string>{"a3","a4","a5","a6","z4","z6"}:std::vector<std::string>{"s3","s5","s8","s10"},true};
        d.fields[length_field]={length.id,"value",{"","25","50","100","3 x 50 (100)"},true};
        auto& row=d.variants[side];row.sketches={size.id,glyph.id,length.id};
        row.text_values[size_field]=kind=="FILLET"?"a3":"s5";row.text_values[length_field]="50";
        sizes.push_back(size.id);glyphs.push_back(glyph.id);lengths.push_back(length.id);
        for(const auto& c:glyph.segments)d.pens[glyph.id][c.id]="yellow";
        d.sketches.push_back(std::move(size));d.sketches.push_back(std::move(glyph));d.sketches.push_back(std::move(length));
    }
    d.reference_line_layout->columns={sizes,glyphs,lengths};
    auto both=d.variants.at("arrow_side");const auto& other=d.variants.at("other_side");
    both.sketches.insert(both.sketches.end(),other.sketches.begin(),other.sketches.end());both.text_values.insert(other.text_values.begin(),other.text_values.end());
    d.variants["both_sides"]=std::move(both);d.default_variant="arrow_side";d.validate();return d;
}

symbols::Definition combined_family(const std::vector<symbols::Definition>& sources,const std::string& id,const std::string& name) {
    auto result=sources.front();result.id=id;result.name=name;result.variants.clear();
    for(std::size_t i=0;i<sources.size();++i) {
        const auto& source=sources[i];std::map<std::string,std::string> shared;
        for(const auto& [key,field]:source.fields)if(result.fields.contains(key))shared[field.sketch_id]=result.fields.at(key).sketch_id;
        if(i) {
            for(const auto& sketch:source.sketches)if(!shared.contains(sketch.id))result.sketches.push_back(sketch);
            for(const auto& [owner,pens]:source.pens)if(!shared.contains(owner))result.pens[owner]=pens;
            if(source.frame_layout) {
                std::vector<std::string> glyphs;
                for(const auto& cell:source.frame_layout->cells)if(!shared.contains(cell))glyphs.push_back(cell);
                result.frame_layout->cells.insert(result.frame_layout->cells.begin(),glyphs.begin(),glyphs.end());
            }
            if(source.reference_line_layout)for(std::size_t column=0;column<source.reference_line_layout->columns.size();++column)
                for(const auto& cell:source.reference_line_layout->columns[column])if(!shared.contains(cell))result.reference_line_layout->columns[column].push_back(cell);
            for(const auto& [key,field]:source.fields) {
                if(!result.fields.contains(key))result.fields[key]=field;
                else {
                    auto& combined=result.fields.at(key);
                    for(const auto& choice:field.choices)if(std::ranges::find(combined.choices,choice)==combined.choices.end())combined.choices.push_back(choice);
                }
            }
        }
        const auto kind=source.id.substr(source.id.find_last_of(':')+1);
        for(const auto& [key,original]:source.variants) {
            auto variant=original;for(auto& sketch:variant.sketches)if(shared.contains(sketch))sketch=shared.at(sketch);
            const auto row=kind+"/"+key;result.variants[row]=std::move(variant);
            if(i==0&&key==source.default_variant)result.default_variant=row;
        }
    }
    if(result.frame_layout) {
        result.frame_layout->cells.clear();
        for(const auto& sketch:result.sketches)if(std::ranges::none_of(result.fields,[&](const auto& item){return item.second.sketch_id==sketch.id;}))result.frame_layout->cells.push_back(sketch.id);
        for(const auto* key:{"Tolerance","Primary datum","Secondary datum","Tertiary datum"})if(result.fields.contains(key))result.frame_layout->cells.push_back(result.fields.at(key).sketch_id);
        if(result.variants.contains("POSITION/default"))result.default_variant="POSITION/default";
    }
    result.validate();return result;
}
void append_resistance_spot(symbols::Definition& family) {
    if(family.id!="ze:welding:iso2553:family"||!family.reference_line_layout||
            family.reference_line_layout->columns.size()!=3||family.variants.contains("SPOT/interface"))
        throw std::invalid_argument("Expected the original welding family without a resistance spot");
    const std::string prefix="ze:welding:iso2553:SPOT:interface:";
    auto diameter=sketch(prefix+"diameter"),glyph=sketch(prefix+"glyph"),series=sketch(prefix+"series");
    text(diameter,"value","5",0,1);
    text(series,"value","3 (30)",0,1);
    glyph.points.push_back({"center",2,0,true});
    glyph.circles.push_back({"spot","center",2,false});
    family.pens[glyph.id]["spot"]="yellow";
    family.fields["Spot diameter"]={diameter.id,"value",{"3","4","5","6","8"},true};
    family.fields["Spot series"]={series.id,"value",{"","2 (25)","3 (30)","5 (40)"},true};
    auto& row=family.variants["SPOT/interface"];
    row.sketches={diameter.id,glyph.id,series.id};
    row.text_values={{"Spot diameter","5"},{"Spot series",""}};
    for(std::size_t i=0;i<row.sketches.size();++i)
        family.reference_line_layout->columns[i].push_back(row.sketches[i]);
    family.sketches.push_back(std::move(diameter));
    family.sketches.push_back(std::move(glyph));
    family.sketches.push_back(std::move(series));
    family.validate();
}

void append_resistance_seam(symbols::Definition& family) {
    if(family.id!="ze:welding:iso2553:family"||!family.reference_line_layout||
            family.reference_line_layout->columns.size()!=3||family.variants.contains("SEAM/interface"))
        throw std::invalid_argument("Expected the original welding family without a resistance seam");
    const std::string prefix="ze:welding:iso2553:SEAM:interface:";
    auto width=sketch(prefix+"width"),glyph=sketch(prefix+"glyph"),length=sketch(prefix+"length");
    text(width,"value","5",0,1);
    text(length,"value","50",0,1);
    glyph.points.push_back({"center",3,0,true});
    glyph.circles.push_back({"seam","center",2,false});
    family.pens[glyph.id]["seam"]="yellow";
    line(glyph,"top",0,1,6,1);line(glyph,"bottom",0,-1,6,-1);
    family.fields["Seam width"]={width.id,"value",{"3","4","5","6","8"},true};
    family.fields["Seam length"]={length.id,"value",{"","25","50","100"},true};
    auto& row=family.variants["SEAM/interface"];
    row.sketches={width.id,glyph.id,length.id};
    row.text_values={{"Seam width","5"},{"Seam length","50"}};
    for(std::size_t i=0;i<row.sketches.size();++i)
        family.reference_line_layout->columns[i].push_back(row.sketches[i]);
    family.sketches.push_back(std::move(width));
    family.sketches.push_back(std::move(glyph));
    family.sketches.push_back(std::move(length));
    family.validate();
}

// Direction of the bisector and half-angle define a genuine native arc.
void weld_arc(sketcher::Sketch& s,const std::string& id,double x,double y,
              double radius,double middle,double half) {
    const double a=middle-half,b=middle+half;
    s.points.push_back({id+":center",x,y,true});
    s.points.push_back({id+":start",x+radius*std::cos(a),y+radius*std::sin(a),true});
    s.points.push_back({id+":end",x+radius*std::cos(b),y+radius*std::sin(b),true});
    s.arcs.push_back({id,id+":center",id+":start",id+":end",radius,a,b,false});
}
void append_weld_profiles(symbols::Definition& family) {
    if(family.id!="ze:welding:iso2553:family"||!family.reference_line_layout||
       family.reference_line_layout->columns.size()!=3||family.variants.contains("FLARE-V/arrow_side"))
        throw std::invalid_argument("Expected the original welding family");
    const double pi=std::acos(-1.);
    for(const std::string kind:{"FILLET","SQUARE-BUTT","V-BUTT","BEVEL-BUTT","FLARE-BEVEL","FLARE-V"}) {
        const bool flare=kind.starts_with("FLARE");
        for(const std::string contour:{"","flat","convex","concave"}) {
            if(contour.empty()&&!flare)continue;
            const auto group=kind+"/"+(contour.empty()?"":contour+"/");
            const auto source=flare?"SQUARE-BUTT/":kind+"/";
            for(const std::string side:{"arrow_side","other_side","both_sides"})
                family.variants[group+side]=family.variants.at(source+side);
            for(bool other:{false,true}) {
                const std::string side=other?"other_side":"arrow_side";
                const double y=other?family.reference_line_layout->other_side_y:0.,sign=other?-1.:1.;
                const auto old=family.variants.at(source+side).sketches.at(1);
                const auto id="ze:welding:iso2553:"+kind+":"+contour+":"+side+":glyph";
                auto glyph=sketch(id);
                if(flare) {
                    const double x=kind=="FLARE-V"?3.:0.;
                    if(x>0)weld_arc(glyph,"left",x-4,y,4,sign*pi/6,pi/6);
                    else line(glyph,"flat",0,y,0,y+sign*4);
                    weld_arc(glyph,"right",x+4,y,4,pi-sign*pi/6,pi/6);
                } else {
                    const auto it=std::ranges::find(family.sketches,old,&sketcher::Sketch::id);
                    if(it==family.sketches.end())throw std::invalid_argument("Missing factory weld glyph");
                    glyph=*it;
                    glyph.name=glyph.id=id;
                }
                if(!contour.empty()) {
                    // The supplemental mark follows the face of the basic symbol.
                    const bool fillet=kind=="FILLET";
                    const double x=fillet?2.85:kind=="FLARE-V"?3.:kind=="V-BUTT"?2.:kind=="BEVEL-BUTT"?1.5:1.;
                    const double h=fillet?2.85:5.15;
                    const double normal=sign*(fillet?pi/4:pi/2);
                    const double length=fillet?2.15:1.55;
                    const double dx=length*std::sin(normal),dy=-length*std::cos(normal);
                    if(contour=="flat")line(glyph,"cap",x-dx,y+sign*h-dy,x+dx,y+sign*h+dy);
                    else {
                        const double angle=normal+(contour=="convex"?0:pi);
                        const double r=length*1.6;
                        weld_arc(glyph,"cap",x-r*std::cos(angle),y+sign*h-r*std::sin(angle),r,angle,std::asin(length/r));
                    }
                }
                for(const auto& item:glyph.segments)family.pens[id][item.id]="yellow";
                for(const auto& item:glyph.arcs)family.pens[id][item.id]="yellow";
                family.reference_line_layout->columns[1].push_back(id);
                for(const auto& key:{group+side,group+"both_sides"})
                    std::ranges::replace(family.variants.at(key).sketches,old,id);
                family.sketches.push_back(std::move(glyph));
            }
        }
    }
    family.validate();
}

// Extend the issued library in place, retaining every existing Body, Sketch,
// Family binding and document ID. Run on a staged factory copy.
void extend_welding_library(const std::filesystem::path& file,bool profiles=false,bool seam=false) {
    auto part=document::PartDocument::load(file);
    auto definition=symbols::native_definition(part,false);
    const auto previous=definition.sketches.size();
    const auto existing=definition.variants;
    if(seam)append_resistance_seam(definition);
    else if(profiles)append_weld_profiles(definition);
    else append_resistance_spot(definition);
    auto table=document::parse_family_table(part.family_table);
    auto bodies=part.body_history;
    if(bodies.bodies().size()!=1||bodies.bodies().front().cursor!=bodies.bodies().front().entries.size())
        throw std::invalid_argument("Expected one complete factory welding Body");
    bodies.activate(bodies.bodies().front().scope.id);
    for(const auto& column:table.columns)
        if(table.bindings.at(column).kind!="feature")throw std::invalid_argument("Unexpected welding Family column");
    for(std::size_t i=previous;i<definition.sketches.size();++i) {
        auto item=definition.sketches[i];
        auto container=document::PartDocument::create_sketch_container();
        container.name=item.name;container.suppressed=true;
        item.owner_container_id=container.id;
        bodies.insert({document::PartHistoryKind::Feature,container.id});
        table.columns.push_back(item.id);
        table.bindings[item.id]={"feature",container.id,{}};
        for(auto& row:table.instances)row.values[item.id]="no";
        part.history.push_back(std::move(container));
        part.sketches.push_back(std::move(item));
    }
    for(const auto& [id,variant]:definition.variants)if(!existing.contains(id)) {
        document::FamilyInstance row;
        row.name=row.id=id;
        for(const auto& column:table.columns)
            row.values[column]=std::ranges::find(variant.sketches,column)!=variant.sketches.end()?"yes":"no";
        table.instances.push_back(std::move(row));
    }
    part.set_body_history(std::move(bodies));
    part.family_table=document::serialize_family_table(table);
    part.symbol_editor_definition=definition.serialized();
    part.validate_body_ownership();
    if(symbols::native_definition(part).serialized()!=definition.serialized())
        throw std::runtime_error("Weld family changed existing definitions");
    part.save(file);
    if(symbols::Definition::load(file).serialized()!=definition.serialized())
        throw std::runtime_error("Weld family did not survive native roundtrip");
}

symbols::Definition datum_feature() {
    symbols::Definition d;d.id="ze:datum-feature";d.name="ZE-DATUM-FEATURE";d.leader_ending=symbols::LeaderEnding::Triangle;
    auto label=sketch(d.id+":label");text(label,"letter","A",1,-1.3);
    d.fields["Datum"]={label.id,"letter",{"A","B","C","D","E","F"},true};
    d.frame_layout=symbols::FrameLayout{};d.frame_layout->cells={label.id};
    d.default_variant="default";d.variants["default"].sketches={label.id};d.sketches.push_back(std::move(label));d.validate();return d;
}

}
int main(int argc,char** argv) {
    QGuiApplication app(argc,argv);
    try {
        if(argc==3&&std::string(argv[1])=="--add-weld-profiles") {
            extend_welding_library(std::filesystem::u8path(argv[2]),true);
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--add-resistance-seam") {
            extend_welding_library(std::filesystem::u8path(argv[2]),false,true);
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--add-resistance-spot") {
            extend_welding_library(std::filesystem::u8path(argv[2]));
            return 0;
        }
        if(argc==3&&std::string(argv[1])=="--add-general-roughness-empty") {
            const auto root=std::filesystem::absolute(std::filesystem::u8path(argv[2]));
            const auto file=root/"config/symbols/general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz";
            auto part=document::PartDocument::load(file);
            const auto previous=symbols::native_definition(part);
            if(previous.id!="ze:general-surface-texture:iso21920")throw std::runtime_error("Wrong general roughness definition");
            auto table=document::parse_family_table(part.family_table);
            if(std::ranges::none_of(table.instances,[](const auto& row){return row.id=="empty";})) {
                document::FamilyInstance empty;empty.id="empty";empty.name="Empty";empty.shared_name=false;
                empty.labels={{"cs","Prázdná varianta"},{"en","Empty"},{"de","Leer"},{"fr","Vide"},{"ru","Пустой вариант"}};
                for(const auto& column:table.columns) {
                    const auto& binding=table.bindings.at(column);
                    if(binding.kind!="feature"&&binding.kind!="body")throw std::runtime_error("Unexpected roughness Family column");
                    empty.values[column]="no";
                }
                table.instances.push_back(std::move(empty));part.family_table=document::serialize_family_table(table);
            }
            const auto definition=symbols::native_definition(part);part.symbol_editor_definition=definition.serialized();part.save(file);
            auto current=nlohmann::json::parse(symbols::Definition::load(file).serialized());
            current["variants"].erase("empty");auto expected=nlohmann::json::parse(previous.serialized());expected["variants"].erase("empty");
            if(current!=expected||!definition.evaluate("empty").empty())throw std::runtime_error("Empty variant changed existing roughness geometry");
            std::vector<std::filesystem::path> titles{root/"config/formats/ZE-TITLE-BLOCK.tblz"};
            unsigned updated{};
            for(const auto& title:titles) {
                auto authored=document::PartDocument::load(title);bool changed=false;
                for(auto& sketch:authored.sketches)for(auto& symbol:sketch.symbols) {
                    auto embedded=symbols::Definition::from_serialized(symbol.definition);
                    if(embedded.id==definition.id){embedded.variants.try_emplace("empty");symbol.definition=embedded.serialized();changed=true;++updated;}
                }
                if(!changed)throw std::runtime_error("Title block has no general roughness instance: "+title.string());
                authored.save(title);
                const auto reopened=document::PartDocument::load(title);
                if(reopened.serialized()!=authored.serialized())throw std::runtime_error("Title block native round-trip changed its authored definition");
            }
            std::cout<<"General roughness Empty variant and "<<updated<<" embedded factory title-block instances saved and reopened; existing variants unchanged\n";return 0;
        }
        if(argc==3&&std::string(argv[1])=="--create-bend-note") {
            const auto path=std::filesystem::u8path(argv[2]);
            if(std::filesystem::exists(path))throw std::invalid_argument("Bend-note library already exists");
            std::filesystem::create_directories(path.parent_path());const auto definition=manual_bend_note();definition.save(path);
            if(symbols::Definition::load(path).serialized()!=definition.serialized())throw std::runtime_error("Bend-note library roundtrip differs");
            std::cout<<"Manual bend-note library created with editable text in all five languages\n";return 0;
        }
        if(argc==3&&std::string(argv[1])=="--reliefs") {
            using Profile=document::GrooveProfile;
            const auto directory=std::filesystem::u8path(argv[2])/"machine-elements";
            std::filesystem::create_directories(directory);
            for(auto type:{Profile::ReliefD,Profile::ReliefE,Profile::ReliefF,Profile::ReliefG}) {
                const auto& sizes=document::relief_sizes(type);
                const auto letter=document::relief_designation(type,sizes.front()).substr(0,1);
                symbols::Definition d;d.id="ze:relief:"+letter;d.name="ZE-RELIEF-"+letter;
                d.insertion_point={0,0};
                for(const auto& row:sizes) {
                    const auto label=document::relief_designation(type,row);
                    document::MechGrooveParameters p;p.set_relief(type,row);
                    auto s=document::relief_profile(d.id+":"+label,p);
                    s.name=label;
                    d.variants[label].sketches={s.id};d.sketches.push_back(std::move(s));
                }
                d.default_variant=document::relief_designation(type,sizes[sizes.size()/2]);
                d.validate();
                const auto file=directory/(d.name+".symz");
                if(std::filesystem::exists(file))throw std::runtime_error("Use an empty symbol staging directory");
                d.save(file);
                const auto restored=symbols::Definition::load(file);
                for(const auto& [key,v]:d.variants) {
                    const auto evaluated=restored.evaluate(key);
                    if(evaluated.size()!=1||evaluated.front().arcs.empty()||restored.serialized()!=d.serialized())
                        throw std::runtime_error("Relief symbol roundtrip failed");
                }
            }
            return 0;
        }
        if(argc==4&&std::string(argv[1])=="--thumbnail") {
            const auto font_path=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/fonts/osifont-lgpl3fe.ttf";
            QFontDatabase::addApplicationFont(QString::fromStdString(font_path.generic_string()));
            const auto definition=symbols::Definition::load(std::filesystem::u8path(argv[2]));
            sketcher::SymbolInstance value;value.id="thumbnail";value.definition=definition.serialized();value.variant=definition.default_variant;
            const auto mesh=symbols::instance_mesh(value);
            double min_x=std::numeric_limits<double>::infinity(),min_y=min_x,max_x=-min_x,max_y=-min_x;
            for(const auto& edge:mesh.edges)for(const auto& point:edge.points){min_x=std::min(min_x,point.x);min_y=std::min(min_y,point.y);max_x=std::max(max_x,point.x);max_y=std::max(max_y,point.y);}
            if(!std::isfinite(min_x))throw std::runtime_error("Cannot render an empty symbol preview");
            QImage image(640,480,QImage::Format_ARGB32_Premultiplied);image.fill(QColor("#303840"));
            QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
            const double scale=std::min(592/std::max(1e-6,max_x-min_x),432/std::max(1e-6,max_y-min_y));
            painter.translate(320,240);painter.scale(scale,-scale);painter.translate(-(min_x+max_x)/2,-(min_y+max_y)/2);
            std::map<QRgb,QPainterPath> fills;
            for(const auto& edge:mesh.edges){QPolygonF points;for(const auto& point:edge.points)points<<QPointF(point.x,point.y);const QColor color(QString::fromStdString(edge.color));painter.setPen(QPen(color,2.2/scale));if(edge.filled_text)fills[color.rgba()].addPolygon(points);else painter.drawPolyline(points);}
            for(const auto& [color,path]:fills)painter.fillPath(path,QColor::fromRgba(color));
            painter.end();if(!image.save(QString::fromUtf8(argv[3])))throw std::runtime_error("Cannot save symbol preview");return 0;
        }
        if(argc==4&&std::string(argv[1])=="--preview") {
            const auto font_path=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/fonts/osifont-lgpl3fe.ttf";
            const int font_id=QFontDatabase::addApplicationFont(QString::fromStdString(font_path.string()));
            const auto definition=symbols::Definition::load(std::filesystem::u8path(argv[2]));
            QImage image(1200,220*int((definition.variants.size()+2)/3),QImage::Format_ARGB32_Premultiplied);image.fill(QColor("#303840"));
            QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);if(font_id>=0)painter.setFont(QFont(QFontDatabase::applicationFontFamilies(font_id).front(),9));int index=0;
            for(const auto& [key,variant]:definition.variants) {
                sketcher::SymbolInstance value;value.id="preview";value.definition=definition.serialized();value.variant=key;
                if(definition.fields.contains("Specification"))value.text_values["Specification"]="Ra 12,5";
                painter.save();painter.translate(30+(index%3)*400,40+(index/3)*220);painter.setPen(Qt::white);painter.drawText(QPointF(0,0),QString::fromStdString(key));
                painter.translate(25,100);painter.scale(8,-8);
                std::map<QRgb,QPainterPath> fills;
                for(const auto& edge:symbols::instance_mesh(value).edges) {
                    QPolygonF points;for(const auto p:edge.points)points<<QPointF(p.x,p.y);
                    const QColor color(QString::fromStdString(edge.color));painter.setPen(QPen(color,.2));
                    if(edge.filled_text)fills[color.rgba()].addPolygon(points);else painter.drawPolyline(points);
                }
                for(const auto& [rgba,path]:fills)painter.fillPath(path,QColor::fromRgba(rgba));
                painter.restore();++index;
            }
            painter.end();if(!image.save(QString::fromUtf8(argv[3])))throw std::runtime_error("Cannot save symbol preview");return 0;
        }
        if(argc==3&&std::string(argv[1])=="--update-tolerance-colors") {
            const auto path=std::filesystem::u8path(argv[2]);auto part=document::PartDocument::load(path);
            auto definition=symbols::native_definition(part);
            if(!definition.id.starts_with("ze:geometric-tolerance:"))throw std::runtime_error("Expected geometric tolerance library");
            texture_colors(definition,sketcher::SketchTextColor::Green);
            for(auto& sketch:part.sketches)for(auto& value:sketch.texts)value.color=sketcher::SketchTextColor::Green;
            part.symbol_editor_definition=definition.serialized();part.save(path);
            static_cast<void>(symbols::Definition::load(path));
            std::cout<<"Updated tolerance pens, retaining native document identities\n";return 0;
        }
        if(argc==3&&std::string(argv[1])=="--update-roughness-layout") {
            const auto root=std::filesystem::u8path(argv[2]);
            const auto generated=roughness();const auto layout=generated.sketches.front().texts.front();
            for(const auto* relative:{"surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz","general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz"}) {
                const auto path=root/relative;auto part=document::PartDocument::load(path);bool updated=false;
                for(auto& sketch:part.sketches)for(auto& value:sketch.texts)if(value.id=="roughness:value") {
                    value.anchor_x=layout.anchor_x;value.anchor_y=layout.anchor_y;value.vertical=layout.vertical;
                    value.drawing_keep_readable=true;sketcher::rebuild_text_contours(value,true);updated=true;
                }
                const auto& generated_points=generated.sketches.front().points;
                const auto end=std::ranges::find(generated_points,std::string("roughness:top:b"),&sketcher::SketchPoint::id);
                for(auto& sketch:part.sketches)for(auto& point:sketch.points)if(point.id=="roughness:top:b")point.x=end->x;
                if(!updated)throw std::runtime_error("Surface texture text field missing");
                part.symbol_editor_definition=symbols::native_definition(part).serialized();part.save(path);
                static_cast<void>(symbols::Definition::load(path));
            }
            std::cout<<"Updated surface texture text layout, retaining native document identities\n";return 0;
        }
        if(argc==4&&std::string(argv[1])=="--verify-replacements") {
            const auto source=std::filesystem::u8path(argv[2]),target=std::filesystem::u8path(argv[3]);int checked=0;
            const auto strokes=[](const symbols::Definition& definition,const std::string& variant) {
                sketcher::SymbolInstance instance;instance.id="comparison";instance.definition=definition.serialized();instance.variant=variant;
                std::multiset<std::string> result;
                for(const auto& edge:symbols::instance_mesh(instance).edges) {
                    nlohmann::json points=nlohmann::json::array();for(const auto& point:edge.points)points.push_back({point.x,point.y,point.z});
                    result.insert(nlohmann::json{{"points",points},{"filled",edge.filled_text},{"color",edge.color}}.dump());
                }
                return result;
            };
            for(const auto* directory:{"welding","geometric-tolerances"}) {
                const bool weld=std::string(directory)=="welding";
                const auto combined=symbols::Definition::load(target/directory/(weld?"ZE-WELDING-ISO2553.symz":"ZE-GEOMETRIC-TOLERANCES-ISO1101.symz"));
                for(const auto& entry:std::filesystem::directory_iterator(source/directory)) {
                    if(entry.path().extension()!=".symz")continue;
                    QFile file(QString::fromStdWString(entry.path().wstring()));if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot read source catalog");
                    const auto bytes=file.readAll();if(!bytes.trimmed().startsWith('{'))continue;
                    const auto original=symbols::Definition::from_serialized(bytes.toStdString());
                    const auto kind=original.id.substr(original.id.find_last_of(':')+1);
                    for(const auto& [key,field]:original.fields) {
                        if(!combined.fields.contains(key))throw std::runtime_error("Replacement lost text field: "+key);
                        const auto& replacement=combined.fields.at(key);
                        if(field.allow_custom!=replacement.allow_custom)throw std::runtime_error("Replacement changed custom text entry: "+key);
                        for(const auto& choice:field.choices)if(std::ranges::find(replacement.choices,choice)==replacement.choices.end())throw std::runtime_error("Replacement lost text choice: "+key+" / "+choice);
                    }
                    for(const auto& [variant,row]:original.variants)
                        if(strokes(original,variant)!=strokes(combined,kind+"/"+variant))throw std::runtime_error("Replacement geometry differs: "+entry.path().string()+" "+variant);
                    ++checked;std::cout<<"Verified "<<entry.path().filename().string()<<'\n';
                }
            }
            if(checked!=18)throw std::runtime_error("Expected all 18 original per-type libraries");
            std::cout<<"All 18 original libraries retain exact rendered geometry, pens, filled contours and text-entry choices in their combined variants\n";return 0;
        }
        if(argc!=3)throw std::invalid_argument("Expected library root and preview path");
        const auto root=std::filesystem::u8path(argv[1]);
        std::vector<std::pair<std::filesystem::path,symbols::Definition>> definitions{
            {root/"annotations/ZE-TEXT.symz",annotation_text()},
            {root/"surface-texture/ZE-SURFACE-TEXTURE-ISO1302-1978.symz",historical_roughness()},
            {root/"surface-texture/ZE-SURFACE-TEXTURE-ISO21920.symz",roughness()},
            {root/"general/ZE-GENERAL-SURFACE-TEXTURE-ISO21920.symz",general_roughness()},
            {root/"general/ZE-GENERAL-EDGES-ISO13715.symz",edges()}};
        std::vector<symbols::Definition> tolerances,welds;
        for(const auto* kind:{"STRAIGHTNESS","FLATNESS","CIRCULARITY","CYLINDRICITY","LINE-PROFILE","SURFACE-PROFILE","PARALLELISM","PERPENDICULARITY","ANGULARITY","POSITION","COAXIALITY","SYMMETRY","CIRCULAR-RUNOUT","TOTAL-RUNOUT"})tolerances.push_back(geometric_tolerance(kind));
        for(const auto* kind:{"FILLET","SQUARE-BUTT","V-BUTT","BEVEL-BUTT"})welds.push_back(welding(kind));
        definitions.push_back({root/"geometric-tolerances/ZE-GEOMETRIC-TOLERANCES-ISO1101.symz",combined_family(tolerances,"ze:geometric-tolerance:family","ZE-GEOMETRIC-TOLERANCES-ISO1101")});
        definitions.push_back({root/"geometric-tolerances/ZE-DATUM-FEATURE.symz",datum_feature()});
        auto family=combined_family(welds,"ze:welding:iso2553:family","ZE-WELDING-ISO2553");
        append_resistance_spot(family);
        append_resistance_seam(family);
        append_weld_profiles(family);
        definitions.push_back({root/"welding/ZE-WELDING-ISO2553.symz",std::move(family)});
        int variants=0;for(const auto& entry:definitions)variants+=int(entry.second.variants.size());
        QImage image(1400,200+variants*290,QImage::Format_ARGB32_Premultiplied);image.fill(Qt::white);QPainter painter(&image);painter.setRenderHint(QPainter::Antialiasing);
        int row=0;
        for(const auto& [path,definition]:definitions) {
            std::filesystem::create_directories(path.parent_path());definition.save(path);
            if(const auto reopened=symbols::Definition::load(path);reopened.serialized()!=definition.serialized())
                throw std::runtime_error("Catalog roundtrip differs: "+path.string()+" "+nlohmann::json::diff(nlohmann::json::parse(definition.serialized()),nlohmann::json::parse(reopened.serialized())).dump());
            for(const auto& [variant,value]:definition.variants) {
                sketcher::SymbolInstance instance;instance.id="preview";instance.definition=definition.serialized();instance.variant=variant;
                const auto mesh=symbols::instance_mesh(instance);
                if(mesh.edges.empty()&&!(definition.id=="ze:general-surface-texture:iso21920"&&variant=="empty"))throw std::runtime_error("Unexpected empty catalog variant");
                painter.save();painter.translate(100,180+row*290);painter.scale(16,-16);QPainterPath letters;
                for(const auto& edge:mesh.edges) {
                    QPolygonF points;for(const auto& p:edge.points)points<<QPointF(p.x,p.y);
                    if(edge.filled_text){QPainterPath contour;contour.addPolygon(points);letters.addPath(contour);}
                    else {painter.setPen(QPen(Qt::black,.2));painter.drawPolyline(points);}
                }
                painter.fillPath(letters,Qt::black);painter.restore();++row;
            }
        }
        painter.end();if(!image.save(QString::fromUtf8(argv[2])))throw std::runtime_error("Cannot write catalog preview");
        QImage readable(1200,600,QImage::Format_ARGB32_Premultiplied);readable.fill(Qt::white);
        QPainter sample(&readable);sample.setRenderHint(QPainter::Antialiasing);
        const auto historical=historical_roughness();int column=0;
        for(double angle:{0.,90.,135.,180.,270.}) {
            sample.setPen(Qt::black);sample.drawText(QPointF(70+column*240,30),QString::number(angle)+" deg");
            for(int row=0;row<2;++row) {
                sketcher::SymbolInstance instance;instance.id="readable-preview";instance.definition=historical.serialized();
                instance.variant=row?"material_removal":"any_process";instance.angle_degrees=angle;
                sample.save();sample.translate(120+column*240,170+row*280);sample.scale(10,-10);QPainterPath letters;
                for(const auto& edge:symbols::instance_mesh(instance,{},0).edges) {
                    QPolygonF points;for(const auto& p:edge.points)points<<QPointF(p.x,p.y);
                    if(edge.filled_text)letters.addPolygon(points);
                    else {sample.setPen(QPen(Qt::black,.2));sample.drawPolyline(points);}
                }
                sample.fillPath(letters,Qt::black);sample.restore();
            }
            ++column;
        }
        sample.end();if(!readable.save(QString::fromStdString((root.parent_path()/"historical-roughness-orientation.png").string())))throw std::runtime_error("Cannot write readability preview");
        std::cout<<"Catalog definitions, variants and embedded text validated\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
