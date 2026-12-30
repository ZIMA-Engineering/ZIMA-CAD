#include <zima/drawing/drawing_payload.hpp>
#include <zima/workspace/native_documents.hpp>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <thread>
#include <zima/drawing/detail_view.hpp>
#include <zima/drawing/view_crop.hpp>
#include <zima/drawing/view_orientation.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <zima/workspace/drawing_view_operations.hpp>
#include <zima/workspace/drawing_projection.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include <zima/drawing/balloon.hpp>
#include <algorithm>
#include <cmath>
#include <zima/document/file_path.hpp>
namespace zima::workspace {
namespace {
void invalid_view() { throw DrawingOperationError("invalid_arguments","Invalid drawing view parameters."); }
void bounded(double value,double low,double high) { if(!std::isfinite(value)||value<low||value>high)invalid_view(); }
// Drawing measurements belong to their original projection plane. Keep model
// annotations and preserve the old document for the caller's Undo transaction.
void discard_reoriented_dimensions(const drawing::DrawingDocument& before,drawing::DrawingDocument& after) {
    for(auto& sheet:after.sheets)std::erase_if(sheet.dimensions,[&](const auto& dimension) {
        const auto* previous=before.find_view(dimension.view_id);
        const auto* current=after.find_view(dimension.view_id);
        return previous&&current&&!drawing::same_view_orientation(previous->camera,current->camera);
    });
}
}
std::string next_drawing_view_name(const drawing::DrawingDocument& document,const std::string& prefix) {
    std::set<std::string> names;std::size_t number=1;
    for(const auto& sheet:document.sheets)for(const auto& view:sheet.views){names.insert(view.name);++number;}
    while(names.contains(prefix+" "+std::to_string(number)))++number;
    return prefix+" "+std::to_string(number);
}
void validate_drawing_view(const drawing::DrawingView& view) {
    if(view.description_rows.size()!=3)invalid_view();
    std::set<int> description_kinds;
    for(const auto& row:view.description_rows) {
        if(int(row.kind)<0||int(row.kind)>2||!description_kinds.insert(int(row.kind)).second||row.text.size()>4096||
           std::ranges::any_of(row.text,[](unsigned char c){return c<32||c==127;})||
           row.color.size()!=7||row.color.front()!='#'||
           !std::ranges::all_of(row.color.substr(1),[](unsigned char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}))invalid_view();
        bounded(row.height,.5,100);
    }
    drawing::validate_view_crop(view);drawing::validate_view_breaks(view);
    if(view.inherit_parent_breaks&&(view.parent_view_id.empty()||view.detail_view||view.projection_direction==drawing::ProjectionDirection::None))invalid_view();
    if(view.id.empty()||view.name.empty()||view.name.size()>256||std::ranges::all_of(view.name,[](unsigned char c){return c==' ';})||
       std::ranges::any_of(view.name,[](unsigned char c){return c<32||c==127;}))invalid_view();
    bounded(view.x,-10000,10000);bounded(view.y,-10000,10000);bounded(view.scale,.001,1000);
    bounded(view.dimension_guide_count,0,100);bounded(view.dimension_guide_offset,0,1000);bounded(view.dimension_guide_spacing,.1,1000);
    if(view.orientation<drawing::ViewOrientation::Front||view.orientation>drawing::ViewOrientation::Isometric||
       view.display_style<drawing::DisplayStyle::VisibleEdges||view.display_style>drawing::DisplayStyle::Shaded||
       view.hidden_edge_style<drawing::HiddenEdgeStyle::Dashed||view.hidden_edge_style>drawing::HiddenEdgeStyle::Gray||
       view.tangent_edge_style<drawing::TangentEdgeStyle::Visible||view.tangent_edge_style>drawing::TangentEdgeStyle::Hidden||
       view.projection_direction<drawing::ProjectionDirection::None||view.projection_direction>drawing::ProjectionDirection::BottomRight)invalid_view();
    for(const auto& key:view.value_locks)if(key!="x"&&key!="y"&&key!="scale")invalid_view();
    const auto& c=view.camera;
    const auto dot=[](auto a,auto b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    for(const auto v:{c.horizontal,c.vertical,c.depth}) {for(double n:{v.x,v.y,v.z})bounded(n,-1.000001,1.000001);if(std::abs(dot(v,v)-1)>1e-6)invalid_view();}
    if(std::abs(dot(c.horizontal,c.vertical))>1e-6||std::abs(dot(c.horizontal,c.depth))>1e-6||std::abs(dot(c.vertical,c.depth))>1e-6)invalid_view();
    const kernel::Vec3 cross{c.horizontal.y*c.vertical.z-c.horizontal.z*c.vertical.y,c.horizontal.z*c.vertical.x-c.horizontal.x*c.vertical.z,c.horizontal.x*c.vertical.y-c.horizontal.y*c.vertical.x};
    if(std::abs(dot(cross,c.depth)-1)>1e-6)invalid_view();
}
drawing::Point2 projection_placement(drawing::ProjectionDirection direction,double distance) {
    constexpr double diagonal=.7071067811865475244;
    switch(direction) {
        case drawing::ProjectionDirection::Right:return {-distance,0};
        case drawing::ProjectionDirection::TopRight:return {-distance*diagonal,distance*diagonal};
        case drawing::ProjectionDirection::Top:return {0,distance};
        case drawing::ProjectionDirection::TopLeft:return {distance*diagonal,distance*diagonal};
        case drawing::ProjectionDirection::Left:return {distance,0};
        case drawing::ProjectionDirection::BottomLeft:return {distance*diagonal,-distance*diagonal};
        case drawing::ProjectionDirection::Bottom:return {0,-distance};
        case drawing::ProjectionDirection::BottomRight:return {-distance*diagonal,-distance*diagonal};
        case drawing::ProjectionDirection::None:return {};
    }
    invalid_view();return {};
}
void edit_drawing_view(drawing::DrawingDocument& document,const std::string& sheet_id,drawing::DrawingView accepted,bool creating,DrawingProjection& projection,bool pending_hatch) {
    if(creating&&!accepted.detail_view&&!accepted.parent_view_id.empty()&&
        !drawing::is_cardinal_projection(accepted.projection_direction))invalid_view();
    auto next=document;auto* sheet=next.find_sheet(sheet_id);
    if(!sheet)throw DrawingOperationError("sheet_not_found","The drawing sheet does not exist.");
    const auto found=std::ranges::find(sheet->views,accepted.id,&drawing::DrawingView::id);
    if(creating?next.find_view(accepted.id)!=nullptr:found==sheet->views.end())
        throw DrawingOperationError("view_not_found","The drawing view does not exist.");
    if(!creating&&found->parent_view_id!=accepted.parent_view_id)invalid_view();
    if(accepted.use_sheet_scale)accepted.scale=sheet->default_scale;
    validate_drawing_view(accepted);
    // Text-only edits consume the stored projection. No source load, projection,
    // section/hatch calculation or descendant refresh is required.
    if(!creating&&(accepted.description_rows!=found->description_rows||accepted.name!=found->name||accepted.show_caption!=found->show_caption)) {
        const auto geometry=[](const drawing::DrawingView& v) {
            return std::tie(v.source_document_id,v.source_path,v.parent_view_id,v.orientation,v.camera,v.projection_direction,
                v.display_style,v.hidden_edge_style,v.tangent_edge_style,v.show_thread_leadins,v.explosion_id,v.explosion_step_id,v.before_explosion_step,v.x,v.y,v.scale,v.use_sheet_scale,v.inherit_parent_breaks,
                v.section_id,v.section_parent_id,v.hidden_hatch_components,v.breaks,v.crop,v.section_hatch_crops,
                v.show_dimension_guides,v.dimension_guide_count,v.dimension_guide_offset,v.dimension_guide_spacing,
                v.show_section_label,v.value_locks,v.detail_view,v.show_detail_boundary,v.show_detail_label,v.detail_label_position,
                v.caption_position,v.section_label_position,v.section_marker_offsets,v.inherited_crops,v.section_display_reversed);
        };
        const auto sections=[](const drawing::DrawingView& v){return document::serialize_sections(v.section_markers)+
            document::serialize_sections(v.section_snapshot?std::vector{*v.section_snapshot}:std::vector<document::SectionDefinition>{});};
        if(geometry(accepted)==geometry(*found)&&sections(accepted)==sections(*found)) {
            found->name=accepted.name;found->show_caption=accepted.show_caption;found->description_rows=std::move(accepted.description_rows);
            document=std::move(next);return;
        }
    }
    if(!accepted.parent_view_id.empty()) {
        const auto parent=std::ranges::find(sheet->views,accepted.parent_view_id,&drawing::DrawingView::id);
        if(parent==sheet->views.end())throw DrawingOperationError("view_not_found","The parent drawing view is unavailable.");
        if(parent->id==accepted.id)throw DrawingOperationError("dependency_cycle","Drawing views contain a cyclic dependency.");
        if(!accepted.detail_view&&accepted.projection_direction==drawing::ProjectionDirection::None)invalid_view();
        accepted.source_document_id=parent->source_document_id;accepted.source_path=parent->source_path;
        accepted.explosion_id=parent->explosion_id;accepted.explosion_step_id=parent->explosion_step_id;accepted.before_explosion_step=parent->before_explosion_step;
        if(accepted.detail_view)drawing::refresh_detail_view(accepted,*parent);else accepted.camera=drawing::projected_camera(parent->camera,accepted.projection_direction,sheet->projection_method);
        drawing::refresh_inherited_view_breaks(accepted,*parent);
    }
    if(accepted.section_id.empty()) {accepted.section_snapshot.reset();accepted.section_parent_id.clear();}
    if(!accepted.detail_view)projection.project(accepted,{.pending_hatch=pending_hatch,.refresh_markers=true,.interactive=true});
    const double dx=creating?0:accepted.x-found->x,dy=creating?0:accepted.y-found->y;
    if(!accepted.detail_view&&!accepted.section_id.empty()&&accepted.section_parent_id.empty())for(auto& parent:sheet->views)
        if(parent.id!=accepted.id&&parent.source_document_id==accepted.source_document_id&&parent.section_id.empty()) {
            accepted.section_parent_id=parent.id;
            if(accepted.section_snapshot&&std::ranges::none_of(parent.section_markers,[&](const auto& s){return s.id==accepted.section_id;}))parent.section_markers.push_back(*accepted.section_snapshot);
            break;
        }
    const auto id=accepted.id;
    if(creating)sheet->views.push_back(accepted);else *found=accepted;
    std::set<std::string> refreshed{id};
    const auto children=[&](const auto& self,const drawing::DrawingView& parent,std::size_t depth)->void {
        if(depth>256)throw DrawingOperationError("dependency_limit","The drawing projection hierarchy is too deep.");
        for(auto& child:sheet->views)if(child.parent_view_id==parent.id) {
            if(!refreshed.insert(child.id).second)throw DrawingOperationError("dependency_cycle","Drawing views contain a cyclic dependency.");
            child.source_document_id=parent.source_document_id;child.source_path=parent.source_path;
            child.explosion_id=parent.explosion_id;child.explosion_step_id=parent.explosion_step_id;child.before_explosion_step=parent.before_explosion_step;
            if(child.detail_view)drawing::refresh_detail_view(child,parent);else child.camera=drawing::projected_camera(parent.camera,child.projection_direction,sheet->projection_method);
            drawing::refresh_inherited_view_breaks(child,parent);
            child.x+=dx;child.y+=dy;validate_drawing_view(child);
            if(!child.detail_view)projection.project(child,{.refresh_markers=true,.interactive=true});self(self,child,depth+1);
        }
    };
    children(children,*next.find_view(id),0);
    if(next.source_document_id.empty()) {
        next.source_document_id=accepted.source_document_id;next.source_path=accepted.source_path;
        next.source_name=document::path_to_utf8(accepted.source_path.stem());
    }
    if(sheet->bom_source_document_id.empty()&&sheet->title_block_fields.empty()&&sheet->title_block_texts.empty()&&sheet->title_block_lines.empty()) {
        sheet->bom_source_document_id=next.source_document_id;
        auto source_view=accepted;source_view.source_document_id=next.source_document_id;
        source_view.source_path=next.source_path;
        sheet->bom_rows=projection.source(source_view).bom;
        if(next.source_name.empty()&&!sheet->bom_rows.empty())next.source_name=sheet->bom_rows.front().name;
    }
    if(!accepted.detail_view&&accepted.section_snapshot)for(auto& s:next.sheets)for(auto& other:s.views)
        if(!other.detail_view&&other.source_document_id==accepted.source_document_id&&other.section_id==accepted.section_id) {
            other.section_snapshot=accepted.section_snapshot;
            projection.project(other,{.pending_hatch=pending_hatch,.interactive=true});refreshed.insert(other.id);
        }
    // Section settings can also refresh a different source view. Update its
    // details after all section projections, including nested details.
    for(auto& s:next.sheets) {
        std::set<std::string> visiting,complete;
        const auto refresh_detail=[&](const auto& self,drawing::DrawingView& view)->void {
            if(!view.detail_view||complete.contains(view.id))return;
            if(!visiting.insert(view.id).second)throw DrawingOperationError("dependency_cycle","Drawing views contain a cyclic dependency.");
            auto parent=std::ranges::find(s.views,view.parent_view_id,&drawing::DrawingView::id);
            if(parent==s.views.end())throw DrawingOperationError("view_not_found","The parent drawing view is unavailable.");
            self(self,*parent);
            if(refreshed.contains(parent->id)){drawing::refresh_detail_view(view,*parent);refreshed.insert(view.id);}
            visiting.erase(view.id);complete.insert(view.id);
        };
        for(auto& view:s.views)refresh_detail(refresh_detail,view);
    }
    discard_reoriented_dimensions(document,next);
    for(auto& s:next.sheets)for(auto& dimension:s.dimensions)if(refreshed.contains(dimension.view_id)) {
        if(const auto* before=document.find_view(dimension.view_id))
            drawing::retain_drawing_dimension_clearance(*before,*next.find_view(dimension.view_id),dimension);
        drawing::refresh_drawing_dimension(*next.find_view(dimension.view_id),dimension);
    }
    for(auto& s:next.sheets)drawing::refresh_balloons(s);
    next.sources=next.data_sources();
    document=std::move(next);
}
std::size_t regenerate_drawing_views(drawing::DrawingDocument& document,const Workspace* live,const std::filesystem::path& document_path) {
    auto next=document;
    DrawingProjection projection(live,document_path);
    std::size_t count=0;
    for(auto& sheet:next.sheets) {
        // Parent-first, independent of file order, with an explicit cycle guard.
        std::map<std::string,int> visit;
        const auto refresh=[&](const auto& self,drawing::DrawingView& view,std::size_t depth)->void {
            if(depth>256)throw DrawingOperationError("dependency_limit","The drawing projection hierarchy is too deep.");
            auto& state=visit[view.id];if(state==2)return;
            if(state==1)throw DrawingOperationError("dependency_cycle","Drawing views contain a cyclic dependency.");
            state=1;
            if(!view.parent_view_id.empty()) {
                const auto parent=std::ranges::find(sheet.views,view.parent_view_id,&drawing::DrawingView::id);
                if(parent==sheet.views.end())throw DrawingOperationError("view_not_found","The parent drawing view is unavailable.");
                if(parent->source_document_id!=view.source_document_id)throw DrawingOperationError("source_identity","A projected view must use its parent source document.");
                self(self,*parent,depth+1);
                if(view.detail_view)drawing::refresh_detail_view(view,*parent);else view.camera=drawing::projected_camera(parent->camera,view.projection_direction,sheet.projection_method);
                drawing::refresh_inherited_view_breaks(view,*parent);
            }
            if(!view.detail_view)projection.project(view,{.refresh_markers=true,.require_geometry=false,.interactive=true});
            for(auto& dimension:sheet.dimensions)if(dimension.view_id==view.id) {
                if(const auto* before=document.find_view(view.id))drawing::retain_drawing_dimension_clearance(*before,view,dimension);
                drawing::refresh_drawing_dimension(view,dimension);
            }
            state=2;++count;
        };
        for(auto& view:sheet.views)refresh(refresh,view,0);
        if(!sheet.bom_source_document_id.empty()) {
            auto source_path=next.data_source_path(sheet.bom_source_document_id);
            if(!source_path.empty()&&source_path.is_relative()&&!document_path.empty())
                source_path=document_path.parent_path()/source_path;
            sheet.bom_rows=build_bom_rows_for_source(
                sheet.bom_source_document_id,source_path,live);
        }
    }
    for(auto& s:next.sheets)drawing::refresh_balloons(s);
    next.sources=next.data_sources();
    discard_reoriented_dimensions(document,next);
    document=std::move(next);return count;
}
std::vector<std::string> delete_drawing_view(drawing::DrawingDocument& document,const std::string& id) {
    if(!document.find_view(id))throw DrawingOperationError("view_not_found","The drawing view does not exist.");
    document.sources=document.data_sources();
    std::set<std::string> removed{id};std::vector<std::string> order{id};
    for(std::size_t i=0;i<order.size();++i)for(const auto& sheet:document.sheets)for(const auto& view:sheet.views)
        if(view.parent_view_id==order[i]&&removed.insert(view.id).second)order.push_back(view.id);
    for(auto& sheet:document.sheets) {
        std::erase_if(sheet.views,[&](const auto& view){return removed.contains(view.id);});
        std::erase_if(sheet.balloons,[&](const auto& b){return removed.contains(b.view_id);});
        std::erase_if(sheet.dimensions,[&](const auto& dimension){return removed.contains(dimension.view_id);});
        // A section is an independent source view; only its removed trace link ends.
        for(auto& view:sheet.views)if(removed.contains(view.section_parent_id))view.section_parent_id.clear();
    }
    return order;
}
}

// Opening a native Drawing with linked models is a workspace operation. Use
// one private source session across sheets without updating any open tabs.
namespace zima::drawing {
DrawingDocument DrawingDocument::load(const std::filesystem::path& path) {
    return detail::load_drawing_if(path,{}).value();
}

std::optional<DrawingDocument> detail::load_drawing_if(const std::filesystem::path& path,
        const std::function<bool(const DrawingDocument&)>& accept) {
    const auto started=std::chrono::steady_clock::now();
    const auto stamp=[&](const char* stage) {
        if(std::getenv("ZIMA_DRAWING_PROFILE_NATIVE"))
            std::fprintf(stderr,"drawing reopen %s %.3f ms\n",stage,
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    };
    detail::LinkedViews linked;
    auto document=detail::read_drawing_payload(path,linked);
    if(accept&&!accept(document))return std::nullopt;
    std::map<std::string,std::shared_ptr<const workspace::DrawingProjection::Source>> sources;
    if(linked.empty()) {
        detail::rebuild_open_views(document,linked);
        return document;
    }
    stamp("payload");
    std::future<void> rendering;
    {
        // Resolve native files in order. Workers only consume immutable packets,
        // never the workspace, its dependency caches or the live document.
        workspace::Workspace models;
        std::set<std::filesystem::path> opened;
        for(const auto& sheet:document.sheets)for(const auto& view:sheet.views) {
            if(!linked.contains(view.id))continue;
            auto file=view.source_path;
            if(file.is_relative())file=path.parent_path()/file;
            auto ext=file.extension().string();
            std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
            if(ext==".asmz"&&opened.insert(file.lexically_normal()).second) {
                auto prepared=workspace::read_native_document(file);
                if(prepared.id()==view.source_document_id)
                    (void)workspace::insert_native_document(models,std::move(prepared));
            }
        }
        stamp("models");
        workspace::DrawingProjection projection(&models,path);
        std::size_t largest=0;
        for(auto& sheet:document.sheets)for(auto& view:sheet.views) {
            if(!linked.contains(view.id))continue;
            auto source=projection.shared_source(view);
            if(source->document_id!=view.source_document_id)
                throw workspace::DrawingOperationError("source_identity","Zdroj výkresu patří jinému dokumentu.");
            view.output_source={source,&source->mesh};
            largest=std::max(largest,source->mesh.triangles.size()/3+source->mesh.edges.size());
            sources.emplace(view.id,std::move(source));
        }
        stamp("sources ready");
        // Start projecting only after source assembly and annotation work
        // has finished. Release the temporary sessions during projection.
        const bool overlap=largest>=10000&&std::thread::hardware_concurrency()>=4;
        rendering=std::async(overlap?std::launch::async|std::launch::deferred:std::launch::deferred,
            [&]{detail::rebuild_open_views(document,linked);});
    }
    stamp("models released");
    rendering.get();
    stamp("cameras");
    for(auto& sheet:document.sheets) {
        bool refreshed=false;
        for(auto& view:sheet.views) {
            if(!linked.contains(view.id))continue;
            const auto& source=*sources.at(view.id);
            workspace::DrawingProjection::refresh_references(view,source);
            if(sheet.bom_source_document_id==source.document_id)sheet.bom_rows=source.bom;
            detail::PaperLayout layout(view);
            const auto& clearances=linked.at(view.id);
            for(auto& dimension:sheet.dimensions)if(dimension.view_id==view.id) {
                if(const auto c=clearances.find(dimension.id);c!=clearances.end())
                    layout.restore(dimension,c->second);
                refresh_drawing_dimension(view,dimension);
            }
            refreshed=true;
        }
        if(refreshed)refresh_balloons(sheet);
    }
    document.synchronize_dimension_identifiers();
    stamp("references");
    return document;
}
}
