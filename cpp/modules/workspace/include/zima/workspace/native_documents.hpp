#pragma once
#include <zima/workspace/workspace.hpp>
#include <deque>

namespace zima::workspace {
enum class NativeDocumentType { Part, Assembly, Drawing };
[[nodiscard]] NativeDocumentType native_document_type(const std::filesystem::path& path);

struct NativeTemplateSettings {
    std::filesystem::path directory, part_template, assembly_template;
    std::string first_body_name{"Body 1"};
    double sheet_cut_tolerance{0.05};
    std::string first_sheet_name{"Sheet 1"};
    drawing::SheetFormat drawing_format{drawing::SheetFormat::A4};
    std::filesystem::path drawing_frame_template, drawing_title_block_template;
    std::filesystem::path materials_directory;
    std::string drawing_frame_variant, drawing_title_block_variant;
    std::filesystem::path skeleton_template{"START_SKELETON_mm.prtz"};
    std::filesystem::path tool_template{"START_TOOL_mm.toolz"};
    std::string cutting_body_name{"Cutting portion"},shank_body_name{"Shank"};
    std::filesystem::path drawing_template;
    document::BendingCatalogue bending_catalogue;
    std::string bending_material_group;
};
// Uses the existing body-origin attachment contract unchanged.
[[nodiscard]] document::PartDocument part_from_template(const NativeTemplateSettings& settings);
[[nodiscard]] document::PartDocument tool_from_template(const NativeTemplateSettings& settings);
[[nodiscard]] assembly::AssemblyDocument assembly_from_template(const NativeTemplateSettings& settings);
[[nodiscard]] drawing::DrawingDocument drawing_from_template(const NativeTemplateSettings& settings);

class PreparedNativeDocument {
public:
    [[nodiscard]] NativeDocumentType type() const;
    // Inspect the loaded table before publication without reading the file twice.
    [[nodiscard]] const document::PartDocument* part_definition() const {
        const auto* part=std::get_if<Part>(&document_);
        return part?&part->document:nullptr;
    }
    [[nodiscard]] const assembly::AssemblyDocument* assembly_definition() const {
        return std::get_if<assembly::AssemblyDocument>(&document_);
    }
    [[nodiscard]] const std::string& id() const;
    [[nodiscard]] bool is_drawing_for(const std::string& source_document_id) const;
    void set_drawing_source(const std::string& source_document_id,
        const std::filesystem::path& source_path, const std::string& source_name);
    // Work only on this private, loaded snapshot; no Workspace or body calculation.
    bool rebase_native_files(std::span<const document::FileRelocation>);
    void write(const std::filesystem::path& target,
        const std::filesystem::path& reference_file = {}) const;
private:
    friend PreparedNativeDocument read_native_document(const std::filesystem::path&, const assembly::AssemblyDocument::SourceResolver&, bool);
    friend PreparedNativeDocument prepare_new_native_document(NativeDocumentType, const std::string&,
        const std::filesystem::path&, const NativeTemplateSettings&, const std::map<std::string,std::string>&);
    friend std::string insert_native_document(Workspace&, PreparedNativeDocument);
    struct Part {
        document::PartDocument document;
        std::vector<kernel::BodyResult> boundaries;
        document::NativeCalculatedCachePtr native_cache;
    };
    std::variant<Part,assembly::AssemblyDocument,drawing::DrawingDocument> document_;
    // Sources own large calculated boundaries. Growing a vector may copy all
    // prior sources when their document move is potentially throwing. Retain
    // them in place until the owner-thread handoff, preserving insertion order.
    std::shared_ptr<document::NativeReadCapture> source_reads_;
    std::deque<assembly::AssemblyDocument::LoadedPartSource> part_sources_;
    std::deque<assembly::AssemblyDocument::LoadedAssemblySource> assembly_sources_;
    std::filesystem::path path_;
    bool new_document_{};
    PreparedNativeDocument() = default;
};
// Read/preparation can run without Workspace or Qt. Neither writes a file.
// Captures immutable open-document data on the owner thread for background reads.
[[nodiscard]] assembly::AssemblyDocument::SourceResolver native_source_resolver(const Workspace&);
[[nodiscard]] PreparedNativeDocument read_native_document(const std::filesystem::path& path,
    const assembly::AssemblyDocument::SourceResolver& resolver = {}, bool resolve_sources = true);
[[nodiscard]] PreparedNativeDocument prepare_new_native_document(NativeDocumentType type,
    const std::string& name, const std::filesystem::path& target,
    const NativeTemplateSettings& settings, const std::map<std::string,std::string>& units = {});
// Workspace owner thread. Reuses an already open path on Open, preserving edits.
// New rejects an occupied path. Activation/display remain the caller's decision.
[[nodiscard]] std::string insert_native_document(Workspace& workspace, PreparedNativeDocument prepared);
} // namespace zima::workspace
