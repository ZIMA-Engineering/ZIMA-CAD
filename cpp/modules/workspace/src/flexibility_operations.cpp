#include <zima/workspace/flexibility_operations.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/document/body_flexibility.hpp>
#include <algorithm>

namespace zima::workspace {
namespace {
constexpr auto failure="Flexibility could not be prepared. Check the Body, attachments, regions and limits.";
void prepare(const document::DocumentSession& session,document::BodyFlexibilityDefinition& next) {
    try {
        document::PreparedBodyFlexibility prepared(session,next);
        next.last_frame=prepared.definition().frame;next.nominal_length=prepared.definition().length;
    }catch(const std::bad_alloc&){throw;}
    catch(const std::exception&){throw std::runtime_error(failure);}
}
}
bool commit_flexibility(Workspace& workspace,const std::string& id,document::BodyFlexibilityDefinition value) {
    auto* part=workspace.open_part(id);if(!part)throw std::invalid_argument("Flexibility requires an open Part");
    auto& session=part->session;const auto& source=session.document();
    const auto existing=std::ranges::find(source.flexibility,value.id,&document::BodyFlexibilityDefinition::id);
    if(existing!=source.flexibility.end()&&*existing==value&&!source.reference_errors.contains(value.id))return false;
    if(value.nominal_length==0) {
        const auto frame=document::resolve_body_flexibility_frame(session,value);
        value.last_frame=frame.frame;value.nominal_length=frame.length;
    }
    auto next=source;const auto found=std::ranges::find(next.flexibility,value.id,&document::BodyFlexibilityDefinition::id);
    const auto index=std::size_t(found-next.flexibility.begin());
    if(found==next.flexibility.end())next.flexibility.push_back(value);else *found=value;
    document::validate_flexibility_definitions(next.flexibility);
    const auto validate=[&](auto& candidate){prepare(session,candidate);};
    std::string error;
    if(auto* attempt=ModelingConfirmationAttempt::current();attempt&&attempt->applies(source))
        error=attempt->validate_flexibility(value,validate);
    else validate(value);
    next.flexibility[index]=std::move(value);
    if(error.empty())next.reference_errors.erase(next.flexibility[index].id);
    else next.reference_errors[next.flexibility[index].id]=std::move(error);
    if(next.flexibility==source.flexibility&&next.reference_errors==source.reference_errors)return false;
    if(commit_family_part_metadata(workspace,id,next))return true;
    session.commit_metadata(std::move(next));return true;
}
void refresh_flexibility_definitions(document::PartDocument& part,const std::vector<kernel::BodyResult>& calculated) {
    if(part.flexibility.empty())return;
    const document::DocumentSession input(part,calculated);
    for(auto& definition:part.flexibility) {
        try {prepare(input,definition);part.reference_errors.erase(definition.id);}
        catch(const std::bad_alloc&){throw;}
        catch(const std::exception& error){part.reference_errors[definition.id]=error.what();}
    }
}
}
