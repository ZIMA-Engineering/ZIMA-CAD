// An inclined terminal plane can cut away part of the neutral section.
// Both branches must then satisfy BOTH half spaces. Preserve the two authored
// operands for selection and regeneration, even where one side disappears.
struct CrossingProfile {
    std::array<FeatureGroupRequest::Child,2> branches;
    std::array<gp_Pln,2> planes; // normals point out of the retained interval
    std::array<std::string,2> regions;
};

std::pair<double,double> plane_range(const TopoDS_Shape& section,const gp_Pln& plane){
    gp_Trsf local;
    local.SetTransformation(plane.Position());
    Bnd_Box box;
    BRepBndLib::AddOptimal(BRepBuilderAPI_Transform(section,local,false).Shape(),box,false,false);
    double x,y,z,X,Y,Z;box.Get(x,y,z,X,Y,Z);
    return {z,Z};
}

template<class Resolve,class Ordered>
std::optional<CrossingProfile> crossing_profile(const FeatureGroupRequest& group,
        const Resolve& resolve,const Ordered& ordered,double tolerance){
    if(group.children.size()!=2)return {};
    const auto& children=group.children;
    const bool linear=std::holds_alternative<ExtrusionRequest>(children[0]);
    if(children[0].index()!=children[1].index()||
        (!linear&&!std::holds_alternative<RevolutionRequest>(children[0])))return {};
    CrossingProfile plan;
    std::array<gp_Dir,2> travel;
    std::array<gp_Ax1,2> axes;
    TopoDS_Shape section;
    std::string feature;
    bool crosses=false;
    for(int i:{0,1}){
        auto branch=[&]<class T>(const T& original)->bool{
            if constexpr(std::is_same_v<T,Sweep3DRequest>)return false;
            else{
                constexpr bool straight=std::is_same_v<T,ExtrusionRequest>;
                const auto parent=feature_side_parent(original.profile_region_id);
                if(!parent||parent->side!=(i?FeatureSide::Start:FeatureSide::End)||
                   (i&&parent->feature_id!=feature)||original.surface_result||
                   !original.additional_profile_regions.empty())return false;
                feature=parent->feature_id;
                const auto& limit=original.ordered_end_limit;
                if(limit&&(limit->patches.size()!=1||limit->from_target_surface))return false;
                if constexpr(straight){
                    if((!has_forward_limit(original)&&!limit)||original.draft_angle_degrees!=0||
                       original.reverse_limit||original.planar_profile||original.start_offset!=0)return false;
                }else if((!original.end_limit&&!limit)||original.cylindrical_tool_boundary||
                         original.start_angle_degrees!=0)return false;
                const auto target=[&]{
                    if(limit)return limit_view(limit->patches.front().target);
                    if constexpr(straight)return forward_limit(original);
                    else return limit_view(*original.end_limit);
                }();
                const auto exact=limit?ordered(limit).front():resolve(target);
                gp_Pln plane;
                if(exact){
                    auto support=detail::exact_planar_support(*exact,1.e-7);
                    if(!support)return false;
                    plane=*support;
                }else if(target.planar){
                    plane=gp_Pln(gp_Pnt(target.origin.x,target.origin.y,target.origin.z),
                        gp_Dir(target.normal.x,target.normal.y,target.normal.z));
                }else return false;
                auto request=original;
                Vec3 normal;
                bool mirror;
                if constexpr(straight){
                    validate_extrusion(request);
                    normal=dimension_unit(request.direction);
                    travel[i]=gp_Dir(normal.x,normal.y,normal.z);
                    if(i&&!travel[0].IsOpposite(travel[1],1.e-9))return false;
                    if(request.wall&&!request.first_cap_is_start)normal=dimension_scale(normal,-1.);
                    mirror=request.mirror_forward_limit;
                }else{
                    validate_revolution(request);
                    request=oriented_feature_revolution(request);
                    normal=request.profile_normal;
                    axes[i]=gp_Ax1(gp_Pnt(request.axis_point.x,request.axis_point.y,request.axis_point.z),
                        gp_Dir(request.axis_direction.x,request.axis_direction.y,request.axis_direction.z));
                    if(i&&(!axes[0].Direction().IsOpposite(axes[1].Direction(),1.e-9)||
                        gp_Lin(axes[0]).Distance(axes[1].Location())>1.e-8))return false;
                    mirror=request.mirror_end_limit;
                }
                if(!i){
                    std::vector<TopoDS_Wire> wires;
                    for(const auto& item:make_body_profiles(request,normal))wires.push_back(item.wire);
                    section=profile_base(wires,false);
                }
                if(mirror){
                    const auto point=BRep_Tool::Pnt(TopoDS::Vertex(TopExp_Explorer(section,TopAbs_VERTEX).Current()));
                    plane.Mirror(gp_Ax2(point,gp_Dir(normal.x,normal.y,normal.z)));
                }
                if(limit&&limit->path_correction!=0){
                    if constexpr(straight)plane.Translate(gp_Vec(travel[i])*limit->path_correction);
                    else plane.Rotate(axes[i],limit->path_correction*std::numbers::pi/180.);
                }
                if constexpr(straight){
                    const double dot=travel[i].Dot(plane.Axis().Direction());
                    if(std::abs(dot)<1.e-10)return false;
                    if(dot<0.)plane=gp_Pln(plane.Location(),plane.Axis().Direction().Reversed());
                    const auto [low,high]=plane_range(section,plane);
                    crosses|=high>tolerance&&low< -tolerance;
                    request.extent=ExtrusionRequest::Extent::Blind;
                    request.direction=dimension_scale(dimension_unit(request.direction),std::max(0.,-low/std::abs(dot))+1.);
                    request.mirror_forward_limit=false;
                }else{
                    // Require one unambiguous local root for every circular
                    // trajectory. Opposite signs at +/-90 prove a single
                    // crossing of a sinusoid over this half turn.
                    const auto at=[&](double angle){
                        gp_Trsf t;t.SetRotation(axes[i],angle);
                        return plane_range(BRepBuilderAPI_Transform(section,t,false).Shape(),plane);
                    };
                    const auto plus=at(.5*std::numbers::pi),minus=at(-.5*std::numbers::pi);
                    if(plus.second< -tolerance&&minus.first>tolerance)plane=gp_Pln(plane.Location(),plane.Axis().Direction().Reversed());
                    else if(!(plus.first>tolerance&&minus.second< -tolerance))return false;
                    const auto [low,high]=plane_range(section,plane);
                    crosses|=high>tolerance&&low< -tolerance;
                    request.end_limit.reset();request.mirror_end_limit=false;request.angle_degrees=90.;
                }
                request.ordered_end_limit.reset();
                plan.regions[i]=original.profile_region_id;
                plan.planes[i]=plane;
                plan.branches[i]=std::move(request);
                return true;
            }
        };
        if(!std::visit(branch,children[i]))return {};
    }
    if(!crosses)return {};
    return plan;
}

PrimitiveData clipped_branch(const CrossingProfile& plan,std::size_t index,
        const std::string& owner,double tolerance){
    auto data=std::visit([&](const auto& r)->PrimitiveData{
        using T=std::decay_t<decltype(r)>;
        if constexpr(std::is_same_v<T,ExtrusionRequest>)return make_extrusion_data(r,owner);
        else if constexpr(std::is_same_v<T,RevolutionRequest>)return make_revolution_data(r,owner);
        else throw std::logic_error("Invalid clipped branch");
    },plan.branches.at(index));
    // The overrun is temporary. Do not publish fictitious overrun endpoints.
    data.profile_references={};
    for(int i:{0,1}){
        const auto& plane=plan.planes[i];
        const gp_Pnt keep=plane.Location().Translated(-gp_Vec(plane.Axis().Direction()));
        const auto key=profile_cap_semantic_key(i?"start":"end",plan.regions[i]);
        const auto face=BRepBuilderAPI_MakeFace(plane,-5'000'000.,5'000'000.,-5'000'000.,5'000'000.).Face();
        clip_profile_half_space(data,face,keep,owner,{owner,key,{}},tolerance);
        if(!TopExp_Explorer(data.shape,TopAbs_SOLID).More())return {};
    }
    // A cap/cap intersection can comprise several disjoint pieces on a
    // hollow section. Recover each descendant from exact analytic adjacency.
    data.edges=complete_boolean_edges(data.shape,data.faces,data.edges,owner,"add",{},data.vertices);
    data.vertices=complete_boolean_vertices(data.shape,data.faces,data.edges,data.vertices,owner,"add");
    return data;
}
