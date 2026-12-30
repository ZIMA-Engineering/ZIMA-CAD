#include <zima/drawing/dimension_text.hpp>
#include <zima/kernel/axis_display.hpp>
#include <zima/document/dimension_layout_json.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <zima/drawing/model_annotations.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <zima/drawing/annotation_guides.hpp>
namespace zima::drawing {
namespace {
using nlohmann::json;
double dot(kernel::Vec3 a, kernel::Vec3 b) {
  return a.x * b.x + a.y * b.y + a.z * b.z;
}
kernel::Vec3 subtract(kernel::Vec3 a, kernel::Vec3 b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
kernel::Vec3 cross(kernel::Vec3 a, kernel::Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
bool pitch_cylinder_span(const kernel::ViewerDimension& d) {
  const auto span=subtract(d.line_second,d.line_first);
  const double size=std::sqrt(dot(span,span));
  if(size<=1e-9)return false;
  const auto normal=kernel::dimension_unit(d.plane_normal);
  return dot(normal,normal)>.5&&std::abs(dot(span,normal))>=size*(1-1e-10);
}
bool axial_pitch_view(const DrawingView& view,const kernel::ViewerDimension& d) {
  return pitch_cylinder_span(d)&&std::abs(dot(kernel::dimension_unit(d.plane_normal),
      kernel::dimension_unit(view.camera.depth)))<=1e-8;
}
void validate(const std::vector<ModelAnnotation> &items) {
  std::set<ModelAnnotationReference> seen;
  for (const auto &item : items) {
    if (item.source.document_id.empty() || item.source.owner_id.empty() ||
        item.source.semantic_id.empty() || !seen.insert(item.source).second)
      throw std::invalid_argument(
          "Invalid or duplicate model annotation identity");
    if (item.kind != ModelAnnotationKind::Dimension &&
        item.kind != ModelAnnotationKind::Axis &&
        item.kind != ModelAnnotationKind::Construction && item.kind != ModelAnnotationKind::Symbol)
      throw std::invalid_argument("Invalid annotation kind");
    if(item.kind==ModelAnnotationKind::Symbol) {
      if(!item.model_symbol||item.curves.size()!=item.curve_colors.size()||item.curves.size()!=item.curve_centerlines.size()||item.curves.size()!=item.curve_filled.size())
        throw std::invalid_argument("Invalid symbol annotation presentation");
      item.model_symbol->validate();
    }
    if (static_cast<int>(item.dimension_kind) < 0 ||
        static_cast<int>(item.dimension_kind) > 3)
      throw std::invalid_argument("Invalid dimension annotation kind");
    auto point = [](Point2 p) {
      if (!std::isfinite(p.x) || !std::isfinite(p.y))
        throw std::invalid_argument("Invalid annotation position");
    };
    for (auto value : item.plane_normal)
      if (!std::isfinite(value))
        throw std::invalid_argument("Invalid annotation plane normal");
    point(item.text_anchor);
    for (const auto &line : item.curves)
      for (auto p : line)
        point(p);
    if (!std::isfinite(item.value))
      throw std::invalid_argument("Invalid annotation value");
    for (const auto &[key, p] : item.paper_handles) {
      if (key.empty())
        throw std::invalid_argument("Empty annotation handle");
      point(p);
    }
  }
}
} // namespace
std::optional<std::array<kernel::Vec3,2>> pitch_line_endpoints(const DrawingView& view,const ModelAnnotation& item) {
    if(!pitch_line_annotation(item))return std::nullopt;
    const auto& d=*item.model_dimension;
    if(!axial_pitch_view(view,d)||!std::isfinite(d.value)||d.value<=0)return std::nullopt;
    const double sign=item.source.semantic_id=="gear:pitch-cylinder:first"?1.:-1.;
    const auto radial=kernel::dimension_scale(kernel::dimension_unit(cross(d.plane_normal,view.camera.depth)),sign*d.value/2);
    return std::array{kernel::dimension_add(d.line_first,radial),kernel::dimension_add(d.line_second,radial)};
}
AxisAnnotationGeometry axis_annotation_geometry(const DrawingView &view, const ModelAnnotation &item) {
    AxisAnnotationGeometry out;
    if (view.scale <= 0)
        return out;
    const auto project = [&](kernel::Vec3 p) {
        return Point2{dot(p, view.camera.horizontal), dot(p, view.camera.vertical)};
    };
    if(circular_axis_annotation(item)) {
        const auto& d=*item.model_dimension;
        if(axial_pitch_view(view,d))return out;
        const auto center=d.witness_first;
        const auto u=kernel::dimension_unit(subtract(d.witness_second,center));
        const auto v=kernel::dimension_unit(cross(d.plane_normal,u));
        const double radius=d.value/2;
        if(radius<=0||dot(u,u)<.5||dot(v,v)<.5)return out;
        out.center=project(center);
        // Only presentation is sampled; the persisted center, plane and radius
        // remain exact and are reused by measurement and camera reprojection.
        const double step=2*std::acos(std::max(-1.,1-.005/(view.scale*radius)));
        const auto count=static_cast<unsigned>(std::max(64.,std::ceil(2*std::numbers::pi/std::max(step,1e-6))));
        auto& curve=out.curves.emplace_back();curve.reserve(count+1);
        for(unsigned i=0;i<count;++i){const double a=2*std::numbers::pi*i/count;
            curve.push_back(project(kernel::dimension_add(center,kernel::dimension_add(
                kernel::dimension_scale(u,radius*std::cos(a)),kernel::dimension_scale(v,radius*std::sin(a))))));}
        curve.push_back(curve.front());return out;
    }
    Point2 a, b;
    if(pitch_line_annotation(item)) {
        const auto ends=pitch_line_endpoints(view,item);if(!ends)return out;
        a=project((*ends)[0]);b=project((*ends)[1]);
    } else if (item.model_axis) {
        a=project((*item.model_axis)[0]);b=project((*item.model_axis)[1]);
    } else if (!item.curves.empty() && item.curves.front().size()>=2) {
        a=item.curves.front().front();b=item.curves.front().back();
    } else return out;
    out.center = {(a.x + b.x) * .5, (a.y + b.y) * .5};
    const auto c = out.center;
    const double dx = b.x - a.x, dy = b.y - a.y, padding = 2 / view.scale;
    if ((std::abs(dx) + std::abs(dy)) * view.scale < 1e-7) {
        double left=c.x-3/view.scale, right=c.x+3/view.scale,
               bottom=c.y-3/view.scale, top=c.y+3/view.scale;
        if (item.model_envelope.valid) {
            left=right=c.x;bottom=top=c.y;
            for (const auto corner : item.model_envelope.corners()) {
                const auto p=project(corner);
                left=std::min(left,p.x);right=std::max(right,p.x);
                bottom=std::min(bottom,p.y);top=std::max(top,p.y);
            }
            left-=padding;right+=padding;bottom-=padding;top+=padding;
        }
        out.curves={{c,{left,c.y}},{c,{right,c.y}},{c,{c.x,bottom}},{c,{c.x,top}}};
    } else {
        const double size=std::hypot(dx,dy), ux=dx/size, uy=dy/size;
        double low=-size/2, high=size/2;
        if (item.model_envelope.valid) {
            low=high=0;
            for (const auto corner : item.model_envelope.corners()) {
                const auto p=project(corner);
                const double t=(p.x-c.x)*ux+(p.y-c.y)*uy;
                low=std::min(low,t);high=std::max(high,t);
            }
        }
        out.curves={{{c.x+ux*(low-padding),c.y+uy*(low-padding)},
                     {c.x+ux*(high+padding),c.y+uy*(high+padding)}}};
    }
    return out;
}
kernel::ModelEnvelope drawing_dimension_envelope(const DrawingView& view,const ModelAnnotation& item) {
    if(!view.detail_view)return item.model_envelope;
    const auto bounds=annotation_bounds(view);if(!bounds)return {};
    const auto low=break_map(view,(*bounds)[0],true),high=break_map(view,(*bounds)[1],true);
    kernel::ModelEnvelope frame;
    frame.axes={view.camera.horizontal,view.camera.vertical,kernel::dimension_cross(view.camera.horizontal,view.camera.vertical)};
    const double depth=item.model_dimension?kernel::dimension_dot(item.model_dimension->witness_first,frame.axes[2]):0;
    frame.minimum={low.x,low.y,depth};frame.maximum={high.x,high.y,depth};frame.valid=true;
    return frame;
}
kernel::ViewerDimension drawing_model_dimension(const DrawingView& view,const ModelAnnotation& item) {
    auto source=*item.model_dimension;
    const auto view_normal=kernel::dimension_unit(kernel::dimension_cross(view.camera.horizontal,view.camera.vertical));
    const bool edge_on_diameter=source.kind==kernel::ViewerDimensionKind::Diameter&&
        std::abs(kernel::dimension_dot(kernel::dimension_unit(source.plane_normal),view_normal))<1e-8;
    if(edge_on_diameter) {
        // In an axial view the circle projects to its full diameter. Keep the
        // source parameter intact and lay out its two silhouette witnesses in
        // the sheet plane, so ordinary linear grips produce extension lines.
        const auto center=source.witness_first;
        const auto radius=std::sqrt(kernel::dimension_dot(kernel::dimension_sub(source.witness_second,center),kernel::dimension_sub(source.witness_second,center)));
        auto u=kernel::dimension_unit(kernel::dimension_cross(source.plane_normal,view_normal));
        const double x=kernel::dimension_dot(u,view.camera.horizontal),y=kernel::dimension_dot(u,view.camera.vertical);
        if((std::abs(x)>=std::abs(y)?x:y)<0)u=kernel::dimension_scale(u,-1);
        const auto outward=kernel::dimension_cross(view_normal,u);
        source.kind=kernel::ViewerDimensionKind::Linear;
        source.measurement_direction=u;source.plane_normal=view_normal;
        source.witness_first=source.line_first=kernel::dimension_sub(center,kernel::dimension_scale(u,radius));
        source.witness_second=source.line_second=kernel::dimension_add(center,kernel::dimension_scale(u,radius));
        source.label_position=kernel::dimension_add(center,kernel::dimension_scale(outward,2));
    }
    if(source.kind==kernel::ViewerDimensionKind::Linear) {
        const auto u=kernel::dimension_measurement_direction(source);
        const auto old_v=kernel::dimension_unit(kernel::dimension_cross(source.plane_normal,u));
        const auto view_normal=kernel::dimension_unit(kernel::dimension_cross(view.camera.horizontal,view.camera.vertical));
        auto normal=kernel::dimension_unit(kernel::dimension_sub(view_normal,
            kernel::dimension_scale(u,kernel::dimension_dot(view_normal,u))));
        if(kernel::dimension_dot(normal,normal)>.5&&kernel::dimension_dot(old_v,old_v)>.5) {
            if(kernel::dimension_dot(normal,source.plane_normal)<0)normal=kernel::dimension_scale(normal,-1);
            const auto next_v=kernel::dimension_unit(kernel::dimension_cross(normal,u));
            const auto rotate=[&](kernel::Vec3 p,kernel::Vec3 origin) {
                const auto delta=kernel::dimension_sub(p,origin);
                return kernel::dimension_add(origin,kernel::dimension_add(
                    kernel::dimension_scale(u,kernel::dimension_dot(delta,u)),
                    kernel::dimension_scale(next_v,kernel::dimension_dot(delta,old_v))));
            };
            source.line_first=rotate(source.line_first,source.witness_first);
            source.line_second=rotate(source.line_second,source.witness_second);
            if(source.label_position)source.label_position=rotate(*source.label_position,source.witness_first);
            source.plane_normal=normal;
        }
    }
    auto layout=item.view_layout.value_or(item.model_layout);
    if(edge_on_diameter) {
        auto style=layout.text_style.value_or(kernel::dimension_text_style(*item.model_dimension));
        style.prefix+="⌀";
        layout.text_style=std::move(style);
    }
    // Model quarter-turns describe its 3D presentation. A drawing derives its
    // own readable plane; an explicit drawing override still remains editable.
    if(!item.view_layout)layout.plane_quarter_turns=0;
    return kernel::layout_dimension(source,drawing_dimension_envelope(view,item),layout);
}
ModelAnnotation project_model_annotation(const DrawingView& view,ModelAnnotation item) {
  if(origin_annotation(item.source)){item.visible=false;item.curves.clear();return item;}
    if(pitch_line_annotation(item)) {
        item.model_axis=pitch_line_endpoints(view,item);
        const auto geometry=axis_annotation_geometry(view,item);
        item.curves=geometry.curves;item.text_anchor=geometry.center;item.text.clear();
        item.value=item.model_dimension->value;return item;
    }
    if(circular_axis_annotation(item)) {
        auto circle=axis_annotation_geometry(view,item);
        item.curves=std::move(circle.curves);item.text_anchor=circle.center;item.text.clear();
        item.value=item.model_dimension->value;return item;
    }
    if(item.model_symbol) {
        if(!std::isfinite(view.scale)||view.scale<=0)throw std::invalid_argument("Invalid symbol view scale");
        auto placed=*item.model_symbol;placed.symbol.visible=true;const auto original=placed.frame;
        const auto mapped=break_map(view,{dot(original.origin,view.camera.horizontal),dot(original.origin,view.camera.vertical)});
        const auto contact=Point2{mapped.x*view.scale,mapped.y*view.scale};
        const double u=dot(original.x,view.camera.horizontal),v=dot(original.x,view.camera.vertical);
        double angle=std::hypot(u,v)>1e-8?std::atan2(v,u):0;
        // The source plane may face away from the sheet. Keep the paper
        // definition readable without mirroring it; retain the authored angle.
        if(angle>std::numbers::pi/2)angle-=std::numbers::pi;
        if(angle<-std::numbers::pi/2)angle+=std::numbers::pi;
        const double c=std::cos(angle),s=std::sin(angle);
        placed.frame={{contact.x,contact.y,0},{c,s,0},{-s,c,0}};placed.offset_z=0;
        if(const auto handle=item.paper_handles.find("text");handle!=item.paper_handles.end()) {
            const auto local=placed.frame.local({handle->second.x,handle->second.y,0});placed.symbol.x=local.x;placed.symbol.y=local.y;
        }
        const auto grip=placed.frame.world({placed.symbol.x,placed.symbol.y,0});item.text_anchor={grip.x/view.scale,grip.y/view.scale};
        item.text.clear();item.curves.clear();item.curve_colors.clear();item.curve_centerlines.clear();item.curve_filled.clear();
        for(const auto& edge:placed.viewer_mesh(angle*180/std::numbers::pi).edges) {
            auto& curve=item.curves.emplace_back();for(const auto p:edge.points)curve.push_back({p.x/view.scale,p.y/view.scale});
            item.curve_colors.push_back(edge.color);item.curve_centerlines.push_back(edge.dash_dot);item.curve_filled.push_back(edge.filled_text);
        }
        return item;
    }
    if(item.model_axis) {
        const auto project=[&](kernel::Vec3 p){return Point2{dot(p,view.camera.horizontal),dot(p,view.camera.vertical)};};
        item.curves={{project((*item.model_axis)[0]),project((*item.model_axis)[1])}};
        return item;
    }
    if(!item.model_dimension)return item;
    const auto d=drawing_model_dimension(view,item);
    const auto project=[&](kernel::Vec3 p){return Point2{dot(p,view.camera.horizontal),dot(p,view.camera.vertical)};};
      item.value = d.value;
      item.plane_normal = {d.plane_normal.x, d.plane_normal.y,
                           d.plane_normal.z};
      item.dimension_kind = d.kind;
      item.text_anchor = project(d.label_position.value_or(d.line_second));
      // A layout may cache generated model text in display_text_override.
      // Format its source style for the sheet; only an authored style override
      // is literal text and should bypass implicit millimetres.
      item.text = sheet_dimension_text(d,sheet_dimension_style(kernel::dimension_text_style(d)));
      if (d.kind == kernel::ViewerDimensionKind::Angular) {
        const auto u = subtract(d.line_first, d.witness_first);
        const double radius = std::sqrt(dot(u, u)),
                     normal_length =
                         std::sqrt(dot(d.plane_normal, d.plane_normal));
        if (radius <= 1e-12 || normal_length <= 1e-12)
          throw std::invalid_argument("Invalid angular annotation frame");
        auto v = cross(d.plane_normal, u);
        v = {v.x / normal_length, v.y / normal_length, v.z / normal_length};
        if (!std::isfinite(d.sweep_degrees) || std::abs(d.sweep_degrees) > 3600)
          throw std::invalid_argument("Invalid angular annotation sweep");
        std::vector<Point2> arc;
        const double angle = d.sweep_degrees * std::numbers::pi / 180.;
        const int count = std::max(
            2, static_cast<int>(std::ceil(std::abs(d.sweep_degrees) / 3.)));
        if (count > 1200)
          throw std::invalid_argument("Invalid angular annotation sweep");
        for (int i = 0; i <= count; ++i) {
          double t = angle * i / count;
          arc.push_back(project(
              {d.witness_first.x + u.x * std::cos(t) + v.x * std::sin(t),
               d.witness_first.y + u.y * std::cos(t) + v.y * std::sin(t),
               d.witness_first.z + u.z * std::cos(t) + v.z * std::sin(t)}));
        }
        item.curves = {std::move(arc),
                       {project(d.witness_first), project(d.line_first)},
                       {project(d.witness_first), project(d.line_second)}};
      } else
        item.curves = {{project(d.witness_first), project(d.line_first)},
                       {project(d.line_first), project(d.line_second)},
                       {project(d.line_second), project(d.witness_second)}};
    return item;
}
void refresh_model_annotations(DrawingView &view,
                               std::span<const ModelAnnotationSource> sources) {
  auto next = view.model_annotations;
  std::erase_if(next,[](const auto& item){return origin_annotation(item.source);});
  for (auto &item : next)
    item.unresolved = true;
  std::set<ModelAnnotationReference> incoming;
  const auto family_owner = [](const std::string &document_id) {
    const auto separator = document_id.find(":family:");
    return separator == std::string::npos ? document_id
                                         : document_id.substr(0, separator);
  };
  const auto canonical_owner = [&](const ModelAnnotationReference &reference) {
    const auto root = family_owner(reference.document_id);
    if (reference.owner_id == reference.document_id)
      return root;
    if (reference.owner_id == reference.document_id + ":origin")
      return root + ":origin";
    return reference.owner_id;
  };
  const auto same_family_annotation = [&](const ModelAnnotation &stored,
                                          const ModelAnnotation &current) {
    return stored.kind == current.kind &&
           family_owner(stored.source.document_id) ==
               family_owner(current.source.document_id) &&
           canonical_owner(stored.source) == canonical_owner(current.source) &&
           stored.source.semantic_id == current.source.semantic_id &&
           stored.source.instance_path == current.source.instance_path;
  };
  const auto project = [&](kernel::Vec3 p) {
    return Point2{dot(p, view.camera.horizontal), dot(p, view.camera.vertical)};
  };
  const auto add = [&](ModelAnnotation item) {
    if(origin_annotation(item.source))return;
    if (!incoming.insert(item.source).second)
      throw std::invalid_argument(
          "Ambiguous model annotation source: " + item.source.document_id +
          "/" + item.source.instance_path + "/" + item.source.owner_id + "/" +
          item.source.semantic_id);
    auto old = std::find_if(next.begin(), next.end(), [&](const auto &x) {
      return x.source == item.source;
    });
    // A Family Table member is another calculated state of the same authored
    // model.  Its document namespace changes, while feature semantics and
    // occurrence ownership remain stable.  Carry the Drawing presentation to
    // the corresponding member annotation and project its current geometry.
    if (old == next.end())
      old = std::find_if(next.begin(), next.end(), [&](const auto &x) {
        return same_family_annotation(x, item);
      });
    if (old != next.end()) {
      if (old->kind != item.kind)
        throw std::invalid_argument("Annotation source changed kind");
      item.visible = old->visible;
      item.paper_handles = old->paper_handles;
      // The generated Bend text and contact follow the source model; its
      // existing embedded symbol fields retain the Drawing's presentation.
      if(item.model_symbol&&old->model_symbol&&item.model_symbol->symbol.id.starts_with("bend-note:")) {
        item.model_symbol->leader=old->model_symbol->leader;
        item.model_symbol->leader_ending=old->model_symbol->leader_ending;
        item.model_symbol->short_shelf=old->model_symbol->short_shelf;
        item.model_symbol->shelf_length=old->model_symbol->shelf_length;
      }
      item.view_layout=old->view_layout;
      item.handle_camera_horizontal=old->handle_camera_horizontal;item.handle_camera_vertical=old->handle_camera_vertical;
      item=project_model_annotation(view,std::move(item));
      *old = std::move(item);
    } else
      next.push_back(std::move(item));
  };
  for (const auto &source : sources) {
    const auto identity = [&](const auto &r) {
      if (!r.instance_path.empty() && r.instance_path != source.instance_path)
        throw std::invalid_argument("Annotation occurrence ownership mismatch");
      return ModelAnnotationReference{source.document_id, r.owner_id,
                                      r.semantic_key, source.instance_path};
    };
    for (const auto &d : source.dimensions) {
      if(d.rotation_handle)continue; // View manipulation controls are not Drawing annotations.
      ModelAnnotation item;
      item.source = identity(d.reference);
      if(d.reference.semantic_key=="gear:pitch-circle") {
        item.kind=ModelAnnotationKind::Axis;item.model_dimension=d;
        if(pitch_cylinder_span(d))for(const auto* semantic:{"gear:pitch-cylinder:first","gear:pitch-cylinder:second"}) {
          auto line=item;line.source.semantic_id=semantic;
          add(project_model_annotation(view,std::move(line)));
        }
        item=project_model_annotation(view,std::move(item));add(std::move(item));continue;
      }
      item.kind = ModelAnnotationKind::Dimension;
      item.model_dimension=d;item.model_envelope=source.envelope;
      if(auto frame=source.object_frames.find({d.reference.owner_id,d.reference.instance_path});frame!=source.object_frames.end()&&frame->second.valid)item.model_envelope=frame->second;
      if(item.model_envelope.valid)item.model_layout.envelope_offset=8.0;
      if(const auto* layout=kernel::find_dimension_layout(source.layouts,d.reference))item.model_layout=*layout;
      item=project_model_annotation(view,std::move(item));
      add(std::move(item));
    }
    for (const auto &edge : source.construction) {
      if (!edge.construction || edge.reference.semantic_key.starts_with("symbol:"))
        continue;
      ModelAnnotation item;
      item.source = identity(edge.reference);
      item.kind = ModelAnnotationKind::Construction;
      std::vector<Point2> curve;
      const auto overhang=kernel::axis_curve_overhang(edge);
      if(overhang)curve.push_back(project((*overhang)[0]));
      for (auto p : edge.points)
        curve.push_back(project(p));
      if(overhang)curve.push_back(project((*overhang)[1]));
      item.curves.push_back(std::move(curve));
      add(std::move(item));
    }
    for(const auto& symbol:source.symbols) {
      ModelAnnotation item;item.source={source.document_id,symbol.symbol.id,"symbol:"+symbol.symbol.id,source.instance_path};
      item.kind=ModelAnnotationKind::Symbol;item.model_symbol=symbol;item.unresolved=symbol.unresolved;
      item=project_model_annotation(view,std::move(item));add(std::move(item));
    }
    const auto add_axis = [&](const kernel::ViewerAxis& axis) {
      ModelAnnotation item;
      item.source = identity(axis.reference);
      item.kind = ModelAnnotationKind::Axis;
      item.model_envelope=source.envelope;
      if(auto frame=source.object_frames.find({axis.reference.owner_id,axis.reference.instance_path});
         frame!=source.object_frames.end() && frame->second.valid &&
         kernel::dimension_dot(kernel::dimension_sub(frame->second.maximum,frame->second.minimum),
                               kernel::dimension_sub(frame->second.maximum,frame->second.minimum))>1e-12)
          item.model_envelope=frame->second;
      if(auto frame=source.axis_frames.find({axis.reference.owner_id,axis.reference.semantic_key});
         frame!=source.axis_frames.end() && frame->second.valid)item.model_envelope=frame->second;
      item.text_anchor = project(axis.point);
      const double length = std::sqrt(dot(axis.direction, axis.direction));
      if (length <= 1e-12 || !std::isfinite(axis.display_length) ||
          axis.display_length <= 0)
        throw std::invalid_argument("Invalid model axis");
      auto a = axis.point, b = a;
      const double half = kernel::axis_display_length(axis) / 2 / length;
      a = {a.x - axis.direction.x * half, a.y - axis.direction.y * half,
           a.z - axis.direction.z * half};
      b = {b.x + axis.direction.x * half, b.y + axis.direction.y * half,
           b.z + axis.direction.z * half};
      item.model_axis=std::array<kernel::Vec3,2>{a,b};
      item.curves = {{project(a), project(b)}};
      add(std::move(item));
    };
    for (const auto &axis : source.axes) add_axis(axis);
    for (const auto& symmetry : source.symmetry_planes) {
      const auto normal=kernel::dimension_unit(symmetry.plane.normal);
      const auto depth=kernel::dimension_unit(view.camera.depth);
      // A plane has a unique projected line only when it contains the viewing
      // direction. Use exact plane/camera data and an angular tolerance in rad.
      constexpr double edge_on_tolerance=1e-8;
      if(kernel::dimension_dot(normal,normal)<.5 || kernel::dimension_dot(depth,depth)<.5 ||
          std::abs(kernel::dimension_dot(normal,depth))>edge_on_tolerance)continue;
      auto direction=kernel::dimension_unit(kernel::dimension_cross(normal,depth));
      const double horizontal=dot(direction,view.camera.horizontal),vertical=dot(direction,view.camera.vertical);
      if((std::abs(horizontal)>=std::abs(vertical)?horizontal:vertical)<0)
        direction=kernel::dimension_scale(direction,-1);
      kernel::ViewerAxis axis;axis.reference=symmetry.reference;
      axis.point=symmetry.plane.point;axis.direction=direction;axis.display_length=10;
      add_axis(axis);
    }
  }
  validate(next);
  view.model_annotations = std::move(next);
}
std::string
serialize_model_annotations(const std::vector<ModelAnnotation> &items) {
  validate(items);
  json result = json::array();
  for (const auto &item : items) {
    json curves = json::array(), handles = json::object();
    for (const auto &line : item.curves) {
      json points = json::array();
      for (auto p : line)
        points.push_back({p.x, p.y});
      curves.push_back(std::move(points));
    }
    for (const auto &[key, p] : item.paper_handles)
      handles[key] = {p.x, p.y};
    result.push_back({{"source",
                       {{"document", item.source.document_id},
                        {"owner", item.source.owner_id},
                        {"semantic", item.source.semantic_id},
                        {"instance", item.source.instance_path}}},
                      {"kind", static_cast<int>(item.kind)},
                      {"dimension_kind", static_cast<int>(item.dimension_kind)},
                      {"plane_normal", item.plane_normal},
                      {"curves", curves},
                      {"text_anchor", {item.text_anchor.x, item.text_anchor.y}},
                      {"text", item.text},
                      {"value", item.value},
                      {"visible", item.visible},
                      {"model_axis",item.model_axis?json{document::dimension_vec_json((*item.model_axis)[0]),document::dimension_vec_json((*item.model_axis)[1])}:json(nullptr)},
                      {"model_symbol",item.model_symbol?json(*item.model_symbol):json(nullptr)},
                      {"curve_colors",item.curve_colors},{"curve_centerlines",item.curve_centerlines},
                      {"curve_filled",item.curve_filled},
                      {"unresolved", item.unresolved},
                      {"paper_handles", handles},
                      {"model_dimension",item.model_dimension?document::dimension_geometry_json(*item.model_dimension):json(nullptr)},
                      {"model_envelope",{{"minimum",document::dimension_vec_json(item.model_envelope.minimum)},{"maximum",document::dimension_vec_json(item.model_envelope.maximum)},{"valid",item.model_envelope.valid},{"origin",document::dimension_vec_json(item.model_envelope.origin)},{"axes",{document::dimension_vec_json(item.model_envelope.axes[0]),document::dimension_vec_json(item.model_envelope.axes[1]),document::dimension_vec_json(item.model_envelope.axes[2])}}}},
                      {"model_layout",document::dimension_layout_json(item.model_layout)},
                      {"view_layout",item.view_layout?document::dimension_layout_json(*item.view_layout):json(nullptr)},
                      {"handle_camera_horizontal",item.handle_camera_horizontal},{"handle_camera_vertical",item.handle_camera_vertical}});
  }
  return result.dump();
}
std::vector<ModelAnnotation>
deserialize_model_annotations(const std::string &value) {
  std::vector<ModelAnnotation> result;
  auto root = json::parse(value);
  if (!root.is_array())
    throw std::invalid_argument("Annotation list expected");
  for (const auto &j : root) {
    ModelAnnotation item;
    const auto &r = j.at("source");
    item.source = {r.at("document"), r.at("owner"), r.at("semantic"),
                   r.at("instance")};
    item.kind = static_cast<ModelAnnotationKind>(j.at("kind").get<int>());
    item.dimension_kind =
        static_cast<kernel::ViewerDimensionKind>(j.value("dimension_kind", 0));
    item.plane_normal = j.at("plane_normal").get<std::array<double, 3>>();
    for (const auto &line : j.at("curves")) {
      std::vector<Point2> points;
      for (const auto &p : line)
        points.push_back({p.at(0), p.at(1)});
      item.curves.push_back(std::move(points));
    }
    item.text_anchor = {j.at("text_anchor").at(0), j.at("text_anchor").at(1)};
    item.text = j.at("text");
    item.value = j.at("value");
    item.visible = j.at("visible");
    if(j.contains("model_axis")&&!j.at("model_axis").is_null())
        item.model_axis=std::array<kernel::Vec3,2>{document::dimension_vec_from_json(j.at("model_axis").at(0)),document::dimension_vec_from_json(j.at("model_axis").at(1))};
    item.unresolved = j.at("unresolved");
    for (const auto &[key, p] : j.at("paper_handles").items())
      item.paper_handles[key] = {p.at(0), p.at(1)};
    if(j.contains("model_dimension")&&!j.at("model_dimension").is_null())item.model_dimension=document::dimension_geometry_from_json(j.at("model_dimension"));
    if(j.contains("model_symbol")&&!j.at("model_symbol").is_null())item.model_symbol=j.at("model_symbol").get<symbols::Placement>();
    item.curve_colors=j.value("curve_colors",std::vector<std::string>{});item.curve_centerlines=j.value("curve_centerlines",std::vector<bool>{});
    item.curve_filled=j.value("curve_filled",std::vector<bool>{});
    if(j.contains("model_envelope")){const auto& b=j.at("model_envelope");item.model_envelope={document::dimension_vec_from_json(b.at("minimum")),document::dimension_vec_from_json(b.at("maximum")),b.at("valid")};if(b.contains("origin"))item.model_envelope.origin=document::dimension_vec_from_json(b.at("origin"));if(b.contains("axes"))for(int i=0;i<3;++i)item.model_envelope.axes[i]=document::dimension_vec_from_json(b.at("axes").at(i));}
    if(j.contains("model_layout"))item.model_layout=document::dimension_layout_from_json(j.at("model_layout"));
    if(j.contains("view_layout")&&!j.at("view_layout").is_null())item.view_layout=document::dimension_layout_from_json(j.at("view_layout"));
    if(j.contains("handle_camera_horizontal"))item.handle_camera_horizontal=j.at("handle_camera_horizontal").get<std::array<double,3>>();
    if(j.contains("handle_camera_vertical"))item.handle_camera_vertical=j.at("handle_camera_vertical").get<std::array<double,3>>();
    if(origin_annotation(item.source))item.visible=false;
    result.push_back(std::move(item));
  }
  validate(result);
  return result;
}
ShowEraseSession::ShowEraseSession(const DrawingView &view)
    : initial_(view.model_annotations) {
  if(!view.explosion_id.empty())
    std::erase_if(initial_,[](const auto& item){return item.kind==ModelAnnotationKind::Dimension;});
  validate(initial_);
}
std::vector<ModelAnnotationReference>
ShowEraseSession::candidates(ShowEraseMode mode,
                             const std::set<ModelAnnotationKind> &kinds) const {
  return show_erase_candidates(initial_, mode, kinds);
}
std::vector<ModelAnnotationReference> show_erase_candidates(
    std::span<const ModelAnnotation> items, ShowEraseMode mode,
    const std::set<ModelAnnotationKind>& kinds) {
  std::vector<ModelAnnotationReference> result;
  for (const auto &item : items)
    if (!item.unresolved &&
        !origin_annotation(item.source) &&
        (!(circular_axis_annotation(item)||pitch_line_annotation(item))||!item.curves.empty()) &&
        kinds.contains(item.kind) &&
        item.visible == (mode == ShowEraseMode::Erase))
      result.push_back(item.source);
  return result;
}
std::vector<ModelAnnotation> ShowEraseSession::preview(
    ShowEraseMode mode, ShowEraseSelection selection,
    const std::set<ModelAnnotationKind> &kinds,
    const std::set<ModelAnnotationReference> &selected) const {
  const auto offered = candidates(mode, kinds);
  for (const auto &id : selected)
    if (std::find(offered.begin(), offered.end(), id) == offered.end())
      throw std::invalid_argument("Annotation was not offered by the command");
  auto next = initial_;
  for (auto &item : next) {
    if (std::find(offered.begin(), offered.end(), item.source) == offered.end())
      continue;
    const bool keep = selection == ShowEraseSelection::KeepSelected
                          ? selected.contains(item.source)
                          : !selected.contains(item.source);
    item.visible = keep;
  }
  return next;
}
} // namespace zima::drawing
