#include <zima/assembly/file_relocation.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/linked_sketch_visit.hpp>
namespace zima::assembly {
namespace {
void rename_snapshot(std::vector<OccurrenceSnapshot>& rows,document::FileRelocationEdits& edits) {
    for(auto& row:rows) {
        if(row.derived_source_id.empty()&&!row.pattern_group)edits.source_filename(row.source_document_id,row.name);
        rename_snapshot(row.children,edits);
    }
}
}
void collect_file_relocation_edits(AssemblyDocument& value, document::FileRelocationEdits& edits,
        const std::filesystem::path& owning_file) {
    edits.document_name(value.document_id, value.name);
    const auto rebase_members=[&](auto& positions) {
        for(auto& position:positions)
            if(const auto* part=value.find_occurrence(position.occurrence))
                edits.frame_source_stamp(part->source_document_id,position.source_stamp);
    };
    for(auto& frame:value.frames) {
        rebase_members(frame.positions);
        if(frame.division)rebase_members(frame.division->runs);
        if(frame.route)rebase_members(frame.route->runs);
    }
    for (auto& component : value.components) {
        edits.source_reference(component.source_document_id, component.source_path, owning_file,
            component.derived_copy||component.source_kind==ComponentSourceKind::Pattern?nullptr:&component.name);
        rename_snapshot(component.nested_snapshot,edits);
    }
    for(auto& cut:value.cuts)document::visit_linked_sketch_definitions(cut.definition,[&](auto& owner,auto*) {
        auto& source=*owner.feature.linked_sketch;
        if(source.document_id!=value.document_id)edits.source_reference(source.document_id,source.source_file,owning_file);
    });
}
} // namespace zima::assembly
