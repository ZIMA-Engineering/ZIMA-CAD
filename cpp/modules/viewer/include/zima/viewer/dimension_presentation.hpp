#pragma once
#include <zima/kernel/annotation_layout.hpp>
#include <QLineF>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTransform>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/viewer/motion_guides.hpp>
namespace zima::viewer {
// One projected packet for painting, picking and grips. Coordinates are screen-like
// (positive Y down), in pixels or paper mm; no solid calculation or value mutation.
struct DimensionPresentation {
    bool valid{}, oblique{}, outside{};
    std::vector<QPolygonF> curves;
    std::size_t witness_count{}; // Leading straight extension strokes only.
    std::vector<std::pair<QPointF, QPointF>> arrows;
    std::array<QPointF, 3> handles{};
    QPointF text_baseline;
    double text_angle{};
};
inline double dimension_screen_dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }
inline QPointF dimension_screen_unit(QPointF a) {
    auto n = std::hypot(a.x(), a.y());
    return n > 1e-9 ? a / n : QPointF(1, 0);
}
inline QPointF motion_label_baseline(QPointF grip,QPointF center,const QRectF& bounds) {
    const auto outward=dimension_screen_unit(grip-center);
    const auto anchor=grip+outward*12.;
    return anchor+QPointF(outward.x()>=0?-bounds.left():-bounds.right(),
        outward.y()>=0?-bounds.top():-bounds.bottom());
}
inline QPointF dimension_readable_direction(QPointF direction) {
    // Camera projection can leave a nominally vertical direction a few
    // thousandths of a degree off-axis. Keep that text bottom-to-top on
    // either side of vertical instead of letting numerical drift flip it.
    constexpr double vertical_tolerance=1e-4;
    if(direction.x() < -vertical_tolerance ||
        (std::abs(direction.x())<=vertical_tolerance && direction.y()>0))
        direction=-direction;
    return direction;
}
// Invert the projected annotation plane. At an edge-on view the readable
// measuring direction still permits dragging; use its one-dimensional measure.
inline std::optional<QPointF> dimension_plane_drag(QPointF move,QPointF along,QPointF outward) {
    const double a2=dimension_screen_dot(along,along),b2=dimension_screen_dot(outward,outward);
    const double determinant=along.x()*outward.y()-along.y()*outward.x();
    if(std::abs(determinant)>1e-7*std::max(a2,b2))
        return QPointF((move.x()*outward.y()-move.y()*outward.x())/determinant,
                       (along.x()*move.y()-along.y()*move.x())/determinant);
    if(a2>=b2 && a2>1e-16)return QPointF(dimension_screen_dot(move,along)/a2,0);
    if(b2>1e-16)return QPointF(0,dimension_screen_dot(move,outward)/b2);
    return {};
}
template <class Project>
DimensionPresentation dimension_presentation(const kernel::ViewerDimension &d, Project project,
                                             double text_width, double arrow = 10, double gap = 3, bool angular_leaders = false,
                                             const QRectF& text_bounds = {}, double witness_extension = 1.5,
                                             bool angular_text_shelf = true) {
    DimensionPresentation out;
    auto a = project(d.line_first), b = project(d.line_second);
    const auto w1 = project(d.witness_first), w2 = project(d.witness_second);
    if(d.label_only) {
        const auto center=project(d.label_position.value_or(d.line_first));
        if(!std::isfinite(center.x())||!std::isfinite(center.y()))return out;
        out.handles={center,center,center};
        out.text_baseline=center+QPointF(-text_width/2,-gap);
        out.valid=true;return out;
    }
    if (d.rotation_handle) {
        const auto radial = b - w1;
        const double size = std::hypot(radial.x(), radial.y());
        if (!std::isfinite(size) || size < 1e-6) return out;
        const auto tip = w1 + radial * (140.0 / size);
        // Preserve the screen-sized grip; limits choose an arc below one turn
        // and a single circle for a span of one turn or more.
        const auto radians=[](std::optional<double> value)->std::optional<double>{return value?std::optional{*value*std::numbers::pi/180.}:std::nullopt;};
        for(const auto& [first,second]:motion_guides(d.witness_first,d.line_second,{},d.plane_normal,true,
                d.value*std::numbers::pi/180.,radians(d.motion_lower_limit),radians(d.motion_upper_limit),1.))
            out.curves.push_back({w1+(project(first)-w1)*(140.0/size),w1+(project(second)-w1)*(140.0/size)});
        out.handles = {tip, tip, tip};
        out.text_baseline = motion_label_baseline(tip,w1,
            text_bounds.isNull()?QRectF(0,-12,text_width,16):text_bounds);
        out.valid = true;
        return out;
    }
    if(angular_leaders&&d.kind==kernel::ViewerDimensionKind::Angular) {
        const auto center=project(d.label_position.value_or(d.line_first));
        for(const auto p:{w1,w2,center})if(!std::isfinite(p.x())||!std::isfinite(p.y()))return out;
        const QPointF start=center-QPointF(text_width/2,0),end=center+QPointF(text_width/2,0);
        for(const auto tip:{w1,w2}) {
            const auto join=QLineF(tip,start).length()<QLineF(tip,end).length()?start:end;
            out.curves.push_back({tip,join});
            const auto direction=dimension_screen_unit(tip-join);out.arrows.push_back({tip,d.arrows_reversed?-direction:direction});
        }
        if(angular_text_shelf)out.curves.push_back({start,end});
        out.handles={center,w1,w2};out.text_baseline=start-QPointF(0,gap);
        out.outside=true;out.valid=true;return out;
    }
    auto normal = kernel::dimension_unit(d.plane_normal);
    const auto projected_normal = project(kernel::dimension_add(d.witness_first, normal)) - w1;
    auto model_u = kernel::dimension_measurement_direction(d);
    const auto model_v = kernel::dimension_cross(normal, model_u);
    const double scale =
        std::max(QLineF(w1, project(kernel::dimension_add(d.witness_first, model_u))).length(),
                 QLineF(w1, project(kernel::dimension_add(d.witness_first, model_v))).length());
    out.oblique =
        std::hypot(projected_normal.x(), projected_normal.y()) > std::max(1e-6, scale * .015);
    const bool angular = d.kind == kernel::ViewerDimensionKind::Angular;
    const bool radial = d.kind == kernel::ViewerDimensionKind::Radius ||
                        d.kind == kernel::ViewerDimensionKind::Diameter;
    auto label_position = d.label_position;
    if (radial && label_position) {
        const auto offset = kernel::dimension_sub(*label_position, d.witness_first);
        label_position = kernel::dimension_sub(*label_position,
            kernel::dimension_scale(normal, kernel::dimension_dot(offset, normal)));
    }
    QPolygonF line;
    const auto witness=[&](QPointF start,QPointF tip) {
        const auto delta=tip-start;const double length=std::hypot(delta.x(),delta.y());
        out.curves.push_back({start,length>1e-9?tip+delta*(witness_extension/length):tip});
        ++out.witness_count;
    };
    if (angular) {
        const auto u = kernel::dimension_sub(d.line_first, d.witness_first),
                   v = kernel::dimension_cross(normal, u);
        for (int i = 0; i <= 48; ++i) {
            const double t = d.sweep_degrees * std::numbers::pi * i / (180 * 48);
            line << project(kernel::dimension_add(
                d.witness_first, kernel::dimension_add(kernel::dimension_scale(u, std::cos(t)),
                                                       kernel::dimension_scale(v, std::sin(t)))));
        }
        a = line.front();
        b = line.back();
        witness(w1,a);
        witness(w1,b);
    } else if (radial) {
        b = w2;
        a = d.kind == kernel::ViewerDimensionKind::Diameter ? w1 - (b - w1) : w1;
        line = {a, b};
    } else {
        line = {a, b};
        witness(w1,a);
        witness(w2,b);
    }
    for (auto p : line)
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            return out;
    for (auto p : {w1, w2})
        if (!std::isfinite(p.x()) || !std::isfinite(p.y()))
            return out;
    // Hide only a dimension whose projected measuring line collapses to a point.
    // An edge-on dimension plane alone is not a reason to hide a readable line.
    double projected_span=0;
    for(auto p:line)projected_span=std::max(projected_span,QLineF(line.front(),p).length());
    const bool zero_angular=angular && std::abs(d.sweep_degrees)<1e-9;
    const auto model_line=d.kind==kernel::ViewerDimensionKind::Linear
        ?kernel::dimension_sub(d.line_second,d.line_first)
        :kernel::dimension_sub(angular?d.line_first:d.witness_second,d.witness_first);
    if(!zero_angular && kernel::dimension_dot(model_line,model_line)>1e-18 && projected_span<=std::max(1e-7,scale*std::sqrt(kernel::dimension_dot(model_line,model_line))*1e-6))
        return out;
    const auto middle = angular ? line[line.size() / 2] : (a + b) * .5;
    const bool collapsed_measure=(zero_angular || d.kind==kernel::ViewerDimensionKind::Linear) &&
        kernel::dimension_dot(kernel::dimension_sub(d.line_second,d.line_first),
                              kernel::dimension_sub(d.line_second,d.line_first))<1e-18;
    const auto projected_direction=project(kernel::dimension_add(d.line_first,zero_angular?model_v:model_u))-a;
    if(collapsed_measure && QLineF(QPointF{},projected_direction).length()<1e-7)return out;
    auto along = dimension_screen_unit(
        collapsed_measure?projected_direction:angular ? line[line.size() / 2 + 1] - line[line.size() / 2 - 1] : b-a);
    auto requested = label_position ? project(*label_position) : middle;
    if (!std::isfinite(requested.x()) || !std::isfinite(requested.y()))
        return out;
    if (d.kind == kernel::ViewerDimensionKind::Radius) {
        // The measured rim and the text shelf have independent grips. All
        // three RMB modes use this same radius and its drawing plane.
        auto text_direction=out.oblique?QPointF(1,0):along;
        text_direction=dimension_readable_direction(text_direction);
        const double radius=QLineF(a,b).length();
        double position=dimension_screen_dot(requested-a,along);
        const bool beyond=position>=radius*.5;
        if(!d.radius_center_line_hidden)position=beyond?std::max(position,radius+arrow*1.7+text_width/2):std::min(position,-arrow*1.7-text_width/2);
        QPointF center,join;
        if(out.oblique){
            const double extension_side=position>=radius?1.:-1.;
            const double side=(along.x()<0?-1.:1.)*extension_side;
            const QPointF half_label(side*text_width/2,0);
            join=a+along*dimension_screen_dot(a+along*position-half_label-a,along);
            if(!d.radius_center_line_hidden){
                const double t=dimension_screen_dot(join-a,along);
                join=a+along*(beyond?std::max(t,radius+arrow*1.7):std::min(t,-arrow*1.7));
            }
            center=join+half_label;
        } else {
            center=a+along*position;
            const auto first=center-text_direction*text_width/2,last=center+text_direction*text_width/2;
            join=kernel::shelf_joins_left({b.x(),b.y(),0},{first.x(),first.y(),0},{last.x(),last.y(),0})?first:last;
        }
        const auto start=center-text_direction*text_width/2,end=center+text_direction*text_width/2;
        if(!d.radius_center_line_hidden)out.curves.push_back({a,b});
        out.curves.push_back({b,join});out.curves.push_back({start,end});
        const bool inside=dimension_screen_dot(join-b,along)<0;
        const auto arrow_direction=d.radius_center_line_hidden?(inside?along:-along):(d.arrows_reversed?along:-along);
        out.arrows={{b,arrow_direction}};
        if(!d.radius_center_line_hidden&&!d.arrows_reversed)out.curves.push_back({b,b+along*arrow*1.7});
        out.handles={center,b,b};out.outside=position<0||position>radius;
        out.text_baseline=start+QPointF(text_direction.y(),-text_direction.x())*gap;
        out.text_angle=std::atan2(text_direction.y(),text_direction.x())*180/std::numbers::pi;
        out.valid=true;return out;
    }
    double shift = dimension_screen_dot(requested - middle, along);
    if (std::abs(shift) < gap * 1.5)
        shift = 0;
    const double length = QLineF(a, b).length();
    // The user owns label placement, including text wider than the arrow span.
    // Model angular labels share the outside horizontal landing used by
    // spatial linear dimensions. Sketch/Drawing circular text stays planar.
    const bool spatial_angular_text=angular&&angular_text_shelf;
    out.outside = out.oblique || radial || spatial_angular_text || std::abs(shift) > length / 2;
    auto text_direction = out.oblique || spatial_angular_text ? QPointF(1, 0) : along;
    text_direction=dimension_readable_direction(text_direction);
    QPointF center = middle + along * shift;
    QPointF attachment;
    const bool planar_angular_text = angular && !angular_text_shelf;
    if (planar_angular_text) {
        // The label grip follows the dimension circle, including beyond the
        // measured sector. Its radial distance is owned by the arc grip.
        const auto u=kernel::dimension_sub(d.line_first,d.witness_first);
        const auto v=kernel::dimension_cross(normal,u);
        const auto screen_u=project(kernel::dimension_add(d.witness_first,u))-w1;
        const auto screen_v=project(kernel::dimension_add(d.witness_first,v))-w1;
        const auto delta=requested-w1;
        const double determinant=screen_u.x()*screen_v.y()-screen_u.y()*screen_v.x();
        double angle=d.sweep_degrees*std::numbers::pi/360.0;
        if(std::abs(determinant)>1e-12&&QLineF(requested,w1).length()>1e-9) {
            const double x=(delta.x()*screen_v.y()-delta.y()*screen_v.x())/determinant;
            const double y=(screen_u.x()*delta.y()-screen_u.y()*delta.x())/determinant;
            angle=std::atan2(y,x);
        }
        center=w1+screen_u*std::cos(angle)+screen_v*std::sin(angle);
        const double sign=d.sweep_degrees<0?-1.:1.;
        const double sweep=std::abs(d.sweep_degrees)*std::numbers::pi/180.;
        double bearing=angle*sign;
        while(bearing-sweep/2>std::numbers::pi)bearing-=2*std::numbers::pi;
        while(bearing-sweep/2<-std::numbers::pi)bearing+=2*std::numbers::pi;
        if(bearing<0||bearing>sweep) {
            const double speed=QLineF(QPointF{},-screen_u*std::sin(angle)+screen_v*std::cos(angle)).length();
            const double margin=speed>1e-9?std::asin(std::clamp(text_width/(2*speed),0.0,1.0)):0;
            const double from=bearing<0?0:sweep,to=bearing+(bearing<0?-margin:margin);
            QPolygonF extension;
            for(int i=0;i<=48;++i) {
                const double t=sign*(from+(to-from)*i/48);
                extension<<w1+screen_u*std::cos(t)+screen_v*std::sin(t);
            }
            out.curves.push_back(extension);
        }
        text_direction=dimension_screen_unit(-screen_u*std::sin(angle)+screen_v*std::cos(angle));
        text_direction=dimension_readable_direction(text_direction);
        out.outside = false;
    }
    if (out.outside && !planar_angular_text) {
        if (out.oblique || spatial_angular_text) {
            const double side = requested.x() < middle.x() - gap ? -1 : 1;
            attachment = (a.x() * side > b.x() * side) ? a : b;
            // The leader is an extension of the dimension, never a free diagonal
            // to the requested text position. An arc continues along its end tangent.
            const auto outward = collapsed_measure?along*(along.x()*side<0?-1.:1.):dimension_screen_unit(
                attachment == a ? a - line[1] : b - line[line.size() - 2]);
            // An arc's end tangent can point back across the requested side.
            // Keep its landing outward from the elbow, rather than folding
            // across the tail and selecting the other end of the shelf.
            const double shelf_side=spatial_angular_text&&std::abs(outward.x())>1e-9
                ?std::copysign(1.,outward.x()):side;
            const auto half_label = QPointF(shelf_side * text_width / 2, 0);
            double minimum_extension = arrow * 1.7;
            if (!text_bounds.isNull()) {
                // The opaque label can reach backwards from a near-vertical
                // elbow. Keep its entire mask beyond the arrow/tail, using the
                // same font bounds as painting and picking (including tolerances).
                const auto bounds = text_bounds.translated(shelf_side < 0 ? -text_width : 0, -gap);
                double backwards = 0;
                for (const auto corner : {bounds.topLeft(), bounds.topRight(), bounds.bottomLeft(), bounds.bottomRight()})
                    backwards = std::max(backwards, -dimension_screen_dot(corner, outward));
                minimum_extension += backwards;
            }
            const double extension = std::max(
                minimum_extension, dimension_screen_dot(requested - half_label - attachment, outward));
            center = attachment + outward * extension + half_label;
        } else {
            const double side = shift < 0 ? -1 : 1;
            attachment = side < 0 ? a : b;
            center = middle + along * (side * std::max(std::abs(shift),
                                                       length / 2 + arrow * 1.7 + text_width / 2));
        }
    }
    const auto start = center - text_direction * text_width / 2,
               end = center + text_direction * text_width / 2;
    out.curves.push_back(line);
    if (out.outside && !planar_angular_text) {
        const auto join =
            QLineF(attachment, start).length() < QLineF(attachment, end).length() ? start : end;
        out.curves.push_back({attachment, join});
    }
    if (!planar_angular_text) out.curves.push_back({start, end});
    const bool external = out.outside != d.arrows_reversed;
    auto first_dir = collapsed_measure?along:dimension_screen_unit(line[1] - a),
         last_dir = collapsed_measure?along:dimension_screen_unit(b - line[line.size() - 2]);
    if (!radial || d.kind == kernel::ViewerDimensionKind::Diameter)
        out.arrows.push_back({a, external ? first_dir : -first_dir});
    out.arrows.push_back({b, external ? -last_dir : last_dir});
    if (external) {
        if (!radial || d.kind == kernel::ViewerDimensionKind::Diameter)
            out.curves.push_back({a, a - first_dir * arrow * 1.7});
        out.curves.push_back({b, b + last_dir * arrow * 1.7});
    }
    out.handles = {center, a, b};
    if (d.kind == kernel::ViewerDimensionKind::Radius)
        out.handles = {center, b, b};
    // "Above" follows the readable text orientation (ISO 129-1, 5.7.2),
    // including on the lower half of a Drawing arc. A radial offset can point
    // into the glyphs after the tangent has been reversed for readability.
    const QPointF up(text_direction.y(), -text_direction.x());
    double text_gap = gap;
    if (planar_angular_text && dimension_screen_dot(up, center-w1) < 0) {
        // On the inward side, the arc curves above its tangent under the label
        // ends. Include that sagitta so the entire label clears the stroke.
        const double radius = QLineF(center,w1).length();
        const double half_width = std::max(text_width/2,
            std::max(std::abs(text_bounds.left()),std::abs(text_bounds.right()))-text_width/2);
        text_gap += radius-std::sqrt(std::max(0.0,radius*radius-half_width*half_width));
    }
    if (planar_angular_text && !text_bounds.isNull()) {
        // Wide/toleranced labels can also meet another part of the arc or its
        // continuation. Find the nearest clear baseline using the very same
        // curved strokes that painting and picking consume.
        std::vector<std::pair<double,double>> blocked;
        const double left=-text_width/2+text_bounds.left(),right=-text_width/2+text_bounds.right();
        for(const auto& curve:out.curves)if(curve.size()>2)
            for(qsizetype i=1;i<curve.size();++i) {
                const auto a=curve[i-1]-center,b=curve[i]-center;
                const double ax=dimension_screen_dot(a,text_direction),bx=dimension_screen_dot(b,text_direction);
                double first=0,last=1;
                if(std::abs(bx-ax)<1e-12) {if(ax<left||ax>right)continue;}
                else {
                    const double t1=(left-ax)/(bx-ax),t2=(right-ax)/(bx-ax);
                    first=std::max(0.,std::min(t1,t2));last=std::min(1.,std::max(t1,t2));
                    if(first>last)continue;
                }
                const double ay=dimension_screen_dot(a,up),by=dimension_screen_dot(b,up);
                const double y1=ay+(by-ay)*first,y2=ay+(by-ay)*last;
                blocked.emplace_back(std::min(y1,y2)+text_bounds.top()-gap,
                    std::max(y1,y2)+text_bounds.bottom()+gap);
            }
        std::sort(blocked.begin(),blocked.end());
        for(const auto& [first,last]:blocked)
            if(text_gap>=first&&text_gap<=last)text_gap=last;
    }
    out.text_baseline = start + up * text_gap;
    out.text_angle = std::atan2(text_direction.y(), text_direction.x()) * 180 / std::numbers::pi;
    out.valid = true;
    return out;
}
} // namespace zima::viewer
