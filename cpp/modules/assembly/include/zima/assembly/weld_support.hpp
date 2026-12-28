#pragma once

#include <zima/assembly/assembly_document.hpp>
#include <algorithm>

namespace zima::assembly {

// The suffix identifies one generated copy, followed by its immediate
// source when the pattern has multiple seeds. Never descend into a real
// subassembly, whose internal components have a different editing owner.
inline const OccurrenceSnapshot* weld_pattern_member(const PartOccurrence& part,const std::string& suffix) {
    if(suffix.empty()||part.source_kind!=ComponentSourceKind::Pattern||
       !part.derived_copy||!part.derived_copy->pattern||!part.derived_copy->reference_valid)return nullptr;
    const auto path=InstancePath::decode(suffix);
    const auto& ids=part.derived_copy->source_ids;
    if(ids.empty()||path.occurrence_ids.size()!=(ids.size()>1?2:1))return nullptr;
    const auto* children=&part.nested_snapshot;
    const OccurrenceSnapshot* found=nullptr;
    for(const auto& id:path.occurrence_ids) {
        const auto row=std::ranges::find(*children,id,&OccurrenceSnapshot::occurrence_id);
        if(row==children->end()||row->manually_suppressed||row->dependency_suppressed||
           row->source_missing||!row->placement_valid)return nullptr;
        found=&*row;
        children=&found->children;
    }
    return found&&found->source_kind==ComponentSourceKind::Part?found:nullptr;
}
inline const PartOccurrence* weld_source(const AssemblyDocument& doc,const PartOccurrence& part,
                                         const std::string& suffix) {
    if(suffix.empty())return part.source_kind==ComponentSourceKind::Part?&part:nullptr;
    const auto* member=weld_pattern_member(part,suffix);
    if(!member)return nullptr;
    const auto& ids=part.derived_copy->source_ids;
    const auto& id=ids.size()==1?ids.front():member->occurrence_id;
    if(std::ranges::find(ids,id)==ids.end())return nullptr;
    const auto* seed=doc.find_occurrence(id);
    return seed&&seed->source_kind==ComponentSourceKind::Part&&seed->source_document_id==member->source_document_id&&
           !seed->suppressed&&!seed->source_missing&&seed->placement_valid&&!is_skeleton(*seed)?seed:nullptr;
}
inline bool weld_support_current(const PartOccurrence& part,const WeldFace& ref) {
    if(ref.pattern_path.empty())
        return part.source_kind==ComponentSourceKind::Part&&part.source_document_id==ref.document;
    const auto* member=weld_pattern_member(part,ref.pattern_path);
    return member&&member->source_document_id==ref.document;
}

} // namespace zima::assembly
