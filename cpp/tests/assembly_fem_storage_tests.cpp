#include <zima/assembly/assembly_session.hpp>
#include <zima/assembly/assembly_format_conversion.hpp>
#include <zima/document/metadata.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejected(F action){bool failed=false;try{action();}catch(const std::exception&){failed=true;}check(failed,"Malformed study storage accepted");}
std::string bytes(const std::filesystem::path& path){std::ifstream input(path,std::ios::binary);check(bool(input),"Fixture missing");return {std::istreambuf_iterator<char>(input),{}};}
assembly::FemStudy study() {
    assembly::FemStudy s;s.name="Unresolved nested study";
    const auto first=assembly::InstancePath{{"left","part"}}.encoded(),second=assembly::InstancePath{{"right","part"}}.encoded();
    s.sources={{first,"part-source",{}},{second,"part-source","body-a"}};
    auto a=s.sources.front();a.body_id="body-b";const auto b=s.sources.back();
    document::FemCondition fixed;fixed.id="support";fixed.name="Last valid support";
    fixed.placement.x=12;fixed.placement.y=-4;fixed.placement.z=8;fixed.placement.reference_valid=false;
    fixed.region=document::FemRegionKind::Surface;fixed.references={{"authored-face","native-side",first}};
    fixed.placement.references={{first,"authored-face","native-side",-0.,false}};
    s.conditions.push_back({fixed,{a}});s.connections.push_back({"bond","Authored bond",a,b});return s;
}
void run() {
    const auto calculations=kernel::body_calculation_count.load();
    const auto baseline=std::filesystem::path(__FILE__).parent_path()/"fixtures/native-v9/START_ASSEMBLY_mm.asmz";
    const auto original=bytes(baseline);
    auto document=assembly::AssemblyDocument::load(baseline,{},false);
    check(document.fem_studies.empty(),"Old format invented a study");
    check(bytes(baseline)==original,"Read-time conversion rewrote the v9 fixture");
    const auto empty=document.serialized();
    check(empty.at("format_version")==85&&empty.at("fem_studies").is_array(),"Missing current study extension");
    for(int version=56;version<=85;++version){
        check(assembly::AssemblyFormatConversion::payload_version(std::to_string(version-14))==version,
            "Missing Assembly format transition");
        auto prior=empty;prior["format_version"]=version;
        if(version<58)prior.erase("fem_studies");
        if(version<65)prior.erase("sketch_truss");
        if(version<66)prior.erase("welds");
        check(assembly::AssemblyDocument::from_serialized(prior).serialized()==empty,"Template conversion changed a property");
    }
    auto framed=document;
    assembly::FramePosition position;
    position.sketch="layout";position.segment="beam";position.occurrence="member";
    position.first_point="start";position.last_point="end";position.last={400,0,0};
    position.section="SHS 40×40×3";position.width=40.;position.height=40.;position.reach={200.,200.};
    framed.frames.push_back({"structure",{"layout"},{position},{}});
    auto cached=framed.serialized();cached["format_version"]=79;
    check(!cached["frames"][0]["positions"][0].contains("height_offset_mm"),"Zero offset should be optional");
    auto previous_frame=assembly::AssemblyDocument::from_serialized(cached);
    check(previous_frame.frames==framed.frames,"79 -> 80 changed a frame");
    cached["frames"][0]["positions"][0]["height_offset_mm"]=12.5;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(cached);});
    cached["format_version"]=80;
    const auto elevated=assembly::AssemblyDocument::from_serialized(cached);
    cached["format_version"]=84;
    check(assembly::AssemblyDocument::from_serialized(cached).frames==elevated.frames,"84 -> 85 introduced a stock joint");
    cached["format_version"]=85;
    check(elevated.frames[0].positions[0].height_offset_mm==12.5&&elevated.serialized()==cached,"80 lost the height");
    auto divided=elevated;
    divided.frames[0].division=assembly::FrameDivision{true,divided.frames[0].positions};
    auto data=divided.serialized();
    check(assembly::AssemblyDocument::from_serialized(data).frames==divided.frames,"Division settings lost");
    data["format_version"]=84;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(data);});
    data["format_version"]=85;
    data["frames"][0]["division"]["runs"][0]["occurrence"]="unrelated";
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(data);});
    auto failed=cached;failed["frames"][0]["unresolved"]=true;
    check(assembly::AssemblyDocument::from_serialized(failed).serialized()==failed,"81 lost an unresolved frame");
    failed["format_version"]=81;
    check(assembly::AssemblyDocument::from_serialized(failed).frames.front().unresolved,"81 lost the failed frame");
    auto rolled=elevated;
    auto& p=rolled.frames.front().positions.front();
    p.roll_degrees=-33.;p.profile_gap_mm={0.,1.25};
    auto copy=p;copy.segment="other";copy.master=p.occurrence;copy.occurrence="clone";copy.copy_orientation=4;
    rolled.frames.front().positions.push_back(copy);
    auto current=rolled.serialized();
    check(assembly::AssemblyDocument::from_serialized(current).frames==rolled.frames,"Frame settings changed on reopen");
    current["format_version"]=81;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(current);});
    current["format_version"]=82;
    const auto legacy=assembly::AssemblyDocument::from_serialized(current);
    check(legacy.frame_copy_sources.empty()&&legacy.serialized()==rolled.serialized(),"Legacy copy acquired a frame source");
    auto forged=current;forged["frame_copy_sources"]={{"copy",{"frame"}}};
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(forged);});
    forged["format_version"]=83;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(forged);});
    current["frames"][0]["positions"][0]["last_profile_gap_mm"]=-1.;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(current);});
    failed["format_version"]=80;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(failed);});
    auto curved=cached;
    auto& rail=curved["frames"][0]["positions"][0];
    rail["arc"]={{"center",{200.,0.,0.}},{"normal",{0.,0.,1.}},{"sweep",std::acos(-1.)}};
    auto previous_arc=curved;previous_arc["format_version"]=80;
    check(assembly::AssemblyDocument::from_serialized(previous_arc).serialized()==curved,"80 lost a circular path");
    rail.erase("height_offset_mm");curved["format_version"]=79;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(curved);});
    curved["format_version"]=80;rail["arc"]["sweep"]=1.;
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(curved);});
    rail["arc"]["normal"]={0.,0.,0.};
    rejected([&]{(void)assembly::AssemblyDocument::from_serialized(curved);});
    auto old=empty;old["format_version"]=56;old.erase("fem_studies");old.erase("sketch_truss");old.erase("welds");
    const auto converted=assembly::AssemblyDocument::from_serialized(old).serialized();
    check(converted==empty,"Legacy conversion changed authored assembly definitions");
    rejected([&]{auto bad=old;bad["fem_studies"]=nlohmann::json::array();static_cast<void>(assembly::AssemblyDocument::from_serialized(bad));});
    rejected([&]{auto bad=empty;bad.erase("fem_studies");static_cast<void>(assembly::AssemblyDocument::from_serialized(bad));});
    rejected([&]{auto bad=empty;bad["fem_studies"]=nlohmann::json::object();static_cast<void>(assembly::AssemblyDocument::from_serialized(bad));});
    assembly::AssemblySession session(document);auto pending=document;auto value=study();pending.fem_studies.push_back(value);
    auto previous=pending.serialized();previous["fem_studies"][0].erase("welds");previous["format_version"]=58;previous.erase("sketch_truss");previous.erase("welds");
    check(assembly::AssemblyDocument::from_serialized(previous).serialized()==pending.serialized(),"Legacy FEM conversion lost study data");
    auto v52=pending.serialized();v52["format_version"]=66;
    rejected([&]{static_cast<void>(assembly::AssemblyDocument::from_serialized(v52));});
    v52["fem_studies"][0].erase("welds");
    check(assembly::AssemblyDocument::from_serialized(v52).serialized()==pending.serialized(),"Legacy study acquired a weld");
    pending.fem_studies.front().welds.push_back({"missing-deposit","S235JR",210000,.3});
    auto v53=pending.serialized();v53["format_version"]=67;
    rejected([&]{static_cast<void>(assembly::AssemblyDocument::from_serialized(v53));});
    v53["fem_studies"][0]["welds"][0].erase("spot");
    check(assembly::AssemblyDocument::from_serialized(v53).serialized()==pending.serialized(),"Legacy weld study changed");
    pending.fem_studies.front().welds.push_back({"spot-row","",0,0,true});
    value=pending.fem_studies.front();
    check(document.cfd_studies.empty(),"Legacy conversion invented a CFD study");
    pending.cfd_studies.push_back({"wind","Tunnel","tunnel","occurrence|body",{{"tunnelLength","1600"}}});
    session.commit(pending);const auto revision=session.revision();
    check(session.document().fem_studies==pending.fem_studies,"Study commit lost references");
    check(session.undo()&&session.document().cfd_studies.empty()&&session.document().fem_studies.empty(),"Study Undo failed");
    check(session.redo()&&session.document().cfd_studies==pending.cfd_studies&&session.document().fem_studies==pending.fem_studies,"Study Redo failed");
    rejected([&]{auto bad=session.document();bad.fem_studies.push_back(value);session.commit(std::move(bad));});
    check(session.revision()==revision&&session.document().fem_studies==pending.fem_studies,"Rejected edit changed the session");
    const auto file=std::filesystem::current_path()/"assembly-fem-roundtrip.asmz";
    // The retained Toyota 42/56 interchange copy stores its root directly.
    // Reproduce that envelope with the v9 fixture and reject mismatched data.
    const auto direct=[&](int version) {
        auto body=empty;body["format_version"]=version;body.erase("fem_studies");body.erase("sketch_truss");body.erase("welds");
        auto text=original;const auto start=text.find("param.cpp_assembly=")+std::string("param.cpp_assembly=").size();
        text.replace(start,text.find_first_of("\r\n",start)-start,body.dump());
        std::ofstream out(file,std::ios::binary);out<<text;
    };
    direct(56);
    check(assembly::AssemblyDocument::load(file,{},false).serialized()==empty,"Direct v9 Assembly read failed");
    direct(57);rejected([&]{static_cast<void>(assembly::AssemblyDocument::load(file,{},false));});
    session.document().save(file);
    const auto reopened=assembly::AssemblyDocument::load(file,{},false);
    check(reopened.cfd_studies==pending.cfd_studies,"Assembly CFD roundtrip lost sources or settings");
    check(reopened.fem_studies==pending.fem_studies,"Native reopen changed study/condition/bond identity or retained frame");
    check(document::read_native_user_parameters(file)==document::read_native_user_parameters(baseline),"Metadata reader rejected or changed the new Assembly format");
    check(bytes(baseline)==original,"Roundtrip modified the legacy fixture");
    check(kernel::body_calculation_count.load()==calculations,"Study persistence recalculated CAD");
}
}
int main(int argc,char** argv){try{
    if(argc==3) {
        const auto source=std::filesystem::u8path(argv[1]),output=std::filesystem::u8path(argv[2]);
        check(std::filesystem::absolute(source).lexically_normal()!=std::filesystem::absolute(output).lexically_normal(),"Conversion must use an isolated output");
        check(!std::filesystem::exists(output),"Conversion output already exists");
        const auto original=bytes(source);const auto calls=kernel::body_calculation_count.load();
        const auto doc=assembly::AssemblyDocument::load(source);const auto before=doc.serialized();
        assembly::AssemblySession test(doc);
        auto edited=doc;edited.fem_studies.push_back(study());
        test.commit(edited);
        check(test.undo()&&test.document().serialized()==before,"Conversion lost a dependency on Undo");
        check(test.redo()&&test.document().serialized()==edited.serialized(),"Converted document changed on Redo");
        doc.save(output);const auto reopened=assembly::AssemblyDocument::load(output);
        check(reopened.serialized()==before,"Native Assembly conversion changed definitions, geometry or references");
        check(bytes(source)==original,"Assembly conversion changed the input file");
        check(kernel::body_calculation_count.load()==calls,"Assembly format conversion recalculated geometry");
        std::cout<<"Native Assembly conversion: exact serialized readback, original bytes retained, no geometry calculation; components="<<doc.components.size()<<"\n";
    }else run();
    std::cout<<"Assembly FEM storage: v9 conversion, native roundtrip, retained references/frames, Undo/Redo and atomic validation passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
