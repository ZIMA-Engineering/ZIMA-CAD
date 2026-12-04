using PlacementEquations = std::vector<std::pair<kernel::Vec3,double>>;
using PlacementReferences = std::vector<std::reference_wrapper<const ConstructionReference>>;

struct PlacementDistanceContact {
    kernel::Vec3 point, tangent;
};

std::optional<PlacementDistanceContact> placement_distance_contact(
        const ConstructionReference& ref,const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 p) {
    if(ref.use_angle || ref.station_mode!=PlacementStationMode::None)return {};
    const auto axis=std::ranges::find_if(geometry.axes,[&](const auto& a){return placement_reference_matches(a.reference,ref);});
    if(axis!=geometry.axes.end()) {
        const auto t=placement_vec_normalized(axis->direction);
        if(placement_vec_is_zero(t))return {};
        return PlacementDistanceContact{placement_vec_add(axis->point,placement_vec_scale(t,
            placement_vec_dot(placement_vec_sub(p,axis->point),t))),t};
    }
    const kernel::ViewerEdge* source{};
    for(const auto& edge:geometry.edges)if(placement_reference_matches(edge.reference,ref)) {
        if(edge.parameter_seam || !edge.exact_spline)return {};
        // Repeated packets may agree exactly; different descendants must not
        // silently choose the first display fragment as the authored support.
        if(source && *source->exact_spline!=*edge.exact_spline)return {};
        source=&edge;
    }
    if(!source)return {};
    if(source->infinite) {
        const auto axis=placement_straight_direction(source->exact_spline->poles);
        if(!axis)return {};
        return PlacementDistanceContact{placement_vec_add(axis->point,placement_vec_scale(axis->direction,
            placement_vec_dot(placement_vec_sub(p,axis->point),axis->direction))),axis->direction};
    }
    auto projected=kernel::project_bspline(*source->exact_spline,p);
    if(!projected.unique_tangent)return {};
    // The global distance search compares squared distances. Near a minimum
    // that comparison loses first-order information; finish with the exact
    // perpendicular equation on its selected smooth branch.
    const auto& c=*source->exact_spline;
    const auto gradient=[&](double t) {
        return placement_vec_dot(placement_vec_sub(kernel::bspline_value(c,t),p),kernel::bspline_derivative(c,t));
    };
    double a=projected.parameter,b=a,step=1e-8;
    for(unsigned n=0;n<28 && (gradient(a)>0 || gradient(b)<0);++n) {
        a=std::max(0.,projected.parameter-step);b=std::min(1.,projected.parameter+step);step*=2.;
    }
    if(gradient(a)<=0 && gradient(b)>=0) {
        for(unsigned n=0;n<56 && b>a;++n) {
            const double mid=(a+b)*.5,g=gradient(mid);
            if(mid==a || mid==b)break;
            if(g==0){a=b=mid;break;}
            if(g<0)a=mid;else b=mid;
        }
        projected.parameter=(a+b)*.5;
        projected.point=kernel::bspline_value(c,projected.parameter);
        projected.tangent=kernel::bspline_derivative(c,projected.parameter);
    }
    const auto tangent=placement_vec_normalized(projected.tangent);
    if(placement_vec_is_zero(tangent))return {};
    // At an internal C0 corner there is no unique perpendicular. The ordinary
    // projection's on-curve tangent check alone is insufficient off the curve.
    const double low=c.knots[c.degree],span=c.knots[c.poles.size()]-low;
    for(std::size_t k=c.degree+1;k<c.poles.size();++k) {
        const double t=(c.knots[k]-low)/span;
        if(t>0 && t<1 && std::abs(t-projected.parameter)<1e-8) {
            const auto left=placement_vec_normalized(kernel::bspline_derivative(c,t-1e-9));
            const auto right=placement_vec_normalized(kernel::bspline_derivative(c,t+1e-9));
            if(placement_vec_dot(left,right)<1.-1e-8)return {};
        }
    }
    return PlacementDistanceContact{projected.point,tangent};
}

std::array<std::string,3> placement_distance_identity(const ConstructionReference& ref) {
    return {ref.instance_path,ref.owner_id,ref.semantic_key};
}
kernel::Vec3 placement_distance_vector(const std::array<double,3>& v){return {v[0],v[1],v[2]};}

kernel::Vec3 placement_distance_positive(const ConstructionReference& ref,const PlacementReferences& refs,
        const kernel::ViewerReferenceGeometry& geometry,const PlacementDistanceContact& contact) {
    const auto& side=*ref.perpendicular_distance;
    if(side.plane_source)for(const auto& item:refs) {
        const auto& plane_ref=item.get();
        if(placement_distance_identity(plane_ref)!=*side.plane_source || plane_ref.perpendicular_distance)continue;
        if(construction_reference_is_planar_face(plane_ref,geometry)) {
            const auto plane=placement_reference_plane(plane_ref,geometry,contact.point);
            if(plane) {
                const auto n=placement_vec_cross(plane->normal,contact.tangent);
                if(std::hypot(n.x,n.y,n.z)>1e-9)
                    return placement_vec_scale(placement_vec_normalized(n),side.plane_side);
            }
        }
    }
    // Rotation-minimizing transport of the last radial side. An axis has no
    // authored roll, so its remaining bearing stays free rather than imposing
    // an arbitrary world-coordinate constraint.
    const auto before=placement_distance_vector(side.tangent),t=contact.tangent;
    auto n=placement_distance_vector(side.direction);
    const auto v=placement_vec_cross(before,t);
    const double c=std::clamp(placement_vec_dot(before,t),-1.,1.);
    if(c>-1.+1e-12)n=placement_vec_add(n,placement_vec_add(placement_vec_cross(v,n),
        placement_vec_scale(placement_vec_cross(v,placement_vec_cross(v,n)),1./(1.+c))));
    n=placement_vec_sub(n,placement_vec_scale(t,placement_vec_dot(n,t)));
    return placement_vec_normalized(n);
}

bool placement_distance_equations(const ConstructionReference& ref,const PlacementReferences& refs,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 p,PlacementEquations& equations) {
    const auto contact=placement_distance_contact(ref,geometry,p);
    if(!contact || !std::isfinite(ref.offset) || !ref.supports_offset)return false;
    const auto positive=placement_distance_positive(ref,refs,geometry,*contact);
    if(placement_vec_is_zero(positive))return false;
    auto n=positive;
    const auto delta=placement_vec_sub(p,contact->point);
    const auto& side=*ref.perpendicular_distance;
    const bool free_bearing=!side.plane_source && (std::signbit(ref.offset)?-1:1)==side.last_nonzero_sign;
    if(ref.offset!=0 && (free_bearing || placement_vec_dot(delta,positive)*ref.offset>0)) {
        auto radial=placement_vec_sub(delta,placement_vec_scale(contact->tangent,placement_vec_dot(delta,contact->tangent)));
        if(!placement_vec_is_zero(radial))n=placement_vec_scale(placement_vec_normalized(radial),std::signbit(ref.offset)?-1.:1.);
    }
    equations.emplace_back(n,placement_vec_dot(n,contact->point)+ref.offset);
    if(ref.offset==0) {
        const auto other=placement_vec_cross(contact->tangent,n);
        equations.emplace_back(other,placement_vec_dot(other,contact->point));
    }
    return true;
}

bool placement_distance_satisfied(const ConstructionReference& ref,const PlacementReferences& refs,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 p) {
    const auto contact=placement_distance_contact(ref,geometry,p);if(!contact)return false;
    const auto d=placement_vec_sub(p,contact->point);
    const double distance=std::hypot(d.x,d.y,d.z);
    const double tolerance=1e-8+64*std::numeric_limits<double>::epsilon()*
        std::max({1.,std::abs(p.x),std::abs(p.y),std::abs(p.z),std::abs(ref.offset)});
    // A clamped endpoint with an oblique residual is not a perpendicular foot.
    if(std::abs(placement_vec_dot(d,contact->tangent))>tolerance ||
            std::abs(distance-std::abs(ref.offset))>tolerance)return false;
    return ref.offset==0 || !ref.perpendicular_distance->plane_source ||
        placement_vec_dot(d,placement_distance_positive(ref,refs,geometry,*contact))*ref.offset>=0;
}

void placement_refresh_distance_sides(std::vector<ConstructionReference>& references,
        const kernel::ViewerReferenceGeometry& geometry,kernel::Vec3 origin) {
    PlacementReferences refs;for(const auto& ref:references)if(!ref.orientation_only)refs.push_back(ref);
    for(auto& ref:references)if(ref.perpendicular_distance && !ref.orientation_only) {
        const auto contact=placement_distance_contact(ref,geometry,origin);if(!contact)continue;
        auto n=placement_distance_positive(ref,refs,geometry,*contact);
        if(std::abs(ref.offset)>1e-8) {
            const auto radial=placement_vec_sub(origin,contact->point);
            n=placement_vec_scale(placement_vec_normalized(radial),std::signbit(ref.offset)?-1.:1.);
        }
        auto& side=*ref.perpendicular_distance;
        if(ref.offset!=0)side.last_nonzero_sign=std::signbit(ref.offset)?-1:1;
        const auto store=[](std::array<double,3>& old,kernel::Vec3 value) {
            const std::array next{value.x,value.y,value.z};
            for(unsigned k=0;k<3;++k)if(std::abs(old[k]-next[k])>64*std::numeric_limits<double>::epsilon()) {old=next;break;}
        };
        store(side.tangent,contact->tangent);store(side.direction,n);
        if(side.plane_source && std::ranges::none_of(refs,[&](const auto& r){return placement_distance_identity(r.get())==*side.plane_source;}))
            side.plane_source.reset();
    }
}

bool placement_solve_distance(const PlacementReferences&,const kernel::ViewerReferenceGeometry&,kernel::Vec3&);
