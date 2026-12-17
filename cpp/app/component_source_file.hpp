#pragma once
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/ui/background_task.hpp>

namespace zima::app {
// Current open documents remain authoritative. Native loading and cycle
// validation are the ordinary workspace paths used by component insertion.
inline std::string open_component_source_file(workspace::Workspace& live,
        const std::filesystem::path& path,const std::string& expected={}) {
    const auto checked=[&](const std::string& id) {
        if(!expected.empty()&&id!=expected)
            throw std::invalid_argument("The component source file belongs to a different document.");
        return id;
    };
    if(const auto id=live.document_id_for_path(path))return checked(*id);
    auto resolver=workspace::native_source_resolver(live);
    auto prepared=ui::run_background_task([path,resolver=std::move(resolver)]{
        return workspace::read_native_document(path,resolver);
    });
    // Insertion needs a live source for editing in context. Only an explicit
    // Open should give it a tab. Respect a document opened during the read.
    if(const auto id=live.document_id_for_path(path))return checked(*id);
    checked(prepared.id());
    const auto id=workspace::insert_native_document(live,std::move(prepared));
    if(auto* part=live.open_part(id))part->background_import_source=true;
    else if(auto* assembly=live.open_assembly(id))assembly->background_import_source=true;
    return id;
}
}
