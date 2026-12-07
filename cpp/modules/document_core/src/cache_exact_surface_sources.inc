// Save-local equality, deliberately stronger than geometric equality: native
// serialization preserves signed zero and every authored trim/support field.
// Keep all definition fields in the comparison, including dormant fields, so
// sharing cannot bypass a validation failure. No geometry is approximated.
namespace {
bool cache_bits(double a,double b) { return std::memcmp(&a,&b,sizeof(double))==0; }
bool cache_bits(kernel::Vec3 a,kernel::Vec3 b) {
    return cache_bits(a.x,b.x)&&cache_bits(a.y,b.y)&&cache_bits(a.z,b.z);
}
template<class T> bool cache_bits(const std::vector<T>& a,const std::vector<T>& b) {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(!cache_bits(a[i],b[i]))return false;
    return true;
}
bool cache_bits(const kernel::BSplineGeometry& a,const kernel::BSplineGeometry& b) {
    return a.degree==b.degree&&cache_bits(a.poles,b.poles)&&
        cache_bits(a.knots,b.knots)&&cache_bits(a.weights,b.weights);
}
template<class T> bool cache_frame(const T& a,const T& b) {
    return cache_bits(a.origin,b.origin)&&cache_bits(a.x_axis,b.x_axis)&&
        cache_bits(a.y_axis,b.y_axis)&&cache_bits(a.z_axis,b.z_axis);
}
template<class T> bool cache_definition(const std::shared_ptr<const T>& a,
        const std::shared_ptr<const T>& b,std::size_t depth=0) {
    if(a==b)return true;
    if(!a||!b||depth>maximum_depth)return false;
    if(a->kind!=b->kind||!cache_frame(*a,*b)||!cache_bits(a->radius,b->radius)||
            !cache_bits(a->minor_radius,b->minor_radius)||!cache_bits(a->offset,b->offset))return false;
    if constexpr(std::is_same_v<T,kernel::ExactSurfaceGenerator>) {
        if(!cache_bits(a->spline,b->spline))return false;
    } else {
        if(!cache_bits(a->semi_angle,b->semi_angle)||a->u_degree!=b->u_degree||
                a->v_degree!=b->v_degree||a->u_count!=b->u_count||a->v_count!=b->v_count||
                !cache_bits(a->u_knots,b->u_knots)||!cache_bits(a->v_knots,b->v_knots)||
                !cache_bits(a->poles,b->poles)||!cache_bits(a->weights,b->weights)||
                !cache_definition(a->generator,b->generator,depth+1))return false;
    }
    return cache_definition(a->basis,b->basis,depth+1);
}
bool same_cache_surface(const kernel::ExactSurfaceGeometry& a,const kernel::ExactSurfaceGeometry& b) {
    if(!cache_frame(a,b)||!cache_bits(a.u_min,b.u_min)||!cache_bits(a.u_max,b.u_max)||
            !cache_bits(a.v_min,b.v_min)||!cache_bits(a.v_max,b.v_max)||a.reversed!=b.reversed||
            a.trim_loops.size()!=b.trim_loops.size()||!cache_definition(a.support,b.support))return false;
    for(std::size_t loop=0;loop<a.trim_loops.size();++loop) {
        if(a.trim_loops[loop].size()!=b.trim_loops[loop].size())return false;
        for(std::size_t edge=0;edge<a.trim_loops[loop].size();++edge)
            if(!cache_bits(a.trim_loops[loop][edge],b.trim_loops[loop][edge]))return false;
    }
    return true;
}
std::uint64_t cache_surface_hint(const kernel::ExactSurfaceGeometry& surface) {
    auto hash=fingerprint_offset;
    const auto number=[&](double value) {
        std::uint64_t bits;std::memcpy(&bits,&value,sizeof(bits));fingerprint_u64(hash,bits);
    };
    const auto point=[&](kernel::Vec3 p) {number(p.x);number(p.y);number(p.z);};
    point(surface.origin);point(surface.x_axis);point(surface.y_axis);point(surface.z_axis);
    number(surface.u_min);number(surface.u_max);number(surface.v_min);number(surface.v_max);
    fingerprint_size(hash,surface.reversed);fingerprint_size(hash,surface.trim_loops.size());
    if(surface.support) {
        const auto& support=*surface.support;
        fingerprint_size(hash,static_cast<std::size_t>(support.kind));
        point(support.origin);number(support.radius);number(support.minor_radius);
        number(support.semi_angle);number(support.offset);
    }
    // Bounded hint: collisions (including differences in unsampled poles,
    // weights or deeper generators) always go through full equality above.
    if(!surface.trim_loops.empty()) {
        const auto& loop=surface.trim_loops.front();fingerprint_size(hash,loop.size());
        if(!loop.empty()) {
            const auto& edge=loop.front();fingerprint_size(hash,edge.poles.size());
            if(!edge.poles.empty()) {point(edge.poles.front());point(edge.poles.back());}
        }
    }
    return hash;
}
}
