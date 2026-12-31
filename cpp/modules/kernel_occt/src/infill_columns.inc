#include "infill_prism.inc"

// Bound the whole voxel against a face, including its trimmed domain.
// The support test is deliberately one-sided. Uncertain voxels stay solid.
struct InfillBoundary {
    Bnd_Box bounds;
    gp_Pnt origin;
    gp_Vec axis;
    double radius{};
    GeomAbs_SurfaceType kind;

    bool touches(const Bnd_Box& voxel,const gp_Pnt& centre,const std::vector<gp_Vec>& offsets,double wall)const{
        if(bounds.IsOut(voxel))return false;
        const auto support=[&](const gp_Vec& n){
            double reach=0.;
            for(const auto& offset:offsets)reach=std::max(reach,-n.Dot(offset));
            return reach;
        };
        auto d=gp_Vec(origin,centre);
        if(kind==GeomAbs_Plane){
            const auto distance=d.Dot(axis);
            return std::abs(distance)<=wall+support(distance<0.?-axis:axis);
        }
        if(kind==GeomAbs_Cylinder)d-=axis*d.Dot(axis);
        const double r=d.Magnitude();
        if(r>radius+wall&&r>radius+wall+support(d/r))return false;
        // A clipped edge can be tangent to a hole even when the centroid
        // direction is oblique. Check the separating edge normals as well.
        if(kind==GeomAbs_Cylinder&&r>radius+wall){
            for(std::size_t k=0;k<offsets.size();k+=2){
                auto normal=axis.Crossed(offsets[(k+2)%offsets.size()]-offsets[k]);
                const double length=normal.Magnitude();
                if(length<1.e-10)continue;
                normal/=length;
                if(normal.Dot(d)<0.)normal.Reverse();
                if(normal.Dot(d)>radius+wall+support(normal))return false;
            }
        }
        if(r>=radius-wall)return true;
        const auto limit=(radius-wall)*(radius-wall);
        for(const auto& offset:offsets){
            auto q=d+offset;
            if(kind==GeomAbs_Cylinder)q-=axis*q.Dot(axis);
            if(q.SquareMagnitude()>=limit)return true;
        }
        return false;
    }
};

// Pack consecutive free voxels into one closed pocket. A convex prism
// admits a direct polygon clip with no sampling or Boolean operations.
// Unsupported surfaces take the ordinary inward-offset path.
std::optional<TopoDS_Shape> infill_columns(const TopoDS_Shape& solid,const InfillGrid& grid,
        const std::vector<OwnedFace>& faces,std::vector<OwnedFace>& pockets,
        std::vector<OwnedEdge>& edges,std::vector<OwnedVertex>& vertices,
        const std::string& owner,double tolerance,TopoDS_Compound& voids,double volume,
        const std::string& region){
    const gp_Pnt origin(grid.origin.x,grid.origin.y,grid.origin.z);
    const gp_Vec u(grid.x.x,grid.x.y,grid.x.z),v(grid.y.x,grid.y.y,grid.y.z);
    if(std::abs(u.SquareMagnitude()-1.)>1.e-8||std::abs(v.SquareMagnitude()-1.)>1.e-8||std::abs(u.Dot(v))>1.e-8)
        throw std::invalid_argument("Invalid internal infill parameters");
    const auto w=u.Crossed(v);
    const auto& p=grid.parameters;
    Bnd_Box bounds;BRepBndLib::AddOptimal(solid,bounds,false,false);
    double x,y,z,X,Y,Z;bounds.Get(x,y,z,X,Y,Z);
    Bnd_Box local;
    for(auto a:{x,X})for(auto b:{y,Y})for(auto c:{z,Z}){
        const gp_Vec d(origin,gp_Pnt(a,b,c));
        local.Add(gp_Pnt(d.Dot(u),d.Dot(v),d.Dot(w)));
    }
    auto prism=InfillPrism::detect(solid,faces,origin,u,v,w);
    // Imported or trimmed boxes may have spline edges. Six axis-aligned
    // planar faces enclosing their entire bounding volume are still a box.
    const double box_volume=(X-x)*(Y-y)*(Z-z);
    if(!prism&&w.Crossed(gp_Vec(0,0,1)).Magnitude()<1.e-12&&
       std::abs(volume-box_volume)<box_volume*1.e-12){
        int count=0;
        for(TopExp_Explorer fi(solid,TopAbs_FACE);fi.More();fi.Next()){
            const BRepAdaptor_Surface s(TopoDS::Face(fi.Current()));
            if(s.GetType()!=GeomAbs_Plane){count=0;break;}
            const auto n=s.Plane().Axis().Direction();
            if(std::max({std::abs(n.X()),std::abs(n.Y()),std::abs(n.Z())})<1.-1.e-14){count=0;break;}
            ++count;
        }
        if(count==6){
            prism.emplace();
            prism->low=(z-origin.Z())*w.Z();prism->high=(Z-origin.Z())*w.Z();
            if(prism->low>prism->high)std::swap(prism->low,prism->high);
            prism->planes={{-u.X(),-v.X(),origin.X()-x,"x-"}, {u.X(),v.X(),X-origin.X(),"x+"},
                           {-u.Y(),-v.Y(),origin.Y()-y,"y-"}, {u.Y(),v.Y(),Y-origin.Y(),"y+"}};
        }
    }
    InfillPrism section;
    struct Bore{double x,y,r;std::string key;};
    std::vector<Bore> bores;
    if(!prism&&w.Crossed(gp_Vec(0,0,1)).Magnitude()<1.e-12)
        section.planes={{-u.X(),-v.X(),origin.X()-x-p.wall,"x-"}, {u.X(),v.X(),X-origin.X()-p.wall,"x+"},
                        {-u.Y(),-v.Y(),origin.Y()-y-p.wall,"y-"}, {u.Y(),v.Y(),Y-origin.Y()-p.wall,"y+"}};
    local.Get(x,y,z,X,Y,Z);
    std::vector<InfillBoundary> skin;
    BRepClass3d_SolidClassifier classifier;
    if(prism){
        for(auto& plane:prism->planes)plane.c-=p.wall;
        prism->low+=p.wall;prism->high-=p.wall;
        if(prism->high-prism->low<=tolerance)return solid;
    }else{
        if(p.pattern==InfillPattern::Ribs)return {};
        classifier.Load(solid);
        for(TopExp_Explorer it(solid,TopAbs_FACE);it.More();it.Next()){
            const BRepAdaptor_Surface surface(TopoDS::Face(it.Current()));
            InfillBoundary b;
            b.kind=surface.GetType();
            if(b.kind==GeomAbs_Plane){
                b.origin=surface.Plane().Location();b.axis=gp_Vec(surface.Plane().Axis().Direction());
            }else if(b.kind==GeomAbs_Cylinder){
                b.origin=surface.Cylinder().Location();b.axis=gp_Vec(surface.Cylinder().Axis().Direction());
                b.radius=surface.Cylinder().Radius();
                // Pre-clip through bores with a supporting tangent. For an
                // outer cylinder use chords inside the requested clearance.
                // The independent 3D test below still checks every candidate.
                if(b.axis.Crossed(w).Magnitude()<1.e-12&&surface.LastUParameter()-surface.FirstUParameter()>6.28318&&
                   surface.LastVParameter()-surface.FirstVParameter()>=Z-z-1.e-6){
                    const gp_Vec centre(origin,b.origin);
                    const double a=centre.Dot(u),c=centre.Dot(v);
                    const auto face=std::ranges::find_if(faces,[&](const auto& f){return f.shape.IsSame(it.Current());});
                    if(face!=faces.end()){
                        const auto key="round:"+encoded_topology_reference(face->reference);
                        const bool inward=(it.Current().Orientation()==TopAbs_REVERSED)==surface.Cylinder().Position().Direct();
                        if(inward)bores.push_back({a,c,b.radius+p.wall,key});
                        else for(int k=0;k<32;++k){
                            const auto angle=k*std::numbers::pi/16.;
                            const double nx=std::cos(angle),ny=std::sin(angle);
                            section.planes.push_back({nx,ny,nx*a+ny*c+(b.radius-p.wall)*std::cos(std::numbers::pi/32.),
                                                      key+":"+std::to_string(k)});
                        }
                    }
                }
            }else if(b.kind==GeomAbs_Sphere){
                b.origin=surface.Sphere().Location();b.radius=surface.Sphere().Radius();
            }else return {};
            BRepBndLib::AddOptimal(it.Current(),b.bounds,false,false);
            b.bounds.Enlarge(p.wall+tolerance);
            skin.push_back(b);
        }
    }
    BRep_Builder builder;
    builder.MakeCompound(voids);
    TopoDS_Solid result;builder.MakeSolid(result);
    for(TopoDS_Iterator it(solid);it.More();it.Next())builder.Add(result,it.Value());
    const auto step=std::min(p.pitch/6.,std::max(.25,p.wall*.5));
    if(!prism&&(Z-z)/step>4096.)return {};
    const auto slices=prism?1:std::max(1,int(std::ceil((Z-z)/step)));
    const auto dz=(Z-z)/slices;
    const bool ribs=p.pattern==InfillPattern::Ribs;
    infill_cells(p,x,ribs?y-1.:y,X,ribs?Y+1.:Y,[&](long long i,long long j,const std::vector<Vec3>& cell){
        const auto count=section.planes.size();
        if(!bores.empty()){
            const double a=(cell[0].x+cell[cell.size()/2].x)*.5;
            const double b=(cell[0].y+cell[cell.size()/2].y)*.5;
            for(const auto& hole:bores){
                const double dx=hole.x-a,dy=hole.y-b,d=std::hypot(dx,dy);
                if(d>hole.r+p.pitch||d<1.e-9)continue;
                section.planes.push_back({dx/d,dy/d,(dx*hole.x+dy*hole.y)/d-hole.r,hole.key});
            }
        }
        const auto points=prism?prism->clip(cell):section.clip(cell);
        section.planes.resize(count);
        if(points.size()<3)return;
        const auto make_pocket=[&](double low,double high,const std::string& interval){
            const auto key="infill:"+region+std::to_string(int(p.pattern))+":"+std::to_string(i)+":"+
                std::to_string(j)+":"+interval+":";
            BRepBuilderAPI_MakePolygon poly;
            std::vector<TopoDS_Edge> sides;
            for(const auto& q:points){
                poly.Add(origin.Translated(u*q.x+v*q.y+w*low));
                if(&q!=&points.front())sides.push_back(poly.Edge());
            }
            poly.Close();sides.push_back(poly.Edge());
            BRepPrimAPI_MakePrism tool(BRepBuilderAPI_MakeFace(poly.Wire(),true).Face(),w*(high-low));
            TopExp_Explorer shells(tool.Shape(),TopAbs_SHELL);
            if(!shells.More())throw std::runtime_error("Internal infill calculation failed");
            builder.Add(result,shells.Current().Reversed());
            builder.Add(voids,shells.Current().Reversed());
            pockets.push_back({tool.FirstShape().Reversed(),{owner,key+"base",{}}});
            pockets.push_back({tool.LastShape().Reversed(),{owner,key+"cap",{}}});
            for(std::size_t k=0;k<sides.size();++k){
                const auto side=key+points[(k+1)%points.size()].incoming;
                for(const auto& face:tool.Generated(sides[k]))
                    if(face.ShapeType()==TopAbs_FACE)
                        pockets.push_back({face.Reversed(),{owner,side,{}}});
                edges.push_back({tool.FirstShape(sides[k]),{owner,side+":base",{}}});
                edges.push_back({tool.LastShape(sides[k]),{owner,side+":cap",{}}});
                const auto corner=side+":"+points[k].incoming;
                const auto vertex=TopExp::FirstVertex(sides[k],true);
                for(const auto& edge:tool.Generated(vertex))
                    if(edge.ShapeType()==TopAbs_EDGE)edges.push_back({edge,{owner,corner,{}}});
                vertices.push_back({tool.FirstShape(vertex),{owner,corner+":base",{}}});
                vertices.push_back({tool.LastShape(vertex),{owner,corner+":cap",{}}});
            }
        };
        if(prism){make_pocket(prism->low,prism->high,"prism");return;}
        double l=points.front().x,r=l,b=points.front().y,t=b;
        for(const auto& q:points){
            l=std::min(l,q.x);r=std::max(r,q.x);b=std::min(b,q.y);t=std::max(t,q.y);
        }
        double ax=0.,ay=0.;
        for(const auto& q:points){ax+=q.x;ay+=q.y;}
        ax/=points.size();ay/=points.size();
        const auto base=origin.Translated(u*ax+v*ay);
        std::vector<gp_Vec> offsets;
        for(const auto& q:points)for(double sign:{-.5,.5})
            offsets.push_back(u*(q.x-ax)+v*(q.y-ay)+w*(sign*dz));
        const auto middle=origin.Translated(u*((l+r)*.5)+v*((b+t)*.5));
        const std::array half{u*((r-l)*.5),v*((t-b)*.5),w*(dz*.5)};
        const auto span=[&](int axis){
            return std::abs(half[0].Coord(axis))+std::abs(half[1].Coord(axis))+std::abs(half[2].Coord(axis));
        };
        const double dx=span(1),dy=span(2),dh=span(3);
        int first=-1;
        for(int k=0;k<=slices;++k){
            const auto centre=base.Translated(w*(z+(k+.5)*dz));
            Bnd_Box voxel;
            const auto mid=middle.Translated(w*(z+(k+.5)*dz));
            voxel.Update(mid.X()-dx,mid.Y()-dy,mid.Z()-dh,mid.X()+dx,mid.Y()+dy,mid.Z()+dh);
            if(k<slices&&std::ranges::none_of(skin,[&](const auto& face){
                    return face.touches(voxel,centre,offsets,p.wall-1.e-8);
                })){
                if(first<0)first=k;
            }else if(first>=0){
                // No face crosses this interval. One classification covers it all.
                classifier.Perform(base.Translated(w*(z+(first+k)*.5*dz)),tolerance);
                if(classifier.State()==TopAbs_IN)
                    make_pocket(z+first*dz,z+k*dz,std::to_string(first));
                first=-1;
            }
        }
    });
    if(pockets.empty()&&!prism)return {};
    if(!BRepCheck_Analyzer(result,true,pockets.size()>160).IsValid())throw std::runtime_error("Internal infill calculation failed");
    return result;
}
