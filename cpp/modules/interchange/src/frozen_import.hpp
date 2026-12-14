#pragma once
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/file_path.hpp>
#include <zima/interchange/interchange.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/kernel/imported_brep.hpp>
#include <zima/kernel/step_source_document.hpp>

namespace zima::interchange {
inline StepImportedPart append_frozen_part(document::PartDocument doc,
        const std::vector<kernel::BodyResult>& previous, const std::filesystem::path& source,
        std::optional<double> mesh, std::stop_token stop, kernel::FrozenStepComponent archive) {
    kernel::check_step_cancelled(stop);
    const auto name = document::path_to_utf8(exchange_stem(source));
    auto container = document::PartDocument::create_imported_step_container(std::filesystem::absolute(source), {}, name);
    container.imported_step.mesh_deflection = mesh;
    container.imported_step.frozen_brep = std::move(archive.brep);
    container.imported_step.topology = std::move(archive.topology);
    auto graph = doc.body_history;
    auto id = document::create_origin_bound_body(graph, doc.document_id, name);
    graph.insert({document::PartHistoryKind::Feature, container.id});
    graph.move_body(id, 0);
    doc.history.push_back(std::move(container));
    doc.set_body_history(std::move(graph));
    auto calculated = kernel::OcctKernel{}.evaluate_history_incremental(doc.kernel_operations(), previous);
    kernel::check_step_cancelled(stop);
    return {std::move(doc), std::move(calculated), {}};
}
} // namespace zima::interchange
