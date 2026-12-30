#include <zima/kernel/annotation_layout.hpp>
#include <zima/document/file_path.hpp>
#include "../../../common/interaction_colors.hpp"
#include <zima/drawing_render/crop_path.hpp>
#include "../../../common/technical_font.hpp"
#include <zima/drawing/view_orientation.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <zima/drawing/annotation_guides.hpp>
#include <zima/drawing_render/sheet_renderer.hpp>
#include <zima/drawing_render/chain_dimension_layout.hpp>
#include <zima/drawing_render/symmetric_dimension_layout.hpp>
#include <zima/drawing/balloon.hpp>
#include <zima/viewer/dimension_text_layer.hpp>
#include <zima/viewer/embedded_image.hpp>
#include <zima/viewer/annotation_arrow.hpp>
#include "drawing_annotation_layout.hpp"
#include "drawing_shading.hpp"
#include "drawing_depth_view.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QPainterPathStroker>
#include <QTextLayout>
#include <QGlyphRun>
#include <QRawFont>
#include <QPaintEngine>
#include <limits>
namespace zima::drawing_render {
using app::model_annotation_key;
using app::model_annotation_layout;
using app::drawing_shaded_fill;
QString drawing_font_family() {
    return zima::technical_font_family();
}

QColor SheetRenderer::annotation_color(const AnnotationKey& key,QColor normal,bool printing)const{
        if(printing)return normal;
        const auto same=[&](const auto& candidate){
            if(!candidate||candidate->kind!=key.kind||candidate->view!=key.view)return false;
            if(candidate->id==key.id&&(candidate->branch.empty()||candidate->branch==key.branch))return true;
            if(candidate->kind==AnnotationKind::Dimension&&candidate->end%3==1&&sheet_) {
                const auto a=std::ranges::find(sheet_->dimensions,candidate->id,&drawing::DrawingDimension::id);
                const auto b=std::ranges::find(sheet_->dimensions,key.id,&drawing::DrawingDimension::id);
                return a!=sheet_->dimensions.end()&&b!=sheet_->dimensions.end()&&!a->chain_group.empty()&&a->chain_group==b->chain_group;
            }
            return false;
        };
        if(entity_selected(key)||same(selected_annotation_))return interaction::selected;if(same(hovered_annotation_))return interaction::hover;return normal;
    }
QRectF SheetRenderer::model_bounds(const drawing::DrawingView& view) const {
    const auto found=bounds_cache_.find(view.id);
    if(found!=bounds_cache_.end()&&found->second.edges.shares_with(view.projected_edges)&&
            found->second.triangles.shares_with(view.projected_triangles))return found->second.bounds;
    bool first=true;QRectF bounds;
    const auto include=[&](drawing::Point2 p){
        if(first){bounds=QRectF(p.x,p.y,0,0);first=false;}
        else bounds=QRectF(QPointF(std::min(bounds.left(),p.x),std::min(bounds.top(),p.y)),
            QPointF(std::max(bounds.right(),p.x),std::max(bounds.bottom(),p.y)));
    };
    for(const auto& edge:view.projected_edges)for(auto point:edge.points)include(point);
    for(const auto& triangle:view.projected_triangles)for(auto point:triangle.points)include(point);
    // Keep ownership, not a raw address: replacement geometry cannot masquerade
    // as a previous allocation after Undo, regeneration or document reopening.
    if(found==bounds_cache_.end()&&bounds_cache_.size()>=32)bounds_cache_.erase(bounds_cache_.begin());
    bounds_cache_[view.id]={view.projected_edges,view.projected_triangles,bounds};
    return bounds;
}
QRectF SheetRenderer::view_bounds_at(const zima::drawing::DrawingView& view,double zoom,QPointF origin) const {
        if(preview_frame_bounds_&&preview_&&preview_->id==view.id) {
            const auto& b=*preview_frame_bounds_;
            return {origin.x()+(sheet_->width_mm()-view.x+b.left()*view.scale)*zoom,
                origin.y()+(sheet_->height_mm()-view.y-b.bottom()*view.scale)*zoom,b.width()*view.scale*zoom,b.height()*view.scale*zoom};
        }
        if(view.crop)return crop_screen_path(view,{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom},zoom*view.scale).boundingRect();
        if(view.breaks.empty()) {
            const auto b=model_bounds(view);
            return {origin.x()+(sheet_->width_mm()-view.x+b.left()*view.scale)*zoom,
                origin.y()+(sheet_->height_mm()-view.y-b.bottom()*view.scale)*zoom,
                b.width()*view.scale*zoom,b.height()*view.scale*zoom};
        }
        bool first = true; double xmin{}, xmax{}, ymin{}, ymax{};
        const auto include = [&](const zima::drawing::Point2& point) {
            const auto screen = QPointF(origin.x()+(sheet_->width_mm()-view.x+point.x*view.scale)*zoom,origin.y()+(sheet_->height_mm()-view.y-point.y*view.scale)*zoom);
            if (first) { xmin=xmax=screen.x(); ymin=ymax=screen.y(); first=false; }
            else { xmin=std::min(xmin,screen.x()); xmax=std::max(xmax,screen.x());
                   ymin=std::min(ymin,screen.y()); ymax=std::max(ymax,screen.y()); }
        };
        for(const auto& edge:drawing::broken_edges(view))for(auto point:edge.points)include(point);
        for(const auto& triangle:drawing::broken_triangles(view))for(auto point:triangle.points)include(point);
        if (first) include({});
        return QRectF(QPointF(xmin,ymin),QPointF(xmax,ymax));
    }
QString SheetRenderer::description_text(const drawing::DrawingView& view,const drawing::ViewDescriptionRow& row)const {
    if(row.kind==drawing::ViewDescriptionKind::Name)return QString::fromStdString(view.name);
    if(row.kind==drawing::ViewDescriptionKind::Scale)return view.scale>=1?QStringLiteral("M%1:1").arg(view.scale,0,'g',6):QStringLiteral("M1:%1").arg(1/view.scale,0,'g',6);
    drawing::TitleBlockField field;field.expression=row.text;
    if(const auto found=view_description_contexts_.find(view.id);found!=view_description_contexts_.end())
        return QString::fromStdString(drawing::resolve_title_block_text(field,found->second,*sheet_));
    drawing::TitleBlockContext context;context.file_stem=document::path_to_utf8(view.source_path.stem());
    return QString::fromStdString(drawing::resolve_title_block_text(field,context,*sheet_));
}
QString SheetRenderer::label_text(const zima::drawing::DrawingView& view,bool section,bool printing)const{
        if(section?(!view.show_section_label||view.section_id.empty()||!view.section_snapshot):!view.show_caption)return {};
        QString value;
        if(section)value=QString::fromStdString(view.section_snapshot->name);
        else for(const auto& row:view.description_rows)if(row.visible){const auto text=description_text(view,row);if(!text.isEmpty()){if(!value.isEmpty())value+='\n';value+=text;}}
        return section&&!printing&&value.trimmed().isEmpty()?QStringLiteral("-"):value;
    }
QRectF SheetRenderer::label_bounds(const zima::drawing::DrawingView& view,bool section,double zoom,QPointF origin)const{
        const auto text=label_text(view,section);if(text.isEmpty())return {};
        if(!section) {
            QFont font(drawing_font_family());font.setPixelSize(1000);const QFontMetricsF metrics(font);
            double width=0,height=0;
            for(const auto& row:view.description_rows)if(row.visible&&!description_text(view,row).isEmpty()) {
                width=std::max(width,metrics.horizontalAdvance(description_text(view,row))*row.height/metrics.capHeight());
                height+=row.height+2;
            }
            if(height==0)return {};
            const auto bounds=view_bounds_at(view,zoom,origin);
            const auto position=view.caption_position;
            const QPointF center=position?QPointF(origin.x()+(sheet_->width_mm()-view.x+position->x)*zoom,origin.y()+(sheet_->height_mm()-view.y-position->y)*zoom)
                :QPointF(bounds.center().x(),bounds.bottom()+(3+height/2)*zoom);
            return {center.x()-(width+2)*zoom/2,center.y()-height*zoom/2,(width+2)*zoom,height*zoom};
        }
        QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);const QFontMetricsF metrics(font);
        const auto bounds=view_bounds_at(view,zoom,origin);const auto& position=section?view.section_label_position:view.caption_position;
        const bool both=view.show_caption&&view.show_section_label&&!view.section_id.empty()&&view.section_snapshot;
        const QPointF center=position?QPointF(origin.x()+(sheet_->width_mm()-view.x+position->x)*zoom,origin.y()+(sheet_->height_mm()-view.y-position->y)*zoom)
            :QPointF(bounds.center().x(),bounds.top()-(6.5+(!section&&both?8:0))*zoom);
        const double height=5.0;
        const double width=std::max(1.0,metrics.horizontalAdvance(text))*height*zoom/metrics.capHeight();
        return QRectF(center.x()-width/2-zoom,center.y()-(height+2)*zoom/2,width+2*zoom,(height+2)*zoom);
    }
void SheetRenderer::paint_sheet(QPainter& painter,double zoom,QPointF origin,bool printing) {
        const bool profile=qEnvironmentVariableIsSet("ZIMA_DRAWING_PROFILE_SHEET");
        QElapsedTimer paint_timer;if(profile)paint_timer.start();
        const auto stamp=[&](const char* stage){if(profile)std::fprintf(stderr,"drawing sheet %s engine=%d printing=%d %.3f ms\n",stage,int(painter.paintEngine()->type()),int(printing),paint_timer.nsecsElapsed()/1e6);};
        struct PaintEnd {const decltype(stamp)& report;~PaintEnd(){report("end");}} paint_end{stamp};
        if(!sheet_)return;
        const auto* dimension_preview=pending_dimension();
        if(!printing){annotation_handles_.clear();witness_handles_.clear();}
        const auto width=[&](bool thick){return printing?zoom*(thick?sheet_->thick_line_mm:sheet_->thin_line_mm):1.0;};
        const auto ink=printing?QColor(Qt::black):QColor(Qt::white);
        std::vector<viewer::DimensionTextLabel> dimension_texts;
        std::vector<const zima::drawing::DrawingView*> views;
        for(const auto& view:sheet_->views)if(printing||!preview_||preview_->id!=view.id) {
            const auto staged=staged_model_previews_.find(view.id);
            views.push_back(!printing&&staged!=staged_model_previews_.end()?&staged->second:&view);
        }
        if(!printing&&preview_&&!preview_frame_bounds_)views.push_back(&*preview_);
        std::vector<drawing::DrawingView> output_views;output_views.reserve(views.size());
        if(printing)for(auto& view:views)if(view->output_source){output_views.push_back(*view);drawing::prepare_output_view(output_views.back());view=&output_views.back();}
        const QRectF paper(origin.x(), origin.y(), sheet_->width_mm() * zoom,
                           sheet_->height_mm() * zoom);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QFont annotation_font(drawing_font_family());annotation_font.setWeight(QFont::Normal);annotation_font.setPixelSize(std::max(1,static_cast<int>(3.5*zoom)));painter.setFont(annotation_font);
        painter.setPen(QPen(QColor("#808080"), 1.0));
        if(!printing&&show_paper_border_)painter.drawRect(paper);
        painter.setPen(QPen(ink,width(false)));
        const auto screen=[&](const zima::drawing::Point2& point) {
            return QPointF(origin.x()+sheet_->width_mm()*zoom-point.x*zoom,
                           origin.y()+sheet_->height_mm()*zoom-point.y*zoom);
        };
        const auto pen_color=[&](zima::drawing::DrawingPen pen) {
            if(printing)return QColor(Qt::black);
            return pen==zima::drawing::DrawingPen::Red?QColor("#FF0000"):pen == zima::drawing::DrawingPen::Yellow ? QColor("#E6C85C")
                : pen == zima::drawing::DrawingPen::Green ? QColor("#4DD811") : QColor("#FFFFFF");
        };
        if (sheet_->frame_lines.empty()) {
            const double frame = 10.0 * zoom;
            painter.drawRect(paper.adjusted(frame, frame, -frame, -frame));
        }
        if(!printing)field_regions_.clear();
        const auto draw_handle=[&](QPointF point,bool selected) {
            painter.save();painter.setPen(Qt::NoPen);
            painter.setBrush(selected?QColor("#D05CFF"):interaction::hover);
            // Same 4.5 logical-pixel radius as ordinary Sketcher point markers.
            painter.drawEllipse(point,4.5,4.5);painter.restore();
        };
        const auto draw_text=[&](const zima::drawing::TemplateText& text) {
            auto value=QString::fromStdString(text.text);
            if(value.trimmed().isEmpty()){if(printing)return;value=QStringLiteral("-");}
            const bool selected=!printing&&!text.field_id.empty()&&(selected_field_==text.field_id||entity_selected({AnnotationKind::Text,{},text.field_id,0}));
            const bool hovered=!printing&&!text.field_id.empty()&&hovered_field_==text.field_id;
            painter.save();painter.setPen(selected?interaction::selected:hovered?interaction::hover:pen_color(text.pen));
            QFont font(QString::fromStdString(text.font));font.setWeight(QFont::Normal);font.setPixelSize(1000);painter.setFont(font);
            const QFontMetricsF metrics(font);
            const auto lines=value.split('\n',Qt::KeepEmptyParts);
            QRectF ink;const double spacing=metrics.lineSpacing();
            for(qsizetype i=0;i<lines.size();++i) {
                auto bounds=metrics.tightBoundingRect(lines[i].isEmpty()?QStringLiteral(" "):lines[i]);
                bounds.translate(0,i*spacing);ink=ink.isNull()?bounds:ink.united(bounds);
            }
            const auto anchor=screen(text.position);
            const double scale=text.height/std::max(1.0,metrics.capHeight());
            // Calibrate the font's existing stem before adding/removing weight.
            // Stroking a filled glyph with the full pen width would count its
            // native thickness twice. A mid-height I slice excludes serifs.
            double weight_delta=0;
            if(printing&&!native_text_output_) {
                QPainterPath stem;stem.addText(QPointF{},font,QStringLiteral("I"));
                QPainterPath slice;slice.addRect(QRectF(stem.boundingRect().left()-1,-metrics.capHeight()*.5,stem.boundingRect().width()+2,.01));
                const double native_width=stem.intersected(slice).boundingRect().width();
                if(native_width>0)weight_delta=drawing::drawing_pen_width_mm(*sheet_,text.pen)/scale-native_width;
            }
            const double angle=text.angle*3.141592653589793/180.0,flip=text.flipped?-1:1;
            const QPointF x=screen({text.position.x+flip*std::cos(angle)*scale,text.position.y+flip*std::sin(angle)*scale})-anchor;
            const QPointF y=screen({text.position.x+std::sin(angle)*scale,text.position.y-std::cos(angle)*scale})-anchor;
            const QTransform transform(x.x(),x.y(),y.x(),y.y(),anchor.x(),anchor.y());
            painter.setTransform(transform,true);
            auto alignment=QString::fromStdString(text.alignment).toLower();
            const double dx=alignment=="center"?-ink.center().x():alignment=="right"?-ink.right():-ink.left();
            const double dy=text.vertical_alignment=="top"?-ink.top():text.vertical_alignment=="middle"||text.vertical_alignment=="center"?-ink.center().y():text.vertical_alignment=="baseline"?0:-ink.bottom();
            for(qsizetype i=0;i<lines.size();++i) {
                const auto bounds=metrics.tightBoundingRect(lines[i]);
                const double line_dx=alignment=="center"?-bounds.center().x():alignment=="right"?-bounds.right():-bounds.left();
                const QPointF baseline(line_dx,dy+i*spacing);
                if(std::abs(weight_delta)>.01) {
                    QPainterPathStroker stroker;stroker.setWidth(std::abs(weight_delta));stroker.setJoinStyle(Qt::RoundJoin);
                    // Keep shaping/kerning, but adjust each glyph around its
                    // own origin. A boolean operation on a long multi-glyph
                    // path can lose complete disconnected glyphs (e.g. T/H).
                    QTextLayout layout(lines[i],font);QTextOption option;option.setWrapMode(QTextOption::NoWrap);layout.setTextOption(option);
                    layout.beginLayout();auto line=layout.createLine();
                    if(line.isValid()){line.setLineWidth(1e9);line.setPosition({baseline.x(),baseline.y()-line.ascent()});}
                    layout.endLayout();
                    for(const auto& run:layout.glyphRuns()) {
                        const auto indexes=run.glyphIndexes();const auto positions=run.positions();const auto raw=run.rawFont();
                        for(qsizetype glyph=0;glyph<indexes.size();++glyph) {
                            const auto path=raw.pathForGlyph(indexes[glyph]);
                            const auto outline=stroker.createStroke(path);
                            const auto weighted=weight_delta>0?path.united(outline):path.subtracted(outline);
                            painter.save();painter.translate(positions[glyph]);painter.fillPath(weighted,painter.pen().color());painter.restore();
                        }
                    }
                } else painter.drawText(baseline,lines[i]);
            }
            painter.restore();
            if(!printing&&!text.field_id.empty()) {
                const auto polygon=transform.map(QPolygonF(ink.translated(dx,dy).adjusted(-60,-60,60,60)));
                field_regions_.push_back({text.field_id,polygon});
                if(text.field_id.starts_with("text:")&&selected) {
                    draw_handle(anchor,true);
                    field_regions_.push_back({text.field_id,QPolygonF(QRectF(anchor-QPointF(7,7),QSizeF(14,14)))});
                }
                // Fixed title-block fields remain ordinary text selection.
            }
        };
        const auto pen_width=[&](zima::drawing::DrawingPen pen){return printing?zoom*zima::drawing::drawing_pen_width_mm(*sheet_,pen):1.0;};
        const auto draw_template=[&](const auto& lines,const auto& texts,const auto& circles) {
            for(const auto& line:lines) {
                const auto first=screen(line.first),second=screen(line.second);
                const bool selected=!printing&&!line.field_id.empty()&&selected_field_==line.field_id;
                const bool hovered=!printing&&!line.field_id.empty()&&hovered_field_==line.field_id;
                QPen pen(selected?interaction::selected:hovered?interaction::hover:pen_color(line.pen),line.centerline?(printing?zoom*sheet_->thin_line_mm:1.0):pen_width(line.pen));
                if(line.centerline)pen.setDashPattern({2*zoom/pen.widthF(),.4*zoom/pen.widthF(),.2*zoom/pen.widthF(),.4*zoom/pen.widthF()});
                painter.setPen(pen);painter.drawLine(first,second);
                if(!printing&&!line.field_id.empty()) {
                    const auto delta=second-first;const auto length=std::hypot(delta.x(),delta.y());
                    if(length>1e-9) {const QPointF normal(-delta.y()*4/length,delta.x()*4/length);
                        QPolygonF hit;hit<<first+normal<<second+normal<<second-normal<<first-normal;
                        field_regions_.push_back({line.field_id,hit});}
                }
            }
            for(const auto& circle:circles){painter.setPen(QPen(pen_color(circle.pen),pen_width(circle.pen)));painter.setBrush(Qt::NoBrush);painter.drawEllipse(screen(circle.center),circle.radius*zoom,circle.radius*zoom);}
            for(const auto& text:texts)draw_text(text);
        };
        draw_template(sheet_->frame_lines,sheet_->frame_texts,sheet_->frame_circles);
        if(sheet_->frame_trimming_marks) {
            // ISO 5457: two overlapping 10 x 5 mm rectangles at each
            // trimmed-sheet corner; fixed paper size, independent of scale.
            painter.save();painter.setPen(Qt::NoPen);painter.setBrush(ink);
            for(double x:{0.,sheet_->width_mm()})for(double y:{0.,sheet_->height_mm()}) {
                const double dx=x==0?1:-1,dy=y==0?1:-1;
                painter.drawRect(QRectF(screen({x,y}),screen({x+dx*10,y+dy*5})).normalized());
                painter.drawRect(QRectF(screen({x,y}),screen({x+dx*5,y+dy*10})).normalized());
            }
            painter.restore();
        }
        if(printing||!layout_cache_)layout_cache_=zima::drawing::title_block_layout(*sheet_,title_block_context_.value_or(zima::drawing::TitleBlockContext{}));
        const auto& layout=*layout_cache_;
        if(!printing)title_targets_=layout.edit_targets;
        for(const auto& image:layout.images) {
            if(!image.visible)continue;
            QPolygonF target;for(const auto& point:image.corners())target<<screen({point[0],point[1]});
            painter.save();painter.setOpacity(image.opacity);
            zima::viewer::paint_embedded_image(painter,image.data_base64,image.format,target);
            painter.restore();
        }
        draw_template(layout.lines,layout.texts,layout.circles);
        stamp("template");
        for (const auto* rendered_view : views) {
            if(!printing&&rendered_view->output_source)continue;
            auto geometry = rendered_view->breaks.empty()?std::optional<drawing::DrawingView>{}:std::optional(*rendered_view);
            if(geometry){geometry->projected_edges=drawing::broken_edges(*rendered_view);geometry->projected_triangles=drawing::broken_triangles(*rendered_view);}
            const auto& view = geometry?*geometry:*rendered_view;
            if (view.display_style != zima::drawing::DisplayStyle::ShadedWithEdges && view.display_style != zima::drawing::DisplayStyle::Shaded) continue;
            bool first=true;QRectF model_bounds;
            for(const auto& triangle:view.projected_triangles)for(const auto& point:triangle.points) {
                const QPointF p(point.x,point.y);
                if(first){model_bounds=QRectF(p,p);first=false;}
                else model_bounds=QRectF(QPointF(std::min(model_bounds.left(),p.x()),std::min(model_bounds.top(),p.y())),
                    QPointF(std::max(model_bounds.right(),p.x()),std::max(model_bounds.bottom(),p.y())));
            }
            const QRectF target(origin.x()+(sheet_->width_mm()-view.x+model_bounds.left()*view.scale)*zoom,
                origin.y()+(sheet_->height_mm()-view.y-model_bounds.bottom()*view.scale)*zoom,
                model_bounds.width()*view.scale*zoom,model_bounds.height()*view.scale*zoom);
            const double resolution=zoom*view.scale*(printing?1.0:2.0);
            auto& cached=shaded_cache_[view.id];
            if(!view.breaks.empty()||cached.image.isNull()||cached.resolution!=resolution||cached.bounds!=model_bounds||!cached.triangles.shares_with(view.projected_triangles)) {
                if(!printing)cached.image=app::drawing_depth_view().render(view,model_bounds,resolution,zoom,ink,QColor("#666666"),width(true),width(false),true);
                if(printing||cached.image.isNull())cached.image=drawing_shaded_fill(view,model_bounds,resolution);
                cached.resolution=resolution;cached.bounds=model_bounds;cached.triangles=view.projected_triangles;
            }
            painter.setRenderHint(QPainter::SmoothPixmapTransform,true);
            painter.save();if(view.crop)painter.setClipPath(crop_screen_path(view,{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom},zoom*view.scale),Qt::IntersectClip);
            painter.drawImage(target,cached.image);painter.restore();

        }
        painter.setBrush(Qt::NoBrush);
        for (const auto* rendered_view : views) {
            auto geometry = rendered_view->breaks.empty()?std::optional<drawing::DrawingView>{}:std::optional(*rendered_view);
            if(geometry){geometry->projected_edges=drawing::broken_edges(*rendered_view);geometry->projected_triangles=drawing::broken_triangles(*rendered_view);}
            const auto& view = geometry?*geometry:*rendered_view;
            painter.save();if(view.crop)painter.setClipPath(crop_screen_path(view,{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom},zoom*view.scale),Qt::IntersectClip);
            bool depth_rendered=false;
            std::optional<drawing::DrawingView> software_view;
            if(!printing&&view.output_source) {
                auto bounds=model_bounds(view);
                const double pixels=zoom*view.scale;bounds.adjust(-2/pixels,-2/pixels,2/pixels,2/pixels);
                const auto color=ink;
                const double device_scale=painter.device()->devicePixelRatioF();
                // Rasterize only the visible viewport. Rendering the complete
                // off-screen model at high zoom needlessly hits the image cap,
                // shifts displayed strokes away from exact picking geometry
                // and makes GL clamp thin and thick strokes to the same pixel.
                QRectF viewport=painter.window();
                if(painter.hasClipping())viewport=viewport.intersected(painter.clipBoundingRect());
                const double margin=std::max(4.,width(true)*.5+1.);
                viewport.adjust(-margin,-margin,margin,margin);
                const QPointF view_origin{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom};
                const QRectF visible_bounds(QPointF((viewport.left()-view_origin.x())/pixels,(view_origin.y()-viewport.bottom())/pixels),
                    QPointF((viewport.right()-view_origin.x())/pixels,(view_origin.y()-viewport.top())/pixels));
                bounds=bounds.intersected(visible_bounds);
                if(bounds.isEmpty()){depth_rendered=true;painter.restore();continue;}
                const auto image=app::drawing_depth_view().render(view,bounds,pixels*device_scale,zoom*device_scale,color,color==ink?QColor("#666666"):color,width(true)*device_scale,width(false)*device_scale);
                if(!image.isNull()) {
                    const QRectF target(origin.x()+(sheet_->width_mm()-view.x+bounds.left()*view.scale)*zoom,origin.y()+(sheet_->height_mm()-view.y-bounds.bottom()*view.scale)*zoom,bounds.width()*pixels,bounds.height()*pixels);
                    painter.drawImage(target,image);depth_rendered=true;
                }else {
                    // Headless/unsupported graphics environments retain the
                    // established exact software output, never an unoccluded wire.
                    software_view=*rendered_view;drawing::prepare_output_view(*software_view);
                    software_view->projected_edges=drawing::broken_edges(*software_view);
                    software_view->projected_triangles=drawing::broken_triangles(*software_view);
                    if(view.display_style==drawing::DisplayStyle::Shaded||view.display_style==drawing::DisplayStyle::ShadedWithEdges) {
                        const auto fill=drawing_shaded_fill(*software_view,bounds,pixels);
                        painter.drawImage(QRectF(origin.x()+(sheet_->width_mm()-view.x+bounds.left()*view.scale)*zoom,origin.y()+(sheet_->height_mm()-view.y-bounds.bottom()*view.scale)*zoom,bounds.width()*pixels,bounds.height()*pixels),fill);
                    }
                }
            }
            if(!printing&&!depth_rendered) {
                const auto& edges=software_view?software_view->projected_edges:view.projected_edges;
                const auto style=[](const drawing::ProjectedEdge& e){return unsigned(e.hidden)|(unsigned(e.tangent)<<1)|(unsigned(e.hatch)<<2)|(unsigned(e.thread)<<3)|(unsigned(e.thread_leadin)<<4)|(unsigned(e.hatch_pattern)<<5);};
                auto& cache=stroke_cache_[view.id];
                if(!cache.inputs.shares_with(edges)&&!std::ranges::equal(cache.inputs,edges,[&](const auto& a,const auto& b){return style(a)==style(b)&&a.points==b.points;})) {
                    cache.inputs=edges;cache.groups.clear();
                    for(const auto& edge:edges)if(edge.points.size()>1){
                        auto& group=cache.groups[style(edge)];group.first.hidden=edge.hidden;group.first.tangent=edge.tangent;
                        group.first.hatch=edge.hatch;group.first.thread=edge.thread;group.first.thread_leadin=edge.thread_leadin;group.first.hatch_pattern=edge.hatch_pattern;
                        group.second.moveTo(edge.points.front().x,edge.points.front().y);
                        for(std::size_t i=1;i<edge.points.size();++i)group.second.lineTo(edge.points[i].x,edge.points[i].y);
                    }
                }
                cache.inputs=edges;
                painter.save();painter.translate(origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom);painter.scale(zoom*view.scale,-zoom*view.scale);
                for(bool hidden:{true,false})for(bool thick_pass:{false,true})for(const auto& [key,group]:cache.groups) {
                    const auto& edge=group.first;if(edge.hidden!=hidden||!drawing::drawing_edge_visible(view,edge))continue;
                    const bool heavy=!edge.thread&&!edge.hatch&&!edge.hidden&&!(edge.tangent&&view.tangent_edge_style==drawing::TangentEdgeStyle::Thin);
                    if(heavy!=thick_pass)continue;
                    const bool muted=edge.hidden||edge.thread||
                        (edge.tangent&&view.tangent_edge_style==
                            drawing::TangentEdgeStyle::Thin);
                    const auto color=edge.hatch?QColor("#55BB77"):
                        muted?QColor("#666666"):ink;
                    QPen pen(color,width(!edge.thread&&!edge.hatch&&!edge.hidden&&!(edge.tangent&&view.tangent_edge_style==drawing::TangentEdgeStyle::Thin))/(zoom*view.scale));
                    pen.setCapStyle(Qt::FlatCap);pen.setJoinStyle(Qt::RoundJoin);
                    if(edge.hatch&&edge.hatch_pattern==2)pen.setDashPattern({3.0/(view.scale*pen.widthF()),1.5/(view.scale*pen.widthF())});
                    painter.save();if(edge.hatch)if(const auto crop=view.section_hatch_crops.find(view.section_id);crop!=view.section_hatch_crops.end())painter.setClipPath(crop_path(crop->second),Qt::IntersectClip);
                    painter.setPen(pen);painter.drawPath(group.second);painter.restore();
                }
                painter.restore();depth_rendered=true;
            }
            for(bool hidden_pass:{true,false})for(bool thick_pass:{false,true})if(!depth_rendered)for (const auto& edge : software_view?software_view->projected_edges:view.projected_edges) {
                if(edge.hidden!=hidden_pass)continue;
                if(!zima::drawing::drawing_edge_visible(view,edge))continue;
                const bool heavy=!edge.thread&&!edge.hatch&&!edge.hidden&&!(edge.tangent&&view.tangent_edge_style==zima::drawing::TangentEdgeStyle::Thin);
                if(heavy!=thick_pass)continue;
                const bool gray=edge.hidden&&view.hidden_edge_style==zima::drawing::HiddenEdgeStyle::Gray;
                const bool muted=!printing&&(edge.hidden||edge.thread||
                    (edge.tangent&&view.tangent_edge_style==
                        zima::drawing::TangentEdgeStyle::Thin));
                const QColor edge_color=edge.hatch&&!printing?QColor("#55BB77"):
                    muted?QColor("#666666"):gray?QColor("#808080"):ink;
                QPen pen(edge_color,width(!edge.thread&&!edge.hatch&&!edge.hidden&&!(edge.tangent&&view.tangent_edge_style==zima::drawing::TangentEdgeStyle::Thin)));
                pen.setCapStyle(Qt::FlatCap);pen.setJoinStyle(Qt::RoundJoin);
                if((printing&&edge.hidden&&!gray)||(edge.hatch&&edge.hatch_pattern==2)){pen.setDashPattern({3.0*zoom/pen.widthF(),1.5*zoom/pen.widthF()});}
                painter.setPen(pen);
                if (edge.points.size() < 2) continue;
                QPolygonF line;
                for (const auto& point : edge.points) {
                    line << QPointF(origin.x() + sheet_->width_mm()*zoom -
                                        (view.x - point.x * view.scale) * zoom,
                                    origin.y() + sheet_->height_mm()*zoom -
                                        (view.y + point.y * view.scale) * zoom);
                }
                painter.save();
                if(edge.hatch)if(const auto crop=view.section_hatch_crops.find(view.section_id);crop!=view.section_hatch_crops.end()){
                    QTransform transform;transform.translate(origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom);transform.scale(zoom*view.scale,-zoom*view.scale);
                    painter.setClipPath(transform.map(crop_path(crop->second)),Qt::IntersectClip);
                }
                if(hidden_edge_output_)hidden_edge_output_(edge.hidden);
                painter.drawPolyline(line);
                if(hidden_edge_output_)hidden_edge_output_(false);
                painter.restore();
            }
            painter.setPen(QPen(QColor("#808080"),width(false)));
            for(const auto& mark:drawing::break_marks(*rendered_view)){QPolygonF line;for(auto p:mark)line<<QPointF(origin.x()+(sheet_->width_mm()-view.x+p.x*view.scale)*zoom,origin.y()+(sheet_->height_mm()-view.y-p.y*view.scale)*zoom);painter.drawPolyline(line);}
            if(const auto crop=view.section_hatch_crops.find(view.section_id);crop!=view.section_hatch_crops.end()){
                const QPointF view_origin{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom};
                QTransform transform;transform.translate(view_origin.x(),view_origin.y());transform.scale(zoom*view.scale,-zoom*view.scale);
                painter.save();painter.setClipPath(projected_body_path(view,view_origin,zoom*view.scale),Qt::IntersectClip);
                painter.setPen(QPen(ink,width(false)));painter.drawPath(transform.map(crop_path(crop->second)));painter.restore();
            }
            painter.restore();
            if(view.crop){
                const QPointF view_origin{origin.x()+(sheet_->width_mm()-view.x)*zoom,origin.y()+(sheet_->height_mm()-view.y)*zoom};
                painter.save();painter.setClipPath(projected_body_path(view,view_origin,zoom*view.scale),Qt::IntersectClip);
                painter.setPen(QPen(ink,width(false)));painter.drawPath(crop_screen_path(view,view_origin,zoom*view.scale));painter.restore();
            }
        }
        stamp("geometry");
        painter.setBrush(Qt::NoBrush);
        for (const auto* view : views) {
            const auto bounds = printing?view_bounds_at(*view,zoom,origin):view_bounds_at(*view,zoom,origin).adjusted(-8,-8,8,8);
            if (!printing&&((entity_selected({AnnotationKind::View,view->id,{},0})||(!selected_annotation_&&view->id==selected_)) || view->id==hovered_ || (preview_ && preview_->id==view->id))) {
                painter.setPen(QPen(view->id==hovered_ && view->id!=selected_ ? interaction::hover
                    : interaction::selected, 1, Qt::DashLine));
                painter.drawRect(bounds);
            }
            for(bool section:{false,true}){
                const auto text=label_text(*view,section,printing);if(text.isEmpty())continue;
                const auto rect=label_bounds(*view,section,zoom,origin);
                const AnnotationKey key{section?AnnotationKind::SectionLabel:AnnotationKind::Caption,view->id,{},0};
                if(!printing){QPainterPath hit;hit.addRect(rect);annotation_handles_.push_back({key,rect.center(),hit});}
                if(!section) {
                    double top=rect.top();
                    for(const auto& row:view->description_rows)if(row.visible) {
                        const auto row_text=description_text(*view,row);if(row_text.isEmpty())continue;
                        painter.save();painter.setPen(annotation_color(key,printing?ink:QColor(QString::fromStdString(row.color)),printing));
                        QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);painter.setFont(font);const QFontMetricsF metrics(font);
                        const double size=row.height*zoom/metrics.capHeight();
                        painter.translate(rect.center().x()-metrics.horizontalAdvance(row_text)*size/2,top+(row.height+1)*zoom);
                        painter.scale(size,size);painter.drawText(QPointF(0,0),row_text);painter.restore();top+=(row.height+2)*zoom;
                    }
                    continue;
                }
                painter.save();painter.setPen(annotation_color(key,ink,printing));
                QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);painter.setFont(font);const QFontMetricsF metrics(font);
                painter.translate(rect.left()+zoom,rect.bottom()-zoom);const double scale=5.0*zoom/metrics.capHeight();painter.scale(scale,scale);painter.drawText(QPointF(0,0),text);painter.restore();
            }
        }
        // Model annotation strokes are shared by drawing, hit testing and PDF.
        for(const auto* view:views){
            const auto screen=[&](QPointF p){return QPointF(origin.x()+(sheet_->width_mm()-view->x+p.x())*zoom,origin.y()+(sheet_->height_mm()-view->y-p.y())*zoom);};
            const auto b=view_bounds_at(*view,zoom,origin);const auto o=screen({});
            const QRectF paper_bounds((b.left()-o.x())/zoom,(o.y()-b.bottom())/zoom,b.width()/zoom,b.height()/zoom);
            if(!printing&&view->show_dimension_guides){
                painter.save();painter.setPen(QPen(QColor("#666666"),1,Qt::DashLine));
                for(const auto& line:drawing::annotation_guides(*view))
                    {auto a=drawing::break_paper(*view,line.first),b=drawing::break_paper(*view,line.second);painter.drawLine(screen({a.x,a.y}),screen({b.x,b.y}));}
                painter.restore();
            }
            for(const auto& stored:view->model_annotations){
                if(!view->explosion_id.empty()&&stored.kind==drawing::ModelAnnotationKind::Dimension)continue;
                const auto item=drawing::project_model_annotation(*view,stored);
                const auto id=model_annotation_key(item.source);const bool offered=!printing&&model_pick_&&preview_&&view->id==preview_->id&&model_offered_.contains(id);
                if(!item.visible&&!offered)continue;
                const auto style=item.view_layout.value_or(item.model_layout).text_style.value_or(item.model_dimension?kernel::dimension_text_style(*item.model_dimension):kernel::DimensionTextStyle{});
                const auto label=viewer::dimension_render_text(style,QString::fromStdString(item.text));
                const bool basic=item.kind==drawing::ModelAnnotationKind::Dimension&&kernel::dimension_is_basic(style);
                const auto gap=viewer::dimension_text_clearance(painter.font(),label,.5*zoom,width(false),.75*zoom,basic);
                const auto layout=model_annotation_layout(*view,item,paper_bounds.adjusted(-5,-5,5,5),viewer::dimension_text_width(painter.font(),label,basic)/zoom,gap/zoom);
                if(item.model_dimension && layout.curves.empty())continue;
                const AnnotationKey key{AnnotationKind::Model,view->id,id,0};
                QColor color=annotation_color(key,printing?ink:item.unresolved?QColor("#E05050"):!item.visible?QColor("#777777"):item.kind==drawing::ModelAnnotationKind::Dimension?QColor("#FFD400"):item.kind==drawing::ModelAnnotationKind::Axis?interaction::axis:QColor("#E6C85C"),printing);
                painter.save();if(view->crop&&item.kind!=drawing::ModelAnnotationKind::Dimension)painter.setClipPath(crop_screen_path(*view,{origin.x()+(sheet_->width_mm()-view->x)*zoom,origin.y()+(sheet_->height_mm()-view->y)*zoom},zoom*view->scale),Qt::IntersectClip);QPen pen(color,width(false));if(item.kind!=drawing::ModelAnnotationKind::Dimension&&item.kind!=drawing::ModelAnnotationKind::Symbol)pen.setDashPattern({8*zoom/pen.widthF(),1.5*zoom/pen.widthF(),.5*zoom/pen.widthF(),1.5*zoom/pen.widthF()});painter.setPen(pen);painter.setBrush(Qt::NoBrush);QPainterPath stroke;
                std::map<QRgb,QPainterPath> symbol_fills;
                for(std::size_t curve_index=0;curve_index<layout.curves.size();++curve_index){const auto& line=layout.curves[curve_index];if(line.empty())continue;
                    if(item.kind==drawing::ModelAnnotationKind::Symbol){
                        auto symbol_color=color;if(!printing&&!item.unresolved&&item.visible&&curve_index<item.curve_colors.size())
                            symbol_color=annotation_color(key,item.curve_colors[curve_index]=="#FFFFFF"?ink:QColor(QString::fromStdString(item.curve_colors[curve_index])),false);
                        QPen symbol_pen(symbol_color,width(false));if(curve_index<item.curve_centerlines.size()&&item.curve_centerlines[curve_index])symbol_pen.setDashPattern({8*zoom/symbol_pen.widthF(),1.5*zoom/symbol_pen.widthF(),.5*zoom/symbol_pen.widthF(),1.5*zoom/symbol_pen.widthF()});painter.setPen(symbol_pen);
                    }
                    QPolygonF polygon;for(auto p:line)polygon<<screen(p);
                    if(item.kind==drawing::ModelAnnotationKind::Symbol&&curve_index<item.curve_filled.size()&&item.curve_filled[curve_index])symbol_fills[painter.pen().color().rgba()].addPolygon(polygon);
                    else painter.drawPolyline(polygon);
                    stroke.moveTo(polygon.front());for(qsizetype i=1;i<polygon.size();++i)stroke.lineTo(polygon[i]);}
                for(const auto& [rgba,path]:symbol_fills)painter.fillPath(path,QColor::fromRgba(rgba));
                // Retain the layout's analytic centers, but do not paint an
                // extra filled dot over axis lines or end-on center crosses.
                for(const auto& [tip,direction]:layout.arrows){painter.save();painter.setPen(Qt::NoPen);painter.setBrush(color);painter.drawPolygon(viewer::annotation_arrow(screen(tip),{direction.x(),-direction.y()},2.5*zoom));painter.restore();}
                auto text_point=screen(layout.text);
                if(basic){const double angle=layout.text_angle*std::numbers::pi/180.;text_point+=viewer::dimension_frame_padding(painter.font())*QPointF(std::cos(angle),std::sin(angle));}
                const auto text=label;
                QTransform text_transform;text_transform.translate(text_point.x(),text_point.y());text_transform.rotate(layout.text_angle);
                if(item.kind==drawing::ModelAnnotationKind::Dimension)
                    dimension_texts.push_back({text,text_point,layout.text_angle,painter.font(),color,basic,width(false)});
                else {painter.save();painter.translate(text_point);painter.rotate(layout.text_angle);painter.drawText(QPointF{},text);painter.restore();}
                if(!printing){QPainterPathStroker picker;picker.setWidth(10);auto hit=picker.createStroke(stroke);if(!text.isEmpty())hit.addRect(text_transform.mapRect(viewer::dimension_text_box(painter.font(),text,0,basic)));
                    if(view->crop&&item.kind!=drawing::ModelAnnotationKind::Dimension)hit=hit.intersected(crop_screen_path(*view,{origin.x()+(sheet_->width_mm()-view->x)*zoom,origin.y()+(sheet_->height_mm()-view->y)*zoom},zoom*view->scale));
                    if(layout.handles.empty()){if(!layout.curves.empty()&&!layout.curves[0].empty()&&!hit.isEmpty())annotation_handles_.push_back({key,hit.contains(screen(layout.curves[0].front()))?screen(layout.curves[0].front()):hit.boundingRect().center(),hit});}
                    else for(const auto& [name,p]:layout.handles){auto handle=key;handle.end=name=="text"?0:name=="arrow_first"?1:2;annotation_handles_.push_back({handle,screen(p),hit,{},0,0,text_transform.mapRect(viewer::dimension_text_box(painter.font(),text,0,basic))});}
                }painter.restore();
            }
        }
        for(const auto* detail:views)if(detail->detail_view&&detail->crop) {
            const auto parent=std::ranges::find_if(views,[&](const auto* view){return view->id==detail->parent_view_id;});
            if(parent==views.end())continue;
            const auto* view=*parent;
            QTransform transform;transform.translate(origin.x()+(sheet_->width_mm()-view->x)*zoom,origin.y()+(sheet_->height_mm()-view->y)*zoom);
            transform.scale(view->scale*zoom,-view->scale*zoom);
            const auto boundary=transform.map(crop_path(*detail->crop));
            const AnnotationKey key{AnnotationKind::DetailLabel,detail->id,view->id,0};
            const auto color=annotation_color(key,printing?ink:QColor("#FFD400"),printing);
            painter.save();painter.setPen(QPen(color,width(false)));painter.setBrush(Qt::NoBrush);
            if(detail->show_detail_boundary)painter.drawPath(boundary);
            if(detail->show_detail_label) {
                QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);painter.setFont(font);
                const QFontMetricsF metrics(font);const auto text=QString::fromStdString(detail->name);
                const double text_scale=5*zoom/metrics.capHeight(),text_width=metrics.horizontalAdvance(text)*text_scale;
                const double half=std::max(3*zoom,text_width/2+zoom);
                const QPointF parent_origin{origin.x()+(sheet_->width_mm()-view->x)*zoom,origin.y()+(sheet_->height_mm()-view->y)*zoom};
                const auto center=detail->detail_label_position?parent_origin+QPointF(detail->detail_label_position->x,-detail->detail_label_position->y)*zoom
                    :boundary.boundingRect().topRight()+QPointF(half+8*zoom,-5*zoom);
                const bool right=center.x()>=boundary.boundingRect().center().x();
                const auto elbow=center+QPointF(right?-half:half,0);
                // Attach to the nearest point on the real circle/ellipse/spline,
                // not its rectangular bounds. The attachment follows a moved label.
                QPointF anchor=boundary.pointAtPercent(0);double best=std::numeric_limits<double>::infinity();
                for(const auto& polygon:boundary.toSubpathPolygons())for(qsizetype i=1;i<polygon.size();++i) {
                    const auto a=polygon[i-1],delta=polygon[i]-a;const double length=QPointF::dotProduct(delta,delta);
                    const double t=length>0?std::clamp(QPointF::dotProduct(elbow-a,delta)/length,0.,1.):0.;
                    const auto point=a+delta*t;const auto distance=QLineF(point,elbow).length();
                    if(distance<best){best=distance;anchor=point;}
                }
                QPainterPath stroke;stroke.moveTo(anchor);stroke.lineTo(elbow);stroke.moveTo(center-QPointF(half,0));stroke.lineTo(center+QPointF(half,0));
                painter.drawPath(stroke);
                painter.save();painter.setPen(annotation_color(key,printing?ink:QColor(Qt::white),printing));painter.translate(center+QPointF(-text_width/2,-zoom));painter.scale(text_scale,text_scale);painter.drawText(QPointF{},text);painter.restore();
                if(!printing) {
                    const QRectF text_hit(center.x()-half,center.y()-7*zoom,2*half,8*zoom);
                    QPainterPathStroker picker;picker.setWidth(8);auto hit=picker.createStroke(stroke);hit.addRect(text_hit);
                    annotation_handles_.push_back({key,center,hit,{},0,0,text_hit});
                }
            }
            painter.restore();
        }
        // Traces are independent of model topology. One paper-space layout
        // supplies View/PDF strokes and collision-free upright end letters.
        for(const auto* view:views){
            if(view->section_markers.empty())continue;
            using Point=zima::drawing::Point2;
            std::vector<std::pair<const zima::document::SectionDefinition*,zima::drawing::SectionTraceLayout>> traces;
            std::vector<std::array<Point,2>> obstacles;
            for(const auto& edge:view->projected_edges)if(zima::drawing::drawing_edge_visible(*view,edge))for(std::size_t i=1;i<edge.points.size();++i)
                obstacles.push_back({Point{edge.points[i-1].x*view->scale,edge.points[i-1].y*view->scale},Point{edge.points[i].x*view->scale,edge.points[i].y*view->scale}});
            for(const auto& section:view->section_markers)if(auto layout=zima::drawing::section_trace_layout(*view,section,views)){
                obstacles.insert(obstacles.end(),layout->chain.begin(),layout->chain.end());obstacles.insert(obstacles.end(),layout->accents.begin(),layout->accents.end());
                for(int end=0;end<2;++end){const auto tip=layout->arrow_tips[end],d=layout->arrow_directions[end];
                    obstacles.push_back({Point{tip.x-d.x*8,tip.y-d.y*8},tip});
                    obstacles.push_back({Point{tip.x-d.x*3-d.y*zima::viewer::annotation_arrow_half_width(3),tip.y-d.y*3+d.x*zima::viewer::annotation_arrow_half_width(3)},Point{tip.x-d.x*3+d.y*zima::viewer::annotation_arrow_half_width(3),tip.y-d.y*3-d.x*zima::viewer::annotation_arrow_half_width(3)}});
                }
                traces.emplace_back(&section,std::move(*layout));
            }
            const auto screen=[&](Point original){auto p=drawing::break_paper(*view,original);return QPointF(origin.x()+(sheet_->width_mm()-view->x+p.x)*zoom,origin.y()+(sheet_->height_mm()-view->y-p.y)*zoom);};
            for(const auto& [section,layout]:traces){
                const AnnotationKey trace_key{AnnotationKind::SectionEnd,view->id,section->id,0};
                const auto trace_color=annotation_color(trace_key,ink,printing);
                QPen thin(annotation_color(trace_key,printing?ink:QColor("#E6C85C"),printing),width(false));thin.setCapStyle(Qt::FlatCap);thin.setDashPattern({8*zoom/thin.widthF(),1.5*zoom/thin.widthF(),.5*zoom/thin.widthF(),1.5*zoom/thin.widthF()});painter.setPen(thin);
                for(const auto& line:layout.chain)painter.drawLine(screen(line[0]),screen(line[1]));
                QPen thick(trace_color,width(true));thick.setCapStyle(Qt::FlatCap);painter.setPen(thick);
                for(const auto& line:layout.accents)painter.drawLine(screen(line[0]),screen(line[1]));
                auto letter=QString::fromStdString(section->name);const auto separator=letter.indexOf(QRegularExpression("[-–—]"));if(separator>0)letter=letter.left(separator).trimmed();
                QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);const QFontMetricsF metrics(font);const auto bounds=metrics.tightBoundingRect(letter);const double text_scale=5/metrics.capHeight();
                const Point text_size{bounds.width()*text_scale,bounds.height()*text_scale};
                for(int end=0;end<2;++end){const auto tip=screen(layout.arrow_tips[end]);const auto d=layout.arrow_directions[end];const QPointF direction(d.x,-d.y);
                    const auto tail=tip-direction*8*zoom;painter.drawLine(tail,tip);
                    painter.save();painter.setPen(Qt::NoPen);painter.setBrush(trace_color);painter.drawPolygon(zima::viewer::annotation_arrow(tip,direction,3*zoom));painter.restore();
                    const auto position=zima::drawing::section_letter_position(layout,end,text_size,obstacles,.75+sheet_->thick_line_mm/2);
                    obstacles.push_back({Point{position.x-text_size.x/2,position.y-text_size.y/2},Point{position.x+text_size.x/2,position.y+text_size.y/2}});
                    painter.save();painter.setFont(font);painter.translate(screen(position));painter.scale(text_scale*zoom,text_scale*zoom);
                    // Only translation and positive uniform scale: letters never
                    // rotate with the trace, mirror or turn upside down.
                    painter.drawText(QPointF(-bounds.center().x(),-bounds.center().y()),letter);painter.restore();
                    if(!printing){
                        QPainterPath stroke;for(auto line:layout.chain){stroke.moveTo(screen(line[0]));stroke.lineTo(screen(line[1]));}stroke.moveTo(tail);stroke.lineTo(tip);
                        QPainterPathStroker picker;picker.setWidth(10);auto hit=picker.createStroke(stroke);const auto center=screen(position);hit.addRect(QRectF(center.x()-text_size.x*zoom/2,center.y()-text_size.y*zoom/2,text_size.x*zoom,text_size.y*zoom));
                        const auto& line=end?layout.chain.back():layout.chain.front();auto outward=zima::drawing::Point2{line[end?1:0].x-line[end?0:1].x,line[end?1:0].y-line[end?0:1].y};const auto n=std::hypot(outward.x,outward.y);outward.x/=n;outward.y/=n;
                        annotation_handles_.push_back({{AnnotationKind::SectionEnd,view->id,section->id,end},tip,hit,outward,layout.end_offsets[end],layout.minimum_offsets[end]});
                    }
                }
            }
        }

        std::vector<const drawing::DrawingDimension*> dimensions;
        for(const auto& d:sheet_->dimensions)if(printing||!dimension_preview||dimension_preview->id!=d.id)dimensions.push_back(&d);
        if(!printing&&dimension_preview)dimensions.push_back(dimension_preview);
        std::set<std::pair<std::string,std::string>> drawn_chain_datums;
        for(const auto* entry:dimensions){
            const auto& dimension=*entry;
            if(!printing&&preview_&&preview_->id==dimension.view_id) {
                const auto original=std::ranges::find(sheet_->views,dimension.view_id,&drawing::DrawingView::id);
                if(original!=sheet_->views.end()&&!drawing::same_view_orientation(original->camera,preview_->camera))continue;
            }
            const auto view_it=std::ranges::find_if(views,[&](const auto* view){return view->id==dimension.view_id;});
            if(view_it==views.end())continue;const auto* view=*view_it;
            const auto evaluation=drawing::evaluate_drawing_dimension(*view,dimension);
            if(evaluation.state==drawing::MeasurementState::Hidden)continue;
            const auto screen=[&](kernel::Vec3 original){const auto p=drawing::break_map(*view,{original.x,original.y});return QPointF(origin.x()+(sheet_->width_mm()-view->x+p.x*view->scale)*zoom,origin.y()+(sheet_->height_mm()-view->y-p.y*view->scale)*zoom);};
            const bool chain=dimension.kind==drawing::DrawingDimensionKind::Chain;
            const auto branches=chain&&dimension.chain_datum_only?std::size_t(0):evaluation.presentations.size();
            const bool preview_owns_datum=!printing&&dimension_preview&&!dimension.chain_group.empty()&&dimension_preview->chain_group==dimension.chain_group&&dimension_preview->view_id==dimension.view_id;
            const bool show_datum=chain&&(!preview_owns_datum||dimension_preview->id==dimension.id)&&(dimension.chain_group.empty()||drawn_chain_datums.emplace(dimension.view_id,dimension.chain_group).second);
            for(std::size_t index=0;index<branches+(show_datum&&!evaluation.presentations.empty()?1:0);++index){
                const bool datum=index==branches;
                const auto segment=datum?std::size_t(0):evaluation.cached_segment_indices.empty()?index:evaluation.cached_segment_indices[index];
                auto source=evaluation.presentations[datum?0:index];
                if(!datum)source.source_text_style=dimension.style;
                const bool basic=!datum&&kernel::dimension_is_basic(dimension.style);
                const AnnotationKey key{AnnotationKind::Dimension,dimension.view_id,dimension.id,int(segment)*3,chain&&dimension.chain_group.empty()&&!datum?dimension.segments[segment].id:std::string{}};
                const auto color=annotation_color(key,evaluation.state==drawing::MeasurementState::Unresolved?QColor("#C62828"):printing?ink:QColor("#FFD400"),printing);
                const auto text=datum?QStringLiteral("0"):viewer::dimension_render_text(dimension.style,QString::fromStdString(drawing::drawing_dimension_text(dimension,source,evaluation.state==drawing::MeasurementState::Unresolved)));
                auto layout=chain?chain_dimension_layout(source,screen,painter.font(),text,zoom,datum):
                    viewer::dimension_text_presentation(source,screen,painter.font(),text,.5*zoom,width(false),2.5*zoom,.75*zoom,index<evaluation.angular_leaders.size()&&evaluation.angular_leaders[index],1.5*zoom,false);
                if(!layout.valid)continue;
                if(dimension.symmetry_axis)shorten_symmetric_dimension(layout,source,screen,zoom);
                if(dimension.kind==drawing::DrawingDimensionKind::Linear||chain) {
                    auto edits=dimension.segments[segment].witness_edits;
                    if(preview_owns_datum&&dimension.id!=dimension_preview->id&&!dimension_preview->segments.empty()) {
                        std::erase_if(edits,[](const auto& e){return e.side==0;});
                        for(const auto& edit:dimension_preview->segments.front().witness_edits)if(edit.side==0)edits.push_back(edit);
                    }
                    const auto witnesses=apply_witness_edits(layout,edits,zoom,chain,datum,
                        {{{screen(source.witness_first),screen(source.line_first)},{screen(source.witness_second),screen(source.line_second)}}});
                    if(!printing)for(const auto& witness:witnesses)witness_handles_.push_back({key,segment,witness});
                }
                painter.save();painter.setPen(QPen(color,width(false)));painter.setBrush(color);QPainterPath stroke;
                if(chain&&datum)painter.drawEllipse(layout.handles[1],.6*zoom,.6*zoom);
                for(const auto& curve:layout.curves){if(curve.empty())continue;painter.drawPolyline(curve);stroke.moveTo(curve.front());for(qsizetype i=1;i<curve.size();++i)stroke.lineTo(curve[i]);}
                for(const auto& [tip,direction]:layout.arrows)painter.drawPolygon(viewer::annotation_arrow(tip,direction,2.5*zoom));
                QTransform transform;transform.translate(layout.text_baseline.x(),layout.text_baseline.y());transform.rotate(layout.text_angle);
                dimension_texts.push_back({text,layout.text_baseline,layout.text_angle,painter.font(),color,basic,width(false)});
                if(!printing){
                    QPainterPathStroker picker;picker.setWidth(10);auto hit=picker.createStroke(stroke);hit.addRect(transform.mapRect(viewer::dimension_text_box(painter.font(),text,0,basic)));
                    for(int end=0;end<3;++end){
                        if(dimension.symmetry_axis&&end==2)continue;
                        if(chain&&((datum&&end!=1)||(!datum&&end==1)))continue;
                        auto grip=key;grip.end+=end;annotation_handles_.push_back({grip,layout.handles[end],hit});
                    }
                }painter.restore();
            }
        }
        const auto* balloon_preview=printing?nullptr:pending_balloons();
        for(const auto& b:balloon_preview?*balloon_preview:sheet_->balloons) {
            if(!b.visible)continue;
            const auto view=std::ranges::find(sheet_->views,b.view_id,&drawing::DrawingView::id);
            if(view==sheet_->views.end())continue;
            const auto e=drawing::evaluate_balloon(*sheet_,b);if(!e.anchor)continue;
            const auto paper=[&](drawing::Point2 p){return QPointF(origin.x()+(sheet_->width_mm()-view->x+p.x)*zoom,origin.y()+(sheet_->height_mm()-view->y-p.y)*zoom);};
            if(drawing::break_hidden(*view,*e.anchor))continue;
            const auto center=paper(drawing::break_paper(*view,b.position)),anchor=paper(drawing::break_paper(*view,{e.anchor->x*view->scale,e.anchor->y*view->scale}));
            const AnnotationKey key{AnnotationKind::Balloon,b.view_id,b.id,0};
            const auto color=annotation_color(key,e.unresolved?QColor("#C62828"):printing?ink:QColor(Qt::white),printing);
            const auto outline=annotation_color(key,e.unresolved?QColor("#C62828"):printing?ink:QColor("#FFD400"),printing);
            const auto label=e.item_number>0?QString::number(e.item_number):QStringLiteral("?");
            QFont font(drawing_font_family());font.setWeight(QFont::Normal);font.setPixelSize(1000);const QFontMetricsF metrics(font);
            const auto text_bounds=metrics.tightBoundingRect(label);const double text_scale=b.text_height/metrics.capHeight()*zoom;
            const double radius=std::max(b.diameter*zoom/2,(text_bounds.width()*text_scale+4*zoom)/2);
            const auto delta=anchor-center;const double length=std::hypot(delta.x(),delta.y());
            const auto rim=length>radius?center+delta*(radius/length):center;
            painter.save();painter.setPen(QPen(outline,width(false)));painter.setBrush(Qt::NoBrush);
            if(length>radius) {
                painter.drawLine(rim,anchor);
            }
            painter.setBrush(printing?QColor(Qt::white):QColor(Qt::black));painter.drawEllipse(center,radius,radius);
            painter.setPen(QPen(color,width(false)));
            painter.save();painter.setFont(font);painter.translate(center);painter.scale(text_scale,text_scale);
            painter.drawText(-text_bounds.center(),label);painter.restore();
            painter.setPen(Qt::NoPen);painter.setBrush(e.unresolved?QColor("#C62828"):printing?ink:QColor("#FFD400"));painter.drawEllipse(anchor,.7*zoom,.7*zoom);
            painter.restore();
            if(!printing) {
                QPainterPath stroke;stroke.moveTo(rim);stroke.lineTo(anchor);QPainterPathStroker picker;picker.setWidth(10);
                auto hit=picker.createStroke(stroke);hit.addEllipse(center,radius+3,radius+3);
                annotation_handles_.push_back({key,center,hit});
                auto endpoint=key;endpoint.end=1;annotation_handles_.push_back({endpoint,anchor,hit});
            }
        }
        if(!printing)paint_reference_overlay(painter);
        viewer::paint_dimension_text_layer(painter,dimension_texts,.5*zoom,
            [printing](QPainter& text_painter,const QPainterPath& mask){
                text_painter.fillPath(mask,printing?QColor(Qt::white):QColor(Qt::black));
            });
        for(const auto& text:sheet_->texts)if(printing||!text_preview_||text_preview_->id!=text.id) {
            auto presentation=text.presentation;presentation.field_id="text:"+text.id;draw_text(presentation);
        }
        if(!printing&&text_preview_) {auto text=text_preview_->presentation;text.field_id="text:"+text_preview_->id;draw_text(text);}
        const auto paint_symbol=[&](const symbols::Placement& symbol) {
            if(!symbol.symbol.visible)return;
            const AnnotationKey key{AnnotationKind::Symbol,{},symbol.symbol.id,0};
            const auto screen=[&](kernel::Vec3 p){return origin+QPointF(sheet_->width_mm()-p.x,sheet_->height_mm()-p.y)*zoom;};
            auto grip=symbol.frame.world({symbol.symbol.x,symbol.symbol.y,0});auto shelf_end=grip;
            QPainterPath stroke;std::map<QRgb,QPainterPath> fills;painter.save();
            for(const auto& edge:symbol.viewer_mesh(std::atan2(symbol.frame.x.y,-symbol.frame.x.x)*180/std::acos(-1.),true).edges) {
                if(edge.points.empty())continue;
                if(edge.annotation&&edge.annotation->role==1){const auto& layout=*edge.annotation;const kernel::Vec3 right{-1,0,0},up{0,1,0};const bool left=kernel::dimension_dot(kernel::dimension_sub(layout.contact,layout.grip),right)<=0;const auto points=kernel::annotation_handles(layout,right,up,left,true);grip=points[1];shelf_end=points[2];}
                const auto color=annotation_color(key,printing?ink:symbol.unresolved?QColor("#E05050"):edge.color=="#FFFFFF"?ink:QColor(QString::fromStdString(edge.color)),printing);
                QPen pen(color,width(false));if(edge.dash_dot)pen.setDashPattern({8*zoom/pen.widthF(),1.5*zoom/pen.widthF(),.5*zoom/pen.widthF(),1.5*zoom/pen.widthF()});
                painter.setPen(pen);painter.setBrush(Qt::NoBrush);QPolygonF polygon;for(const auto p:edge.points)polygon<<screen(p);
                if(edge.filled_text)fills[color.rgba()].addPolygon(polygon);else painter.drawPolyline(polygon);
                stroke.moveTo(polygon.front());for(qsizetype i=1;i<polygon.size();++i)stroke.lineTo(polygon[i]);
            }
            for(const auto& [rgba,path]:fills)painter.fillPath(path,QColor::fromRgba(rgba));painter.restore();
            if(!printing){
                QPainterPathStroker picker;picker.setWidth(10);
                annotation_handles_.push_back({key,screen(grip),picker.createStroke(stroke)});
                if(symbol.leader){auto contact_key=key;contact_key.end=1;
                    annotation_handles_.push_back({contact_key,screen(symbol.frame.origin),{}});
                    auto end_key=key;end_key.end=2;annotation_handles_.push_back({end_key,screen(shelf_end),{}});}
            }
        };
        for(const auto& symbol:sheet_->symbol_annotations)if(printing||!symbol_preview_||symbol_preview_->symbol.id!=symbol.symbol.id)paint_symbol(symbol);
        if(!printing&&symbol_preview_)paint_symbol(*symbol_preview_);
        if(!printing&&!preview_)for(const auto& handle:annotation_handles_){
            const bool selected=(selected_annotation_&&selected_annotation_->kind==handle.key.kind&&selected_annotation_->view==handle.key.view&&selected_annotation_->id==handle.key.id)||(dimension_preview&&handle.key.kind==AnnotationKind::Dimension&&dimension_preview->id==handle.key.id)||(symbol_preview_&&handle.key.kind==AnnotationKind::Symbol&&symbol_preview_->symbol.id==handle.key.id),hovered=hovered_annotation_&&*hovered_annotation_==handle.key;
            const bool movable=handle.key.kind==AnnotationKind::Symbol||handle.key.kind==AnnotationKind::DetailLabel||handle.key.kind==AnnotationKind::Balloon||handle.key.kind==AnnotationKind::Caption||handle.key.kind==AnnotationKind::SectionLabel||handle.key.kind==AnnotationKind::SectionEnd||handle.key.kind==AnnotationKind::Dimension||
                (handle.key.kind==AnnotationKind::Model&&std::ranges::any_of(sheet_->views,[&](const auto& view){return view.id==handle.key.view&&std::ranges::any_of(view.model_annotations,[&](const auto& item){return (item.kind==drawing::ModelAnnotationKind::Dimension||item.kind==drawing::ModelAnnotationKind::Symbol)&&model_annotation_key(item.source)==handle.key.id;});}));
            if(movable&&(selected||hovered))draw_handle(handle.point,selected);
        }
        if(!printing) {
            // Drawing XY is anchored at the lower-right corner: positive X
            // runs left and positive Y runs up. This screen-size orientation
            // aid is neither selectable document geometry nor output ink.
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            const auto zero=paper.bottomRight();
            QFont font=painter.font();font.setPixelSize(12);painter.setFont(font);
            const auto axis=[&](QPointF direction,const QColor& color,const QString& label) {
                const auto end=zero+direction*40.;
                const QPointF side{-direction.y(),direction.x()};
                painter.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
                painter.drawLine(zero,end);
                painter.drawPolyline(QPolygonF{end-direction*7.+side*3.,end,end-direction*7.-side*3.});
                painter.drawText(end+QPointF(-4,-7),label);
            };
            axis({-1,0},QColor(232,76,61),QStringLiteral("X"));
            axis({0,-1},QColor(46,204,112),QStringLiteral("Y"));
            painter.setPen(Qt::NoPen);painter.setBrush(ink);painter.drawEllipse(zero,2.,2.);
            painter.restore();
        }
    }

}
