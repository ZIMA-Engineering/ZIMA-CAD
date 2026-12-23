#pragma once
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/ui/background_task.hpp>
#include <functional>

namespace zima::app {
// Current open documents remain authoritative. Native loading and cycle
// validation are the ordinary workspace paths used by component insertion.
// Declining a Part before publication returns an empty ID, even on a cold read.
inline std::string open_component_source_file(workspace::Workspace& live,
        const std::filesystem::path& path,const std::string& expected={},
        const std::function<bool(const document::PartDocument&)>& accept_part={}) {
    const auto checked=[&](const std::string& id) {
        if(!expected.empty()&&id!=expected)
            throw std::invalid_argument("The component source file belongs to a different document.");
        return id;
    };
    const auto existing=[&](std::string id) {
        checked(id);
        const auto* part=live.open_part(id);
        if(accept_part&&part&&!accept_part(part->session.document()))return std::string{};
        return id;
    };
    if(const auto id=live.document_id_for_path(path))return existing(*id);
    auto resolver=workspace::native_source_resolver(live);
    auto prepared=ui::run_background_task([path,resolver=std::move(resolver)]{
        return workspace::read_native_document(path,resolver);
    });
    // Insertion needs a live source for editing in context. Only an explicit
    // Open should give it a tab. Respect a document opened during the read.
    if(const auto id=live.document_id_for_path(path))return existing(*id);
    checked(prepared.id());
    if(const auto* part=prepared.part_definition();part&&accept_part&&!accept_part(*part))return {};
    const auto id=workspace::insert_native_document(live,std::move(prepared));
    if(auto* part=live.open_part(id))part->background_import_source=true;
    else if(auto* assembly=live.open_assembly(id))assembly->background_import_source=true;
    return id;
}
}
