// Native tooth-space profile swept about its authored gear axis. Only the
// rotational motion is approximated; the U section retains its rational curves.
PrimitiveData make_gear_screw_data(const Sweep3DRequest& request,const std::string& owner) {
    validate_sweep3d(request);
    const auto& law=*request.gear_screw;const auto& section=request.sections.front();
    const gp_Pnt origin(law.origin.x,law.origin.y,law.origin.z);
    const gp_Dir normal(section.profile_normal.x,section.profile_normal.y,section.profile_normal.z);
    const gp_Vec direction(normal);const gp_Ax1 axis(origin,normal);
    ExtrusionRequest profile;
    profile.outer_profile=section.profile.outer_profile;
    profile.outer_edge_source_ids=section.profile.outer_edge_source_ids;
    profile.outer_vertex_source_ids=section.profile.outer_vertex_source_ids;
    auto wires=make_body_profiles(profile,section.profile_normal);
    if(wires.size()!=1||wires.front().edges.size()!=wires.front().curve_ids.size()||
            wires.front().edges.size()!=wires.front().point_ids.size())
        throw std::runtime_error("Profile provenance group mismatch");
    auto& wire=wires.front();
    const double low=-law.negative_width-law.overrun;
    const double high=law.positive_width+law.overrun,length=high-low;
    gp_Trsf first;first.SetRotation(axis,law.rotation_at(low));
    first.SetTranslationPart(first.TranslationPart()+(direction*low).XYZ());
    transform_profile_wire(wire,first);
    const gp_Ax1 local_axis(origin.Translated(direction*low),normal);
    gp_Trsf last;last.SetRotation(local_axis,law.double_helix?
        law.rotation_at(high)-law.rotation_at(low):length*law.radians_per_length);
    last.SetTranslationPart(last.TranslationPart()+(direction*length).XYZ());
    const auto cap=profile_base({wire.wire},false);
    BRepBuilderAPI_Sewing sewing(1e-8);sewing.Add(cap);
    const auto end_cap=BRepBuilderAPI_Transform(cap,last,true).Shape();
    sewing.Add(end_cap);
    PrimitiveData data;
    if(!law.clip_to_tip) {
        data.faces.push_back({TopoDS::Face(cap),{owner,profile_cap_semantic_key("start",section.profile.region_id)}});
        data.faces.push_back({TopoDS::Face(end_cap),{owner,profile_cap_semantic_key("end",section.profile.region_id)}});
    }
    std::vector<Handle(Geom_BSplineCurve)> curves;double radius=0;
    for(const auto& edge:wire.edges) {
        double a,b;const auto original=BRep_Tool::Curve(edge,a,b);
        auto curve=GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(original,a,b));
        for(int i=curve->NbKnots()-1;i>=2;--i)if(curve->Multiplicity(i)>=curve->Degree())
            curve->RemoveKnot(i,curve->Degree()-1,1e-11);
        for(int i=1;i<=curve->NbPoles();++i)
            radius=std::max(radius,gp_Vec(origin,curve->Pole(i)).Crossed(direction).Magnitude());
        curves.push_back(std::move(curve));
    }
    const double middle=(law.positive_width-law.negative_width)*.5;
    for(unsigned half=0;half<(law.double_helix?2u:1u);++half) {
      const double start=half?middle:low;
      const double end=law.double_helix&&!half?middle:high;
      const double span=end-start;
      const auto half_axis=half?gp_Ax1(origin.Translated(direction*start),normal):local_axis;
      gp_Trsf move;
      if(half) {
          move.SetRotation(local_axis,law.rotation_at(start)-law.rotation_at(low));
          move.SetTranslationPart(move.TranslationPart()+(direction*(start-low)).XYZ());
      }
      for(std::size_t i=0;i<curves.size();++i) {
        const auto curve=half?Handle(Geom_BSplineCurve)::DownCast(curves[i]->Transformed(move)):curves[i];
        const auto bounded=bounded_screw::screw_surface(curve,half_axis,span,
            law.double_helix?law.rotation_at(end)-law.rotation_at(start):length*law.radians_per_length,
            law.surface_tolerance,radius);
        BRepBuilderAPI_MakeFace face(bounded.surface,1e-8);
        if(!face.IsDone())throw std::runtime_error("Invalid involute gear definition");
        sewing.Add(face.Face());
        const std::string side=law.double_helix?(half?":upper":":lower"):"";
        data.faces.push_back({face.Face(),{owner,"generated:"+wire.curve_ids[i]+side}});
        // The side's two longitudinal boundaries inherit actual native points.
        // Resolve by the authored endpoint, not OCCT face/edge enumeration.
        for(TopExp_Explorer it(face.Face(),TopAbs_EDGE);it.More();it.Next()) {
            const auto edge=TopoDS::Edge(it.Current());
            const auto a=BRep_Tool::Pnt(TopExp::FirstVertex(edge));
            const auto b=BRep_Tool::Pnt(TopExp::LastVertex(edge));
            if(std::abs(gp_Vec(a,b).Dot(direction))<span*.5)continue;
            for(std::size_t p=0;p<wire.edges.size();++p) {
                auto point=BRep_Tool::Pnt(TopExp::FirstVertex(wire.edges[p],true));
                if(half)point.Transform(move);
                if(std::min(point.Distance(a),point.Distance(b))<1e-7)
                    data.edges.push_back({edge,{owner,"generated:"+wire.point_ids[p]+side}});
            }
        }
      }
    }
    sewing.Perform();
    if(sewing.NbFreeEdges()!=0||sewing.NbMultipleEdges()!=0||sewing.SewedShape().ShapeType()!=TopAbs_SHELL)
        throw std::runtime_error("Invalid involute gear definition");
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(sewing.SewedShape())).Solid();
    BRepLib::SameParameter(solid,1e-8,true);
    if(!BRepLib::OrientClosedSolid(solid)||!BRepCheck_Analyzer(solid).IsValid())
        throw std::runtime_error("Invalid involute gear definition");
    const auto sewn=[&](auto& items){for(auto& item:items)
        if(sewing.IsModifiedSubShape(item.shape))item.shape=sewing.ModifiedSubShape(item.shape);};
    sewn(data.faces);sewn(data.edges);
    if(law.clip_to_tip) {
    // Clip once to the gear's finite tip cylinder before the native Cut/Pattern.
    // This bounds the tooth-space operand without changing surrounding features.
    BRepPrimAPI_MakeCylinder boundary(gp_Ax2(origin.Translated(direction*(-law.negative_width)),normal),
        law.tip_radius,law.positive_width+law.negative_width);
    std::vector<OwnedFace> caps{
        {boundary.Cylinder().BottomFace(),{owner,profile_cap_semantic_key("start",section.profile.region_id)}},
        {boundary.Cylinder().TopFace(),{owner,profile_cap_semantic_key("end",section.profile.region_id)}},
        {boundary.Cylinder().LateralFace(),{owner,"gear:tip-boundary"}}};
    BRepAlgoAPI_Common clip;set_boolean_inputs(clip,boundary.Shape(),solid);
    clip.SetNonDestructive(true);clip.SetToFillHistory(true);clip.SetFuzzyValue(1e-6);clip.Build();
    if(!clip.IsDone()||clip.HasErrors()||!BRepCheck_Analyzer(clip.Shape()).IsValid())
        throw std::runtime_error("Invalid involute gear definition");
    data.shape=clip.Shape();
    data.faces=propagate_topology(clip,data.faces,caps);
    data.edges=propagate_topology(clip,data.edges,std::vector<OwnedEdge>{});
    } else data.shape=solid;
    int solids=0;for(TopExp_Explorer it(data.shape,TopAbs_SOLID);it.More();it.Next())++solids;
    if(solids!=1)throw std::runtime_error("Invalid involute gear definition");
    data.edges=complete_boolean_edges(data.shape,data.faces,data.edges,owner,"gear-screw");
    data.vertices=complete_boolean_vertices(data.shape,data.faces,data.edges,{},owner,"gear-screw");
    return data;
}
