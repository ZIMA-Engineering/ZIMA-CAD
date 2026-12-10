// Restrict only the rotary operand to its exact authored support cylinder.
// This runs during explicit calculation, before combining it with the straight
// branch or replaying the tooth pattern. Display tessellation is never input.
void clip_rotary_tool(PrimitiveData& result,const CylindricalToolBoundary& boundary,
        const std::string& owner,const std::string& region) {
    if(!std::isfinite(boundary.radius)||boundary.radius<=Precision::Confusion())
        throw std::invalid_argument("Invalid cylindrical tool boundary");
    const gp_Pnt origin(boundary.origin.x,boundary.origin.y,boundary.origin.z);
    const gp_Dir axis(boundary.axis.x,boundary.axis.y,boundary.axis.z);
    const gp_Vec direction(axis);
    Bnd_Box bounds;BRepBndLib::Add(result.shape,bounds);
    double x0,y0,z0,x1,y1,z1;bounds.Get(x0,y0,z0,x1,y1,z1);
    double low=std::numeric_limits<double>::max(),high=-low;
    for(double x:{x0,x1})for(double y:{y0,y1})for(double z:{z0,z1}) {
        const auto coordinate=gp_Vec(origin,gp_Pnt(x,y,z)).Dot(direction);
        low=std::min(low,coordinate);high=std::max(high,coordinate);
    }
    const double margin=std::max(1.,(high-low)*1.e-6);
    BRepPrimAPI_MakeCylinder cylinder(gp_Ax2(origin.Translated(direction*(low-margin)),axis),
        boundary.radius,high-low+2*margin);
    const auto tool=cylinder.Shape();
    std::vector<OwnedFace> tool_faces;
    const std::string key="rotary-tool:boundary:"+region;
    for(TopExp_Explorer face(tool,TopAbs_FACE);face.More();face.Next())
        if(BRepAdaptor_Surface(TopoDS::Face(face.Current())).GetType()==GeomAbs_Cylinder)
            tool_faces.push_back({face.Current(),{owner,key,{}}});
    const auto apply=[&](auto& operation) {
        set_boolean_inputs(operation,result.shape,tool);
        operation.SetFuzzyValue(Precision::Confusion());operation.SetToFillHistory(true);operation.Build();
        if(!operation.IsDone()||operation.Shape().IsNull()||
                !BRepCheck_Analyzer(operation.Shape(),true,false,true).IsValid()||
                !TopExp_Explorer(operation.Shape(),TopAbs_SOLID).More())
            throw std::runtime_error("Cylindrical tool trimming produced no valid solid");
        const auto shape=operation.Shape();
        auto faces=propagate_topology(operation,result.faces,tool_faces);
        auto edges=propagate_topology(operation,result.edges,{});
        auto vertices=propagate_topology(operation,result.vertices,{});
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> present;TopExp::MapShapes(shape,present);
        const auto absent=[&](const auto& item){return !present.Contains(item.shape);};
        std::erase_if(faces,absent);std::erase_if(edges,absent);std::erase_if(vertices,absent);
        // Intersection edges/vertices inherit the adjacent authored face IDs.
        // Kernel enumeration, point coordinates and tessellation never name them.
        edges=complete_boolean_edges(shape,faces,edges,owner,"rotary-tool");
        vertices=complete_boolean_vertices(shape,faces,edges,vertices,owner,"rotary-tool");
        result.shape=shape;result.faces=std::move(faces);result.edges=std::move(edges);result.vertices=std::move(vertices);
    };
    if(boundary.keep_inside){BRepAlgoAPI_Common operation;apply(operation);}
    else {BRepAlgoAPI_Cut operation;apply(operation);}
}
