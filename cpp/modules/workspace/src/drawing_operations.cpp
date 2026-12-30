#include <zima/workspace/drawing_operations.hpp>
#include <zima/document/figure_source.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/drawing/balloon.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <nlohmann/json.hpp>
#include <openssl/evp.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include "drawing_sheet_seams.hpp"
#include "drawing_assembly_metadata.hpp"
#include <zima/assembly/scene_reference_geometry.hpp>
namespace zima::workspace {
document::PartDocument embedded_drawing_part(const std::string& definition) {
    auto root=nlohmann::json::parse(definition);
    // Released v9 start Drawings carried two pre-v9, cache-free factory
    // definitions. Recognize only those exact bytes. Their only missing v9
    // field is the empty flexibility list. Keep the Drawing bytes untouched
    // and leave the standalone Part reader and custom definitions strict.
    if(root.value("format_version",0)==81) {
        unsigned char bytes[EVP_MAX_MD_SIZE];
        unsigned count{};
        if(EVP_Digest(definition.data(),definition.size(),bytes,&count,EVP_sha256(),nullptr)==1) {
            constexpr char hex[]="0123456789abcdef";
            std::string digest;
            for(unsigned i=0;i<count;++i) {
                digest+=hex[bytes[i]>>4];digest+=hex[bytes[i]&15];
            }
            if(digest=="28cecd84c4976a070b7e7a50947985c3965a12160029336d360cda4ae9c75e5d"||
               digest=="34b1047db61d4d53ab8cbe1168d62a7d0da967ec587c4dcbafd37060be92dfef") {
                root["format_version"]=82;
                root["flexibility"]=nlohmann::json::array();
            }
        }
    }
    return document::PartDocument::from_serialized(root);
}

namespace {
kernel::ViewerMesh drawing_assembly_mesh(const assembly::AssemblyDocument& document,
        const Workspace* live,const std::filesystem::path& owner_file,
        detail::AssemblyDrawingMetadata* metadata=nullptr) {
    auto mesh=document.build_scene();
    if(metadata)metadata->capture(document.document_id,mesh);
    assembly::prepare_drawing_scene(document,mesh);
    std::set<std::string> sheet_paths;
    for(const auto& edge:mesh.edges)if(kernel::sheet_edge_role(edge)==kernel::SheetEdgeRole::Boundary)
        sheet_paths.insert(edge.reference.instance_path);
    if(!sheet_paths.empty()) {
        std::set<detail::SheetDrawingAttachment> attachments;
        using SourceKey=std::pair<std::filesystem::path,std::string>;
        std::map<SourceKey,std::set<detail::SheetDrawingAttachment>> part_attachments;
        std::map<SourceKey,assembly::AssemblyDocument> loaded_assemblies;
        const auto collect=[&](const auto& self,const assembly::AssemblyDocument& parent,
                const std::filesystem::path& parent_file,const assembly::InstancePath& prefix)->void {
            for(const auto& component:parent.components) {
                const auto path=prefix.child(component.occurrence_id);
                const auto encoded=path.encoded();
                if(std::ranges::none_of(sheet_paths,[&](const auto& value){return value.starts_with(encoded);}))continue;
                auto file=component.source_path;if(file.is_relative())file=parent_file.parent_path()/file;
                file=file.lexically_normal();const SourceKey key{file,component.source_document_id};
                if(component.source_kind==assembly::ComponentSourceKind::Part) {
                    if(!sheet_paths.contains(encoded))continue;
                    auto [links,inserted]=part_attachments.try_emplace(key);
                    if(inserted) {
                        const auto* opened=live?live->open_part(component.source_document_id):nullptr;
                        const auto* part=opened?&opened->session.document():live?live->cached_part_source_document(file,component.source_document_id):nullptr;
                        std::optional<document::PartDocument> loaded;
                        if(!part) {
                            if(file.empty()||!std::filesystem::is_regular_file(file))continue;
                            std::vector<kernel::BodyResult> boundaries;
                            loaded=read_family_part(live,file,component.source_document_id,boundaries);part=&*loaded;
                        }
                        detail::collect_sheet_drawing_attachments(*part,{},links->second);
                    }
                    for(const auto& [unused,parent,child]:links->second)attachments.emplace(encoded,parent,child);
                } else if(component.source_kind==assembly::ComponentSourceKind::Assembly) {
                    const auto* opened=live?live->open_assembly(component.source_document_id):nullptr;
                    const auto* nested=opened?&opened->session.document():live?live->cached_assembly_source_document(file,component.source_document_id):nullptr;
                    if(!nested) {
                        if(file.empty()||!std::filesystem::is_regular_file(file))continue;
                        auto found=loaded_assemblies.find(key);
                        if(found==loaded_assemblies.end())found=loaded_assemblies.emplace(key,
                            read_family_assembly(live,file,component.source_document_id)).first;
                        nested=&found->second;
                    }
                    self(self,*nested,file,path);
                }
            }
        };
        collect(collect,document,owner_file,{});
        detail::prepare_sheet_drawing_seams(mesh,attachments);
    }
    std::set<std::string> skeletons;
    const auto visit=[&](auto&& self,const auto& nodes,assembly::InstancePath parent)->void {
        for(const auto& node:nodes){const auto path=parent.child(node.occurrence_id);
            if(assembly::is_skeleton(node))skeletons.insert(path.encoded());
            self(self,node.children,path);
        }
    };
    visit(visit,document.occurrence_snapshot(),{});
    if(skeletons.empty())return mesh;
    const auto hidden=[&](const auto& reference){return skeletons.contains(reference.instance_path);};
    const auto filter=[&](auto& geometry) {
        std::vector<std::uint32_t> triangles;
        std::vector<kernel::FaceReference> references;
        for(std::size_t i=0;i<geometry.triangles.size()/3;++i) {
            const auto reference=i<geometry.triangle_references.size()?geometry.triangle_references[i]:kernel::FaceReference{};
            if(hidden(reference))continue;
            references.push_back(reference);
            triangles.insert(triangles.end(),geometry.triangles.begin()+3*i,geometry.triangles.begin()+3*i+3);
        }
        std::vector<kernel::Vec3> vertices;std::map<std::uint32_t,std::uint32_t> remap;
        for(auto& index:triangles){auto [it,inserted]=remap.emplace(index,static_cast<std::uint32_t>(vertices.size()));if(inserted)vertices.push_back(geometry.vertices.at(index));index=it->second;}
        geometry.vertices=std::move(vertices);geometry.triangles=std::move(triangles);geometry.triangle_references=std::move(references);
        std::erase_if(geometry.edges,[&](const auto& item){return hidden(item.reference);});
        std::erase_if(geometry.points,[&](const auto& item){return hidden(item.reference);});
        std::erase_if(geometry.axes,[&](const auto& item){return hidden(item.reference);});
    };
    filter(mesh);filter(mesh.original_references);
    std::erase_if(mesh.dimensions,[&](const auto& item){return hidden(item.reference);});
    std::erase_if(mesh.constraint_markers,[&](const auto& item){return hidden(item.reference);});
    std::erase_if(mesh.images,[&](const auto& item){return hidden(item.reference);});
    std::erase_if(mesh.annotation_frames,[&](const auto& item){return skeletons.contains(item.first.second);});
    return mesh;
}
drawing::DrawingSheet& sheet(drawing::DrawingDocument& doc,const std::string& id){auto* s=doc.find_sheet(id);if(!s)throw DrawingOperationError("sheet_not_found","The drawing sheet does not exist.");return *s;}
void text(const std::string& s,std::size_t max){if(s.empty()||s.size()>max||std::ranges::any_of(s,[](unsigned char c){return c<32||c==127;}))throw DrawingOperationError("invalid_arguments","Drawing names and language codes must be non-empty bounded single-line text.");}
void assign(drawing::DrawingSheet& s,const SheetSettings& v){s.name=v.name;s.format=v.format;s.projection_method=v.projection;s.default_scale=v.scale;s.thick_line_mm=v.thick_line_mm;s.thin_line_mm=v.thin_line_mm;s.red_line_mm=v.red_line_mm;s.title_block_locale=v.locale;}
bool clear(drawing::DrawingSheet& s,bool title){
    if(!title){const bool changed=!s.frame_definition.empty()||s.frame_trimming_marks||!s.frame_lines.empty()||!s.frame_texts.empty()||!s.frame_circles.empty();s.frame_lines.clear();s.frame_texts.clear();s.frame_circles.clear();s.frame_trimming_marks=false;s.frame_definition.clear();s.frame_variant.clear();return changed;}
    const bool changed=!s.title_block_lines.empty()||!s.title_block_texts.empty()||!s.title_block_fields.empty()||!s.title_block_circles.empty()||!s.title_block_images.empty()||!s.repeat_regions.empty()||!s.title_block_symbols.empty();
    s.title_block_lines.clear();s.title_block_texts.clear();s.title_block_fields.clear();s.title_block_circles.clear();s.title_block_images.clear();s.repeat_regions.clear();s.title_block_symbols.clear();
    s.title_block_definition.clear();s.title_block_variant.clear();s.title_block_repeat_bindings.clear();return changed;
}
void adapt_frame_format(drawing::DrawingSheet& target,drawing::SheetFormat requested) {
    const auto unavailable=[] {
        throw DrawingOperationError("frame_variant_unavailable","The embedded frame has no unique Family variant for this sheet format. Select a matching frame variant first.");
    };
    if(target.frame_definition.empty()) {
        if(!target.frame_lines.empty()||!target.frame_texts.empty()||!target.frame_circles.empty()||target.frame_trimming_marks)unavailable();
        return;
    }
    const auto definition=embedded_drawing_part(target.frame_definition);
    const auto table=document::parse_family_table(definition.family_table);
    document::validate_family_table(table,definition.name);
    std::vector<std::string> variants;
    for(const auto& row:table.instances)variants.push_back(row.id);
    if(variants.empty())variants.emplace_back();
    std::optional<drawing::DrawingSheet> selected;
    bool ambiguous=false;
    for(const auto& variant:variants) {
        // Evaluate only the embedded frame through the existing Family path.
        // Do not copy/reproject model views or load the original library file.
        auto draft=drawing::DrawingDocument::create_default();
        auto& candidate=draft.sheets.front();candidate.id=target.id;
        candidate.frame_definition=target.frame_definition;
        set_frame_variant(draft,target.id,variant);
        if(candidate.format!=requested||(candidate.frame_lines.empty()&&candidate.frame_texts.empty()&&candidate.frame_circles.empty()&&!candidate.frame_trimming_marks))continue;
        if(variant==target.frame_variant){selected=std::move(candidate);ambiguous=false;break;}
        if(selected)ambiguous=true;
        else selected=std::move(candidate);
    }
    if(!selected||ambiguous)unavailable();
    target.frame_lines=std::move(selected->frame_lines);target.frame_texts=std::move(selected->frame_texts);
    target.frame_circles=std::move(selected->frame_circles);target.frame_trimming_marks=selected->frame_trimming_marks;
    target.frame_variant=std::move(selected->frame_variant);
}
}
SheetSettings sheet_settings(const drawing::DrawingSheet& s){return {s.name,s.format,s.projection_method,s.default_scale,s.thick_line_mm,s.thin_line_mm,s.red_line_mm,s.title_block_locale};}
void validate_sheet_settings(const SheetSettings& v){
    text(v.name,256);text(v.locale,32);
    if(static_cast<std::size_t>(v.format)>=drawing::sheet_sizes.size()||v.projection<drawing::ProjectionMethod::FirstAngle||v.projection>drawing::ProjectionMethod::ThirdAngle)
        throw DrawingOperationError("invalid_arguments","Invalid drawing sheet format or projection method.");
    if(!std::isfinite(v.scale)||v.scale<.001||v.scale>1000)throw DrawingOperationError("invalid_arguments","Drawing sheet scale must be from 0.001 to 1000.");
    for(double width:{v.thick_line_mm,v.thin_line_mm,v.red_line_mm})if(!std::isfinite(width)||width<.05||width>2)throw DrawingOperationError("invalid_arguments","Drawing line widths must be from 0.05 to 2 mm.");
}
std::string create_drawing_sheet(drawing::DrawingDocument& doc,const SheetSettings& settings){
    validate_sheet_settings(settings);auto value=drawing::DrawingDocument::create_default().sheets.front();assign(value,settings);const auto id=value.id;doc.sheets.push_back(std::move(value));return id;
}
void delete_drawing_sheet(drawing::DrawingDocument& doc,const std::string& id){
    const auto& target=sheet(doc,id);if(doc.sheets.size()<=1)throw DrawingOperationError("last_sheet","The last drawing sheet cannot be removed.");
    std::set<std::string> views;for(const auto& view:target.views)views.insert(view.id);
    for(const auto& other:doc.sheets)if(other.id!=id)for(const auto& view:other.views)if(views.contains(view.parent_view_id)||views.contains(view.section_parent_id))
        throw DrawingOperationError("dependent_view","Another drawing sheet contains a dependent view.");
    doc.sources=doc.data_sources();
    std::erase_if(doc.sheets,[&](const auto& s){return s.id==id;});
}
bool set_drawing_sheet(drawing::DrawingDocument& doc,const std::string& id,const SheetSettings& settings,const DrawingSourceReader& source){
    validate_sheet_settings(settings);auto& target=sheet(doc,id);if(sheet_settings(target)==settings)return false;
    auto next=target;if(next.format!=settings.format)adapt_frame_format(next,settings.format);assign(next,settings);
    for(auto& view:next.views)if(view.use_sheet_scale&&view.scale!=settings.scale){
        view.scale=settings.scale;
        if(!view.section_id.empty()){
            if(!source)throw DrawingOperationError("source_unavailable","A stored source model is required to update section hatching.");
            drawing::refresh_view_geometry(view,source(view));
            for(auto& dimension:next.dimensions)if(dimension.view_id==view.id)drawing::refresh_drawing_dimension(view,dimension);
        }
    }
    target=std::move(next);return true;
}
bool clear_drawing_template(drawing::DrawingDocument& doc,const std::string& id,bool title){return clear(sheet(doc,id),title);}
void set_title_block_variant(drawing::DrawingDocument& doc,const std::string& id,const std::string& variant) {
    auto& target=sheet(doc,id);if(target.title_block_definition.empty())throw DrawingOperationError("unsupported_format","Invalid title-block template");
    auto part=embedded_drawing_part(target.title_block_definition);
    const auto table=document::parse_family_table(part.family_table);document::validate_family_table(table,part.name);
    if(!variant.empty()) {
        const auto found=std::ranges::find(table.instances,variant,&document::FamilyInstance::id);
        if(found==table.instances.end())throw DrawingOperationError("invalid_arguments","Family variant no longer exists.");
        apply_family_variant(part,table,*found);
    }
    auto next=target;clear(next,true);next.title_block_definition=target.title_block_definition;next.title_block_variant=variant;
    for(const auto& sketch:part.sketches) {
        const auto* container=part.find_container(sketch.owner_container_id);
        const auto* body=part.body_owner_for_object(sketch.owner_container_id);
        if(sketch.suppressed||(container&&container->suppressed)||(body&&body->suppressed))continue;
        if(!sketch.drawing_template||sketch.drawing_template->kind!="title_block")continue;
        drawing::append_title_block_sketch(next,sketch);
    }
    target=std::move(next);
}
void set_frame_variant(drawing::DrawingDocument& doc,const std::string& id,const std::string& variant) {
    auto& target=sheet(doc,id);
    auto part=embedded_drawing_part(target.frame_definition);
    const auto table=document::parse_family_table(part.family_table);document::validate_family_table(table,part.name);
    if(!variant.empty()) {
        const auto found=std::ranges::find(table.instances,variant,&document::FamilyInstance::id);
        if(found==table.instances.end())throw DrawingOperationError("invalid_arguments","Family variant no longer exists.");
        apply_family_variant(part,table,*found);
    }
    auto next=target;clear(next,false);next.frame_definition=target.frame_definition;next.frame_variant=variant;
    std::optional<drawing::SheetFormat> format;
    for(const auto& sketch:part.sketches) {
        const auto* container=part.find_container(sketch.owner_container_id);
        const auto* body=part.body_owner_for_object(sketch.owner_container_id);
        if(sketch.suppressed||(container&&container->suppressed)||(body&&body->suppressed)||
            !sketch.drawing_template||sketch.drawing_template->kind!="drawing_format")continue;
        const auto data=drawing::template_sketch_data(sketch);
        const auto size=drawing::sheet_format(data.at("Format").at("SheetFormat"));
        if(!size)throw DrawingOperationError("invalid_arguments","Invalid drawing sheet format or projection method.");
        const auto selected=*size;
        if(format&&*format!=selected)throw DrawingOperationError("invalid_arguments","Invalid drawing sheet format or projection method.");
        format=selected;drawing::DrawingSheet layer;layer.format=selected;drawing::load_template_data(layer,data,false);
        next.frame_lines.insert(next.frame_lines.end(),layer.frame_lines.begin(),layer.frame_lines.end());
        next.frame_texts.insert(next.frame_texts.end(),layer.frame_texts.begin(),layer.frame_texts.end());
        next.frame_circles.insert(next.frame_circles.end(),layer.frame_circles.begin(),layer.frame_circles.end());
        next.frame_trimming_marks=next.frame_trimming_marks||layer.frame_trimming_marks;
    }
    if(format)next.format=*format;
    target=std::move(next);
}
void load_drawing_template(drawing::DrawingDocument& doc,const std::string& id,const std::filesystem::path& path,bool title,const Workspace* live,const std::filesystem::path& drawing_path,const std::string& variant){
    auto& target=sheet(doc,id);auto next=target;
    auto ext=path.extension().string();std::ranges::transform(ext,ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(ext!=(title?".tblz":".frmz"))throw DrawingOperationError("unsupported_format","Use a native frmz frame or tblz title-block template.");
    if(title) {
        if(drawing::is_native_template_file(path)) {
            auto source=document::PartDocument::load(path);
            auto draft=doc;draft.find_sheet(id)->title_block_definition=source.serialized().dump();
            set_title_block_variant(draft,id,variant);next=*draft.find_sheet(id);
        } else {clear(next,true);drawing::load_title_block_template(next,path);}
        next.bom_source_document_id=next.selected_source_document_id.empty()?doc.source_document_id:next.selected_source_document_id;
        auto source_path=doc.data_source_path(next.bom_source_document_id);
        if(source_path.is_relative()&&!drawing_path.empty())source_path=drawing_path.parent_path()/source_path;
        next.bom_rows=build_bom_rows_for_source(next.bom_source_document_id,source_path,live);
        drawing::refresh_balloons(next);
    } else if(drawing::is_native_template_file(path)) {
        auto source=document::PartDocument::load(path);auto draft=doc;
        draft.find_sheet(id)->frame_definition=source.serialized().dump();set_frame_variant(draft,id,variant);next=*draft.find_sheet(id);
    } else {clear(next,false);drawing::load_frame_template(next,path);}
    validate_sheet_settings(sheet_settings(next));target=std::move(next);
}
std::pair<std::string,kernel::ViewerMesh> read_drawing_source(const Workspace* live,const std::filesystem::path& path,const std::string& expected){
    return detail::read_projection_source(live,path,expected,nullptr);
}
std::pair<std::string,kernel::ViewerMesh> detail::read_projection_source(const Workspace* live,
        const std::filesystem::path& path,const std::string& expected,AssemblyDrawingMetadata* metadata,
        const drawing::DrawingView* view) {
    const auto assembly_source=[&](const assembly::AssemblyDocument& doc,const std::filesystem::path& file){
        if(!view||view->explosion_id.empty())return drawing_assembly_mesh(doc,live,file,metadata);
        try {
            auto display=assembly::exploded_display(doc,view->explosion_id,view->explosion_step_id,view->before_explosion_step);
            return drawing_assembly_mesh(display,live,file,metadata);
        }catch(const std::invalid_argument&) {
            throw DrawingOperationError("explosion_reference","The exploded view, step or component is missing.");
        }
    };
    const auto checked=[&](std::string id,kernel::ViewerMesh mesh){
        if(!expected.empty()&&id!=expected)throw DrawingOperationError("source_identity","The drawing source file belongs to a different document.");
        // Drawing symbols have their own Show/Erase annotation contract. The
        // Part's flat-only presentation must not duplicate those strokes.
        std::erase_if(mesh.edges,[](const auto& edge){return edge.overlay&&edge.reference.semantic_key.starts_with("form:symbol:");});
        return std::pair{std::move(id),std::move(mesh)};
    };
    const auto part_source=[&](const Workspace& source,const std::string& id) {
        if(view&&!view->explosion_id.empty())throw DrawingOperationError("explosion_reference","The exploded view, step or component is missing.");
        auto mesh=source.authoritative_viewer_mesh(id);
        detail::prepare_sheet_drawing_seams(source.open_part(id)->session.document(),mesh);
        document::figure::hide_facets(mesh,source.open_part(id)->session.document(),true);
        return checked(id,std::move(mesh));
    };
    if(live){
        auto open=!expected.empty()&&live->find(expected)?std::optional<std::string>(expected):live->document_id_for_path(path);
        if(open && !expected.empty() && *open!=expected) {
            if(const auto* base=live->open_part(*open)) {
                std::vector<kernel::BodyResult> cache;auto member=family_part_source(base->session.document(),cache,expected);
                Workspace source;source.add_part(std::move(member),std::move(cache),base->path);
                return part_source(source,expected);
            }
            if(const auto* base=live->open_assembly(*open))return checked(expected,assembly_source(family_assembly_source(base->session.document(),expected),base->path));
        }
        if(open && (expected.empty()||*open==expected)){if(!live->open_part(*open)&&!live->open_assembly(*open))throw DrawingOperationError("unsupported_document","Drawing sources must be Parts or Assemblies.");if(const auto* assembly=live->open_assembly(*open))return checked(*open,assembly_source(assembly->session.document(),assembly->path));return part_source(*live,*open);}
    }
    auto ext=path.extension().string();std::ranges::transform(ext,ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    if(ext==".prtz"){
        std::vector<kernel::BodyResult> boundaries;auto part=family_part_source(document::PartDocument::load(path,&boundaries),boundaries,expected);
        if(boundaries.empty()&&!part.kernel_operations().empty())throw DrawingOperationError("uncalculated_source","The Part has no saved calculated model. Regenerate and save it first.");
        const auto id=part.document_id;
        if(!expected.empty()&&id!=expected)throw DrawingOperationError("source_identity","The drawing source file belongs to a different document.");
        // Use the same persisted Sketch, construction and datum packet as an
        // open source. This temporary workspace never creates a user tab.
        Workspace source;source.add_part(std::move(part),std::move(boundaries),path);
        return part_source(source,id);
    }
    if(ext==".asmz"){const auto assembly=read_family_assembly(live,path,expected);return checked(assembly.document_id,assembly_source(assembly,path));}
    throw DrawingOperationError("unsupported_format","Drawing sources must be native prtz or asmz files.");
}
}
