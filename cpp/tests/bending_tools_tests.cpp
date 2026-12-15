#include <zima/document/bending_tools.hpp>
#include <zima/document/bend.hpp>
#include <zima/document/line_bend.hpp>
#include <zima/workspace/bend_operations.hpp>
#include <zima/workspace/line_bend_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/workspace/drawing_annotation_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/sheet_exchange_operations.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <QTemporaryDir>
#include <QFile>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>

namespace {
using namespace zima;
void check(bool result,const char* message){if(!result)throw std::runtime_error(message);}
void near(double a,double b,double tolerance=1e-6){if(std::abs(a-b)>tolerance)
    throw std::runtime_error("Bending tool geometry mismatch: "+std::to_string(a)+" versus "+std::to_string(b));}
template<class F> void rejects(F&& f){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}check(rejected,"Invalid bending tool was accepted");}
document::BendingToolRecord tool() {
    document::BendingToolRecord t;t.id="shop-dc01-15-v12";t.group_id="steel";t.group_name="Structural steel";
    t.name="OZU352";t.punch="P01";t.thickness_mm=1.5;t.opening_mm=12;t.inside_radius_mm=1.5;
    t.k_factor=.44;t.minimum_angle=45;t.maximum_angle=120;t.preferred=true;return t;
}
double volume(const std::vector<kernel::BodyResult>& cache) {
    check(!cache.empty()&&cache.back().calculation_errors.empty(),"Bending tool calculation failed");
    const auto shape=kernel::read_calculated_body_shape(cache.back());
    check(BRepCheck_Analyzer(shape).IsValid(),"Bending tool produced an invalid solid");
    GProp_GProps p;BRepGProp::VolumeProperties(shape,p,1e-12);return p.Mass();
}
void catalogue() {
    const auto t=tool();document::BendingCatalogue c;
    c.groups.push_back({"steel","Structural steel",{{"cs","Konstrukční ocel"}},{1,1.5,2}});c.tools={t};
    check(document::parse_bending_catalogue(document::serialize_bending_catalogue(c))==c,"Catalogue round trip changed data");
    check(document::parse_bending_tool(document::serialize_bending_tool(t))==t,"Tool snapshot changed data");
    check(document::bending_tool_matches(t,1.5,1.5,90),"Compatible tool was rejected");
    check(!document::bending_tool_matches(t,2,1.5,90),"Wrong thickness was offered");
    check(!document::bending_tool_matches(t,1.5,2,90),"Source radius mismatch was accepted");
    check(document::bending_tool_matches(t,1.5,2,90,false),"New bend cannot choose a different radius");
    check(!document::bending_tool_matches(t,1.5,1.5,130),"Unsupported bend angle was offered");
    document::validate_bending_assignment(t,1.5,1.5,.44,90);
    rejects([&]{document::validate_bending_assignment(t,1.5,1.5,.5,90);});
    for(int invalid=0;invalid<5;++invalid) {
        auto bad=c;
        if(invalid==0)bad.tools[0].k_factor=1.1;
        if(invalid==1)bad.tools[0].opening_mm=0;
        if(invalid==2)bad.tools[0].thickness_mm=3;
        if(invalid==3){auto second=t;second.id="second";bad.tools.push_back(second);}
        if(invalid==4)bad.groups.front().thicknesses.push_back(1.5);
        rejects([&]{document::validate_bending_catalogue(bad);});
    }
    auto incoming=c;incoming.groups.front().name="Changed factory label";
    incoming.groups.front().thicknesses.push_back(3);
    incoming.tools.front().k_factor=.25;
    auto extra=t;extra.id="extra";extra.name="V16";extra.opening_mm=16;incoming.tools.push_back(extra);
    incoming.tools.front().preferred=false;
    document::add_missing_bending_tools(c,incoming);
    check(c.tools.front()==t&&c.groups.front().name=="Structural steel","Preset merge overwrote authored data");
    check(c.tools.size()==2&&!c.tools.back().preferred&&c.tools.back().group_name==c.groups.front().name,
        "Preset merge replaced the preferred tool or group name");
    const auto once=c;document::add_missing_bending_tools(c,incoming);
    check(c==once,"Repeated preset import duplicated or changed tools");
}
void bend(bool line_bend) {
    auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Bending table test"));
    const auto t=tool();document::set_sheet_metal_defaults(part,{1.5,.5,t});
    kernel::OcctKernel engine;std::vector<kernel::BodyResult> initial;
    if(line_bend) {
        auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=flat.id;
        static_cast<void>(profile.add_rectangle(-15,-20,15,20));flat.flat.sketch_id=profile.id;
        flat.flat.direction=document::ExtrusionDirection::Reverse;
        part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);part.history.push_back(flat);part.sketches.push_back(profile);
        initial=workspace::calculate_part_with_resolved_references(engine,part);
    }
    workspace::Workspace live;live.add_part(part,initial);auto& session=live.open_part(part.document_id)->session;
    auto feature=document::PartDocument::create_sketch_container();auto sketch=sketcher::Sketch::create_default();
    sketch.owner_container_id=feature.id;
    if(line_bend) {
        feature.feature_kind=document::FeatureKind::LineBend;feature.line_bend.sketch_id=sketch.id;
        feature.line_bend.segment_id=sketch.add_segment(-15,0,15,0);
        auto& p=feature.line_bend;p.radius=1.5;p.angle_degrees=90;p.k_factor_override=true;p.k_factor=.44;p.tooling=t;
    } else {
        feature.feature_kind=document::FeatureKind::Bend;feature.bend.sketch_id=sketch.id;
        document::initialize_bend_start_profile(sketch,30);
        auto& p=feature.bend;p.radius=1.5;p.radius_follows_thickness=false;p.angle_degrees=90;
        p.k_factor_override=true;p.k_factor=.44;p.tooling=t;
    }
    const auto commit=[&](auto value) {return line_bend?workspace::commit_line_bend(live,engine,part.document_id,std::move(value),sketch):
        workspace::commit_bend(live,engine,part.document_id,std::move(value),sketch);};
    check(commit(feature),"Tool-backed bend did not commit");feature=*session.document().find_container(feature.id);
    const double solid_volume=volume(session.calculated_boundaries());
    if(!line_bend)near(solid_volume,30*std::numbers::pi/4*(3*3-1.5*1.5));
    const auto definition=session.document().serialized();auto count=kernel::body_calculation_count.load();
    check(!commit(feature),"Unchanged bend created a transaction");check(kernel::body_calculation_count.load()==count,"Unchanged bend recalculated");
    auto renamed=feature;
    if(line_bend)renamed.line_bend.tooling->name="Shop die 352";else renamed.bend.tooling->name="Shop die 352";
    check(commit(renamed),"Tool label edit did not commit");check(kernel::body_calculation_count.load()==count,"Tool label edit recalculated geometry");
    check(session.undo()&&session.document().serialized()==definition,"Tool label Undo failed");check(session.redo(),"Tool label Redo failed");
    auto incompatible=*session.document().find_container(feature.id);
    if(line_bend)incompatible.line_bend.radius=2;else incompatible.bend.radius=2;
    const auto before=session.document().serialized();rejects([&]{commit(incompatible);});
    check(session.document().serialized()==before,"Rejected tool mismatch changed the document");
    const auto operations=session.document().kernel_operations();
    const auto regions=kernel::sheet_material::regions_before(operations,operations.size());
    bool found=false;for(const auto& region:regions.regions)if(region.kind==kernel::SheetMaterialDefinition::Kind::Cylinder) {
        near(region.neutral_radius,1.5+.44*1.5);found=true;
    }
    check(found,"No calculated bend material region");
    count=kernel::body_calculation_count.load();
    const auto annotations=workspace::drawing_annotation_sources(&live,part.document_id,{});
    bool note=false;for(const auto& source:annotations)for(const auto& symbol:source.symbols) {
        if(symbol.symbol.id.starts_with("bend-note:")) {
            check(symbol.symbol.definition.find("Shop die 352")!=std::string::npos&&symbol.symbol.definition.find("V12")!=std::string::npos,"Drawing lost the tool label");note=true;
        }
    }
    check(note,"Drawing did not expose a bending tool note");check(kernel::body_calculation_count.load()==count,"Drawing annotation calculated geometry");
    QTemporaryDir dir;check(dir.isValid(),"Cannot create bending test directory");
    const auto file=std::filesystem::path(dir.path().toStdString())/"bending.prtz";
    auto sheet=drawing::DrawingDocument::create_default();
    auto view=drawing::DrawingDocument::create_view(part.document_id,file,
        session.calculated_boundaries().back().mesh,drawing::ViewOrientation::Front);
    drawing::refresh_model_annotations(view,annotations);
    const auto note_at=std::ranges::find_if(view.model_annotations,[](const auto& item){
        return item.model_symbol&&item.model_symbol->symbol.id.starts_with("bend-note:");});
    check(note_at!=view.model_annotations.end()&&!note_at->visible,"Tool note was not offered by Show/Erase");
    const auto reference=note_at->source;
    sheet.sheets.front().views={view};
    workspace::ShowEraseRequest show;show.view=view.id;show.kinds={drawing::ModelAnnotationKind::Symbol};show.selected={reference};
    check(workspace::show_erase_drawing_annotations(sheet,{show}),"Show/Erase did not show the tool note");
    auto& shown=sheet.sheets.front().views.front();
    auto& note_annotation=*std::ranges::find(shown.model_annotations,reference,&drawing::ModelAnnotation::source);
    check(note_annotation.visible&&!drawing::project_model_annotation(shown,note_annotation).curves.empty(),"Tool note has no rendered text contours");
    check(note_annotation.model_symbol->leader,"Generated bend note has no leader");
    const auto original_note=*note_annotation.model_symbol;
    check(!workspace::set_drawing_bend_note_presentation(sheet,view.id,reference,original_note),"Unchanged note presentation was committed");
    for(bool leader:{false,true})for(bool short_shelf:{false,true})for(auto ending:{symbols::LeaderEnding::Arrow,symbols::LeaderEnding::Triangle,symbols::LeaderEnding::Dot}) {
        auto presentation=original_note;presentation.leader=leader;presentation.short_shelf=short_shelf;
        presentation.leader_ending=ending;presentation.shelf_length=4;
        workspace::set_drawing_bend_note_presentation(sheet,view.id,reference,presentation);
        drawing::refresh_model_annotations(shown,annotations);
        const auto& persisted=workspace::drawing_annotation(sheet,view.id,reference);
        check(persisted.model_symbol->leader==leader&&persisted.model_symbol->short_shelf==short_shelf&&
            persisted.model_symbol->leader_ending==ending&&persisted.model_symbol->shelf_length==4,
            "Source refresh lost bend note leader/shelf presentation");
        check(persisted.model_symbol->frame==original_note.frame&&persisted.model_symbol->symbol.definition==original_note.symbol.definition,
            "Bend note presentation changed its source contact or text");
    }
    const auto before_invalid=shown.model_annotations;auto invalid=original_note;invalid.shelf_length=-1;
    rejects([&]{workspace::set_drawing_bend_note_presentation(sheet,view.id,reference,invalid);});
    check(shown.model_annotations==before_invalid,"Invalid note presentation changed the Drawing");
    workspace::set_drawing_bend_note_presentation(sheet,view.id,reference,original_note);
    std::ranges::find(shown.model_annotations,reference,&drawing::ModelAnnotation::source)->paper_handles["text"]={63,29};
    drawing::refresh_model_annotations(shown,annotations);
    const auto drawing_file=file.parent_path()/"bending.drwz";sheet.save(drawing_file);
    auto reopened_drawing=drawing::DrawingDocument::load(drawing_file);
    check(reopened_drawing.sheets.front().views.front().model_annotations==shown.model_annotations,"Drawing reopening changed the embedded tool note");
    show.mode=drawing::ShowEraseMode::Erase;show.selection=drawing::ShowEraseSelection::RemoveSelected;
    check(workspace::show_erase_drawing_annotations(reopened_drawing,{show}),"Show/Erase did not erase the tool note");
    check(kernel::body_calculation_count.load()==count,"Drawing tool note persistence recalculated a solid");
    session.document().save(file,session.calculated_boundaries());std::vector<kernel::BodyResult> cache;
    auto reopened=document::PartDocument::load(file,&cache);
    check(reopened.bending_tool_default==t,"Part default tool was not embedded");
    check(*reopened.find_container(feature.id)==*session.document().find_container(feature.id),"Native reopening lost the assigned tool");
    near(volume(cache),solid_volume);kernel::OcctKernel cold;
    cache=workspace::calculate_part_with_resolved_references(cold,reopened);near(volume(cache),solid_volume);
    for(const auto kind:{document::FeatureKind::Unbend,document::FeatureKind::BendBack}) {
        auto state=document::PartDocument::create_sketch_container();state.feature_kind=kind;state.sheet_state.all=true;
        reopened.insert_history_entry(document::PartHistoryKind::Feature,state.id);reopened.history.push_back(state);
        cache=workspace::calculate_part_with_resolved_references(cold,reopened,&cache);check(!cache.back().calculation_errors.size(),"Tool-backed Unbend/Bend Back failed");
        if(kind==document::FeatureKind::Unbend&&!line_bend)near(volume(cache),30*1.5*(1.5+.44*1.5)*std::numbers::pi/2);
        workspace::Workspace shown_state;shown_state.add_part(reopened,cache);
        const auto state_notes=workspace::drawing_annotation_sources(&shown_state,part.document_id,{});
        bool retained_note=false;
        for(const auto& source:state_notes)for(const auto& symbol:source.symbols)
            if(symbol.symbol.id.starts_with("bend-note:")) {
                check(symbol.symbol.definition.find("90°")!=std::string::npos&&
                    symbol.symbol.definition.find("Shop die 352")!=std::string::npos,
                    "Sheet state lost the manufacturing angle or tool note");
                retained_note=true;
            }
        check(retained_note,"Unbend/Bend Back lost the drawing tool note");
    }
    auto manual=*session.document().find_container(feature.id);
    if(line_bend)manual.line_bend.tooling.reset();else manual.bend.tooling.reset();
    count=kernel::body_calculation_count.load();check(commit(manual),"Manual mode did not commit");
    check(kernel::body_calculation_count.load()==count,"Removing tool metadata recalculated unchanged geometry");near(volume(session.calculated_boundaries()),solid_volume);
    std::cout<<(line_bend?"Line Bend":"Bend")<<" tool assignment, native persistence, drawing, states and transactions passed\n";
}
void source_body() {
    for(bool direct:{false,true})
    for(bool compatible:{false,true}) {
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Source sheet"));
        auto t=tool();if(!compatible)t.inside_radius_mm=2;
        if(direct) {t.allowance_method=document::BendAllowanceMethod::Deduction90;
            t.minimum_angle=t.maximum_angle=90;t.deduction90_mm=2.6;}
        document::set_sheet_metal_defaults(part,{1.5,.5,t});
        auto profile=sketcher::Sketch::create_default();
        static_cast<void>(profile.add_segment(0,0,20,0));
        static_cast<void>(profile.add_arc(20,3,20,0,23,3));
        static_cast<void>(profile.add_segment(23,3,23,20));
        static_cast<void>(profile.add_segment(23,20,21.5,20));
        static_cast<void>(profile.add_segment(21.5,20,21.5,3));
        static_cast<void>(profile.add_arc(20,3,21.5,3,20,1.5,false,1e-6,true));
        static_cast<void>(profile.add_segment(20,1.5,0,1.5));
        static_cast<void>(profile.add_segment(0,1.5,0,0));
        auto solid=document::PartDocument::create_feature_container(profile.id);profile.owner_container_id=solid.id;
        solid.feature.sides[0].length=30;part.insert_history_entry(document::PartHistoryKind::Feature,solid.id);
        part.history.push_back(solid);part.sketches.push_back(profile);
        kernel::OcctKernel engine;auto input=workspace::calculate_part_with_resolved_references(engine,part);
        const auto& faces=input.back().mesh.original_references.triangle_references;
        const auto seed=std::ranges::find_if(faces,[](const auto& f){return f.surface&&f.surface->kind==kernel::SurfaceGeometry::Kind::Plane&&
            std::abs(f.surface->origin.y)<1e-7&&std::abs(f.surface->axis.y)>.99;});
        check(seed!=faces.end(),"Source sheet face is missing");
        auto converted=workspace::prepare_sheet_from_body(part,input,*seed,1.5,engine);
        const auto bend=std::ranges::find(converted.document.history,document::FeatureKind::Bend,&document::HistoryContainer::feature_kind);
        check(bend!=converted.document.history.end(),"Sheet from Body did not create a bend");
        near(bend->bend.radius,1.5);check(bend->bend.tooling.has_value()==(compatible||direct),"Sheet from Body assigned an incompatible tool");
        if(!compatible&&!direct)continue;
        near(bend->bend.k_factor,.44);check(bend->bend.k_factor_override,"Converted bend did not adopt tool K");
        const auto bend_id=bend->id;workspace::Workspace live;live.add_part(converted.document,converted.calculated);
        auto& session=live.open_part(part.document_id)->session;
        auto edited=*session.document().find_container(bend_id);edited.bend.tooling->name="Per-bend die";
        edited.bend.tooling->k_factor=.42;edited.bend.k_factor=.42;
        const auto sketch=*std::ranges::find(session.document().sketches,edited.bend.sketch_id,&sketcher::Sketch::id);
        check(workspace::commit_bend(live,engine,part.document_id,edited,sketch),"Bound bend tool override did not commit");
        check(session.undo()&&session.redo(),"Bound bend tooling Undo/Redo failed");
        auto reopened=document::PartDocument::from_serialized(session.document().serialized());
        reopened.find_container(solid.id)->feature.sides[0].length=35;
        kernel::OcctKernel cold;const auto cache=workspace::calculate_part_with_resolved_references(cold,reopened);
        check(cache.back().calculation_errors.empty(),"Source edit failed with a bound tool override");
        const auto* retained=reopened.find_container(bend_id);
        check(retained&&retained->bend.tooling&&retained->bend.tooling->name=="Per-bend die","Source regeneration lost per-bend tooling");
        near(retained->bend.radius,1.5);near(retained->bend.k_factor,.42);
        if(direct) {
            const auto operations=reopened.kernel_operations();
            const auto regions=kernel::sheet_material::regions_before(operations,operations.size());
            const auto region=std::ranges::find_if(regions.regions,[&](const auto& region){return region.owner_id==bend_id;});
            check(region!=regions.regions.end(),"Converted deduction region missing");
            near(region->angle*region->neutral_radius,2*(1.5+1.5)-2.6);
        }
    }
    std::cout<<"Sheet from Body radius compatibility, per-bend override and source regeneration passed\n";
}
void workshop_data() {
    const auto read=[](const char* name){
        QFile file(QString("config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/")+name);
        check(file.open(QIODevice::ReadOnly),"Workshop data missing");return file.readAll().toStdString();
    };
    const auto source=nlohmann::json::parse(read("workshop-source-20261201.json"));
    const auto catalogue=document::parse_bending_catalogue(read("workshop-presets.json"));
    check(source["rows"].size()==33&&source["rows"][9]["shortening_mm"].is_null(),"Uncertain source row was lost or guessed");
    check(catalogue.tools.size()==32&&catalogue.groups.size()==3,"Wrong workshop catalogue size");
    check(document::parse_bending_catalogue(document::serialize_bending_catalogue(catalogue))==catalogue,"Workshop catalogue did not round trip");
    QTemporaryDir directory;check(directory.isValid(),"Cannot create workshop verification directory");
    for(const auto& t:catalogue.tools) {
        const auto row=std::stoul(t.id.substr(t.id.rfind('-')+1));
        check(row!=10&&row>=1&&row<=33,"Uncertain row entered the usable catalogue");
        const auto& original=source["rows"][row-1];const double shortening=original["shortening_mm"];
        near(t.thickness_mm,original["thickness_mm"]);near(t.inside_radius_mm,t.thickness_mm);
        check(t.allowance_method==document::BendAllowanceMethod::Deduction90,"Workshop row does not use direct deduction");
        near(t.deduction90_mm,-shortening);
        check(t.minimum_angle==90&&t.maximum_angle==90&&!t.preferred&&t.punch=="R1","Workshop tooling convention changed");
        check(!document::bending_tool_matches(t,t.thickness_mm,t.inside_radius_mm,89),"Workshop data leaked to another angle");
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Workshop verification"));
        document::set_sheet_metal_defaults(part,{t.thickness_mm,t.k_factor,t});
        auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::Bend;
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
        document::initialize_bend_start_profile(sketch,30);
        auto& p=feature.bend;p.sketch_id=sketch.id;p.radius=t.inside_radius_mm;p.radius_follows_thickness=false;
        p.angle_degrees=90;p.k_factor_override=true;p.k_factor=t.k_factor;p.tooling=t;
        workspace::Workspace live;live.add_part(part);kernel::OcctKernel engine;
        check(workspace::commit_bend(live,engine,part.document_id,feature,sketch),"Workshop Bend did not commit");
        auto& session=live.open_part(part.document_id)->session;
        check(session.undo()&&session.redo(),"Workshop Bend Undo/Redo failed");
        for(double radius:{t.thickness_mm,2*t.thickness_mm,4*t.thickness_mm}) {
        auto edited=*session.document().find_container(feature.id);edited.bend.radius=radius;
        if(radius!=t.thickness_mm) {
            const auto before=session.document().serialized();
            check(workspace::commit_bend(live,engine,part.document_id,edited,sketch),"Deduction rejected a changed modeled radius");
            const auto after=session.document().serialized();
            check(session.undo()&&session.document().serialized()==before&&session.redo()&&session.document().serialized()==after,
                "Deduction radius edit Undo/Redo failed");
        }
        const auto path=std::filesystem::path(directory.path().toStdString())/"workshop.prtz";
        session.document().save(path,session.calculated_boundaries());
        auto reopened=document::PartDocument::load(path);
        check(reopened.find_container(feature.id)->bend.tooling==t,"Workshop native snapshot changed");
        auto state=document::PartDocument::create_sketch_container();state.feature_kind=document::FeatureKind::Unbend;state.sheet_state.all=true;
        reopened.insert_history_entry(document::PartHistoryKind::Feature,state.id);reopened.history.push_back(state);
        kernel::OcctKernel cold;const auto cache=workspace::calculate_part_with_resolved_references(cold,reopened);
        // A 30 mm wide developed cylindrical strip has V = width * t * BA.
        // Recover the length from the independently integrated native BRep.
        const double allowance=volume(cache)/(30*t.thickness_mm);
        near(allowance-2*(radius+t.thickness_mm),shortening);
        }
    }
    std::cout<<"32 workshop records at Ri/t = 1, 2 and 4: actual Bend/Unbend lengths, native reopen, cold regeneration and Undo/Redo passed\n";
}
}
void direct_line_bend() {
    using namespace zima;
    double maximum_length_error{};
    for(int fixed_side:{-1,1}) {
        auto part=document::PartDocument::create_default();static_cast<void>(part.body_history.create_body("Direct deduction"));
        auto t=tool();t.thickness_mm=t.inside_radius_mm=2;t.minimum_angle=t.maximum_angle=90;
        t.allowance_method=document::BendAllowanceMethod::Deduction90;t.deduction90_mm=3.6;
        document::set_sheet_metal_defaults(part,{2,.5,t});
        auto flat=document::PartDocument::create_sketch_container();flat.feature_kind=document::FeatureKind::Flat;
        auto profile=sketcher::Sketch::create_default();profile.owner_container_id=flat.id;
        static_cast<void>(profile.add_rectangle(-15,-40,15,40));flat.flat.sketch_id=profile.id;
        flat.flat.direction=document::ExtrusionDirection::Reverse;
        part.insert_history_entry(document::PartHistoryKind::Feature,flat.id);part.history.push_back(flat);part.sketches.push_back(profile);
        kernel::OcctKernel engine;const auto initial=workspace::calculate_part_with_resolved_references(engine,part);
        workspace::Workspace live;live.add_part(part,initial);auto& session=live.open_part(part.document_id)->session;
        auto feature=document::PartDocument::create_sketch_container();feature.feature_kind=document::FeatureKind::LineBend;
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id=feature.id;
        auto& p=feature.line_bend;p.sketch_id=sketch.id;p.segment_id=sketch.add_segment(-15,0,15,0);
        p.fixed_side=fixed_side;p.tooling=t;p.k_factor_override=true;p.k_factor=t.k_factor;
        QTemporaryDir directory;const auto path=std::filesystem::path(directory.path().toStdString())/"direct-line.prtz";
        for(double radius:{2.,4.,8.,2.}) {
            feature.line_bend.radius=radius;
            auto before=session.document();
            check(workspace::commit_line_bend(live,engine,part.document_id,feature,sketch),"Direct Line Bend radius edit failed");
            feature=*session.document().find_container(feature.id);
            const auto after=session.document().serialized();
            // Session Undo deliberately retains allocated dimension identities,
            // including the six placement dimensions of a newly created Bend.
            before.dimension_identifiers.retain(session.document().dimension_identifiers);
            check(session.undo(),"Direct Line Bend Undo unavailable");
            check(session.document().serialized()==before.serialized(),"Direct Line Bend Undo definition changed");
            check(session.redo(),"Direct Line Bend Redo unavailable");
            check(session.document().serialized()==after,"Direct Line Bend Redo definition changed");
            check(volume(session.calculated_boundaries())>0,"Direct Line Bend has no material");
            const auto request=document::line_bend_request(feature,sketch,document::sheet_metal_defaults(session.document()));
            near(request.angle*request.neutral_radius-2*(radius+2),-3.6);
            session.document().save(path,session.calculated_boundaries());
            auto reopened=document::PartDocument::load(path);
            auto state=document::PartDocument::create_sketch_container();state.feature_kind=document::FeatureKind::Unbend;
            state.sheet_state.all=true;
            reopened.insert_history_entry(document::PartHistoryKind::Feature,state.id);reopened.history.push_back(state);
            kernel::OcctKernel cold;auto cache=workspace::calculate_part_with_resolved_references(cold,reopened);
            // Independent recovered length, with a 0.001 mm acceptance budget
            // stricter than the unchanged 0.05 mm sheet deformation setting.
            const double recovered_length=volume(cache)/(30*2);
            maximum_length_error=std::max(maximum_length_error,std::abs(recovered_length-80));
            near(recovered_length,80,.001);
        }
        const auto old_volume=volume(session.calculated_boundaries());
        feature.line_bend.tooling->deduction90_mm=3.4;
        check(workspace::commit_line_bend(live,engine,part.document_id,feature,sketch),"Deduction value edit failed");
        check(std::abs(volume(session.calculated_boundaries())-old_volume)>1e-4,"Deduction edit reused stale folded material");
        auto invalid=*session.document().find_container(feature.id);invalid.line_bend.angle_degrees=89;
        const auto before=session.document().serialized();
        rejects([&]{workspace::commit_line_bend(live,engine,part.document_id,invalid,sketch);});
        check(session.document().serialized()==before,"Uncalibrated angle changed the document");
        invalid.line_bend.angle_degrees=90;invalid.line_bend.radius=0.1;invalid.line_bend.tooling->deduction90_mm=10;
        rejects([&]{workspace::commit_line_bend(live,engine,part.document_id,invalid,sketch);});
        check(session.document().serialized()==before,"Impossible deduction changed the document");
    }
    std::cout<<"Direct Line Bend: both fixed sides, repeated radius edits, deduction invalidation, native reopening, Unbend and rejected inputs passed; maximum length error="<<maximum_length_error<<" mm\n";
}
int main(){try{catalogue();bend(false);bend(true);source_body();workshop_data();direct_line_bend();return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
