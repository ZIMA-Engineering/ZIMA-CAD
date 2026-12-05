#pragma once

#include <BRepPrimAPI_MakeHalfSpace.hxx>
#include <iomanip>

namespace zima::test {

// An oblique section of a rounded prism contains four straight members and
// four exact ellipses. Removing the right-hand three members leaves the same
// five-member route as the reported partial-chain failure, without user data.
inline void verify_open_support_chamfer() {
    const auto check=[](bool value,const char* message) {
        if(!value)throw std::runtime_error(message);
    };
    const auto volume=[](const TopoDS_Shape& shape) {
        GProp_GProps properties;BRepGProp::VolumeProperties(shape,properties,1.e-10);
        return properties.Mass();
    };
    const auto box=BRepPrimAPI_MakeBox(50.,62.,50.).Shape();
    BRepFilletAPI_MakeFillet rounding(box);
    for(TopExp_Explorer item(box,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        if(curve.GetType()==GeomAbs_Line&&
                curve.Line().Direction().IsParallel(gp::DZ(),1.e-9))
            rounding.Add(6.,edge);
    }
    rounding.Build();check(rounding.IsDone(),"Open chamfer rounded prism failed");
    const gp_Pln plane(gp_Pnt(50.,0.,0.),gp_Dir(1.,0.,1.));
    const auto halfspace=BRepPrimAPI_MakeHalfSpace(
        BRepBuilderAPI_MakeFace(plane).Face(),gp_Pnt(0.,0.,0.)).Solid();
    BRepAlgoAPI_Common cut(rounding.Shape(),halfspace);
    check(cut.IsDone()&&BRepCheck_Analyzer(cut.Shape()).IsValid(),
        "Open chamfer oblique input failed");
    const auto input=cut.Shape();
    TopoDS_Face section;
    for(TopExp_Explorer item(input,TopAbs_FACE);item.More();item.Next()) {
        const auto face=TopoDS::Face(item.Current());
        const BRepAdaptor_Surface surface(face);
        if(surface.GetType()==GeomAbs_Plane&&
                surface.Plane().Axis().Direction().IsParallel(plane.Axis().Direction(),1.e-9))
            section=face;
    }
    check(!section.IsNull(),"Open chamfer section face missing");
    std::vector<kernel::OcctPlanarEdgeChamferSelection> route;
    unsigned complete_count{},ellipse_count{};
    for(TopExp_Explorer item(section,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);++complete_count;
        if(curve.Value(.5*(curve.FirstParameter()+curve.LastParameter())).X()>44.+1.e-7)continue;
        route.push_back({edge,section});
        if(curve.GetType()==GeomAbs_Ellipse)++ellipse_count;
    }
    check(complete_count==8&&route.size()==5&&ellipse_count==2,
        "Open chamfer fixture must remove exactly three of eight members");
    NCollection_IndexedDataMap<TopoDS_Shape,NCollection_List<TopoDS_Shape>,TopTools_ShapeMapHasher> adjacency;
    TopExp::MapShapesAndAncestors(input,TopAbs_EDGE,TopAbs_FACE,adjacency);
    using Mode=kernel::OcctPlanarEdgeChamferMode;
    using End=kernel::OcctPlanarEdgeEndMode;
    for(const auto mode:{Mode::EqualDistance,Mode::TwoDistances,Mode::DistanceAngle}) {
      for(const bool flip:{false,true}) {
        if(flip&&mode==Mode::EqualDistance)continue;
        double expected_volume{};
        for(const bool reverse:{false,true}) {
            auto selected=route;
            if(flip)for(auto& selection:selected)
                for(const auto& face:adjacency.FindFromKey(selection.edge))
                    if(!face.IsSame(section))selection.distance_a_face=TopoDS::Face(face);
            if(reverse) {
                std::ranges::reverse(selected);
                for(auto& selection:selected)selection.edge.Reverse();
            }
            const double secondary=mode==Mode::DistanceAngle?std::numbers::pi/6.:1.5;
            const auto result=kernel::occt_planar_edge_chamfer(input,selected,
                mode,1.,secondary,1.e-7,{}, {},End::AutomaticBodyEnvelope);
            check(BRepCheck_Analyzer(result.shape).IsValid(),"Open chamfer topology invalid");
            const double measured=volume(result.shape);
            check(measured>0.&&measured<volume(input),"Open chamfer did not remove material");
            if(reverse) {
                if(std::abs(measured-expected_volume)>=1.e-5)
                    std::cerr<<"Open chamfer volume difference="<<std::setprecision(15)
                        <<measured-expected_volume<<std::endl;
                check(std::abs(measured-expected_volume)<1.e-5,
                    "Reversing an open chamfer changed its geometry or A side");
            }
            else expected_volume=measured;
            check(result.source_edges.size()==5&&result.chamfer_faces.size()==5,
                "Open chamfer lost selected source ownership");
            // Independent analytic terminal oracle. At each end the source
            // planes y=0/62 and x+z=50 are orthogonal. Their chamfer plane
            // must continue beyond the selected endpoint to the radius-6
            // cylinder, including material on the omitted curved member.
            const double b=mode==Mode::EqualDistance?1.:
                mode==Mode::TwoDistances?secondary:std::tan(secondary);
            const double across=flip?b:1.,diagonal=flip?1.:b;
            BRep_Builder builder;TopoDS_Compound boundary;builder.MakeCompound(boundary);
            for(TopExp_Explorer edge(result.shape,TopAbs_EDGE);edge.More();edge.Next())
                builder.Add(boundary,edge.Current());
            if(mode==Mode::DistanceAngle&&flip) {
                // At the internal line/ellipse join, A=1 follows the radius-6
                // support from (6,0,44). Intersect the independent angle ray
                // with x+z=50. End trimming must not replace this curved-support
                // contact by the contact of an infinite planar rail prism.
                const double turn=1./(std::sqrt(2.)*6.);
                const gp_Pnt contact_a(6.-6.*std::sin(turn),6.-6.*std::cos(turn),
                    44.-1./std::sqrt(2.));
                const gp_Vec outward(-std::sin(turn),-std::cos(turn),0.);
                const gp_Vec inward(-std::cos(turn)/std::sqrt(2.),
                    std::sin(turn)/std::sqrt(2.),-1./std::sqrt(2.));
                const gp_Vec ray=-std::cos(secondary)*inward-std::sin(secondary)*outward;
                const gp_Pnt contact_b=contact_a.Translated(ray*
                    ((50.-contact_a.X()-contact_a.Z())/(ray.X()+ray.Z())));
                for(const bool back:{false,true}) {
                    const gp_Pnt contact(contact_b.X(),back?62.-contact_b.Y():contact_b.Y(),contact_b.Z());
                    BRepExtrema_DistShapeShape gap(BRepBuilderAPI_MakeVertex(contact).Vertex(),boundary);
                    check(gap.IsDone()&&gap.Value()<2.e-6,
                        "Open chamfer end trimming replaced its internal support blend");
                }
            }
            for(const bool back:{false,true})for(const double fraction:{.2,.5,.8}) {
                const double inward=across*fraction,y=back?62.-inward:inward;
                const double removed=std::sqrt(2.)*diagonal*(1.-fraction);
                const gp_Pnt on_plane(44.5,y,50.-44.5-removed);
                const gp_Dir normal(1.,(back?1.:-1.)*std::sqrt(2.)*diagonal/across,1.);
                check(BRepClass3d_SolidClassifier(result.shape,on_plane,2.e-6).State()==TopAbs_ON,
                    "Open chamfer stopped before its terminal surface");
                check(BRepClass3d_SolidClassifier(result.shape,on_plane.Translated(.01*gp_Vec(normal)),1.e-7).State()==TopAbs_OUT&&
                    BRepClass3d_SolidClassifier(result.shape,on_plane.Translated(-.01*gp_Vec(normal)),1.e-7).State()==TopAbs_IN,
                    "Open chamfer terminal plane removed the wrong material side");
                const double x=44.+std::sqrt(36.-std::pow(6.-inward,2));
                const gp_Pnt on_cylinder(x,y,50.-x-removed);
                BRepExtrema_DistShapeShape gap(BRepBuilderAPI_MakeVertex(on_cylinder).Vertex(),boundary);
                check(gap.IsDone()&&gap.Value()<2.e-6,
                    "Open chamfer end disagrees with the exact cylindrical boundary");
            }
            if(mode==Mode::EqualDistance&&!reverse) {
                std::vector<kernel::OcctPlanarEdgeEndFaces> explicit_ends(selected.size());
                for(std::size_t i=0;i<selected.size();++i) {
                    TopoDS_Vertex first,last;TopExp::Vertices(selected[i].edge,first,last,false);
                    for(const bool finish:{false,true}) {
                        const auto point=BRep_Tool::Pnt(finish?last:first);
                        if(std::abs(point.X()-44.)>1.e-7)continue;
                        for(TopExp_Explorer face(input,TopAbs_FACE);face.More();face.Next()) {
                            const auto candidate=TopoDS::Face(face.Current());
                            const BRepAdaptor_Surface surface(candidate);
                            if(surface.GetType()==GeomAbs_Cylinder&&
                               std::abs(surface.Cylinder().Location().X()-44.)<1.e-7&&
                               std::abs(surface.Cylinder().Location().Y()-(point.Y()>31.?56.:6.))<1.e-7)
                                (finish?explicit_ends[i].last:explicit_ends[i].first)=candidate;
                        }
                        check(!(finish?explicit_ends[i].last:explicit_ends[i].first).IsNull(),
                            "Open chamfer explicit terminal fixture missing");
                    }
                }
                const auto explicit_cut=kernel::occt_planar_edge_chamfer(input,selected,
                    mode,1.,secondary,1.e-7,explicit_ends,{},End::AutomaticBodyEnvelope);
                check(BRepCheck_Analyzer(explicit_cut.shape).IsValid(),
                    "Open chamfer selected terminal is invalid");
                // Selecting the tangent cylinder explicitly stops at its
                // near intersection. Automatic Body-envelope Cut continues
                // through the local material to the far intersection.
                TopoDS_Compound explicit_boundary;builder.MakeCompound(explicit_boundary);
                for(TopExp_Explorer edge(explicit_cut.shape,TopAbs_EDGE);edge.More();edge.Next())
                    builder.Add(explicit_boundary,edge.Current());
                for(const bool back:{false,true})for(const double inward:{.2,.5,.8}) {
                    const double x=44.-std::sqrt(36.-std::pow(6.-inward,2));
                    const gp_Pnt contact(x,back?62.-inward:inward,50.-x-std::sqrt(2.)*(1.-inward));
                    BRepExtrema_DistShapeShape gap(BRepBuilderAPI_MakeVertex(contact).Vertex(),explicit_boundary);
                    check(gap.IsDone()&&gap.Value()<2.e-6,
                        "Open chamfer ignored its explicitly selected cylindrical stop");
                }
                const auto flat=kernel::occt_planar_edge_chamfer(input,selected,
                    mode,1.,secondary,1.e-7);
                check(BRepCheck_Analyzer(flat.shape).IsValid()&&volume(flat.shape)>measured+1.e-3,
                    "Open chamfer NoCut lost its perpendicular termination");
                for(const double y:{.25,61.75})
                    check(BRepClass3d_SolidClassifier(flat.shape,gp_Pnt(44.5,y,5.25),1.e-7).State()==TopAbs_IN&&
                        BRepClass3d_SolidClassifier(result.shape,gp_Pnt(44.5,y,5.25),1.e-7).State()==TopAbs_OUT,
                        "Open chamfer Cut/NoCut lost their distinct end material");
            }
            std::cout<<"Open support chamfer passed mode="<<static_cast<int>(mode)
                <<" flip="<<flip<<" reverse="<<reverse<<" volume="<<measured<<std::endl;
        }
      }
    }
    // A three-millimetre hollow wall makes B=3 coincide with the inner rim.
    // This is a useful weld-preparation limit, not a zero-width tool.
    const auto inner_box=BRepPrimAPI_MakeBox(gp_Pnt(3.,3.,-1.),44.,56.,52.).Shape();
    BRepFilletAPI_MakeFillet inner_rounding(inner_box);
    for(TopExp_Explorer item(inner_box,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());
        const BRepAdaptor_Curve curve(edge);
        if(curve.GetType()==GeomAbs_Line&&curve.Line().Direction().IsParallel(gp::DZ(),1.e-9))
            inner_rounding.Add(3.,edge);
    }
    inner_rounding.Build();check(inner_rounding.IsDone(),"Open chamfer inner prism failed");
    BRepAlgoAPI_Cut hollow_cut(input,inner_rounding.Shape());
    check(hollow_cut.IsDone()&&BRepCheck_Analyzer(hollow_cut.Shape()).IsValid(),
        "Open chamfer hollow input failed");
    const auto hollow=hollow_cut.Shape();
    TopoDS_Face hollow_section;
    for(TopExp_Explorer item(hollow,TopAbs_FACE);item.More();item.Next()) {
        const auto face=TopoDS::Face(item.Current());const BRepAdaptor_Surface surface(face);
        if(surface.GetType()==GeomAbs_Plane&&
           surface.Plane().Axis().Direction().IsParallel(plane.Axis().Direction(),1.e-9))hollow_section=face;
    }
    check(!hollow_section.IsNull(),"Open chamfer hollow section missing");
    decltype(adjacency) hollow_adjacency;
    TopExp::MapShapesAndAncestors(hollow,TopAbs_EDGE,TopAbs_FACE,hollow_adjacency);
    std::vector<kernel::OcctPlanarEdgeChamferSelection> hollow_route;
    for(TopExp_Explorer item(hollow_section,TopAbs_EDGE);item.More();item.Next()) {
        const auto edge=TopoDS::Edge(item.Current());const BRepAdaptor_Curve curve(edge);
        const auto middle=curve.Value(.5*(curve.FirstParameter()+curve.LastParameter()));
        if(middle.X()>44.+1.e-7||!(middle.X()<3.-1.e-7||middle.Y()<3.-1.e-7||middle.Y()>59.+1.e-7))continue;
        for(const auto& support:hollow_adjacency.FindFromKey(edge))
            if(!support.IsSame(hollow_section))hollow_route.push_back({edge,TopoDS::Face(support)});
    }
    check(hollow_route.size()==5,"Open chamfer hollow route lost its outer five members");
    for(const bool reverse:{false,true}) {
        auto selected=hollow_route;
        if(reverse){std::ranges::reverse(selected);for(auto& item:selected)item.edge.Reverse();}
        const auto bevel=kernel::occt_planar_edge_chamfer(hollow,selected,
            Mode::TwoDistances,2.,3.,1.e-7,{}, {},End::AutomaticBodyEnvelope);
        check(BRepCheck_Analyzer(bevel.shape).IsValid()&&volume(bevel.shape)>0.&&volume(bevel.shape)<volume(hollow),
            "Open chamfer at inner rim is invalid");
        BRep_Builder builder;TopoDS_Compound boundary;builder.MakeCompound(boundary);
        for(TopExp_Explorer edge(bevel.shape,TopAbs_EDGE);edge.More();edge.Next())builder.Add(boundary,edge.Current());
        for(const bool back:{false,true}) {
            for(const double inward:{.5,1.5,2.5}) {
                const gp_Pnt contact(25.,back?62.-inward:inward,25.-2.*std::sqrt(2.)*(1.-inward/3.));
                check(BRepClass3d_SolidClassifier(bevel.shape,contact,2.e-6).State()==TopAbs_ON,
                    "Open chamfer at inner rim changed its authored plane");
            }
            BRepExtrema_DistShapeShape gap(BRepBuilderAPI_MakeVertex(gp_Pnt(25.,back?59.:3.,25.)).Vertex(),boundary);
            check(gap.IsDone()&&gap.Value()<2.e-6,"Open chamfer did not meet the inner rim exactly");
        }
        std::cout<<"Open support chamfer hollow inner-rim passed reverse="<<reverse<<std::endl;
    }
}
} // namespace zima::test
