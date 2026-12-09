#include <zima/sketcher/face_curve_reference.hpp>
#include "profile_command_fixture.hpp"
#include "broken_reference_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include "sweep_test_support.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/sketch_reference_operations.hpp>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/sketcher/curve_geometry.hpp>
#include <cmath>
#include <limits>
#include <numbers>
#include <iostream>
#include <stdexcept>
using namespace zima;
using commands::Json;
namespace fs=std::filesystem;
namespace {
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
commands::Result run(command_host::Host& host,const std::string& name,Json args=Json::object()) {
    auto result=host.execute({{"command",name},{"arguments",args}});
    if(!result.ok)throw std::runtime_error(name+": "+result.code+": "+result.message+" "+args.dump());return result;
}
void verify_exact_descendant_reprojection() {
    using namespace sketcher;
    const auto encode=[](const std::string& owner,const std::string& key) {
        return std::to_string(owner.size())+":"+owner+
            std::to_string(key.size())+":"+key+"0:";
    };
    const auto child_key=[&](unsigned index,const std::string& boundary) {
        const auto owner="pattern-parent-"+std::to_string(index);
        const auto key="pattern:copy-"+std::to_string(index+1)+":mirror:from:6:sourceend";
        const auto parent=encode(owner,key);
        return "boolean:add:split-face:from:"+std::to_string(parent.size())+
            ":"+parent+":boundary:"+boundary;
    };
    const std::array face_keys{child_key(0,"first"),child_key(1,"second")};
    const std::array axis_keys{
        std::string("pattern:copy-1:mirror:from:6:sourceaxis:first"),
        std::string("pattern:copy-2:mirror:from:6:sourceaxis:second")};
    const auto geometry=[&](std::array<double,2> ys,std::array<double,2> xs,
            bool reverse,bool nested=false) {
        kernel::ViewerMesh mesh;
        const auto quad=[](auto& target,const kernel::FaceReference& reference,double y) {
            const auto offset=static_cast<std::uint32_t>(target.vertices.size());
            target.vertices.insert(target.vertices.end(),{{0,y,-5},{12,y,-5},{12,y,5},{0,y,5}});
            target.triangles.insert(target.triangles.end(),{offset,offset+1,offset+2,offset,offset+2,offset+3});
            target.triangle_references.insert(target.triangle_references.end(),{reference,reference});
        };
        const std::array order=reverse?std::array{1u,0u}:std::array{0u,1u};
        for(const auto i:order) {
            auto owner="descendant-"+std::to_string(i),key=face_keys[i];
            if(nested) {
                const auto parent=encode(owner,key);
                owner="later-"+std::to_string(i);
                key="boolean:subtract:split-face:from:"+std::to_string(parent.size())+
                    ":"+parent+":boundary:later";
            }
            quad(mesh,{owner,key,{}},ys[i]);
            auto surface=std::make_shared<kernel::SurfaceGeometry>();
            surface->kind=kernel::SurfaceGeometry::Kind::Plane;
            surface->origin={0,ys[i],0};surface->axis={0,1,0};surface->radial={1,0,0};
            kernel::FaceReference parent{"pattern-parent-"+std::to_string(i),
                "pattern:copy-"+std::to_string(i+1)+":mirror:from:6:sourceend",{}};
            parent.surface=surface;quad(mesh.original_references,parent,ys[i]);
        }
        kernel::ViewerReferenceGeometry selected;
        const workspace::ReferenceFrame frame;
        workspace::append_display_face_reference_geometry(selected,mesh,frame,
            [&](workspace::OriginalReferenceKind kind,const std::string& owner,
                const std::string& key,const std::string&) {
                return kind==workspace::OriginalReferenceKind::Face&&
                    ((owner=="descendant-0"&&key==face_keys[0])||
                     (owner=="descendant-1"&&key==face_keys[1]));
            });
        for(unsigned i=0;i<2;++i)selected.axes.push_back({{xs[i],0,0},{0,1,0},20,
            {"axis-descendant-"+std::to_string(i),axis_keys[i],{}}});
        return selected;
    };
    for(bool reverse:{false,true}) {
        auto source=geometry({3,8},{4,9},reverse);
        require(source.triangle_references.size()==4&&
            std::ranges::all_of(source.triangle_references,[](const auto& face) {
                return face.owner_id.starts_with("descendant-")&&face.surface&&
                    face.surface->kind==kernel::SurfaceGeometry::Kind::Plane;
            }),"Exact display descendants did not inherit analytic support without changing identity");
        auto sketch=Sketch::create_default();sketch.plane_auto=false;
        std::array<std::string,2> faces,axes,endpoints,segments;
        for(unsigned i=0;i<2;++i) {
            auto face=Sketch::create_external_reference(ExternalReferenceKind::Face);
            face.source_document_id="source-document";face.source_owner_id="descendant-"+std::to_string(i);
            face.source_semantic_key=face_keys[i];workspace::populate_external_reference_cache(sketch,face,source);
            faces[i]=face.id;sketch.add_external_reference(face);
            auto axis=Sketch::create_external_reference(ExternalReferenceKind::Axis);
            axis.source_document_id="source-document";axis.source_owner_id="axis-descendant-"+std::to_string(i);
            axis.source_semantic_key=axis_keys[i];workspace::populate_external_reference_cache(sketch,axis,source);
            axes[i]=axis.id;sketch.add_external_reference(axis);
            segments[i]=sketch.add_segment(0,0,1+i,1+i);
            const auto& segment=*std::ranges::find(sketch.segments,segments[i],&SketchSegment::id);
            endpoints[i]=segment.second_point_id;
            if(i==0)static_cast<void>(sketch.add_point_reference_constraint(segment.first_point_id,"sketch_origin"));
            const auto first=reverse?axes[i]:faces[i],second=reverse?faces[i]:axes[i];
            static_cast<void>(sketch.add_point_on_line_constraint(endpoints[i],first));
            const auto before=*sketch.find_point(endpoints[i]);
            const auto moved=reverse?sketch.move_point(endpoints[i],before.x,before.y+2):
                sketch.move_point(endpoints[i],before.x+2,before.y);
            require(moved&&std::hypot(sketch.find_point(endpoints[i])->x-before.x,
                sketch.find_point(endpoints[i])->y-before.y)>1e-6,
                "A singly constrained external-reference endpoint did not drag along its remaining degree of freedom");
            static_cast<void>(sketch.add_point_on_line_constraint(endpoints[i],second));
        }
        const auto equations=[&](const Sketch& value,std::array<double,2> expected_x,
                std::array<double,2> expected_y) {
            auto solved=value;const auto result=solved.solve();
            require(result.status!=SolveStatus::Invalid&&result.status!=SolveStatus::Conflicting&&
                result.maximum_residual<1e-7,"Two exact descendant C constraints do not solve");
            for(unsigned i=0;i<2;++i) {
                const auto* point=solved.find_point(endpoints[i]);
                require(point&&std::hypot(point->x-expected_x[i],point->y-expected_y[i])<1e-6,
                    "A descendant reference switched to another Pattern/Mirror child");
                const auto before=*point;
                static_cast<void>(solved.move_point(endpoints[i],before.x+3,before.y+2));
                const auto* retained=solved.find_point(endpoints[i]);
                require(std::hypot(retained->x-before.x,retained->y-before.y)<1e-6,
                    "A fully constrained CC endpoint escaped during dragging");
            }
        };
        equations(sketch,{4,9},{3,8});
        for(const auto update:std::array{
                std::pair{std::array{5.,11.},std::array{4.,10.}},
                std::pair{std::array{7.,13.},std::array{6.,12.}}}) {
            source=geometry(update.second,update.first,!reverse,true);
            require(sketch.refresh_external_references("source-document",source),
                "Changing multiple parents did not refresh their exact descendants");
            equations(sketch,update.first,update.second);
        }
        sketch.plane_reference_owner_id="moved-feature-frame";
        sketch.resolved_origin={1,2,0};sketch.resolved_x_axis={0,1,0};
        sketch.resolved_y_axis={-1,0,0};sketch.resolved_normal={0,0,1};
        require(sketch.refresh_external_references("source-document",source),
            "Changing the owning feature frame left descendant references static");
        equations(sketch,{4,10},{-6,-12});
        const auto saved=sketch.serialized();const auto reopened=Sketch::from_serialized(saved);
        require(reopened.serialized()==saved,"Exact descendant references changed on save/reopen");
        equations(reopened,{4,10},{-6,-12});
        require(std::ranges::count_if(reopened.viewer_mesh().constraint_markers,[](const auto& marker) {
            return marker.label=="CC";
        })==2,"The two-reference intersections do not retain their combined CC markers");
    }
    std::cout<<"Exact Boolean/Pattern/Mirror descendants, sibling identity, CC intersections, repeated parent/frame changes, dragging and reopen passed\n";
}
void verify_frame_reference_retirement() {
    using namespace sketcher;
    std::size_t cases=0;
    for(const auto kind:{DimensionKind::Distance,DimensionKind::DistanceX,DimensionKind::DistanceY,DimensionKind::Angle})
    for(bool driving:{false,true})for(bool locked:{false,true})for(bool full:{false,true})
    for(double tilt:{-30.,30.})for(double turn:{-30.,30.})for(double side:{-1.,1.})for(bool reverse:{false,true}) {
        auto part=document::PartDocument::create_default();
        auto source=document::PartDocument::create_construction(document::ConstructionKind::Point);source.origin={side*12,4,0};
        auto axis=document::PartDocument::create_construction(document::ConstructionKind::Axis);axis.origin=source.origin;axis.direction={0,0,1};
        auto sketch=Sketch::create_default();sketch.plane_auto=false;static_cast<void>(sketch.add_circle(0,0,10));
        const auto line=sketch.add_segment(side*12,4,side*12+14,12,1e-6,true,false,false);
        const auto first=sketch.segments.front().first_point_id,last=sketch.segments.front().second_point_id;
        auto feature=document::PartDocument::create_extrusion_container(sketch.id);sketch.owner_container_id=feature.id;
        part.history={feature};part.sketches={sketch};part.constructions={source,axis};
        document::BodyHistoryGraph graph;const auto body=graph.create_body("Frame references");
        graph.insert({document::PartHistoryKind::Construction,source.id});graph.insert({document::PartHistoryKind::Construction,axis.id});
        graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);part.resolve_constructions();
        const auto geometry=part.construction_viewer_mesh().original_references;
        auto& owned=part.sketches.front();
        auto point=Sketch::create_external_reference(ExternalReferenceKind::Point);
        point.source_document_id=part.document_id;point.source_owner_id=source.container_origin.id;point.source_semantic_key="point";
        workspace::populate_external_reference_cache(owned,point,geometry);const auto point_id=point.id;owned.add_external_reference(point);
        auto support=Sketch::create_external_reference(ExternalReferenceKind::AxisPoint);
        support.source_document_id=part.document_id;support.source_owner_id=axis.entity_id;support.source_semantic_key="axis";
        workspace::populate_external_reference_cache(owned,support,geometry);const auto axis_id=support.id;owned.add_external_reference(support);
        static_cast<void>(owned.add_point_reference_constraint(first,point_id));
        const auto make_dimension=[&](DimensionKind k){return k==DimensionKind::Angle?
            owned.create_segment_dimension(line,k):owned.create_point_dimension(reverse?last:first,reverse?first:last,k);};
        auto dimension=make_dimension(kind);dimension.driving=driving;dimension.locked=locked;
        const auto dimension_id=dimension.id;
        if(!driving&&locked) {
            const auto before=owned.serialized();bool rejected=false;
            try{owned.apply_dimension(dimension);}catch(const std::exception&){rejected=true;}
            require(rejected&&owned.serialized()==before,"Invalid locked reference dimension changed the Sketch");
            continue;
        }
        owned.apply_dimension(dimension);
        if(full) {
            const auto add=[&](DimensionKind k){auto d=make_dimension(k);d.locked=true;owned.apply_dimension(d);};
            if(!driving){add(DimensionKind::DistanceX);add(DimensionKind::DistanceY);}
            else add(kind==DimensionKind::DistanceX?DimensionKind::DistanceY:kind==DimensionKind::DistanceY?
                DimensionKind::DistanceX:kind==DimensionKind::Distance?DimensionKind::Angle:DimensionKind::Distance);
        }
        const auto original=owned.serialized();const auto immutable=part.constructions;
        workspace::Workspace live;live.add_part(part,{});const auto source_before=live.open_part(part.document_id)->session.document().serialized();
        auto edited=part;
        edited.history.front().placement.rotation_x=edited.history.front().placement.absolute_rotation_x=tilt;
        edited.history.front().placement.rotation_z=edited.history.front().placement.absolute_rotation_z=turn;
        edited.resolve_constructions(geometry);auto candidate=edited.sketches.front();
        if(cases==0) {
            auto retained=candidate;
            static_cast<void>(workspace::refresh_sketch_reference_snapshot(live,part.document_id,retained,false,body));
            require(std::ranges::any_of(retained.external_references,[&](const auto& r){return r.id==axis_id&&r.broken;}),
                "Ordinary source refresh erased an unavailable axis-point identity");
            workspace::Workspace unavailable;retained=candidate;
            static_cast<void>(workspace::refresh_sketch_reference_snapshot(unavailable,part.document_id,retained,true,body));
            require(std::ranges::any_of(retained.external_references,[&](const auto& r){return r.id==axis_id&&r.broken;}),
                "Frame refresh erased the identity of a missing native source");
            auto attached=part.sketches.front();const auto extra=attached.add_point(100,100);
            static_cast<void>(attached.add_point_reference_constraint(extra,axis_id));
            attached.resolved_origin=candidate.resolved_origin;attached.resolved_x_axis=candidate.resolved_x_axis;
            attached.resolved_y_axis=candidate.resolved_y_axis;attached.resolved_normal=candidate.resolved_normal;
            const auto authored_contact=attached.constraints.back();
            static_cast<void>(workspace::refresh_sketch_reference_snapshot(live,part.document_id,attached,true,body));
            require(std::ranges::any_of(attached.external_references,[&](const auto& r){return r.id==axis_id&&r.broken;})&&
                std::ranges::find(attached.constraints,authored_contact.id,&SketchConstraint::id)!=attached.constraints.end(),
                "Deliberate frame refresh removed a used axis point or its native contact");
            const auto restored=Sketch::from_serialized(attached.serialized());
            require(restored.external_references==attached.external_references&&restored.constraints==attached.constraints,
                "Broken used axis-point identity did not survive native reopen");
        }
        require(workspace::refresh_sketch_reference_snapshot(live,part.document_id,candidate,true,body),"Frame edit did not refresh its projected inputs");
        const auto dot=[](auto a,auto b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const kernel::Vec3 delta{source.origin.x-candidate.resolved_origin.x,source.origin.y-candidate.resolved_origin.y,source.origin.z-candidate.resolved_origin.z};
        const double expected_x=dot(delta,candidate.resolved_x_axis),expected_y=dot(delta,candidate.resolved_y_axis);
        const auto equations=[&](const Sketch& s) {
            require(std::ranges::none_of(s.external_references,[&](const auto& r){return r.id==axis_id;}),"Unused tilted AxisPoint was retained");
            const auto ref=std::ranges::find(s.external_references,point_id,&SketchExternalReference::id);
            const auto* a=s.find_point(first);const auto* b=s.find_point(last);
            require(ref!=s.external_references.end()&&!ref->broken&&std::hypot(a->x-expected_x,a->y-expected_y)<1e-6,
                "Native contact did not follow the independent projected-point equation");
            for(const auto& d:s.dimensions) {
                const auto* p=s.find_point(d.first_point_id.empty()?first:d.first_point_id);
                const auto* q=s.find_point(d.second_point_id.empty()?last:d.second_point_id);
                const double actual=d.kind==DimensionKind::Distance?std::hypot(q->x-p->x,q->y-p->y):
                    d.kind==DimensionKind::DistanceX?q->x-p->x:d.kind==DimensionKind::DistanceY?q->y-p->y:
                    std::atan2(q->y-p->y,q->x-p->x)*180/std::numbers::pi;
                require(std::abs(actual-d.value)<1e-6,"Frame reference refresh changed a native dimension equation");
            }
        };
        equations(candidate);
        for(double increment:{.5,1.}) {
            const auto before=candidate.serialized();const auto value=std::ranges::find(candidate.dimensions,dimension_id,&SketchDimension::id)->value;
            bool accepted=false;try{accepted=candidate.set_dimension_value(dimension_id,value+increment);}catch(const std::exception&){}
            // Explicit numeric edits may change locked driving values; locks
            // constrain dragging. Reference setters are successful no-ops.
            require(accepted,"Frame-refreshed dimension rejected a feasible numeric edit");
            if(!driving)require(candidate.serialized()==before,"Reference value edit changed frame-refreshed geometry");
            equations(candidate);
        }
        for(int drag=0;drag<3;++drag) {
            const auto previous=*candidate.find_point(last);
            const bool fixed_by_locked_dimensions=full&&(!driving||locked);
            double x=previous.x+2,y=previous.y+1;
            const auto anchor=*candidate.find_point(first);const auto dimensions_before=candidate.dimensions;
            if(!fixed_by_locked_dimensions)for(const auto& d:candidate.dimensions)if(d.driving&&d.locked) {
                const double dx=previous.x-anchor.x,dy=previous.y-anchor.y;
                if(d.kind==DimensionKind::Distance) {
                    const double angle=std::atan2(dy,dx)+.05,radius=std::hypot(dx,dy);
                    x=anchor.x+radius*std::cos(angle);y=anchor.y+radius*std::sin(angle);
                } else if(d.kind==DimensionKind::DistanceX)x=previous.x;
                else if(d.kind==DimensionKind::DistanceY)y=previous.y;
                else {x=anchor.x+1.1*dx;y=anchor.y+1.1*dy;}
            }
            static_cast<void>(candidate.move_point(last,x,y));equations(candidate);
            for(const auto& d:dimensions_before)if(d.driving&&d.locked)
                require(std::ranges::find(candidate.dimensions,d.id,&SketchDimension::id)->value==d.value,
                    "Dragging changed a locked dimension value");
            const auto* moved=candidate.find_point(last);const double displacement=std::hypot(moved->x-previous.x,moved->y-previous.y);
            require(fixed_by_locked_dimensions?displacement<1e-6:displacement>1e-6,
                "Frame-refreshed native point has incorrect dragging mobility");
        }
        edited.sketches.front()=candidate;
        document::DocumentSession transaction(part,{});transaction.commit(edited,{});
        require(transaction.undo()&&transaction.document().sketches.front().serialized()==original,"Frame refresh Undo changed the original Sketch");
        require(transaction.redo(),"Frame refresh Redo missing");equations(transaction.document().sketches.front());
        const auto reopened=document::PartDocument::from_serialized(transaction.document().serialized());equations(reopened.sketches.front());
        require(reopened.constructions==immutable&&live.open_part(part.document_id)->session.document().serialized()==source_before,
            "Frame reference refresh modified its read-only source definitions");
        ++cases;
    }
    std::cout<<"Frame reference retirement: "<<cases<<" dimension/lock/mobility/orientation cases, repeated edits/drags, equations, native reopen and Undo/Redo passed\n";
}

void verify_origin_reference_lifetime(const fs::path& directory) {
    auto part=document::PartDocument::create_default();
    auto source=test::rectangular_feature(part,{20,16,12});
    source.name="Movable source Origin";
    source.placement.x=4;source.placement.y=5;
    auto owner=document::PartDocument::create_sketch_container();
    auto sketch=sketcher::Sketch::create_default();
    sketch.owner_container_id=owner.id;
    part.history={source,owner};part.sketches={sketch};
    document::BodyHistoryGraph graph;
    const auto body=graph.create_body("Origin reference lifetime");
    graph.insert({document::PartHistoryKind::Feature,source.id});
    graph.insert({document::PartHistoryKind::Feature,owner.id});
    part.set_body_history(graph);part.resolve_constructions();

    const auto body_origin=body+":origin";
    const auto source_origin=source.container_origin.id;
    const auto allowed=workspace::sketch_external_reference_source_owners(
        part,sketch.id);
    require(allowed.contains(body_origin)&&allowed.contains(source_origin),
        "Sketch source boundary omits its Body or preceding feature Origin");

    workspace::Workspace live;live.add_part(part,{});
    auto body_reference=workspace::prepare_sketch_external_reference(live,
        part.document_id,sketch,sketcher::ExternalReferenceKind::Point,
        body_origin,"origin:point",{});
    auto source_reference=workspace::prepare_sketch_external_reference(live,
        part.document_id,sketch,sketcher::ExternalReferenceKind::Point,
        source_origin,"origin:point",{});
    require(!body_reference.broken&&!source_reference.broken&&
            body_reference.cached_points==std::vector<std::array<double,2>>{{0,0}}&&
            source_reference.cached_points==std::vector<std::array<double,2>>{{4,5}},
        "Origin selection did not project into the owning Body Sketch frame");
    const auto body_reference_id=body_reference.id;
    const auto source_reference_id=source_reference.id;
    sketch.add_external_reference(body_reference);
    sketch.add_external_reference(source_reference);

    const auto fixed_line=sketch.add_segment(0,0,4,5,1e-9,true,false,false);
    const auto free_line=sketch.add_segment(0,0,10,0,1e-9,true,false,false);
    const auto& fixed=*std::ranges::find(sketch.segments,fixed_line,
        &sketcher::SketchSegment::id);
    const auto& free=*std::ranges::find(sketch.segments,free_line,
        &sketcher::SketchSegment::id);
    const auto fixed_first=fixed.first_point_id;
    const auto fixed_second=fixed.second_point_id;
    const auto free_first=free.first_point_id;
    const auto free_end=free.second_point_id;
    const auto has_contact=[&](const std::string& point,const std::string& reference) {
        return std::ranges::any_of(sketch.constraints,[&](const auto& constraint) {
            return constraint.kind==sketcher::ConstraintKind::PointReference&&
                constraint.first_point_id==point&&
                constraint.second_point_id==reference;
        });
    };
    const auto ensure_contact=[&](const std::string& point,const std::string& reference) {
        const auto external=std::ranges::find(sketch.external_references,reference,
            &sketcher::SketchExternalReference::id);
        require(sketch.find_point(point)&&external!=sketch.external_references.end()&&
                sketcher::is_external_point_kind(external->kind)&&
                external->cached_points.size()==1,
            "Origin contact fixture lost its native or external point");
        if(!has_contact(point,reference))
            static_cast<void>(sketch.add_point_reference_constraint(point,reference));
    };
    ensure_contact(fixed_first,body_reference_id);
    ensure_contact(fixed_second,source_reference_id);
    ensure_contact(free_first,body_reference_id);
    require(has_contact(fixed_first,body_reference_id)&&
            has_contact(fixed_second,source_reference_id)&&
            has_contact(free_first,body_reference_id),
        "Drawing on visible Origins did not create native point contacts");
    auto length=sketch.create_segment_dimension(free_line,
        sketcher::DimensionKind::Distance);
    length.locked=true;sketch.apply_dimension(length);
    for(const auto target:std::array<std::array<double,2>,3>{{
            {0,10},{-10,0},{6,8}}}) {
        const auto before=*sketch.find_point(free_end);
        require(sketch.move_point(free_end,target[0],target[1]),
            "Origin-anchored underconstrained endpoint did not drag");
        const auto after=*sketch.find_point(free_end);
        require(std::hypot(after.x-before.x,after.y-before.y)>1e-6&&
                std::abs(std::hypot(after.x,after.y)-10)<1e-6,
            "Origin-anchored drag violated its locked distance equation");
    }
    const auto fixed_before=sketch.serialized();
    static_cast<void>(sketch.move_point(fixed_second,8,9));
    require(sketch.serialized()==fixed_before,
        "A fully Origin-constrained endpoint escaped during dragging");
    part.sketches.front()=sketch;
    require(!workspace::refresh_sketch_external_references(part,{}),
        "Settled Origin references changed during an unchanged refresh");

    for(const auto position:std::array<std::array<double,2>,3>{{
            {7,-2},{-3,11},{4,5}}}) {
        part.history.front().placement.x=position[0];
        part.history.front().placement.y=position[1];
        require(workspace::refresh_sketch_external_references(part,{}),
            "Moved feature Origin did not refresh its Sketch reference");
        const auto& current=part.sketches.front();
        const auto reference=std::ranges::find(current.external_references,
            source_reference_id,&sketcher::SketchExternalReference::id);
        const auto endpoint=current.find_point(fixed_second);
        require(reference!=current.external_references.end()&&!reference->broken&&
                reference->cached_points==std::vector<std::array<double,2>>{{position}}&&
                endpoint&&std::hypot(endpoint->x-position[0],endpoint->y-position[1])<1e-8,
            "Feature Origin refresh lost identity or its dependent endpoint");
    }

    auto placed=*part.body_history.find(body);
    placed.scope.placement.x=23;placed.scope.placement.y=-17;
    placed.scope.placement.rotation_z=placed.scope.placement.absolute_rotation_z=35;
    auto placed_graph=part.body_history;placed_graph.update_body(placed);
    part.set_body_history(std::move(placed_graph));
    require(!workspace::refresh_sketch_external_references(part,{}),
        "Moving a Body changed its own Origin in Body-local Sketch coordinates");
    const auto body_ref=std::ranges::find(part.sketches.front().external_references,
        body_reference_id,&sketcher::SketchExternalReference::id);
    require(body_ref!=part.sketches.front().external_references.end()&&
            !body_ref->broken&&body_ref->cached_points==
                std::vector<std::array<double,2>>{{0,0}},
        "Body Origin did not remain at the Sketch local origin");

    const auto retained=std::ranges::find(part.sketches.front().external_references,
        source_reference_id,&sketcher::SketchExternalReference::id)->cached_points;
    part.history.front().suppressed=true;
    require(workspace::refresh_sketch_external_references(part,{})&&
            std::ranges::find(part.sketches.front().external_references,
                source_reference_id,&sketcher::SketchExternalReference::id)->broken&&
            std::ranges::find(part.sketches.front().external_references,
                source_reference_id,&sketcher::SketchExternalReference::id)->cached_points==retained,
        "Missing feature Origin did not retain its last valid reference frame");
    part.history.front().suppressed=false;
    require(workspace::refresh_sketch_external_references(part,{})&&
            !std::ranges::find(part.sketches.front().external_references,
                source_reference_id,&sketcher::SketchExternalReference::id)->broken,
        "Restored feature Origin did not repair its persisted reference");

    document::DocumentSession transaction(part,{});
    auto changed=part;changed.history.front().placement.x=13;
    require(workspace::refresh_sketch_external_references(changed,{}),
        "Undo fixture did not refresh the moved Origin");
    const auto changed_serialized=changed.sketches.front().serialized();
    transaction.commit(changed,{});
    require(transaction.undo()&&transaction.document().sketches.front().serialized()==
            part.sketches.front().serialized(),
        "Origin reference Undo did not restore the previous projection");
    require(transaction.redo()&&transaction.document().sketches.front().serialized()==
            changed_serialized,
        "Origin reference Redo did not restore the moved projection");

    const auto path=directory/"sketch-origin-reference-lifetime.prtz";
    transaction.document().save(path);
    const auto reopened=document::PartDocument::load(path);
    require(reopened.sketches.front().serialized()==changed_serialized&&
            !std::ranges::find(reopened.sketches.front().external_references,
                body_reference_id,&sketcher::SketchExternalReference::id)->broken,
        "Native save/reopen changed Origin reference identity or cache");
    std::cout<<"Body/feature Origin references: selection, repeated refresh, under/fully constrained dragging, last valid frame, save/reopen and Undo/Redo passed\n";
}

void verify(const kernel::OcctKernel& kernel,fs::path directory) {
    verify_exact_descendant_reprojection();
    verify_frame_reference_retirement();
    verify_origin_reference_lifetime(directory);
    {
        auto sketch=sketcher::Sketch::create_default();
        auto edge=sketcher::Sketch::create_external_reference(
            sketcher::ExternalReferenceKind::Edge);
        edge.source_document_id="read-only-part";
        edge.source_owner_id="source-feature";
        edge.source_semantic_key="edge:line";
        edge.cached_points={{-4,3},{12,3}};
        const auto edge_id=edge.id;
        sketch.add_external_reference(edge);
        const auto endpoints=sketch.add_external_edge_endpoints(edge_id);
        require(endpoints.size()==2&&sketch.external_references.size()==4,
            "A finite external edge did not expose exactly two endpoints");
        require(sketch.external_references[1].kind==
                    sketcher::ExternalReferenceKind::EdgeStart&&
                sketch.external_references[2].kind==
                    sketcher::ExternalReferenceKind::EdgeEnd&&
                sketch.external_references[1].cached_points==
                    std::vector<std::array<double,2>>{{-4,3}}&&
                sketch.external_references[2].cached_points==
                    std::vector<std::array<double,2>>{{12,3}},
            "External edge endpoint identities or positions are wrong");
        const auto stable=sketch.serialized();
        require(sketch.add_external_edge_endpoints(edge_id)==endpoints&&
                sketch.serialized()==stable,
            "Repeated endpoint publication duplicated or changed references");
        const auto mesh=sketch.viewer_mesh();
        for(const auto& endpoint:endpoints)
            require(std::ranges::any_of(mesh.points,[&](const auto& point) {
                return point.reference.owner_id==sketch.id&&
                    point.reference.semantic_key=="external_point:"+endpoint;
            }),"External edge endpoint is not independently pickable");
        const auto reopened=sketcher::Sketch::from_serialized(stable);
        require(reopened.external_references==sketch.external_references,
            "External edge endpoints changed during save/reopen");
        auto removed=reopened;removed.remove_geometry(edge_id);
        require(removed.external_references.empty(),
            "Deleting an external edge left its derived endpoints behind");
        auto retired=reopened;retired.retire_external_references({edge_id});
        require(retired.external_references.size()+1==reopened.external_references.size(),
            "Retiring one helper removed independently retained endpoint references");
        for(const auto& reference:retired.external_references)
            require(reference==*std::ranges::find(reopened.external_references,reference.id,&sketcher::SketchExternalReference::id),
                "Retiring an edge changed an independently retained endpoint");
        const auto retirement_before=retired.serialized();
        bool rejected{};try{retired.retire_external_references({endpoints.front(),"missing-reference"});}
        catch(const std::invalid_argument&){rejected=true;}
        require(rejected&&retired.serialized()==retirement_before,"Invalid helper retirement partially changed the Sketch");
        auto part=document::PartDocument::create_default();
        auto feature=document::PartDocument::create_sketch_container();
        auto authored=sketch;authored.owner_container_id=feature.id;
        part.history={feature};part.sketches={authored};
        document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("External endpoint references"));
        graph.insert({document::PartHistoryKind::Feature,feature.id});
        part.set_body_history(graph);
        document::DocumentSession transaction(part,{});
        transaction.commit(part,{});
        auto changed=transaction.document();changed.sketches.front().remove_geometry(edge_id);
        transaction.commit(changed,{});
        require(transaction.undo()&&transaction.document().sketches.front().
                serialized()==authored.serialized(),
            "Undo did not restore an external edge with its endpoints");
        require(transaction.redo()&&transaction.document().sketches.front().
                external_references.empty(),
            "Redo did not remove an external edge with its endpoints");
    }
    for(bool reverse:{false,true})
    for(const auto kind:{sketcher::DimensionKind::Distance,sketcher::DimensionKind::DistanceX,
            sketcher::DimensionKind::DistanceY,sketcher::DimensionKind::Angle})
    for(bool driving:{false,true})for(bool locked:{false,true}) {
        auto sketch=test::broken_reference_fixture();
        if(reverse)std::swap(sketch.segments.front().first_point_id,sketch.segments.front().second_point_id);
        auto dimension=sketch.create_segment_dimension(sketch.segments.front().id,kind);
        dimension.driving=driving;dimension.locked=locked;
        const auto before=sketch.serialized();
        try{sketch.apply_dimension(dimension);}catch(const std::exception&){require(sketch.serialized()==before,"Rejected dimension changed a broken-reference Sketch");}
        const auto ids=sketch.external_references;const auto native_points=sketch.points;
        const auto native_segments=sketch.segments;const auto native_dimensions=sketch.dimensions;
        for(const auto& reference:ids) {
            const auto count=sketch.external_references.size();
            auto retired=sketch;retired.retire_external_references({reference.id});
            require(retired.points==native_points&&retired.segments==native_segments&&retired.dimensions==native_dimensions,
                "Temporary reference retirement changed independent dimensioned geometry");
            sketch.remove_geometry(reference.id);sketch.validate();
            require(retired.serialized()==sketch.serialized(),"Single helper retirement left a different native definition");
            require(sketch.external_references.size()+1==count,"Broken reference was not independently removed");
            require(sketch.points==native_points&&sketch.segments==native_segments&&sketch.dimensions==native_dimensions,
                "Removing a broken reference changed unrelated dimensioned geometry");
            sketch=sketcher::Sketch::from_serialized(sketch.serialized());
        }
        require(sketch.solve().status!=sketcher::SolveStatus::Invalid,"Removing broken references did not leave an editable Sketch");
        const auto point=sketch.points.front().id;
        for(double delta:{1.,-2.,.25}) {
            const auto snapshot=sketch.serialized();const auto position=*sketch.find_point(point);
            if(!sketch.move_point(point,position.x+delta,position.y+delta))
                require(sketch.serialized()==snapshot,"Rejected drag changed geometry after broken-reference removal");
            require(sketch.solve().status!=sketcher::SolveStatus::Invalid,"Repeated drag invalidated the repaired Sketch");
        }
    }
    {
        auto document=document::PartDocument::create_default();
        auto source=sketcher::Sketch::create_default();static_cast<void>(source.add_circle(0,0,15));
        document.sketches.push_back(source);
        const auto geometry=workspace::sketch_external_reference_source_geometry(document,{});
        for(const auto& point:source.points)
            require(std::ranges::count_if(geometry.points,[&](const auto& p){return p.reference.owner_id==source.id&&p.reference.semantic_key=="point:"+point.id;})==1,"Standalone Sketch point missing or duplicated in regeneration sources");
        kernel::BodyResult calculated;calculated.mesh.original_references=geometry;
        const auto combined=workspace::sketch_external_reference_source_geometry(document,{calculated});
        require(combined.points.size()==geometry.points.size()&&combined.edges.size()==geometry.edges.size(),"Calculated Sketch sources were duplicated during reference refresh");
    }
    for(bool import_first:{false,true})for(bool reverse:{false,true}) {
        auto outline=sketcher::Sketch::create_default();
        auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Edge);
        reference.source_document_id="read-only-source";reference.source_owner_id="quarter-circle";reference.source_semantic_key="curve";
        reference.cached_points={{1,0},{0,1}};
        reference.exact_spline=kernel::BSplineGeometry{2,{{1,0,0},{1,1,0},{0,1,0}},{0,0,0,1,1,1},{1,std::sqrt(.5),1}};
        if(reverse) {
            std::ranges::reverse(reference.cached_points);std::ranges::reverse(reference.exact_spline->poles);
            kernel::reverse_bspline_parameters(reference.exact_spline->knots,reference.exact_spline->weights);
        }
        outline.add_external_reference(reference);
        if(import_first)static_cast<void>(outline.add_external_profile_geometry(reference.id));
        static_cast<void>(outline.add_segment(1,0,0,0,1e-9));static_cast<void>(outline.add_segment(0,0,0,1,1e-9));
        if(!import_first)static_cast<void>(outline.add_external_profile_geometry(reference.id));
        require(outline.points.size()==3&&outline.arcs.size()==1&&outline.bsplines.empty(),"Circular import did not share its actual centre and boundary endpoints");
        const auto profile=outline.arcs.front();const auto linked=outline.serialized();
        require(!outline.move_point(profile.start_point_id,2,2)&&outline.serialized()==linked,
            "Shared exact endpoint escaped its read-only source");
        auto part=document::PartDocument::create_default();auto feature=document::PartDocument::create_extrusion_container(outline.id);
        outline.owner_container_id=feature.id;feature.extrusion.sketch_id=outline.id;feature.extrusion.length_forward=2;feature.extrusion.height=2;
        part.history={feature};part.sketches={outline};document::BodyHistoryGraph graph;
        static_cast<void>(graph.create_body("Exact closed boundary"));graph.insert({document::PartHistoryKind::Feature,feature.id});part.set_body_history(graph);
        const auto result=kernel.evaluate_history(part.kernel_operations());
        require(!result.empty()&&result.back().calculation_errors.empty()&&std::abs(result.back().volume-std::acos(-1.)/2)<1e-7,
            "Exact imported boundary cannot create its independently checked quarter-cylinder volume");
        const auto roundtrip=sketcher::Sketch::from_serialized(outline.serialized());
        require(roundtrip.arcs.front()==profile&&roundtrip.import_blocks.front().point_ids==outline.import_blocks.front().point_ids,
            "Native reopen changed circular profile identity or source endpoint mapping");
    }
    // Independent world-to-local check: moving the destination frame must
    // reproject the fixed source, including geometry linked to its endpoints.
    for(const double angle:{0.0,30.0,90.0,180.0,-90.0,270.0})
    for(const double shift:{0.0,17.0}) {
        auto sketch=sketcher::Sketch::create_default();
        sketch.owner_container_id="destination-container";
        kernel::ViewerReferenceGeometry source;
        kernel::ViewerEdge edge;edge.reference={"fixed-source","edge",{}};
        edge.points={{12,4,0},{24,4,0}};source.edges.push_back(edge);
        auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Edge);
        reference.source_document_id="fixed-document";reference.source_owner_id="fixed-source";
        reference.source_semantic_key="edge";reference.cached_points={{12,4},{24,4}};
        const auto id=reference.id;sketch.add_external_reference(reference);
        static_cast<void>(sketch.add_external_profile_geometry(id));
        const double radians=angle*std::acos(-1.0)/180.0,c=std::cos(radians),s=std::sin(radians);
        sketch.resolved_origin={shift,-shift,0};sketch.resolved_x_axis={c,s,0};
        sketch.resolved_y_axis={-s,c,0};sketch.resolved_normal={0,0,1};
        static_cast<void>(sketch.refresh_external_references("fixed-document",source));
        const auto found=std::ranges::find(sketch.external_references,id,&sketcher::SketchExternalReference::id);
        require(found!=sketch.external_references.end()&&!found->broken,"Destination frame broke a valid external edge");
        for(std::size_t i=0;i<2;++i) {
            const double dx=edge.points[i].x-shift,dy=edge.points[i].y+shift;
            const auto expected=std::array{c*dx+s*dy,-s*dx+c*dy};
            require(std::hypot(found->cached_points[i][0]-expected[0],found->cached_points[i][1]-expected[1])<1e-8,
                "External edge followed the destination Origin instead of its source");
            const auto& segment=sketch.segments.front();
            const auto* endpoint=sketch.find_point(i==0?segment.first_point_id:segment.second_point_id);
            require(endpoint&&std::hypot(endpoint->x-expected[0],endpoint->y-expected[1])<1e-8,
                "Linked profile endpoint retained its previous local coordinates");
        }
        const auto stable=sketch.serialized();
        require(!sketch.refresh_external_references("fixed-document",source)&&sketch.serialized()==stable,
            "Repeated external refresh drifted a settled projection");
        auto reopened=sketcher::Sketch::from_serialized(stable);
        require(!reopened.refresh_external_references("fixed-document",source),"Reopened external projection was stale");
        auto jittered=reopened;auto numerical_noise=source;
        for(int step=0;step<4;++step)numerical_noise.edges.front().points.back().x=
            std::nextafter(numerical_noise.edges.front().points.back().x,
                std::numeric_limits<double>::infinity());
        const auto jittered_stable=jittered.serialized();
        require(!jittered.refresh_external_references("fixed-document",numerical_noise)&&
            jittered.serialized()==jittered_stable,
            "Floating-point reprojection noise invalidated an unchanged external reference cache");
        numerical_noise.edges.front().points.back().x+=1e-8;
        require(jittered.refresh_external_references("fixed-document",numerical_noise),
            "A real sub-micron external source movement was hidden as numerical noise");
        for(int constraints=0;constraints<3;++constraints) {
            auto part=document::PartDocument::create_default();part.body_history={};
            auto source_sketch=sketcher::Sketch::create_default();
            auto root=document::PartDocument::create_extrusion_container(source_sketch.id);
            source_sketch.owner_container_id=root.id;
            auto child=document::PartDocument::create_extrusion_container(sketch.id);
            auto owned=sketch;owned.owner_container_id=child.id;
            for(auto& r:owned.external_references) {
                r.source_document_id=part.document_id;r.source_owner_id=root.id;
            }
            child.placement.x=shift;child.placement.y=-shift;
            child.placement.rotation_z=child.placement.absolute_rotation_z=angle;
            auto geometry=source;geometry.edges.front().reference.owner_id=root.id;
            geometry.points.push_back({{shift,-shift,0},{root.id,"anchor",{}}});
            geometry.vertices={{0,0,0},{1,0,0},{0,1,0}};geometry.triangles={0,1,2};
            geometry.triangle_references.push_back({root.id,"plane",{}});
            if(constraints==1)child.placement.references.push_back({{},root.id,"plane"});
            if(constraints==2)child.placement.references.push_back({{},root.id,"anchor"});
            part.history={root,child};part.sketches={source_sketch,owned};
            part.history_order={{document::PartHistoryKind::Feature,root.id},{document::PartHistoryKind::Feature,child.id}};
            part.resolve_constructions(geometry);
            kernel::BodyResult calculated;calculated.mesh.original_references=geometry;
            static_cast<void>(workspace::refresh_sketch_external_references(part,{calculated}));
            require(part.reference_errors.empty(),"Container placement left a conflicting external projection");
            const auto& actual=part.sketches.back();
            const auto projected=std::ranges::find(actual.external_references,id,&sketcher::SketchExternalReference::id);
            require(projected!=actual.external_references.end()&&!projected->broken,"Container placement lost its external source");
            for(std::size_t i=0;i<2;++i) {
                const double dx=edge.points[i].x-shift,dy=edge.points[i].y+shift;
                require(std::hypot(projected->cached_points[i][0]-(c*dx+s*dy),
                    projected->cached_points[i][1]-(-s*dx+c*dy))<1e-8,
                    "Free, plane-constrained or point-constrained container used a stale external projection");
            }
        }
    }
    // Unusable projections retain their identity and last native geometry,
    // including during deliberate destination-frame edits.
    for (const bool axis_point : {false,true}) {
        auto sketch=sketcher::Sketch::create_default();
        kernel::ViewerReferenceGeometry source;
        source.edges.push_back({{{0,0,0},{0,0,10}},{"source","edge",{}}});
        source.axes.push_back({{0,0,0},{1,0,0},100,{"source","axis",{}}});
        auto ref=sketcher::Sketch::create_external_reference(axis_point?sketcher::ExternalReferenceKind::AxisPoint:sketcher::ExternalReferenceKind::Edge);
        ref.source_document_id="source-document";ref.source_owner_id="source";
        ref.source_semantic_key=axis_point?"axis":"edge";ref.cached_points={{0,0}};
        if(!axis_point)ref.cached_points.push_back({10,0});
        sketch.add_external_reference(ref);
        const auto own=sketch.add_segment(0,0,10,10);
        auto ordinary=sketch;
        static_cast<void>(ordinary.refresh_external_references("source-document",source));
        require(ordinary.external_references.size()==1&&ordinary.external_references.front().broken,"Ordinary refresh erased an unavailable identity");
        static_cast<void>(sketch.refresh_external_references("source-document",source,false,nullptr,true));
        require(sketch.external_references.size()==1&&sketch.external_references.front().broken&&sketch.segments.front().id==own,"Frame edit detached a collapsed projection or removed native geometry");
    }
    for (const bool fixed : {false,true}) {
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id="destination-container";
        kernel::ViewerReferenceGeometry source;
        source.points.push_back({{12,4,0},{"source","point",{}}});
        source.points.push_back({{20,5,0},{"source","other",{}}});
        auto ref=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
        ref.source_document_id="source-document";ref.source_owner_id="source";ref.source_semantic_key="point";ref.cached_points={{12,4}};
        sketch.add_external_reference(ref);
        auto other=ref;other.id=sketcher::Sketch::create_external_reference(ref.kind).id;other.source_semantic_key="other";other.cached_points={{20,5}};sketch.add_external_reference(other);
        const auto line=sketch.add_segment(12,4,30,12);
        const auto point=sketch.segments.front().first_point_id;
        require(std::ranges::any_of(sketch.constraints,[&](const auto& c){return c.kind==sketcher::ConstraintKind::PointReference&&c.first_point_id==point&&c.second_point_id==ref.id;}),"Native frame fixture did not anchor its endpoint");
        if(fixed)sketch.set_point_fixed(point,true);
        sketch.resolved_origin={17,-3,0};
        const auto sources=source.points;
        static_cast<void>(sketch.refresh_external_references("source-document",source,false,nullptr,true));
        const auto kept=std::ranges::find(sketch.external_references,other.id,&sketcher::SketchExternalReference::id);
        require(kept!=sketch.external_references.end()&&kept->cached_points.front()==std::array{3.,8.},"Frame edit lost an unrelated valid projection");
        if(fixed) {
            require(std::ranges::any_of(sketch.external_references,[&](const auto& r){return r.id==ref.id&&r.broken;}),"Impossible fixed-point projection was auto-detached");
            require(std::ranges::any_of(sketch.constraints,[&](const auto& c){return c.first_point_id==ref.id||c.second_point_id==ref.id;}),"Unresolved projection discarded its authored point relation");
        }else require(std::hypot(sketch.find_point(point)->x+5,sketch.find_point(point)->y-7)<1e-8,"Frame reprojection did not move the dependent point");
        require(source.points.size()==sources.size()&&std::ranges::equal(source.points,sources,[](const auto& a,const auto& b){return a.position==b.position&&a.reference==b.reference;}),"Frame edit modified its immutable source");
        const auto stored=sketch.serialized();
        auto reopened=sketcher::Sketch::from_serialized(stored);
        require(!reopened.refresh_external_references("source-document",source,false,nullptr,true),"Reopened frame projection was stale");
    }
    {
        auto sketch=sketcher::Sketch::create_default();sketch.owner_container_id="destination-container";
        kernel::ViewerReferenceGeometry source;
        std::vector<std::string> ids;
        for(const auto& position:{std::array{12.,4.},std::array{20.,5.}}) {
            auto ref=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Point);
            ref.source_document_id="source-document";ref.source_owner_id="source";ref.source_semantic_key=std::to_string(ids.size());ref.cached_points={position};
            source.points.push_back({{position[0],position[1],0},{"source",ref.source_semantic_key,{}}});
            ids.push_back(ref.id);sketch.add_external_reference(ref);
        }
        const auto line=sketch.add_segment(12,4,20,5);
        require(sketch.constraints.size()==2,"Multiple frame fixture did not bind both external endpoints");
        sketch.set_point_fixed(sketch.segments.front().first_point_id,true);
        sketch.set_point_fixed(sketch.segments.front().second_point_id,true);
        sketch.resolved_origin={17,-3,0};
        static_cast<void>(sketch.refresh_external_references("source-document",source,false,nullptr,true));
        require(sketch.external_references.size()==2&&std::ranges::all_of(sketch.external_references,[](const auto& r){return r.broken;})&&sketch.segments.front().id==line,"Multiple incompatible projections lost their unresolved identities or native geometry");
        require(sketch.solve().status!=sketcher::SolveStatus::Conflicting,"Frozen reference geometry left conflicting equations");
    }
    {
        {
        workspace::Workspace curves;command_host::Options curve_options;
        curve_options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
        command_host::Host curve_host(curves,kernel,directory,curve_options);
        run(curve_host,"new",{{"type","part"},{"name","individual-outlines"}});
        const auto cylinder=zima::test::circular_commands([&](const char* n,Json a){return run(curve_host,n,std::move(a));},{{"radius_mm",5},{"height_mm",30}}).data.at("container").get<std::string>();
        const auto doc=curves.active_document_id();
        const auto refs=curves.open_part(doc)->session.calculated_boundaries().back().mesh.original_references;
        const auto face=std::ranges::find_if(refs.triangle_references,[&](const auto& r){return r.owner_id==cylinder&&r.surface&&r.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder;});
        require(face!=refs.triangle_references.end(),"Individual outline fixture cylinder missing");
        const auto sketch=run(curve_host,"sketch.create",{{"plane","XZ"},{"name","Individual generators"}}).data.at("sketch").get<std::string>();
        const auto current=[&]{return workspace::document_sketch(curves,doc,sketch);};
        for(int side:{-1,1})run(curve_host,"sketch.reference.create",{{"sketch",sketch},{"kind","face"},{"owner",cylinder},{"key",sketcher::face_curve_key(face->semantic_key,side)}});
        require(current().external_references.size()==8,"Opposite outline identities or keypoints were merged");
        std::vector<sketcher::SketchExternalReference> identities;
        for(const auto& ref:current().external_references)
            if(ref.kind==sketcher::ExternalReferenceKind::Face) {
                require(!ref.broken&&!ref.infinite&&ref.cached_paths.size()==1&&
                    ref.cached_paths.front().size()==2,
                    "Individual outline contains the whole source face");
                identities.push_back(ref);
            }
        require(identities.size()==2&&
            std::ranges::count_if(current().external_references,[](const auto& ref) {
                return sketcher::is_external_endpoint_kind(ref.kind);
            })==4,"Finite face outlines did not expose both endpoint references");
        run(curve_host,"undo");require(current().external_references.size()==4,"Outline creation Undo failed");
        run(curve_host,"redo");require(current().external_references.size()==8,"Outline creation Redo failed");
        const auto original=current().external_references.front();
        const auto point=run(curve_host,"sketch.point.create",{{"sketch",sketch},{"position",{5,-6}}}).data.at("point");
        run(curve_host,"sketch.constraint.create",{{"sketch",sketch},{"kind","point_on_line"},{"points",{point}},{"geometry",{original.id}}});
        const auto contacts=current().constraints;
        const auto stable=current().serialized();
        require(!curve_host.execute({{"command","sketch.reference.replace"},{"arguments",{{"sketch",sketch},{"reference",original.id},
            {"kind","face"},{"owner",cylinder},{"key","missing"}}}}).ok&&current().serialized()==stable,
            "Invalid reference replacement changed native geometry or contacts");
        run(curve_host,"sketch.reference.replace",{{"sketch",sketch},{"reference",original.id},{"kind","face"},{"owner",cylinder},{"key",face->semantic_key}});
        run(curve_host,"sketch.reference.replace",{{"sketch",sketch},{"reference",original.id},{"kind","face"},{"owner",cylinder},{"key",original.source_semantic_key}});
        require(current().constraints==contacts&&current().external_references.front()==original,"Reference replacement lost contacts or selected side");
        run(curve_host,"undo");run(curve_host,"redo");
        require(current().constraints==contacts&&current().external_references.front()==original,"Reference replacement Undo/Redo lost identity");
        const auto before_delete=current().serialized();
        run(curve_host,"sketch.reference.delete",{{"sketch",sketch},{"reference",original.id}});
        require(current().external_references.size()==4&&
                std::ranges::none_of(current().external_references,[&](const auto& ref) {
                    return ref.source_owner_id==original.source_owner_id&&
                        ref.source_semantic_key==original.source_semantic_key;
                }),"Deleting a face-outline reference left its derived endpoints behind");
        run(curve_host,"undo");
        require(current().serialized()==before_delete,
            "Face-outline deletion Undo did not restore the parent and endpoints");
        run(curve_host,"redo");
        require(current().external_references.size()==4,
            "Face-outline deletion Redo did not remove the parent and endpoints");
        run(curve_host,"undo");
        require(current().serialized()==before_delete,
            "Face-outline deletion second Undo changed reference identity");
        for(double offset:{100.,-100.,0.}) {
            run(curve_host,"sketch.set",{{"sketch",sketch},{"plane_offset_mm",offset}});
            run(curve_host,"regenerate");
            const auto refreshed=current();
            for(const auto& identity:identities) {
                const auto found=std::ranges::find(refreshed.external_references,
                    identity.id,&sketcher::SketchExternalReference::id);
                require(found!=refreshed.external_references.end()&&*found==identity,
                    "Normal frame displacement or regeneration changed an individual outline identity/cache");
            }
        }
        unsigned profile_cases=0;
        for(const auto& support:identities)for(bool reversed:{false,true}) {
            auto linked=current();const auto source_before=curves.open_part(doc)->session.document().serialized();
            const auto segment_id=linked.add_external_profile_geometry(support.id);
            require(linked.segments.size()==1&&linked.bsplines.empty(),"A finite generator did not create exactly one native Segment");
            if(reversed)std::swap(linked.segments.front().first_point_id,linked.segments.front().second_point_id);
            const auto segment=linked.segments.front();
            const auto equations=[&](const auto& value,double height) {
                const auto* a=value.find_point(segment.first_point_id);const auto* b=value.find_point(segment.second_point_id);
                require(a&&b&&std::abs(a->x-b->x)<1e-8&&std::abs(std::hypot(a->x-b->x,a->y-b->y)-height)<1e-7,
                    "A projected generator escaped its exact finite endpoint equations");
                require(std::abs(std::abs(a->x)-5)<1e-7&&std::abs(std::abs(b->x)-5)<1e-7,"A generator changed its physical contour side");
            };
            equations(linked,30);
            for(const auto kind:{sketcher::DimensionKind::Distance,sketcher::DimensionKind::DistanceX,sketcher::DimensionKind::DistanceY,sketcher::DimensionKind::Angle})
            for(bool driving:{false,true})for(bool locked:{false,true}) {
                auto measured=linked;auto dimension=measured.create_segment_dimension(segment_id,kind);
                dimension.driving=driving;dimension.locked=locked;const auto before=measured.serialized();bool accepted=false;
                try{measured.apply_dimension(dimension);accepted=true;}
                catch(const std::exception&){require(measured.serialized()==before,"Rejected generator dimension mutated its geometry");}
                if(accepted) {
                    equations(measured,30);
                    for(double delta:{1.,-2.,.5}) {
                        const auto stable=measured.serialized();
                        const bool applied=measured.set_dimension_value(dimension.id,dimension.value+delta);
                        require((!driving||!applied)&&measured.serialized()==stable,
                            "An impossible dimension changed a read-only finite generator");
                        equations(measured,30);
                    }
                    for(const auto& point:{segment.first_point_id,segment.second_point_id})for(double delta:{1.,-3.,.25}) {
                        const auto stable=measured.serialized();const auto* position=measured.find_point(point);
                        require(!measured.move_point(point,position->x+delta,position->y+delta)&&measured.serialized()==stable,
                            "Dragging escaped a generator endpoint reference");
                    }
                    auto reopened=sketcher::Sketch::from_serialized(measured.serialized());equations(reopened,30);
                }
                ++profile_cases;
            }
            for(double height:{35.,20.,32.,30.}) {
                auto changed=curves.open_part(doc)->session.document();
                changed.find_container(cylinder)->feature.sides[0].length=height;changed.resolve_constructions();
                const auto source_geometry=kernel.evaluate_history(changed.kernel_operations());
                const auto geometry=workspace::sketch_external_reference_source_geometry(changed,source_geometry);
                static_cast<void>(linked.refresh_external_references(doc,geometry));
                equations(linked,height);
                for(const auto& reference:linked.external_references)require(!reference.broken,"Source edit broke a generator or its endpoint reference");
                linked=sketcher::Sketch::from_serialized(linked.serialized());equations(linked,height);++profile_cases;
            }
            auto candidate=curves.open_part(doc)->session.document();
            *std::ranges::find(candidate.sketches,sketch,&sketcher::Sketch::id)=linked;
            document::DocumentSession session(curves.open_part(doc)->session.document(),curves.open_part(doc)->session.calculated_boundaries());
            const auto before=session.document().serialized();session.commit(candidate,session.calculated_boundaries());
            require(session.undo()&&session.document().serialized()==before,"Generator profile Undo lost its source definition");
            require(session.redo()&&session.document().sketches.back().serialized()==linked.serialized(),"Generator profile Redo lost endpoint identity");
            require(curves.open_part(doc)->session.document().serialized()==source_before,"Generator matrix changed its read-only source");
        }
        std::cout<<"Finite outline profiles: "<<profile_cases<<" length/X/Y/angle, driving/reference, locked/unlocked, endpoint orders, repeated rejected edits/drags, source height changes, native roundtrip and Undo/Redo checks passed\n";
        auto persisted=current().external_references;
        const auto file=directory/"individual-outlines-roundtrip.prtz";run(curve_host,"save_as",{{"path",file.string()}});
        const auto reopened=document::PartDocument::load(file);
        for(auto& reference:persisted)reference.source_document_id=reopened.document_id;
        require(reopened.sketches.back().external_references==persisted,"Individual outlines failed native save/reopen");
    }
    workspace::Workspace live;command_host::Options options;
        options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
        command_host::Host host(live,kernel,directory,options);
        run(host,"new",{{"type","part"},{"name","body-edge-projection"}});
        const auto doc=live.active_document_id();
        const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","40"},{"width_mm","30"},{"height_mm","20"}}).data.at("container").get<std::string>();
        const Json seed={{"owner",box},{"key",test::profile_key(live.open_part(doc)->session.document(),box,"edge:x_max:y_min:z_max--x_max:y_min:z_min")}};
        const auto chamfer=run(host,"chamfer.create",{{"routes",Json::array({Json{{"edges",Json::array({seed})}}})},{"distance_a_mm",2}}).data.at("container").get<std::string>();
        auto* state=live.open_part(doc);
        const auto& mesh=state->session.calculated_boundaries().back().mesh;
        const auto changed=std::ranges::find_if(mesh.edges,[&](const auto& e) {
            if(e.reference.owner_id!=box||e.points.size()<2||std::hypot(e.points.front().x-e.points.back().x,e.points.front().y-e.points.back().y)<1)return false;
            const auto source=std::ranges::find_if(mesh.original_references.edges,[&](const auto& r){return r.reference==e.reference;});
            return source!=mesh.original_references.edges.end()&&source->points!=e.points;
        });
        require(changed!=mesh.edges.end(),"Chamfer fixture lacks a trimmed edge with retained source identity");
        const auto key=changed->reference.semantic_key;
        const auto generated=std::ranges::find_if(mesh.edges,[&](const auto& e){return e.reference.owner_id==chamfer&&e.points.size()>=2&&std::hypot(e.points.front().x-e.points.back().x,e.points.front().y-e.points.back().y)>1;});
        require(generated!=mesh.edges.end(),"Chamfer fixture lacks a generated body edge");
        const auto generated_key=generated->reference.semantic_key;
        const auto sketch=run(host,"sketch.create",{{"name","Body projection"}}).data.at("sketch").get<std::string>();
        const auto command=[&](const char* name,Json args){args["sketch"]=sketch;return run(host,name,args).data;};
        const auto original=command("sketch.reference.create",{{"kind","edge"},{"owner",box},{"key",key}}).at("reference").get<std::string>();
        const auto projected=command("sketch.reference.create",{{"kind","edge"},{"owner",box},{"key",key},{"profile",true}}).at("reference").get<std::string>();
        const auto reference=[&](const auto& s,const std::string& id)->const sketcher::SketchExternalReference& {
            const auto r=std::ranges::find(s.external_references,id,&sketcher::SketchExternalReference::id);require(r!=s.external_references.end(),"Projection reference missing");return *r;
        };
        auto current=workspace::document_sketch(live,doc,sketch);
        const auto original_points=reference(current,original).cached_points;
        const auto body_points=reference(current,projected).cached_points;
        require(!reference(current,original).body_edge&&reference(current,projected).body_edge&&original_points!=body_points,
            "External Geometry used the untrimmed original edge");
        require(std::ranges::all_of(current.external_references,[&](const auto& r) {
            return r.id==original||r.body_edge||
                (sketcher::is_external_edge_point_kind(r.kind)&&
                 r.source_owner_id==reference(current,original).source_owner_id&&
                 r.source_semantic_key==reference(current,original).source_semantic_key);
        }),"Projected endpoint lost its original/body-edge source mode");
        run(host,"save");
        const auto reopened=document::PartDocument::load(directory/"body-edge-projection.prtz");
        require(reference(reopened.sketches.back(),projected)==reference(current,projected),"Body edge mode did not survive native save/reopen");
        const auto generated_sketch=run(host,"sketch.create",{{"name","Chamfer edge"}}).data.at("sketch").get<std::string>();
        const auto generated_reference=run(host,"sketch.reference.create",{{"sketch",generated_sketch},{"kind","edge"},{"owner",chamfer},{"key",generated_key},{"profile",true}}).data.at("reference").get<std::string>();
        run(host,"chamfer.set",{{"container",chamfer},{"distance_a_mm",4}});
        current=workspace::document_sketch(live,doc,sketch);
        require(!reference(current,projected).broken&&reference(current,projected).cached_points!=body_points&&reference(current,original).cached_points==original_points,
            "Regeneration confused original references with body-edge geometry");
        const auto generated_result=workspace::document_sketch(live,doc,generated_sketch);
        require(reference(generated_result,generated_reference).body_edge&&!reference(generated_result,generated_reference).broken&&reference(generated_result,generated_reference).source_semantic_key==generated_key,
            "Generated Chamfer edge identity did not survive regeneration");
        run(host,"undo");current=workspace::document_sketch(live,doc,sketch);
        require(reference(current,projected).cached_points==body_points,"Undo lost the projected body edge");
        run(host,"redo");current=workspace::document_sketch(live,doc,sketch);
        require(reference(current,projected).body_edge&&!reference(current,projected).broken,"Redo lost the body-edge source mode");
    }
    {
        workspace::Workspace treatment_live;command_host::Options treatment_options;
        treatment_options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
        command_host::Host treatment_host(treatment_live,kernel,directory,treatment_options);
        run(treatment_host,"new",{{"type","part"},{"name","fillet-references"}});
        const auto doc=treatment_live.active_document_id();
        const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(treatment_host,n,std::move(a));},
            {{"length_mm","40"},{"width_mm","30"},{"height_mm","20"}}).data.at("container").get<std::string>();
        const Json seed={{"owner",box},{"key",test::profile_key(treatment_live.open_part(doc)->session.document(),box,
            "edge:x_max:y_min:z_max--x_max:y_min:z_min")}};
        const auto fillet=run(treatment_host,"fillet.create",{{"routes",Json::array({Json{{"edges",Json::array({seed})}}})},
            {"radius_mm",2},{"calculation_method","zima"}}).data.at("container").get<std::string>();
        require(run(treatment_host,"fillet.get",{{"container",fillet}}).
                    data.at("calculation_method")=="zima",
            "Fillet reference fixture did not retain the explicit ZIMA method");
        const auto& mesh=treatment_live.open_part(doc)->session.calculated_boundaries().back().mesh;
        const auto edge=std::ranges::find_if(mesh.edges,[&](const auto& value) {
            return value.reference.owner_id==fillet&&
                sketcher::is_edge_treatment_body_edge_key(value.reference.semantic_key)&&
                value.points.size()>1&&std::hypot(value.points.front().x-value.points.back().x,
                    value.points.front().y-value.points.back().y)>1;
        });
        require(edge!=mesh.edges.end(),"Fillet fixture lacks a generated projected edge");
        const auto edge_key=edge->reference.semantic_key;
        const auto face=std::ranges::find_if(mesh.triangle_references,[&](const auto& value) {
            return value.owner_id==fillet&&value.semantic_key.starts_with("fillet:face:")&&
                value.surface&&value.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder&&
                std::abs(value.surface->axis.z)>.999;
        });
        require(face!=mesh.triangle_references.end(),"Fillet fixture lacks a cylindrical rounded face");
        const auto face_key=face->semantic_key;
        const auto reference=[&](const auto& sketch,const std::string& id)->const sketcher::SketchExternalReference& {
            const auto found=std::ranges::find(sketch.external_references,id,&sketcher::SketchExternalReference::id);
            require(found!=sketch.external_references.end(),"Fillet Sketch reference is missing");return *found;
        };
        const auto create_sketch=[&](const char* name) {
            return run(treatment_host,"sketch.create",{{"name",name}}).data.at("sketch").get<std::string>();
        };
        const auto edge_reference_sketch=create_sketch("Fillet edge reference");
        const auto edge_reference_result=run(treatment_host,"sketch.reference.create",{{"sketch",edge_reference_sketch},
            {"kind","edge"},{"owner",fillet},{"key",edge_key}}).data;
        const auto edge_reference=edge_reference_result.at("reference").get<std::string>();
        require(edge_reference_result.at("endpoint_references").size()==2,
            "Fillet edge Reference did not expose both endpoints");
        const auto edge_profile_sketch=create_sketch("Fillet edge outline");
        const auto edge_profile=run(treatment_host,"sketch.reference.create",{{"sketch",edge_profile_sketch},
            {"kind","edge"},{"owner",fillet},{"key",edge_key},{"profile",true}}).data.at("reference").get<std::string>();
        const auto face_reference_sketch=create_sketch("Fillet face reference");
        const auto face_reference=run(treatment_host,"sketch.reference.create",{{"sketch",face_reference_sketch},
            {"kind","face"},{"owner",fillet},{"key",face_key}}).data.at("reference").get<std::string>();
        const auto face_profile_sketch=create_sketch("Fillet face outline");
        const auto face_profile_result=run(treatment_host,"sketch.reference.create",{{"sketch",face_profile_sketch},
            {"kind","face"},{"owner",fillet},{"key",face_key},{"profile",true}}).data;
        const auto face_profile=face_profile_result.at("reference").get<std::string>();
        const auto verify=[&](double radius) {
            const auto edge_sketch=workspace::document_sketch(treatment_live,doc,edge_reference_sketch);
            const auto& edge_source=reference(edge_sketch,edge_reference);
            require(edge_source.body_edge&&!edge_source.broken&&edge_source.cached_points.size()>1,
                "Fillet result-edge Reference lost its calculated Body source");
            require(std::ranges::count_if(edge_sketch.external_references,[&](const auto& value) {
                return sketcher::is_external_endpoint_kind(value.kind)&&value.body_edge&&!value.broken&&
                    value.source_owner_id==fillet&&value.source_semantic_key==edge_key;
            })==2,"Fillet result-edge endpoint references are incomplete");
            const auto outline=workspace::document_sketch(treatment_live,doc,edge_profile_sketch);
            require(reference(outline,edge_profile).body_edge&&!reference(outline,edge_profile).broken&&
                !outline.import_blocks.empty(),"Fillet edge did not retain its linked native outline");
            const auto circle_reference=workspace::document_sketch(treatment_live,doc,face_reference_sketch);
            const auto source_circle=sketcher::external_reference_circle(reference(circle_reference,face_reference));
            require(source_circle&&std::abs((*source_circle)[2]-radius)<1e-6,
                "Fillet cylindrical face did not produce its analytic reference circle");
            const auto circle_profile=workspace::document_sketch(treatment_live,doc,face_profile_sketch);
            const auto profile_source=sketcher::external_reference_circle(reference(circle_profile,face_profile));
            require(profile_source&&circle_profile.circles.size()==1&&
                std::abs(circle_profile.circles.front().radius-radius)<1e-6&&
                std::abs(circle_profile.circles.front().radius-(*profile_source)[2])<1e-7,
                "Fillet cylindrical face did not produce a linked native circle");
        };
        verify(2);
        run(treatment_host,"fillet.set",{{"container",fillet},{"radius_mm",3}});verify(3);
        run(treatment_host,"undo");verify(2);
        run(treatment_host,"redo");verify(3);
        run(treatment_host,"save");
        const auto path=treatment_live.open_part(doc)->path;
        auto reopened=document::PartDocument::load(path);
        const auto reopened_bodies=kernel.evaluate_history(reopened.kernel_operations());
        static_cast<void>(workspace::refresh_sketch_external_references(
            reopened,reopened_bodies,&kernel));
        for(const auto sketch_id:{edge_reference_sketch,edge_profile_sketch,face_reference_sketch,face_profile_sketch}) {
            const auto found=std::ranges::find(reopened.sketches,sketch_id,&sketcher::Sketch::id);
            require(found!=reopened.sketches.end()&&std::ranges::none_of(found->external_references,
                [](const auto& value){return value.broken;}),
                "Fillet edge/face reference failed native save/reopen");
        }
        const auto reopened_face=std::ranges::find(reopened.sketches,face_reference_sketch,&sketcher::Sketch::id);
        const auto reopened_circle=sketcher::external_reference_circle(reference(*reopened_face,face_reference));
        require(reopened_circle&&std::abs((*reopened_circle)[2]-3)<1e-6,
            "Fillet face circle failed cold regeneration after native reopen");
        std::cout<<"ZIMA Fillet Sketch references: result edge/endpoints, native outline, cylindrical face circle, edit, Undo/Redo and cold save/reopen passed\n";
    }
    {
        auto part=document::PartDocument::create_default();auto box=zima::test::rectangular_feature(part,{30,30,30});part.history.push_back(box);
        auto thread=document::PartDocument::create_thread_container();thread.placement.z=-15;thread.thread.bore_length=20;thread.thread.length_forward=15;part.history.push_back(thread);
        const auto calculated=kernel.evaluate_history(part.kernel_operations());
        auto source=calculated.back().mesh.original_references;
        const auto axis=std::ranges::find_if(source.axes,[&](const auto& a){return a.reference.owner_id==thread.id&&a.reference.semantic_key=="axis:primary";});
        require(axis!=source.axes.end(),"Thread did not persist its source axis");
        auto sketch=sketcher::Sketch::create_default();
        auto reference=sketcher::Sketch::create_external_reference(sketcher::ExternalReferenceKind::Axis);
        reference.source_document_id=part.document_id;reference.source_owner_id=thread.id;reference.source_semantic_key="axis:primary";
        workspace::populate_external_reference_cache(sketch,reference,source);
        require(reference.kind==sketcher::ExternalReferenceKind::AxisPoint&&!reference.infinite&&reference.cached_points.size()==1,"Perpendicular thread axis did not become a point");
        const auto id=reference.id;sketch.add_external_reference(reference);
        const auto line=sketch.add_segment(0,0,10,0);
        static_cast<void>(sketch.add_external_point_segment_constraint(id,line,false));
        const auto binding=std::ranges::find_if(sketch.constraints,[](const auto& c){return c.kind==sketcher::ConstraintKind::PointReference;});
        require(binding!=sketch.constraints.end(),"External line contact lost its point binding");
        const auto markers=sketch.viewer_mesh().constraint_markers;
        require(std::ranges::any_of(markers,[&](const auto& m){return m.reference.semantic_key=="constraint:"+binding->id&&m.label=="C";}),
            "External axis point binding does not display C");
        const auto constraints=sketch.constraints;
        // Tilt the source relative to the Sketch; camera changes are absent
        // from this persisted geometry contract.
        axis->direction={0.1,0,std::sqrt(.99)};
        require(sketch.refresh_external_references(part.document_id,source),"Axis tilt did not invalidate the point");
        require(sketch.external_references.front().broken&&sketch.constraints==constraints&&sketch.solve().status==sketcher::SolveStatus::Invalid,"Broken axis point lost constraints or silently solved");
        const auto hidden=sketch.viewer_mesh();
        require(std::ranges::none_of(hidden.points,[&](const auto& p){return p.reference.semantic_key.starts_with("external_point:"+id);}),"Broken axis point remains visible/pickable");
        sketch=sketcher::Sketch::from_serialized(sketch.serialized());
        require(sketch.external_references.front().kind==sketcher::ExternalReferenceKind::AxisPoint&&sketch.constraints==constraints,"Save/reopen changed point identity or constraints");
        axis->direction={0,0,-1};axis->point.x+=2;
        require(sketch.refresh_external_references(part.document_id,source)&&!sketch.external_references.front().broken,"Restoring perpendicularity did not repair the reference");
        require(sketch.external_references.front().id==id&&sketch.constraints==constraints&&sketch.solve().status!=sketcher::SolveStatus::Invalid,"Repaired point did not retain its constraints");
        require(sketch.external_references.front().cached_points.front()[0]==2,"Restored point did not follow the moved axis");
        sketch.plane_reference_owner_id="test-plane";
        sketch.resolved_x_axis={1,0,0};sketch.resolved_y_axis={0,0,1};sketch.resolved_normal={0,-1,0};
        require(sketch.refresh_external_references({},source,true)&&sketch.external_references.front().broken,
            "Tilting the Sketch frame did not invalidate the axis point");
        sketch.plane_reference_owner_id.clear();sketch.refresh_default_frame();
        require(sketch.refresh_external_references({},source,true)&&!sketch.external_references.front().broken&&sketch.constraints==constraints,
            "Restoring the Sketch frame did not recover its point and constraints");
        source.axes.clear();
        static_cast<void>(sketch.refresh_external_references(
            part.document_id, source));
        require(sketch.external_references.front().broken&&sketch.constraints==constraints,"Deleted source erased its dependent constraints");
        sketch.remove_geometry(id);
        require(sketch.external_references.empty()&&std::ranges::none_of(sketch.constraints,[](const auto& constraint){
                return constraint.kind==sketcher::ConstraintKind::PointReference;})&&sketch.segments.front().id==line,
            "Removing a broken axis point did not remove only its dependent contact");
        require(sketch.solve().status!=sketcher::SolveStatus::Invalid,"A removed broken contact left the Sketch invalid");
    }
    workspace::Workspace live;command_host::Options options;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    command_host::Host host(live,kernel,directory,options);run(host,"new",{{"type","part"},{"name","references"}});const auto doc=live.active_document_id();
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","10"},{"height_mm","10"}}).data.at("container").get<std::string>();
    const auto sketch=run(host,"sketch.create",{{"name","Projection"}}).data.at("sketch").get<std::string>();
    auto* state=live.open_part(doc);const auto current=[&]{return workspace::document_sketch(live,doc,sketch);};
    const auto command=[&](const char* name,Json args=Json::object()){args["sketch"]=sketch;return run(host,name,std::move(args)).data;};
    const auto source=state->session.calculated_boundaries().back().mesh.original_references;
    const auto edge=*std::ranges::find_if(source.edges,[&](const auto& e){return e.reference.owner_id==box && e.points.size()>=2 && std::hypot(e.points.front().x-e.points.back().x,e.points.front().y-e.points.back().y)>1;});
    Json edge_args={{"kind","edge"},{"owner",box},{"key",edge.reference.semantic_key}};
    const auto cache=state->session.calculated_boundaries().back().volume;
    const auto ref=command("sketch.reference.create",edge_args).at("reference").get<std::string>();
    require(current().external_references.front().source_document_id==doc && state->session.calculated_boundaries().back().volume==cache,"Projection changed source cache or document identity");
    const auto own=command("sketch.reference.project",{{"reference",ref}}).at("geometry").get<std::string>();
    require(current().segments.size()==1 && current().import_blocks.empty() && current().external_references.size()==4 && current().constraints.size()==4,"Projected line did not retain its source link");
    for(int missing=0;missing<3;++missing) {
        auto invalid=current();auto& r=invalid.external_references.front();r.context_assembly_document_id="context";r.context_instance_path="dependent";r.source_instance_path="source";
        if(missing==0)r.source_instance_path.clear();if(missing==1)r.context_assembly_document_id.clear();if(missing==2)r.context_instance_path.clear();
        bool rejected=false;try{invalid.validate();}catch(const std::exception&){rejected=true;}require(rejected,"Incomplete in-context Part reference accepted");
    }
    const auto stable=current().serialized();const auto revision=state->session.revision();
    auto duplicate=edge_args;duplicate["sketch"]=sketch;
    require(!host.execute({{"command","sketch.reference.create"},{"arguments",duplicate}}).ok && current().serialized()==stable && state->session.revision()==revision,"Duplicate source partially committed");
    require(!host.execute({{"command","sketch.reference.project"},{"arguments",{{"sketch",sketch},{"reference",ref}}}}).ok,"Source produced duplicate native geometry");
    const auto points=current().points;command("sketch.reference.delete",{{"reference",ref}});
    require(current().external_references.empty() && current().points==points && current().segments.front().id==own,"Detach destroyed projected geometry");run(host,"undo");require(current().external_references.size()==4,"Detach Undo did not restore its dependency");
    const auto face=*std::ranges::find_if(source.triangle_references,[&](const auto& f){return f.owner_id==box && f.surface && std::abs(f.surface->axis.x)>.9;});
    command("sketch.reference.create",{{"kind","face"},{"owner",box},{"key",face.semantic_key}});
    const auto face_projection=current().external_references.back();
    require(face_projection.infinite && face_projection.cached_points.size()==2 &&
        face_projection.cached_paths.empty() && face_projection.source_owner_id==box &&
        face_projection.source_semantic_key==face.semantic_key,
        "Edge-on planar face did not retain its projected line support and source identity");
    const auto source_point=*std::ranges::find_if(source.points,[&](const auto& p){return p.reference.owner_id==box;});
    command("sketch.reference.create",{{"kind","point"},{"owner",box},{"key",source_point.reference.semantic_key}});
    require(current().external_references.back().cached_points.front()==current().local_point(source_point.position),"Point projection used wrong frame");
    const auto origin=state->session.document().find_container(box)->container_origin.id;
    const auto axes=run(host,"reference.list",{{"kind","axis"},{"owner",origin}}).data.at("items");
    bool axis_created=false;for(const auto& axis:axes) {
        const auto data=run(host,"reference.get",axis).data;
        if(std::abs(data.at("direction")[2].get<double>())>.9)continue;
        command("sketch.reference.create",axis);axis_created=true;break;
    }
    require(axis_created && current().external_references.back().infinite,"Original history axis could not be projected");
    auto bad=edge_args;bad["sketch"]=sketch;bad["key"]="result-only";
    require(!host.execute({{"command","sketch.reference.create"},{"arguments",bad}}).ok,"Missing source was guessed");
    const auto later=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","2"},{"width_mm","2"},{"height_mm","2"}}).data.at("container");
    bad["owner"]=later;require(host.execute({{"command","sketch.reference.create"},{"arguments",bad}}).code=="invalid_reference_source","Forward dependency accepted");
    // Dialog-owned drafts use the active Body insertion boundary without
    // inserting a temporary feature or widening the stored Sketch contract.
    {
        const auto original=state->session.document();
        const auto calculated=state->session.calculated_boundaries();
        const auto body=original.body_history.active_body_id();
        require(!body.empty(),"Reference fixture has no active Body");
        auto draft=sketcher::Sketch::create_default();
        draft.owner_container_id=document::PartDocument::create_sketch_container().id;
        auto context=original;
        context.body_history.set_history_cursor(body,1);
        state->session.commit(context,calculated);
        require(workspace::sketch_external_reference_source_owners(context,draft.id).empty(),
                "Unknown Sketch identity acquired an implicit Body");
        const auto section_sources=workspace::sketch_external_reference_source_owners(context,draft.id,{},true);
        require(section_sources.contains(box)&&section_sources.contains(later.get<std::string>()),
                "New Section Sketch cannot reference the complete model");
        const auto section_reference=workspace::prepare_sketch_external_reference(live,doc,draft,
            sketcher::ExternalReferenceKind::Edge,box,edge.reference.semantic_key,{}, {},true);
        require(!section_reference.broken&&section_reference.cached_points.size()>=2&&
                state->session.document().sections.empty(),"Section draft projection modified the document or lost its source");
        const auto allowed=workspace::sketch_external_reference_source_owners(context,draft.id,body);
        require(allowed.contains(box)&&!allowed.contains(later.get<std::string>()),
                "Draft references ignored the Body insertion cursor");
        const auto prepared=workspace::prepare_sketch_external_reference(live,doc,draft,
            sketcher::ExternalReferenceKind::Edge,box,edge.reference.semantic_key,{},body);
        require(!prepared.broken&&prepared.cached_points.size()>=2,
                "New Sketch could not project an earlier original edge");
        draft.add_external_reference(prepared);
        static_cast<void>(draft.add_external_profile_geometry(prepared.id));
        require(draft.segments.size()==1 && state->session.document().history.size()==original.history.size(),
                "Draft outline conversion changed committed history");
        const auto shifted_body=context.body_history.create_body("Translated draft target");
        auto shifted=*context.body_history.find(shifted_body);
        shifted.scope.placement.x=17;shifted.scope.placement.y=-9;
        context.body_history.update_body(shifted);
        state->session.commit(context,calculated);
        const auto local=workspace::prepare_sketch_external_reference(live,doc,draft,
            sketcher::ExternalReferenceKind::Edge,box,edge.reference.semantic_key,{},shifted_body);
        auto expected=prepared.cached_points;
        for(auto& point:expected){point[0]-=17;point[1]+=9;}
        require(local.cached_points==expected,
                "Draft reference projection lost the translated Body coordinate frame");
        state->session.commit(original,calculated);
    }
    // An exact rational source deliberately has only two display sample points.
    auto cached=state->session.calculated_boundaries();kernel::ViewerEdge spline;
    spline.reference={box,"test-original-quarter-circle",{}};spline.points={{1,0,0},{0,1,0}};
    spline.exact_spline=kernel::BSplineGeometry{2,{{1,0,0},{1,1,0},{0,1,0}},{0,0,0,1,1,1},{1,std::sqrt(.5),1}};
    cached.back().mesh.original_references.edges.push_back(spline);state->session.commit(state->session.document(),std::move(cached));
    const auto spline_ref=command("sketch.reference.create",{{"kind","edge"},{"owner",box},{"key",spline.reference.semantic_key}}).at("reference").get<std::string>();
    const auto curve=command("sketch.reference.project",{{"reference",spline_ref}}).at("geometry").get<std::string>();
    require(std::ranges::any_of(current().arcs,[&](const auto& arc){return arc.id==curve;}),"Exact circular source did not become a native arc");
    for(int i=0;i<=256;++i){const auto p=kernel::bspline_value(current().supporting_curve(curve),i/256.);require(std::abs(p.x*p.x+p.y*p.y-1)<1e-12,"Rational source lost exact weights");}
    const auto verify_display=[&] {
        const auto& sketch=current();const auto before=sketch.serialized();const auto mesh=sketch.viewer_mesh();
        const auto edge=std::ranges::find(mesh.edges,"external_edge:"+spline_ref,[](const auto& e){return e.reference.semantic_key;});
        require(edge!=mesh.edges.end()&&edge->exact_spline&&edge->points.size()==129,
            "Exact external curve was displayed as coarse cache chords");
        const auto& reference=*std::ranges::find(sketch.external_references,spline_ref,&sketcher::SketchExternalReference::id);
        for(unsigned i=0;i<edge->points.size();++i) {
            const auto p=kernel::bspline_value(*reference.exact_spline,double(i)/128);
            const auto expected=sketch.world_point(p.x,p.y),actual=edge->points[i];
            require(std::hypot(std::hypot(actual.x-expected.x,actual.y-expected.y),actual.z-expected.z)<1e-10,
                "External display lost the exact curve or Sketch frame");
        }
        require(sketch.serialized()==before,"External display modified the read-only source");
    };
    verify_display();
    const auto offset=command("sketch.offset.create",{{"source",curve},{"distance_mm",.1},{"flipped",true}}).at("geometry").get<std::string>();
    command("sketch.curve.retain",{{"geometry",curve},{"intervals",{{.1,.9}}}});
    cached=state->session.calculated_boundaries();auto& moved=cached.back().mesh.original_references.edges.back();for(auto& p:moved.points)p.x+=.01;for(auto& p:moved.exact_spline->poles)p.x+=.01;
    const auto expected=sketcher::offset_curve_geometry(*moved.exact_spline,-.1);state->session.commit(state->session.document(),std::move(cached));
    command("sketch.reference.refresh");
    const auto refreshed_curve=current();
    const auto refreshed_curve_reference=std::ranges::find(
        refreshed_curve.external_references,spline_ref,
        &sketcher::SketchExternalReference::id);
    require(refreshed_curve_reference!=refreshed_curve.external_references.end()&&
        !refreshed_curve_reference->broken,
        "Trimmed source became broken after a small change");
    verify_display();
    for(int i=0;i<=256;++i){const auto a=kernel::bspline_value(current().supporting_curve(offset),i/256.),b=kernel::bspline_value(expected,i/256.);require(std::hypot(a.x-b.x,a.y-b.y)<1e-8,"Offset did not follow trimmed exact projection");}
    const auto retained=current().points;cached=state->session.calculated_boundaries();cached.back().mesh.original_references.edges.pop_back();state->session.commit(state->session.document(),std::move(cached));
    require(command("sketch.reference.refresh").at("broken_references").size()==3 && current().points==retained,
        "Missing open curve or its endpoint references destroyed the last valid geometry");
    command("sketch.reference.delete",{{"reference",spline_ref}});require(current().points==retained,"Detaching broken spline changed its poles");
    run(host,"save");const auto reopened=document::PartDocument::load(directory/"references.prtz");const auto saved_sketch=std::ranges::find(reopened.sketches,current().id,&sketcher::Sketch::id); require(saved_sketch!=reopened.sketches.end() && saved_sketch->serialized()==current().serialized(),"Native Part lost projected geometry or references");
    // Embedded Helical profiles obey the same preceding-source rule.
    auto embedded=sketcher::Sketch::create_default();auto helix=document::PartDocument::create_helical_sweep_container();embedded.owner_container_id=helix.id;helix.helical.sketches[2]=embedded.serialized();
    auto next=state->session.document();next.insert_history_entry(document::PartHistoryKind::Feature,helix.id);next.history.push_back(helix);state->session.commit(std::move(next),state->session.calculated_boundaries());
    auto embedded_args=edge_args;embedded_args["sketch"]=embedded.id;run(host,"sketch.reference.create",embedded_args);
    require(workspace::document_sketch(live,doc,embedded.id).external_references.front().source_owner_id==box,"Embedded Helical profile did not resolve earlier original source");
    run(host,"undo");run(host,"undo");
    // The same source appears through two nested occurrences. Use persisted
    // snapshots even when the source filenames are deliberately unavailable.
    kernel::BodySnapshot snapshot=state->session.calculated_boundaries().back();
    auto nested=assembly::AssemblyDocument::create_default();auto first=assembly::AssemblyDocument::create_part_occurrence("First",doc,"missing.prtz",snapshot);
    auto second=assembly::AssemblyDocument::create_part_occurrence("Second",doc,"missing.prtz",snapshot);first.placement.x=20;second.placement.y=30;nested.components={first,second};
    auto top=assembly::AssemblyDocument::create_default();auto parent=assembly::AssemblyDocument::create_assembly_occurrence("Nested",nested.document_id,"missing.asmz",nested);parent.placement.x=100;parent.placement.rotation_z=90;top.components={parent};
    live.add_assembly(top,directory/"references.asmz");run(host,"activate",{{"document",top.document_id}});
    const auto top_sketch=run(host,"sketch.create",{{"name","Assembly projection"}}).data.at("sketch").get<std::string>();
    const auto before_snapshot=live.open_assembly(top.document_id)->session.document().components.front().calculated_source;
    for(const auto& occurrence:{first,second}) {
        auto args=edge_args;args["sketch"]=top_sketch;const auto path=assembly::InstancePath{{parent.occurrence_id,occurrence.occurrence_id}};args["instance_path"]=path.encoded();
        const auto created=run(host,"sketch.reference.create",args).data.at("reference").get<std::string>();
        const auto projected=workspace::document_sketch(live,top.document_id,top_sketch);
        const auto projected_reference=std::ranges::find(projected.external_references,
            created,&sketcher::SketchExternalReference::id);
        const auto world=live.occurrence_point_to_scene(top.document_id,path,edge.points.front());const auto local=projected.local_point(world);
        require(projected_reference!=projected.external_references.end()&&
            projected_reference->source_instance_path==path.encoded() &&
            std::hypot(projected_reference->cached_points.front()[0]-local[0],
                projected_reference->cached_points.front()[1]-local[1])<1e-8,
            "Projection resolved the wrong nested occurrence");
    }
    require(live.size()==2 && live.open_assembly(top.document_id)->session.document().components.front().calculated_source.shares_with(before_snapshot),"Projection loaded dependencies or replaced the Assembly snapshot");
    auto ambiguous=edge_args;ambiguous["sketch"]=top_sketch;require(!host.execute({{"command","sketch.reference.create"},{"arguments",ambiguous}}).ok,"Assembly source without occurrence was accepted");
    run(host,"save");const auto loaded=assembly::AssemblyDocument::load(directory/"references.asmz");
    require(loaded.sketches.back().external_references.size()==8,
        "Assembly lost repeated edge or endpoint reference occurrences");
}
}
#include "helical_endpoint_reference_tests.inc"
int main(){try{kernel::OcctKernel kernel;
verify_helical_endpoint_references(kernel);
if(std::getenv("ZIMA_VERIFY_HELICAL_ENDPOINT_ONLY"))return 0;
if(const auto* file=std::getenv("ZIMA_FORM_SOURCE_MOTION_DOCUMENT")) {
    std::vector<kernel::BodyResult> bodies;auto part=document::PartDocument::load(file,&bodies);
    workspace::Workspace live;live.add_part(part,bodies,fs::path(file));auto* state=live.open_part(part.document_id);
    const auto dependent=std::ranges::find_if(part.sketches,[](const auto& s){return !s.external_references.empty();})->id;
    const auto verify=[&] {
        const auto& document=state->session.document();const auto& s=*std::ranges::find(document.sketches,dependent,&sketcher::Sketch::id);const auto& ref=s.external_references.front();
        const auto& source=*std::ranges::find(document.sketches,ref.source_owner_id,&sketcher::Sketch::id);
        const auto* point=source.find_point(ref.source_semantic_key.substr(6));const auto expected=s.local_point(source.world_point(point->x,point->y));
        require(!ref.broken&&std::hypot(ref.cached_points.front()[0]-expected[0],ref.cached_points.front()[1]-expected[1])<1e-6,"FORM regenerated cache is stale");
        const auto k=std::ranges::find_if(s.constraints,[&](const auto& c){return c.kind==sketcher::ConstraintKind::PointReference&&c.second_point_id==ref.id;});const auto* contact=s.find_point(k->first_point_id);
        require(std::hypot(contact->x-expected[0],contact->y-expected[1])<1e-6,"FORM regenerated native endpoint is stale");
        for(const auto& body:state->session.calculated_boundaries())require(body.calculation_errors.empty(),"FORM source motion left a failed feature");
        auto checked=s;const auto result=checked.solve();require(result.status!=sketcher::SolveStatus::Conflicting&&result.maximum_residual<1e-6,"FORM regenerated equations fail");
        for(const auto& d:s.dimensions)if(d.driving){const auto* p=s.find_point(d.first_point_id);require(std::abs((d.kind==sketcher::DimensionKind::DistanceSymmetric?2*std::abs(p->x):std::abs(p->y))-d.value)<1e-6,"FORM regeneration changed authored dimension");}
    };
    static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));verify();
    state->session.document().save("build/FORM-KOULE-source-motion-repaired.prtz",state->session.calculated_boundaries());
    for(double diameter:{32.,36.,35.}) {
        auto next=state->session.document();require(next.sketches.front().set_dimension_value(next.sketches.front().dimensions.front().id,diameter),"FORM source diameter edit failed");state->session.commit(std::move(next),state->session.calculated_boundaries());
        static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));verify();
        require(state->session.undo(),"FORM source refresh Undo unavailable");require(state->session.redo(),"FORM source refresh Redo unavailable");verify();
    }
    std::cout<<"FORM document source movement, repeated regeneration, dimension preservation and Undo/Redo passed\n";return 0;
}
if(const auto* file=std::getenv("ZIMA_FORM_REFERENCE_DIAGNOSTIC")) {
    std::vector<kernel::BodyResult> bodies;auto part=document::PartDocument::load(file,&bodies);
    workspace::Workspace live;live.add_part(part,bodies,fs::path(file));
    auto sketch=part.sketches.back();
    const auto owners=workspace::sketch_external_reference_source_owners(part,sketch.id);
    for(const auto& ref:sketch.external_references)std::cout<<"REF source="<<ref.source_owner_id<<" allowed="<<owners.contains(ref.source_owner_id)<<" broken="<<ref.broken<<'\n';
    std::cout<<"SNAPSHOT changed="<<workspace::refresh_sketch_reference_snapshot(live,part.document_id,sketch)<<'\n';
    for(const auto& ref:sketch.external_references)std::cout<<"REF after refresh broken="<<ref.broken<<'\n';
    const auto result=workspace::regenerate_part(live,kernel,part.document_id);
    const auto* current=live.open_part(part.document_id);
    for(const auto& ref:current->session.document().sketches.back().external_references)require(!ref.broken,"Regeneration lost existing standalone Sketch source point");
    for(const auto& body:current->session.calculated_boundaries())require(body.calculation_errors.empty(),"FORM Revolution calculation failed");
    require(current->session.document().sketches.back().points==part.sketches.back().points,"Reference repair changed authored Sketch geometry");
    std::cout<<"REGENERATE refs_changed="<<result.references_changed<<'\n';
    for(const auto& ref:current->session.document().sketches.back().external_references)std::cout<<"REF after regenerate broken="<<ref.broken<<'\n';
    for(const auto& body:current->session.calculated_boundaries())for(const auto& [id,error]:body.calculation_errors)std::cout<<"CALC ERROR "<<id<<": "<<error<<'\n';
    auto& session=live.open_part(part.document_id)->session;
    require(session.undo()&&session.document().sketches.back().external_references.front().broken,"Reference repair Undo failed");
    require(session.redo()&&!session.document().sketches.back().external_references.front().broken,"Reference repair Redo failed");
    current->session.document().save("build/FORM-KOULE-reference-regenerated.prtz",current->session.calculated_boundaries());
    const auto reopened=document::PartDocument::load("build/FORM-KOULE-reference-regenerated.prtz");
    require(reopened.sketches.back().serialized()==current->session.document().sketches.back().serialized(),"Repaired FORM references did not survive save/reopen");
    static_cast<void>(workspace::regenerate_part(live,kernel,part.document_id));
    for(const auto& ref:live.open_part(part.document_id)->session.document().sketches.back().external_references)require(!ref.broken,"Repeated regeneration broke FORM source point");
    return 0;
}
const auto parent=fs::canonical(fs::temp_directory_path());const auto dir=parent/("zima-sketch-refs-"+document::PartDocument::create_default().document_id);fs::create_directory(dir);verify(kernel,dir);require(dir.parent_path()==parent,"Unsafe cleanup");fs::remove_all(dir);std::cout<<"Original Sketch references, exact rational projection, trim/offset refresh, detach, atomicity and nested occurrences passed\n";return 0;}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
