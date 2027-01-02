#include "profile_command_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/metadata_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/profile_operations.hpp>
#include <zima/workspace/operation_input.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/document/flat.hpp>
#include <zima/document/print_storage.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/pattern_dimensions.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <numbers>
#include <cmath>
#include <iostream>
#include <fstream>
#include <future>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BOPAlgo_BOP.hxx>
#include <BOPAlgo_CellsBuilder.hxx>
#include <BOPAlgo_Operation.hxx>
#include <BOPAlgo_PaveFiller.hxx>
#include <GProp_GProps.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <NCollection_List.hxx>
#include <TopoDS_Shape.hxx>
#include <QCryptographicHash>
#include <chrono>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/document/native_read_capture.hpp>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
void verify_parameter_inspection(const fs::path& directory) {
    {
        const auto path=directory/"single-write.prtz";
        auto model=document::PartDocument::create_default();
        document::NativeReadCapture reads;
        {document::NativeReadCapture::Scope scope(reads);model.save(path);}
        require(reads.unchanged(),"Native save reopened its temporary output");
        const auto original=document::PartDocument::load(path).serialized();
        const auto temporary=fs::path(path.string()+".tmp");fs::create_directory(temporary);
        {std::ofstream sentinel(temporary/"sentinel");sentinel<<"retain";}
        model.name="failed-write";bool rejected=false;
        try {model.save(path);}catch(const std::exception&){rejected=true;}
        require(rejected&&document::PartDocument::load(path).serialized()==original&&fs::exists(temporary/"sentinel"),
            "Failed single write replaced its original or removed an unrelated output path");
        fs::remove(temporary/"sentinel");fs::remove(temporary);
    }
    const auto compare=[&](const auto& full,const fs::path& path){
        const document::UserParameterData expected{full.user_parameters,full.user_parameter_order,full.user_parameter_labels,full.user_parameter_values};
        require(document::read_native_user_parameters(path)==expected,"Parameter inspection differs from full native loading");
    };
    const auto compare_path=[&](const fs::path& path) {
        try {
            if(path.extension()==".asmz")compare(assembly::AssemblyDocument::load(path,{},false),path);
            else compare(document::PartDocument::load(path),path);
        } catch(const std::exception& error) {
            throw std::runtime_error("Parameter inspection failed for "+path.generic_string()+": "+error.what());
        }
    };
    for(const auto& entry:fs::directory_iterator(directory)){
        const auto extension=entry.path().extension();
        if(extension==".prtz"||extension==".asmz")compare_path(entry.path());
    }
    for(const auto* relative:{"config/templates/START_PART_mm.prtz","config/templates/START_ASSEMBLY_mm.asmz","config/formats/ZE-TITLE-BLOCK.tblz","config/formats/ZE-DRAWING-FRAME.frmz","config/symbols/annotations/ZE-TEXT.symz"}){
        const fs::path path(relative);
        compare_path(path);
    }
    for(const auto* name:{"START_PART_mm.prtz","HHB-ISO4014-M12x060.prtz"})
        compare_path(fs::path("cpp/tests/fixtures/native-v9")/name);
    {
        const auto header_path=directory/"metadata-header.prtz";
        for(const auto& [type,version,accepted]:std::vector<std::tuple<std::string,std::string,bool>>{
                {"part","57",true},{"part","59",true},{"part","60",true},
                {"part","61",true},{"part","62",true},
                {"assembly","39",true},{"assembly","42",true},{"assembly","43",true},
                {"assembly","44",true},{"assembly","45",true},{"assembly","46",true},
                {"assembly","47",true},{"assembly","48",true},{"assembly","49",true},{"assembly","50",true},
                {"part","63",true},{"part","64",true},{"assembly","51",true},{"assembly","52",true},
                {"assembly","53",true},{"assembly","54",true},{"assembly","55",true},
                {"part","65",true},{"assembly","56",true},{"part","66",true},{"assembly","57",true},
                {"part","67",true},{"assembly","58",true},
                {"part","68",true},{"assembly","59",true},
                {"part","69",true},{"assembly","60",true},
                {"part","70",true},{"part","71",true},{"part","72",true},{"part","73",true},{"part","74",true},{"part","75",true},{"part","76",true},{"part","77",true},
                {"part","78",true},{"part","79",true},{"part","80",true},{"part","81",true},{"part","82",false},
                {"assembly","61",true},{"assembly","62",true},{"assembly","63",true},{"assembly","64",true},{"assembly","65",true},{"assembly","66",true},{"assembly","67",true},
                {"assembly","68",true},{"assembly","69",true},{"assembly","70",true},{"assembly","71",true},{"assembly","72",true},{"assembly","73",true},{"assembly","74",true},{"assembly","75",false},{"drawing","60",false},
                {"part","garbage",false},{"part","",false},{"","60",false}}) {
            std::ofstream output(header_path,std::ios::binary);
            output<<"[Document]\nformat_version="<<version<<"\ntype="<<type
                <<"\n[UserParameters]\nOrder=NAME\n[UserParameterValues]\nData="
                <<Json({{"NAME",{{"","Verified"},{"cs","Ověřeno"}}}}).dump();output.close();
            std::ifstream before_stream(header_path,std::ios::binary);
            const std::string before((std::istreambuf_iterator<char>(before_stream)),{});before_stream.close();
            bool loaded=false;
            try {const auto values=document::read_native_user_parameters(header_path);
                require(values.flat.at("NAME")=="Verified"&&values.values.at("NAME").at("cs")=="Ověřeno",
                    "Header recognition changed native metadata");loaded=true;
            }catch(const std::runtime_error& error){
                require(std::string(error.what()).starts_with("Unsupported ZIMA-CAD"),"Unexpected metadata inspection error");
            }
            if(loaded!=accepted)throw std::runtime_error(
                "Unexpected metadata inspection result for "+type+" header "+version);
            std::ifstream after_stream(header_path,std::ios::binary);
            require(std::string((std::istreambuf_iterator<char>(after_stream)),{})==before,"Metadata inspection rewrote its source");
        }
        fs::remove(header_path);
    }
    const auto path=directory/"metadata-buffer.prtz";
    {
        std::ofstream output(path,std::ios::binary);
        output<<"[Cache]\r\ndata="<<std::string(16*1024*1024,'x')<<"\r\n[Document]\r\nformat_version=60\r\ntype=part\r\n[UserParameters]\r\nOrder=NAME,EMPTY\r\n[UserParameterLabels]\r\nNAME\\cs=Příliš žluťoučký\r\n[UserParameterValues]\r\nData=";
        output<<Json({{"NAME",{{"",std::string(65536,'x')+"=,\\ř"},{"ru","Проверка"}}},{"EMPTY",{{"",""}}}}).dump();
    }
    const auto data=document::read_native_user_parameters(path);
    require(data.order==std::vector<std::string>{"NAME","EMPTY"}&&data.flat.at("NAME")==std::string(65536,'x')+"=,\\ř"&&data.flat.at("EMPTY").empty()&&data.labels.at("NAME").at("cs")=="Příliš žluťoučký"&&data.values.at("NAME").at("ru")=="Проверка","Buffered metadata reader lost exact text, language, empty value or final line");
    fs::remove(path);
    // The full native loader uses the same INI syntax around arbitrarily
    // large cache lines. Preserve whitespace, duplicate-key, CRLF and final
    // unterminated-line behavior independently of the parameter-only reader.
    auto authored=document::PartDocument::create_default();
    authored.user_parameters["TEXT"]=std::string(131071,'x')+"=,\\ř";
    authored.user_parameter_order={"TEXT"};authored.save(path);
    const auto expected=document::PartDocument::load(path).serialized();
    std::ifstream stream(path,std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(stream)),{});stream.close();
    for(const bool crlf:{false,true}) {
        std::ofstream output(path,std::ios::binary|std::ios::trunc);
        output<<"; comment\n# comment\n";
        std::istringstream lines(bytes);std::string line;
        while(std::getline(lines,line)) {
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            output<<" \t"<<line<<" \t"<<(crlf?"\r\n":"\n");
        }
        output<<"[Document]\nname=ignored duplicate\nname="<<authored.name;output.close();
        require(document::PartDocument::load(path).serialized()==expected,"Buffered full native loader changed INI whitespace, duplicate or final-line behavior");
    }
    for(const auto* invalid:{"[]=x","[ ]","orphan=value","[Document]\ninvalid"}) {
        std::ofstream output(path,std::ios::binary|std::ios::trunc);output<<invalid;output.close();bool rejected=false;
        try{static_cast<void>(document::PartDocument::load(path));}catch(const std::exception&){rejected=true;}
        require(rejected,"Full native loader accepted malformed INI");
    }
    fs::remove(path);
}
commands::Result run(command_host::Host& host,const char* name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(std::string(name)+": "+result.code+": "+result.message);return result;
}
void verify_failed_sheet_settings(const kernel::OcctKernel& kernel,fs::path directory) {
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,directory,options);
    run(host,"new",{{"type","part"},{"name","failed-sheet-settings"}});
    const auto id=live.active_document_id();auto* state=live.open_part(id);
    const auto measured_volume=[&](const kernel::BodyResult& value) {
        auto measured=value;kernel.ensure_body_properties(measured);return measured.volume;
    };
    const auto flat=run(host,"flat.create",{{"width_mm",40},{"height_mm",30}}).data.at("container").get<std::string>();
    const auto& edges=state->session.calculated_boundaries().back().mesh.edges;
    const auto edge=std::ranges::find_if(edges,[](const auto& e){return !e.parameter_seam&&e.edge_treatment_side_references.size()==2;});
    require(edge!=edges.end(),"Failed sheet fixture has no input edge");
    static_cast<void>(host.execute({{"command","fillet.create"},{"arguments",{{"radius_mm",100},
        {"calculation_method","occt"},
        {"routes",Json::array({Json{{"edges",Json::array({Json{{"owner",edge->reference.owner_id},{"key",edge->reference.semantic_key}}})}}})}}}}));
    const auto failed=state->session.document().history.back();
    require(failed.feature_kind==document::FeatureKind::Fillet&&state->session.calculated_boundaries().back().calculation_errors.contains(failed.id),"Fixture did not retain a failed feature");
    for(double thickness:{2.,3.,4.}) {
        const auto before=workspace::file_settings(live,id);auto requested=before;requested.sheet_metal->thickness_mm=thickness;
        const auto change=workspace::set_file_settings(live,kernel,id,requested);
        require(change.changed&&change.calculated&&workspace::file_settings(live,id)==requested,"Failed feature blocked sheet thickness edit");
        require(*state->session.document().find_container(failed.id)==failed&&state->session.calculated_boundaries().back().calculation_errors.contains(failed.id),"Thickness edit lost failed feature definition or error");
        require(std::abs(measured_volume(state->session.calculated_boundaries().back())-1200.*thickness)<1e-7,"Thickness edit kept stale input geometry");
        require(document::flat_thickness(*state->session.document().find_container(flat),*requested.sheet_metal)==thickness,"Flat ignored new default thickness");
        const auto revision=state->session.revision();const auto* cache=state->session.calculated_boundaries().data();
        require(!workspace::set_file_settings(live,kernel,id,requested).changed&&state->session.revision()==revision&&state->session.calculated_boundaries().data()==cache,"Unchanged failed-sheet settings calculated or created Undo");
        run(host,"undo");require(workspace::file_settings(live,id)==before,"Failed-sheet thickness Undo lost settings");
        run(host,"redo");require(workspace::file_settings(live,id)==requested&&state->session.calculated_boundaries().back().calculation_errors.contains(failed.id),"Failed-sheet thickness Redo lost error state");
    }
    auto invalid=workspace::file_settings(live,id);invalid.sheet_metal->thickness_mm=0.;const auto revision=state->session.revision();bool rejected=false;
    try{static_cast<void>(workspace::set_file_settings(live,kernel,id,invalid));}catch(const std::invalid_argument&){rejected=true;}
    require(rejected&&state->session.revision()==revision,"Failed feature bypassed invalid thickness validation");
    run(host,"save");std::vector<kernel::BodyResult> cache;const auto reopened=document::PartDocument::load(directory/"failed-sheet-settings.prtz",&cache);
    require(document::sheet_metal_defaults(reopened).thickness_mm==4.&&*reopened.find_container(failed.id)==failed&&cache.back().calculation_errors.contains(failed.id)&&std::abs(measured_volume(cache.back())-4800.)<1e-7,"Native reopen lost changed thickness or failed feature");
}
template<class Doc> void binding_unit_matrix(Doc source) {
    using Quantity=document::DimensionQuantity;
    source.synchronize_dimension_identifiers();
    const auto identities=source.dimension_identifiers.serialized();
    const auto baseline=workspace::relation_dimensions(source);
    require(baseline.size()>40,"Binding unit fixture did not cover the feature catalog");
    const auto catalog=source.dimension_parameters();
    for(const auto length:{"mm","cm","m","in"})for(const auto angular:{"deg","rad"}) {
        auto doc=source;doc.document_units["Length"]=length;doc.document_units["Angle"]=angular;
        const auto dimensions=workspace::relation_dimensions(doc);
        require(dimensions.size()==baseline.size(),"Document units changed the relation binding catalog");
        for(const auto& [name,dimension]:dimensions) {
            const auto& binding=dimension.binding;
            const auto slot=std::ranges::find_if(catalog,[&](const auto& p){return p.owner_id==binding.owner_id&&p.semantic_key==binding.semantic_key;});
            require(slot!=catalog.end(),"Relation binding has no native quantity metadata");
            const double scale=slot->quantity==Quantity::Length?document::length_unit_mm(length):
                slot->quantity==Quantity::Angle&&std::string_view(angular)=="rad"?180./std::numbers::pi:1.;
            const std::array<int,3> powers=slot->quantity==Quantity::Length?std::array<int,3>{1,0,0}:
                slot->quantity==Quantity::Angle?std::array<int,3>{0,1,0}:std::array<int,3>{};
            const auto& before=baseline.at(name);
            const double native=std::get<double>(before.input.value.data)*before.native_scale;
            require(dimension.binding==before.binding&&dimension.input.writable==before.input.writable&&
                dimension.input.value.units==powers&&dimension.native_scale==scale&&
                std::abs(std::get<double>(dimension.input.value.data)*scale-native)<1e-9,
                "Relation catalog changed identity, quantity, access or canonical value across units");
            // Assign through the real evaluator, not directly through a field setter.
            if(dimension.input.writable) {
                auto changed=doc;const bool feature_direction=
                    binding.semantic_key=="parameter:direction";
                const double expected=feature_direction?-1.:slot->quantity==Quantity::Scalar?4.:
                    slot->quantity==Quantity::Angle?30.:2.54;
                changed.relations=name+" = "+Json(expected/scale).dump();
                workspace::apply_relation_dimensions(changed,{});
                const auto after=workspace::relation_dimensions(changed);
                require(std::abs(std::get<double>(after.at(name).input.value.data)*scale-expected)<1e-9,
                    "Relation assignment did not reach its canonical field in document units");
                for(const auto& [other,value]:after)if(other!=name) {
                    if(binding.semantic_key=="parameter:pattern:count"&&value.binding.owner_id==binding.owner_id&&
                            value.binding.semantic_key=="parameter:pattern:angle"&&!value.input.writable)
                        require(std::abs(std::get<double>(value.input.value.data)*value.native_scale-90)<1e-9,
                            "Full-circle count did not update its calculated angular spacing");
                    else if(value.binding.owner_id==binding.owner_id&&!value.input.writable&&
                        (((binding.semantic_key=="parameter:bore_diameter"||binding.semantic_key=="parameter:thread_diameter")&&value.binding.semantic_key=="parameter:thread_designation")||
                         (binding.semantic_key=="parameter:thread_pitch"&&value.binding.semantic_key=="parameter:pitch")))
                        require(std::abs(std::get<double>(value.input.value.data)*value.native_scale-expected)<1e-9,
                            "Read-only thread catalog scalar did not follow its underlying native field");
                    else if(value.input.value.data!=dimensions.at(other).input.value.data||
                        value.input.value.units!=dimensions.at(other).input.value.units)
                        throw std::runtime_error("Relation assignment changed another dimension: "+binding.owner_id+":"+binding.semantic_key+" -> "+value.binding.owner_id+":"+value.binding.semantic_key+
                            " from "+std::to_string(std::get<double>(dimensions.at(other).input.value.data))+" to "+std::to_string(std::get<double>(value.input.value.data)));
                }
                require(changed.dimension_identifiers.serialized()==identities,"Relation unit assignment changed native identifiers");
            } else {
                auto changed=doc;changed.relations=name+" = 4";bool rejected=false;
                try {workspace::apply_relation_dimensions(changed,{});}catch(const document::RelationError&){rejected=true;}
                require(rejected,"Relation accepted a locked or derived dimension");
            }
        }
    }
}
void verify_binding_units() {
    using K=document::FeatureKind;
    auto part=document::PartDocument::create_default();part.history.clear();part.sketches.clear();
    for(const auto kind:{K::Extrusion,K::Revolution,K::Fillet,K::Chamfer,K::Shell,K::Hole,K::Thread,K::ShaftThread,
            K::DrillPoint,K::Sweep2D,K::Sweep3D,K::HelicalSweep,K::Holes,K::Bend,K::Flat,K::TwistedSheet,K::SheetTransition,K::Feature}) {
        document::HistoryContainer feature;feature.id="binding-"+std::to_string(int(kind));feature.feature_kind=kind;
        feature.flat.thickness_override=true;feature.feature.result_type=document::ProfileResultType::Thin;
        feature.feature.sides[1].operation=document::FeatureSideOperation::Revolution;
        part.history.push_back(feature);
    }
    for(const bool circular:{false,true}) {
        document::HistoryContainer feature;feature.id=circular?"angular-pattern":"linear-pattern";feature.feature_kind=K::DerivedCopy;
        feature.derived_copy.pattern.emplace();auto& pattern=*feature.derived_copy.pattern;pattern.circular=circular;
        pattern.count=3;pattern.full_circle=false;pattern.angle_degrees=45;
        pattern.linear[0].local_axis=0;pattern.linear[0].count=3;pattern.linear[0].spacing=25.4;
        pattern.linear[0].distribution=kernel::PatternDistribution::Both;pattern.linear[0].reverse_count=2;
        part.history.push_back(feature);
    }
    // A locked input and a calculated full-circle angle must retain their access rules.
    part.history.front().value_locks.insert("length_forward");
    auto derived=part.history.back();derived.id="full-circle-pattern";derived.derived_copy.pattern->full_circle=true;
    part.history.push_back(derived);
    binding_unit_matrix(part);
    auto assembly=assembly::AssemblyDocument::create_default();
    // Reuse the catalog-level definitions to exercise the Assembly cut binding path.
    for(const auto& feature:part.history){assembly::AssemblyCut cut;cut.definition=feature;assembly.cuts.push_back(cut);}
    binding_unit_matrix(assembly);
}
void verify_relation_conversion(const kernel::OcctKernel& kernel,fs::path dir) {
    workspace::Workspace live;command_host::Options options;options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,dir,options);run(host,"new",{{"type","part"},{"name","unit-relations"}});
    const auto id=live.active_document_id();test::rectangular_commands([&](const char* n,Json a){return run(host,n,std::move(a));},{{"length_mm",10},{"width_mm",20},{"height_mm",30}});
    auto* part=live.open_part(id);
    for(const auto* unit:{"mm","in"}) {
        auto start=document::PartDocument::load(fs::path("config/templates")/("START_PART_"+std::string(unit)+".prtz"));
        start.physical_parameters["MATERIAL_NAME"]="08.80";
        workspace::apply_physical_relation_parameters(start,{{"model.mass",2}});
        require(start.user_parameters.at("material")=="08.80","Start Part lost exact material text");
    }
    auto material=workspace::material_data(live,id);
    material.properties["MATERIAL_NAME"]="EN AW-6082";
    material.properties["CONDITION"]="T6";
    static_cast<void>(workspace::set_model_relations(live,id,part->session.document().relations+"condition = material.condition\n"));
    require(workspace::set_material_data(live,id,material)&&
        part->session.document().user_parameters.at("material")=="EN AW-6082"&&
        part->session.document().user_parameter_values.at("condition").at("")=="T6"&&
        !workspace::set_material_data(live,id,material),"Material parameters did not follow assignment");
    run(host,"undo");require(part->session.document().user_parameters.at("material")=="S235JR","Material Undo");
    run(host,"redo");require(part->session.document().user_parameters.at("material")=="EN AW-6082","Material Redo");
    material.properties.erase("CONDITION");material.descriptions.erase("CONDITION");
    static_cast<void>(workspace::set_material_data(live,id,material));
    require(part->session.document().user_parameters.at("condition").empty(),"Stale material condition");
    static_cast<void>(workspace::set_model_relations(live,id,"mass = model.mass\n"));
    material.properties["MATERIAL_NAME"]="S235JR";
    static_cast<void>(workspace::set_material_data(live,id,material));
    require(part->session.document().user_parameters.at("material")=="EN AW-6082","Removed relation changed material text");
    auto authored=part->session.document();std::string dimension;
    for(const auto& [name,d]:workspace::relation_dimensions(authored))if(d.binding.owner_id==authored.history.back().id&&
        (d.binding.semantic_key=="parameter:side0_length"||d.binding.semantic_key=="parameter:length_forward"))dimension=name;
    require(!dimension.empty(),"Unit conversion fixture has no extrusion dimension");
    authored.relations=dimension+" = 30 * sin(asin(0.5))\nlength = "+dimension+" * 2\nstock = \"Length \" & "+dimension+"\n";
    authored.relations+="SHEETMETAL_THICKNESS = "+dimension+" / 10\n";
    part->session.commit(std::move(authored),part->session.calculated_boundaries());run(host,"regenerate");
    const auto before=part->session.document();const auto cached=part->session.calculated_boundaries().back().kernel_shape;
    const auto actual_volume=[&](const kernel::BodyResult& value) {
        auto measured=value;kernel.ensure_body_properties(measured);return measured.volume;
    };
    const double volume=actual_volume(part->session.calculated_boundaries().back());
    auto settings=workspace::file_settings(live,id);settings.units["Length"]="in";settings.units["Angle"]="rad";settings.units["Mass"]="g";
    const auto change=workspace::set_file_settings(live,kernel,id,settings);
    require(change.changed&&!change.calculated&&part->session.calculated_boundaries().back().kernel_shape==cached,"Relation unit conversion calculated geometry");
    require(std::abs(std::stod(part->session.document().user_parameters.at("length"))-30./25.4)<1e-12,"Relation output parameter was not converted");
    require(part->session.document().user_parameters.at("stock")==before.user_parameters.at("stock"),"Unit conversion rewrote authored text");
    require(document::sheet_metal_defaults(part->session.document()).thickness_mm==document::sheet_metal_defaults(before).thickness_mm,"Relation conversion changed native sheet thickness");
    const auto converted=part->session.document();
    run(host,"undo");require(part->session.document().serialized()==before.serialized(),"Unit conversion did not undo as one complete document transaction");
    run(host,"redo");require(part->session.document().serialized()==converted.serialized(),"Unit conversion Redo differs from converted document");
    run(host,"regenerate");require(std::abs(actual_volume(part->session.calculated_boundaries().back())-volume)<1e-8,"Unit conversion changed physical geometry on regeneration");
    require(part->session.document().user_parameters.at("stock")==before.user_parameters.at("stock"),"Converted relation text changed after regeneration");
    require(document::sheet_metal_defaults(part->session.document()).thickness_mm==document::sheet_metal_defaults(before).thickness_mm,"Regenerated relation changed native sheet thickness");
    const auto file=dir/"unit-relations.prtz";part->session.document().save(file,part->session.calculated_boundaries());
    auto reopened=document::PartDocument::load(file);workspace::apply_relation_dimensions(reopened,document::physical_values(reopened,part->session.calculated_boundaries()));
    auto reopened_calculated=kernel.evaluate_history(reopened.kernel_operations());
    kernel.ensure_body_properties(reopened_calculated.back());
    require(reopened.relations==converted.relations&&
        std::abs(reopened_calculated.back().volume-volume)<1e-8,
        "Converted relations lost physical meaning after save/reopen");
    auto invalid=part->session.document();invalid.relations="if false\noutput = "+dimension+" + model.mass\nendif";
    part->session.commit(std::move(invalid),part->session.calculated_boundaries());
    const auto invalid_before=part->session.document().serialized();const auto revision=part->session.revision();
    settings.units["Length"]="mm";bool rejected=false;
    try {static_cast<void>(workspace::set_file_settings(live,kernel,id,settings));}catch(const document::RelationError& e){rejected=e.line==2;}
    require(rejected&&part->session.revision()==revision&&part->session.document().serialized()==invalid_before,"Invalid inactive relation branch partly committed a unit change");
    run(host,"undo");
    run(host,"new",{{"type","assembly"},{"name","unit-relation-assembly"}});const auto assembly_id=live.active_document_id();
    static_cast<void>(live.insert_open_part(assembly_id,id,"Inch Part"));auto* assembly=live.open_assembly(assembly_id);
    auto assembly_before=assembly->session.document();assembly_before.relations="volume = model.volume\n";
    assembly_before.user_parameters["volume"]="6000";assembly_before.user_parameter_values["volume"][""]="6000";assembly_before.user_parameter_order.push_back("volume");
    assembly->session.commit(assembly_before);const auto source=assembly->session.document().components.front().calculated_source;
    auto assembly_settings=workspace::file_settings(live,assembly_id);assembly_settings.units["Length"]="in";
    const auto assembly_change=workspace::set_file_settings(live,kernel,assembly_id,assembly_settings);
    require(!assembly_change.calculated&&assembly->session.document().components.front().calculated_source.shares_with(source),"Assembly relation conversion replaced source geometry");
    require(std::abs(std::stod(assembly->session.document().user_parameters.at("volume"))-6000/std::pow(25.4,3))<1e-12,"Assembly physical relation output has incorrect units");
    run(host,"undo");require(assembly->session.document().serialized()==assembly_before.serialized(),"Assembly unit conversion Undo lost relation metadata");
}
void verify_angular_relations(const kernel::OcctKernel& kernel,fs::path dir) {
    for(const bool assembly_mode:{false,true}) {
        workspace::Workspace live;command_host::Options options;options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
        command_host::Host host(live,kernel,dir,options);
        const auto execute=[&](const char* n,Json a){return run(host,n,std::move(a));};
        run(host,"new",{{"type","part"},{"name",assembly_mode?"angle-stock":"angle-part"}});
        std::string source_id;
        if(assembly_mode) {
            source_id=live.active_document_id();test::rectangular_commands(execute,{{"length_mm",20},{"width_mm",20},{"height_mm",20}});
            run(host,"new",{{"type","part"},{"name","angle-cut-definition"}});
        }
        const auto sphere=test::spherical_commands(execute,3).data.at("container");
        if(assembly_mode) {
            // Assemblies retain existing cuts but cannot author new material
            // profiles. Seed an existing definition from a normal Part, then
            // exercise its public Properties/Relations/regeneration contract.
            const auto definition=live.open_part(live.active_document_id())->session.document();
            run(host,"new",{{"type","assembly"},{"name","angle-assembly"}});
            static_cast<void>(live.insert_open_part(live.active_document_id(),source_id,"Stock"));
            auto* assembly=live.open_assembly(live.active_document_id());
            auto seeded=assembly->session.document();
            auto cutter=definition.history.back();
            cutter.combine_mode=document::CombineMode::Subtract;
            seeded.sketches=definition.sketches;
            seeded.cuts.push_back({cutter,{seeded.components.front().occurrence_id}});
            seeded.synchronize_history();
            assembly->session.commit(std::move(seeded));
            run(host,"regenerate");
        }
        const auto id=live.active_document_id();
        auto sides=run(host,"feature.get",{{"container",sphere}}).data.at("parameters").at("sides");
        sides[0]["rotation_extent"]="angle";
        run(host,"feature.set",{{"container",sphere},{"parameters",{{"sides",sides}}}});
        run(host,"document.settings.set",{{"precision",{{"decimal_places",9}}}});
        const auto dimensions=[&](){return assembly_mode?workspace::relation_dimensions(live.open_assembly(id)->session.document()):workspace::relation_dimensions(live.open_part(id)->session.document());};
        std::string angle;
        for(const auto& [name,d]:dimensions())if(d.binding.semantic_key=="parameter:side0_angle")angle=name;
        require(!angle.empty(),"Angular relation fixture has no Revolution dimension");
        const auto serialized=[&](){return assembly_mode?live.open_assembly(id)->session.document().serialized():live.open_part(id)->session.document().serialized();};
        const auto native_angle=[&](){const auto d=dimensions().at(angle);return std::get<double>(d.input.value.data)*d.native_scale;};
        const auto volume=[&](){
            const auto settings=workspace::file_settings(live,id);const double scale=document::length_unit_mm(settings.units.at("Length"));
            std::map<std::string,double> values;
            if(assembly_mode) {
                auto measured=live.open_assembly(id)->session.document();
                for(auto& occurrence:measured.components) {
                    auto body=occurrence.calculated_source.get();
                    kernel.ensure_body_properties(body);
                    occurrence.calculated_source=std::move(body);
                }
                values=assembly::physical_values(measured);
            } else {
                const auto* state=live.open_part(id);
                auto measured=state->session.calculated_boundaries().back();
                kernel.ensure_body_properties(measured);
                values=document::physical_values(state->session.document(),{measured});
            }
            return values.at("model.volume")*std::pow(scale,3);
        };
        const auto parameters=[&](){return assembly_mode?live.open_assembly(id)->session.document().user_parameters:live.open_part(id)->session.document().user_parameters;};
        const std::string source=angle+" = asin(0.5) * 2\ngain = sin("+angle+" / 2)\ninverse = atan2(1,1)\n";
        run(host,"document.relations.set",{{"relations",source+"powered = "+angle+" ^ round((asin(0.5) + 30) / asin(0.5))\n"}});
        require(native_angle()==360,"Saving angular relations changed the dimension before Regenerate");
        const auto before=serialized();run(host,"regenerate");const auto after=serialized();
        const double expected_volume=(assembly_mode?8000.:0.)+(assembly_mode?-1.:1.)*6*std::numbers::pi;
        const auto verify_result=[&](){
            require(std::abs(native_angle()-60)<1e-10,"Angular relation used the wrong native angle");
            require(std::abs(volume()-expected_volume)<1e-7,"Angular relation changed the physical sector volume");
            require(std::abs(std::stod(parameters().at("gain"))-.5)<1e-9,"Typed sine has wrong document units");
            const double scale=workspace::file_settings(live,id).units.at("Angle")=="rad"?180./std::numbers::pi:1.;
            require(std::abs(std::stod(parameters().at("inverse"))*scale-45)<1e-7,"Inverse output parameter has wrong angular units");
        };
        verify_result();run(host,"undo");require(serialized()==before,"Angular regeneration Undo did not restore the whole document");
        run(host,"redo");require(serialized()==after,"Angular regeneration Redo differs");
        for(const auto* length:{"in","mm","cm"}) {
            const auto old=serialized();auto settings=workspace::file_settings(live,id);settings.units["Length"]=length;settings.units["Angle"]=std::string(length)=="mm"?"deg":"rad";
            const auto changed=workspace::set_file_settings(live,kernel,id,settings);
            require(changed.changed&&!changed.calculated,"Angular unit conversion unexpectedly calculated geometry");
            const auto converted=serialized();verify_result();
            run(host,"undo");require(serialized()==old,"Angular unit conversion Undo lost document data");
            run(host,"redo");require(serialized()==converted,"Angular unit conversion Redo lost document data");
            run(host,"regenerate");verify_result();
            const double angular_scale=settings.units.at("Angle")=="rad"?180./std::numbers::pi:1.;
            require(std::abs(std::stod(parameters().at("powered"))*angular_scale*angular_scale-3600)<1e-5,"Converted angle-derived exponent changed quantity or value");
        }
        // Fresh formulas in radians, not only converted degree-authored source.
        run(host,"document.relations.set",{{"relations",source}});run(host,"regenerate");verify_result();
        if(assembly_mode) {
            const auto& doc=live.open_assembly(id)->session.document();const auto file=dir/"angular-relations.asmz";doc.save(file);
            auto reopened=assembly::AssemblyDocument::load(file);workspace::apply_relation_dimensions(reopened,assembly::physical_values(reopened));
            workspace::apply_relation_parameters(reopened,assembly::physical_values(reopened));
            require(reopened.relations==source&&reopened.user_parameters==doc.user_parameters&&std::abs(reopened.cuts.back().definition.feature.sides[0].angle_degrees-60)<1e-10,"Assembly angular relations changed after native reopen");
        } else {
            const auto* state=live.open_part(id);const auto file=dir/"angular-relations.prtz";state->session.document().save(file,state->session.calculated_boundaries());
            auto reopened=document::PartDocument::load(file);workspace::apply_relation_dimensions(reopened,document::physical_values(reopened,state->session.calculated_boundaries()));
            auto calculated=kernel.evaluate_history(reopened.kernel_operations());
            kernel.ensure_body_properties(calculated.back());
            workspace::apply_relation_parameters(reopened,document::physical_values(reopened,calculated));
            require(reopened.relations==source&&reopened.user_parameters==state->session.document().user_parameters&&std::abs(calculated.back().volume-expected_volume)<1e-7,"Part angular relations changed after native reopen and calculation");
        }
    }
}
void verify_section_sketch_names(const kernel::OcctKernel& kernel,fs::path dir) {
    for(bool assembly:{false,true}) {
        workspace::Workspace live;
        command_host::Options options;
        options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
        command_host::Host host(live,kernel,dir,options);
        run(host,"new",{{"type",assembly?"assembly":"part"},{"name",assembly?"section-name-assembly":"section-name-part"}});
        run(host,"section.create",{{"path_mm",Json::array({Json::array({-20,0}),Json::array({20,0})})}});
        const auto id=live.active_document_id();
        const auto section=[&] {return assembly?live.open_assembly(id)->session.document().sections.front():live.open_part(id)->session.document().sections.front();};
        const auto initial=section();const auto kind=assembly?"assembly-sketch":"part-sketch";
        const auto rename=Json{{"kind",kind},{"object",initial.sketch.id},{"name","Section Sketch"}};
        require(run(host,"tree.rename",rename).data.at("changed"),"Section Sketch name was not editable");
        auto expected=initial;expected.sketch.name="Section Sketch";
        require(document::serialize_sections({section()})==document::serialize_sections({expected}),"Section rename changed geometry or identity");
        require(!run(host,"tree.rename",rename).data.at("changed").get<bool>(),"Unchanged Section Sketch name created history");
        run(host,"undo");require(document::serialize_sections({section()})==document::serialize_sections({initial}),"Section name Undo changed geometry");
        run(host,"redo");run(host,"save");
        const auto saved=assembly?assembly::AssemblyDocument::load(dir/"section-name-assembly.asmz").sections:
            document::PartDocument::load(dir/"section-name-part.prtz").sections;
        require(document::serialize_sections(saved)==document::serialize_sections({expected}),"Section Sketch name did not persist");
    }
}
void verify(const kernel::OcctKernel& kernel,fs::path dir) {
    workspace::Workspace live;command_host::Options options;options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,dir,options);run(host,"new",{{"type","part"},{"name","metadata-part"}});
    // This fixture owns exactly two authored table rows. Save-time physical
    // Relations have their own contract tests; do not inherit the template's
    // derived mass row into the table-order and Undo assertions below.
    run(host,"document.relations.set",{{"relations",""}});
    const auto id=live.active_document_id();zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","20"},{"height_mm","30"}});
    auto* part=live.open_part(id);const auto original=workspace::user_parameters(live,id);const auto cached=part->session.calculated_boundaries().back().kernel_shape;
    const auto measured_native_volume=[&]() {
        auto measured=part->session.calculated_boundaries().back();
        kernel.ensure_body_properties(measured);
        return measured.volume;
    };
    const auto measured_physical_values=[&]() {
        auto measured=part->session.calculated_boundaries().back();
        kernel.ensure_body_properties(measured);
        return document::physical_values(part->session.document(),{measured});
    };
    const auto feature=part->session.document().history.back().id;
    const auto feature_name=part->session.document().history.back().name;
    require(run(host,"tree.rename",{{"kind","part-container"},{"object",feature},{"name","Renamed feature"}}).data.at("changed"),"Feature rename did not commit");
    require(part->session.calculated_boundaries().back().kernel_shape==cached,"Renaming a feature recalculated its geometry");
    require(!run(host,"tree.rename",{{"kind","part-container"},{"object",feature},{"name","Renamed feature"}}).data.at("changed").get<bool>(),"Unchanged name created an Undo entry");
    run(host,"undo");require(workspace::tree_object_name(live,id,"part-container",feature)==feature_name,"Rename Undo failed");
    run(host,"redo");require(workspace::tree_object_name(live,id,"part-container",feature)=="Renamed feature","Rename Redo failed");
    require(!workspace::tree_object_name(live,id,"part-opening-component",feature),"Derived component exposes its owner's name");
    try {static_cast<void>(workspace::rename_tree_object(live,id,"part-container",feature," \t "));require(false,"Blank rename accepted");}
    catch(const std::invalid_argument&){}
    part->session.document().save(dir/"renamed-feature.prtz",part->session.calculated_boundaries());
    require(document::PartDocument::load(dir/"renamed-feature.prtz").find_container(feature)->name=="Renamed feature","Feature name did not persist");
    run(host,"undo");
    const auto body_id=part->session.document().body_history.active_body_id();
    if(!body_id.empty()) {
        const auto body_name=workspace::tree_object_name(live,id,"part-body",body_id);
        require(workspace::rename_tree_object(live,id,"part-body",body_id,"Renamed Body"),"Body rename failed");
        require(part->session.calculated_boundaries().back().kernel_shape==cached,"Body rename rebuilt geometry");
        run(host,"undo");require(workspace::tree_object_name(live,id,"part-body",body_id)==body_name,"Body rename Undo failed");
    }
    const auto revision=part->session.revision(),generation=part->session.data_generation();
    const auto initial=run(host,"document.parameters.get").data.at("parameters");run(host,"document.settings.get");
    require(part->session.revision()==revision && part->session.data_generation()==generation,"Metadata queries changed the document");
    require(!run(host,"document.parameters.set",{{"parameters",initial}}).data.at("changed").get<bool>(),"Unchanged parameter table created an Undo entry");
    Json entries=Json::array({{{"key","NUMBER"},{"values",{{"","ZE-100"}}},{"labels",{{"cs","Číslo"},{"en","Number"}}}},
        {{"key","NAME"},{"values",{{"cs","Držák"},{"en","Bracket"}}},{"labels",{{"cs","Název"}}}}});
    run(host,"document.parameters.set",{{"parameters",entries}});
    require(part->session.document().user_parameters.at("NUMBER")=="ZE-100" && !part->session.document().user_parameters.contains("NAME") &&
        part->session.document().user_parameter_order==std::vector<std::string>({"NUMBER","NAME"}),"Shared/localized parameter storage or order changed");
    require(!run(host,"document.parameters.set",{{"parameters",entries}}).data.at("changed").get<bool>(),"Derived parameter normalization created a spurious Undo entry");
    const auto edited=workspace::user_parameters(live,id);run(host,"undo");require(workspace::user_parameters(live,id)==original,"Parameter Undo did not restore data");run(host,"redo");require(workspace::user_parameters(live,id)==edited,"Parameter Redo lost localized values");
    auto reordered=edited;std::swap(reordered.order[0],reordered.order[1]);
    require(workspace::set_user_parameters(live,id,reordered),"Parameter reorder did not create a transaction");
    require(part->session.calculated_boundaries().back().kernel_shape==cached,"Parameter reorder recalculated geometry");
    run(host,"save");
    const auto reordered_part=document::PartDocument::load(dir/"metadata-part.prtz");
    require(reordered_part.user_parameter_order==reordered.order&&reordered_part.user_parameter_values==reordered.values&&
        reordered_part.user_parameter_labels==reordered.labels,"Reordered parameters lost order or localized data on reopen");
    run(host,"undo");require(workspace::user_parameters(live,id)==edited,"Parameter reorder Undo failed");
    run(host,"redo");require(workspace::user_parameters(live,id)==reordered,"Parameter reorder Redo failed");
    run(host,"undo");
    const auto reject=[&](const char* name,Json args) {
        const auto revision=part->session.revision(),generation=part->session.data_generation();const auto values=workspace::user_parameters(live,id);const auto settings=workspace::file_settings(live,id);
        require(!host.execute({{"command",name},{"arguments",std::move(args)}}).ok,"Invalid metadata accepted");
        require(part->session.revision()==revision && part->session.data_generation()==generation && workspace::user_parameters(live,id)==values && workspace::file_settings(live,id)==settings,"Failed metadata edit changed state");
    };
    auto duplicated=entries;duplicated.push_back(entries[0]);reject("document.parameters.set",{{"parameters",duplicated}});
    auto unsupported=entries;unsupported[0]["valeu"]="mistyped";reject("document.parameters.set",{{"parameters",unsupported}});
    auto wrongtype=entries;wrongtype[0]["values"][""]=42;reject("document.parameters.set",{{"parameters",wrongtype}});
    for(const auto* key:{"name,other","name=other","name\\cs","[section]","#comment",";comment"}) {
        auto invalid=entries;invalid[0]["key"]=key;reject("document.parameters.set",{{"parameters",invalid}});
    }
    for(const auto* value:{"line1\nline2","leading "," trailing","line1\rline2"}) {
        auto text_entries=entries;text_entries[0]["values"][""]=value;
        run(host,"document.parameters.set",{{"parameters",text_entries}});
        require(workspace::user_parameters(live,id).flat.at("NUMBER")==value,"Parameter whitespace was changed");
        run(host,"save");
        require(document::PartDocument::load(dir/"metadata-part.prtz").user_parameters.at("NUMBER")==value,"Native parameter whitespace did not round-trip");
        run(host,"undo");
        auto invalid=entries;invalid[0]["labels"]["cs"]=value;reject("document.parameters.set",{{"parameters",invalid}});
    }
    reject("document.settings.set",{{"units",{{"Length","yard"}}}});reject("document.settings.set",{{"units",{{"Lenght","cm"}}}});
    reject("document.settings.set",{{"precision",{{"mesh_deflection",0}}}});reject("document.settings.set",{{"precision",{{"decimal_places",2.5}}}});
    reject("document.settings.set",{{"precision",{{"linear_tolerance",-1}}}});reject("document.settings.set",{{"precision",{{"decimal_places",13}}}});
    for(const double tolerance:{0.,-1.,1.e-7,1.01})reject("document.settings.set",{{"precision",{{"sheet_cut_tolerance",tolerance}}}});
    const auto cut_precision=run(host,"document.settings.set",{{"precision",{{"sheet_cut_tolerance",.02}}}}).data;
    require(cut_precision.at("precision").at("sheet_cut_tolerance")==.02&&!cut_precision.at("calculated").get<bool>()&&
        part->session.calculated_boundaries().back().kernel_shape==cached,"Sheet Cut tolerance recalculated unrelated Box geometry");
    const auto settings=workspace::file_settings(live,id);run(host,"document.settings.set",{{"units",{{"Length","cm"}}},{"precision",{{"decimal_places",6}}}});
    require(part->session.document().document_units.at("Length")=="cm" && part->session.document().document_precision.at("decimal_places")=="6" &&
        part->session.calculated_boundaries().back().kernel_shape==cached && std::abs(measured_native_volume()-6000)<1e-7,
        "Changing display units or precision rebuilt or rescaled geometry");
    require(std::abs(measured_physical_values().at("model.volume")-6)<1e-8,"mm to cm display conversion is incorrect");
    run(host,"undo");require(workspace::file_settings(live,id)==settings,"Settings Undo failed");run(host,"redo");
    const auto unit_baseline=workspace::file_settings(live,id);
    const auto native_operations=part->session.document().kernel_operations(false,true);
    const auto native_signature=kernel::history_fingerprint(native_operations,native_operations.size());
    for(const auto* unit:{"in","mm","m","cm","in","mm"}) {
        auto requested=unit_baseline;requested.units["Length"]=unit;requested.units["Angle"]="rad";
        const auto previous=workspace::file_settings(live,id);
        const auto change=workspace::set_file_settings(live,kernel,id,requested);
        require(!change.calculated&&part->session.calculated_boundaries().back().kernel_shape==cached,
            "Unit conversion recalculated canonical geometry");
        require(part->session.document().document_precision==requested.precision,"Unit change modified calculation precision");
        const double scale=document::length_unit_mm(unit);
        const double expected=6000./(scale*scale*scale);
        require(std::abs(measured_physical_values().at("model.volume")-expected)<1e-10*std::max(1.,expected),
            "Repeated unit change scaled physical geometry or used the wrong volume units");
        const auto file=dir/(std::string("unit-")+unit+".prtz");
        part->session.document().save(file,part->session.calculated_boundaries());
        const auto reopened=document::PartDocument::load(file);
        const auto operations=reopened.kernel_operations(false,true);
        require(reopened.document_units==requested.units&&kernel::history_fingerprint(operations,operations.size())==native_signature,
            "Unit save/reopen changed the native geometric definition");
        run(host,"undo");require(workspace::file_settings(live,id)==previous,"Unit Undo did not restore settings");
        run(host,"redo");require(workspace::file_settings(live,id)==requested,"Unit Redo did not restore settings");
    }
    static_cast<void>(workspace::set_file_settings(live,kernel,id,unit_baseline));
    const auto recalculated=run(host,"document.settings.set",{{"precision",{{"mesh_deflection",2}}}}).data;
    require(recalculated.at("calculated")==true && std::abs(measured_native_volume()-6000)<1e-7,"Geometric precision did not explicitly calculate a consistent result");
    require(!run(host,"document.settings.set",{{"units",{{"Length","cm"}}},{"precision",{{"mesh_deflection",2},{"decimal_places",6}}}}).data.at("changed").get<bool>(),"Unchanged settings created Undo");
    const auto sheet_geometry=part->session.calculated_boundaries().back().kernel_shape;
    const auto default_sheet=run(host,"document.settings.get").data.at("sheet_metal");
    require(default_sheet.at("thickness_mm").is_null(),"New Part forces a sheet thickness");
    reject("document.settings.set",{{"sheet_metal",{{"thickness_mm",0}}}});
    reject("document.settings.set",{{"sheet_metal",{{"thickness_mm",-1}}}});
    reject("document.settings.set",{{"sheet_metal",{{"k_factor",1.1}}}});
    reject("document.settings.set",{{"sheet_metal",{{"k_factor","invalid"}}}});
    const Json sheet{{"thickness_mm",2.5},{"k_factor",.42}};
    const auto changed_sheet=run(host,"document.settings.set",{{"sheet_metal",sheet}}).data;
    require(changed_sheet.at("sheet_metal")==sheet&&!changed_sheet.at("calculated").get<bool>()&&
        part->session.calculated_boundaries().back().kernel_shape==sheet_geometry,"Sheet defaults changed geometry or failed to persist");
    require(std::stod(part->session.document().physical_parameters.at("SHEETMETAL_K_FACTOR"))==.42,"Sheet settings created a separate material K factor");
    require(!run(host,"document.settings.set",{{"sheet_metal",sheet}}).data.at("changed").get<bool>(),"Unchanged sheet defaults created Undo");
    run(host,"document.settings.set",{{"sheet_metal",{{"thickness_mm",nullptr}}}});
    require(run(host,"document.settings.get").data.at("sheet_metal").at("thickness_mm").is_null(),"Sheet thickness cannot be unset");
    run(host,"undo");require(run(host,"document.settings.get").data.at("sheet_metal")==sheet,"Sheet defaults Undo failed");
    run(host,"redo");require(run(host,"document.settings.get").data.at("sheet_metal").at("thickness_mm").is_null(),"Sheet defaults Redo failed");run(host,"undo");
    // Parameter edits store values; relation failures are deferred to Regenerate.
    auto related=part->session.document();related.user_parameters["DIVISOR"]="1";related.user_parameter_values["DIVISOR"][""]="1";related.user_parameter_order.push_back("DIVISOR");
    related.relations+="VOLUME = model.volume / DIVISOR\n";part->session.commit(std::move(related),part->session.calculated_boundaries());
    auto invalid_relation=run(host,"document.parameters.get").data.at("parameters");for(auto& entry:invalid_relation)if(entry.at("key")=="DIVISOR")entry["values"][""]="0";
    run(host,"document.parameters.set",{{"parameters",invalid_relation}});
    reject("regenerate",Json::object());
    // Save now refreshes physical Relations. Invalid derived metadata must
    // reject publication as well as Regenerate, retaining the last good file.
    const auto saved_bytes=[&](){std::ifstream file(dir/"metadata-part.prtz",std::ios::binary);return std::string(std::istreambuf_iterator<char>(file),{});};
    const auto previous_file=saved_bytes();reject("save",Json::object());
    require(saved_bytes()==previous_file,"Rejected physical Relation replaced the saved document");
    run(host,"undo");
    run(host,"save");const auto loaded=document::PartDocument::load(dir/"metadata-part.prtz");
    require(loaded.user_parameter_values==part->session.document().user_parameter_values && loaded.document_precision==part->session.document().document_precision,"Native save lost metadata");
    require(document::sheet_metal_defaults(loaded)==document::SheetMetalDefaults{2.5,.42},"Native save lost sheet defaults");
    run(host,"new",{{"type","assembly"},{"name","metadata-assembly"}});run(host,"document.relations.set",{{"relations",""}});const auto owner=live.active_document_id();static_cast<void>(live.insert_open_part(owner,id,"Part"));
    part=live.open_part(id);
    const auto occurrence=live.open_assembly(owner)->session.document().components.front().occurrence_id;
    const auto occurrence_cache=live.open_assembly(owner)->session.document().components.front().calculated_source;
    require(workspace::rename_tree_object(live,owner,"part-occurrence",occurrence,"Renamed occurrence"),"Occurrence rename failed");
    require(live.open_assembly(owner)->session.document().components.front().calculated_source.shares_with(occurrence_cache),"Occurrence rename regenerated its source");
    require(part->session.document().name=="metadata-part","Occurrence rename changed its source document name");
    run(host,"undo");require(workspace::tree_object_name(live,owner,"part-occurrence",occurrence)=="Part","Occurrence rename Undo failed");
    auto drawing=drawing::DrawingDocument::create_default();const auto drawing_id=drawing.document_id;
    const auto sheet_id=drawing.sheets.front().id;
    auto view=drawing::DrawingDocument::create_view(id,dir/"renamed-feature.prtz",part->session.calculated_boundaries().back().mesh);
    const auto view_id=view.id;const auto projected=view.projected_edges;drawing.sheets.front().views.push_back(view);live.add_drawing(drawing);
    require(workspace::rename_tree_object(live,drawing_id,"drawing-view",view_id,"Renamed view")&&
        workspace::rename_tree_object(live,drawing_id,"drawing-sheet",sheet_id,"Renamed sheet"),"Drawing view/sheet rename failed");
    auto* drawing_state=live.open_drawing(drawing_id);
    const auto& renamed_edges=drawing_state->document().find_view(view_id)->projected_edges;
    require(renamed_edges.size()==projected.size(),"View rename changed projection size");
    for(std::size_t i=0;i<projected.size();++i) {
        require(renamed_edges[i].source==projected[i].source&&renamed_edges[i].points.size()==projected[i].points.size(),"View rename changed projected topology");
        for(std::size_t j=0;j<projected[i].points.size();++j)require(renamed_edges[i].points[j].x==projected[i].points[j].x&&
            renamed_edges[i].points[j].y==projected[i].points[j].y,"View rename changed projected coordinates");
    }
    drawing_state->document().save(dir/"renamed.drwz");
    const auto reopened_drawing=drawing::DrawingDocument::load(dir/"renamed.drwz");
    require(reopened_drawing.find_view(view_id)->name=="Renamed view"&&reopened_drawing.find_sheet(sheet_id)->name=="Renamed sheet","Drawing names did not persist");
    drawing_state->undo();require(drawing_state->document().find_sheet(sheet_id)->name==drawing.sheets.front().name,"Sheet rename Undo failed");
    require(!run(host,"document.settings.get").data.contains("sheet_metal"),"Assembly exposed Part sheet defaults");
    require(!host.execute({{"command","document.settings.set"},{"arguments",{{"sheet_metal",sheet}}}}).ok,"Assembly accepted sheet defaults");
    require(!host.execute({{"command","document.settings.set"},{"arguments",{{"precision",{{"sheet_cut_tolerance",.05}}}}}}).ok,
        "Assembly accepted a Part Sheet Cut tolerance");
    auto parent=assembly::AssemblyDocument::create_default();const auto parent_id=parent.document_id;live.add_assembly(std::move(parent),dir/"metadata-parent.asmz");static_cast<void>(live.insert_open_assembly(parent_id,owner,"Assembly"));
    const auto parent_revision=live.open_assembly(parent_id)->session.revision();const auto snapshot=live.open_assembly(owner)->session.document().components.front().calculated_source;
    run(host,"document.parameters.set",{{"parameters",entries}});run(host,"document.settings.set",{{"units",{{"Length","m"}}},{"precision",{{"decimal_places",9}}}});
    require(live.open_assembly(owner)->session.document().components.front().calculated_source.shares_with(snapshot) && live.open_assembly(parent_id)->session.revision()==parent_revision,"Metadata edit refreshed an Assembly or parent snapshot");
    run(host,"save");const auto assembly=assembly::AssemblyDocument::load(dir/"metadata-assembly.asmz");require(assembly.user_parameter_values.at("NAME").at("cs")=="Držák" && assembly.document_units.at("Length")=="m","Assembly metadata did not persist");
    run(host,"document.parameters.set",{{"parameters",Json::array()}});require(workspace::user_parameters(live,owner).order.empty(),"Empty table evaluated a physical relation outside Regenerate");run(host,"undo");require(workspace::user_parameters(live,owner).order.size()==2,"Table removal Undo failed");
}
}
// Native-file performance, prefix-identity and storage-map probes share this test host.
#include "native_io_performance_probe.inc"
int main(int argc,char** argv){try{
    {
        const auto old=Json::parse(R"([{"id":"study","body":"A","plate":null,"name":"Print",
            "supports":false,"filament":"PLA","color":"#0033ff","simulations":[]}])");
        auto data=document::read_print_studies(old,false);
        if(data.at(0).bodies.at(0).id!="A"||document::store_print_studies(data)!=old)
            throw std::runtime_error("Old single-body print changed");
        auto& study=data.front();
        study.separate=true;study.minimum_gap=.35;
        study.bodies.push_back({"B",-21.,2.});
        study.defaults.printer="motion/test";study.defaults.width=190.;study.defaults.feed_percent=85;
        auto native=document::store_print_studies(data);
        if(document::read_print_studies(native,true)!=data)throw std::runtime_error("Print layout did not round-trip");
        const auto reject=[](const Json& value,bool extended=true){
            try{(void)document::read_print_studies(value,extended);}
            catch(const std::invalid_argument&){return;}
            throw std::runtime_error("Invalid print study accepted");
        };
        reject(native,false);
        auto invalid=native;invalid[0]["bodies"][1]["id"]="A";reject(invalid);
        invalid=native;invalid[0]["separate"]=false;reject(invalid);
        invalid=native;invalid[0]["defaults"]["volume"][1]=-1.;reject(invalid);
        invalid=native;invalid[0]["minimum_gap"]=-1.;reject(invalid);
        invalid=native;invalid[0]["body"]="A";reject(invalid);
    }
if(argc==2&&std::string_view(argv[1])=="--parameter-inspection") {
    const auto parent=fs::canonical(fs::temp_directory_path());
    const auto directory=parent/("zima-parameter-inspection-"+document::PartDocument::create_default().document_id);
    fs::create_directory(directory);verify_parameter_inspection(directory);
    require(directory.parent_path()==parent,"Unsafe cleanup");fs::remove_all(directory);
    std::cout<<"Exact native parameter inspection, current Part/Assembly/library formats, Unicode and large-cache boundaries passed\n";
    return 0;
}
if(argc==4&&std::string_view(argv[1])=="--save-native-assembly-definition")return save_native_assembly_definition(fs::u8path(argv[2]),fs::u8path(argv[3]));
if(argc==4&&std::string_view(argv[1])=="--refresh-native-factory")return refresh_native_factory(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])));
if(argc==4&&std::string_view(argv[1])=="--resave-native-part")return resave_native_part(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])));
if(argc==4&&std::string_view(argv[1])=="--recalculate-native-part")return recalculate_native_part(fs::absolute(fs::u8path(argv[2])),fs::absolute(fs::u8path(argv[3])));
if(argc==3&&std::string_view(argv[1])=="--native-io-performance")return benchmark_native_io(fs::absolute(fs::u8path(argv[2])));
if(argc==3&&std::string_view(argv[1])=="--native-close-performance")return benchmark_native_close(fs::absolute(fs::u8path(argv[2])));
if(argc==3&&std::string_view(argv[1])=="--native-history-description")return describe_native_history(fs::absolute(fs::u8path(argv[2])));
if(argc==3&&std::string_view(argv[1])=="--native-kernel-plan-description")return describe_native_kernel_plan(fs::absolute(fs::u8path(argv[2])));
if(argc==4&&std::string_view(argv[1])=="--native-dependency-envelopes")return describe_native_dependency_envelopes(fs::absolute(fs::u8path(argv[2])),argv[3]);
if(argc==4&&std::string_view(argv[1])=="--native-operation-description")return describe_native_operation(fs::absolute(fs::u8path(argv[2])),argv[3]);
if(argc==5&&std::string_view(argv[1])=="--native-operation-edit-performance")return benchmark_native_operation_edit(fs::absolute(fs::u8path(argv[2])),argv[3],argv[4]);
if(argc==3&&std::string_view(argv[1])=="--native-last-add-performance")return benchmark_native_last_operation(fs::absolute(fs::u8path(argv[2])),true);
if(argc==3&&std::string_view(argv[1])=="--native-last-add-cold-performance")return benchmark_native_last_operation(fs::absolute(fs::u8path(argv[2])),true,true);
if(argc==3&&std::string_view(argv[1])=="--native-last-operation-performance")return benchmark_native_last_operation(fs::absolute(fs::u8path(argv[2])));
if(argc==3&&std::string_view(argv[1])=="--native-last-operation-description")return describe_native_last_operation(fs::absolute(fs::u8path(argv[2])));
if(argc==3&&std::string_view(argv[1])=="--native-loaded-last-operation-performance")return benchmark_native_loaded_last_operation(fs::absolute(fs::u8path(argv[2])));
if(argc==4&&std::string_view(argv[1])=="--compare-native-properties")return compare_native_properties(fs::u8path(argv[2]),fs::u8path(argv[3]));
kernel::OcctKernel kernel;const auto parent=fs::canonical(fs::temp_directory_path());const auto dir=parent/("zima-metadata-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify_binding_units();verify_relation_conversion(kernel,dir);verify_angular_relations(kernel,dir);verify_failed_sheet_settings(kernel,dir);verify_section_sketch_names(kernel,dir);verify(kernel,dir);verify_parameter_inspection(dir);require(dir.parent_path()==parent,"Unsafe cleanup");fs::remove_all(dir);std::cout<<"Parameters, localized values, units, geometry preservation, relation errors, Undo and native metadata persistence passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
