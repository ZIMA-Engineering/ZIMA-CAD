#include <zima/workspace/assembly_fem_operations.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <iostream>
#include <stdexcept>

using namespace zima;
namespace {
void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
template<class F>void rejected(F action){bool failed=false;try{action();}catch(const std::invalid_argument&){failed=true;}check(failed,"Stale or invalid FEM transaction accepted");}
void run() {
    workspace::Workspace live;auto doc=assembly::AssemblyDocument::create_default();const auto id=doc.document_id;live.add_assembly(doc);
    const auto calculations=kernel::body_calculation_count.load();
    auto edit=workspace::prepare_assembly_fem_edit(live,id);
    assembly::FemStudy pending;pending.id=edit.study_id;pending.name="Whole Part analysis";
    pending.sources={{assembly::InstancePath{{"part"}}.encoded(),"part-source",{}}};
    const auto revision=live.open_assembly(id)->session.revision();
    // Discarding a private draft is Cancel; no session publication occurred.
    check(live.open_assembly(id)->session.document().fem_studies.empty()&&!live.open_assembly(id)->session.can_undo(),"Preparing study mutated the session");
    check(workspace::commit_assembly_fem(live,edit,pending),"Creation did not commit");
    auto& session=live.open_assembly(id)->session;
    const auto created=session.revision();check(created!=revision,"Creation has no Undo revision");
    edit=workspace::prepare_assembly_fem_edit(live,id,pending.id);
    check(!workspace::commit_assembly_fem(live,edit,pending)&&session.revision()==created,"Unchanged OK created a transaction");
    auto changed=pending;changed.mesh.maximum_size_mm=2;
    check(workspace::commit_assembly_fem(live,edit,changed),"Changed study was not committed");
    check(session.undo()&&session.document().fem_studies[0]==pending,"Changed study Undo failed");
    check(session.redo()&&session.document().fem_studies[0]==changed,"Changed study Redo failed");
    rejected([&]{static_cast<void>(workspace::commit_assembly_fem(live,edit,pending));});
    edit=workspace::prepare_assembly_fem_edit(live,id,pending.id);const auto before=session.revision();
    auto invalid=changed;invalid.sources.clear();rejected([&]{static_cast<void>(workspace::commit_assembly_fem(live,edit,invalid));});
    check(session.revision()==before&&session.document().fem_studies[0]==changed,"Rejected definition changed the live model");
    check(workspace::remove_assembly_fem(live,edit)&&session.document().fem_studies.empty(),"Study deletion failed");
    check(session.undo()&&session.document().fem_studies[0]==changed,"Study deletion Undo failed");
    const auto stale=workspace::prepare_assembly_fem_edit(live,id,pending.id);
    auto saved=session.document();check(live.remove(id),"Could not close test Assembly");live.add_assembly(saved);
    rejected([&]{static_cast<void>(workspace::commit_assembly_fem(live,stale,changed));});
    check(kernel::body_calculation_count.load()==calculations,"Metadata transaction recalculated CAD");
}
}
int main(){try{run();std::cout<<"Assembly FEM operations: private drafts, unchanged OK, Undo/Redo, deletion, stale/reopened guards and no CAD calculation passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
