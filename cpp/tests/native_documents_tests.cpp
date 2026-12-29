#include "profile_solid_fixture.hpp"
#include <zima/workspace/native_documents.hpp>
#include <cstdlib>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <future>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <zima/document/versioned_file.hpp>
namespace {
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
template<class F>void fails(F&& f,const char* message){bool failed=false;try{f();}catch(const std::exception&){failed=true;}require(failed,message);}
std::string bytes(const std::filesystem::path& path){std::ifstream in(zima::document::native_file_io_path(path),std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}

void verify_part_history_io(const std::filesystem::path& directory) {
    using namespace zima::document;
    using Kind = PartHistoryKind;
    auto part = PartDocument::create_default();
    part.history.push_back(zima::test::rectangular_feature(part));
    part.sketches.push_back(zima::sketcher::Sketch::create_default());
    part.constructions.push_back(PartDocument::create_construction(ConstructionKind::Point));
    const PartHistoryEntry feature{Kind::Feature, part.history.front().id};
    const PartHistoryEntry sketch{Kind::Sketch, part.sketches.back().id};
    const PartHistoryEntry point{Kind::Construction, part.constructions.front().id};
    const auto path = directory / "mixed-history.prtz";

    // A flat Part without explicit order uses the canonical order. An owned
    // Sketch belongs to the feature and never consumes a separate cursor slot.
    part.save(path);
    auto loaded = PartDocument::load(path);
    require(loaded.history_order == std::vector{feature, sketch, point} &&
            loaded.history_cursor == 3 && part.history_order.empty(),
        "Implicit Part history changed order, cursor or source document");
    part.history_order = {point, feature, sketch};
    part.set_history_cursor(2);
    part.save(path);
    loaded = PartDocument::load(path);
    require(loaded.history_order == part.history_order && loaded.history_cursor == 2 &&
            loaded.body_operation_count_at_history_cursor() == 1,
        "Explicit Part history lost the mixed order or rollback boundary");
    const auto saved = bytes(path);
    const auto reject = [&](std::vector<PartHistoryEntry> invalid) {
        auto candidate = part;
        candidate.history_order = std::move(invalid);
        fails([&] { static_cast<void>(candidate.serialized()); },
            "Serialization accepted an unresolvable Part history entry");
        fails([&] { candidate.save(path); }, "Invalid Part history reached the native file");
        require(bytes(path) == saved, "Rejected history save replaced the last good file");
    };
    reject({point, feature, {Kind::Sketch, "missing"}});
    reject({point, feature, {Kind::Construction, sketch.id}});
    reject({point, feature, {Kind::Sketch, part.sketches.front().id}});
    reject({point, feature, point});
    reject({point, feature});

    auto source = part.serialized();
    source["history_order"][2]["kind"] = "construction";
    fails([&] { static_cast<void>(PartDocument::from_serialized(source)); },
        "Read accepted a Sketch as construction geometry");
    source["history_order"] = nlohmann::json::array();
    source["history_cursor"] = 0;
    fails([&] { static_cast<void>(PartDocument::from_serialized(source)); },
        "Read reconstructed a missing required history order");
}
}
#include "start_drawing_contract.inc"
#include "native_assembly_handoff_contract.inc"
int main(){
    using namespace zima;using namespace zima::workspace;namespace fs=std::filesystem;
    try {
        // Compact history boundaries have no native bindings or cumulative
        // source geometry from which to reconstruct their analytic supports.
        for(const auto kind:{kernel::SurfaceGeometry::Kind::Plane,kernel::SurfaceGeometry::Kind::Cylinder,
                kernel::SurfaceGeometry::Kind::Cone,kernel::SurfaceGeometry::Kind::Sphere,
                kernel::SurfaceGeometry::Kind::Torus}) {
            kernel::BodyResult packet;
            packet.mesh.vertices={{0,0,0},{1,0,0},{0,1,0}};
            packet.mesh.triangles={0,1,2,0,2,1};
            auto first=std::make_shared<kernel::SurfaceGeometry>();
            first->kind=kind;first->origin={2,3,4};first->axis={0,1,0};first->radial={1,0,0};
            first->radius=7;first->semi_angle=.2;first->axial_min=-5;first->axial_max=8;
            if(kind==kernel::SurfaceGeometry::Kind::Torus) {
                first->minor_radius=2;first->u_min=.1;first->u_max=6.;first->v_min=-1;first->v_max=1;
            }
            auto second=std::make_shared<kernel::SurfaceGeometry>(*first);second->reversed=true;second->origin.z=6;
            kernel::FaceReference a{"feature","shared-face",{}},b=a;
            if(kind==kernel::SurfaceGeometry::Kind::Torus){a.contour_surface=first;b.contour_surface=second;}
            else {a.surface=first;b.surface=second;}
            packet.mesh.triangle_references={a,b};
            kernel::ViewerEdge edge;edge.reference={"feature","edge",{}};
            edge.points={{0,0,0},{1,0,0}};edge.edge_treatment_side_references={a,b};
            packet.mesh.edges.push_back(edge);
            for(int repeat=0;repeat<3;++repeat) {
                packet=document::load_body_result(document::serialize_body_result(packet));
                require(packet.kernel_faces.empty()&&packet.mesh.original_references.triangle_references.empty(),
                    "Compact support check accidentally acquired another source");
                const auto support=[&](const auto& ref){return kind==kernel::SurfaceGeometry::Kind::Torus?ref.contour_surface:ref.surface;};
                require(packet.mesh.triangle_references.size()==2,"Compact face runs collapsed distinct patches");
                for(std::size_t i=0;i<2;++i) {
                    const auto expected=i?second:first;
                    const auto triangle=support(packet.mesh.triangle_references[i]);
                    const auto side=support(packet.mesh.edges.front().edge_treatment_side_references[i]);
                    require(triangle&&*triangle==*expected&&side&&*side==*expected,
                        "Compact current face or edge lost its analytic support/side");
                    require(packet.mesh.triangle_references[i]==a,"Compact support changed reference identity");
                }
            }
        }
        {
            nlohmann::json copied={{"document_id","source"},{"links",nlohmann::json::array({
                {{"source_path","external-reference:curve-id"}},
                {{"source_path","external.prtz"}},
                {{"source_path","old.prtz"},{"source_document_id","source"}}
            })}};
            const auto source_directory=fs::absolute("build/copy-source");
            const auto target=fs::absolute("build/copy-target/copied.prtz");
            document::remap_document_identity(copied,"source","copy",{},source_directory,target);
            require(copied["links"][0]["source_path"]=="external-reference:curve-id","Document copy rebased an internal Sketch link as a file");
            require(copied["links"][1]["source_path"]==document::path_to_utf8(source_directory/"external.prtz"),"Document copy lost an external file path");
            require(copied["links"][2]["source_path"]==document::path_to_utf8(target)&&copied["links"][2]["source_document_id"]=="copy","Document copy lost a self reference");
        }
#ifdef _WIN32
        {
            const fs::path short_path=LR"(relative\model.prtz)";
            require(document::native_file_io_path(short_path)==short_path,"Native I/O changed an ordinary short path");
            const fs::path explicit_path=LR"(\\?\C:\data\model.prtz)",device=LR"(\\.\pipe\zima-test)";
            require(document::native_file_io_path(explicit_path)==explicit_path&&document::native_file_io_path(device)==device,"Native I/O changed an explicit Windows namespace");
            const auto unc=fs::path(LR"(\\server\share)")/std::wstring(140,L'a')/std::wstring(140,L'b')/L"model.prtz";
            require(document::native_file_io_path(unc).native().starts_with(LR"(\\?\UNC\server\share\)"),"Native long UNC I/O prefix is wrong");
            const auto relative=fs::path(L"zima-io-prefix-test")/std::wstring(140,L'a')/std::wstring(140,L'b')/L"model.prtz";
            require(document::native_file_io_path(relative).native().starts_with(LR"(\\?\)"),"Native relative long path did not resolve for I/O");
            const auto parent=fs::current_path();
            require(parent.native().size()<247,"Native I/O boundary fixture root is too long");
            const auto boundary=parent/std::wstring(247-parent.native().size(),L'x');
            require(boundary.native().size()==248&&document::native_file_io_path(boundary).native().starts_with(LR"(\\?\)"),
                    "Native I/O missed the Windows directory-creation boundary");
        }
#endif
        const auto template_root=fs::absolute("config/templates");
        const NativeTemplateSettings settings{template_root,"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Těleso 1"};
        const auto part_template_bytes=bytes(template_root/settings.part_template);
        const auto assembly_template_bytes=bytes(template_root/settings.assembly_template);
        for(const auto* unit:{"mm","in"}) {
            auto tool_settings=settings;tool_settings.tool_template=std::string("START_TOOL_")+unit+".toolz";
            const auto source=template_root/tool_settings.tool_template;
            const auto original=bytes(source);
            const auto first=tool_from_template(tool_settings),second=tool_from_template(tool_settings);
            const auto standard=document::PartDocument::load(template_root/(std::string("START_PART_")+unit+".prtz"));
            for(const auto& [key,value]:standard.user_parameters)
                require(first.user_parameters.at(key)==value,"Tool template changed a standard Part parameter");
            require(native_document_type("cutter.TOOLZ")==NativeDocumentType::Part,"Tool extension is not an ordinary Part");
            require(first.document_units.at("Length")==unit,"Tool template lost its units");
            require(first.body_history.bodies().size()==2&&first.history.empty()&&first.sketches.empty(),"Tool template has incorrect ownership");
            const auto cutting=first.user_parameters.at("cam_cutting_body"),shank=first.user_parameters.at("cam_shank_body");
            require(cutting!=shank&&first.body_history.active_body_id()==cutting,"Tool did not activate its cutting Body");
            require(first.document_id!=second.document_id&&cutting!=second.user_parameters.at("cam_cutting_body"),"Tool template reused identities");
            require(first.user_parameters.contains("cam_diameter_mm")&&first.user_parameters.contains("cam_spindle_rpm"),"Tool parameters are absent");
            require(bytes(source)==original,"Tool creation changed its template");
        }
        const auto template_part=document::PartDocument::load(template_root/settings.part_template);
        const auto template_assembly=assembly::AssemblyDocument::load(template_root/settings.assembly_template);
        {
            // A custom start file outside the installed template directory can
            // have a long relative spelling even when its actual path is short.
            fs::path parents;
            for(unsigned i=0;i<32;++i)parents/=fs::path("..")/template_root.filename();
            const auto drawing_name=fs::path("START_DRAWING_en.drwz");
            const auto drawing_bytes=bytes(template_root/drawing_name);
            for(bool absolute:{false,true}) {
                auto aliased=settings;
                const auto prefix=absolute?template_root/parents:parents;
                aliased.part_template=prefix/settings.part_template;
                aliased.assembly_template=prefix/settings.assembly_template;
                aliased.drawing_template=prefix/drawing_name;
                require((template_root/aliased.part_template).native().size()>300,
                    "Template path fixture does not exceed the legacy Windows limit");
                const auto part=part_from_template(aliased);
                const auto assembly=assembly_from_template(aliased);
                const auto drawing=drawing_from_template(aliased);
                require(part.document_units==template_part.document_units&&
                        part.body_history.bodies().size()==1&&!part.body_history.active_body_id().empty(),
                    "Parent-relative Start Part did not retain its units and active Body");
                require(assembly.document_units==template_assembly.document_units&&assembly.components.empty(),
                    "Parent-relative Start Assembly changed its units or components");
                require(!drawing.sheets.empty()&&drawing.sheets.front().views.empty(),
                    "Parent-relative Start Drawing did not open its empty sheet");
                auto missing=aliased;missing.part_template=prefix/"missing-start.prtz";
                fails([&]{static_cast<void>(part_from_template(missing));},
                    "Parent-relative missing template was accepted");
            }
            require(bytes(template_root/settings.part_template)==part_template_bytes&&
                    bytes(template_root/settings.assembly_template)==assembly_template_bytes&&
                    bytes(template_root/drawing_name)==drawing_bytes,
                "Parent-relative template creation modified its source files");
        }
        const auto check_labels=[](const auto& model) {
            for(const auto& [key,labels]:model.user_parameter_labels)if(labels.contains("cs")) {
                const auto& label=labels.at("cs");
                require(!label.empty()&&std::ranges::all_of(label,[](unsigned char c){return c<128&&!(c>='A'&&c<='Z');}),
                    "Czech template parameter labels must be lowercase without diacritics");
            }
        };
        check_labels(template_part);check_labels(template_assembly);
        const auto directory=fs::canonical(fs::temp_directory_path())/("zima-native-documents-"+document::PartDocument::create_default().document_id);
        fs::create_directory(directory);
        verify_start_drawings(directory,template_root);
        {
            const auto ascii=directory/"native-io-ascii",unicode=directory/fs::path(u8"\u010desk\u00fd adres\u00e1\u0159-\u691c\u67fb");
            fs::create_directories(ascii);fs::create_directories(unicode);
            const auto verify=[&](auto model,const char* extension,bool temporary_write,bool long_name=false) {
                using Model=std::decay_t<decltype(model)>;
                model.name="\xc5\xbd\x6c\x75\xc5\xa5\x6f\x75\xc4\x8d\x6b\xc3\xbd\x20\xd0\x9f\xd1\x80\xd0\xb8\xd0\xbc\xd0\xb5\xd1\x80\x20\xe6\xa4\x9c\xe6\x9f\xbb";
                auto a=ascii/"model";a+=extension;
                auto b=unicode/fs::path(u8"d\u00edl-\u691c\u67fb");b+=extension;
                if(long_name) {
                    const auto prefix=(unicode/"x").native().size()-1;
                    const auto suffix=std::char_traits<char>::length(extension);
                    require(prefix+suffix<259,"Native test temporary root is too long");
                    b=unicode/(std::string(259-prefix-suffix,'x')+extension);
                    require(b.native().size()==259,"Long native fixture does not reach the Windows filename limit");
                }
                model.save(a);model.save(b);
                require(bytes(a)==bytes(b),"Native Unicode path changed persisted document bytes");
                const auto id=model.document_id;
                auto loaded=Model::load(b);require(loaded.document_id==id&&loaded.name==model.name,"Native Unicode document did not reopen with its identity/name");
                model.name="\x53\x65\x63\x6f\x6e\x64\x20\x72\x65\x76\x69\x73\x69\x6f\x6e\x20\xd0\x9f\xd1\x80\xd0\xb8\xd0\xbc\xd0\xb5\xd1\x80\x20\xe6\xa4\x9c\xe6\x9f\xbb";model.save(b);
                auto archive=b;archive+=".1";
                require(!fs::exists(document::native_file_io_path(archive)),"Unicode overwrite created an obsolete numbered archive");
                loaded=Model::load(b);require(loaded.document_id==id&&loaded.name==model.name,"Unicode overwrite lost document identity/name");
                if(temporary_write) {
                    const auto before=bytes(b);auto temporary=b;temporary+=".tmp";fs::create_directory(document::native_file_io_path(temporary));
                    model.name="Rejected write";
                    fails([&]{model.save(b);},"Native write ignored an unavailable temporary target");
                    require(bytes(b)==before&&!fs::exists(document::native_file_io_path(archive))&&fs::is_directory(document::native_file_io_path(temporary)),"Failed Unicode write changed the original or created an archive");
                    fs::remove(document::native_file_io_path(temporary));
                }
                if(long_name) {
                    fs::remove(document::native_file_io_path(b));
                }
            };
            verify(document::PartDocument::create_default(),".prtz",true);
            verify(assembly::AssemblyDocument::create_default(),".asmz",true);
            verify(drawing::DrawingDocument::create_default(),".drwz",false);
            verify(document::PartDocument::create_default(),".prtz",true,true);
            verify(assembly::AssemblyDocument::create_default(),".asmz",true,true);
            verify(drawing::DrawingDocument::create_default(),".drwz",false,true);
            std::cout<<"Native Unicode/CJK Part, Assembly and Drawing: identical bytes, no numbered copies, reopen and failed-write preservation passed\n";
        }
        {
            const auto fixture=fs::absolute("cpp/tests/fixtures/parity/ventilation-linux.prtz");
            const auto before=bytes(fixture);
            require(before.find("format_version=59")!=std::string::npos&&
                // Preserve the 18 source faces and both portable external profile IDs.
                before.find("definition_fingerprint=5f813be86cf1b92d1b1827826b08a23adabb92cb2a423142382423709c3d1313")!=std::string::npos,
                "Converted cross-platform fixture lost its format or definition identity");
            require(before.find("/external-reference:")==std::string::npos,"External profile IDs were rebased as local filenames");
            std::vector<kernel::BodyResult> calculated;
            const auto portable=document::PartDocument::load(fixture,&calculated);
            require(bytes(fixture)==before&&calculated.size()==7,"Opening the Linux calculation changed the source or lost history");
            if(!calculated.back().physical_properties_current||
                    std::abs(calculated.back().surface_area-2242.5998362861433)>=1e-9||
                    calculated.back().volume!=0) {
                std::ostringstream details;
                details<<std::setprecision(17)
                    <<"Opening the converted parity fixture changed stored physical properties: current="
                    <<calculated.back().physical_properties_current<<", area="
                    <<calculated.back().surface_area<<", volume="
                    <<calculated.back().volume;
                throw std::runtime_error(details.str());
            }
            const auto snapshot=portable.serialized(calculated);
            portable.save(directory/"linux-roundtrip.prtz",calculated);
            std::vector<kernel::BodyResult> reopened;
            const auto restored=document::PartDocument::load(directory/"linux-roundtrip.prtz",&reopened);
            require(restored.serialized(reopened)==snapshot,"Linux save/reopen changed exact geometry, references or authored parameters");
        }
        Workspace workspace;
        {
            const auto blank=drawing_from_template(settings);
            require(blank.sheets.front().format==drawing::SheetFormat::A4&&blank.sheets.front().frame_lines.empty(),
                "Missing optional Drawing templates must leave a blank A4 sheet");
            auto configured=settings;configured.drawing_format=drawing::SheetFormat::A3;
            configured.drawing_frame_template=fs::absolute("tests/fixtures/drawing-library/ZE-A3.frmz");
            configured.drawing_title_block_template=fs::absolute("tests/fixtures/drawing-library/ZE-TITLE-BLOCK-EN.tblz");
            const auto prepared=prepare_new_native_document(NativeDocumentType::Drawing,"formatted",directory/"formatted.drwz",configured);
            prepared.write(directory/"formatted.drwz");
            const auto formatted=drawing::DrawingDocument::load(directory/"formatted.drwz");
            const auto& sheet=formatted.sheets.front();
            require(sheet.format==drawing::SheetFormat::A3&&!sheet.frame_lines.empty()&&
                !sheet.title_block_lines.empty()&&sheet.title_block_locale=="en","Configured Drawing templates were not embedded");
            configured.drawing_frame_template=directory/"missing.frmz";
            fails([&]{static_cast<void>(drawing_from_template(configured));},"Missing selected Drawing frame was silently ignored");
            require(workspace.size()==0,"Drawing template preparation mutated Workspace");
        }
        auto first=prepare_new_native_document(NativeDocumentType::Part,"díl 1",directory/fs::path(u8"díl 1.prtz"),settings,{{"Length","cm"}});
        const auto first_id=first.id();
        require(first.type()==NativeDocumentType::Part && first_id!=template_part.document_id,"New Part reused template identity");
        require(workspace.size()==0 && !fs::exists(directory/fs::path(u8"díl 1.prtz")),"Preparation wrote a file or changed Workspace");
        require(insert_native_document(workspace,std::move(first))==first_id,"Part insert changed identity");
        const auto& first_document=workspace.open_part(first_id)->session.document();
        require(first_document.name=="díl 1" && first_document.document_units.at("Length")=="cm" &&
            first_document.document_precision==template_part.document_precision,"Part ignored config parameters");
        require(first_document.body_history.bodies().size()==1,"New Part body missing");
        check_labels(first_document);
        const auto first_body=first_document.body_history.bodies().front();
        require(first_body.name=="Těleso 1" && first_body.scope.placement.references.size()==5,"Body name or origin attachment changed");
        for(const auto& reference:first_body.scope.placement.references)
            require(reference.owner_id==first_id+":origin","Body attached to the template origin");
        auto second=prepare_new_native_document(NativeDocumentType::Part,"second",directory/"second.prtz",settings);
        const auto second_id=insert_native_document(workspace,std::move(second));
        require(second_id!=first_id && workspace.open_part(second_id)->session.document().body_history.bodies().front().scope.id!=first_body.scope.id,"New Parts share persistent object IDs");
        require(workspace.active_document_id()==first_id && workspace.displayed_document_id()==first_id,"Creating another document switched context");
        auto custom_settings=settings;custom_settings.sheet_cut_tolerance=.0125;
        const auto skeleton_template=document::PartDocument::load(template_root/"START_SKELETON_mm.prtz");
        require(skeleton_template.body_history.bodies().empty(),"Skeleton template contains persistent Body identities");
        for(const auto* filename:{"layout_skeleton.prtz","reference_SKELETON.PRTZ"}) {
            auto skeleton=prepare_new_native_document(NativeDocumentType::Part,"layout",directory/filename,settings);
            skeleton.write(directory/filename);
            const auto loaded=document::PartDocument::load(directory/filename);
            require(loaded.document_id!=skeleton_template.document_id && loaded.document_id!=first_id &&
                loaded.history.empty() && loaded.sketches.empty() && loaded.constructions.empty() &&
                loaded.body_history.bodies().size()==1 && !loaded.body_history.active_body_id().empty(),
                "Skeleton did not create a clean Part with a fresh active Body");
            require(loaded.appearance.body.color=="#4D000000" && loaded.body_color=="#4D000000" &&
                loaded.appearance.bodies.empty(),"Skeleton did not retain its transparent black inherited appearance");
        }
        require(first_document.appearance.body==template_part.appearance.body,"Skeleton changed the ordinary Part appearance");
        auto custom_part=part_from_template(custom_settings);custom_part.save(directory/"custom-tolerance.prtz");
        require(std::stod(custom_part.document_precision.at("sheet_cut_tolerance"))==.0125,
            "New Part did not snapshot the configured Sheet Cut tolerance");
        custom_settings.sheet_cut_tolerance=.1;
        require(std::stod(part_from_template(custom_settings).document_precision.at("sheet_cut_tolerance"))==.1,
            "Changed global default did not affect the next new Part");
        const auto custom_id=insert_native_document(workspace,read_native_document(directory/"custom-tolerance.prtz"));
        require(std::stod(workspace.open_part(custom_id)->session.document().document_precision.at("sheet_cut_tolerance"))==.0125&&
            std::stod(workspace.open_part(first_id)->session.document().document_precision.at("sheet_cut_tolerance"))==.05,
            "A changed global default altered an existing or reopened Part");
        custom_settings.sheet_cut_tolerance=0;
        fails([&]{static_cast<void>(part_from_template(custom_settings));},"Invalid new-Part Sheet Cut tolerance accepted");

        auto group=prepare_new_native_document(NativeDocumentType::Assembly,"group",directory/"group.asmz",settings,{{"Length","cm"}});
        const auto group_id=insert_native_document(workspace,std::move(group));
        const auto& group_document=workspace.open_assembly(group_id)->session.document();
        check_labels(group_document);
        require(group_id!=template_assembly.document_id && group_document.document_units.at("Length")=="cm" &&
            group_document.document_precision==template_assembly.document_precision && group_document.components.empty(),"Assembly template/config contract changed");
        const auto drawing_id=insert_native_document(workspace,prepare_new_native_document(NativeDocumentType::Drawing,"drawing",directory/"drawing.drwz",{}));
        require(workspace.open_drawing(drawing_id)->document().name=="drawing","Drawing creation requires a Part template");
        require(bytes(template_root/settings.part_template)==part_template_bytes && bytes(template_root/settings.assembly_template)==assembly_template_bytes,"Creation modified config templates");
        auto missing=settings;missing.part_template="missing.prtz";
        fails([&]{static_cast<void>(part_from_template(missing));},"Missing template accepted");
        workspace.open_part(first_id)->session.document().save(directory/"populated.prtz");
        auto invalid=settings;invalid.part_template=directory/"populated.prtz";
        fails([&]{static_cast<void>(part_from_template(invalid));},"Populated Part template accepted");
        auto populated_assembly=template_assembly;
        populated_assembly.components.push_back(assembly::AssemblyDocument::create_part_occurrence("body",first_id,{},{}));
        populated_assembly.save(directory/"populated.asmz");invalid=settings;invalid.assembly_template=directory/"populated.asmz";
        fails([&]{static_cast<void>(assembly_from_template(invalid));},"Populated Assembly template accepted");
        fails([&]{static_cast<void>(prepare_new_native_document(NativeDocumentType::Part,"bad/name",directory/"invalid.prtz",settings));},"Invalid name accepted");
        fails([&]{static_cast<void>(prepare_new_native_document(NativeDocumentType::Part,"wrong",directory/"wrong.asmz",settings));},"Wrong extension accepted");
        fails([&]{static_cast<void>(prepare_new_native_document(NativeDocumentType::Part,"occupied",directory/"populated.prtz",settings));},"Existing file accepted for New");
        const auto count=workspace.size();
        fails([&]{static_cast<void>(insert_native_document(workspace,prepare_new_native_document(NativeDocumentType::Part,"occupied",directory/"second.prtz",settings)));},"Open path accepted for New");
        auto raced=prepare_new_native_document(NativeDocumentType::Part,"raced",directory/"raced.prtz",settings);
        {std::ofstream file(directory/"raced.prtz");file<<"created by another writer";}
        fails([&]{static_cast<void>(insert_native_document(workspace,std::move(raced)));},"New overwrote a file created after preparation");
        require(workspace.size()==count,"Failed creation inserted a document");

        verify_part_history_io(directory);
        auto model=document::PartDocument::create_default();model.name="stored model";
        model.history.push_back(zima::test::rectangular_feature(model));
        kernel::OcctKernel kernel;const auto boundaries=kernel.evaluate_history(model.kernel_operations());
        {
            auto stored=model.serialized(boundaries);
            // A different platform may reconstruct temporary arc points with
            // different last bits. Its runtime reuse keys are not persistence
            // authority; the exact native definition is.
            for(auto& boundary:stored["calculated_boundaries"])
                boundary["source_fingerprint"]="other-platform-runtime-key";
            std::vector<kernel::BodyResult> rebound;
            const auto portable=document::PartDocument::from_serialized(stored,&rebound);
            require(portable.serialized(rebound)==model.serialized(boundaries),
                "Portable calculation changed its definition, geometry, properties or references");
            auto renamed=stored;renamed["name"]="Renamed without calculation";
            require(document::PartDocument::from_serialized(renamed).name=="Renamed without calculation",
                "A document rename invalidated unchanged geometry");
            auto altered=stored;altered["document_precision"]["linear_tolerance"]="0.0005";
            fails([&]{document::PartDocument::from_serialized(altered);},"Stale calculation accepted changed precision");
            altered=stored;altered["sketches"][0]["points"][0]["x"]=123.0;
            fails([&]{document::PartDocument::from_serialized(altered);},"Stale calculation accepted changed Sketch geometry");
            altered=stored;altered["sketches"][0]["points"][0]["x"]=std::nextafter(
                stored["sketches"][0]["points"][0]["x"].get<double>(),std::numeric_limits<double>::infinity());
            fails([&]{document::PartDocument::from_serialized(altered);},"Stale calculation accepted a one-bit authored change");
            altered=stored;altered.erase("calculation_definition_fingerprint");
            fails([&]{document::PartDocument::from_serialized(altered);},"Calculation without an authored-definition proof accepted");
            auto changed=model;zima::test::resize_rectangular_feature(changed,changed.history.front(),{21,10,6});
            fails([&]{changed.serialized(boundaries);},"Save accepted stale geometry after a parameter change");
        }
        const auto model_path=directory/fs::path(u8"uložený model.PRTZ");model.save(model_path,boundaries);
        auto loaded=std::async(std::launch::async,[model_path]{return read_native_document(model_path);}).get();
        const auto model_id=loaded.id();require(model_id==model.document_id,"Read changed document identity");
        require(workspace.size()==count,"Read inserted a document");
        require(insert_native_document(workspace,std::move(loaded))==model_id,"Open insert changed identity");
        auto linked_drawing=prepare_new_native_document(
            NativeDocumentType::Drawing,"linked drawing",directory/"linked-drawing.drwz",{});
        linked_drawing.set_drawing_source(model_id,model_path,model.name);
        const auto linked_drawing_id=insert_native_document(workspace,std::move(linked_drawing));
        const auto& linked=workspace.open_drawing(linked_drawing_id)->document();
        require(linked.source_document_id==model_id&&!linked.sheets.empty()&&
            linked.sheets.front().bom_source_document_id==model_id&&
            linked.sheets.front().bom_rows.size()==1&&
            linked.sheets.front().bom_rows.front().source_document_id==model_id,
            "New Drawing did not initialize its independent sheet BOM source");
        auto independent=linked;
        independent.add_data_source({group_id,directory/"group.asmz","Group"});
        independent.sheets.front().selected_source_document_id=group_id;
        independent.sheets.front().bom_source_document_id.clear();independent.sheets.front().bom_rows.clear();
        independent.save(directory/"independent.drwz");
        Workspace reopened;insert_native_document(reopened,read_native_document(directory/"independent.drwz"));
        const auto& checked=reopened.open_drawing(independent.document_id)->document();
        require(checked.sheets.front().selected_source_document_id==group_id&&checked.sheets.front().bom_source_document_id.empty()&&checked.data_sources().size()==2,
            "Opening Drawing reset its chooser or rebound an explicitly disconnected title");
        const auto& loaded_part=*workspace.open_part(model_id);
        require(!loaded_part.session.is_dirty() && !loaded_part.session.can_undo() && loaded_part.session.calculated_boundaries().size()==boundaries.size(),"Open calculated or edited a Part");
        require(loaded_part.session.calculated_boundaries().back().volume==boundaries.back().volume,"Open lost calculated geometry");
        const auto& expected=boundaries.back().mesh.original_references.triangle_references;
        const auto& actual=loaded_part.session.calculated_boundaries().back().mesh.original_references.triangle_references;
        require(!expected.empty() && expected.size()==actual.size(),"Loaded face references missing");
        for(std::size_t i=0;i<expected.size();++i)
            require(expected[i].owner_id==actual[i].owner_id && expected[i].semantic_key==actual[i].semantic_key && expected[i].instance_path==actual[i].instance_path,"Open changed a source face identity");
        auto stale=read_native_document(model_path);
        auto changed=loaded_part.session.document();changed.name="unsaved edit";
        workspace.open_part(model_id)->session.commit(changed,boundaries);
        require(insert_native_document(workspace,std::move(stale))==model_id && workspace.open_part(model_id)->session.document().name=="unsaved edit" && workspace.open_part(model_id)->session.is_dirty(),"Concurrent open overwrote an unsaved document");
        fs::copy_file(model_path,directory/"duplicate-id.prtz");
        const auto before_failure=workspace.size();
        fails([&]{static_cast<void>(insert_native_document(workspace,read_native_document(directory/"duplicate-id.prtz")));},"Duplicate ID at another path accepted");
        fails([&]{static_cast<void>(read_native_document(directory/"missing.prtz"));},"Missing file accepted");
        fails([&]{static_cast<void>(read_native_document(directory/"raced.prtz"));},"Corrupt file accepted");
        fails([&]{static_cast<void>(read_native_document(directory/"legacy.prt"));},"Legacy extension accepted");
        require(workspace.size()==before_failure && workspace.active_document_id()==first_id && workspace.displayed_document_id()==first_id,"Failed read changed context");
        auto stored_group=assembly::AssemblyDocument::create_default();
        const auto component=assembly::AssemblyDocument::create_part_occurrence("component",model_id,model_path,boundaries.back());
        stored_group.components.push_back(component);stored_group.save(directory/"stored.asmz");
        const auto stored_group_id=insert_native_document(workspace,read_native_document(directory/"stored.asmz"));
        const auto& restored_component=workspace.open_assembly(stored_group_id)->session.document().components.front();
        require(restored_component.source_document_id==model_id && restored_component.occurrence_id==component.occurrence_id,"Assembly open changed occurrence identity");
        {
            // A cold Assembly read hands its already hydrated closed Parts to
            // the Workspace. First refresh and opening a source share exactly
            // that packet instead of reading/building it for a second time.
            Workspace cold;
            const auto cold_id=insert_native_document(cold,read_native_document(directory/"stored.asmz"));
            const auto packet=cold.open_assembly(cold_id)->session.document().components.front().calculated_source;
            const auto calculation_count=kernel::body_calculation_count.load();
            cold.refresh_source_geometry();
            require(cold.open_assembly(cold_id)->session.document().components.front().calculated_source.shares_with(packet),
                "First Assembly refresh replaced an already hydrated Part packet");
            require(cold.open_cached_part_source(model_path,model_id),
                "Cold Assembly read did not retain its authored native source");
            require(cold.open_part(model_id)->source_geometry&&cold.open_part(model_id)->source_geometry->shares_with(packet)&&
                    kernel::body_calculation_count.load()==calculation_count,
                "Promoting a hydrated source changed geometry or calculated material");
            require(cold.open_part(model_id)->session.document().serialized(cold.open_part(model_id)->session.calculated_boundaries())==
                    model.serialized(boundaries),"Hydrated source handoff changed native content");

            // An open unsaved Part wins over disk data retained by a background
            // read, even when it opens between preparation and insertion.
            auto delayed=read_native_document(directory/"stored.asmz");
            Workspace authoritative;
            auto unsaved=model;unsaved.name="Current unsaved source";
            authoritative.add_part(unsaved,boundaries,model_path);
            const auto current_id=insert_native_document(authoritative,std::move(delayed));
            authoritative.refresh_source_geometry();
            require(authoritative.open_assembly(current_id)->session.document().components.front().source_name==unsaved.name&&
                    authoritative.open_part(model_id)->session.document().name==unsaved.name,
                "Loaded source cache overrode an open authoritative Part");

            const auto race_part=directory/"source-cache-race.prtz";
            model.save(race_part,boundaries);
            auto race_group=stored_group;race_group.document_id=assembly::AssemblyDocument::create_default().document_id;
            race_group.components.front().source_path=race_part;
            const auto race_assembly=directory/"source-cache-race.asmz";race_group.save(race_assembly);
            auto pending=read_native_document(race_assembly);
            auto newer=model;newer.name="Newer saved source";
            newer.save(race_part,boundaries);
            fs::last_write_time(race_part,fs::last_write_time(race_part)+std::chrono::seconds(2));
            Workspace raced;
            const auto race_id=insert_native_document(raced,std::move(pending));
            require(!raced.open_cached_part_source(race_part,model_id),
                "Changed source file was adopted from a stale background read");
            raced.refresh_source_geometry();
            require(raced.open_assembly(race_id)->session.document().components.front().source_name==newer.name,
                "First display ignored the source changed during background loading");
            std::cout<<"Native Assembly hydration handoff, first refresh, source promotion and changed-source guards passed\n";
        }
        verify_many_source_handoff(directory,model,boundaries);
        verify_nested_hydration_handoff(directory,model,boundaries);
        auto stored_drawing=drawing::DrawingDocument::create_default();stored_drawing.source_document_id=model_id;stored_drawing.source_path=model_path;
        stored_drawing.save(directory/"stored.drwz");
        const auto stored_drawing_id=insert_native_document(workspace,read_native_document(directory/"stored.drwz"));
        require(workspace.open_drawing(stored_drawing_id)->document().source_document_id==model_id,"Drawing open lost model reference");
        {
            const auto unicode=directory/fs::path(u8"\u010desk\u00fd adres\u00e1\u0159-\u691c\u67fb");
            const auto unicode_part=unicode/fs::path(u8"solid-\u691c\u67fb.prtz");model.save(unicode_part,boundaries);
            require(bytes(unicode_part)==bytes(model_path),"Unicode cached Part changed native bytes");
            std::vector<kernel::BodyResult> restored_cache;const auto restored=document::PartDocument::load(unicode_part,&restored_cache);
            require(restored.serialized(restored_cache)==model.serialized(boundaries),"Unicode cached Part lost geometry or references");
            auto group=assembly::AssemblyDocument::create_default();
            const auto occurrence=assembly::AssemblyDocument::create_part_occurrence("component",model_id,unicode_part,boundaries.back());
            group.components={occurrence};const auto unicode_group=unicode/fs::path(u8"assembly-\u691c\u67fb.asmz");group.save(unicode_group);
            const auto reopened=assembly::AssemblyDocument::load(unicode_group);
            require(reopened.components.front().source_path==unicode_part&&reopened.components.front().source_document_id==model_id&&reopened.components.front().occurrence_id==occurrence.occurrence_id,"Unicode Assembly lost its native dependency/occurrence identity");
            auto drawing=drawing::DrawingDocument::create_default();drawing.source_document_id=model_id;drawing.source_path=unicode_part;
            const auto unicode_drawing=unicode/fs::path(u8"drawing-\u691c\u67fb.drwz");drawing.save(unicode_drawing);
            const auto loaded=drawing::DrawingDocument::load(unicode_drawing);
            require(loaded.source_path==unicode_part&&loaded.source_document_id==model_id,"Unicode Drawing lost its native source reference");
        }
        require(fs::canonical(directory).parent_path()==fs::canonical(fs::temp_directory_path()),"Unsafe cleanup path");fs::remove_all(directory);
        std::cout<<"Native read/create, templates, fresh identities, cache, references, collisions and failures passed without QApplication\n";return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
