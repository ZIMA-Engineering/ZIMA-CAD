// A hem is a material return swept on a boundary of the selected skin.
// The face and its oriented coedge define the material side at each station.
PrimitiveData panel_hem_data(const SurfaceThickenRequest& request,const std::string& owner,
        const TopoDS_Shape& body,const std::vector<OwnedFace>& faces,const std::vector<OwnedEdge>& edges) {
    constexpr auto missing="Select the outer skin and one of its boundary edges.";
    constexpr auto failed="The hem cannot follow this edge. Check the bend radius and the section.";
    if(body.IsNull()||!request.hem)throw std::invalid_argument(missing);
    const auto& definition=*request.hem;
    const auto spans=panel_hem_section(definition,request.thickness);
    TopoDS_Face skin;
    TopoDS_Edge rim;
    for(const auto& f:faces)if(same_face_identity(f.reference,request.face)) {
        for(TopExp_Explorer face(body,TopAbs_FACE);face.More();face.Next())if(face.Current().IsSame(f.shape)){
            const auto candidate=TopoDS::Face(face.Current());
            for(TopExp_Explorer edge(candidate,TopAbs_EDGE);edge.More();edge.Next()){
                const auto e=TopoDS::Edge(edge.Current());
                if(!std::ranges::any_of(edges,[&](const auto& source){
                    return source.reference==definition.edge&&e.IsSame(source.shape);}))continue;
                if(!rim.IsNull()&&(!rim.IsSame(e)||!skin.IsSame(candidate)))throw std::invalid_argument(missing);
                skin=candidate;rim=e;
            }
        }
    }
    if(rim.IsNull()||BRep_Tool::IsClosed(rim,skin)||BRep_Tool::Degenerated(rim))
        throw std::invalid_argument(missing);
    const bool reversed=rim.Orientation()==TopAbs_REVERSED;
    rim.Orientation(TopAbs_FORWARD);
    BRepAdaptor_Curve rail(rim);
    BRepAdaptor_Surface surface(skin);
    double first,last;
    const auto uv=BRep_Tool::CurveOnSurface(rim,skin,first,last);
    if(uv.IsNull())throw std::invalid_argument(missing);
    const auto uv0=uv->Value(first);
    gp_Pnt base;gp_Vec along,du,dv;
    rail.D1(rail.FirstParameter(),base,along);
    gp_Pnt support;
    surface.D1(uv0.X(),uv0.Y(),support,du,dv);
    if(!base.IsEqual(support,request.tolerance)||along.SquareMagnitude()<1.e-20||
       du.Crossed(dv).SquareMagnitude()<1.e-20)throw std::invalid_argument(failed);
    gp_Vec outward=du.Crossed(dv).Normalized();
    if(skin.Orientation()==TopAbs_REVERSED)outward.Reverse();
    const auto x=outward.Crossed(reversed?-along:along).Normalized();
    const auto world=[&](Vec3 p){return base.Translated(x*p.x-outward*p.y);};
    BRepBuilderAPI_MakeWire wire;
    std::vector<TopoDS_Edge> section;
    for(const auto& span:spans){
        const auto a=world(span.first),b=world(span.last);
        auto edge=span.arc_mid?
            BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(a,world(*span.arc_mid),b).Value()).Edge():
            BRepBuilderAPI_MakeEdge(a,b).Edge();
        wire.Add(edge);
        if(!wire.IsDone())throw std::invalid_argument(failed);
        section.push_back(wire.Edge());
    }
    const auto profile=wire.Wire();
    const auto publish=[&](auto& builder){
        PrimitiveData result;
        result.shape=builder.Shape();
        if(result.shape.IsNull()||!BRepCheck_Analyzer(result.shape,true,false,true).IsValid())
            throw std::invalid_argument(failed);
        for(std::size_t i=0;i<spans.size();++i) {
            const auto& generated=builder.Generated(section[i]);
            for(NCollection_List<TopoDS_Shape>::Iterator it(generated);it.More();it.Next()){
                if(it.Value().ShapeType()!=TopAbs_FACE)continue;
                result.faces.push_back({it.Value(),{owner,"hem:"+spans[i].key,{}}});
            }
        }
        // Caps are located by the shared start/end cross-section edge.
        for(TopExp_Explorer it(result.shape,TopAbs_FACE);it.More();it.Next()){
            const auto& cap=it.Current();
            if(std::ranges::any_of(result.faces,[&](const auto& x){return x.shape.IsSame(cap);}))continue;
            const auto matches=[&](const TopoDS_Shape& end){
                if(end.IsNull())return false;
                for(TopExp_Explorer a(end,TopAbs_EDGE);a.More();a.Next())
                    for(TopExp_Explorer b(cap,TopAbs_EDGE);b.More();b.Next())
                        if(a.Current().IsSame(b.Current()))return true;
                return false;
            };
            const bool start=matches(builder.FirstShape()),finish=matches(builder.LastShape());
            if(start==finish)throw std::invalid_argument(failed);
            result.faces.push_back({cap,{owner,start?"hem:start":"hem:end",{}}});
        }
        result.edges=complete_boolean_edges(result.shape,result.faces,{},owner,"hem");
        result.vertices=complete_boolean_vertices(result.shape,result.faces,result.edges,{},owner,"hem");
        return result;
    };
    // Boundary surfaces can represent an exact plane as a B-spline.
    const bool planar=surface.GetType()==GeomAbs_Plane||
        ((rail.GetType()==GeomAbs_Line||rail.GetType()==GeomAbs_Circle)&&
         detail::exact_planar_support(skin,1.e-7).has_value());
    if(rail.GetType()==GeomAbs_Line&&planar) {
        BRepPrimAPI_MakePrism prism(BRepBuilderAPI_MakeFace(profile,true).Face(),
            gp_Vec(base,rail.Value(rail.LastParameter())),false,true);
        if(!prism.IsDone())throw std::invalid_argument(failed);
        return publish(prism);
    }
    if(rail.GetType()==GeomAbs_Circle){
        const auto axis=rail.Circle().Axis();
        // On a surface of revolution the normal rotates exactly with its rim.
        // Revolving the section also avoids a closure seam in a periodic sweep.
        const auto coaxial=[&](const gp_Ax1& other){
            return axis.Direction().IsParallel(other.Direction(),1.e-10)&&
                gp_Lin(axis).Distance(other.Location())<1.e-7;
        };
        if(planar||
            (surface.GetType()==GeomAbs_Cylinder&&coaxial(surface.Cylinder().Axis()))||
            (surface.GetType()==GeomAbs_Cone&&coaxial(surface.Cone().Axis()))||
            (surface.GetType()==GeomAbs_Sphere&&gp_Lin(axis).Distance(surface.Sphere().Location())<1.e-7)) {
            // Copy the profile so that a full turn preserves Generated()
            // for the closing root edge as well as both bend radii.
            BRepPrimAPI_MakeRevol revol(BRepBuilderAPI_MakeFace(profile,true).Face(),
                axis,rail.LastParameter()-rail.FirstParameter(),true);
            if(!revol.IsDone())throw std::invalid_argument(failed);
            return publish(revol);
        }
    }
    // OCCT contact mode transports the frame with the local skin normal.
    // A fixed-binormal fallback would give a different opening on a curved panel.
    BRepOffsetAPI_MakePipeShell pipe(BRepBuilderAPI_MakeWire(rim).Wire());
    if(!pipe.SetMode(skin))throw std::invalid_argument(failed);
    pipe.SetTolerance(request.tolerance*.5,request.tolerance*.5,1.e-7);
    pipe.Add(profile,false,false);
    pipe.Build();
    if(!pipe.IsDone()||!pipe.MakeSolid())throw std::invalid_argument(failed);
    return publish(pipe);
}
