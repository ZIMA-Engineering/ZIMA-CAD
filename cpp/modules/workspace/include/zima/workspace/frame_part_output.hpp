#pragma once
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/frame_source_stamp.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <cerrno>
#include <cstdio>

namespace zima::workspace::frame {

// A changed blank belongs to the same native Part. Keep the new history and
// calculation private until the complete Assembly (including cuts) succeeds.
struct MemberUpdate {
    std::string id, stamp;
    std::filesystem::path path;
    document::PartDocument definition;
    std::vector<kernel::BodyResult> boundaries;
};

inline assembly::PartOccurrence finish_member(const std::filesystem::path& path,
        document::PartDocument part,std::vector<kernel::BodyResult> calculated,MemberUpdate* edit) {
    if(!edit)part.save(path,calculated);
    auto solid=edit?calculated.back():std::move(calculated.back());
    solid.body_boundaries.clear();solid.body_inputs.clear();
    auto item=assembly::AssemblyDocument::create_part_occurrence(
        document::path_to_utf8(path.filename()),part.document_id,path,std::move(solid));
    item.source_name=part.name;
    assembly::capture_part_mass(item,part);
    item.body_color=part.body_color;item.appearance=part_appearance(part);item.face_colors=part.face_colors;
    if(edit) {
        edit->definition=std::move(part);
        edit->boundaries=std::move(calculated);
    }
    return item;
}

struct Output {
    std::vector<std::filesystem::path> created;
    std::vector<MemberUpdate> updates;
    bool committed{};
    Output()=default;
    Output(const Output&)=delete;
    Output& operator=(const Output&)=delete;
    ~Output(){
        if(committed)return;
        std::error_code ec;
        for(const auto& path:created)std::filesystem::remove(path,ec);
    }
    std::filesystem::path next(const std::filesystem::path& assembly_path,std::size_t group,std::size_t position) {
        const auto number=[](std::size_t n){return (n<10?"0":"")+std::to_string(n);};
        auto base=assembly_path.parent_path()/assembly_path.stem();
        base+="-R"+number(group)+"-Profile-"+number(position);
        for(std::size_t attempt=1;;++attempt) {
            auto path=base;
            if(attempt>1)path+="-"+number(attempt);
            path+=".prtz";
            // Reserve exclusively, including against a concurrent generator.
            // Rollback must never remove a file belonging to somebody else.
            created.push_back(path);
            std::FILE* file{};
#ifdef _WIN32
            const auto error=_wfopen_s(&file,path.c_str(),L"wbx");
#else
            file=std::fopen(path.c_str(),"wbx");
            const auto error=errno;
#endif
            if(file) {
                std::fclose(file);
                return path;
            }
            created.pop_back();
            if(error!=EEXIST)throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
        }
    }

    // Called on a private Workspace. Opening an existing source may move the
    // document vector, so acquire the owning Assembly again after this step.
    void apply(Workspace& staged,const std::string& owner,AssemblyState::SourceAppearanceHistory& group) {
        for(auto& edit:updates) {
            const auto& id=edit.id;
            staged.require_part_write(id,edit.path);
            if(!staged.open_part(id)) {
                if(!staged.open_cached_part_source(edit.path,id)) {
                    std::vector<kernel::BodyResult> old;
                    auto previous=document::PartDocument::load(edit.path,&old);
                    if(previous.document_id!=id)throw std::runtime_error("Frame source changed.");
                    staged.add_part(std::move(previous),std::move(old),edit.path);
                }
                staged.open_part(id)->background_import_source=true;
            }
            auto& part=*staged.open_part(id);
            if(part.path!=edit.path||edit.definition.document_id!=id||
               (part.frame_edits&&(part.frame_edits->owner!=owner||part.frame_edits->disk_stamp!=edit.stamp)))
                throw std::runtime_error("Frame source changed.");
            const auto before=part.session.revision();
            if(!part.frame_edits)part.frame_edits=PartState::FrameEdits{owner,edit.stamp,{}};
            if(!part.generated_revision())part.frame_edits->revisions.push_back(before);
            // Stock templates start their own numbering. Retain the owning
            // Part's allocation history and let commit allocate new cut IDs.
            edit.definition.dimension_identifiers=part.session.document().dimension_identifiers;
            part.session.commit(std::move(edit.definition),std::move(edit.boundaries));
            part.source_geometry.reset();
            part.frame_edits->revisions.push_back(part.session.revision());
            group.sources.push_back({id,part.runtime_identity,before,part.session.revision()});
        }
    }

    static void link(AssemblyState& owner,AssemblyState::SourceAppearanceHistory group) {
        if(group.sources.empty())return;
        group.after=owner.session.revision();
        group.before=owner.session.history_revision(false).value();
        auto& history=owner.source_appearance_history;
        // Relations can already own this same multi-document transaction.
        if(!history.empty()&&history.back().after==group.after&&history.back().before==group.before)
            history.back().sources.insert(history.back().sources.end(),group.sources.begin(),group.sources.end());
        else history.push_back(std::move(group));
    }

    void commit(Workspace& live,AssemblyState& state,assembly::AssemblyDocument next) {
        if(updates.empty())state.session.commit(std::move(next));
        else {
            const auto id=next.document_id;
            Workspace staged=live;
            AssemblyState::SourceAppearanceHistory group;
            apply(staged,id,group);
            auto& owner=*staged.open_assembly(id);
            owner.session.commit(std::move(next));
            link(owner,std::move(group));
            live=std::move(staged);
        }
        committed=true;
    }
};
} // namespace zima::workspace::frame
