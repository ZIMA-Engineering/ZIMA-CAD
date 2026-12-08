#pragma once
#include <zima/assembly/mechanism_readiness.hpp>
#include <zima/assembly/planar_motion.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace zima::test {
template<class Motion>
void progressive_mechanism_contract(const assembly::AssemblyDocument& complete,
                                    const std::filesystem::path& directory) {
    const auto check=[](bool pass,const char* text){if(!pass)throw std::runtime_error(text);};
    const auto calculations=kernel::body_calculation_count.load();
    for(int stage=0;stage<4;++stage) {
        auto draft=complete;auto& definition=draft.mechanisms.front();
        definition.driven_joint_id.clear();
        if(stage<3) {
            definition.joints.clear();definition.branches.clear();definition.couplings.clear();definition.flexibility.clear();
            definition.released_placement_references.clear();
            if(stage<2)definition.components.resize(stage);
            else for(auto& member:definition.components){member.grounded=false;member.release_grounding=false;}
        }
        draft.validate_mechanisms();
        check(assembly::mechanism_has_motion_inputs(definition)==(stage==3),"Manual motion readiness incorrectly depends on an authored motor");
        const auto initial=draft.serialized();
        const auto file=directory/("progressive-"+std::to_string(stage)+".asmz");draft.save(file);
        auto reopened=assembly::AssemblyDocument::load(file,{},false);
        check(reopened.serialized()==initial,"Partial mechanism did not survive native save/reopen");
        assembly::AssemblySession session(reopened);const auto revision=session.revision();bool rejected=false;
        try {
            Motion motion(session,definition.id);
            const auto nominal=motion.poses();
            check(motion.move_to(session,motion.coordinate(motion.definition().driven_joint)+.01).valid()&&motion.poses()!=nominal,
                "A mechanism without a motor did not move");
            motion.reset();check(motion.poses()==nominal,"Manual motion without a motor did not reset exactly");
        }
        catch(const assembly::MotionPreparationError& error){rejected=error.issue==assembly::MotionPreparationIssue::InvalidDefinition;}
        check(rejected==(stage<3)&&session.document().serialized()==initial&&session.revision()==revision&&!session.can_undo(),"Preparation changed the native definition or mishandled a mechanism without a motor");
        session.commit(complete);
        {Motion motion(session,definition.id);check(motion.source_current(session),"Completing a draft did not prepare motion");}
        check(session.undo()&&session.document().serialized()==initial,"Undo did not restore partial mechanism");
        check(session.redo()&&session.document().serialized()==complete.serialized(),"Redo did not restore complete mechanism");
    }
    auto alongside=complete;auto partial=complete.mechanisms.front();partial.id=kernel::make_stable_id();partial.name="Unfinished independent definition";
    partial.components.clear();partial.joints.clear();partial.driven_joint_id.clear();partial.branches.clear();
    partial.released_placement_references.clear();partial.couplings.clear();partial.flexibility.clear();
    alongside.mechanisms.push_back(partial);
    assembly::AssemblySession session(alongside);Motion motion(session,complete.mechanisms.front().id);
    check(motion.source_current(session),"An unrelated unfinished definition blocks a complete mechanism");
    auto broken=complete;broken.mechanisms.front().driven_joint_id="missing-joint";bool rejected=false;
    try {broken.validate_mechanisms();}catch(const std::exception&){rejected=true;}
    check(rejected,"Partial authoring accepted a dangling driven joint identity");
    check(kernel::body_calculation_count.load()==calculations,"Progressive definition authoring calculated material");
}
}
