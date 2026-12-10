#include "profile_solid_fixture.hpp"
#include <zima/workspace/flexibility_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/mechanism_part_sources.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/document/body_flexibility.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <iostream>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void source_snapshots(workspace::Workspace& live,const std::string& id) {
    auto* opened=live.open_part(id);const auto original=opened->session.document().serialized();
    const auto calculations=kernel::body_calculation_count.load();
    auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Flexible occurrence",id,{},opened->session.calculated_boundaries().back());
    workspace::MechanismPartSources sources(live);const auto& snapshot=sources.get(occurrence);
    check(snapshot.document().serialized()==original&&snapshot.calculated_boundaries().data()==opened->session.calculated_boundaries().data(),
        "Open flexible source was reloaded or its immutable geometry copied");
    check(&sources.get(occurrence)==&snapshot&&sources.current(true),"Repeated flexible occurrence did not reuse native snapshot");
    auto changed=opened->session.document();changed.flexibility[0].name="Unsaved flexible input";opened->session.commit_metadata(changed);
    check(!sources.current()&&snapshot.document().serialized()==original,"Source edit changed or retained a prepared snapshot");
    workspace::MechanismPartSources unsaved(live);
    check(unsaved.get(occurrence).document().flexibility[0].name=="Unsaved flexible input","Open unsaved Part was not authoritative");
    check(opened->session.undo()&&!unsaved.current()&&!sources.current(),"Undo revived a stale flexible snapshot");
    const auto folder=std::filesystem::current_path()/"build/verification/flexible-source-storage-1208";
    std::filesystem::create_directories(folder);const auto path=folder/(id+".prtz");
    opened->session.document().save(path,opened->session.calculated_boundaries());occurrence.source_path=path;
    auto assembly=assembly::AssemblyDocument::create_default();assembly.components={occurrence};assembly.synchronize_history();
    const auto assembly_path=folder/(id+".asmz");assembly.save(assembly_path);
    workspace::Workspace hydrated;static_cast<void>(workspace::insert_native_document(hydrated,workspace::read_native_document(assembly_path)));
    const auto* cached=hydrated.cached_part_source_session(path,id);check(cached,"Hydrated Part source was not retained");
    workspace::MechanismPartSources warm(hydrated);const auto& warm_snapshot=warm.get(occurrence);
    check(warm_snapshot.calculated_boundaries().data()==cached->calculated_boundaries().data(),"Hydrated flexible source was reloaded");
    workspace::Workspace cold;workspace::MechanismPartSources disk(cold);const auto& disk_snapshot=disk.get(occurrence);
    check(disk_snapshot.document().flexibility==opened->session.document().flexibility&&disk.current(true),"Closed native flexible source lost its definition");
    auto disk_edit=disk_snapshot.document();disk_edit.name="Changed closed source";disk_edit.save(path,disk_snapshot.calculated_boundaries());
    check(disk.current()&&!disk.current(true)&&!warm.current(true),"Idle source check did not invalidate a changed native file");
    workspace::MechanismPartSources reopened(cold);static_cast<void>(reopened.get(occurrence));
    cold.add_part(disk_edit,disk_snapshot.calculated_boundaries(),path);
    check(!reopened.current(),"Opening a closed flexible source retained its obsolete authority");
    check(kernel::body_calculation_count.load()==calculations,"Source snapshot preparation calculated material");
}
void flexible_family(workspace::Workspace& live,const kernel::OcctKernel& engine,const std::string& generic) {
    // Both visible limits use ordinary stable Family dimension bindings.
    // Exercise independent variants without modifying this fixture's generic.
    for(bool angular:{false,true}) {
        auto source=live.open_part(generic)->session.document();
        source.flexibility.front().kind=angular?mechanisms::FlexibilityKind::LeafSpring:mechanisms::FlexibilityKind::HelicalSpring;
        workspace::Workspace isolated;isolated.add_part(source,live.open_part(generic)->session.calculated_boundaries());
        const auto definition=isolated.open_part(generic)->session.document().flexibility.front();
        const auto refs=workspace::family_references(isolated,generic);
        document::FamilyTable limits;limits.columns={"Minimum","Maximum"};
        for(bool lower:{true,false}) {
            const auto key=lower?"parameter:flexibility_lower":"parameter:flexibility_upper";
            const auto found=std::ranges::find_if(refs,[&](const auto& r){return r.binding.owner_id==definition.id&&r.binding.semantic_key==key;});
            check(found!=refs.end()&&found->binding.kind=="dimension"&&!found->name.empty(),"Flexible limit missing from Family references");
            limits.bindings[lower?"Minimum":"Maximum"]=found->binding;
        }
        limits.instances={{"Working",{{"Minimum","-12"},{"Maximum","18"}}},{"Alternate",{{"Minimum","-6"},{"Maximum","24"}}}};
        static_cast<void>(workspace::set_family_table(isolated,generic,limits));
        const auto first=workspace::open_family_instance(isolated,engine,generic,"Working",false);
        const auto second=workspace::open_family_instance(isolated,engine,generic,"Alternate",false);
        for(const auto& [id,lower,upper]:std::vector<std::tuple<std::string,double,double>>{{first,-12,18},{second,-6,24}}) {
            const auto& session=isolated.open_part(id)->session;const auto& d=session.document().flexibility.front();
            check(session.document().flexibility.size()==1&&d.id==definition.id&&d.lower==lower&&d.upper==upper,
                "Family limit binding duplicated or lost the single definition");
            document::PreparedBodyFlexibility motion(session,d);
            check(motion.move_to(lower).valid&&motion.move_to(upper).valid,"Family limit motion failed");
        }
        check(isolated.open_part(generic)->session.document().flexibility.front()==definition,"Family limits changed the generic");
        auto invalid=limits;invalid.instances.front().values["Minimum"]="2";
        bool rejected=false;try{workspace::apply_family_variant(source,invalid,invalid.instances.front());}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Family accepted a positive lower bound");
        const auto folder=std::filesystem::path("build/verification/flexibility-family-limits-1209");std::filesystem::create_directories(folder);
        const auto file=folder/(angular?"leaf.prtz":"coil.prtz");
        const auto& owner=isolated.open_part(generic)->session;owner.document().save(file,owner.calculated_boundaries());
        const auto loaded=document::PartDocument::load(file);
        check(document::parse_family_table(loaded.family_table).bindings==limits.bindings,"Native reopen lost flexible dimension bindings");
    }
    const auto original=live.open_part(generic)->session.document().flexibility.front();
    document::FamilyTable table;table.columns={"Spring"};table.bindings["Spring"]={"body",original.body_id,{}};
    table.instances={{"With spring",{{"Spring","yes"}}},{"Without spring",{{"Spring","no"}}}};
    static_cast<void>(workspace::set_family_table(live,generic,table));
    const auto present=workspace::open_family_instance(live,engine,generic,"With spring",false);
    const auto absent=workspace::open_family_instance(live,engine,generic,"Without spring",false);
    const auto missing=live.open_part(absent)->session.document();
    check(missing.flexibility.front().id==original.id&&missing.flexibility.front().input_id==original.input_id&&
        missing.flexibility.front().last_frame==original.last_frame&&missing.reference_errors.contains(original.id),
        "Absent Family Body lost its flexible definition/frame or unresolved state");
    bool rejected=false;try{document::PreparedBodyFlexibility bad(live.open_part(absent)->session,missing.flexibility.front());}
    catch(const document::FlexibilityPreparationError& e){rejected=e.issue==document::FlexibilityPreparationIssue::MissingBody;}
    check(rejected,"Suppressed Family Body was used for motion");
    auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Family flexible input",present,{},live.open_part(present)->session.calculated_boundaries().back());
    workspace::MechanismPartSources snapshots(live);const auto& source=snapshots.get(occurrence);
    document::PreparedBodyFlexibility preview(source,source.document().flexibility.front());check(preview.move_to(12).valid,"Family flexible input did not resolve native attachments");
    const auto calls=kernel::body_calculation_count.load();
    auto edited=live.open_part(present)->session.document().flexibility.front();edited.lower=-5;edited.upper=15;
    check(workspace::commit_flexibility(live,present,edited),"Family flexible input edit was ignored");
    check(!snapshots.current()&&kernel::body_calculation_count.load()==calls,"Family input edit retained a stale preparation or recalculated material");
    check(live.open_part(generic)->session.document().flexibility.front()==original&&
        live.open_part(absent)->session.document().flexibility.front()==missing.flexibility.front()&&
        live.open_part(present)->session.document().flexibility.front().lower==-5,
        "Family flexible input edit leaked into its generic or sibling");
    check(live.open_part(generic)->session.undo(),"Family flexible input edit has no owning Undo");workspace::restore_family_tabs(live,generic);
    check(live.open_part(present)->session.document().flexibility.front().lower==original.lower,"Family input Undo lost its prior limits");
    check(live.open_part(generic)->session.redo(),"Family flexible input Redo failed");workspace::restore_family_tabs(live,generic);
    check(live.open_part(present)->session.document().flexibility.front().upper==15,"Family input Redo lost the changed limit");
    check(live.remove(present),"Family input tab did not close");
    workspace::MechanismPartSources closed(live);const auto& saved_source=closed.get(occurrence);
    check(saved_source.document().flexibility.front().lower==-5,"Closed Family input was not read from its owning native packet");
    table=workspace::family_table(live,generic);table.instances[1].values["Spring"]="yes";
    static_cast<void>(workspace::set_family_table(live,generic,table));
    const auto& repaired=live.open_part(absent)->session;
    check(!repaired.document().reference_errors.contains(original.id)&&repaired.document().flexibility.front().id==original.id,
        "Restored Family Body did not repair its retained flexible identity");
    document::PreparedBodyFlexibility repaired_motion(repaired,repaired.document().flexibility.front());check(repaired_motion.move_to(12).valid,"Restored Family input cannot move");
    const auto path=std::filesystem::current_path()/"build/verification/flexible-source-storage-1208"/(generic+"-family.prtz");
    const auto& parent=live.open_part(generic)->session;parent.document().save(path,parent.calculated_boundaries());
    std::vector<kernel::BodyResult> boundaries;auto reopened=workspace::family_part_source(document::PartDocument::load(path),boundaries,present);
    check(reopened.flexibility.front().lower==-5&&reopened.flexibility.front().upper==15,"Native Family reopen lost closed variant input limits");
    document::DocumentSession restored(reopened,std::move(boundaries));document::PreparedBodyFlexibility motion(restored,reopened.flexibility.front());
    check(motion.move_to(15).valid&&motion.move_to(16).coordinate==15,"Reopened Family input lost its stop");
    std::cout<<"Flexible Family: absent Body retention/repair, per-variant input limits, native source snapshots, closed sibling, owning Undo/Redo and native reopen passed\n";
}
void fixture(bool edit) {
    auto part=document::PartDocument::create_default();const auto body=part.body_history.create_body("Leaf");
    auto box=test::rectangular_feature(part,{100,2,4});part.history.push_back(box);part.insert_history_entry(document::PartHistoryKind::Feature,box.id);
    document::BodyFlexibilityDefinition value;value.name="Leaf";value.body_id=body;value.kind=mechanisms::FlexibilityKind::LeafSpring;
    for(int i=0;i<2;++i) {
        auto point=document::PartDocument::create_construction(document::ConstructionKind::Point);point.origin={i?50.:-50.,0,0};
        part.constructions.push_back(point);part.insert_history_entry(document::PartHistoryKind::Construction,point.id);part.resolve_constructions();
        for(const auto& p:part.construction_viewer_mesh().original_references.points)
            if(p.reference.owner_id==point.container_origin.id)(i?value.moving_point:value.fixed_point)=p.reference;
    }
    for(const auto& plane:part.origin_viewer_mesh().original_references.triangle_references)
        if(plane.semantic_key=="origin:plane:xy"){value.bend_plane=plane;break;}
    value.regions={{box.id,{},mechanisms::FlexibilityRole::Deforming}};value.lower=-40;value.upper=40;
    kernel::OcctKernel engine;const auto calculated=workspace::calculate_part_with_resolved_references(engine,part);
    workspace::Workspace live;live.add_part(part,calculated);live.activate(part.document_id);
    auto& session=live.open_part(part.document_id)->session;
    if(edit){check(workspace::commit_flexibility(live,part.document_id,value),"Initial definition was not created");value=session.document().flexibility.front();}
    value.upper=10000;
    const auto revision=session.revision();const auto before=session.document().serialized();const auto* packet=session.calculated_boundaries().data();
    const auto material_count=kernel::body_calculation_count.load();workspace::ModelingConfirmation confirmation;
    const auto submit=[&](bool fail) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,part.document_id);bool rejected=false;
        try{static_cast<void>(workspace::commit_flexibility(live,part.document_id,value));}catch(const std::exception&){rejected=true;}
        check(rejected==fail&&attempt.failed()==fail,"Wrong flexibility first/second OK result");
    };
    submit(true);check(session.revision()==revision&&session.document().serialized()==before&&session.calculated_boundaries().data()==packet,"First failed OK changed native data");
    value.upper=9000;submit(true); // Changed input invalidates acknowledgement.
    session.update_calculated_boundaries(session.calculated_boundaries());submit(true);
    confirmation.clear();submit(true); // Cancel discards the acknowledgement.
    submit(false);check(session.revision()==revision+1&&session.document().reference_errors.contains(value.id),"Retry failed to save one unresolved transaction");
    check(kernel::body_calculation_count.load()==material_count,"Definition confirmation calculated material");
    const auto unresolved=session.document().flexibility.front();const auto frame=unresolved.last_frame;
    check(unresolved.nominal_length==100&&frame.translation==kernel::Vec3{-50,0,0},"Failure did not preserve the exact attachment frame");
    if(edit)check(frame==value.last_frame,"Edit failure lost the last valid frame");
    const auto folder=std::filesystem::current_path()/"build/verification/flexibility-confirmation-native-1208";
    std::filesystem::create_directories(folder);const auto path=folder/(part.document_id+".prtz");
    session.document().save(path,session.calculated_boundaries());
    const auto reopened=document::PartDocument::load(path);
    check(reopened.flexibility==session.document().flexibility&&reopened.reference_errors==session.document().reference_errors,"Unresolved native reopen lost identity/frame/error");
    auto expected_undo=document::PartDocument::from_serialized(before);
    expected_undo.dimension_identifiers.retain(session.document().dimension_identifiers);
    // Ordinary dimension identifiers remain reserved across Undo, so another
    // definition cannot acquire this spring's Family column numbers.
    check(session.undo()&&session.document().serialized()==expected_undo.serialized(),"Unresolved flexibility Undo failed");
    check(session.redo()&&session.document().flexibility.front()==unresolved,"Unresolved flexibility Redo failed");
    static_cast<void>(workspace::regenerate_part(live,engine,part.document_id));
    check(session.document().reference_errors.contains(value.id)&&session.document().flexibility.front().last_frame==frame,"Regeneration lost unresolved state/frame");
    value=session.document().flexibility.front();value.upper=40;
    confirmation.clear();submit(false);
    check(!session.document().reference_errors.contains(value.id),"Valid repair retained a failure");
    const auto repaired=session.document().serialized();const auto repaired_revision=session.revision();submit(false);
    check(session.revision()==repaired_revision&&session.document().serialized()==repaired,"Unchanged repaired OK created a transaction");
    auto source=session.document();source.constructions.front().suppressed=true;session.commit_metadata(source);
    static_cast<void>(workspace::regenerate_part(live,engine,part.document_id));
    check(session.document().reference_errors.contains(value.id)&&session.document().flexibility.front().last_frame==frame,"Suppressed source did not preserve an unresolved frame");
    source=session.document();source.constructions.front().suppressed=false;session.commit_metadata(source);
    static_cast<void>(workspace::regenerate_part(live,engine,part.document_id));
    check(!session.document().reference_errors.contains(value.id)&&session.document().flexibility.front().last_frame==frame,"Restored source did not repair on explicit regeneration");
    // Count the shared validator directly: a retry must not prepare/refine again.
    confirmation.clear();int attempts=0;
    for(int i=0;i<2;++i) {
        workspace::ModelingConfirmationAttempt attempt(confirmation,live,part.document_id);
        try{const auto error=attempt.validate_flexibility(value,[&](auto&){++attempts;throw std::runtime_error("Expected failure");});check(i==1&&!error.empty(),"Unexpected validation acceptance");}
        catch(const std::exception&){check(i==0&&attempt.failed(),"Unexpected validation rejection");}
    }
    check(attempts==1,"Unchanged retry repeated preparation");
    source_snapshots(live,part.document_id);
    flexible_family(live,engine,part.document_id);
}
}
int main(){try{fixture(false);fixture(true);std::cout<<"Flexibility confirmation: creation/edit, changed draft/source, Cancel, cached retry, retained frame, regeneration/repair, native reopen and Undo/Redo passed\n";return 0;}
catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
