#include <zima/document/feature_parameter_dimensions.hpp>
#include <zima/document/mech_gear.hpp>
#include <zima/sketcher/text_geometry.hpp>
#include <zima/document/feature_length_dimensions.hpp>
#include <zima/document/holes.hpp>
#include <zima/document/sheet_form_definition.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/document/component_source.hpp>
#include <zima/document/native_read_capture.hpp>
#include <zima/workspace/drawing_sources.hpp>
#include "drawing_assembly_metadata.hpp"
#include <zima/workspace/mech_keyway_operations.hpp>
#include <zima/document/history_reference_view.hpp>
#include <algorithm>
#include <cctype>
#include <zima/document/file_path.hpp>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <charconv>
#include <chrono>
#include <numbers>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/feature_sketches.hpp>
#include <zima/kernel/sheet_material.hpp>
#include <zima/kernel/solid_state_ancestry.hpp>
#include <zima/workspace/workspace.hpp>
namespace zima::workspace {
namespace {
symbols::Placement bending_tool_symbol(const document::PartDocument& part,
        const document::HistoryContainer& feature,const kernel::SheetMaterialDefinition& region,
        const document::BendingToolRecord& tool) {
  using namespace kernel::sheet_material;
  const auto number=[](double value){char buffer[64];const auto r=std::to_chars(buffer,buffer+sizeof(buffer),value,std::chars_format::general,8);return std::string(buffer,r.ptr);};
  auto sketch=sketcher::Sketch::create_default();sketch.id="bend-note-sketch:"+region.owner_id;
  sketcher::SketchText text;text.id=sketch.id+":text";text.height=3.5;text.anchor_y=3.5;
  text.value=number(std::abs(region.angle)*180/std::numbers::pi)+"° · Ri "+number(tool.inside_radius_mm)+
      " · "+tool.name+" · V"+number(tool.opening_mm);
  if(!tool.punch.empty())text.value+=" / "+tool.punch;
  text.modeling_geometry=false;text.drawing_keep_readable=true;
  text.anchor_point_id=text.id+":anchor";
  auto anchor=sketcher::Sketch::create_point(text.anchor_x,text.anchor_y);
  anchor.id=text.anchor_point_id;anchor.construction=true;sketch.points.push_back(std::move(anchor));
  sketcher::rebuild_text_contours(text,true);sketch.add_text(std::move(text));
  symbols::Definition definition;definition.id="bend-note-definition:"+region.owner_id;
  definition.name=feature.name;definition.default_variant="default";
  definition.variants["default"].sketches={sketch.id};definition.sketches={std::move(sketch)};
  symbols::Placement result;result.symbol.id="bend-note:"+region.owner_id;
  result.symbol.definition=definition.serialized();result.symbol.variant="default";
  result.leader=true;result.symbol.x=15;result.symbol.y=5;
  const Coordinate middle{0,region.angle*region.neutral_radius/2,region.thickness_sign<0?-region.thickness:0};
  const auto axes=basis(region,middle);result.frame={point(region,middle),axes[0],axes[1]};
  kernel::ViewerMesh carrier;carrier.vertices={result.frame.origin,add(result.frame.origin,result.frame.x),add(result.frame.origin,result.frame.y)};
  if(const auto* body=part.body_owner_for_object(feature.id))carrier=part.place_body_mesh(std::move(carrier),body->scope.id);
  result.frame={carrier.vertices[0],sub(carrier.vertices[1],carrier.vertices[0]),sub(carrier.vertices[2],carrier.vertices[0])};
  result.unresolved=!feature.placement.reference_valid;result.validate();return result;
}
symbols::Placement form_symbol(const document::PartDocument& part,
        const document::HistoryContainer& feature,const kernel::SheetMaterialDefinition& material) {
  using namespace kernel::sheet_material;
  const auto source=document::stored_sheet_form_definition(feature.sheet_form);
  const auto original=std::ranges::find(source.part.sketches,source.symbol_sketch,&sketcher::Sketch::id);
  if(original==source.part.sketches.end())throw std::invalid_argument("Invalid FORM definition.");
  // Preserve the independent authored Sketch. The drawing adapter owns a
  // standalone local XY copy of its evaluated curves; external supports and
  // dimensions are editing context, rather than manufacturing symbol strokes.
  auto sketch=original->evaluated_profile_sketch();
  sketch.owner_container_id.clear();sketch.plane_reference_owner_id.clear();
  sketch.external_references.clear();sketch.constraints.clear();sketch.dimensions.clear();
  sketch.plane=sketcher::SketchPlane::XY;sketch.plane_offset=0;sketch.refresh_default_frame();
  symbols::Definition definition;definition.id="form:symbol-definition:"+feature.id;
  definition.name=feature.sheet_form.source_name;definition.default_variant="default";
  definition.variants[definition.default_variant].sketches={sketch.id};definition.sketches={std::move(sketch)};
  symbols::Placement result;result.symbol.id="form:symbol:"+material.owner_id;
  result.symbol.definition=definition.serialized();result.symbol.variant=definition.default_variant;
  const auto request=document::sheet_form_request(source,{}, {},{0,1,0},{1,0,0},feature.sheet_form.thickness);
  kernel::ViewerMesh basis;const auto origin=original->world_point(0,0);
  basis.vertices={origin,add(origin,original->x_axis()),add(origin,original->y_axis())};
  basis=source.part.place_body_mesh(std::move(basis),source.bodies[3]);
  const auto source_z=cross(request.source_x,request.source_normal);
  // Reflection preserves the authored tangent and material side. Rebuilding
  // it with a cross product here would mirror the copied symbol a second time.
  const auto destination_z=mul(material.tangent,-1.);
  const auto vector=[&](kernel::Vec3 p) {return add(mul(material.along,dot(p,request.source_x)),
      add(mul(material.radial,dot(p,request.source_normal)),mul(destination_z,dot(p,source_z))));};
  result.frame.origin=add(material.origin,vector(sub(basis.vertices[0],request.source_origin)));
  result.frame.x=vector(sub(basis.vertices[1],basis.vertices[0]));
  result.frame.y=vector(sub(basis.vertices[2],basis.vertices[0]));
  basis.vertices={result.frame.origin,add(result.frame.origin,result.frame.x),add(result.frame.origin,result.frame.y)};
  if(const auto* body=part.body_owner_for_object(feature.id))basis=part.place_body_mesh(std::move(basis),body->scope.id);
  result.frame={basis.vertices[0],sub(basis.vertices[1],basis.vertices[0]),sub(basis.vertices[2],basis.vertices[0])};
  result.unresolved=!feature.placement.reference_valid;result.validate();return result;
}
struct AnnotationTransform {
  assembly::ComponentPlacement placement;
  std::optional<kernel::MirrorPlane> mirror;
  std::optional<std::pair<kernel::PatternRequest, unsigned>> pattern;
};
void transform_annotations(kernel::ViewerMesh &mesh,
                           const AnnotationTransform &transform) {
  const auto point = [&](kernel::Vec3 p) {
    return transform.mirror ? kernel::mirrored_point(p, *transform.mirror)
                            : kernel::pattern_point(p, transform.pattern->first,
                                                    transform.pattern->second);
  };
  const auto vector = [&](kernel::Vec3 p) {
    return transform.mirror
               ? kernel::mirrored_vector(p, *transform.mirror)
               : kernel::pattern_vector(p, transform.pattern->first,
                                        transform.pattern->second);
  };
  for (auto &p : mesh.vertices)
    p = point(p);
  for (auto &edge : mesh.edges) {
    for (auto &p : edge.points)
      p = point(p);
    if(edge.exact_spline)for(auto& p:edge.exact_spline->poles)p=point(p);
  }
  for (auto &axis : mesh.axes) {
    axis.point = point(axis.point);
    axis.direction = vector(axis.direction);
  }
  for (auto &d : mesh.dimensions) {
    d.witness_first = point(d.witness_first);
    d.witness_second = point(d.witness_second);
    d.line_first = point(d.line_first);
    d.line_second = point(d.line_second);
    d.plane_normal = vector(d.plane_normal);
    if(d.measurement_direction)d.measurement_direction=vector(*d.measurement_direction);
    if (transform.mirror)
      d.plane_normal = {-d.plane_normal.x, -d.plane_normal.y,
                        -d.plane_normal.z};
  }
}
} // namespace

std::vector<drawing::ModelAnnotationSource>
drawing_annotation_sources(const Workspace *workspace,
                           const std::string &root,
                           const std::filesystem::path &root_path,
                           const document::NativeReadCapture* captured_sources) {
  return detail::projection_annotations(workspace,root,root_path,captured_sources,nullptr);
}

std::vector<drawing::ModelAnnotationSource>
detail::projection_annotations(const Workspace* workspace,const std::string& root,
                               const std::filesystem::path& root_path,
                               const document::NativeReadCapture* captured_sources,
                               const AssemblyDrawingMetadata* root_metadata) {
  std::vector<drawing::ModelAnnotationSource> result;
  std::set<std::string> stack;
  struct PartSeed {
    kernel::ViewerMesh mesh;
    kernel::ModelEnvelope envelope;
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> frames;
    std::vector<kernel::DimensionLayoutEntry> layouts;
    std::map<std::pair<std::string,std::string>,kernel::ModelEnvelope> axis_frames;
    std::map<std::string,drawing::ThreadDesignation> threads;
    std::vector<symbols::Placement> symbols;
    std::vector<drawing::ModelSymmetryPlane> symmetry_planes;
  };
  // One read transaction has immutable source inputs. Reuse its prepared local
  // annotations across repeated Parts, before applying each exact occurrence's
  // placement/mirror/pattern. No source cache survives this operation.
  std::map<std::tuple<std::string,std::filesystem::path,bool>,PartSeed> part_seeds;
  unsigned reused_parts{};
  unsigned reused_native_parts{},reused_native_assemblies{};
  const bool reusable_sources=workspace&&captured_sources&&captured_sources->unchanged();
  using Clock=std::chrono::steady_clock;
  const bool profile=std::getenv("ZIMA_DRAWING_PROFILE_NATIVE")!=nullptr;
  double source_read_ms{},viewer_ms{},part_prepare_ms{};
  const auto elapsed=[](Clock::time_point started) {return std::chrono::duration<double,std::milli>(Clock::now()-started).count();};
  const auto append = [](kernel::ViewerMesh &target,
                         kernel::ViewerMesh source) {
    target.dimensions.insert(target.dimensions.end(), source.dimensions.begin(),
                             source.dimensions.end());
    target.edges.insert(target.edges.end(), source.edges.begin(),
                        source.edges.end());
    target.axes.insert(target.axes.end(), source.axes.begin(),
                       source.axes.end());
  };
  std::function<void(std::string, std::filesystem::path, assembly::InstancePath,
                     std::vector<AnnotationTransform>)>
      visit;
  visit = [&](std::string id, std::filesystem::path path,
              assembly::InstancePath occurrence,
              std::vector<AnnotationTransform> placements) {
    if (!stack.insert(id).second)
      throw std::runtime_error("Cyclic drawing annotation source");
    kernel::ViewerMesh mesh;
    kernel::ModelEnvelope envelope;
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> frames;
    std::vector<kernel::DimensionLayoutEntry> layouts;
    std::map<std::pair<std::string,std::string>,kernel::ModelEnvelope> axis_frames;
    std::map<std::string,drawing::ThreadDesignation> threads;
    std::vector<symbols::Placement> native_symbols;
    std::vector<drawing::ModelSymmetryPlane> symmetry_planes;
    bool part_source=false;
    const auto part_mesh = [&](const document::PartDocument &part,
                               const kernel::ViewerMesh &calculated,
                               const std::map<std::string,std::string>& calculation_errors) {
      const auto started=Clock::now();
      struct Finish {const decltype(elapsed)& duration;Clock::time_point started;double& total;~Finish(){total+=duration(started);}} finish{elapsed,started,part_prepare_ms};
      part_source=true;
      if (part.document_id != id)
        throw std::runtime_error(
            "Annotation source document identity mismatch");
      envelope=kernel::model_envelope(calculated);frames=document::part_annotation_envelopes(part,calculated);layouts=part.dimension_layouts;
      native_symbols=part.symbol_annotations;
      const auto mirror_plane=[&](const std::string& owner,const document::DerivedCopyParameters& copy,
                                  const std::string& body_id) {
        if(copy.pattern||!copy.reference_valid||calculation_errors.contains(owner))return;
        auto plane=copy.resolved_plane;
        if(!body_id.empty()) {
          kernel::ViewerMesh carrier;
          carrier.vertices={plane.point,kernel::dimension_add(plane.point,plane.normal)};
          carrier=part.place_body_mesh(std::move(carrier),body_id);
          plane={carrier.vertices[0],kernel::dimension_sub(carrier.vertices[1],carrier.vertices[0])};
        }
        symmetry_planes.push_back({{owner,"mirror:symmetry",{}},plane});
      };
      for(const auto& feature:part.history) {
        if(feature.feature_kind!=document::FeatureKind::DerivedCopy||feature.suppressed||
            !feature.placement.reference_valid)continue;
        const auto* body=part.body_owner_for_object(feature.id);
        if(body&&(body->suppressed||!body->visible))continue;
        mirror_plane(feature.id,feature.derived_copy,body?body->scope.id:std::string{});
      }
      // Whole-Body copies resolve their plane in Part coordinates already.
      for(const auto& body:part.body_history.bodies())
        if(body.derived_copy&&!body.suppressed&&body.visible&&body.scope.placement.reference_valid)
          mirror_plane(body.scope.id,*body.derived_copy,{});
      if(std::ranges::any_of(part.history,[](const auto& feature){return !feature.suppressed&&
          (feature.feature_kind==document::FeatureKind::SheetForm||feature.bend.tooling||feature.line_bend.tooling);})) {
        // Reuse native material-state mathematics. This reads authored data;
        // it neither loads source files nor asks OCCT to reconstruct geometry.
        std::map<std::string,std::vector<kernel::HistoryOperation>> bodies;
        for(auto operation:part.kernel_operations())bodies[operation.body.id].push_back(std::move(operation));
        for(const auto& [body_id,operations]:bodies) {
          const auto* body=part.body_history.find(body_id);
          if(body&&(body->suppressed||!body->visible))continue;
          const auto state=kernel::sheet_material::regions_before(operations,operations.size());
          for(const auto& region:state.regions) {
            if(region.kind!=kernel::SheetMaterialDefinition::Kind::Cylinder&&region.kind!=kernel::SheetMaterialDefinition::Kind::Cone)continue;
            const auto* feature=part.find_container(region.feature_owner_id.empty()?region.owner_id:region.feature_owner_id);
            if(!feature||feature->suppressed)continue;
            const auto& tool=feature->feature_kind==document::FeatureKind::Bend?feature->bend.tooling:feature->line_bend.tooling;
            if(!tool)continue;
            auto note=bending_tool_symbol(part,*feature,region,*tool);
            note.unresolved=note.unresolved||calculation_errors.contains(feature->id);
            native_symbols.push_back(std::move(note));
          }
          for(const auto& region:state.regions)if(region.kind==kernel::SheetMaterialDefinition::Kind::Form) {
            const auto* source=kernel::sheet_material::form_source_operation(operations,
                region.feature_owner_id.empty()?region.owner_id:
                    region.feature_owner_id,region.owner_id);
            const auto* feature=source?part.find_container(source->owner_id):nullptr;
            if(feature&&!feature->suppressed) {
              if(!kernel::sheet_material::form_symbol_visible(std::get<kernel::SheetFormRequest>(source->primitive),region))continue;
              auto symbol=form_symbol(part,*feature,region);
              symbol.unresolved=symbol.unresolved||calculation_errors.contains(feature->id)||
                  calculation_errors.contains(region.feature_owner_id);
              native_symbols.push_back(std::move(symbol));
            }
          }
        }
      }
      auto datums=part.construction_viewer_mesh();
      // Feature Axes are ordinary authored datums and are already present in
      // this mesh. Drawing Show/Erase reuses them without manufacturing a
      // second copy from original_references.
      append(mesh,std::move(datums));
      append(mesh, part.origin_viewer_mesh());
      frames[{part.document_id+":origin",{}}]=envelope;
      for(const auto& body:part.body_history.bodies()) {
        document::PartDocument carrier;carrier.document_id=body.scope.id;
        auto origin=carrier.origin_viewer_mesh();
        for(auto& axis:origin.axes)axis.reference.owner_id=body.origin().id;
        append(mesh,part.place_body_mesh(std::move(origin),body.scope.id));
        if(auto found=frames.find({body.scope.id,{}});found!=frames.end())
            frames[{body.origin().id,{}}]=found->second;
      }
      for(const auto& axis:calculated.original_references.axes) {
        // Form centroid axes describe the current formed state. Historical
        // originals remain valid references, but are not Drawing strokes.
        if(kernel::sheet_material::is_form_centroid_axis(axis.reference))continue;
        const auto* owner=part.find_container(axis.reference.owner_id);
        if(axis.reference.semantic_key=="axis:primary"&&owner&&owner->revolution.sheet_metal)continue;
        // A Bend's original rotation axis remains an exact reference in its
        // authored folded frame. It is not a development boundary centerline.
        // The current calculated packet below supplies the folded axis or the
        // single mid-bend development line, including selective sheet states.
        const auto& key=axis.reference.semantic_key;
        // The opposite skin provides a placement reference for the same
        // development line. Only the displayed line belongs in Show/Erase.
        if(key.starts_with("sheet-opposite:sheet-bend-line:from:")||
            key.starts_with("axis:sheet-roll:")||
            (key.starts_with("bend:")&&key.find(":axis:from:")!=std::string::npos)||
            key=="line-bend:axis")continue;
        mesh.axes.push_back(axis);
      }
      mesh.axes.insert(mesh.axes.end(), calculated.axes.begin(),
                       calculated.axes.end());
      // Curved rotation/Sweep centerlines are native edges, rather than axes.
      // Offer the current displayed material state, including restored paths.
      for(const auto& edge:calculated.edges) {
        std::string storage;
        if(kernel::solid_state_source_key(edge.reference.semantic_key,storage).starts_with("centerline:from:"))
          mesh.edges.push_back(edge);
      }
      // Historical flat axes remain valid original references, but only the
      // current material state offers bend lines in this Drawing source.
      std::erase_if(mesh.axes,[&](const auto& axis) {
        return kernel::sheet_material::is_bend_line(axis.reference)&&
            std::ranges::none_of(calculated.axes,[&](const auto& active){return active.reference==axis.reference;});
      });
      for(const auto& axis:calculated.axes)if(kernel::sheet_material::is_bend_line(axis.reference)) {
        using namespace kernel::sheet_material;
        kernel::ModelEnvelope frame;frame.origin=axis.point;
        const auto x=unit(axis.direction),y=unit(cross(x,std::abs(x.z)<.9?kernel::Vec3{0,0,1}:kernel::Vec3{0,1,0}));
        frame.axes={x,y,cross(x,y)};frame.minimum={-axis.display_length/2,0,0};frame.maximum={axis.display_length/2,0,0};frame.valid=true;
        axis_frames[{axis.reference.owner_id,axis.reference.semantic_key}]=frame;
      }
      // An opening axis describes its own surviving cylindrical wall. Its
      // container's accumulated solid bounds include unrelated stock geometry.
      // Use exact analytic data already persisted by explicit calculation.
      for(const auto& axis:mesh.axes) {
        const auto* owner=part.find_container(axis.reference.owner_id);
        if(!owner||owner->combine_mode!=document::CombineMode::Subtract||
            (axis.reference.semantic_key!="axis:primary"&&!axis.reference.semantic_key.starts_with("axis:profile:")))continue;
        const auto direction=kernel::dimension_unit(axis.direction);
        const auto key=std::pair{axis.reference.owner_id,axis.reference.semantic_key};
        for(const auto* faces:{&calculated.triangle_references,&calculated.original_references.triangle_references})
        for(const auto& face:*faces) {
          if(face.owner_id!=axis.reference.owner_id||!face.surface||
             face.surface->kind!=kernel::SurfaceGeometry::Kind::Cylinder)continue;
          const auto& surface=*face.surface;
          if(!std::isfinite(surface.radius)||surface.radius<=0||!std::isfinite(surface.axial_min)||
             !std::isfinite(surface.axial_max)||std::abs(kernel::dimension_dot(surface.axis,direction))<1-1e-7)continue;
          const auto delta=kernel::dimension_sub(surface.origin,axis.point);
          const auto off=kernel::dimension_sub(delta,kernel::dimension_scale(direction,kernel::dimension_dot(delta,direction)));
          if(kernel::dimension_dot(off,off)>1e-12)continue;
          const double first=kernel::dimension_dot(kernel::dimension_sub(kernel::dimension_add(surface.origin,
              kernel::dimension_scale(surface.axis,surface.axial_min)),axis.point),direction);
          const double last=kernel::dimension_dot(kernel::dimension_sub(kernel::dimension_add(surface.origin,
              kernel::dimension_scale(surface.axis,surface.axial_max)),axis.point),direction);
          kernel::ModelEnvelope frame;frame.valid=true;frame.origin=axis.point;
          frame.axes={kernel::dimension_unit(surface.radial),kernel::dimension_unit(kernel::dimension_cross(direction,surface.radial)),direction};
          frame.minimum={-surface.radius,-surface.radius,std::min(first,last)};
          frame.maximum={surface.radius,surface.radius,std::max(first,last)};
          if(auto found=axis_frames.find(key);found!=axis_frames.end()) {
            const auto r=std::max(surface.radius,found->second.maximum.x);
            frame.minimum={-r,-r,std::min(frame.minimum.z,found->second.minimum.z)};
            frame.maximum={r,r,std::max(frame.maximum.z,found->second.maximum.z)};
          }
          axis_frames[key]=frame;
        }
      }
      mesh.dimensions.insert(mesh.dimensions.end(),
                             calculated.dimensions.begin(),
                             calculated.dimensions.end());
      for (const auto &sketch : part.sketches) {
        if (sketch.suppressed)
          continue;
        if (const auto *owner = part.find_container(sketch.owner_container_id);
            owner && owner->suppressed)
          continue;
        layouts.insert(layouts.begin(),sketch.dimension_layouts.begin(),sketch.dimension_layouts.end());
        auto packet = sketch.viewer_mesh();
        if (const auto *body = part.body_owner_for_object(sketch.id))
          packet = part.place_body_mesh(std::move(packet), body->scope.id);
        frames=kernel::object_envelopes(packet,std::move(frames));
        // Circular profile axes use the bounds of that cylinder, not the box
        // spanning every hole of the owning extrusion. Consume persisted Sketch
        // geometry and calculated owner bounds; no body calculation is needed.
        for(const auto& circle:sketch.circles) {
          if(circle.construction || circle.radius<=0)continue;
          const auto* center=sketch.find_point(circle.center_point_id);
          if(!center)continue;
          const auto c=sketch.world_point(center->x,center->y);
          kernel::ViewerMesh basis;
          basis.vertices={c,kernel::dimension_add(c,sketch.x_axis()),
              kernel::dimension_add(c,sketch.y_axis()),kernel::dimension_add(c,sketch.normal())};
          if(const auto* body=part.body_owner_for_object(sketch.id))
            basis=part.place_body_mesh(std::move(basis),body->scope.id);
          const auto point=basis.vertices[0];
          const auto normal=kernel::dimension_unit(kernel::dimension_sub(basis.vertices[3],point));
          const auto* owner=part.find_container(sketch.owner_container_id);
          for(const auto& axis:mesh.axes) {
            if(axis.reference.owner_id!=sketch.owner_container_id &&
               (!owner || axis.reference.owner_id!=owner->feature_id))continue;
            const auto direction=kernel::dimension_unit(axis.direction);
            if(std::abs(kernel::dimension_dot(direction,normal))<1-1e-7)continue;
            const auto delta=kernel::dimension_sub(point,axis.point);
            const auto radial=kernel::dimension_sub(delta,kernel::dimension_scale(direction,kernel::dimension_dot(delta,direction)));
            if(kernel::dimension_dot(radial,radial)>1e-12)continue;
            const auto geometry=frames.find({axis.reference.owner_id,{}});
            if(geometry==frames.end() || !geometry->second.valid)continue;
            if(axis_frames.contains({axis.reference.owner_id,axis.reference.semantic_key}))continue;
            kernel::ModelEnvelope frame;frame.origin=axis.point;
            frame.axes={kernel::dimension_unit(kernel::dimension_sub(basis.vertices[1],point)),
                kernel::dimension_unit(kernel::dimension_sub(basis.vertices[2],point)),normal};
            double low=std::numeric_limits<double>::infinity(),high=-low;
            for(auto corner:geometry->second.corners()) {
              const double t=kernel::dimension_dot(kernel::dimension_sub(corner,frame.origin),normal);
              low=std::min(low,t);high=std::max(high,t);
            }
            frame.minimum={-circle.radius,-circle.radius,low};
            frame.maximum={circle.radius,circle.radius,high};frame.valid=true;
            const auto key=std::pair{axis.reference.owner_id,axis.reference.semantic_key};
            auto found=axis_frames.find(key);
            if(found==axis_frames.end() || circle.radius<found->second.maximum.x)axis_frames[key]=frame;
          }
        }
        append(mesh, std::move(packet));
      }
      for(const auto& feature:part.history) if(!feature.suppressed) {
        // Generated members share the gear's authoritative dimensions. Exposing
        // their duplicate extrusion lengths would allow an inconsistent edit.
        if(!feature.mech_gear_binding.parent_id.empty())continue;
        if(feature.feature_kind==document::FeatureKind::Thread&&feature.thread.enabled)
          threads[feature.id]={feature.thread.designation,feature.thread.nominal_diameter};
        if(feature.feature_kind==document::FeatureKind::ShaftThread)
          threads[feature.id]={feature.shaft_thread.designation,feature.shaft_thread.nominal_diameter};
        auto packet=document::primitive_parameter_dimensions(feature);
        if(feature.feature_kind==document::FeatureKind::MechGear) {
          const auto pitch=std::ranges::find_if(packet.dimensions,[](const auto& d){return d.reference.semantic_key=="parameter:gear_reference_diameter";});
          if(pitch!=packet.dimensions.end()) {
            // The analytic pitch-cylinder descriptor uses the diameter's center,
            // plane and radius. Its line endpoints are the two axial cap centers,
            // not a dimension layout. Body/occurrence transforms apply to both.
            auto circle=*pitch;circle.reference.semantic_key="gear:pitch-circle";
            const auto width=[&](unsigned side){return feature.feature.sides[side].operation==document::FeatureSideOperation::None?0.:feature.feature.sides[side].length;};
            const auto axis=kernel::dimension_unit(circle.plane_normal);
            circle.line_first=kernel::dimension_sub(circle.witness_first,kernel::dimension_scale(axis,width(1)));
            circle.line_second=kernel::dimension_add(circle.witness_first,kernel::dimension_scale(axis,width(0)));
            // A bevel gear has a reference-section circle, not a pitch cylinder.
            // Do not publish parallel cylinder generators for its conical pitch surface.
            if(feature.mech_gear.kind==document::gear_geometry::Kind::Bevel)
                circle.line_first=circle.line_second=circle.witness_first;
            packet.dimensions.push_back(std::move(circle));
          }
        }
        if(feature.feature_kind==document::FeatureKind::MechKeyway&&
            !part.reference_errors.contains(feature.id)&&!calculation_errors.contains(feature.id)) {
          auto references=calculated.original_references;
          document::history_reference_detail::append(references,part.origin_viewer_mesh().original_references);
          document::history_reference_detail::append(references,part.construction_viewer_mesh().original_references);
          if(const auto* body=part.body_owner_for_object(feature.id))
            references=part.construction_reference_geometry_for(body->scope.id,std::move(references));
          try {
            packet.dimensions=mech_keyway_dimensions(resolve_mech_keyway_draft(feature,feature.id+":preview",references));
            // The persistent annotation Sketch already supplies the manufacturing
            // depth and its actual face dependencies, also after decomposition.
            std::erase_if(packet.dimensions,[](const auto& dimension){return dimension.reference.semantic_key=="parameter:mech_measurement";});
          }catch(const std::exception&){ /* Unresolved supports do not produce guessed dimensions. */ }
        }
        if(feature.feature_kind==document::FeatureKind::Feature||feature.feature_kind==document::FeatureKind::Extrusion) {
          const auto sketch=std::ranges::find(part.sketches,
              feature.feature_kind==document::FeatureKind::Feature?feature.feature.sketch_id:feature.extrusion.sketch_id,&sketcher::Sketch::id);
          if(sketch!=part.sketches.end()&&!sketch->suppressed)
            packet=document::feature_length_dimensions(feature,*sketch);
        }
        if(feature.feature_kind==document::FeatureKind::Holes) {
          const auto sketch=std::ranges::find(part.sketches,feature.holes.sketch_id,&sketcher::Sketch::id);
          if(sketch!=part.sketches.end())packet=document::holes_preview(feature,*sketch);
        }
        if(const auto* body=part.body_owner_for_object(feature.id))
          packet=part.place_body_mesh(std::move(packet),body->scope.id);
        append(mesh,std::move(packet));
      }
      for(const auto& feature:part.history)if(!feature.suppressed) {
        document::visit_feature_sketches(feature,[&](const auto& data,std::size_t stage) {
          // The circular path dimension remains an authored radius reference
          // even when the two physical side edges are width-transition curves.
          if(feature.feature_kind==document::FeatureKind::Bend&&stage==0&&feature.bend.angle_degrees==0)return;
          const auto sketch=sketcher::Sketch::from_serialized(data);
          auto packet=sketch.viewer_mesh();
          if(const auto* body=part.body_owner_for_object(feature.id))packet=part.place_body_mesh(std::move(packet),body->scope.id);
          layouts.insert(layouts.begin(),sketch.dimension_layouts.begin(),sketch.dimension_layouts.end());
          frames=kernel::object_envelopes(packet,std::move(frames));
          append(mesh,std::move(packet));
        });
      }
      if (!occurrence.occurrence_ids.empty())
        std::erase_if(mesh.dimensions,[](const auto& d){return d.reference.semantic_key!="gear:pitch-circle";});
    };
    const auto assembly_mesh = [&](const assembly::AssemblyDocument &assembly) {
      if (assembly.document_id != id)
        throw std::runtime_error(
            "Annotation source document identity mismatch");
      AssemblyDrawingMetadata local;
      const auto* metadata=root_metadata;
      if(!metadata||metadata->id!=id||!occurrence.occurrence_ids.empty()) {
        local.capture(id,assembly.build_scene());
        metadata=&local;
      }
      envelope=metadata->envelope;
      frames=metadata->frames;
      layouts=assembly.dimension_layouts;
      native_symbols=assembly.symbol_annotations;
      append(mesh, assembly.construction_viewer_mesh());
      append(mesh, assembly.origin_viewer_mesh());
      frames[{assembly.document_id+":origin",{}}]=envelope;
      // Only dimensions owned by this Assembly; child Parts contribute axes
      // and construction references, never their modeling dimensions.
      mesh.dimensions.insert(mesh.dimensions.end(),metadata->dimensions.begin(),metadata->dimensions.end());
      const auto suppressed = assembly.effectively_suppressed_occurrences();
      for(const auto& component:assembly.components)
        if(component.derived_copy&&!component.derived_copy->pattern&&
            component.derived_copy->reference_valid&&component.copy_placement.reference_valid&&
            component.visible&&!suppressed.contains(component.occurrence_id))
          symmetry_planes.push_back({{component.occurrence_id,"mirror:symmetry",{}},
              component.derived_copy->resolved_plane});
      std::function<void(
          const assembly::PartOccurrence &, assembly::InstancePath,
          std::vector<AnnotationTransform>, std::set<std::string>)>
          expand;
      expand = [&](const auto &component, auto target_path, auto chain,
                   auto copied) {
        if (!copied.insert(component.occurrence_id).second)
          throw std::runtime_error("Cyclic derived annotation source");
        chain.push_back({component.placement, {}, {}});
        if (component.derived_copy) {
          const bool multiple=component.derived_copy->source_ids.size()>1;
          const auto source_path=[&](assembly::InstancePath parent,
                  const assembly::PartOccurrence& source) {
            return multiple?parent.child(source.occurrence_id):parent;
          };
          if (component.derived_copy->pattern) {
            const auto pattern =
                kernel::validated_pattern(*component.derived_copy->pattern);
            for (unsigned index = 1;
                 index < kernel::pattern_instance_count(pattern); ++index) {
              if(!kernel::pattern_copy_enabled(pattern,index))continue;
              for(const auto& source_id:component.derived_copy->source_ids) {
                const auto* source=assembly.find_occurrence(source_id);
                if(!source)throw std::runtime_error(
                    "Missing derived annotation source");
                auto next = chain;
                next.push_back({{}, {}, std::pair{pattern, index}});
                expand(*source,source_path(target_path.child(
                    kernel::pattern_copy_id(pattern,index)),*source),
                    std::move(next),copied);
              }
            }
          } else {
            chain.push_back({{},
                             kernel::normalized_mirror_plane(
                                 component.derived_copy->resolved_plane),
                             {}});
            for(const auto& source_id:component.derived_copy->source_ids) {
              const auto* source=assembly.find_occurrence(source_id);
              if(!source)throw std::runtime_error(
                  "Missing derived annotation source");
              expand(*source,source_path(target_path,*source),chain,copied);
            }
          }
          return;
        }
        auto child_path = component.source_path;
        if (child_path.is_relative())
          child_path = path.parent_path() / child_path;
        visit(component.source_document_id, child_path, target_path,
              std::move(chain));
      };
      for (const auto &component : assembly.components) {
        if (assembly::is_skeleton(component) || suppressed.contains(component.occurrence_id) || !component.visible)
          continue;
        expand(component, occurrence.child(component.occurrence_id), placements,
               {});
      }
    };
    auto extension=path.extension().string();
    std::ranges::transform(extension,extension.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
    const auto seed_key=std::tuple{id,path.empty()?path:std::filesystem::absolute(path).lexically_normal(),occurrence.occurrence_ids.empty()};
    const auto* cached_part=reusable_sources&&captured_sources->contains(path)?workspace->cached_part_source_session(path,id):nullptr;
    const auto* cached_assembly=reusable_sources&&captured_sources->contains(path)?workspace->cached_assembly_source_document(path,id):nullptr;
    if(const auto cached=part_seeds.find(seed_key);cached!=part_seeds.end()) {
      mesh=cached->second.mesh;envelope=cached->second.envelope;
      frames=cached->second.frames;layouts=cached->second.layouts;
      axis_frames=cached->second.axis_frames;threads=cached->second.threads;
      native_symbols=cached->second.symbols;++reused_parts;
      symmetry_planes=cached->second.symmetry_planes;
    } else if (workspace && workspace->open_part(id)) {
      const auto started=Clock::now();
      auto calculated=workspace->authoritative_viewer_mesh(id);
      viewer_ms+=elapsed(started);
      part_mesh(workspace->open_part(id)->session.document(),
                calculated,
                workspace->open_part(id)->session.calculated_boundaries().empty()?std::map<std::string,std::string>{}:
                    workspace->open_part(id)->session.calculated_boundaries().back().calculation_errors);
    } else if (workspace && workspace->open_assembly(id))
      assembly_mesh(workspace->open_assembly(id)->session.document());
    else if(cached_part) {
      ++reused_native_parts;
      const auto started=Clock::now();
      const auto calculated=document::component_source(cached_part->document(),cached_part->calculated_boundaries());
      viewer_ms+=elapsed(started);
      part_mesh(cached_part->document(),calculated.mesh,
          cached_part->calculated_boundaries().empty()?std::map<std::string,std::string>{}:
              cached_part->calculated_boundaries().back().calculation_errors);
    } else if(cached_assembly) {
      ++reused_native_assemblies;
      assembly_mesh(*cached_assembly);
    }
    else if ((extension == ".prtz" || extension == ".toolz")) {
      std::vector<kernel::BodyResult> boundaries;
      const auto started=Clock::now();
      auto part = read_family_part(workspace,path,id,boundaries);
      Workspace source;
      source.add_part(std::move(part),std::move(boundaries),path);
      source_read_ms+=elapsed(started);
      if(!source.open_part(id))throw std::runtime_error("Annotation source document identity mismatch");
      const auto viewer_started=Clock::now();
      auto calculated=source.authoritative_viewer_mesh(id);
      viewer_ms+=elapsed(viewer_started);
      part_mesh(source.open_part(id)->session.document(),calculated,
                source.open_part(id)->session.calculated_boundaries().empty()?std::map<std::string,std::string>{}:
                    source.open_part(id)->session.calculated_boundaries().back().calculation_errors);
    } else if (extension == ".asmz")
      assembly_mesh(read_family_assembly(workspace,path,id));
    else
      throw std::runtime_error("Zdroj anotací není dostupný: " + document::path_to_utf8(path));
    if(part_source)part_seeds.emplace(seed_key,PartSeed{mesh,envelope,frames,layouts,axis_frames,threads,native_symbols,symmetry_planes});
    std::erase_if(mesh.dimensions,
                  [](const auto &d) { return !d.reference.valid(); });
    std::erase_if(mesh.edges, [](const auto &e) {
      // The Drawing already owns the analytic gear:pitch-circle descriptor.
      // This also filters the 3D presentation carried by component snapshots.
      return !e.reference.valid() || !e.construction ||
          e.reference.semantic_key==document::gear_pitch_centerline_key;
    });
    std::erase_if(mesh.axes,
                  [](const auto &a) { return !a.reference.valid() || drawing::non_drawing_axis(a.reference.semantic_key); });
    const auto unique = [](auto &values) {
      std::set<std::pair<std::string, std::string>> seen;
      std::erase_if(values, [&](const auto &value) {
        return !seen.emplace(value.reference.owner_id,
                             value.reference.semantic_key)
                    .second;
      });
    };
    unique(mesh.axes);
    unique(mesh.dimensions);
    unique(mesh.edges);
    // A Sketch centerline used as a Revolution axis is present twice in the
    // persisted source packet: once as its authored construction segment and
    // once as the calculated axis.  Both deliberately keep the same ZIMA
    // reference because they are the same object.  Drawing annotations must
    // expose that object once; the axis carries the useful finite extent and
    // is therefore the canonical presentation.
    const auto axis_references = [&] {
      std::set<std::pair<std::string, std::string>> result;
      for (const auto &axis : mesh.axes)
        result.emplace(axis.reference.owner_id,
                       axis.reference.semantic_key);
      return result;
    }();
    std::erase_if(mesh.edges, [&](const auto &edge) {
      return axis_references.contains(
          {edge.reference.owner_id, edge.reference.semantic_key});
    });
    // Consume the existing Assembly display transformation. Extra vertices
    // carry optional text anchors through exactly the same placement, without
    // solving.
    std::erase_if(mesh.edges,[](const auto& edge){return edge.reference.semantic_key.starts_with("symbol:");});
    for (const auto &d : mesh.dimensions)
      mesh.vertices.push_back(d.label_position.value_or(d.line_second));
    frames[{}]=envelope;
    const auto geometry_frames=frames;
    frames=kernel::object_envelopes(mesh,std::move(frames));
    for(const auto& [key,frame]:geometry_frames)if(frame.valid)frames[key]=frame;
    for(const auto& [key,frame]:frames) {
      mesh.vertices.push_back(frame.origin);
      for(auto axis:frame.axes)mesh.vertices.push_back(kernel::dimension_add(frame.origin,axis));
    }
    for(const auto& [key,frame]:axis_frames) {
      mesh.vertices.push_back(frame.origin);
      for(auto axis:frame.axes)mesh.vertices.push_back(kernel::dimension_add(frame.origin,axis));
    }
    for(const auto& symbol:native_symbols) {
      mesh.vertices.push_back(symbol.frame.origin);
      mesh.vertices.push_back(kernel::dimension_add(symbol.frame.origin,symbol.frame.x));
      mesh.vertices.push_back(kernel::dimension_add(symbol.frame.origin,symbol.frame.y));
    }
    for(const auto& symmetry:symmetry_planes) {
      mesh.vertices.push_back(symmetry.plane.point);
      mesh.vertices.push_back(kernel::dimension_add(symmetry.plane.point,symmetry.plane.normal));
    }
    for (auto i = placements.rbegin(); i != placements.rend(); ++i) {
      if (i->mirror || i->pattern) {
        transform_annotations(mesh, *i);
        continue;
      }
      assembly::AssemblyDocument carrier;
      assembly::PartOccurrence c;
      c.occurrence_id = "annotation-transform";
      c.source_document_id = id;
      c.source_kind = assembly::ComponentSourceKind::Assembly;
      c.placement = i->placement;
      // build_scene also adds the carrier's own datums. Keep only the
      // source occurrence, including its anchor vertices, after transformation.
      for (auto &d : mesh.dimensions)
        d.reference.instance_path.clear();
      for (auto &e : mesh.edges)
        e.reference.instance_path.clear();
      for (auto &a : mesh.axes)
        a.reference.instance_path.clear();
      const auto anchors = mesh.vertices.size();
      const auto source_path =
          assembly::InstancePath{}.child(c.occurrence_id).encoded();
      kernel::BodyResult snapshot;
      snapshot.mesh = std::move(mesh);
      c.calculated_source = std::move(snapshot);
      carrier.components.push_back(std::move(c));
      auto transformed = carrier.build_scene();
      const auto foreign = [&](const auto &value) {
        return value.reference.instance_path != source_path;
      };
      std::erase_if(transformed.dimensions, foreign);
      std::erase_if(transformed.edges, foreign);
      std::erase_if(transformed.axes, foreign);
      mesh = {};
      mesh.vertices.assign(transformed.vertices.end() - anchors,
                           transformed.vertices.end());
      mesh.dimensions = std::move(transformed.dimensions);
      mesh.edges = std::move(transformed.edges);
      mesh.axes = std::move(transformed.axes);
    }
    std::size_t frame_index=mesh.dimensions.size();
    std::map<kernel::ObjectEnvelopeKey,kernel::ModelEnvelope> placed_frames;
    for(auto [key,frame]:frames) {
      frame.origin=mesh.vertices.at(frame_index++);
      for(auto& axis:frame.axes)axis=kernel::dimension_sub(mesh.vertices.at(frame_index++),frame.origin);
      placed_frames[{key.first,occurrence.encoded()}]=frame;
    }
    for(auto& [key,frame]:axis_frames) {
      frame.origin=mesh.vertices.at(frame_index++);
      for(auto& axis:frame.axes)axis=kernel::dimension_sub(mesh.vertices.at(frame_index++),frame.origin);
    }
    frames=std::move(placed_frames);
    for(auto& symbol:native_symbols) {
      symbol.frame.origin=mesh.vertices.at(frame_index++);
      symbol.frame.x=kernel::dimension_sub(mesh.vertices.at(frame_index++),symbol.frame.origin);
      symbol.frame.y=kernel::dimension_sub(mesh.vertices.at(frame_index++),symbol.frame.origin);
      symbol.frame.validate();
    }
    for(auto& symmetry:symmetry_planes) {
      symmetry.plane.point=mesh.vertices.at(frame_index++);
      symmetry.plane.normal=kernel::dimension_sub(mesh.vertices.at(frame_index++),symmetry.plane.point);
      symmetry.reference.instance_path=occurrence.encoded();
    }
    envelope=frames.at({{},occurrence.encoded()});
    for (std::size_t i = 0; i < mesh.dimensions.size(); ++i) {
      mesh.dimensions[i].label_position = mesh.vertices.at(i);
      mesh.dimensions[i].reference.instance_path = occurrence.encoded();
    }
    for (auto &e : mesh.edges)
      e.reference.instance_path = occurrence.encoded();
    for (auto &a : mesh.axes)
      a.reference.instance_path = occurrence.encoded();
    result.push_back({id, occurrence.encoded(), std::move(mesh.dimensions),
                      std::move(mesh.edges), std::move(mesh.axes),envelope,std::move(layouts),std::move(frames),std::move(axis_frames),std::move(threads),std::move(native_symbols),std::move(symmetry_planes)});
    stack.erase(id);
  };
  visit(root, root_path, {}, {});
  if(profile)
    std::fprintf(stderr,"drawing annotations Part preparations=%zu reused=%u native_parts=%u native_assemblies=%u read=%.3f ms viewer=%.3f ms prepare=%.3f ms\n",part_seeds.size(),reused_parts,reused_native_parts,reused_native_assemblies,source_read_ms,viewer_ms,part_prepare_ms);
  return result;
}
} // namespace zima::workspace
