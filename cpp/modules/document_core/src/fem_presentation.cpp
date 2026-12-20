#include <zima/document/fem_presentation.hpp>
#include <zima/document/part_document.hpp>
#include <zima/sketcher/sketch.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <sstream>
#include <limits>

namespace zima::document {
namespace {
using kernel::Vec3;
Vec3 add(Vec3 a,Vec3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
Vec3 mul(Vec3 a,double v){return {a.x*v,a.y*v,a.z*v};}
Vec3 sub(Vec3 a,Vec3 b){return add(a,mul(b,-1));}
Vec3 cross(Vec3 a,Vec3 b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Vec3 unit(Vec3 a){const double n=std::hypot(a.x,a.y,a.z);return n>1e-12?mul(a,1/n):Vec3{0,0,1};}
template<class R> bool matches(const FemRegionReference& a,const R& b){return a.owner_id==b.owner_id&&a.semantic_key==b.semantic_key&&a.instance_path==b.instance_path;}
Vec3 rotate(const Placement& p,Vec3 a){
    const double x=p.rotation_x*std::numbers::pi/180,y=p.rotation_y*std::numbers::pi/180,z=p.rotation_z*std::numbers::pi/180;
    a={a.x,std::cos(x)*a.y-std::sin(x)*a.z,std::sin(x)*a.y+std::cos(x)*a.z};
    a={std::cos(y)*a.x+std::sin(y)*a.z,a.y,-std::sin(y)*a.x+std::cos(y)*a.z};
    return {std::cos(z)*a.x-std::sin(z)*a.y,std::sin(z)*a.x+std::cos(z)*a.y,a.z};
}
struct Sample {Vec3 point,normal;};
std::vector<Sample> samples(const FemRegionReference& r,FemRegionKind kind,const kernel::ViewerMesh& source){
    std::vector<Sample> result;
    const auto from=[&](const auto& mesh){
        if(kind==FemRegionKind::Point)for(const auto& p:mesh.points)if(matches(r,p.reference)){result.push_back({p.position,{0,0,1}});break;}
        if(kind==FemRegionKind::Curve)for(const auto& e:mesh.edges)if(matches(r,e.reference)&&!e.points.empty()){
            result.push_back({e.points[e.points.size()/2],{0,0,1}});break;
        }
        if(kind==FemRegionKind::Surface) {
            std::vector<std::size_t> triangles;
            for(std::size_t i=0;i<mesh.triangle_references.size()&&3*i+2<mesh.triangles.size();++i)
                if(matches(r,mesh.triangle_references[i]))triangles.push_back(i);
            const std::size_t count=std::min<std::size_t>(4,triangles.size());
            for(std::size_t i=0;i<count;++i){const auto t=triangles[i*triangles.size()/count];
                const auto a=mesh.vertices.at(mesh.triangles[3*t]),b=mesh.vertices.at(mesh.triangles[3*t+1]),c=mesh.vertices.at(mesh.triangles[3*t+2]);
                result.push_back({mul(add(add(a,b),c),1./3),unit(cross(sub(b,a),sub(c,a)))});
            }
        }
    };
    from(source);if(result.empty())from(source.original_references);return result;
}
}
kernel::Vec3 fem_force_direction(const FemCondition& condition){
    return rotate(condition.placement,{0,0,1});
}
kernel::Vec3 fem_moment_vector_Nm(const FemCondition& value,const std::optional<kernel::SurfaceGeometry>& cylinder) {
    auto vector=value.moment_components_Nm;
    if(value.moment_frame==FemMomentFrame::Container)vector=rotate(value.placement,vector);
    else if(value.moment_frame==FemMomentFrame::Cylinder) {
        if(!cylinder)throw std::invalid_argument("Select cylindrical faces for the moment axis.");
        auto axis=unit(cylinder->axis);
        const auto normal=fem_force_direction(value);
        if(axis.x*normal.x+axis.y*normal.y+axis.z*normal.z< -1e-9)axis=mul(axis,-1);
        vector=mul(axis,value.moment_Nm);
    }
    return mul(vector,value.moment_reversed?-1.:1.);
}
bool fem_region_reference_available(const FemRegionReference& r,FemRegionKind k,const kernel::ViewerMesh& source){return !samples(r,k,source).empty();}

kernel::ViewerMesh fem_condition_presentation(const FemCondition& value,const kernel::ViewerMesh& source,double size,bool editing){
    kernel::ViewerMesh mesh;if(!value.visible)return mesh;
    if(value.distance) {
        const auto& d=*value.distance;
        kernel::ViewerEdge edge;edge.reference={value.id,"fem:distance",{}};edge.display_owner_id=value.id;edge.overlay=true;
        edge.color="#F5CD50";edge.points={d.positions[0],d.positions[1]};mesh.edges.push_back(std::move(edge));
        const auto middle=add(d.positions[0],mul(sub(d.positions[1],d.positions[0]),.5));
        mesh.constraint_markers.push_back({middle,value.name+(d.reference_valid?"":" !"),{value.id,"fem:label",{}},{}});
        mesh.original_references.edges=mesh.edges;return mesh;
    }
    const Vec3 origin{value.placement.x,value.placement.y,value.placement.z};
    const auto normal=fem_force_direction(value);
    std::vector<Sample> locations;bool broken=!value.placement.reference_valid||!value.calculation_error.empty();
    if(value.cylindrical_region) {
        auto resolved=value;refresh_fem_cylindrical_region(resolved,source);
        const auto& c=*resolved.cylindrical_region;broken|=!c.reference_valid;
        if(c.radius>0) {
            const auto tangent=cross(c.axis,c.radial);
            const double extent=c.length_mm*(c.reversed?-1:1);
            const auto point=[&](double z,double angle) {return add(add(c.origin,mul(c.axis,z)),
                add(mul(c.radial,c.radius*std::cos(angle)),mul(tangent,c.radius*std::sin(angle))));};
            for(int end=0;end<2;++end) {
                kernel::ViewerEdge edge;edge.reference={value.id,"fem:region:cylinder:"+std::to_string(end),{}};
                edge.display_owner_id=value.id;edge.overlay=true;
                for(unsigned i=0;i<=96;++i)edge.points.push_back(point(end*extent,2*std::numbers::pi*i/96));
                mesh.edges.push_back(std::move(edge));
            }
            for(unsigned i=0;i<4;++i) {
                const double angle=std::numbers::pi*i/2;
                const auto p=point(extent*.5,angle);
                locations.push_back({p,add(mul(c.radial,std::cos(angle)),mul(tangent,std::sin(angle)))});
            }
        }
    } else if(value.projected_sketch) {
        for(const auto& r:value.references)broken|=!fem_region_reference_available(r,FemRegionKind::Surface,source);
        if(!value.projected_sketch->project_to_body) {
            const auto placed=fem_condition_sketch(value);
            auto sketch=placed.viewer_mesh(false);
            for(auto& edge:sketch.edges) {
                if((value.kind==FemConditionKind::Pressure||value.kind==FemConditionKind::HeatSource)&&!edge.construction&&!edge.points.empty()&&locations.size()<4)
                    locations.push_back({edge.points[edge.points.size()/2],placed.normal()});
                edge.reference.owner_id=value.id;
                edge.reference.semantic_key="fem:region:"+edge.reference.semantic_key;
                edge.display_owner_id=value.id;
                edge.overlay=true;
                mesh.edges.push_back(std::move(edge));
            }
        }else if(value.kind==FemConditionKind::Pressure||value.kind==FemConditionKind::HeatSource) {
            for(std::size_t i=0;i<value.references.size()&&i<value.projected_sketch->surface_seeds.size();++i) {
                const auto seed=value.projected_sketch->surface_seeds[i];
                std::optional<Sample> nearest;double distance=std::numeric_limits<double>::infinity();
                for(std::size_t t=0;t<source.triangle_references.size()&&3*t+2<source.triangles.size();++t) {
                    if(!matches(value.references[i],source.triangle_references[t]))continue;
                    const auto a=source.vertices.at(source.triangles[3*t]),b=source.vertices.at(source.triangles[3*t+1]),c=source.vertices.at(source.triangles[3*t+2]);
                    const auto delta=sub(mul(add(add(a,b),c),1./3),seed);
                    const double d=std::hypot(delta.x,delta.y,delta.z);
                    if(d<distance){distance=d;nearest=Sample{seed,unit(cross(sub(b,a),sub(c,a)))};}
                }
                if(nearest)locations.push_back(*nearest);
            }
        }
        if(value.projected_sketch->project_to_body) {
            auto sketch=fem_condition_sketch(value);
            PartDocument projection;
            auto feature=PartDocument::create_feature_container(sketch.id);feature.id=value.id;
            feature.feature.type=FeatureType::Projection;
            for(const auto& ref:value.references) {
                ExtrusionParameters::EndTarget target;
                target.reference={ref.owner_id,ref.semantic_key,ref.instance_path};
                feature.feature.projection.targets.push_back(std::move(target));
            }
            kernel::ViewerMesh wire;
            if(feature.feature.projection.targets.empty()){if(editing)wire=sketch.viewer_mesh(false);}
            else {
                projection.sketches.push_back(std::move(sketch));
                wire=projection.projection_preview_mesh(feature,source);
            }
            for(auto& edge:wire.edges) {
                if(!editing&&!edge.reference.semantic_key.starts_with("projection:preview:result"))continue;
                edge.reference.owner_id=value.id;
                edge.reference.semantic_key="fem:region:"+edge.reference.semantic_key;
                edge.display_owner_id=value.id;edge.overlay=true;
                mesh.edges.push_back(std::move(edge));
            }
            // The authored source is editing context. A committed condition
            // displays only its actual projected region on the body.
            for(auto& point:wire.points) {
                if(!editing&&!point.reference.semantic_key.starts_with("projection:preview:result"))continue;
                point.reference.owner_id=value.id;
                point.reference.semantic_key="fem:region:"+point.reference.semantic_key;
                point.display_owner_id=value.id;
                mesh.points.push_back(std::move(point));
            }
        }
    } else for(const auto& r:value.references){auto points=samples(r,value.region,source);broken|=points.empty();locations.insert(locations.end(),points.begin(),points.end());}
    if(locations.empty())locations.push_back({origin,normal});
    Vec3 anchor=origin;
    const auto stroke=[&](std::initializer_list<Vec3> points){
        auto& e=mesh.edges.emplace_back();
        e.reference={value.id,"fem:mark:"+std::to_string(mesh.edges.size()-1),{}};
        e.display_owner_id=value.id;e.overlay=true;e.points=points;
        // The attachment is per symbol, including repeated samples of a face.
        auto& glyph=e.annotation.emplace();
        glyph.contact=anchor;glyph.arrow_length=size;
        // A support spanning a surface keeps its label at the first contact.
        // A load label follows the tail of the last arrow.
        glyph.grip=value.kind==FemConditionKind::Constraint||value.kind==FemConditionKind::MeasurementPoint
            ?locations.front().point:anchor;
    };
    const auto arrow=[&](Vec3 tip,Vec3 d){anchor=tip;d=unit(d);const auto side=unit(cross(d,std::abs(d.z)<.9?Vec3{0,0,1}:Vec3{0,1,0}));
        const auto tail=add(tip,mul(d,-size)),head=add(tip,mul(d,-size*.25));
        stroke({tail,tip,add(head,mul(side,size*.12))});stroke({tip,add(head,mul(side,-size*.12))});return tail;
    };
    Vec3 label=locations.front().point;
    if(value.kind==FemConditionKind::Force){Vec3 center{};for(auto s:locations)center=add(center,s.point);center=mul(center,1./locations.size());label=arrow(center,mul(normal,value.force_N<0?-1:1));}
    else if(value.kind==FemConditionKind::Moment) {
        auto cylinder=fem_cylindrical_support(value,source);
        broken|=value.moment_frame==FemMomentFrame::Cylinder&&!cylinder;
        // An unresolved reference retains its last valid direction for repair.
        if(!cylinder&&value.cylindrical_region) {
            cylinder.emplace();cylinder->axis=value.cylindrical_region->axis;
        }
        const auto vector=value.moment_frame==FemMomentFrame::Cylinder&&!cylinder?
            mul(normal,value.moment_Nm):fem_moment_vector_Nm(value,cylinder);
        const auto axis=unit(vector);
        const auto x=unit(cross(axis,std::abs(axis.z)<.9?Vec3{0,0,1}:Vec3{0,1,0})),y=cross(axis,x);
        Vec3 center{};for(auto s:locations)center=add(center,s.point);center=mul(center,1./locations.size());
        anchor=center;
        const auto position=[&](double angle){return add(center,add(mul(x,size*std::cos(angle)),mul(y,size*std::sin(angle))));};
        constexpr double sweep=1.5*std::numbers::pi;
        for(unsigned i=0;i<36;++i)stroke({position(sweep*i/36),position(sweep*(i+1)/36)});
        const auto tip=position(sweep),direction=add(mul(x,-std::sin(sweep)),mul(y,std::cos(sweep)));
        const auto back=add(tip,mul(direction,-size*.25));
        const auto side=cross(axis,direction);
        stroke({add(back,mul(side,size*.12)),tip,add(back,mul(side,-size*.12))});label=position(0);
    }
    else if(value.kind==FemConditionKind::Pressure){for(auto s:locations)label=arrow(s.point,mul(s.normal,value.pressure_reversed?1:-1));}
    else if(value.kind==FemConditionKind::HeatSource){for(auto s:locations) {
        const auto direction=mul(unit(s.normal),value.heat_W<0?1:-1);
        const auto side=unit(cross(direction,std::abs(direction.z)<.9?Vec3{0,0,1}:Vec3{0,1,0}));
        label=arrow(s.point,direction);
        for(int i=0;i<6;++i)stroke({add(add(s.point,mul(direction,-size*(.35+.1*i))),mul(side,size*.07*(i%2?1:-1))),
            add(add(s.point,mul(direction,-size*(.45+.1*i))),mul(side,size*.07*(i%2?-1:1)))});
    }}
    else if(value.kind==FemConditionKind::MeasurementPoint) {
        for(const auto axis:{Vec3{1,0,0},Vec3{0,1,0},Vec3{0,0,1}})
            stroke({add(origin,mul(axis,-size*.18)),add(origin,mul(axis,size*.18))});
    }
    else {
        const auto cylinder=value.radial_support?fem_cylindrical_support(value,source):std::nullopt;
        broken|=value.radial_support&&!cylinder;
        for(auto s:locations)for(int i=0;i<3;++i)if(value.radial_support?(cylinder&&(i==0||(i==1&&value.axially_restrained))):value.restrained[i]) {
            auto d=i==0?Vec3{1,0,0}:i==1?Vec3{0,1,0}:Vec3{0,0,1};
            if(cylinder) {
                const auto delta=sub(s.point,cylinder->origin);const auto axis=cylinder->axis;
                const double station=delta.x*axis.x+delta.y*axis.y+delta.z*axis.z;
                d=i==0?unit(sub(delta,mul(axis,station))):axis;
            }
            const auto side=unit(cross(d,std::abs(d.z)<.9?Vec3{0,0,1}:Vec3{0,1,0}));
            const auto center=add(s.point,mul(d,-size*.4));
            const auto a=add(center,mul(side,-size*.25)),b=add(center,mul(side,size*.25));
            anchor=s.point;
            stroke({s.point,a,b,s.point});
            for(int hatch=-2;hatch<=2;++hatch){auto p=add(center,mul(side,size*.1*hatch));stroke({p,add(add(p,mul(d,-size*.15)),mul(side,-size*.1))});}
        }
    }
    std::ostringstream text;text<<value.name;
    if(value.kind==FemConditionKind::Force)text<<" = "<<value.force_N<<" N";
    else if(value.kind==FemConditionKind::Moment) {
        const double sign=value.moment_reversed?-1.:1.;
        if(value.moment_frame==FemMomentFrame::Cylinder)text<<" = "<<sign*value.moment_Nm<<" N·m";
        else text<<" (Mx="<<sign*value.moment_components_Nm.x<<" My="<<sign*value.moment_components_Nm.y
            <<" Mz="<<sign*value.moment_components_Nm.z<<") N·m";
    }
    else if(value.kind==FemConditionKind::Pressure)text<<" = "<<value.pressure_MPa<<" MPa";
    else if(value.kind==FemConditionKind::HeatSource)text<<" = "<<value.heat_W<<" W";
    else if(value.kind==FemConditionKind::Constraint){text<<" (";if(value.radial_support)text<<(value.axially_restrained?"Ur=0 Ua=0":"Ur=0");else for(int i=0;i<3;++i)if(value.restrained[i])text<<"U"<<char('X'+i)<<"=0 ";text<<")";}
    if(broken)text<<" !";
    mesh.constraint_markers.push_back({label,text.str(),{value.id,"fem:label",{}},{}});
    for(auto& edge:mesh.edges)edge.color=value.calculation_error.empty()?"#F5CD50":"#FF5E52";
    mesh.original_references.edges=mesh.edges;return mesh;
}
} // namespace zima::document
