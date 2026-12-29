#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <stdexcept>

namespace zima::workspace {
namespace {
thread_local ModelingConfirmationAttempt* active_attempt{};

nlohmann::json source_generations(const Workspace& workspace) {
    auto result=nlohmann::json::array();
    for(const auto& state:workspace.documents())std::visit([&](const auto& current) {
        if constexpr(requires { current.session; })
            result.push_back({current.session.document().document_id,
                current.session.revision(),current.session.data_generation(),
                reinterpret_cast<std::uintptr_t>(current.runtime_identity.get())});
    },state);
    result.push_back(workspace.active_occurrence_path());
    return result;
}

std::set<std::string> changed_owners(const document::PartDocument& before,
        const document::PartDocument& candidate) {
    std::set<std::string> owners;
    for(const auto& feature:candidate.history) {
        const auto* old=before.find_container(feature.id);
        if(!old||*old!=feature)owners.insert(feature.id);
    }
    for(const auto& sketch:candidate.sketches) {
        const auto old=std::ranges::find(before.sketches,sketch.id,&sketcher::Sketch::id);
        if(old==before.sketches.end()||old->serialized()!=sketch.serialized())
            owners.insert(sketch.owner_container_id);
    }
    for(const auto& body:candidate.body_history.bodies())if(body.derived_copy) {
        const auto* old=before.body_history.find(body.scope.id);
        if(!old||old->derived_copy!=body.derived_copy||old->scope.placement!=body.scope.placement)
            owners.insert(body.scope.id);
    }
    return owners;
}
}

struct ModelingConfirmation::Pending {
    nlohmann::json input;
    nlohmann::json sources;
    document::PartDocument result;
    std::vector<kernel::BodyResult> calculated;
    std::set<std::string> failed_owners;
    std::string message;
    std::optional<assembly::AssemblyDocument> assembly_result;
    std::optional<document::FemCondition> fem_result;
    std::optional<document::BodyFlexibilityDefinition> flexibility_result;
    std::optional<assembly::FrameDefinition> frame;
    std::optional<assembly::ComponentSet> set;
};
ModelingConfirmation::ModelingConfirmation()=default;
ModelingConfirmation::~ModelingConfirmation()=default;
void ModelingConfirmation::clear() { pending_.reset(); }
const std::string& ModelingConfirmation::failure() const {
    static const std::string empty;
    return pending_?pending_->message:empty;
}
ModelingConfirmationAttempt::ModelingConfirmationAttempt(ModelingConfirmation& confirmation,
        const Workspace& workspace,const std::string& id)
    :confirmation_(confirmation),workspace_(workspace),document_id_(id),previous_(active_attempt) {
    active_attempt=this;
}
ModelingConfirmationAttempt::~ModelingConfirmationAttempt() { active_attempt=previous_; }
ModelingConfirmationAttempt* ModelingConfirmationAttempt::current() { return active_attempt; }
bool ModelingConfirmationAttempt::applies(const document::PartDocument& part) const {
    return part.document_id==document_id_&&workspace_.open_part(document_id_);
}
bool ModelingConfirmationAttempt::applies(const assembly::AssemblyDocument& assembly) const {
    return assembly.document_id==document_id_&&workspace_.open_assembly(document_id_);
}
bool ModelingConfirmationAttempt::accepted(const std::string& owner) const {
    return owner.empty()?!accepted_owners_.empty():accepted_owners_.contains(owner);
}
bool confirmed_unresolved_modeling_definition(const std::string& owner) {
    return active_attempt&&active_attempt->accepted(owner);
}
void ModelingConfirmationAttempt::validate_set(const assembly::ComponentSet& set,
        const std::function<void()>& calculate) {
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->set==set&&pending->sources==sources) {
        accepted_owners_.insert(set.id);
        return;
    }
    confirmation_.clear();
    try { calculate(); }
    catch(const std::runtime_error& error) {
        pending=std::make_unique<ModelingConfirmation::Pending>();
        pending->set=set;pending->sources=std::move(sources);
        pending->message=error.what();failed_=true;
        throw;
    }
}
void ModelingConfirmationAttempt::validate_frame(const assembly::FrameDefinition& frame,
        const std::function<void()>& calculate) {
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->frame==frame&&pending->sources==sources) {
        accepted_owners_.insert(frame.id);
        return;
    }
    confirmation_.clear();
    try { calculate(); }
    catch(const std::runtime_error& error) {
        pending=std::make_unique<ModelingConfirmation::Pending>();
        pending->frame=frame;pending->sources=std::move(sources);
        pending->message=error.what();failed_=true;
        throw;
    }
}

void ModelingConfirmationAttempt::validate(document::FemCondition& candidate,
        const std::string& body_id,const FemValidation& validate,document::FemReferenceScope scope) {
    nlohmann::json condition;document::to_json(condition,candidate,scope);
    const nlohmann::json input={{"document",document_id_},{"body",body_id},{"scope",int(scope)},{"condition",std::move(condition)}};
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->fem_result&&pending->input==input&&pending->sources==sources) {
        candidate=*pending->fem_result;accepted_owners_=pending->failed_owners;return;
    }
    confirmation_.clear();
    try {validate(candidate);}
    catch(const std::exception& error) {
        if(dynamic_cast<const std::bad_alloc*>(&error))throw;
        candidate.calculation_error=error.what();
        pending=std::make_unique<ModelingConfirmation::Pending>();
        pending->input=input;pending->sources=std::move(sources);pending->fem_result=candidate;
        pending->failed_owners.insert(candidate.id);pending->message=error.what();failed_=true;
        throw;
    }
}
std::string ModelingConfirmationAttempt::validate_flexibility(document::BodyFlexibilityDefinition& candidate,
        const std::function<void(document::BodyFlexibilityDefinition&)>& validate) {
    // Structural validation precedes acknowledgement, including on retry.
    const nlohmann::json input={{"document",document_id_},{"flexibility",document::flexibility_definitions_json({candidate})}};
    auto sources=source_generations(workspace_);auto& pending=confirmation_.pending_;
    if(pending&&pending->flexibility_result&&pending->input==input&&pending->sources==sources) {
        candidate=*pending->flexibility_result;accepted_owners_=pending->failed_owners;return pending->message;
    }
    confirmation_.clear();
    try {validate(candidate);}
    catch(const std::exception& error) {
        if(dynamic_cast<const std::bad_alloc*>(&error))throw;
        pending=std::make_unique<ModelingConfirmation::Pending>();
        pending->input=input;pending->sources=std::move(sources);pending->flexibility_result=candidate;
        pending->failed_owners.insert(candidate.id);pending->message=error.what();failed_=true;throw;
    }
    return {};
}
void ModelingConfirmationAttempt::validate_component_placement(
        assembly::AssemblyDocument& candidate,const std::string& owner,
        const std::function<void(assembly::AssemblyDocument&)>& validate) {
    const nlohmann::json input={{"component_placement",owner},{"document",candidate.serialized()}};
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->assembly_result&&pending->input==input&&pending->sources==sources) {
        candidate=*pending->assembly_result;accepted_owners_=pending->failed_owners;return;
    }
    confirmation_.clear();
    try {validate(candidate);}
    catch(const std::exception& error) {
        if(dynamic_cast<const std::bad_alloc*>(&error))throw;
        const auto& before=workspace_.open_assembly(document_id_)->session.document();
        for(auto& component:candidate.components)
            if(const auto* old=before.find_occurrence(component.occurrence_id))
                component.placement=old->placement;
        candidate.find_occurrence(owner)->placement_valid=false;
        pending=std::make_unique<ModelingConfirmation::Pending>();
        pending->input=input;pending->sources=std::move(sources);pending->assembly_result=candidate;
        pending->failed_owners.insert(owner);pending->message=error.what();failed_=true;
        throw;
    }
}
std::vector<kernel::BodyResult> ModelingConfirmationAttempt::calculate(
        document::PartDocument& candidate,const PartCalculationPolicy& policy,
        const Calculation& calculate,const Calculation& recover_calculation) {
    // Nested settling and worker-thread calculations must not acknowledge an
    // intermediate result. The owner-thread outer call owns the attempt.
    struct Restore {
        ModelingConfirmationAttempt* previous=active_attempt;
        Restore(){active_attempt=nullptr;}
        ~Restore(){active_attempt=previous;}
    } restore;
    auto input=candidate.serialized();
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->input==input&&pending->sources==sources) {
        candidate=pending->result;
        accepted_owners_=pending->failed_owners;
        return pending->calculated;
    }
    confirmation_.clear();
    const auto* state=workspace_.open_part(document_id_);
    const auto changed=changed_owners(state->session.document(),candidate);
    auto recover=policy;recover.reject_errors=false;
    std::vector<kernel::BodyResult> calculated;
    try {calculated=calculate(candidate,recover);}
    catch(const PartReferenceConvergenceError& error) {
        if(!recover_calculation||changed.empty())throw;
        // No settling iterate is a valid result. Keep the authored draft and
        // its last valid frames; calculate only the input material, with the
        // pending owners represented by ordinary failed-input operations.
        candidate=document::PartDocument::from_serialized(input);
        for(const auto& owner:changed)candidate.reference_errors[owner]=error.what();
        calculated=recover_calculation(candidate,recover);
    }
    if(calculated.empty())return calculated;
    std::set<std::string> failures;std::string message;
    for(const auto& [owner,error]:calculated.back().calculation_errors) {
        if(!changed.contains(owner))continue;
        // Moving an unchanged, explicitly accepted invalid STEP does not create
        // a new modeling failure. Keep the warning and unavailable properties,
        // while ordinary new errors still require the two-step confirmation.
        const auto* old=state->session.document().find_container(owner);
        const auto* edited=candidate.find_container(owner);
        const auto& previous=state->session.calculated_boundaries();
        if(old&&edited&&old->feature_kind==document::FeatureKind::ImportedStep&&
                old->imported_step.allow_invalid_geometry&&old->imported_step==edited->imported_step&&
                old->combine_mode==edited->combine_mode&&edited->placement.reference_valid&&
                error=="Invalid STEP geometry was imported by request. Some faces may not be displayed; physical properties are unavailable."&&
                !previous.empty()&&previous.back().invalid_imported_geometry&&
                previous.back().calculation_errors.contains(owner)&&previous.back().calculation_errors.at(owner)==error)
            continue;
        failures.insert(owner);if(message.empty())message=error;
    }
    if(failures.empty())return calculated;
    pending=std::make_unique<ModelingConfirmation::Pending>(ModelingConfirmation::Pending{
        std::move(input),std::move(sources),candidate,std::move(calculated),std::move(failures),message});
    failed_=true;
    throw std::runtime_error(message);
}

void ModelingConfirmationAttempt::calculate(assembly::AssemblyDocument& candidate,
        const AssemblyCalculation& calculate) {
    struct Restore {
        ModelingConfirmationAttempt* previous=active_attempt;
        Restore(){active_attempt=nullptr;}
        ~Restore(){active_attempt=previous;}
    } restore;
    auto input=candidate.serialized();
    auto sources=source_generations(workspace_);
    auto& pending=confirmation_.pending_;
    if(pending&&pending->assembly_result&&pending->input==input&&pending->sources==sources) {
        candidate=*pending->assembly_result;
        accepted_owners_=pending->failed_owners;
        return;
    }
    confirmation_.clear();
    const auto* state=workspace_.open_assembly(document_id_);
    auto changed=changed_owners(state->session.document().feature_document(),candidate.feature_document());
    for(const auto& component:candidate.components)if(component.derived_copy) {
        const auto* old=state->session.document().find_occurrence(component.occurrence_id);
        if(!old||old->derived_copy!=component.derived_copy||old->copy_placement!=component.copy_placement)
            changed.insert(component.occurrence_id);
    }
    for(const auto& cut:candidate.cuts) {
        const auto* old=state->session.document().find_cut(cut.definition.id);
        if(!old||old->target_occurrence_ids!=cut.target_occurrence_ids)changed.insert(cut.definition.id);
    }
    std::set<std::string> failures;std::string message;
    for(const auto& weld:candidate.welds) {
        const auto& original=state->session.document().welds;
        const auto old=std::ranges::find(original,weld.id,&assembly::Weld::id);
        if(old==original.end()||old->definition!=weld.definition||!old->solid||old->suppressed!=weld.suppressed)
            changed.insert(weld.id);
    }
    try {calculate(candidate,true);}
    catch(const WeldCalculationError& error) {
        for(const auto& weld:candidate.welds)
            if(!weld.calculated()&&!weld.suppressed&&changed.contains(weld.id))failures.insert(weld.id);
        if(failures.empty())throw;
        message=error.what();
    }
    for(const auto& component:candidate.components)
        for(const auto& [owner,error]:component.calculated_source.get().calculation_errors) {
            if(!changed.contains(owner))continue;
            failures.insert(owner);if(message.empty())message=error;
        }
    if(failures.empty())return;
    pending=std::make_unique<ModelingConfirmation::Pending>();
    pending->input=std::move(input);pending->sources=std::move(sources);
    pending->assembly_result=candidate;pending->failed_owners=std::move(failures);
    pending->message=message;failed_=true;
    throw std::runtime_error(message);
}
} // namespace zima::workspace
