#include <zima/workspace/mechanism_part_sources.hpp>
#include <zima/workspace/family_operations.hpp>
#include <algorithm>

namespace zima::workspace {
const document::DocumentSession& MechanismPartSources::get(const assembly::PartOccurrence& occurrence) {
    if(!current())throw std::runtime_error("Mechanism source changed during preparation");
    if(occurrence.source_kind!=assembly::ComponentSourceKind::Part||occurrence.source_missing||occurrence.derived_copy)
        throw std::invalid_argument("Flexible mechanism source is unavailable");
    if(const auto found=std::ranges::find(sources_,occurrence.source_document_id,&Entry::id);found!=sources_.end())return *found->snapshot;
    Entry entry;entry.id=occurrence.source_document_id;entry.root=entry.id.substr(0,entry.id.find(":family:"));entry.path=occurrence.source_path;
    const auto* opened=live_->open_part(entry.id);
    const auto* authority=opened?opened:live_->open_part(entry.root);
    if(authority){entry.identity=authority->runtime_identity;entry.generation=authority->session.data_generation();}
    if(opened)entry.snapshot=std::make_unique<document::DocumentSession>(opened->session.current_state_copy());
    else {
        if(!authority) {
            if(entry.path.empty()||!std::filesystem::is_regular_file(entry.path))throw std::runtime_error("Missing flexible Part source");
            entry.modified=std::filesystem::last_write_time(entry.path);entry.size=std::filesystem::file_size(entry.path);
        }
        if(const auto* cached=live_->cached_part_source_session(entry.path,entry.id))
            entry.snapshot=std::make_unique<document::DocumentSession>(cached->current_state_copy());
        else {
            std::vector<kernel::BodyResult> boundaries;auto part=read_family_part(live_,entry.path,entry.id,boundaries);
            entry.snapshot=std::make_unique<document::DocumentSession>(std::move(part),std::move(boundaries));
        }
    }
    if(entry.snapshot->document().document_id!=entry.id)throw std::runtime_error("Flexible Part source identity mismatch");
    sources_.push_back(std::move(entry));
    if(!current(true))throw std::runtime_error("Mechanism source changed during preparation");
    return *sources_.back().snapshot;
}
bool MechanismPartSources::current(bool check_files) const {
    for(const auto& entry:sources_) {
        const auto* opened=live_->open_part(entry.id);const auto* authority=opened?opened:live_->open_part(entry.root);
        if(entry.identity) {
            if(!authority||authority->runtime_identity!=entry.identity||authority->session.data_generation()!=entry.generation)return false;
        }else {
            if(authority)return false;
            if(check_files)try {
                if(!std::filesystem::is_regular_file(entry.path)||std::filesystem::last_write_time(entry.path)!=entry.modified||
                    std::filesystem::file_size(entry.path)!=entry.size)return false;
            }catch(const std::filesystem::filesystem_error&){return false;}
        }
    }
    return true;
}
}
