// Called for the transient wire, ordinary display, and downstream references.
// All defining data belongs to the Sketch and the two logical Feature sides.
kernel::ViewerMesh point_profile_geometry(const HistoryContainer& owner,const sketcher::Sketch& sketch) {
    using namespace kernel;
    const auto& p=owner.feature;
    if(!p.point_curves()||p.sketch_only()||sketch.suppressed||!owner.placement.reference_valid)return {};
    const auto a=p.effective_side(0),b=p.effective_side(1);
    using Op=FeatureSideOperation;
    const auto mode=a.operation==Op::None?b.operation:a.operation;
    const auto magnitude=[](Vec3 v){return std::hypot(v.x,v.y,v.z);};
    const auto move=[](Vec3 p,Vec3 v,double s){return dimension_add(p,dimension_scale(v,s));};
    const bool external=sketch.owner_container_id!=owner.id;
    const auto& place=owner.placement;
    const auto rotation=placement_rotation_matrix_from_euler_degrees({place.rotation_x,place.rotation_y,place.rotation_z});
    const auto world=[&](const sketcher::SketchPoint& q){
        auto v=sketch.world_point(q.x,q.y);
        return external?placement_transform_point(rotation,{place.x,place.y,place.z},v):v;
    };
    auto axis=external?placement_transform_direction(rotation,sketch.normal()):sketch.normal();
    Vec3 origin{};
    bool defined=false;
    double extent[2]{};
    for(int i:{0,1}){
        const auto& side=i?b:a;
        if(side.operation==Op::None)continue;
        if(side.operation!=mode)return {};
        if(mode==Op::Extrusion){
            if(side.extrusion_extent!=EndCondition::Length)return {};
            extent[i]=side.length*p.side_direction_sign(i);
            continue;
        }
        if(mode!=Op::Revolution||side.rotation_extent==FeatureRotationExtent::UpTo)return {};
        Vec3 base{},direction{};
        if(auto reference=feature_axis_in_profile(owner,sketch,side)){
            if(!side.rotation_axis->available)return {};
            base=reference->point;direction=reference->direction;
            if(external){
                base=placement_transform_point(rotation,{place.x,place.y,place.z},base);
                direction=placement_transform_direction(rotation,direction);
            }
        }else{
            const auto line=std::ranges::find_if(sketch.segments,[&](const auto& l){
                return l.construction&&l.centerline&&(p.axis_segment_id.empty()||p.axis_segment_id==l.id);
            });
            if(line==sketch.segments.end())return {};
            const auto* start=sketch.find_point(line->first_point_id);
            const auto* end=sketch.find_point(line->second_point_id);
            if(!start||!end)return {};
            base=world(*start);direction=dimension_sub(world(*end),base);
        }
        if(magnitude(direction)<=1.e-9)return {};
        direction=dimension_unit(direction);
        if(defined&&(magnitude(dimension_sub(direction,axis))>1.e-10||
            magnitude(dimension_cross(dimension_sub(base,origin),axis))>1.e-8))return {};
        axis=direction;origin=base;defined=true;
        extent[i]=p.side_direction_sign(i)*(side.rotation_extent==FeatureRotationExtent::Full?
            360.:side.angle_degrees)*std::numbers::pi/180.;
    }
    const double span=extent[0]-extent[1];
    if(!std::isfinite(span)||std::abs(span)<=1.e-12)return {};
    if(mode==Op::Revolution&&std::abs(span)>2.*std::numbers::pi+1.e-12)return {};
    // Endpoints and poles of other entities are not standalone Sketch points.
    std::set<std::string> used;
    for(const auto& l:sketch.segments)used.insert({l.first_point_id,l.second_point_id});
    for(const auto& c:sketch.circles)used.insert(c.center_point_id);
    for(const auto& c:sketch.arcs)used.insert({c.center_point_id,c.start_point_id,c.end_point_id});
    for(const auto& c:sketch.ellipses)used.insert({c.center_point_id,c.major_point_id,c.minor_point_id});
    for(const auto& c:sketch.elliptical_arcs)used.insert({c.center_point_id,c.major_point_id,c.minor_point_id,c.start_point_id,c.end_point_id});
    for(const auto& c:sketch.bsplines)used.insert(c.control_point_ids.begin(),c.control_point_ids.end());
    for(const auto& t:sketch.texts)used.insert(t.anchor_point_id);
    for(const auto& t:sketch.symbols)used.insert(t.anchor_point_id);
    ViewerMesh mesh;
    for(const auto& point:sketch.points){
        if(point.construction||point.centerline||used.contains(point.id))continue;
        const auto q=world(point);
        ViewerEdge edge;
        edge.reference={owner.id,"curve:from:"+point.id,{}};
        edge.display_owner_id=owner.id;
        bool closed=false;
        if(mode==Op::Extrusion){
            edge.points={move(q,axis,extent[1]),move(q,axis,extent[0])};
            edge.measured_length=std::abs(span);
            auto& exact=edge.exact_spline.emplace();
            exact.degree=1;exact.knots={0.,0.,1.,1.};exact.poles=edge.points;
            exact.weights={1.,1.};exact.validate();
        }else{
            const auto centre=move(origin,axis,dimension_dot(dimension_sub(q,origin),axis));
            const auto x=dimension_sub(q,centre);
            auto y=dimension_cross(axis,x);
            const auto normal=external?placement_transform_direction(rotation,sketch.normal()):sketch.normal();
            if(feature_rotation_reversed(axis,x,normal))y=dimension_scale(y,-1.);
            const auto radius=magnitude(x);
            if(radius<=1.e-9)return {};
            edge.measured_length=std::abs(span)*radius;
            closed=std::abs(std::abs(span)-2.*std::numbers::pi)<1.e-12;
            const auto at=[&](double angle,double weight=1.){
                return move(move(centre,x,std::cos(angle)/weight),y,std::sin(angle)/weight);
            };
            // Rational quadratic Bezier spans of at most 90 degrees. The
            // polyline below is only a display approximation of this spline.
            auto& exact=edge.exact_spline.emplace();
            exact.degree=2;exact.knots={0.,0.,0.};
            exact.poles={at(extent[1])};exact.weights={1.};
            const int count=int(std::ceil(std::abs(span)*2./std::numbers::pi));
            const double step=span/count,w=std::cos(.5*step);
            for(int j=1;j<=count;++j){
                exact.poles.push_back(at(extent[1]+(j-.5)*step,w));
                exact.poles.push_back(at(extent[1]+j*step));
                exact.weights.insert(exact.weights.end(),{w,1.});
                exact.knots.insert(exact.knots.end(),2,double(j)/count);
            }
            exact.knots.push_back(1.);
            if(closed)exact.poles.back()=exact.poles.front();
            exact.validate();
            const int samples=std::max(4,int(std::ceil(std::abs(span)*90./std::numbers::pi)));
            for(int k=0;k<=samples;++k)edge.points.push_back(at(extent[1]+span*k/samples));
            edge.points.front()=exact.poles.front();edge.points.back()=exact.poles.back();
        }
        if(!closed)for(const auto side:{FeatureSide::Start,FeatureSide::End}){
            const auto parent=feature_side_parent_key({owner.feature_id,side,point.id});
            ViewerPoint endpoint{side==FeatureSide::Start?edge.points.front():edge.points.back(),
                {owner.id,"point:from:"+parent,{}}};
            endpoint.display_owner_id=owner.id;
            edge.edge_treatment_endpoint_references.push_back(endpoint.reference);
            mesh.points.push_back(std::move(endpoint));
        }
        mesh.edges.push_back(std::move(edge));
    }
    mesh.original_references.points=mesh.points;
    mesh.original_references.edges=mesh.edges;
    return mesh;
}
