#include <zima/document/bend.hpp>
#include <zima/kernel/sheet_attachment_reference.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace zima::document {
namespace {
using V=kernel::Vec3;
V add(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
V scale(V a,double s){return {a.x*s,a.y*s,a.z*s};}
V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
double dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
struct BendFrame {
    V first,last,along,inward,normal,anchor;
    double width{},first_coordinate{};
    std::string segment,first_point,last_point;
};
BendFrame frame(const HistoryContainer& feature,const sketcher::Sketch& sketch) {
    if(feature.feature_kind!=FeatureKind::Bend||feature.combine_mode!=CombineMode::Add)
        throw std::invalid_argument("Bend can only add material in a Part.");
    if(sketch.id!=feature.bend.sketch_id||sketch.owner_container_id!=feature.id)
        throw std::invalid_argument("Bend requires its own Sketch.");
    sketch.validate();
    const auto unsupported=[](const auto& curves){return std::ranges::any_of(curves,[](const auto& c){return !c.construction;});};
    if(unsupported(sketch.circles)||unsupported(sketch.arcs)||unsupported(sketch.ellipses)||
        unsupported(sketch.elliptical_arcs)||unsupported(sketch.bsplines)||!sketch.texts.empty()||
        std::ranges::count_if(sketch.segments,[](const auto& s){return !s.construction;})!=1)
        throw std::invalid_argument("Bend requires exactly one non-construction straight segment.");
    const auto& segment=*std::ranges::find_if(sketch.segments,[](const auto& s){return !s.construction;});
    const auto* first=sketch.find_point(segment.first_point_id);const auto* last=sketch.find_point(segment.second_point_id);
    if(!first||!last)throw std::invalid_argument("Bend segment endpoint is missing.");
    BendFrame f;f.first=sketch.world_point(first->x,first->y);f.last=sketch.world_point(last->x,last->y);
    const auto direction=add(f.last,scale(f.first,-1));f.width=std::hypot(direction.x,direction.y,direction.z);
    if(!std::isfinite(f.width)||f.width<.001)throw std::invalid_argument("Bend width must be at least 0.001 mm.");
    f.along=scale(direction,1/f.width);f.normal=sketch.resolved_normal;f.inward=cross(f.normal,f.along);
    f.first_coordinate=dot(add(f.first,scale(sketch.resolved_origin,-1)),f.along);
    // Project the Sketch origin onto the authored line in its local plane.
    // Subtracting a world-space projection from a translated endpoint loses
    // cancellation at zero corrections and changes the embedded path frame.
    // The local perpendicular offset is independent of motion along the line;
    // no coordinate rounding or tolerance-based geometry replacement is used.
    const double dx=last->x-first->x,dy=last->y-first->y;
    const double local_width=std::hypot(dx,dy),nx=-dy/local_width,ny=dx/local_width;
    const double offset=first->x*nx+first->y*ny;
    f.anchor=sketch.world_point(nx*offset,ny*offset);
    f.segment=segment.id;f.first_point=segment.first_point_id;f.last_point=segment.second_point_id;return f;
}
std::string child(const HistoryContainer& feature,const std::string& role,const std::string& parent) {
    return "bend:"+feature.feature_id+":"+role+":from:"+std::to_string(parent.size())+":"+parent;
}
template<class Request> void profile(Request& request,const HistoryContainer& feature,const BendFrame& f,double thickness) {
    request.outer_profile=kernel::ExtrusionRequest::PolygonProfile{{f.first,f.last,
        add(f.last,scale(f.inward,thickness)),add(f.first,scale(f.inward,thickness))}};
    // The authored section defines ancestry; OCCT only locates these
    // identities, including the Start/End region children.
    request.profile_region_id=child(feature,"section",f.segment);
    request.outer_boundary_id=child(feature,"boundary",f.segment);
    request.outer_edge_source_ids={child(feature,"outer",f.segment),child(feature,"last",f.last_point),
        child(feature,"inner",f.segment),child(feature,"first",f.first_point)};
    request.outer_vertex_source_ids={child(feature,"outer",f.first_point),child(feature,"outer",f.last_point),
        child(feature,"inner",f.last_point),child(feature,"inner",f.first_point)};
}
sketcher::SketchDimension* find_difference(sketcher::Sketch& sketch,bool last) {
    const auto id=sketch.id+(last?":difference:last":":difference:first");
    const auto found=std::ranges::find(sketch.dimensions,id,&sketcher::SketchDimension::id);
    return found==sketch.dimensions.end()?nullptr:&*found;
}
sketcher::SketchDimension& difference(sketcher::Sketch& sketch,bool last) {
    auto* found=find_difference(sketch,last);
    if(!found)throw std::invalid_argument("Bend endpoint difference dimension is missing.");
    return *found;
}
double extension(const sketcher::SketchDimension& dimension,bool last) {
    return dimension.value*dimension.solution_side*(last?1:-1);
}
std::array<double,2> end_profile_interval(const HistoryContainer& feature) {
    if(feature.bend.auxiliary_sketches[1].empty())
        throw std::invalid_argument("Bend end profile is missing.");
    const auto sketch=sketcher::Sketch::from_serialized(
        feature.bend.auxiliary_sketches[1]);
    const auto segment=std::ranges::find_if(sketch.segments,
        [](const auto& value){return !value.construction;});
    if(segment==sketch.segments.end())
        throw std::invalid_argument("Bend end profile segment is missing.");
    const auto* first=sketch.find_point(segment->first_point_id);
    const auto* last=sketch.find_point(segment->second_point_id);
    if(!first||!last)
        throw std::invalid_argument("Bend end profile endpoint is missing.");
    std::array result{first->x,last->x};
    std::ranges::sort(result);
    if(!std::isfinite(result[0])||!std::isfinite(result[1])||
       result[1]-result[0]<.001)
        throw std::invalid_argument("Bend end width must be at least 0.001 mm.");
    return result;
}
V path_point(const BendFrame& f,const BendParameters& p,double fraction) {
    const double angle=p.angle_degrees*std::numbers::pi/180;
    return add(add(f.anchor,scale(f.inward,(p.radius+p.thickness)*(1-std::cos(angle*fraction)))),
        scale(f.normal,(p.radius+p.thickness)*std::sin(angle*fraction)));
}
double end_extension(const BendParameters& p,double authored,std::size_t end,double fraction) {
    if(!p.corner[end])return authored*fraction;
    const double angle=p.angle_degrees*std::numbers::pi/180;
    if(angle<=0||angle>=std::numbers::pi)
        throw std::invalid_argument("Corner closure requires an angle between 0 and 180 degrees.");
    // A narrowing corner is the widening corner traversed from its other
    // tangent. At 90 degrees its setback follows 1-cos(theta), not sin(theta).
    // Complementing the reversed parameter preserves both authored end spans
    // and gives the same physical seam when the bend direction is reversed.
    const double law=p.corner_reversed[end].value_or(std::signbit(authored))?
        1-std::sin(angle*(1-fraction))/std::sin(angle):
        std::sin(angle*fraction)/std::sin(angle);
    const double corrected=authored*law;
    return p.corner[end]==1.?corrected:
        std::lerp(authored*fraction,corrected,p.corner[end]);
}
}
kernel::ViewerReferenceGeometry sheet_attachment_reference_geometry(
        const kernel::ViewerMesh& mesh) {
    kernel::ViewerReferenceGeometry result{mesh.vertices,mesh.triangles,mesh.triangle_references,
        mesh.edges,mesh.points,mesh.axes};
    kernel::append_sheet_edge_midpoints(result);
    return result;
}
bool sheet_attachment_at_midpoint(
        const std::vector<ConstructionReference>& references) {
    const auto edge=std::ranges::find_if(references,[](const auto& ref) {
        return ref.orientation_drives_rotation&&
            (ref.orientation_role=="front"||ref.orientation_role=="direction");
    });
    if(edge==references.end())return false;
    const auto midpoint=kernel::sheet_edge_midpoint_reference(
        {edge->owner_id,edge->semantic_key,edge->instance_path});
    return std::ranges::any_of(references,[&](const auto& ref) {
        return !ref.orientation_drives_rotation&&ref.owner_id==midpoint.owner_id&&
            ref.semantic_key==midpoint.semantic_key&&ref.instance_path==midpoint.instance_path;
    });
}
void center_sheet_attachment_profile(sketcher::Sketch& sketch,bool flat,bool already_reframed) {
    if(flat&&std::ranges::any_of(sketch.dimensions,[&](const auto& d) {
            return d.id==sketch.id+":midpoint:first";
        }))return;
    auto draft=sketch;
    std::vector<std::string> anchors;
    if(flat) {
        for(const auto& constraint:draft.constraints)
            if(!constraint.suppressed&&constraint.kind==sketcher::ConstraintKind::PointReference&&
               (constraint.second_point_id==draft.id+":flat-attachment:first"||
                constraint.second_point_id==draft.id+":flat-attachment:last"))
                anchors.push_back(constraint.first_point_id);
        if(anchors.empty())for(const auto& point:draft.points)
            if(std::abs(point.y)<1e-8)anchors.push_back(point.id);
    } else if(const auto segment=std::ranges::find_if(draft.segments,
            [](const auto& s){return !s.construction;});segment!=draft.segments.end())
        anchors={segment->first_point_id,segment->second_point_id};
    std::ranges::sort(anchors);anchors.erase(std::unique(anchors.begin(),anchors.end()),anchors.end());
    if(anchors.size()!=2)return;
    std::ranges::sort(anchors,{},[&](const auto& id){return draft.find_point(id)->x;});
    const double center=already_reframed?0.:(draft.find_point(anchors[0])->x+draft.find_point(anchors[1])->x)*.5;
    for(auto& point:draft.points)point.x-=center;
    for(auto& reference:draft.external_references)
        for(auto& point:reference.cached_points)point[0]-=center;
    if(flat) {
        std::erase_if(draft.constraints,[&](const auto& c) {
            return (c.kind==sketcher::ConstraintKind::Horizontal&&
                ((c.first_point_id==anchors[0]&&c.second_point_id==anchors[1])||
                 (c.first_point_id==anchors[1]&&c.second_point_id==anchors[0])))||
                (c.kind==sketcher::ConstraintKind::PointReference&&
                (c.second_point_id==draft.id+":flat-attachment:first"||
                 c.second_point_id==draft.id+":flat-attachment:last"));
        });
        for(std::size_t i=0;i<2;++i) {
            const auto id=draft.add_point_on_line_constraint(anchors[i],"sketch_axis:x");
            std::ranges::find(draft.constraints,id,&sketcher::SketchConstraint::id)->id=
                draft.id+(i?":midpoint:axis:last":":midpoint:axis:first");
            auto dimension=draft.create_point_dimension("sketch_origin",anchors[i],sketcher::DimensionKind::DistanceX);
            dimension.id=draft.id+(i?":midpoint:last":":midpoint:first");
            dimension.placement=std::array{draft.find_point(anchors[i])->x*.5,-8.};
            draft.dimensions.push_back(std::move(dimension));
        }
    } else for(auto& dimension:draft.dimensions)
        if(dimension.id==draft.id+":position:first"||dimension.id==draft.id+":position:last") {
            dimension.first_point_id="sketch_origin";
            dimension.value=draft.find_point(dimension.second_point_id)->x;
            dimension.solution_side=std::signbit(dimension.value)?-1:1;
        }
    const auto status=draft.solve().status;
    if(status==sketcher::SolveStatus::Conflicting||status==sketcher::SolveStatus::Invalid)
        throw std::invalid_argument("The profile dimensions conflict with the edge midpoint attachment.");
    sketch=std::move(draft);
}
void restore_sheet_endpoint_profile(sketcher::Sketch& sketch,bool flat,bool preserve_geometry) {
    auto draft=sketch;
    if(flat) {
        std::array<std::string,2> points;
        for(std::size_t i=0;i<2;++i) {
            const auto id=draft.id+(i?":midpoint:last":":midpoint:first");
            const auto dimension=std::ranges::find(draft.dimensions,id,&sketcher::SketchDimension::id);
            if(dimension==draft.dimensions.end())return;
            points[i]=dimension->second_point_id;
        }
        std::array<std::string,2> supports{draft.id+":flat-attachment:first",draft.id+":flat-attachment:last"};
        const auto coordinate=[&](const auto& id) {
            const auto ref=std::ranges::find(draft.external_references,id,&sketcher::SketchExternalReference::id);
            if(ref==draft.external_references.end()||ref->cached_points.size()!=1)
                throw std::invalid_argument("Incomplete Flat sheet attachment.");
            return ref->cached_points.front()[0];
        };
        if(coordinate(supports[1])<coordinate(supports[0]))std::swap(supports[0],supports[1]);
        std::erase_if(draft.dimensions,[&](const auto& d) {
            return d.id==draft.id+":midpoint:first"||d.id==draft.id+":midpoint:last";
        });
        std::erase_if(draft.constraints,[&](const auto& c) {
            return c.id==draft.id+":midpoint:axis:first"||c.id==draft.id+":midpoint:axis:last";
        });
        for(std::size_t i=0;i<2;++i)
            static_cast<void>(draft.add_point_reference_constraint(points[i],supports[i]));
    } else for(auto& dimension:draft.dimensions)
        if(dimension.id==draft.id+":position:first"||dimension.id==draft.id+":position:last") {
            const bool last=dimension.id.ends_with(":last");
            dimension.first_point_id=draft.id+(last?":attachment:last":":attachment:first");
            dimension.value=std::copysign(0.,last?-1.:1.);
            dimension.solution_side=last?-1:1;
            if(preserve_geometry) {
                const auto reference=std::ranges::find(draft.external_references,dimension.first_point_id,&sketcher::SketchExternalReference::id);
                const auto* point=draft.find_point(dimension.second_point_id);
                if(reference==draft.external_references.end()||reference->cached_points.size()!=1||!point)
                    throw std::invalid_argument("Incomplete Bend sheet attachment.");
                dimension.value=point->x-reference->cached_points.front()[0];
                dimension.solution_side=std::signbit(dimension.value)?-1:1;
            }
        }
    sketch=std::move(draft);
}
std::optional<double> bend_attachment_profile_direction(
        const std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto matches=[](const auto& actual,const auto& reference) {
        return actual.owner_id==reference.owner_id && actual.semantic_key==reference.semantic_key &&
            actual.instance_path==reference.instance_path;
    };
    const ConstructionReference* edge_reference=nullptr;
    for(const auto& reference:references) {
        if(!reference.orientation_drives_rotation)continue;
        if(reference.orientation_role=="front"||reference.orientation_role=="direction") {
            edge_reference=&reference;break;
        }
    }
    if(!edge_reference)return std::nullopt;
    const auto* edge=current_sheet_attachment_edge(references,geometry);
    if(!edge||edge->points.size()<2)return std::nullopt;
    const auto first=edge->points.front();
    auto along=add(edge->points.back(),scale(first,-1));
    const double length=std::sqrt(dot(along,along));
    if(length<1e-7)return std::nullopt;
    along=scale(along,1/length);
    const auto straight=[&](const auto& points) {
        return std::ranges::all_of(points,[&](V p) {
            const auto deviation=cross(add(p,scale(first,-1)),along);
            return dot(deviation,deviation)<1e-14;
        });
    };
    if(!straight(edge->points)||(edge->exact_spline&&!straight(edge->exact_spline->poles)))return std::nullopt;
    if(edge_reference->flip)along=scale(along,-1);
    Placement resolved;resolved.references=references;
    if(!resolve_placement(resolved,geometry))return std::nullopt;
    const V rotation{resolved.rotation_x,resolved.rotation_y,resolved.rotation_z};
    const auto frame_along=construction_direction_from_local_axis("y",rotation);
    const auto frame_normal=construction_direction_from_local_axis("z",rotation);
    if(std::abs(dot(frame_along,along))<1-1e-7)return std::nullopt;
    for(const auto& reference:references) {
        if(!reference.orientation_drives_rotation ||
            (reference.orientation_role!="top"&&reference.orientation_role!="bottom"))continue;
        if(matches(*edge_reference,reference))continue; // Mirrored FRONT row.
        V normal{};double area=0;
        std::vector<V> vertices;
        for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
            if(!matches(geometry.triangle_references[i],reference))continue;
            if(3*i+2>=geometry.triangles.size())return std::nullopt;
            const auto ai=geometry.triangles[3*i],bi=geometry.triangles[3*i+1],ci=geometry.triangles[3*i+2];
            if(ai>=geometry.vertices.size()||bi>=geometry.vertices.size()||ci>=geometry.vertices.size())return std::nullopt;
            const V a=geometry.vertices[ai],b=geometry.vertices[bi],c=geometry.vertices[ci];
            const auto n=cross(add(b,scale(a,-1)),add(c,scale(a,-1)));
            const double weight=std::sqrt(dot(n,n));
            if(weight<1e-14)continue;
            if(area==0)normal=scale(n,1/weight);
            vertices.insert(vertices.end(),{a,b,c});
            area+=weight;
        }
        // A different secondary direction must retain its normal placement
        // meaning; do not reinterpret a later unrelated face as the join.
        if(area==0)return std::nullopt;
        if(std::abs(dot(normal,along))>1e-7)return std::nullopt;
        if(std::ranges::any_of(vertices,[&](V p){return std::abs(dot(add(p,scale(first,-1)),normal))>1e-7;}))
            return std::nullopt;
        if(reference.flip!=(reference.orientation_role=="bottom"))normal=scale(normal,-1);
        if(std::abs(dot(frame_normal,normal))<1-1e-7)return std::nullopt;
        // The face triangle winding is not the container's resolved local +Z.
        // Sheet-state operations can legitimately reverse that winding while
        // preserving the same face identity. Select the profile sign in the
        // actual generic placement frame so +Y always enters the material.
        const auto inward=cross(frame_normal,frame_along);
        // A Boolean can merge coplanar thickness faces from several branches.
        // Such a face may cross the infinite line of a valid boundary edge;
        // its centroid and remote vertices do not describe the local material
        // side. Use only face triangles incident to the interior of this edge.
        // These are available in both full and compact dependency packets.
        const auto middle=scale(add(first,edge->points.back()),.5);
        double sign=0;
        for(std::size_t i=0;i+2<vertices.size();i+=3) {
            const auto a=vertices[i],b=vertices[i+1],c=vertices[i+2];
            const auto ab=add(b,scale(a,-1)),ac=add(c,scale(a,-1)),ap=add(middle,scale(a,-1));
            const double aa=dot(ab,ab),cc=dot(ac,ac),bc=dot(ab,ac);
            const double determinant=aa*cc-bc*bc;
            if(determinant<=0)continue;
            const double u=(dot(ap,ab)*cc-dot(ap,ac)*bc)/determinant;
            const double v=(dot(ap,ac)*aa-dot(ap,ab)*bc)/determinant;
            if(u<-1e-7||v<-1e-7||u+v>1+1e-7)continue;
            for(const auto p:{a,b,c}) {
                const double side=dot(add(p,scale(first,-1)),inward);
                if(std::abs(side)<1e-7)continue;
                const double local=side>0?1.:-1.;
                if(sign!=0&&sign!=local)return std::nullopt;
                sign=local;
            }
        }
        if(sign==0)return std::nullopt;
        return sign;
    }
    return std::nullopt;
}
std::vector<ConstructionReference> bend_sheet_references(const kernel::ViewerEdge& edge,
        const kernel::VertexReference& start) {
    if(kernel::sheet_edge_role(edge)!=kernel::SheetEdgeRole::Boundary||edge.points.size()<2||
        edge.edge_treatment_endpoint_references.size()!=2)
        throw std::invalid_argument("Bend requires a sheet boundary edge with two native endpoints.");
    const auto delta=add(edge.points.back(),scale(edge.points.front(),-1));
    const double length=std::sqrt(dot(delta,delta));
    if(length<.001)throw std::invalid_argument("Bend attachment edge is too short.");
    const auto along=scale(delta,1/length);
    for(const auto p:edge.points)if(std::sqrt(dot(cross(add(p,scale(edge.points.front(),-1)),along),
        cross(add(p,scale(edge.points.front(),-1)),along)))>1e-7)
        throw std::invalid_argument("Bend attachment requires a straight boundary edge.");
    const auto face=std::ranges::find_if(edge.edge_treatment_side_references,[](const auto& r) {
        return r.sheet_role==kernel::SheetFaceRole::ThicknessFace;
    });
    if(face==edge.edge_treatment_side_references.end())
        throw std::invalid_argument("Sheet attachment edge has no joining thickness face.");
    const auto point=start.valid()?start:edge.edge_treatment_endpoint_references.front();
    if(point!=kernel::sheet_edge_midpoint_reference(edge.reference)&&
       std::ranges::find(edge.edge_treatment_endpoint_references,point)==edge.edge_treatment_endpoint_references.end())
        throw std::invalid_argument("Bend origin must be an endpoint of its attachment edge.");
    return {{edge.reference.instance_path,edge.reference.owner_id,edge.reference.semantic_key,0,false,"front",true},
        {face->instance_path,face->owner_id,face->semantic_key,0,true,"top",true},
        {point.instance_path,point.owner_id,point.semantic_key}};
}
kernel::VertexReference current_sheet_attachment_anchor(
        const kernel::ViewerEdge& edge,const Placement& placement) {
    if(sheet_attachment_at_midpoint(placement.references))
        return kernel::sheet_edge_midpoint_reference(edge.reference);
    if(placement.references.size()<3||edge.points.size()<2||
            edge.edge_treatment_endpoint_references.size()!=2)
        throw std::invalid_argument("Bend origin must be an endpoint of its attachment edge.");
    const auto same=[](const auto& current,const auto& persisted) {
        return current.owner_id==persisted.owner_id&&
            current.semantic_key==persisted.semantic_key&&
            current.instance_path==persisted.instance_path;
    };
    for(const auto& persisted:placement.references) {
        if(same(edge.edge_treatment_endpoint_references[0],persisted))
            return edge.edge_treatment_endpoint_references[0];
        if(same(edge.edge_treatment_endpoint_references[1],persisted))
            return edge.edge_treatment_endpoint_references[1];
    }
    const kernel::Vec3 resolved{placement.x,placement.y,placement.z};
    const auto distance_squared=[&](const auto& point) {
        const auto delta=add(point,scale(resolved,-1));
        return dot(delta,delta);
    };
    const double first=distance_squared(edge.points.front());
    const double last=distance_squared(edge.points.back());
    const auto edge_delta=add(edge.points.back(),scale(edge.points.front(),-1));
    const double edge_length_squared=dot(edge_delta,edge_delta);
    if(std::abs(first-last)<=1e-12*std::max(1.,edge_length_squared))
        throw std::invalid_argument("Bend origin must be an endpoint of its attachment edge.");
    return edge.edge_treatment_endpoint_references[last<first?1:0];
}
const kernel::ViewerEdge* current_sheet_attachment_edge(
        const std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto source=std::ranges::find_if(references,[](const auto& reference) {
        return reference.orientation_drives_rotation&&
            (reference.orientation_role=="front"||
             reference.orientation_role=="direction");
    });
    if(source==references.end())return nullptr;
    const auto matches=[&](const kernel::ViewerEdge& edge) {
        return edge.reference.owner_id==source->owner_id&&
            edge.reference.semantic_key==source->semantic_key&&
            edge.reference.instance_path==source->instance_path;
    };
    const auto complete=[](const kernel::ViewerEdge& edge) {
        return edge.points.size()>=2&&
            edge.edge_treatment_endpoint_references.size()==2;
    };
    for(const auto& anchor:references) {
        const auto owns_anchor=[&](const kernel::ViewerEdge& edge) {
            return matches(edge)&&complete(edge)&&
                std::ranges::any_of(edge.edge_treatment_endpoint_references,
                    [&](const auto& endpoint) {
                        return endpoint.owner_id==anchor.owner_id&&
                            endpoint.semantic_key==anchor.semantic_key&&
                            endpoint.instance_path==anchor.instance_path;
                    });
        };
        if(const auto found=std::ranges::find_if(geometry.edges,owns_anchor);
                found!=geometry.edges.end())return &*found;
    }
    if(const auto found=std::ranges::find_if(geometry.edges,
            [&](const auto& edge){return matches(edge)&&complete(edge);});
            found!=geometry.edges.end())return &*found;
    const auto found=std::ranges::find_if(geometry.edges,matches);
    return found==geometry.edges.end()?nullptr:&*found;
}
void update_bend_sheet_profile(HistoryContainer& feature,sketcher::Sketch& sketch,
        const kernel::ViewerReferenceGeometry& geometry,const std::string& document_id) {
    if(!feature.bend.sheet_attachment)return;
    update_sheet_edge_profile(feature.placement,feature.bend.thickness,sketch,geometry,document_id);
}
void update_sheet_edge_profile(const Placement& placement,double& thickness,sketcher::Sketch& sketch,
        const kernel::ViewerReferenceGeometry& geometry,const std::string& document_id,
        bool retain_midpoint_endpoints) {
    if(placement.references.size()<3||std::ranges::count_if(sketch.segments,[](const auto& s){return !s.construction;})!=1)
        throw std::invalid_argument("Incomplete Bend sheet attachment.");
    const auto source=std::ranges::find_if(placement.references,
        [](const auto& reference) {
            return reference.orientation_drives_rotation&&
                (reference.orientation_role=="front"||
                 reference.orientation_role=="direction");
        });
    const auto face=std::ranges::find_if(placement.references,
        [](const auto& reference) {
            return reference.orientation_drives_rotation&&
                (reference.orientation_role=="top"||
                 reference.orientation_role=="bottom");
        });
    if(source==placement.references.end()||face==placement.references.end())
        throw std::invalid_argument("Incomplete Bend sheet attachment.");
    if(!bend_attachment_profile_direction(placement.references,geometry))
        throw std::invalid_argument("Bend requires a straight boundary with a planar joining face.");
    const auto* edge=current_sheet_attachment_edge(placement.references,geometry);
    if(!edge)throw std::invalid_argument("Missing Bend sheet edge.");
    thickness=edge->edge_treatment_side_references.front().sheet_thickness;
    const auto expected=bend_sheet_references(*edge,
        current_sheet_attachment_anchor(*edge,placement));
    if(face->owner_id!=expected[1].owner_id||face->semantic_key!=expected[1].semantic_key||
        face->instance_path!=expected[1].instance_path||face->offset!=0||face->flip||source->flip)
        throw std::invalid_argument("The Bend joining face and direction are derived from its sheet edge.");
    if(sketch.plane_offset!=0)throw std::invalid_argument("Bend does not support an offset profile plane.");
    // The edge supplies the frame and inherited thickness. The section's own
    // origin dimensions supply its width; changing the source edge length
    // must not replace them by offsets from its endpoints.
    const bool midpoint=sheet_attachment_at_midpoint(placement.references);
    if(midpoint&&!retain_midpoint_endpoints)return;
    struct Endpoint {double first;kernel::VertexReference second;kernel::Vec3 position;};
    std::array<Endpoint,2> ends;
    for(std::size_t i=0;i<2;++i) {
        const auto& reference=edge->edge_treatment_endpoint_references[i];
        // Endpoint identities and positions are an explicit ViewerEdge
        // contract. Compact reference packets may omit the separate point
        // markers, so the attachment must consume its native edge directly.
        const auto local=add(i?edge->points.back():edge->points.front(),scale(sketch.resolved_origin,-1));
        if(std::abs(dot(local,sketch.resolved_y_axis))>1e-6||std::abs(dot(local,sketch.resolved_normal))>1e-6)
            throw std::invalid_argument("Bend profile does not lie on its attachment edge.");
        ends[i]={dot(local,sketch.resolved_x_axis),reference,
            i?edge->points.back():edge->points.front()};
    }
    if(ends[1].first<ends[0].first)std::swap(ends[0],ends[1]);
    const auto segment=*std::ranges::find_if(sketch.segments,[](const auto& s){return !s.construction;});
    // Offset identities follow source-point ancestry across the sheet thickness.
    // They must not follow the incidental tangent direction of a picked edge.
    const auto parent=[](const std::string& key) {
        if(key.starts_with("start:"))return key.substr(6);
        if(key.starts_with("end:"))return key.substr(4);
        if(key.starts_with("sweep:vertex:")) {
            const auto from=key.rfind(":from:");
            if(from!=std::string::npos) {
                const auto colon=key.find(':',from+6);
                if(colon!=std::string::npos) {
                    const auto length=key.substr(from+6,colon-from-6);
                    if(!length.empty()&&std::ranges::all_of(length,[](char c){return c>='0'&&c<='9';})&&
                        std::stoull(length)==key.size()-colon-1)return key.substr(colon+1);
                }
            }
        }
        return key;
    };
    const auto old_first=std::ranges::find(sketch.external_references,sketch.id+":attachment:first",&sketcher::SketchExternalReference::id);
    const auto old_last=std::ranges::find(sketch.external_references,sketch.id+":attachment:last",&sketcher::SketchExternalReference::id);
    const auto related=[&](const auto& old,const auto& point) {
        return old!=sketch.external_references.end()&&old->source_owner_id==point.owner_id&&
            old->source_instance_path==point.instance_path&&parent(old->source_semantic_key)==parent(point.semantic_key);
    };
    bool reversed=related(old_first,ends[1].second)||related(old_last,ends[0].second);
    if(!reversed&&!related(old_first,ends[0].second)&&!related(old_last,ends[1].second)&&
        old_first!=sketch.external_references.end()&&old_last!=sketch.external_references.end()) {
        const auto old_point=[&](const auto& reference) {
            return std::ranges::find_if(geometry.points,[&](const auto& point) {
                return point.reference.owner_id==reference->source_owner_id&&point.reference.semantic_key==reference->source_semantic_key&&
                    point.reference.instance_path==reference->source_instance_path;
            });
        };
        const auto a=old_point(old_first),b=old_point(old_last);
        if(a!=geometry.points.end()&&b!=geometry.points.end()) {
            const auto direction=add(b->position,scale(a->position,-1));
            reversed=dot(direction,sketch.resolved_x_axis)<0;
        }
    }
    for(std::size_t i=0;i<2;++i) {
        const auto end_index=reversed?1-i:i;
        const auto& end=ends[end_index];
        const auto suffix=i?":last":":first";
        const auto reference_id=sketch.id+":attachment"+suffix;
        auto existing=std::ranges::find(sketch.external_references,reference_id,&sketcher::SketchExternalReference::id);
        const bool fresh=existing==sketch.external_references.end();
        if(fresh) {sketch.external_references.push_back({});existing=std::prev(sketch.external_references.end());}
        auto& external=*existing;external.id=reference_id;external.kind=sketcher::ExternalReferenceKind::Point;
        external.source_document_id=document_id;external.source_owner_id=end.second.owner_id;
        external.source_semantic_key=end.second.semantic_key;external.source_instance_path=end.second.instance_path;
        // The exact edge endpoints remain available when the reference packet
        // omits separate point markers. Keep the position with its identity
        // through endpoint ordering instead of dereferencing a missing marker.
        external.cached_points={sketch.local_point(end.position)};external.broken=false;
        if(midpoint)continue;
        const auto dimension=std::ranges::find(sketch.dimensions,sketch.id+":position"+suffix,&sketcher::SketchDimension::id);
        if(dimension==sketch.dimensions.end())throw std::invalid_argument("Missing Bend endpoint offset dimension.");
        dimension->first_point_id=reference_id;
        const auto target=dimension->second_point_id;
        const auto old_end_index=target==segment.first_point_id?0u:1u;
        if(fresh)dimension->value=std::copysign(0.0,end_index?-1.:1.);
        else if(old_end_index!=end_index)dimension->value=-dimension->value;
        dimension->solution_side=std::signbit(dimension->value)?-1:1;
        auto* point=sketch.find_point(target);
        point->x=end.first+dimension->value;point->y=0;
    }
    if(midpoint)return;
    auto& directed_segment=*std::ranges::find_if(sketch.segments,[](const auto& s){return !s.construction;});
    directed_segment.first_point_id=std::ranges::find(sketch.dimensions,sketch.id+(reversed?":position:last":":position:first"),&sketcher::SketchDimension::id)->second_point_id;
    directed_segment.second_point_id=std::ranges::find(sketch.dimensions,sketch.id+(reversed?":position:first":":position:last"),&sketcher::SketchDimension::id)->second_point_id;
    if(sketch.find_point(directed_segment.second_point_id)->x-sketch.find_point(directed_segment.first_point_id)->x<.001)
        throw std::invalid_argument("Bend endpoint offsets leave no profile width.");
    sketch.validate();
}
sketcher::Sketch bend_offset_dimension_display(sketcher::Sketch sketch) {
    for(auto& dimension:sketch.dimensions) {
        const bool endpoint=dimension.id==sketch.id+":position:first"||dimension.id==sketch.id+":position:last"||
            dimension.id==sketch.id+":difference:first"||dimension.id==sketch.id+":difference:last";
        if(endpoint&&dimension.placement&&std::abs((*dimension.placement)[1])==8.)
            (*dimension.placement)[1]=-8.;
    }
    return sketch;
}
void initialize_bend_start_profile(sketcher::Sketch& sketch,double width) {
    if(!std::isfinite(width)||width<.001||!sketch.points.empty()||!sketch.segments.empty())
        throw std::invalid_argument("A new Bend needs an empty start Sketch and a positive width.");
    static_cast<void>(sketch.add_segment(0,0,width,0));
    const auto segment=sketch.segments.front();
    for(bool last:{false,true}) {
        const auto& point=last?segment.second_point_id:segment.first_point_id;
        static_cast<void>(sketch.add_point_on_line_constraint(point,"sketch_axis:x"));
        auto dimension=sketch.create_point_dimension("sketch_origin",point,sketcher::DimensionKind::DistanceX);
        dimension.id=sketch.id+(last?":position:last":":position:first");
        dimension.placement=std::array{last?width*.5:-5.,last?8.:-8.};
        sketch.dimensions.push_back(std::move(dimension));
    }
    sketch.validate();
}
namespace {
const sketcher::SketchDimension* bend_width_dimension(const sketcher::Sketch& sketch,bool last) {
    const auto id=sketch.id+(last?":position:last":":position:first");
    const auto found=std::ranges::find(sketch.dimensions,id,&sketcher::SketchDimension::id);
    if(found==sketch.dimensions.end()||found->suppressed||
            found->kind!=sketcher::DimensionKind::DistanceX||
            found->first_point_id!="sketch_origin"||!found->geometry_id.empty()||
            !sketch.find_point(found->second_point_id))return nullptr;
    return &*found;
}
const sketcher::SketchConstraint* bend_width_symmetry(const sketcher::Sketch& sketch,
        const sketcher::SketchDimension& first,const sketcher::SketchDimension& last) {
    const auto found=std::ranges::find_if(sketch.constraints,[&](const auto& constraint) {
        return !constraint.suppressed&&constraint.kind==sketcher::ConstraintKind::Symmetric&&
            constraint.geometry_id=="sketch_axis:y"&&
            ((constraint.first_point_id==first.second_point_id&&constraint.second_point_id==last.second_point_id)||
             (constraint.first_point_id==last.second_point_id&&constraint.second_point_id==first.second_point_id));
    });
    return found==sketch.constraints.end()?nullptr:&*found;
}
bool valid_bend_width_interval(const sketcher::Sketch& sketch) {
    const auto* first=bend_width_dimension(sketch,false);
    const auto* last=bend_width_dimension(sketch,true);
    return first&&last&&sketch.find_point(last->second_point_id)->x-
        sketch.find_point(first->second_point_id)->x>=.001;
}
}
std::optional<BendWidthState> bend_width_state(const sketcher::Sketch& sketch) {
    const auto* first=bend_width_dimension(sketch,false);
    const auto* last=bend_width_dimension(sketch,true);
    if(!first||!last||first->second_point_id==last->second_point_id)return {};
    const bool symmetric=bend_width_symmetry(sketch,*first,*last)!=nullptr;
    return BendWidthState{{last->value,-first->value},
        {last->driving,first->driving&&!symmetric},symmetric,
        last->driving&&(symmetric?!first->driving:first->driving)};
}
bool set_bend_width(sketcher::Sketch& sketch,std::size_t side,double value) {
    const auto state=bend_width_state(sketch);
    if(!state||side>=2||!state->editable[side]||!std::isfinite(value))return false;
    auto next=sketch;
    auto dimension=*bend_width_dimension(next,side==0);
    dimension.value=side==0?value:-value;
    dimension.solution_side=std::signbit(dimension.value)?-1:1;
    try {
        next.apply_dimension(std::move(dimension));
        if(!valid_bend_width_interval(next))return false;
        next.validate();sketch=std::move(next);return true;
    } catch(const std::exception&) {return false;}
}
bool set_bend_width_symmetric(sketcher::Sketch& sketch,bool enabled) {
    const auto state=bend_width_state(sketch);
    if(!state)return false;
    if(state->symmetric==enabled)return true;
    if(!state->symmetry_editable)return false;
    auto next=sketch;
    const auto first=*bend_width_dimension(next,false),last=*bend_width_dimension(next,true);
    try {
        if(enabled) {
            // First place the dependent endpoint on the requested branch with
            // its ordinary coordinate dimension. This also validates its
            // limits/other contacts before replacing that driver by symmetry.
            auto mirrored=first;mirrored.value=-last.value;
            mirrored.solution_side=std::signbit(mirrored.value)?-1:1;
            next.apply_dimension(std::move(mirrored));
            auto& dependent=*std::ranges::find(next.dimensions,first.id,&sketcher::SketchDimension::id);
            dependent.driving=false;dependent.locked=false;
            // A reference dimension has no independent drag lock. The one
            // remaining driver protects both symmetric endpoints if either
            // independent coordinate was protected before coupling them.
            std::ranges::find(next.dimensions,last.id,&sketcher::SketchDimension::id)->locked=first.locked||last.locked;
            static_cast<void>(next.add_symmetric_constraint(last.second_point_id,first.second_point_id,"sketch_axis:y"));
        } else {
            const auto constraint=bend_width_symmetry(next,first,last)->id;
            next.remove_constraint(constraint);
            auto independent=*bend_width_dimension(next,false);
            independent.driving=true;
            independent.locked=last.locked;
            independent.value=next.find_point(independent.second_point_id)->x;
            independent.solution_side=std::signbit(independent.value)?-1:1;
            next.apply_dimension(std::move(independent));
        }
        if(!valid_bend_width_interval(next))return false;
        next.validate();sketch=std::move(next);return true;
    } catch(const std::exception&) {return false;}
}
bool preserve_sheet_revolution_anchor_geometry(sketcher::Sketch& sketch,
        const std::array<kernel::Vec3,4>& old_frame,const Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry) {
    const auto near=[](V a,V b){const auto d=add(a,scale(b,-1));return dot(d,d)<1e-14;};
    if(near(old_frame[0],sketch.resolved_origin)||!near(old_frame[1],sketch.resolved_x_axis)||
            !near(old_frame[2],sketch.resolved_y_axis)||!near(old_frame[3],sketch.resolved_normal))return false;
    const auto* edge=current_sheet_attachment_edge(placement.references,geometry);
    if(!edge||edge->edge_treatment_endpoint_references.size()!=2)return false;
    const std::array<V,3> anchors{edge->points.front(),edge->points.back(),
        scale(add(edge->points.front(),edge->points.back()),.5)};
    const auto previous=std::ranges::find_if(anchors,[&](V point){return near(old_frame[0],point);});
    const auto current=std::ranges::find_if(anchors,[&](V point){return near(sketch.resolved_origin,point);});
    if(previous==anchors.end()||current==anchors.end()||previous==current)return false;
    // Both cached source endpoints must still have their exact world positions.
    // A changed/moved source is ordinary associative placement, not rebasing.
    std::string source_document;
    for(std::size_t i=0;i<2;++i) {
        const auto& endpoint=edge->edge_treatment_endpoint_references[i];
        const auto cached=std::ranges::find_if(sketch.external_references,[&](const auto& ref){
            return (ref.id==sketch.id+":attachment:first"||ref.id==sketch.id+":attachment:last")&&
                ref.source_owner_id==endpoint.owner_id&&ref.source_semantic_key==endpoint.semantic_key&&
                ref.source_instance_path==endpoint.instance_path&&!ref.broken&&ref.cached_points.size()==1;
        });
        if(cached==sketch.external_references.end())return false;
        if(i==0)source_document=cached->source_document_id;
        else if(cached->source_document_id!=source_document)return false;
        const auto& point=cached->cached_points.front();
        const auto world=add(old_frame[0],add(scale(old_frame[1],point[0]),scale(old_frame[2],point[1])));
        if(!near(world,anchors[i]))return false;
    }
    const auto delta=add(old_frame[0],scale(sketch.resolved_origin,-1));
    const double dx=dot(delta,sketch.resolved_x_axis);
    if(std::abs(dot(delta,sketch.resolved_y_axis))>1e-7||std::abs(dot(delta,sketch.resolved_normal))>1e-7)return false;
    for(auto& point:sketch.points)point.x+=dx;
    for(auto& reference:sketch.external_references)
        for(auto& point:reference.cached_points)point[0]+=dx;
    for(auto& dimension:sketch.dimensions)if(dimension.placement)(*dimension.placement)[0]+=dx;
    const bool needs_origin=std::ranges::any_of(sketch.dimensions,[&](const auto& d){
        return d.id!=sketch.id+":position:first"&&d.id!=sketch.id+":position:last"&&
            (d.first_point_id=="sketch_origin"||d.second_point_id=="sketch_origin");
    })||std::ranges::any_of(sketch.constraints,[](const auto& c){
        return c.first_point_id=="sketch_origin"||c.second_point_id=="sketch_origin"||
            (c.kind==sketcher::ConstraintKind::PointOnLine&&c.geometry_id=="sketch_axis:y");
    });
    if(!needs_origin)return true;
    const auto endpoint=previous==anchors.begin()+2?kernel::sheet_edge_midpoint_reference(edge->reference):
        edge->edge_treatment_endpoint_references[static_cast<std::size_t>(previous-anchors.begin())];
    auto origin=std::ranges::find_if(sketch.external_references,[&](const auto& reference){
        return reference.kind==sketcher::ExternalReferenceKind::Point&&reference.source_document_id==source_document&&
            reference.source_owner_id==endpoint.owner_id&&reference.source_semantic_key==endpoint.semantic_key&&
            reference.source_instance_path==endpoint.instance_path;
    });
    if(origin==sketch.external_references.end()) {
        sketcher::SketchExternalReference reference;
        // Keep the attachment namespace so Body-local carriers publish the
        // containing Part identity, just like the two retained edge endpoints.
        reference.id=sketch.id+":attachment:anchor:"+sketcher::Sketch::create_point(0,0).id;
        reference.kind=sketcher::ExternalReferenceKind::Point;
        reference.source_document_id=source_document;reference.source_owner_id=endpoint.owner_id;
        reference.source_semantic_key=endpoint.semantic_key;reference.source_instance_path=endpoint.instance_path;
        reference.cached_points={sketch.local_point(old_frame[0])};
        sketch.external_references.push_back(std::move(reference));origin=std::prev(sketch.external_references.end());
    }
    const auto id=origin->id;
    // Authored origin-based dimensions keep their values and locks: their
    // reference remains the original physical anchor, now expressed explicitly.
    for(auto& d:sketch.dimensions)if(d.id!=sketch.id+":position:first"&&d.id!=sketch.id+":position:last") {
        if(d.first_point_id=="sketch_origin")d.first_point_id=id;
        if(d.second_point_id=="sketch_origin")d.second_point_id=id;
    }
    for(auto& c:sketch.constraints) {
        if(c.first_point_id=="sketch_origin")c.first_point_id=id;
        if(c.second_point_id=="sketch_origin")c.second_point_id=id;
        if(c.kind==sketcher::ConstraintKind::PointOnLine&&c.geometry_id=="sketch_axis:y") {
            c.kind=sketcher::ConstraintKind::Vertical;c.geometry_id.clear();c.second_point_id=id;
        }
    }
    return true;
}
void initialize_sheet_revolution(HistoryContainer& feature,sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    feature.feature_kind=FeatureKind::Revolution;feature.name="Rotační plech";
    auto& p=feature.revolution;p.sheet_metal=true;p.sketch_id=sketch.id;
    p.result_type=ProfileResultType::Thin;p.profile_source=ProfileSource::Internal;
    p.profile_plane_offset=0;p.angle_degrees=90;p.angle_reverse=90;
    p.thin_thickness=defaults.thickness_mm.value_or(1);
    sketch.owner_container_id=feature.id;sketch.name=feature.name;
    initialize_bend_start_profile(sketch,40);
    const auto axis=sketch.add_segment(40,10,0,10,1e-6,true);
    sketch.set_segment_centerline(axis,true);p.axis_segment_id=axis;
}
void validate_sheet_revolution(const HistoryContainer& feature,const sketcher::Sketch& sketch) {
    const auto& p=feature.revolution;if(!p.sheet_metal)return;
    if(feature.combine_mode!=CombineMode::Add||p.result_type!=ProfileResultType::Thin||
        p.profile_source!=ProfileSource::Internal||p.profile_plane_offset!=0||sketch.plane_offset!=0)
        throw std::invalid_argument("Sheet Revolution requires an additive owned thin profile without plane offset.");
    const auto unsupported=[](const auto& curves){return std::ranges::any_of(curves,[](const auto& c){return !c.construction;});};
    if(std::ranges::count_if(sketch.segments,[](const auto& s){return !s.construction;})!=1||
        unsupported(sketch.arcs)||unsupported(sketch.circles)||unsupported(sketch.ellipses)||
        unsupported(sketch.elliptical_arcs)||unsupported(sketch.bsplines)||!sketch.texts.empty())
        throw std::invalid_argument("Sheet Revolution requires one profile segment and a construction centerline.");
    const auto axis=std::ranges::find(sketch.segments,p.axis_segment_id,&sketcher::SketchSegment::id);
    if(axis==sketch.segments.end()||!axis->construction||!axis->centerline)
        throw std::invalid_argument("Sheet Revolution axis must be an oriented construction centerline.");
    const auto& profile=*std::ranges::find_if(sketch.segments,[](const auto& s){return !s.construction;});
    const auto* a=sketch.find_point(axis->first_point_id);const auto* b=sketch.find_point(axis->second_point_id);
    const auto* c=sketch.find_point(profile.first_point_id);const auto* d=sketch.find_point(profile.second_point_id);
    const double axis_length=std::hypot(b->x-a->x,b->y-a->y),length=std::hypot(d->x-c->x,d->y-c->y);
    if(axis_length<.001||length<.001||!std::isfinite(p.thin_thickness)||p.thin_thickness<=0)
        throw std::invalid_argument("Sheet Revolution profile, axis and thickness must be positive.");
    const double first=p.thin_mode==ThinMode::OneSide?0:p.thin_mode==ThinMode::OtherSide?-p.thin_thickness:-p.thin_thickness/2;
    const double second=first+p.thin_thickness;double sign=0;
    for(const auto* point:{c,d})for(double offset:{first,second}) {
        const double x=point->x-(d->y-c->y)/length*offset,y=point->y+(d->x-c->x)/length*offset;
        const double side=((b->x-a->x)*(y-a->y)-(b->y-a->y)*(x-a->x))/axis_length;
        if(std::abs(side)<1e-7||(sign!=0&&sign*side<0))
            throw std::invalid_argument("Sheet Revolution thickness must stay on one side of its axis.");
        sign=side;
    }
}
void orient_bend_start_toward_edge(sketcher::Sketch& sketch,const Placement& placement,
        const kernel::ViewerReferenceGeometry& geometry) {
    if(!sketch.plane_auto||!bend_attachment_profile_direction(placement.references,geometry))return;
    auto first_dimension=std::ranges::find(sketch.dimensions,sketch.id+":position:first",&sketcher::SketchDimension::id);
    auto last_dimension=std::ranges::find(sketch.dimensions,sketch.id+":position:last",&sketcher::SketchDimension::id);
    if(first_dimension==sketch.dimensions.end()||last_dimension==sketch.dimensions.end()||sketch.segments.size()!=1)return;
    auto* first=sketch.find_point(sketch.segments.front().first_point_id);
    auto* last=sketch.find_point(sketch.segments.front().second_point_id);
    if(!first||!last)return;
    const double width=last->x-first->x;if(width<.001)return;
    PartDocument carrier;auto feature=PartDocument::create_sketch_container();
    feature.id=sketch.owner_container_id;feature.feature_kind=FeatureKind::Bend;
    feature.bend.sketch_id=sketch.id;feature.placement=placement;
    carrier.history={feature};carrier.sketches={sketch};carrier.resolve_constructions(geometry);
    if(!carrier.history.front().placement.reference_valid)return;
    const auto& resolved=carrier.sketches.front();
    const auto front=std::ranges::find_if(placement.references,[](const auto& r) {
        return r.orientation_drives_rotation&&(r.orientation_role=="front"||r.orientation_role=="direction");
    });
    if(front==placement.references.end())return;
    const auto edge=std::ranges::find_if(geometry.edges,[&](const auto& e) {
        return e.reference.owner_id==front->owner_id&&e.reference.semantic_key==front->semantic_key&&e.reference.instance_path==front->instance_path;
    });
    if(edge==geometry.edges.end()||edge->points.empty())return;
    const auto middle=scale(add(edge->points.front(),edge->points.back()),.5);
    const bool reverse=dot(add(middle,scale(resolved.resolved_origin,-1)),resolved.resolved_x_axis)<-1e-7;
    first->x=reverse?-width:0;last->x=reverse?0:width;
    first_dimension->value=first->x;
    last_dimension->value=last->x;
}
BendParameters resolved_bend_parameters(const HistoryContainer& feature,const SheetMetalDefaults& defaults) {
    auto p=feature.bend;
    if(p.conversion_base_extensions&&std::ranges::any_of(*p.conversion_base_extensions,
            [](double value){return !std::isfinite(value);}))
        throw std::invalid_argument("Bend extension must be finite.");
    if(!p.thickness_override&&!p.sheet_attachment)p.thickness=defaults.thickness_mm.value_or(1.0);
    if(!p.k_factor_override)p.k_factor=defaults.k_factor;
    if(p.radius_follows_thickness)p.radius=p.thickness;
    validate_sheet_metal_defaults({p.thickness,p.k_factor});
    validate_bending_assignment(p.tooling,p.thickness,p.radius,p.k_factor,p.angle_degrees);
    if(!std::isfinite(p.radius)||p.radius<0||p.radius>1000000)
        throw std::invalid_argument("Bend inner radius must be between 0 and 1000000 mm.");
    if(!std::isfinite(p.angle_degrees)||p.angle_degrees<0||p.angle_degrees>180)
        throw std::invalid_argument("Bend angle must be between 0 and 180 degrees.");
    for(const double value:p.corner)if(!std::isfinite(value)||value<0||value>1)
        throw std::invalid_argument("Corner closure must be between 0 and 1.");
    if((p.corner[0]||p.corner[1])&&p.radius<=0)
        throw std::invalid_argument("Corner closure requires a positive inner radius.");
    if((p.corner[0]||p.corner[1])&&(p.angle_degrees<=0||p.angle_degrees>=180))
        throw std::invalid_argument("Corner closure requires an angle between 0 and 180 degrees.");
    // Validate stored overrides as well, even while their controls are disabled.
    validate_sheet_metal_defaults({feature.bend.thickness,feature.bend.k_factor});
    return p;
}
void prepare_bend_sketches(HistoryContainer& feature,const sketcher::Sketch& start,const SheetMetalDefaults& defaults) {
    const auto p=resolved_bend_parameters(feature,defaults);const auto f=frame(feature,start);
    auto& data=feature.bend.auxiliary_sketches;
    auto path=data[0].empty()?sketcher::Sketch::create_default():sketcher::Sketch::from_serialized(data[0]);
    path.owner_container_id=feature.id;path.name="Trajektorie ohybu";
    path.plane_reference_owner_id=feature.id+":bend:path";path.plane_offset=0;
    path.resolved_origin=f.anchor;path.resolved_x_axis=f.normal;path.resolved_y_axis=f.inward;path.resolved_normal=scale(f.along,-1);
    // A zero angle contributes no material. Keep the last non-degenerate path
    // and its IDs; the property angle restores it without inventing new curves.
    const double angle=p.angle_degrees>0?p.angle_degrees:90.;
    if(data[0].empty()) {
        const double a=angle*std::numbers::pi/180,r=p.radius+p.thickness;
        static_cast<void>(path.add_arc(0,r,0,0,r*std::sin(a),r*(1-std::cos(a))));
        const auto arc=path.arcs.front();path.find_point(arc.start_point_id)->fixed=true;
        static_cast<void>(path.add_point_on_line_constraint(arc.center_point_id,"sketch_axis:y"));
        auto radius=path.create_arc_radius_dimension(arc.id);radius.id=path.id+":radius";radius.placement=std::array{r*.5,r*.5};
        auto turn=path.create_three_point_angle_dimension(arc.start_point_id,arc.center_point_id,arc.end_point_id);
        turn.id=path.id+":angle";turn.placement=std::array{r*1.3,r*.8};
        path.dimensions={std::move(radius),std::move(turn)};
    }
    if(path.arcs.size()!=1||path.arcs.front().construction||
        std::ranges::any_of(path.segments,[](const auto& line){return !line.construction;})||
        !path.circles.empty()||!path.ellipses.empty()||!path.elliptical_arcs.empty()||!path.bsplines.empty()||!path.texts.empty())
        throw std::invalid_argument("Bend path requires one circular arc.");
    if(p.angle_degrees>0) {
        auto& arc=path.arcs.front();const double a=p.angle_degrees*std::numbers::pi/180,r=p.radius+p.thickness;
        arc.radius=r;arc.start_angle=-std::numbers::pi/2;arc.end_angle=arc.start_angle+a;
        auto* center=path.find_point(arc.center_point_id);auto* first=path.find_point(arc.start_point_id);auto* last=path.find_point(arc.end_point_id);
        if(!center||!first||!last)throw std::invalid_argument("Bend path endpoint is missing.");
        center->x=0;center->y=r;first->x=0;first->y=0;last->x=r*std::sin(a);last->y=r*(1-std::cos(a));
        for(auto& d:path.dimensions) {
            if(d.id==path.id+":radius"){d.value=r;d.locked=p.radius_follows_thickness||feature.value_locks.contains("radius");}
            if(d.id==path.id+":angle"){d.value=p.angle_degrees;d.locked=feature.value_locks.contains("angle");}
        }
    }
    path.validate();data[0]=path.serialized();
    auto end=data[1].empty()?sketcher::Sketch::create_default():sketcher::Sketch::from_serialized(data[1]);
    end.owner_container_id=feature.id;end.name="Koncový profil ohybu";
    end.plane_reference_owner_id=feature.id+":bend:end";end.plane_offset=0;
    const double a=p.angle_degrees*std::numbers::pi/180;
    end.resolved_origin=path_point(f,p,1);end.resolved_x_axis=f.along;
    end.resolved_y_axis=add(scale(f.inward,std::cos(a)),scale(f.normal,-std::sin(a)));
    end.resolved_normal=cross(end.resolved_x_axis,end.resolved_y_axis);
    if(data[1].empty()) {
        for(bool last:{false,true}) {
            const double x=f.first_coordinate+(last?f.width:0);
            auto reference=sketcher::Sketch::create_point(x,0),point=sketcher::Sketch::create_point(x,0);
            reference.fixed=true;reference.construction=true;
            reference.id=end.id+(last?":reference:last":":reference:first");
            point.id=end.id+(last?":endpoint:last":":endpoint:first");
            end.points.push_back(reference);end.points.push_back(point);
            static_cast<void>(end.add_point_on_line_constraint(point.id,"sketch_axis:x"));
            auto dimension=end.create_point_dimension(reference.id,point.id,sketcher::DimensionKind::DistanceX);
            dimension.id=end.id+(last?":difference:last":":difference:first");dimension.solution_side=last?1:-1;
            dimension.placement=std::array{x,last?8.:-8.};end.dimensions.push_back(std::move(dimension));
        }
        end.segments.push_back(sketcher::Sketch::create_segment(end.id+":endpoint:first",end.id+":endpoint:last"));
        end.segments.push_back(sketcher::Sketch::create_segment(end.id+":reference:first",end.id+":reference:last",true));
    }
    const bool target_driven_reference=
        !feature.sheet_profile_binding.parent_id.empty()&&!data[1].empty();
    bool constraint_driven_end=!end.external_references.empty()||
        end.constraints.size()!=2||end.dimensions.size()!=2||
        !std::ranges::all_of(end.constraints,[&](const auto& c) {
            return !c.suppressed&&c.kind==sketcher::ConstraintKind::PointOnLine&&
                c.geometry_id=="sketch_axis:x"&&
                (c.first_point_id==end.id+":endpoint:first"||
                 c.first_point_id==end.id+":endpoint:last");
        });
    for(bool last:{false,true}) {
        const double start_x=f.first_coordinate+(last?f.width:0);
        const auto* d=find_difference(end,last);
        auto* reference=end.find_point(end.id+(last?":reference:last":":reference:first"));
        auto* point=end.find_point(end.id+(last?":endpoint:last":":endpoint:first"));
        if(!reference||!point)throw std::invalid_argument("Bend end profile endpoint is missing.");
        if(p.conversion_base_extensions)
            reference->x=start_x+(*p.conversion_base_extensions)[last?1:0]*(last?1:-1);
        else if(!target_driven_reference)reference->x=start_x;
        reference->y=0;reference->fixed=true;reference->construction=true;
        if(d&&d->driving&&!d->suppressed)point->x=reference->x+d->value*d->solution_side;
        else constraint_driven_end=true;
        point->y=0;
    }
    // The generated difference dimension is an initial editing aid, not a
    // required topology identity. A user may replace it with ordinary native
    // constraints (including C on a read-only intersection reference).
    if(constraint_driven_end) {
        const auto status=end.solve().status;
        if(status==sketcher::SolveStatus::Conflicting||status==sketcher::SolveStatus::Invalid)
            throw std::invalid_argument("Bend end profile constraints cannot be solved.");
    }
    for(const auto& segment:end.segments)if(!segment.construction)
        for(const auto& id:{segment.first_point_id,segment.second_point_id}) {
            const auto* point=end.find_point(id);
            if(!point||std::abs(point->y)>1e-5)
                throw std::invalid_argument("Bend end profile cannot rotate independently of the trajectory.");
        }
    end.validate();data[1]=end.serialized();
    static_cast<void>(end_profile_interval(feature));
}
std::array<double,2> bend_profile_extensions(const HistoryContainer& feature) {
    auto end=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[1]);
    const auto value=[&](bool last) {
        const auto effective=[&](double delta) {
            const double base=feature.bend.conversion_base_extensions?
                (*feature.bend.conversion_base_extensions)[last?1:0]:0.;
            return base==0.?delta:base+delta;
        };
        if(const auto* d=find_difference(end,last);d&&d->driving&&!d->suppressed)
            return effective(extension(*d,last));
        const auto* point=end.find_point(end.id+(last?":endpoint:last":":endpoint:first"));
        const auto* reference=end.find_point(end.id+(last?":reference:last":":reference:first"));
        if(!point||!reference)throw std::invalid_argument("Bend end profile endpoint is missing.");
        return effective((point->x-reference->x)*(last?1:-1));
    };
    return {value(false),value(true)};
}
void set_bend_profile_extensions(HistoryContainer& feature,double first,double last) {
    auto end=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[1]);
    for(bool side:{false,true}) {
        double v=side?last:first;if(!std::isfinite(v))throw std::invalid_argument("Bend extension must be finite.");
        if(feature.bend.conversion_base_extensions) {
            const double base=(*feature.bend.conversion_base_extensions)[side?1:0];
            if(base!=0.)v-=base;
        }
        auto& d=difference(end,side);d.value=std::abs(v);d.solution_side=(side?1:-1)*(std::signbit(v)?-1:1);
    }
    feature.bend.auxiliary_sketches[1]=end.serialized();
}
void rebase_bend_profile_extensions(HistoryContainer& feature,const sketcher::Sketch& start,
        std::optional<std::array<double,2>> base,const SheetMetalDefaults& defaults) {
    auto next=feature;
    prepare_bend_sketches(next,start,defaults);
    const auto effective=bend_profile_extensions(next);
    auto end=sketcher::Sketch::from_serialized(next.bend.auxiliary_sketches[1]);
    next.bend.conversion_base_extensions=base;
    for(bool last:{false,true})if(auto* dimension=find_difference(end,last);
            dimension&&dimension->driving&&!dimension->suppressed) {
        double delta=effective[last?1:0];
        if(base&&(*base)[last?1:0]!=0.)delta-=(*base)[last?1:0];
        dimension->value=std::abs(delta);
        dimension->solution_side=(last?1:-1)*(std::signbit(delta)?-1:1);
    }
    next.bend.auxiliary_sketches[1]=end.serialized();
    prepare_bend_sketches(next,start,defaults);
    feature=std::move(next);
}
std::array<double,2> bend_end_profile_interval(const HistoryContainer& feature) {
    return end_profile_interval(feature);
}
void set_bend_end_profile_reference_interval(HistoryContainer& feature,
        double first,double last) {
    if(!std::isfinite(first)||!std::isfinite(last)||last-first<.001)
        throw std::invalid_argument(
            "Bend end reference width must be at least 0.001 mm.");
    auto end=sketcher::Sketch::from_serialized(
        feature.bend.auxiliary_sketches[1]);
    for(bool side:{false,true}) {
        auto* reference=end.find_point(end.id+
            (side?":reference:last":":reference:first"));
        auto* point=end.find_point(end.id+
            (side?":endpoint:last":":endpoint:first"));
        if(!reference||!point)
            throw std::invalid_argument("Bend end profile endpoint is missing.");
        reference->x=side?last:first;reference->y=0;
        if(const auto* delta=find_difference(end,side);delta&&delta->driving&&!delta->suppressed)
            point->x=reference->x+delta->value*delta->solution_side;
        point->y=0;
    }
    end.validate();feature.bend.auxiliary_sketches[1]=end.serialized();
    static_cast<void>(end_profile_interval(feature));
}
void accept_bend_sketch(HistoryContainer& feature,const sketcher::Sketch& start,std::size_t stage,
    sketcher::Sketch edited,const SheetMetalDefaults& defaults) {
    if(stage>=2)throw std::invalid_argument("Unknown Bend Sketch.");
    const auto before=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[stage]);
    if(edited.id!=before.id||edited.owner_container_id!=feature.id)throw std::invalid_argument("Bend Sketch identity changed.");
    edited.validate();auto next=feature;
    if(stage==0) {
        if(edited.arcs.size()!=1)throw std::invalid_argument("Bend path requires one circular arc.");
        const auto& arc=edited.arcs.front();const auto p=resolved_bend_parameters(feature,defaults);
        if(arc.id!=before.arcs.front().id||arc.center_point_id!=before.arcs.front().center_point_id||
            arc.start_point_id!=before.arcs.front().start_point_id||arc.end_point_id!=before.arcs.front().end_point_id)
            throw std::invalid_argument("Bend path must preserve its arc and endpoint identities.");
        const auto* center=edited.find_point(arc.center_point_id);const auto* first=edited.find_point(arc.start_point_id);
        if(!center||!first||std::abs(center->x)>1e-5||std::abs(center->y-arc.radius)>1e-5||
            std::hypot(first->x,first->y)>1e-5||std::abs(arc.start_angle+std::numbers::pi/2)>1e-5)
            throw std::invalid_argument("Bend path must start at its origin and follow its prepared direction.");
        for(const auto& role:{":radius",":angle"})
            if(std::ranges::find(edited.dimensions,edited.id+role,&sketcher::SketchDimension::id)==edited.dimensions.end())
                throw std::invalid_argument("Bend path driving dimension is missing.");
        if((p.radius_follows_thickness||feature.value_locks.contains("radius"))&&std::abs(arc.radius-p.radius-p.thickness)>1e-6)
            throw std::invalid_argument("Radius is locked or linked to thickness.");
        if(feature.value_locks.contains("angle")&&std::abs((arc.end_angle-arc.start_angle)*180/std::numbers::pi-p.angle_degrees)>1e-6)
            throw std::invalid_argument("Bend angle is locked.");
        next.bend.radius=arc.radius-p.thickness;
        next.bend.angle_degrees=(arc.end_angle-arc.start_angle)*180/std::numbers::pi;
        if(std::abs(next.bend.radius-p.radius)<1e-9)next.bend.radius=p.radius;
        if(std::abs(next.bend.angle_degrees-p.angle_degrees)<1e-9)next.bend.angle_degrees=p.angle_degrees;
    } else {
        if(std::ranges::count_if(edited.segments,[](const auto& s){return !s.construction;})!=1||
            !edited.arcs.empty()||!edited.circles.empty()||!edited.bsplines.empty()||!edited.ellipses.empty()||!edited.elliptical_arcs.empty())
            throw std::invalid_argument("Bend end profile requires one straight segment.");
        const auto& segment=*std::ranges::find_if(edited.segments,[](const auto& s){return !s.construction;});
        const auto previous=std::ranges::find_if(before.segments,[](const auto& s){return !s.construction;});
        if((previous!=before.segments.end()&&segment.id!=previous->id)||
                segment.first_point_id!=edited.id+":endpoint:first"||
                segment.second_point_id!=edited.id+":endpoint:last")
            throw std::invalid_argument("Bend end profile must preserve its segment and endpoint identities.");
        for(const auto& id:{segment.first_point_id,segment.second_point_id}) {
            const auto* point=edited.find_point(id);
            if(!point||std::abs(point->y)>1e-5)
                throw std::invalid_argument("Bend end profile cannot rotate independently of the trajectory.");
        }
    }
    next.bend.auxiliary_sketches[stage]=edited.serialized();prepare_bend_sketches(next,start,defaults);
    feature=std::move(next);
}
kernel::FeatureGroupRequest bend_request(const HistoryContainer& input,const sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    auto feature=input;prepare_bend_sketches(feature,sketch,defaults);
    const auto p=resolved_bend_parameters(feature,defaults);const auto f=frame(feature,sketch);
    kernel::FeatureGroupRequest group;
    const auto axis_start=add(f.first,scale(f.inward,p.radius+p.thickness));
    group.axes.push_back({add(axis_start,scale(f.along,f.width*.5)),f.along,f.width+2,
        {feature.id,child(feature,"axis",f.segment),{}},"Osa rotace ohybu"});
    if(p.angle_degrees==0)return group; // Explicit zero-material history boundary.
    const auto end_interval=end_profile_interval(feature);
    const std::array extension{
        f.first_coordinate-end_interval[0],
        end_interval[1]-(f.first_coordinate+f.width)};
    if(p.radius==0&&(std::abs(extension[0])>1e-9||std::abs(extension[1])>1e-9))
        throw std::invalid_argument("Zero inner radius currently requires matching start and end profiles.");
    const auto path=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[0]);
    const auto& arc=path.arcs.front();kernel::Sweep3DRequest request;
    request.linear_tolerance=1e-7;
    request.path_points={path_point(f,p,0),path_point(f,p,1)};
    request.path_point_ids={arc.start_point_id,arc.end_point_id};
    kernel::Sweep3DRequest::PathSegment route;route.source_id=arc.id;
    route.start=request.path_points.front();route.end=request.path_points.back();
    route.arc_midpoint=path_point(f,p,.5);
    request.path_segments.push_back(std::move(route));
    for(bool last:{false,true}) {
        const double a=last?p.angle_degrees*std::numbers::pi/180:0;
        const auto inward=add(scale(f.inward,std::cos(a)),scale(f.normal,-std::sin(a)));
        const auto normal=cross(f.along,inward);const auto origin=request.path_points[last?1:0];
        const double x1=last?end_interval[0]:f.first_coordinate;
        const double x2=last?end_interval[1]:f.first_coordinate+f.width;
        BendFrame section_frame=f;section_frame.first=add(origin,scale(f.along,x1));section_frame.last=add(origin,scale(f.along,x2));section_frame.inward=inward;
        kernel::ExtrusionRequest source;profile(source,feature,section_frame,p.thickness);
        kernel::Sweep3DRequest::Section section;section.profile_id=source.profile_region_id;
        section.point_id=request.path_point_ids[last?1:0];section.point_index=last?1:0;section.profile_normal=normal;
        section.profile.region_id=source.profile_region_id;section.profile.outer_boundary_id=source.outer_boundary_id;
        section.profile.outer_profile=std::move(source.outer_profile);
        section.profile.outer_edge_source_ids=std::move(source.outer_edge_source_ids);
        section.profile.outer_vertex_source_ids=std::move(source.outer_vertex_source_ids);
        request.sections.push_back(std::move(section));
    }
    if(p.corner[0]||p.corner[1]) {
        auto original=request;
        request.path_points.clear();request.path_point_ids.clear();request.path_segments.clear();request.sections.clear();
        request.smooth_loft=true;
        const double angle=p.angle_degrees*std::numbers::pi/180;
        const int count=std::max(8,static_cast<int>(std::ceil(angle/(2*std::acos(1-std::min(.01/(p.radius+p.thickness),.1))))));
        if(count>128)throw std::invalid_argument("Corner closure exceeds the supported sampling limit.");
        for(int i=0;i<=count;++i) {
            const double fraction=static_cast<double>(i)/count,a=angle*fraction;
            const auto origin=path_point(f,p,fraction);
            request.path_points.push_back(origin);
            // Interior samples carry no persistent topology identity. The
            // single loft retains the authored arc and terminal point parents.
            request.path_point_ids.push_back(i==0?arc.start_point_id:i==count?arc.end_point_id:"transient-corner-station:"+std::to_string(i));
            const auto inward=add(scale(f.inward,std::cos(a)),scale(f.normal,-std::sin(a)));
            BendFrame section_frame=f;
            section_frame.first=add(origin,scale(f.along,f.first_coordinate-end_extension(p,extension[0],0,fraction)));
            section_frame.last=add(origin,scale(f.along,f.first_coordinate+f.width+end_extension(p,extension[1],1,fraction)));
            section_frame.inward=inward;
            kernel::ExtrusionRequest source;profile(source,feature,section_frame,p.thickness);
            auto section=original.sections.front();section.point_index=i;section.point_id=request.path_point_ids.back();
            section.profile_normal=cross(f.along,inward);section.profile.outer_profile=std::move(source.outer_profile);
            request.sections.push_back(std::move(section));
            if(i) {auto segment=original.path_segments.front();segment.start=request.path_points[i-1];segment.end=origin;
                segment.arc_midpoint=path_point(f,p,(i-.5)/count);request.path_segments.push_back(std::move(segment));}
        }
    }
    group.children.emplace_back(std::move(request));
    return group;
}
kernel::SheetMaterialDefinition bend_material_definition(const HistoryContainer& input,const sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    auto feature=input;prepare_bend_sketches(feature,sketch,defaults);
    const auto p=resolved_bend_parameters(feature,defaults);const auto f=frame(feature,sketch);
    kernel::SheetMaterialDefinition definition;
    definition.kind=kernel::SheetMaterialDefinition::Kind::Cylinder;definition.owner_id=feature.id;
    definition.origin=f.anchor;definition.along=f.along;definition.tangent=f.normal;definition.radial=scale(f.inward,-1);
    definition.radius=p.radius+p.thickness;
    definition.neutral_radius=bending_development_radius(p.tooling,p.thickness,p.radius,p.k_factor,p.angle_degrees);
    definition.angle=p.angle_degrees*std::numbers::pi/180;definition.thickness=p.thickness;
    const auto path=sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[0]);
    definition.curved_source_id=path.arcs.front().id;
    return definition;
}
kernel::ViewerMesh bend_preview(const HistoryContainer& input,const sketcher::Sketch& sketch,const SheetMetalDefaults& defaults) {
    auto feature=input;prepare_bend_sketches(feature,sketch,defaults);
    const auto request=bend_request(feature,sketch,defaults);const auto p=resolved_bend_parameters(feature,defaults);const auto f=frame(feature,sketch);
    const auto end_interval=end_profile_interval(feature);
    const std::array extension{
        f.first_coordinate-end_interval[0],
        end_interval[1]-(f.first_coordinate+f.width)};
    kernel::ViewerMesh mesh;mesh.axes=request.axes;
    const double angle=p.angle_degrees*std::numbers::pi/180;
    const auto point=[&](double along,bool inner,double fraction) {
        along+=along==0?-end_extension(p,extension[0],0,fraction):end_extension(p,extension[1],1,fraction);
        auto result=add(f.first,scale(f.along,along));
        const double r=p.radius+(inner?0:p.thickness),a=angle*fraction;
        return add(add(result,scale(f.inward,p.radius+p.thickness-r*std::cos(a))),scale(f.normal,r*std::sin(a)));
    };
    const auto edge=[&](std::string role,std::vector<V> points){kernel::ViewerEdge e;e.reference={feature.id,"preview:"+child(feature,role,f.segment),{}};e.points=std::move(points);mesh.edges.push_back(std::move(e));};
    for(bool inner:{false,true}) {
        edge(inner?"inner-start":"outer-start",{point(0,inner,0),point(f.width,inner,0)});
        edge(inner?"inner-end":"outer-end",{point(0,inner,1),point(f.width,inner,1)});
        for(bool last:{false,true}) {
            std::vector<V> points;const int samples=std::max(1,static_cast<int>(std::ceil(p.angle_degrees/3)));
            for(int i=0;i<=samples;++i)points.push_back(point(last?f.width:0,inner,static_cast<double>(i)/samples));
            edge(std::string(inner?"inner-":"outer-")+(last?"last":"first"),std::move(points));
        }
    }
    for(bool last:{false,true})for(bool end:{false,true})edge(std::string(last?"last-":"first-")+(end?"end":"start"),
        {point(last?f.width:0,false,end?1:0),point(last?f.width:0,true,end?1:0)});
    for(std::size_t stage=0;stage<2;++stage) {
        if(stage==0&&p.angle_degrees==0)continue;
        const auto source=bend_offset_dimension_display(sketcher::Sketch::from_serialized(feature.bend.auxiliary_sketches[stage])).viewer_mesh();
        mesh.dimensions.insert(mesh.dimensions.end(),source.dimensions.begin(),source.dimensions.end());
    }
    return mesh;
}
}
