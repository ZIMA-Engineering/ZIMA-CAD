// Reuse the independently integrated section and collision oracles.
#define ZIMA_GEAR_RESEARCH_LIBRARY_ONLY
#include "spur_gear_solid_research.cpp"
#include "../modules/kernel_occt/src/bounded_screw_surface.hpp"
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <BRepLib.hxx>
#include <GeomConvert.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <Standard_Failure.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BOPAlgo_ArgumentAnalyzer.hxx>
#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>

namespace {
struct ScrewTool {TopoDS_Shape shape;double motion_bound{},perimeter_bound{},radius_bound{};};
ScrewTool screw_tool(const Profile& g,double positive,double negative,bool diagnostics) {
    const double length=positive+negative,rate=std::tan(g.beta)/g.r;
    auto face=gap_face(g);
    gp_Trsf start;start.SetRotation(gp_Ax1({0,0,0},{0,0,1}),-negative*rate);
    start.SetTranslationPart({0,0,-negative});
    face=TopoDS::Face(BRepBuilderAPI_Transform(face,start,true).Shape());
    const gp_Ax1 axis({0,0,-negative},{0,0,1});
    BRepBuilderAPI_Sewing sewing(1e-8);
    sewing.Add(face);
    gp_Trsf end;end.SetRotation(axis,length*rate);end.SetTranslationPart({0,0,length});
    sewing.Add(BRepBuilderAPI_Transform(face,end,true).Shape());
    double maximum_error=0,maximum_bound=0;
    unsigned segments=0;
    std::vector<Handle(Geom_BSplineCurve)> curves;double common_radius=0,perimeter_bound=0;
    for(TopExp_Explorer it(face,TopAbs_EDGE);it.More();it.Next()) {
        double first,last;const auto source=BRep_Tool::Curve(TopoDS::Edge(it.Current()),first,last);
        auto curve=GeomConvert::CurveToBSplineCurve(new Geom_TrimmedCurve(source,first,last));
        for(int i=curve->NbKnots()-1;i>=2;--i)if(curve->Multiplicity(i)>=curve->Degree())
            curve->RemoveKnot(i,curve->Degree()-1,1e-11);
        for(int i=1;i<=curve->NbPoles();++i)common_radius=std::max(common_radius,std::hypot(curve->Pole(i).X(),curve->Pole(i).Y()));
        // Positive rational B-splines are variation diminishing. Their control
        // polygon length bounds the authored section's total variation.
        for(int i=2;i<=curve->NbPoles();++i)perimeter_bound+=curve->Pole(i).Distance(curve->Pole(i-1));
        curves.push_back(curve);
    }
    for(const auto& curve:curves) {
        auto bounded=zima::kernel::bounded_screw::screw_surface(curve,axis,length,length*rate,g.error_budget,common_radius);
        const auto& surface=bounded.surface;segments+=bounded.intervals;
        std::cout<<"surface_degree,"<<bounded.degree<<','<<bounded.intervals<<'\n';
        maximum_bound=std::max(maximum_bound,bounded.error_bound);
        for(int iu=0;iu<=24;++iu)for(unsigned iv=0;iv<=bounded.intervals*16;++iv) {
            const double u=curve->FirstParameter()+(curve->LastParameter()-curve->FirstParameter())*iu/24;
            const double v=double(iv)/(bounded.intervals*16);
            gp_Trsf motion;motion.SetRotation(axis,length*rate*v);
            auto expected=curve->Value(u).Transformed(motion).Translated(gp_Vec(0,0,length*v));
            const double error=surface->Value(u,v).Distance(expected);
            maximum_error=std::max(maximum_error,error);
            require(error<=bounded.error_bound+1e-10*g.parameters.module,"Screw surface exceeds motion error bound");
        }
        BRepBuilderAPI_MakeFace side(surface,1e-8);require(side.IsDone(),"Screw face construction failed");sewing.Add(side.Face());
    }
    sewing.Perform();require(sewing.NbFreeEdges()==0&&sewing.NbMultipleEdges()==0,"Screw shell is not closed/manifold");
    const auto shell=sewing.SewedShape();require(shell.ShapeType()==TopAbs_SHELL,"Screw sewing did not create one shell");
    auto solid=BRepBuilderAPI_MakeSolid(TopoDS::Shell(shell)).Solid();
    BRepLib::SameParameter(solid,1e-8,true);
    require(BRepLib::OrientClosedSolid(solid)&&BRepCheck_Analyzer(solid).IsValid(),"Screw cutter is not a valid solid");
    if(diagnostics){
    std::cout<<"tool_volume,"<<volume(solid)<<'\n'<<std::flush;
    GProp_GProps center;BRepGProp::VolumePropertiesGK(solid,center,1e-10,false,true,true);
    const auto test=center.CentreOfMass();BRepClass3d_SolidClassifier classify(solid,test,1e-7);
    std::cout<<"tool_center,"<<test.X()<<','<<test.Y()<<','<<test.Z()<<','<<classify.State()<<'\n';
    Bnd_Box diagnostic;BRepBndLib::Add(solid,diagnostic,false);double bx,by,bz,ex,ey,ez;diagnostic.Get(bx,by,bz,ex,ey,ez);
    std::cout<<"tool_box,"<<bx<<','<<by<<','<<bz<<','<<ex<<','<<ey<<','<<ez<<'\n';
    BRepClass3d_SolidClassifier outside(solid,{0,0,0},1e-7);std::cout<<"tool_origin,"<<outside.State()<<'\n';
    BOPAlgo_ArgumentAnalyzer analyze;analyze.SetShape1(solid);analyze.SelfInterMode()=true;analyze.RebuildFaceMode()=true;analyze.Perform();
    require(!analyze.HasFaulty(),"Screw cutter failed Boolean argument analysis");
    }
    std::cout<<"screw,"<<g.parameters.teeth<<','<<g.parameters.helix_degrees<<','<<positive<<','<<negative<<','<<segments<<','<<maximum_error<<','<<maximum_bound<<'\n'<<std::flush;
    return {solid,maximum_bound,perimeter_bound,common_radius};
}
TopoDS_Shape helical_gear(const Profile& g,double positive,double negative,bool diagnostics) {
    const auto operation_start=Clock::now();auto start=operation_start;
    const double overrun=g.parameters.module*.05;
    const auto bounded=screw_tool(g,positive+overrun,negative+overrun,diagnostics);auto tool=bounded.shape;
    const double preparation=ms(start);start=Clock::now();
    auto blank=BRepPrimAPI_MakeCylinder(gp_Ax2({0,0,-negative},{0,0,1}),g.ra,positive+negative).Shape();
    BRepAlgoAPI_Common clipped;clipped.SetArguments(NCollection_List<TopoDS_Shape>{blank});clipped.SetTools(NCollection_List<TopoDS_Shape>{tool});
    clipped.SetNonDestructive(true);clipped.SetFuzzyValue(1e-6);clipped.Build();
    require(clipped.IsDone()&&!clipped.HasErrors(),"Helical tooth-space clipping failed");
    tool=clipped.Shape();std::cout<<"clipped_tool,"<<volume(tool)<<','<<solids(tool)<<'\n'<<std::flush;
    require(solids(tool)==1&&BRepCheck_Analyzer(tool).IsValid(),"Invalid clipped tooth-space solid");
    if(diagnostics) {
    BRepAlgoAPI_Common one;one.SetArguments(NCollection_List<TopoDS_Shape>{blank});one.SetTools(NCollection_List<TopoDS_Shape>{tool});one.SetFuzzyValue(1e-6);one.Build();one.DumpErrors(std::cerr);one.DumpWarnings(std::cerr);std::cout<<"tool_common,"<<volume(one.Shape())<<','<<volume(blank)<<",solids="<<solids(one.Shape())<<'\n'<<std::flush;
    BRepClass3d_SolidClassifier exact_test(tool,{0,(g.ra+g.rf)*.5,0},1e-7);std::cout<<"tool_xy_mid,"<<exact_test.State()<<'\n'<<std::flush;
    unsigned side_count=0;for(TopExp_Explorer it(tool,TopAbs_FACE);it.More();it.Next())++side_count;
    std::cout<<"tool_faces,"<<side_count<<'\n';
    auto extended=BRepPrimAPI_MakeCylinder(gp_Ax2({0,0,-negative-1},{0,0,1}),g.ra,positive+negative+2).Shape();
    BRepAlgoAPI_Common two(extended,tool);std::cout<<"extended_common,"<<volume(two.Shape())<<'\n'<<std::flush;
    BRepAlgoAPI_Cut single(blank,tool);std::cout<<"single_cut,"<<volume(single.Shape())<<'\n'<<std::flush;
    }
    const double diagnostic_ms=ms(start);start=Clock::now();
    BRepAlgoAPI_Cut first_cut;first_cut.SetArguments(NCollection_List<TopoDS_Shape>{blank});first_cut.SetTools(NCollection_List<TopoDS_Shape>{tool});
    first_cut.SetNonDestructive(true);first_cut.SetFuzzyValue(1e-8);first_cut.Build();
    require(first_cut.IsDone()&&!first_cut.HasErrors()&&BRepCheck_Analyzer(first_cut.Shape()).IsValid(),"First tooth-space cut failed");
    require(std::abs(volume(first_cut.Shape())+volume(tool)-volume(blank))<1e-3,"First tooth-space did not remove the clipped tool");
    NCollection_List<TopoDS_Shape> stock,tools;stock.Append(first_cut.Shape());
    for(unsigned tooth=1;tooth<g.parameters.teeth;++tooth)tools.Append(transform(tool,2*pi*tooth/g.parameters.teeth));
    // Each cutter was intersected with this cylinder. Rotation preserves that
    // cylinder and its end planes; tool interiors are disjoint by tooth pitch.
    // Only partial coincident caps/cylinder faces remain, not crossing faces.
    BRepAlgoAPI_Cut cut;cut.SetArguments(stock);cut.SetTools(tools);cut.SetRunParallel(false);cut.SetNonDestructive(true);cut.SetFuzzyValue(1e-8);cut.Build();
    require(cut.IsDone()&&!cut.HasErrors(),"Helical blank/Pattern cut failed");auto result=cut.Shape();
    std::cout<<"boolean_build_ms,"<<ms(start)<<'\n'<<std::flush;const auto check_start=Clock::now();
    require(solids(result)==1&&BRepCheck_Analyzer(result).IsValid(),"Helical gear is not one valid solid");
    std::cout<<"boolean_check_ms,"<<ms(check_start)<<'\n'<<std::flush;
    const double calculation=ms(start);start=Clock::now();
    const double expected=analytic_area(g)*(positive+negative),actual=volume(result);
    // At fixed V every U pole uses the same rotational Hermite polynomial.
    // The section is one planar linear map (and exact axial translation).
    // The homotopy strip between the rotated and fitted section bounds their
    // symmetric difference; intersection with the blank cannot enlarge it.
    // Keep section fitting and screw motion as independent error budgets.
    const auto [area_fit,section_bound]=approximated_area(g);
    const double fitted=area_fit*(positive+negative);
    const double section_volume_bound=section_bound*(positive+negative);
    const double motion_area_bound=bounded.motion_bound*bounded.perimeter_bound*
        (1+bounded.motion_bound/(2*bounded.radius_bound))*g.parameters.teeth;
    const double motion_volume_bound=motion_area_bound*(positive+negative);
    const double quadrature_allowance=std::max(1e-6,expected*1e-8);
    std::cout<<"volume_debug,"<<actual<<','<<expected<<','<<fitted<<','<<section_volume_bound<<','<<motion_volume_bound<<'\n'<<std::flush;
    require(expected>0&&std::abs(fitted-expected)<=section_volume_bound+1e-8,"Helical section fit exceeds its analytic bound");
    require(std::abs(actual-fitted)<=motion_volume_bound+quadrature_allowance,"Helical BRep exceeds its screw motion volume bound");
    Bnd_Box box;BRepBndLib::AddOptimal(result,box,false,false);double x0,y0,z0,x1,y1,z1;box.Get(x0,y0,z0,x1,y1,z1);
    std::cout<<"gear_bounds,"<<z0<<','<<z1<<'\n'<<std::flush;
    double vlow=1e100,vhigh=-1e100;
    for(TopExp_Explorer it(result,TopAbs_VERTEX);it.More();it.Next()){
        const auto z=BRep_Tool::Pnt(TopoDS::Vertex(it.Current())).Z();vlow=std::min(vlow,z);vhigh=std::max(vhigh,z);}
    std::cout<<"gear_vertex_bounds,"<<vlow<<','<<vhigh<<'\n'<<std::flush;
    double curve_low=1e100,curve_high=-1e100,maximum_tolerance=0;
    for(TopExp_Explorer it(result,TopAbs_EDGE);it.More();it.Next()){
        const auto edge=TopoDS::Edge(it.Current());maximum_tolerance=std::max(maximum_tolerance,BRep_Tool::Tolerance(edge));
        BRepAdaptor_Curve curve(edge);for(int i=0;i<=32;++i){const auto z=curve.Value(curve.FirstParameter()+(curve.LastParameter()-curve.FirstParameter())*i/32).Z();
            curve_low=std::min(curve_low,z);curve_high=std::max(curve_high,z);}}
    std::cout<<"gear_curve_bounds,"<<curve_low<<','<<curve_high<<",tolerance="<<maximum_tolerance<<'\n'<<std::flush;
    // OCCT's optimal box can still overbound a trimmed B-spline at its stored
    // edge tolerance. Test the actual endpoints/caps separately from that box.
    require(std::abs(vlow+negative)<1e-8&&std::abs(vhigh-positive)<1e-8&&
        std::abs(curve_low+negative)<1e-8&&std::abs(curve_high-positive)<1e-8,"Helical cut misses a blank end");
    require(std::abs(z0+negative)<=maximum_tolerance+1e-7&&std::abs(z1-positive)<=maximum_tolerance+1e-7,"Helical bounds exceed topology tolerance");
    bool low_cap=false,high_cap=false;
    for(TopExp_Explorer it(result,TopAbs_FACE);it.More();it.Next()){
        BRepAdaptor_Surface surface(TopoDS::Face(it.Current()));if(surface.GetType()!=GeomAbs_Plane)continue;
        const auto plane=surface.Plane();if(std::abs(plane.Axis().Direction().Z())<1-1e-10)continue;
        const double z=plane.Location().Z();low_cap|=std::abs(z+negative)<1e-8;high_cap|=std::abs(z-positive)<1e-8;}
    require(low_cap&&high_cap,"Helical gear lost an exact end plane");
    std::cout<<"helical,"<<g.parameters.teeth<<','<<g.parameters.helix_degrees<<','<<positive<<','<<negative<<','<<actual<<','<<expected<<','<<section_volume_bound+motion_volume_bound<<','<<preparation<<','<<calculation<<','<<ms(start)<<",diagnostics_ms="<<diagnostic_ms<<",operation_ms="<<ms(operation_start)<<'\n'<<std::flush;
    return result;
}
}
int main(int argc,char** argv){try {
    std::cout<<std::setprecision(12);
    bool diagnostics=false,matrix=false,pair=false,multispan=false;
    for(int i=1;i<argc;++i) {
        const std::string option=argv[i];
        if(option=="--diagnostics")diagnostics=true;
        else if(option=="--matrix")matrix=true;
        else if(option=="--pair")pair=true;
        else if(option=="--multispan")multispan=true;
        else throw std::invalid_argument("Unknown helical research argument");
    }
    if(multispan){
        Parameters p;p.teeth=8;p.helix_degrees=45;
        Profile gear(p);verify_curve(gear);helical_gear(gear,200,100,diagnostics);
    }else if(pair) {
        const auto output=std::filesystem::path("build/helical-20261201/pairs");std::filesystem::create_directories(output);
        Parameters mate;mate.teeth=40;mate.helix_degrees=-25;
        Profile wheel(mate);verify_curve(wheel);const auto wheel_solid=helical_gear(wheel,7,3,false);
        for(unsigned teeth:{14u,15u}) {
            Parameters p;p.teeth=teeth;p.helix_degrees=25;
            const double center=61.,an=p.pressure_degrees*pi/180.,beta=p.helix_degrees*pi/180.;
            const double at=std::atan(std::tan(an)/std::cos(beta));
            const double aw=std::acos(p.module*(teeth+mate.teeth)*std::cos(at)/(2*std::cos(beta)*center));
            p.shift=(teeth+mate.teeth)*(involute(aw)-involute(at))/(2*std::tan(an));
            if(teeth==14)p.tip_shortening=.1;
            Profile pinion(p);verify_curve(pinion);const auto pinion_solid=helical_gear(pinion,7,3,false);
            std::cout<<"helical_pair_shift,"<<teeth<<','<<p.shift<<'\n'<<std::flush;
            verify_pair(pinion,wheel,center,output,pinion_solid,wheel_solid);
            verify_pair(pinion,wheel,center,output,pinion_solid,wheel_solid,-1);
            // Exact axial screw rates preserve conjugate transverse phase at
            // every height, not only the authored XY section.
            const double rate1=std::tan(pinion.beta)/pinion.r,rate2=std::tan(wheel.beta)/wheel.r;
            require(std::abs(rate1*teeth+rate2*mate.teeth)<1e-12,"Helical pair axial phases are incompatible");
            double contact_error=0;unsigned minimum=100;
            for(double height:{-3.,-1.5,0.,3.5,7.})for(int sign:{-1,1})for(int phase=0;phase<=180;++phase) {
                const auto flank=[&](const Profile& g,double t){auto point=g.flank_point(t);point.x*=sign;return point;};
                const auto a=flank(pinion,std::tan(aw)),b=flank(wheel,std::tan(aw));
                const double turn=(-.5+phase/180.)*2*pi/teeth;
                const double phi1=-std::atan2(a.y,a.x)+turn+height*rate1;
                const double phi2=pi-std::atan2(b.y,b.x)-turn*teeth/mate.teeth+height*rate2;
                unsigned contacts=0;
                // Include enough tooth offsets for the signed axial phase.
                const int central=static_cast<int>(std::round(-(turn+height*rate1)*teeth/(2*pi)));
                for(int k=central-3;k<=central+3;++k) {
                    const double local=turn+height*rate1+2*pi*k/teeth;
                    const double t1=std::tan(aw)+sign*local,t2=std::tan(aw)-sign*local*teeth/mate.teeth;
                    if(t1<pinion.flank_start||t1>pinion.flank_end||t2<wheel.flank_start||t2>wheel.flank_end)continue;
                    contact_error=std::max(contact_error,norm(rotate(flank(pinion,t1),phi1+2*pi*k/teeth)-
                        (rotate(flank(wheel,t2),phi2-2*pi*k/mate.teeth)+Point{center,0})));++contacts;
                }
                minimum=std::min(minimum,contacts);
            }
            require(minimum>=1&&contact_error<1e-8,"Helical pair loses contact along its width");
            std::cout<<"helical_axial_contact,"<<teeth<<','<<minimum<<','<<contact_error<<'\n'<<std::flush;
        }
    }else if(matrix)for(unsigned teeth:{14u,20u})for(double beta:{25.,-25.})for(auto widths:{std::array<double,2>{7,3},{0,10}}) {
        Parameters p;p.teeth=teeth;p.helix_degrees=beta;Profile g(p);verify_curve(g);helical_gear(g,widths[0],widths[1],diagnostics);
    }else for(double beta:{40.,-40.})for(auto widths:{std::array<double,2>{30,10}}) {
        Parameters p;p.teeth=14;p.helix_degrees=beta;Profile g(p);verify_curve(g);helical_gear(g,widths[0],widths[1],diagnostics);
    }
    std::cout<<"PASS helical bounded surfaces, closed cutters, complete gears, volume and signed end positions\n";
    return 0;
}catch(const Standard_Failure& e){std::cerr<<"OCCT FAIL: "<<e.GetMessageString()<<'\n';return 1;}
catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
