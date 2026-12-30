#include "legacy_fasteners.hpp"
#include <zima/document/weldment_source.hpp>
#include <zima/assembly/gear_alignment.hpp>
#include <zima/workspace/native_documents.hpp>
#include "../../../common/factory_template.hpp"
#include <zima/workspace/family_operations.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/document/metadata.hpp>
#include <zima/assembly/file_relocation.hpp>
#include <zima/drawing/file_relocation.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/precision.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <set>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <type_traits>

namespace zima::workspace {
namespace {
std::filesystem::path template_path(const std::filesystem::path& requested,
                                    const NativeTemplateSettings& settings) {
    const auto path=(requested.is_absolute()?requested:settings.directory/requested).lexically_normal();
    if(!std::filesystem::exists(document::native_file_io_path(path)))throw std::runtime_error("Start document template does not exist: "+path.string());
    return path;
}
}
NativeDocumentType native_document_type(const std::filesystem::path& path) {
    auto extension=path.extension().string();
    std::transform(extension.begin(),extension.end(),extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(extension==".prtz"||extension==".toolz")return NativeDocumentType::Part;
    if(extension==".asmz")return NativeDocumentType::Assembly;
    if(extension==".drwz")return NativeDocumentType::Drawing;
    throw std::invalid_argument("Unsupported native document extension");
}

document::PartDocument part_from_template(const NativeTemplateSettings& settings) {
    document::validate_sheet_cut_tolerance(settings.sheet_cut_tolerance);
    auto document=document::PartDocument::load(template_path(settings.part_template,settings));
    if(!document.history.empty() || !document.sketches.empty() || !document.constructions.empty() ||
       !document.history_order.empty() || !document.body_history.bodies().empty() || !document.body_history.booleans().empty())
        throw std::runtime_error("Start Part template must not contain persisted model object IDs");
    const auto template_id=document.document_id;
    do { document.document_id=document::PartDocument::create_default().document_id; } while(document.document_id==template_id);
    document::BodyHistoryGraph bodies;
    static_cast<void>(document::create_origin_bound_body(bodies,document.document_id,settings.first_body_name));
    document.set_body_history(std::move(bodies));
    char tolerance[64];const auto encoded=std::to_chars(tolerance,tolerance+sizeof(tolerance),settings.sheet_cut_tolerance);
    if(encoded.ec!=std::errc{})throw std::invalid_argument("Cannot encode Sheet Cut tolerance.");
    document.document_precision["sheet_cut_tolerance"]={tolerance,encoded.ptr};
    auto defaults=document::sheet_metal_defaults(document);
    for(const auto& tool:settings.bending_catalogue.tools)
        if(tool.preferred&&tool.group_id==settings.bending_material_group&&
            document::bending_tool_matches(tool,defaults.thickness_mm.value_or(1),0,90,false)) {
            defaults.tooling=tool;defaults.k_factor=tool.k_factor;
            document::set_sheet_metal_defaults(document,defaults);break;
        }
    return document;
}
document::PartDocument tool_from_template(const NativeTemplateSettings& settings) {
    auto selected=settings;selected.part_template=settings.tool_template;selected.first_body_name=settings.cutting_body_name;
    auto document=part_from_template(selected);
    const auto cutting=document.body_history.bodies().front().scope.id;
    const auto shank=document::create_origin_bound_body(document.body_history,document.document_id,settings.shank_body_name);
    document.body_history.activate(cutting);
    document.user_parameters["cam_cutting_body"]=cutting;document.user_parameters["cam_shank_body"]=shank;
    document.appearance.bodies[cutting]={"#FFD54A",.55,0};
    document.appearance.bodies[shank]={"#D8483E",.55,0};
    return document;
}
assembly::AssemblyDocument assembly_from_template(const NativeTemplateSettings& settings) {
    auto document=assembly::AssemblyDocument::load(template_path(settings.assembly_template,settings));
    if(!document.components.empty() || !document.sketches.empty() || !document.cuts.empty() ||
       !document.constructions.empty() || !document.dependencies.empty())
        throw std::runtime_error("Start Assembly template must not contain persisted model object IDs");
    const auto template_id=document.document_id;
    do { document.document_id=assembly::AssemblyDocument::create_default().document_id; } while(document.document_id==template_id);
    return document;
}
drawing::DrawingDocument drawing_from_template(const NativeTemplateSettings& settings) {
    if(!settings.drawing_template.empty()) {
        const auto& requested=settings.drawing_template;
        const auto* variant=distribution::inch_variant(settings.directory/requested);
        const auto source=variant?requested.parent_path()/distribution::inch_master:requested;
        auto document=drawing::DrawingDocument::load(template_path(source,settings));
        if(!document.data_sources().empty()||!document.source_document_id.empty()||!document.source_path.empty())
            throw std::runtime_error("Start Drawing must not contain model sources or views.");
        for(const auto& sheet:document.sheets)
            if(!sheet.views.empty()||!sheet.dimensions.empty()||!sheet.balloons.empty()||
               !sheet.bom_rows.empty()||!sheet.bom_source_document_id.empty()||
               !sheet.selected_source_document_id.empty()||!sheet.symbol_contacts.empty())
                throw std::runtime_error("Start Drawing must not contain model sources or views.");
        if(variant) {
            const auto suffix=std::string("in_")+variant->language;
            document.name="START_DRAWING_"+suffix;
            auto& first=document.sheets.front();
            first.id="start-drawing-"+suffix+"-sheet-1";
            first.name=variant->sheet;
            const auto row=std::string("ze-title-block-in-variant-")+variant->variant;
            if(first.title_block_variant!=row)set_title_block_variant(document,first.id,row);
            if(first.title_block_locale!=variant->language)
                throw std::runtime_error("Invalid title-block template");
        }
        document.document_id=drawing::DrawingDocument::create_default().document_id;
        if(!settings.drawing_frame_template.empty())
            load_drawing_template(document,document.sheets.front().id,settings.drawing_frame_template,false,nullptr,{},settings.drawing_frame_variant);
        return document;
    }
    auto document=drawing::DrawingDocument::create_default();
    auto& sheet=document.sheets.front();
    sheet.name=settings.first_sheet_name;
    sheet.format=settings.drawing_format;
    if(!settings.drawing_frame_template.empty())
        load_drawing_template(document,sheet.id,settings.drawing_frame_template,false,nullptr,{},settings.drawing_frame_variant);
    if(!settings.drawing_title_block_template.empty())
        load_drawing_template(document,sheet.id,settings.drawing_title_block_template,true,nullptr,{},settings.drawing_title_block_variant);
    return document;
}
NativeDocumentType PreparedNativeDocument::type() const {
    return static_cast<NativeDocumentType>(document_.index());
}
const std::string& PreparedNativeDocument::id() const {
    return std::visit([](const auto& value)->const std::string& {
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,Part>)return value.document.document_id;
        else return value.document_id;
    },document_);
}
bool PreparedNativeDocument::is_drawing_for(const std::string& source_id) const {
    const auto* value = std::get_if<drawing::DrawingDocument>(&document_);
    return value && !source_id.empty() && value->source_document_id == source_id;
}
bool PreparedNativeDocument::rebase_native_files(std::span<const document::FileRelocation> files) {
    document::FileRelocationEdits edits(files);
    std::visit([&](auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, Part>) {
            edits.document_name(value.document.document_id, value.document.name);
            value.document.body_history.prepare_link_file_rebase(edits,path_);
            for(auto& feature:value.document.history)if(const auto& stock=feature.imported_step.weldment)
                edits.source_path_utf8(stock->document_id,feature.imported_step.source_path,path_);
        }
        else if constexpr (std::is_same_v<T, assembly::AssemblyDocument>)
            assembly::collect_file_relocation_edits(value, edits, path_);
        else drawing::collect_file_relocation_edits(value, edits, path_);
    }, document_);
    const bool changed = !edits.empty();
    edits.apply();
    return changed;
}
void PreparedNativeDocument::write(const std::filesystem::path& target,
        const std::filesystem::path& reference_file) const {
    if (native_document_type(target) != type())
        throw std::invalid_argument("Document type does not match target path");
    std::visit([&](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, Part>)
            static_cast<void>(value.document.save_with_native_cache(
                target, value.boundaries, value.native_cache));
        else if constexpr (std::is_same_v<T, assembly::AssemblyDocument>) value.save(target, {}, reference_file);
        else value.save(target);
    }, document_);
}
bool legacy_fasteners::resolve(assembly::PartOccurrence& component) {
    if(component.source_kind!=assembly::ComponentSourceKind::Part)return false;
    const auto source=recover(component.source_path,component.source_document_id);
    if(!source)return false;
    const auto& doc=source->part;
    component.calculated_source=document::component_source(doc,source->bodies);
    component.source_name=doc.name;
    component.body_color=doc.body_color;
    component.face_colors=doc.face_colors;
    component.appearance=part_appearance(doc);
    assembly::capture_part_mass(component,doc);
    assembly::capture_gear_source(component,doc);
    return true;
}

assembly::AssemblyDocument::SourceResolver native_source_resolver(const Workspace& live) {
    struct Sources {
        std::function<std::string(const std::filesystem::path&)> protected_part;
        std::map<std::string,assembly::PartOccurrence> parts;
        std::map<std::string,document::FamilyDocument> part_families;
        std::map<std::string,std::pair<assembly::AssemblyDocument,std::filesystem::path>> assemblies;
        std::set<std::string> visiting;
        void cache_part(const document::PartDocument& doc,const std::vector<kernel::BodyResult>& cache,const std::filesystem::path& path) {
            auto source=assembly::AssemblyDocument::create_part_occurrence(doc.name,doc.document_id,path,document::component_source(doc,cache));
            source.body_color=doc.body_color;source.face_colors=doc.face_colors;source.appearance=part_appearance(doc);
            assembly::capture_part_mass(source,doc);
            assembly::capture_gear_source(source,doc);
            parts.emplace(doc.document_id,std::move(source));
        }
        bool resolve(assembly::PartOccurrence& component) {
            const auto separator=component.source_document_id.find(":family:");
            if(separator!=std::string::npos && !parts.contains(component.source_document_id) && !assemblies.contains(component.source_document_id)) {
                const auto parent=component.source_document_id.substr(0,separator);
                if(const auto family=part_families.find(parent);family!=part_families.end()) {
                    for(const auto& [row,packet]:family->second.evaluated)if(packet->at("document_id")==component.source_document_id) {
                        std::vector<kernel::BodyResult> cache;
                        const auto doc=document::PartDocument::from_serialized(*packet,&cache);
                        cache_part(doc,cache,component.source_path);break;
                    }
                    if(!parts.contains(component.source_document_id)&&(!protected_part||protected_part(component.source_path).empty()))
                        throw std::runtime_error("Open Part family has no requested evaluated member");
                } else if(const auto base=assemblies.find(parent);base!=assemblies.end()) {
                    for(const auto& [row,packet]:base->second.first.family.evaluated)if(packet->at("document_id")==component.source_document_id) {
                        assemblies.emplace(component.source_document_id,std::pair{assembly::AssemblyDocument::from_serialized(*packet),base->second.second});break;
                    }
                    if(!assemblies.contains(component.source_document_id))throw std::runtime_error("Open Assembly family has no requested evaluated member");
                }
            }
            if(separator!=std::string::npos&&!parts.contains(component.source_document_id)&&
               component.source_kind==assembly::ComponentSourceKind::Part&&protected_part&&
               !protected_part(component.source_path).empty()&&std::filesystem::is_regular_file(component.source_path)) {
                std::vector<kernel::BodyResult> cache;
                const auto doc=read_family_part(nullptr,component.source_path,component.source_document_id,cache);
                cache_part(doc,cache,component.source_path);
            }
            if(const auto found=parts.find(component.source_document_id);found!=parts.end()) {
                if(component.source_kind!=assembly::ComponentSourceKind::Part)throw std::runtime_error("Component source type mismatch");
                const auto& source=found->second;
                component.calculated_source=source.calculated_source;
                component.gear_source=source.gear_source;
                component.body_color=source.body_color;component.face_colors=source.face_colors;
                component.appearance=source.appearance;component.density_kg_mm3=source.density_kg_mm3;
                component.mass_volume_mm3=source.mass_volume_mm3;
                component.nested_mass_kg=source.nested_mass_kg;
                component.source_name=source.name;
                return true;
            }
            const auto found=assemblies.find(component.source_document_id);
            if(found==assemblies.end())return legacy_fasteners::resolve(component);
            if(component.source_kind!=assembly::ComponentSourceKind::Assembly)throw std::runtime_error("Component source type mismatch");
            if(!visiting.insert(component.source_document_id).second)throw std::runtime_error("Cyclic open Assembly source dependency");
            auto nested=found->second.first;
            try {nested.hydrate_sources(found->second.second,[this](auto& value){return resolve(value);});}
            catch(...) {visiting.erase(component.source_document_id);throw;}
            visiting.erase(component.source_document_id);
            const auto source=assembly::AssemblyDocument::create_assembly_occurrence(component.name,component.source_document_id,found->second.second,nested);
            component.calculated_source=source.calculated_source;component.nested_snapshot=source.nested_snapshot;
            component.source_name=nested.name;
            assembly::capture_nested_mass(component,nested);
            return true;
        }
    };
    auto sources=std::make_shared<Sources>();
    sources->protected_part=live.part_write_error;
    for(const auto& state:live.documents())std::visit([&](const auto& value) {
        using T=std::decay_t<decltype(value)>;
        if constexpr(std::is_same_v<T,PartState>) {
            const auto& doc=value.session.document();
            sources->part_families.emplace(doc.document_id,doc.family);
            kernel::BodySnapshot snapshot;
            if(value.source_geometry && value.source_generation==value.session.data_generation())snapshot=*value.source_geometry;
            else {
                auto body=document::component_source(doc,value.session.calculated_boundaries());
                body.body_boundaries.clear();body.body_inputs.clear();snapshot=std::move(body);
            }
            auto source=assembly::AssemblyDocument::create_part_occurrence(doc.name,doc.document_id,value.path,std::move(snapshot));
            source.body_color=doc.body_color;source.face_colors=doc.face_colors;source.appearance=part_appearance(doc);
            assembly::capture_part_mass(source,doc);
            assembly::capture_gear_source(source,doc);
            sources->parts.emplace(doc.document_id,std::move(source));
        } else if constexpr(std::is_same_v<T,AssemblyState>) {
            sources->assemblies.emplace(value.session.document().document_id,std::pair{value.session.document(),value.path});
        }
    },state);
    if(!sources->protected_part&&sources->parts.empty()&&sources->assemblies.empty()&&sources->part_families.empty())return legacy_fasteners::resolve;
    return [sources](auto& component){return sources->resolve(component);};
}

PreparedNativeDocument read_native_document(const std::filesystem::path& path, const assembly::AssemblyDocument::SourceResolver& resolver, bool resolve_sources) {
    PreparedNativeDocument prepared;prepared.path_=path;
    switch(native_document_type(path)) {
        case NativeDocumentType::Part: {
            PreparedNativeDocument::Part part;
            part.document=document::PartDocument::load(
                path,&part.boundaries,&part.native_cache);
            prepared.document_=std::move(part);break;
        }
        case NativeDocumentType::Assembly: {
            // Retain evidence from the original read, never from a later
            // Drawing command when a file may already have changed.
            std::optional<document::NativeReadCapture::Scope> capture;
            if(resolve_sources) {
                prepared.source_reads_=std::make_shared<document::NativeReadCapture>();
                capture.emplace(*prepared.source_reads_);
            }
            prepared.document_=assembly::AssemblyDocument::load(path,resolver?resolver:legacy_fasteners::resolve,resolve_sources,
                [&](auto source){prepared.part_sources_.push_back(std::move(source));},
                [&](auto source){prepared.assembly_sources_.push_back(std::move(source));});
            break;
        }
        case NativeDocumentType::Drawing: prepared.document_=drawing::DrawingDocument::load(path);break;
    }
    return prepared;
}
void PreparedNativeDocument::set_drawing_source(const std::string& id,
    const std::filesystem::path& path,const std::string& name) {
    auto* drawing=std::get_if<drawing::DrawingDocument>(&document_);
    if(!drawing||id.empty()||path.empty())throw std::invalid_argument("A Drawing requires a native source document.");
    const auto source_type=native_document_type(path);
    if(source_type==NativeDocumentType::Drawing)throw std::invalid_argument("Drawing sources must be Parts or Assemblies.");
    drawing->source_document_id=id;drawing->source_path=path;drawing->source_name=name;
    if(!drawing->sheets.empty()) {
        drawing->sheets.front().bom_source_document_id=id;
        drawing->sheets.front().bom_rows=build_bom_rows_for_source(id,path,nullptr);
    }
}

PreparedNativeDocument prepare_new_native_document(NativeDocumentType type, const std::string& name,
    const std::filesystem::path& target, const NativeTemplateSettings& settings,
    const std::map<std::string,std::string>& units) {
    if(name.empty() || name=="." || name==".." || name.find_first_of("\\/:*?\"<>|")!=std::string::npos || name.back()=='.')
        throw std::invalid_argument("Invalid document name");
    if(target.empty() || native_document_type(target)!=type)throw std::invalid_argument("Document type does not match target path");
    if(std::filesystem::exists(target))throw std::invalid_argument("Document path already exists");
    PreparedNativeDocument prepared;prepared.path_=target;prepared.new_document_=true;
    switch(type) {
        case NativeDocumentType::Part: {
            auto selected=settings;
            if(assembly::is_skeleton_file(target))selected.part_template=settings.skeleton_template;
            auto extension=target.extension().string();std::ranges::transform(extension,extension.begin(),[](unsigned char c){return std::tolower(c);});
            prepared.document_=PreparedNativeDocument::Part{
                extension==".toolz"?tool_from_template(selected):part_from_template(selected),{}, {}};break;
        }
        case NativeDocumentType::Assembly: prepared.document_=assembly_from_template(settings);break;
        case NativeDocumentType::Drawing: {
            prepared.document_=drawing_from_template(settings);break;
        }
        default: throw std::invalid_argument("Unsupported document type");
    }
    std::visit([&](auto& value) {
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,PreparedNativeDocument::Part>) {
            value.document.name=name;for(const auto& [key,unit]:units)value.document.document_units[key]=unit;
        } else {
            value.name=name;
            if constexpr(std::is_same_v<std::decay_t<decltype(value)>,assembly::AssemblyDocument>)
                for(const auto& [key,unit]:units)value.document_units[key]=unit;
        }
    },prepared.document_);
    return prepared;
}
std::string insert_native_document(Workspace& workspace, PreparedNativeDocument prepared) {
    if(const auto open=workspace.document_id_for_path(prepared.path_)) {
        if(!prepared.new_document_)return *open;
        throw std::invalid_argument("Document path is already open");
    }
    if(prepared.new_document_ && std::filesystem::exists(prepared.path_))throw std::invalid_argument("Document path already exists");
    const auto id=prepared.id();
    std::visit([&](auto& value) {
        if constexpr(std::is_same_v<std::decay_t<decltype(value)>,PreparedNativeDocument::Part>)
            workspace.add_part(std::move(value.document),std::move(value.boundaries),
                prepared.path_,std::move(value.native_cache));
        else if constexpr(std::is_same_v<std::decay_t<decltype(value)>,assembly::AssemblyDocument>)
            workspace.add_assembly(std::move(value),prepared.path_);
        else {
            if(prepared.new_document_&&!value.sheets.empty()&&!value.source_document_id.empty()) {
                auto& sheet=value.sheets.front();
                sheet.bom_source_document_id=value.source_document_id;
                sheet.bom_rows=build_bom_rows_for_source(
                    value.source_document_id,value.source_path,&workspace);
            }
            workspace.add_drawing(std::move(value),prepared.path_);
        }
    },prepared.document_);
    // Hydration already read and validated these closed Parts. Transfer their
    // authored sessions and exact immutable source packets, so the first
    // display refresh does not parse/copy the same native geometry again.
    // Open documents remain authoritative, including open Family owners.
    const auto reads=[&](const auto& file) {
        return prepared.source_reads_?prepared.source_reads_->for_file(file):nullptr;
    };
    for(auto& source:prepared.part_sources_) {
        const auto& source_id=source.document.document_id;
        const auto parent=source_id.substr(0,source_id.find(":family:"));
        if(workspace.find(source_id)||workspace.find(parent)||workspace.document_id_for_path(source.path))continue;
        std::error_code error;
        const auto modified=std::filesystem::last_write_time(source.path,error);
        if(error||modified!=source.modified)continue;
        PartState part{document::DocumentSession(std::move(source.document),std::move(source.boundaries),
            std::move(source.native_cache)),source.path};
        part.source_geometry=std::move(source.geometry);
        part.source_generation=part.session.data_generation();
        const auto key=Workspace::NativeSourceKey{source.path,part.session.document().document_id};
        workspace.models().parts.insert_or_assign(key,
            Workspace::NativePartCache{source.modified,std::nullopt,std::move(part),reads(source.path)});
    }
    // The same lifetime guard applies to hydrated nested Assemblies. Their
    // children are still checked by ordinary source refresh before reuse.
    for(auto& source:prepared.assembly_sources_) {
        const auto& source_id=source.document.document_id;
        const auto parent=source_id.substr(0,source_id.find(":family:"));
        if(workspace.find(source_id)||workspace.find(parent)||workspace.document_id_for_path(source.path))continue;
        std::error_code error;
        const auto modified=std::filesystem::last_write_time(source.path,error);
        if(error||modified!=source.modified)continue;
        const auto key=Workspace::NativeSourceKey{source.path,source_id};
        workspace.models().assemblies.insert_or_assign(key,
            Workspace::NativeAssemblyCache{source.modified,std::nullopt,std::move(source.document),{},{},reads(source.path)});
    }
    return id;
}
} // namespace zima::workspace
