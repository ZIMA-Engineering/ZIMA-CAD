// Full-body and pair verification for the native gear geometry module.
#include <zima/document/gear_geometry.hpp>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepBndLib.hxx>
#include <BRep_Builder.hxx>
#include <Bnd_Box.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <Geom_BSplineCurve.hxx>
#include <GProp_GProps.hxx>
#include <STEPControl_Writer.hxx>
#include <STEPControl_Reader.hxx>
#include <NCollection_Array1.hxx>
#include <NCollection_List.hxx>
#include <gp_Pln.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

using namespace zima::document::gear_geometry;
namespace {
using Clock=std::chrono::steady_clock;
double ms(Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();}
gp_Pnt pnt(Point p,double z=0){return {p.x,p.y,z};}
double volume(const TopoDS_Shape& s){
    GProp_GProps p;
    // Split spline spans explicitly. The ordinary Gauss method's estimated
    // error is not sufficient for these multi-span extruded profiles.
    const double error=BRepGProp::VolumePropertiesGK(s,p,1e-10,false,true);
    require(std::isfinite(error)&&error>=0,"Volume quadrature failed");return p.Mass();
}
unsigned solids(const TopoDS_Shape& s){unsigned n=0;for(TopExp_Explorer ex(s,TopAbs_SOLID);ex.More();ex.Next())++n;return n;}
TopoDS_Shape transform(const TopoDS_Shape& s,double angle,double x=0){
    gp_Trsf t;t.SetRotation(gp_Ax1({0,0,0},{0,0,1}),angle);t.SetTranslationPart({x,0,0});return BRepBuilderAPI_Transform(s,t,false).Shape();
}
TopoDS_Edge spline_edge(const std::vector<Cubic>& curve,int mirror){
    const int count=static_cast<int>(curve.size());
    NCollection_Array1<gp_Pnt> poles(1,3*count+1);NCollection_Array1<double> knots(1,count+1);NCollection_Array1<int> mult(1,count+1);
    int index=1;
    for(int i=0;i<count;++i){
        knots.SetValue(i+1,curve[i].first);mult.SetValue(i+1,i==0?4:3);
        for(int j=i==0?0:1;j<4;++j){auto p=curve[i].poles[j];p.x*=mirror;poles.SetValue(index++,pnt(p));}
    }
    knots.SetValue(count+1,curve.back().last);mult.SetValue(count+1,4);
    Handle(Geom_BSplineCurve) c=new Geom_BSplineCurve(poles,knots,mult,3,false);
    return BRepBuilderAPI_MakeEdge(c).Edge();
}
TopoDS_Face gap_face(const Profile& g){
    BRepBuilderAPI_MakeWire wire;
    Point foot=g.root_point(-pi/2),tip=g.flank_point(g.flank_end);
    Point left_foot{-foot.x,foot.y},left_tip{-tip.x,tip.y};
    const double reach=g.ra+g.parameters.module*.1;
    Point outer=tip*(reach/g.ra),left_outer{-outer.x,outer.y};
    if(norm(foot-left_foot)>1e-8)wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(pnt(left_foot),pnt({0,g.rf}),pnt(foot)).Value()).Edge());
    wire.Add(spline_edge(g.root,1));wire.Add(spline_edge(g.flank,1));
    wire.Add(BRepBuilderAPI_MakeEdge(pnt(tip),pnt(outer)).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(GC_MakeArcOfCircle(pnt(outer),pnt({0,reach}),pnt(left_outer)).Value()).Edge());
    wire.Add(BRepBuilderAPI_MakeEdge(pnt(left_outer),pnt(left_tip)).Edge());
    wire.Add(TopoDS::Edge(spline_edge(g.flank,-1).Reversed()));wire.Add(TopoDS::Edge(spline_edge(g.root,-1).Reversed()));
    require(wire.IsDone(),"Tooth-space wire failed");
    BRepBuilderAPI_MakeFace face(gp_Pln({0,0,0},{0,0,1}),wire.Wire(),true);
    require(face.IsDone()&&BRepCheck_Analyzer(face.Face()).IsValid(),"Invalid tooth-space face");return face.Face();
}
template<class F> double integral(F&& f,double a,double b,double tolerance=1e-9,int depth=0){
    const double m=(a+b)/2,fa=f(a),fm=f(m),fb=f(b);
    const double whole=(b-a)*(fa+4*fm+fb)/6;
    const double split=(b-a)*(fa+4*f((a+m)/2)+2*fm+4*f((m+b)/2)+fb)/12;
    if(std::abs(split-whole)<15*tolerance||depth>22)return split+(split-whole)/15;
    return integral(f,a,m,tolerance/2,depth+1)+integral(f,m,b,tolerance/2,depth+1);
}
double analytic_area(const Profile& g){
    const auto f=[&](bool root,double a,double b){return integral([&](double t){return cross(g.point(root,t),g.tangent(root,t));},a,b);};
    const auto foot=g.root_point(-pi/2),tip=g.flank_point(g.flank_end);
    double gap=-g.rf*g.rf*std::atan2(foot.x,foot.y)+f(true,-pi/2,g.root_end)+f(false,g.flank_start,g.flank_end)+g.ra*g.ra*std::atan2(tip.x,tip.y);
    return pi*g.ra*g.ra-g.parameters.teeth*gap;
}
double cubic_integral(const Cubic& c){
    const auto& p=c.poles;
    const std::array a{p[0],(p[1]-p[0])*3,(p[2]-p[1]*2+p[0])*3,p[3]-p[2]*3+p[1]*3-p[0]};
    double sum=0;
    for(unsigned i=0;i<4;++i)for(unsigned j=1;j<4;++j)sum+=cross(a[i],a[j])*j/(i+j);
    return sum;
}
std::pair<double,double> approximated_area(const Profile& g){
    double curves=0,bound=0;
    for(bool root:{true,false})for(const auto& c:root?g.root:g.flank){
        curves+=cubic_integral(c);
        auto [x,y]=g.curve(root,detail::Jet<detail::Interval>::variable({c.first,c.last}));
        const double analytic_length=(c.last-c.first)*std::hypot(detail::magnitude(x.c[1]),detail::magnitude(y.c[1]));
        double fitted_length=0;for(int j=1;j<4;++j)fitted_length+=norm(c.poles[j]-c.poles[j-1]);
        // Green's theorem on the homotopy strip, both mirrored boundaries.
        bound+=c.error_bound*(analytic_length+fitted_length);
    }
    auto foot=g.root_point(-pi/2),tip=g.flank_point(g.flank_end);
    const double gap=-g.rf*g.rf*std::atan2(foot.x,foot.y)+curves+g.ra*g.ra*std::atan2(tip.x,tip.y);
    return {pi*g.ra*g.ra-g.parameters.teeth*gap,g.parameters.teeth*bound};
}
TopoDS_Shape make_gear(const Profile& g,double positive,double negative){
    require(positive>=0&&negative>=0&&positive+negative>0,"Invalid two-sided gear width");
    auto start=Clock::now();auto face=gap_face(g);
    gp_Trsf axial;axial.SetTranslation({0,0,-negative});
    auto shifted=BRepBuilderAPI_Transform(face,axial,false).Shape();
    auto tool=BRepPrimAPI_MakePrism(shifted,gp_Vec{0,0,positive+negative}).Shape();
    const double prepare=ms(start);start=Clock::now();
    auto blank=BRepPrimAPI_MakeCylinder(gp_Ax2({0,0,-negative},{0,0,1}),g.ra,positive+negative).Shape();
    NCollection_List<TopoDS_Shape> stock,tools;stock.Append(blank);
    for(unsigned tooth=0;tooth<g.parameters.teeth;++tooth)tools.Append(transform(tool,2*pi*tooth/g.parameters.teeth));
    BRepAlgoAPI_Cut cut;cut.SetArguments(stock);cut.SetTools(tools);cut.SetRunParallel(false);cut.SetFuzzyValue(1e-8);cut.Build();
    require(cut.IsDone()&&!cut.HasErrors(),"Gear blank/Pattern cut failed");auto result=cut.Shape();
    const double calculation=ms(start);start=Clock::now();
    require(solids(result)==1&&BRepCheck_Analyzer(result).IsValid(),"Gear is not one valid solid");
    const double expected=analytic_area(g)*(positive+negative),actual=volume(result);
    const auto [area_fit,area_bound]=approximated_area(g);
    const double fitted=area_fit*(positive+negative),volume_bound=area_bound*(positive+negative);
    std::cout<<"volume_check,"<<g.parameters.teeth<<','<<actual<<','<<expected<<','<<fitted<<','<<volume_bound<<'\n'<<std::flush;
    require(expected>0&&std::abs(fitted-expected)<=volume_bound+1e-8,"Fitted gear volume exceeds analytic approximation bound");
    require(std::abs(actual-fitted)<std::max(1e-6,expected*1e-8),"BRep volume differs from exact cubic profile integral");
    Bnd_Box box;BRepBndLib::AddOptimal(result,box,false,false);double x0,y0,z0,x1,y1,z1;box.Get(x0,y0,z0,x1,y1,z1);
    require(std::abs(z0+negative)<1e-6&&std::abs(z1-positive)<1e-6,"Gear cut does not reach both blank ends");
    std::cout<<"solid,"<<g.parameters.teeth<<','<<g.parameters.shift<<','<<positive<<','<<negative<<','<<g.root.size()<<','<<g.flank.size()<<','<<g.max_bound<<','<<actual<<','<<expected<<','<<prepare<<','<<calculation<<','<<ms(start)<<'\n'<<std::flush;
    return result;
}
void verify_curve(const Profile& g){
    for(bool root:{true,false})for(const auto& segment:root?g.root:g.flank){
        for(int j=0;j<=100;++j){double u=j/100.;
            require(norm(evaluate(segment,u)-g.point(root,segment.first+(segment.last-segment.first)*u))<=segment.error_bound+1e-10*g.parameters.module,"Curve exceeded derivative error bound");
        }
    }
    // Independent swept cutter membership on retained boundaries. Local tool
    // positions are sampled; the full Boolean below independently checks closure.
    for(bool root:{true,false})for(int j=1;j<30;++j){
        double a=root?-pi/2:g.flank_start,b=root?g.root_end:g.flank_end;
        Point p=g.point(root,a+(b-a)*j/30);
        for(int k=0;k<=8000;++k)require(!g.inside_cutter(p,-pi+2*pi*k/8000,1e-8*g.parameters.module),"Retained gear profile is removed by another cutter position");
    }
}

// Analytic boundary sampling with a second-derivative chord-error bound.
void sample_curve(const Profile& g,bool root,double a,double b,std::vector<Point>& points,double tolerance){
    auto [x,y]=g.curve(root,detail::Jet<detail::Interval>::variable({a,b}));
    double bound=2*std::hypot(detail::magnitude(x.c[2]),detail::magnitude(y.c[2]))*(b-a)*(b-a)/8;
    if(bound>tolerance){double m=(a+b)/2;sample_curve(g,root,a,m,points,tolerance);sample_curve(g,root,m,b,points,tolerance);}
    else points.push_back(g.point(root,b));
}
void sample_arc(std::vector<Point>& p,double r,double a,double b,double tolerance){
    unsigned n=std::max(1u,static_cast<unsigned>(std::ceil(std::abs(b-a)/std::sqrt(8*tolerance/r))));
    for(unsigned j=1;j<=n;++j){double t=a+(b-a)*j/n;p.push_back({r*std::cos(t),r*std::sin(t)});}
}
struct Boundary {
    double radius{},root_radius{},step{};
    std::vector<Point> sector,skin,whole;
    explicit Boundary(const Profile& g,double tolerance):radius(g.ra),root_radius(g.rf),step(2*pi/g.parameters.teeth){
        Point foot=g.root_point(-pi/2),tip=g.flank_point(g.flank_end);
        double foot_angle=std::atan2(foot.x,foot.y),tip_angle=std::atan2(tip.x,tip.y);
        skin.push_back({0,g.rf});sample_arc(skin,g.rf,pi/2,pi/2+foot_angle,tolerance);
        std::vector<Point> right{foot};sample_curve(g,true,-pi/2,g.root_end,right,tolerance);sample_curve(g,false,g.flank_start,g.flank_end,right,tolerance);
        for(std::size_t j=1;j<right.size();++j)skin.push_back({-right[j].x,right[j].y});
        sample_arc(skin,g.ra,pi/2+tip_angle,pi/2+step-tip_angle,tolerance);
        for(std::size_t j=right.size()-1;j>0;--j)skin.push_back(rotate(right[j-1],step));
        sample_arc(skin,g.rf,pi/2+step-foot_angle,pi/2+step,tolerance);
        sector.push_back({0,0});sector.insert(sector.end(),skin.begin(),skin.end());
        for(unsigned i=0;i<g.parameters.teeth;++i)for(std::size_t j=0;j+1<skin.size();++j)whole.push_back(rotate(skin[j],i*step));
    }
    double penetration(Point p)const{
        if(norm(p)>radius)return 0;
        double angle=std::atan2(p.y,p.x)-pi/2;
        p=rotate(p,-std::floor(angle/step)*step);
        bool inside=false;
        for(std::size_t i=0,j=sector.size()-1;i<sector.size();j=i++){
            auto a=sector[i],b=sector[j];
            if((a.y>p.y)!=(b.y>p.y)&&p.x<(b.x-a.x)*(p.y-a.y)/(b.y-a.y)+a.x)inside=!inside;
        }
        if(!inside)return 0;
        double distance=std::numeric_limits<double>::infinity();
        for(std::size_t i=1;i<skin.size();++i){auto a=skin[i-1],d=skin[i]-a,v=p-a;double n=d.x*d.x+d.y*d.y;
            double t=n>0?std::clamp((v.x*d.x+v.y*d.y)/n,0.,1.):0.;distance=std::min(distance,norm(p-(a+d*t)));}
        return distance;
    }
};

void verify_pair(const Profile& first,const Profile& second,double center,const std::filesystem::path& out,const TopoDS_Shape& s1,const TopoDS_Shape& s2,int flank_sign=1){
    const double ratio=double(first.parameters.teeth)/second.parameters.teeth;
    double aw=std::acos((first.rb+second.rb)/center),t_pitch=std::tan(aw);
    const auto on_flank=[&](const Profile& g,double t){auto p=g.flank_point(t);p.x*=flank_sign;return p;};
    auto pitch1=on_flank(first,t_pitch),pitch2=on_flank(second,t_pitch);
    const double phi1=-std::atan2(pitch1.y,pitch1.x),phi2=pi-std::atan2(pitch2.y,pitch2.x);
    const double chord_tolerance=1e-5;
    Boundary b1(first,chord_tolerance),b2(second,chord_tolerance);
    double max_penetration=0,max_contact_error=0,negative_control=0;unsigned min_contacts=100,max_contacts=0;
    auto start=Clock::now();
    for(int phase=0;phase<=180;++phase){
        const double turn=(-.5+phase/180.)*b1.step,rotation1=phi1+turn,rotation2=phi2-turn*ratio;
        unsigned contacts=0;
        for(int k=-3;k<=3;++k){
            double t1=t_pitch+flank_sign*(turn+k*b1.step),t2=t_pitch-flank_sign*(turn*ratio+k*b2.step);
            if(t1<first.flank_start||t1>first.flank_end||t2<second.flank_start||t2>second.flank_end)continue;
            auto a=rotate(on_flank(first,t1),rotation1+k*b1.step),b=rotate(on_flank(second,t2),rotation2-k*b2.step)+Point{center,0};
            max_contact_error=std::max(max_contact_error,norm(a-b));++contacts;
        }
        min_contacts=std::min(min_contacts,contacts);max_contacts=std::max(max_contacts,contacts);
        for(Point p:b1.whole){
            Point world=rotate(p,rotation1);
            max_penetration=std::max(max_penetration,b2.penetration(rotate(world-Point{center,0},-rotation2)));
            if(phase%30==0)negative_control=std::max(negative_control,b2.penetration(rotate(world-Point{center-.1,0},-rotation2)));
        }
        for(Point p:b2.whole){Point world=rotate(p,rotation2)+Point{center,0};max_penetration=std::max(max_penetration,b1.penetration(rotate(world,-rotation1)));}
    }
    require(min_contacts>=1&&max_contact_error<1e-8,"Gear pair lost analytic flank contact");
    require(max_penetration<4*chord_tolerance,"Gear pair profile penetration");
    require(negative_control>.005,"Pair collision checker missed deliberate center-distance error");
    std::cout<<"pair,"<<first.parameters.teeth<<','<<second.parameters.teeth<<','<<center<<','<<flank_sign<<','<<min_contacts<<','<<max_contacts<<','<<max_contact_error<<','<<max_penetration<<','<<negative_control<<','<<ms(start)<<'\n'<<std::flush;
    if(flank_sign<0)return; // Dense opposite-flank sweep; export the forward pair once.
    BRep_Builder builder;TopoDS_Compound pair;builder.MakeCompound(pair);
    builder.Add(pair,transform(s1,phi1));builder.Add(pair,transform(s2,phi2,center));
    STEPControl_Writer writer;require(writer.Transfer(pair,STEPControl_AsIs)==IFSelect_RetDone,"Pair STEP transfer failed");
    auto path=out/("pair-"+std::to_string(first.parameters.teeth)+"-"+std::to_string(second.parameters.teeth)+
        (first.parameters.thickness_reduction+second.parameters.thickness_reduction>0?"-backlash":"")+".step");
    require(writer.Write(path.string().c_str())==IFSelect_RetDone,"Pair STEP write failed");
    STEPControl_Reader reader;require(reader.ReadFile(path.string().c_str())==IFSelect_RetDone,"Pair STEP reopen failed");reader.TransferRoots();
    require(solids(reader.OneShape())==2&&std::abs(volume(reader.OneShape())-volume(pair))<volume(pair)*1e-7,"Pair STEP roundtrip changed material");
    // Actual BRep intersection at representative phases, separate from the
    // denser analytic-profile phase sweep. Tolerance contacts can create tiny
    // intersections; report their volume instead of calling them exact zero.
    for(double turn:{-.5*b1.step,0.,.5*b1.step}){
        BRepAlgoAPI_Common common(transform(s1,phi1+turn),transform(s2,phi2-turn*ratio,center));
        require(common.IsDone(),"Pair BRep intersection failed");double overlap=std::abs(volume(common.Shape()));
        std::cout<<"brep_contact,"<<first.parameters.teeth<<','<<turn<<','<<overlap<<'\n'<<std::flush;
        require(overlap<.002,"Pair BRep overlap exceeds approximation allowance");
    }
}
}

#ifndef ZIMA_GEAR_RESEARCH_LIBRARY_ONLY
int main(int argc,char** argv){try{
    const std::filesystem::path out=argc>1?argv[1]:"build/gear-research-20261130/solids";std::filesystem::create_directories(out);
    std::cout<<std::setprecision(12);
    std::cout<<"solid,z,x,width_positive,width_negative,root_segments,flank_segments,bound_mm,volume_mm3,analytic_volume_mm3,prepare_ms,cut_ms,validation_ms\n";
    for(auto fixture:{std::array<double,3>{8,0,.38},{12,-.1,.2},{14,0,.38},{17,0,.38},{20,0,.38},{40,.5,.38}}){
        Parameters p;p.teeth=static_cast<unsigned>(fixture[0]);p.shift=fixture[1];p.cutter_radius=fixture[2];Profile g(p);verify_curve(g);make_gear(g,10,0);
    }
    Parameters p2;p2.teeth=40;Profile wheel(p2);verify_curve(wheel);auto wheel_solid=make_gear(wheel,7,3);
    for(unsigned z:{14u,15u}){
        Parameters p;p.teeth=z;double a=55.3,aw=std::acos(p.module*(z+40)*std::cos(p.pressure_degrees*pi/180)/(2*a));
        p.shift=(z+40)*(involute(aw)-involute(p.pressure_degrees*pi/180))/(2*std::tan(p.pressure_degrees*pi/180));
        if(z==14)p.tip_shortening=.05;
        Profile g(p);verify_curve(g);auto gear=make_gear(g,7,3);make_gear(g,0,10);
        verify_pair(g,wheel,a,out,gear,wheel_solid);
        verify_pair(g,wheel,a,out,gear,wheel_solid,-1);
        p.thickness_reduction=.04;p2.thickness_reduction=.03;
        Profile loose_pinion(p),loose_wheel(p2);verify_curve(loose_pinion);verify_curve(loose_wheel);
        auto loose1=make_gear(loose_pinion,7,3),loose2=make_gear(loose_wheel,7,3);
        verify_pair(loose_pinion,loose_wheel,a,out,loose1,loose2);
        verify_pair(loose_pinion,loose_wheel,a,out,loose1,loose2,-1);
        const auto f1=loose_pinion.flank_point(std::tan(aw)),f2=loose_wheel.flank_point(std::tan(aw));
        const double right1=-std::atan2(f1.y,f1.x),right2=pi-std::atan2(f2.y,f2.x);
        const double left1=-std::atan2(f1.y,-f1.x),left2=pi-std::atan2(f2.y,-f2.x);
        const double measured=std::abs(std::remainder(left1-(right2-left2)*40/z-right1,2*pi/z));
        const double predicted=(p.thickness_reduction+p2.thickness_reduction)*std::cos(loose_pinion.alpha)/std::cos(aw)/(a*z/(z+40));
        require(std::abs(measured-predicted)<1e-12,"Opposite loaded flanks do not reproduce the specified backlash");
        std::cout<<"backlash_radians,"<<z<<','<<measured<<','<<predicted<<'\n';
    }
    std::cout<<"PASS: bounded root/flank curves, retained cutter boundaries, complete solids, bidirectional widths, analytic phase contacts, sampled penetration, STEP roundtrip and BRep contact samples.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}}
#endif
