// Calculate the finite cutting tool only on explicit modeling confirmation.
// Every face role is defined by the authored pitch, period and profile segment.
PrimitiveData make_modeled_thread_tool(const ThreadSurfaceRequest& request,
        bool external,const std::string& owner,double tolerance) {
    auto threaded=modeled_thread::make_solid(request.nominal_radius,request.root_radius,
        request.pitch,request.length,external,
        request.profile==ThreadSurfaceRequest::Profile::Whitworth,request.left_hand);
    PrimitiveData data;data.shape=std::move(threaded.shape);
    for(auto& face:threaded.faces)data.faces.push_back({std::move(face.shape),{owner,std::move(face.role)}});
    const auto combine=[&]<class Algorithm>(Algorithm& operation,PrimitiveData& first,
            const PrimitiveData& second) {
        set_boolean_inputs(operation,first.shape,second.shape);
        operation.SetNonDestructive(true);operation.SetToFillHistory(true);
        operation.SetFuzzyValue(std::max(1e-7,tolerance));operation.Build();
        if(!operation.IsDone()||operation.HasErrors()||operation.Shape().IsNull()||
                !TopExp_Explorer(operation.Shape(),TopAbs_SOLID).More()||
                !BRepCheck_Analyzer(operation.Shape(),true).IsValid())
            throw std::runtime_error("Cannot calculate modeled thread boundary");
        first.faces=propagate_topology(operation,first.faces,second.faces);
        first.shape=operation.Shape();
    };
    const auto cylinder=[&](double radius,double start,double length,const std::string& role) {
        BRepPrimAPI_MakeCylinder primitive(gp_Ax2(gp_Pnt(0,0,start),gp_Dir(0,0,1)),radius,length);
        PrimitiveData value;value.shape=primitive.Shape();
        value.faces={{primitive.Cylinder().BottomFace(),{owner,role+":start"}},
            {primitive.Cylinder().TopFace(),{owner,role+":end"}},
            {primitive.Cylinder().LateralFace(),{owner,role+":side"}}};
        return value;
    };
    const auto cone=[&](double first,double last,double start,double length,const std::string& role) {
        BRepPrimAPI_MakeCone primitive(gp_Ax2(gp_Pnt(0,0,start),gp_Dir(0,0,1)),first,last,length);
        PrimitiveData value;value.shape=primitive.Shape();
        value.faces={{primitive.Cone().BottomFace(),{owner,role+":start"}},
            {primitive.Cone().TopFace(),{owner,role+":end"}},
            {primitive.Cone().LateralFace(),{owner,role+":side"}}};
        // Keep the cone exact, but express its lateral surface rationally.
        // The analytic cone/helicoidal BSpline intersection can silently omit
        // the ascending runout in OCCT. Rational conversion preserves the
        // authored cone equation and supplies a reliable surface intersection.
        // The descending outside runout retains its analytic representation:
        // its tangent rounded crest is not robust under rational Fuse.
        if(!external||first<last) {
            BRepBuilderAPI_NurbsConvert rational(value.shape,true);
            for(auto& face:value.faces)face.shape=rational.ModifiedShape(face.shape);
            value.shape=rational.Shape();
        }
        return value;
    };
    const double start_runout=std::clamp(request.runout_start,0.,request.length);
    const double end_runout=std::clamp(request.runout_end,0.,request.length);
    if(start_runout+end_runout>request.length+1e-9)
        throw std::runtime_error("Thread runouts overlap");
    const double full_length=request.length-start_runout-end_runout;
    if(start_runout>1e-9||end_runout>1e-9) {
        // Intersect each finite axial interval independently. A single Common
        // against the complete tangent envelope can silently drop a rounded
        // thread. The exact interval planes retain every authored screw face;
        // their temporary caps disappear when the portions are joined.
        const auto interval=[&](double start,double length,const std::string& role) {
            auto portion=data;
            const auto slab=cylinder(request.nominal_radius+1,start,length,role);
            BRepAlgoAPI_Common clip;combine(clip,portion,slab);
            return portion;
        };
        PrimitiveData bounded;
        const auto append=[&](PrimitiveData value) {
            if(bounded.shape.IsNull())bounded=std::move(value);
            else {BRepAlgoAPI_Fuse fuse;combine(fuse,bounded,value);}
        };
        if(full_length>1e-9)append(interval(start_runout,full_length,"thread:modeled:full-profile"));
        for(bool end:{false,true}) {
            const double length=end?end_runout:start_runout;
            if(length<=1e-9)continue;
            const double start=end?request.length-end_runout:0;
            const std::string role=end?"thread:modeled:runout:end":"thread:modeled:runout:start";
            auto portion=interval(start,length,role+":interval");
            const auto limit=cone(external!=end?request.nominal_radius:request.root_radius,
                external!=end?request.root_radius:request.nominal_radius,start,length,role);
            if(external) {BRepAlgoAPI_Fuse fuse;combine(fuse,portion,limit);}
            else {BRepAlgoAPI_Common common;combine(common,portion,limit);}
            append(std::move(portion));
        }
        data=std::move(bounded);
    }
    if(external) {
        auto outside=cylinder(request.nominal_radius,0,request.length,"thread:modeled:tool");
        BRepAlgoAPI_Cut cut;combine(cut,outside,data);data=std::move(outside);
    }
    gp_Trsf transform;
    const gp_Pnt origin(request.origin.x+request.axis_direction.x*request.start_offset,
        request.origin.y+request.axis_direction.y*request.start_offset,
        request.origin.z+request.axis_direction.z*request.start_offset);
    transform.SetDisplacement(gp_Ax3{},gp_Ax3(origin,
        gp_Dir(request.axis_direction.x,request.axis_direction.y,request.axis_direction.z),
        gp_Dir(request.radial_direction.x,request.radial_direction.y,request.radial_direction.z)));
    // Boolean history can retain an unchanged ancestor which no longer belongs
    // to the final cutting tool (in particular a coincident runout cap). Only
    // transform surviving faces; discarded ancestors cannot own a tool face.
    NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> tool_faces;
    TopExp::MapShapes(data.shape,TopAbs_FACE,tool_faces);
    std::erase_if(data.faces,[&](const auto& face){return !tool_faces.Contains(face.shape);});
    BRepBuilderAPI_Transform placed(data.shape,transform,true);
    for(auto& face:data.faces)face.shape=placed.ModifiedShape(face.shape);
    data.shape=placed.Shape();
    if(request.end_plane_origin) {
        const auto p=*request.end_plane_origin,n=request.end_plane_normal;
        const gp_Dir normal(n.x,n.y,n.z);
        BRepBuilderAPI_MakeFace face(gp_Pln(gp_Pnt(p.x,p.y,p.z),normal),-5e6,5e6,-5e6,5e6);
        const double side=n.x*request.axis_direction.x+n.y*request.axis_direction.y+n.z*request.axis_direction.z;
        const double sign=std::copysign(1.,side);
        BRepPrimAPI_MakeHalfSpace half(face.Face(),gp_Pnt(p.x-sign*normal.X(),p.y-sign*normal.Y(),p.z-sign*normal.Z()));
        PrimitiveData boundary;boundary.shape=half.Solid();
        boundary.faces={{face.Face(),{owner,"thread:modeled:termination"}}};
        BRepAlgoAPI_Common clip;combine(clip,data,boundary);
    }
    data.edges=complete_boolean_edges(data.shape,data.faces,{},owner,"modeled-thread");
    data.vertices=complete_boolean_vertices(data.shape,data.faces,data.edges,{},owner,"modeled-thread");
    return data;
}
