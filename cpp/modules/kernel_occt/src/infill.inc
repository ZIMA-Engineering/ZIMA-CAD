// Clip disjoint, closed voids to the inward offset. The centres are measured
// in the placed frame, never in the changing bounds of the input solid.
bool infill_core_too_thin(const TopoDS_Shape& solid,double wall,double tolerance){
    Bnd_Box b;BRepBndLib::AddOptimal(solid,b,false,false);
    double x,y,z,X,Y,Z;b.Get(x,y,z,X,Y,Z);
    return std::min({X-x,Y-y,Z-z})<=2.*wall+tolerance;
}

TopoDS_Shape infill_cavities(const TopoDS_Shape& core,const InfillGrid& grid,
        std::vector<OwnedFace>& faces,const std::string& owner,double tolerance){
    const gp_Pnt origin(grid.origin.x,grid.origin.y,grid.origin.z);
    const gp_Vec u(grid.x.x,grid.x.y,grid.x.z),v(grid.y.x,grid.y.y,grid.y.z);
    if(std::abs(u.SquareMagnitude()-1.)>1.e-8||std::abs(v.SquareMagnitude()-1.)>1.e-8||std::abs(u.Dot(v))>1.e-8)
        throw std::invalid_argument("Invalid internal infill parameters");
    const auto w=u.Crossed(v);
    Bnd_Box bounds;BRepBndLib::AddOptimal(core,bounds,false,false);
    double x,y,z,X,Y,Z;bounds.Get(x,y,z,X,Y,Z);
    Bnd_Box local;
    for(auto a:{x,X})for(auto b:{y,Y})for(auto c:{z,Z}){
        const gp_Vec d(origin,gp_Pnt(a,b,c));
        local.Add(gp_Pnt(d.Dot(u),d.Dot(v),d.Dot(w)));
    }
    local.Get(x,y,z,X,Y,Z);
    BRep_Builder builder;
    TopoDS_Compound cavities;builder.MakeCompound(cavities);
    std::vector<OwnedFace> clipped;
    const bool ribs=grid.parameters.pattern==InfillPattern::Ribs;
    const double margin=std::max(1.,10.*tolerance);
    infill_cells(grid.parameters,x,ribs?y-margin:y,X,ribs?Y+margin:Y,
        [&](long long i,long long j,const std::vector<Vec3>& points){
            BRepBuilderAPI_MakePolygon polygon;
            for(const auto& p:points)polygon.Add(origin.Translated(u*p.x+v*p.y+w*(z-margin)));
            polygon.Close();
            const auto base=BRepBuilderAPI_MakeFace(polygon.Wire(),true).Face();
            BRepPrimAPI_MakePrism tool(base,w*(Z-z+2.*margin));
            BRepAlgoAPI_Common clip;
            set_boolean_inputs(clip,core,tool.Shape());
            clip.SetNonDestructive(true);clip.SetToFillHistory(true);clip.SetFuzzyValue(tolerance);
            clip.Build();
            if(!clip.IsDone()||clip.Shape().IsNull())throw std::runtime_error("Internal infill calculation failed");
            TopExp_Explorer pieces(clip.Shape(),TopAbs_SOLID);
            if(!pieces.More())return;
            TopoDS_Compound cell;builder.MakeCompound(cell);
            for(;pieces.More();pieces.Next()){
                builder.Add(cell,pieces.Current());
                builder.Add(cavities,pieces.Current());
            }
            const auto key="infill:"+std::to_string(int(grid.parameters.pattern))+":"+
                std::to_string(i)+":"+std::to_string(j)+":";
            auto inputs=faces;
            for(auto& face:inputs){
                face.reference.semantic_key=key+encoded_topology_reference(face.reference);
                face.reference.owner_id=owner;
            }
            int side=0;
            for(TopExp_Explorer edges(base,TopAbs_EDGE);edges.More();edges.Next(),++side){
                for(const auto& face:tool.Generated(edges.Current()))
                    if(face.ShapeType()==TopAbs_FACE)
                        inputs.push_back({face,{owner,key+"side:"+std::to_string(side),{}}});
            }
            auto result=shell_result_faces(clip,cell,inputs,{},{},owner,key+"face");
            clipped.insert(clipped.end(),result.begin(),result.end());
        });
    faces=std::move(clipped);
    return cavities;
}
