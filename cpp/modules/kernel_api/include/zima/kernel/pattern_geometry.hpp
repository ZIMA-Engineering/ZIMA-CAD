#pragma once
#include <zima/kernel/mirror_geometry.hpp>
#include <charconv>
#include <numbers>
namespace zima::kernel {
inline bool valid_pattern_exclusion(std::string_view key) {
    const auto integer=[](std::string_view& text,int& value) {
        const auto first=text.data(),last=first+text.size();
        const auto parsed=std::from_chars(first,last,value);
        if(parsed.ec!=std::errc{}||parsed.ptr==first)return false;
        const std::string canonical=std::to_string(value);
        if(std::string_view(first,parsed.ptr-first)!=canonical)return false;
        text.remove_prefix(parsed.ptr-first);return true;
    };
    if(key.starts_with("copy-x")) {
        key.remove_prefix(6);std::array<int,3> coordinates{};
        for(unsigned axis=0;axis<3;++axis) {
            if(axis) {
                const std::string_view separator=axis==1?"-y":"-z";
                if(!key.starts_with(separator))return false;
                key.remove_prefix(separator.size());
            }
            if(!integer(key,coordinates[axis])||coordinates[axis]<-999||coordinates[axis]>999)return false;
        }
        return key.empty()&&coordinates!=std::array<int,3>{};
    }
    if(key.starts_with("copy-path-"))key.remove_prefix(10);
    else if(key.starts_with("copy-"))key.remove_prefix(5);
    else return false;
    int index{};
    return integer(key,index)&&key.empty()&&index>0&&index<1000;
}
inline std::pair<unsigned,unsigned> pattern_direction_counts(const LinearPatternDirection& d) {
    if (d.local_axis < 0) return {0,0};
    if (d.count < 2 || d.count > 1000 || d.reverse_count > 999)
        throw std::invalid_argument("Počet ve směru Pole musí být 2 až 1000.");
    switch (d.distribution) {
    case PatternDistribution::Forward: return {d.count-1,0};
    case PatternDistribution::Reverse: return {0,d.count-1};
    case PatternDistribution::Both: return {d.count-1,d.reverse_count};
    case PatternDistribution::Symmetric:
        if (d.count % 2 == 0) throw std::invalid_argument("Symetrické Pole potřebuje lichý počet včetně zdroje (3, 5, 7…).");
        return {(d.count-1)/2,(d.count-1)/2};
    }
    throw std::invalid_argument("Neplatný směr Pole.");
}
inline unsigned pattern_instance_count(const PatternRequest& p) {
    if (p.circular||p.path) return p.count;
    unsigned total=1;
    for (const auto& d : p.linear) {
        const auto [forward,reverse]=pattern_direction_counts(d);
        const auto count=1+forward+reverse;
        if (count > 1000 || total > 1000/count) throw std::invalid_argument("Pole může mít nejvýše 1000 výskytů celkem.");
        total*=count;
    }
    return total;
}
inline void validate_pattern_increments(const PatternRequest& p) {
    if(!std::isfinite(p.axial_step)||std::abs(p.axial_step)>1.e6||
       std::ranges::any_of(p.linear,[](const auto& d){return !std::isfinite(d.twist_degrees)||std::abs(d.twist_degrees)>360.;}))
        throw std::invalid_argument("Invalid Pattern increments.");
}
inline bool pattern_has_screw_motion(const PatternRequest& p) {
    return !p.path&&(p.circular?p.axial_step!=0.:std::ranges::any_of(p.linear,[](const auto& d){
        return d.local_axis>=0&&d.twist_degrees!=0.;
    }));
}
inline PatternRequest validated_pattern(PatternRequest p) {
    validate_pattern_increments(p);
    p.count=pattern_instance_count(p);
    if(std::ranges::any_of(p.excluded_copies,[](const auto& key){return !valid_pattern_exclusion(key);}))
        throw std::invalid_argument("Invalid Pattern occurrence exclusion.");
    if(p.count<2||p.count>1000)throw std::invalid_argument("Vyberte alespoň jeden směr; Pole může mít 2 až 1000 výskytů.");
    for(double v:{p.angle_degrees,p.origin.x,p.origin.y,p.origin.z,p.axis.x,p.axis.y,p.axis.z})
        if(!std::isfinite(v))throw std::invalid_argument("Parametry Pole musí být konečné.");
    p.axis=normalized_mirror_plane({{},p.axis}).normal;
    if(p.path) {
        const auto& path=*p.path;
        if(p.circular||!std::isfinite(path.start)||path.start<0||!std::isfinite(path.spacing)||path.spacing<=0||path.stations.size()!=p.count)
            throw std::invalid_argument("Invalid Pattern path distribution.");
        for(const auto& station:path.stations) {
            const auto v=station.point,t=station.tangent;
            if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
                    !std::isfinite(t.x)||!std::isfinite(t.y)||!std::isfinite(t.z)||
                    std::abs(std::hypot(t.x,t.y,t.z)-1)>1e-8||
                    std::abs(t.x*p.axis.x+t.y*p.axis.y+t.z*p.axis.z)>1e-8)
                throw std::invalid_argument("Invalid Pattern path distribution.");
        }
        p.origin=path.stations.front().point;
    }else if(p.circular) {
        if(p.full_circle)p.angle_degrees=360.0/p.count;
        if(std::abs(p.angle_degrees)<1e-9||std::abs(p.angle_degrees)>360.||
            (std::abs(p.axial_step)<1.e-9&&std::abs(p.angle_degrees)*(p.count-1)>=360-1e-9))
            throw std::invalid_argument("Úhel Pole musí rozlišovat výskyty v jedné otáčce.");
    } else {
        std::array<bool,3> used{};
        for(auto& d:p.linear) {
            if(d.local_axis==-1)continue;
            if(d.local_axis<0||d.local_axis>2||used[d.local_axis])throw std::invalid_argument("Vyberte různé osy X, Y nebo Z počátku Pole.");
            used[d.local_axis]=true;
            if(!std::isfinite(d.spacing)||d.spacing<1e-9)throw std::invalid_argument("Rozteč Pole musí být kladná.");
            d.direction=normalized_mirror_plane({{},d.direction}).normal;
        }
    }
    return p;
}
inline Vec3 pattern_translation(const PatternRequest& p,unsigned index) {
    Vec3 result;
    for(const auto& d:p.linear) {
        const auto [forward,reverse]=pattern_direction_counts(d);
        const auto count=1+forward+reverse,slot=index%count;index/=count;
        const int step=slot<=forward?static_cast<int>(slot):-static_cast<int>(slot-forward);
        result.x+=d.direction.x*d.spacing*step;result.y+=d.direction.y*d.spacing*step;result.z+=d.direction.z*d.spacing*step;
    }
    return result;
}
inline std::string pattern_copy_id(const PatternRequest& p,unsigned index) {
    if(p.path)return "copy-path-"+std::to_string(index);
    if(p.circular)return "copy-"+std::to_string(index);
    std::array<int,3> coordinate{};
    for(const auto& d:p.linear){const auto [forward,reverse]=pattern_direction_counts(d);const auto count=1+forward+reverse,slot=index%count;index/=count;
        if(d.local_axis>=0&&d.local_axis<3)coordinate[d.local_axis]=slot<=forward?static_cast<int>(slot):-static_cast<int>(slot-forward);}
    return "copy-x"+std::to_string(coordinate[0])+"-y"+std::to_string(coordinate[1])+"-z"+std::to_string(coordinate[2]);
}
inline bool pattern_copy_enabled(const PatternRequest& p,unsigned index) {
    return index==0||p.excluded_copies.empty()||!p.excluded_copies.contains(pattern_copy_id(p,index));
}
inline unsigned pattern_enabled_copy_count(const PatternRequest& p) {
    const auto total=pattern_instance_count(p);
    unsigned count{};
    for(unsigned index=1;index<total;++index)count+=pattern_copy_enabled(p,index);
    return count;
}
inline Vec3 rotate_pattern_vector(Vec3 v,Vec3 n,double degrees){
    const double a=(std::abs(degrees)<360.?degrees:std::remainder(degrees,360.))*std::numbers::pi/180.;
    const double c=std::cos(a),s=std::sin(a),d=n.x*v.x+n.y*v.y+n.z*v.z;
    return {v.x*c+(n.y*v.z-n.z*v.y)*s+n.x*d*(1-c),
        v.y*c+(n.z*v.x-n.x*v.z)*s+n.y*d*(1-c),v.z*c+(n.x*v.y-n.y*v.x)*s+n.z*d*(1-c)};
}
inline Vec3 pattern_vector(Vec3 v,const PatternRequest& p,unsigned index) {
    if(p.path) {
        if(!p.path->follow_tangent||index==0)return v;
        const auto first=p.path->stations.front().tangent,next=p.path->stations.at(index).tangent,n=p.axis;
        const auto cross=[](Vec3 a,Vec3 b){return Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};};
        const auto dot=[](Vec3 a,Vec3 b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto before=cross(n,first),after=cross(n,next);
        const double x=dot(v,first),y=dot(v,before),z=dot(v,n);
        return {next.x*x+after.x*y+n.x*z,next.y*x+after.y*y+n.y*z,next.z*x+after.z*y+n.z*z};
    }
    if(p.circular)return rotate_pattern_vector(v,p.axis,p.angle_degrees*index);
    // Rotate in authored row order about fixed local axes. Both halves of
    // a symmetric direction use the signed slot, including excluded sites.
    if(!pattern_has_screw_motion(p))return v;
    for(const auto& d:p.linear){
        const auto [forward,reverse]=pattern_direction_counts(d);
        const auto count=1+forward+reverse,slot=index%count;index/=count;
        const int step=slot<=forward?int(slot):-int(slot-forward);
        if(step&&d.twist_degrees!=0.)v=rotate_pattern_vector(v,d.direction,d.twist_degrees*step);
    }
    return v;
}
inline Vec3 pattern_point(Vec3 v,const PatternRequest& p,unsigned index) {
    if(p.path) {
        if(index==0)return v;
        const auto first=p.path->stations.front().point,next=p.path->stations.at(index).point;
        const auto rotated=pattern_vector({v.x-first.x,v.y-first.y,v.z-first.z},p,index);
        return {next.x+rotated.x,next.y+rotated.y,next.z+rotated.z};
    }
    if(!index)return v;
    const auto t=p.circular?Vec3{p.axis.x*p.axial_step*index,p.axis.y*p.axial_step*index,
        p.axis.z*p.axial_step*index}:pattern_translation(p,index);
    if(!p.circular&&!pattern_has_screw_motion(p))return {v.x+t.x,v.y+t.y,v.z+t.z};
    v=pattern_vector({v.x-p.origin.x,v.y-p.origin.y,v.z-p.origin.z},p,index);
    return {v.x+p.origin.x+t.x,v.y+p.origin.y+t.y,v.z+p.origin.z+t.z};
}
inline ViewerMesh pattern_copy_mesh(ViewerMesh mesh,PatternRequest p,unsigned index,const std::string& owner={},bool occurrence=false) {
    p=validated_pattern(p);mark_copy_display(mesh,owner);if(index==0||index>=p.count)throw std::invalid_argument("Invalid Pattern occurrence index");
    const auto ref=[&](auto& r){if(!r.valid())return;
        if(occurrence){const auto copy=pattern_copy_id(p,index);r.instance_path=std::to_string(copy.size())+":"+copy+r.instance_path;}
        else if(!owner.empty()){if(r.semantic_key!="container:display")r.semantic_key="pattern:"+pattern_copy_id(p,index)+":"+mirror_source_key(r.owner_id,r.semantic_key);r.owner_id=owner;r.instance_path.clear();}};
    // A screw pattern applies the same rigid frame to every vertex, pole,
    // support and annotation of one copy. Resolve the three basis vectors once.
    const bool screw=pattern_has_screw_motion(p);
    Vec3 x{},y{},z{},advance{};
    if(screw){
        x=pattern_vector({1,0,0},p,index);y=pattern_vector({0,1,0},p,index);z=pattern_vector({0,0,1},p,index);
        advance=pattern_point(p.origin,p,index);
    }
    const auto vector=[&](Vec3 v){
        if(!screw)return pattern_vector(v,p,index);
        return Vec3{v.x*x.x+v.y*y.x+v.z*z.x,v.x*x.y+v.y*y.y+v.z*z.y,v.x*x.z+v.y*y.z+v.z*z.z};
    };
    const auto point=[&](Vec3 v){
        if(!screw)return pattern_point(v,p,index);
        const auto rotated=vector({v.x-p.origin.x,v.y-p.origin.y,v.z-p.origin.z});
        return Vec3{rotated.x+advance.x,rotated.y+advance.y,rotated.z+advance.z};
    };
    ExactSurfaceTransformCache exact_surfaces;
    const auto face=[&](FaceReference& r){ref(r);
        exact_surfaces.apply(r.exact_surface,[&](Vec3 v){return point(v);},
            [&](Vec3 v){return vector(v);});
        for(auto* target:{&r.surface,&r.contour_surface})if(*target) {
        auto surface=std::make_shared<SurfaceGeometry>(**target);
        surface->origin=point(surface->origin);surface->axis=vector(surface->axis);surface->radial=vector(surface->radial);*target=std::move(surface);}};
    const auto geometry=[&](auto& g){for(auto& v:g.vertices)v=point(v);for(auto& r:g.triangle_references)face(r);
        for(auto& e:g.edges){if(e.annotation)transform_annotation(*e.annotation,[&](auto v){return point(v);});for(auto& v:e.points)v=point(v);if(e.exact_spline)for(auto& v:e.exact_spline->poles)v=point(v);ref(e.reference);
            if(!owner.empty()&&!occurrence){e.display_owner_id=owner;e.edge_treatment_owner_ids.clear();}
            for(auto& side:e.edge_treatment_side_directions)for(auto& v:side)v=vector(v);
            for(auto& r:e.edge_treatment_side_references)face(r);for(auto& r:e.edge_treatment_endpoint_references)ref(r);}
        for(auto& v:g.points){v.position=point(v.position);ref(v.reference);
            if(!owner.empty()&&!occurrence)v.display_owner_id=owner;}
        for(auto& a:g.axes){a.point=point(a.point);a.direction=vector(a.direction);ref(a.reference);}};
    std::map<ObjectEnvelopeKey,ModelEnvelope> frames;
    for(auto [key,frame]:mesh.annotation_frames){frame.origin=point(frame.origin);for(auto& axis:frame.axes)axis=vector(axis);
        if(occurrence){auto copy=pattern_copy_id(p,index);frames[{key.first,std::to_string(copy.size())+":"+copy+key.second}]=frame;}
        else if(owner.empty())frames[key]=frame;
        else if(key.first.empty()&&key.second.empty())frames[{owner,{}}]=frame;
    }mesh.annotation_frames=std::move(frames);
    geometry(mesh);geometry(mesh.original_references);
    for(auto& image:mesh.images) {
        ref(image.reference);
        for(auto& v:image.corners)v=point(v);
        for(auto& v:image.surface_vertices)v=point(v);
    }
    mesh.dimensions.clear();mesh.constraint_markers.clear();return mesh;
}
} // namespace zima::kernel
