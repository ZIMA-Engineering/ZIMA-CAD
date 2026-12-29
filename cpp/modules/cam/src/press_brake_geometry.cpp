#include <zima/cam/press_brake_geometry.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBndLib.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepPrimAPI_MakePrism.hxx>
#include <BRepGProp.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <TopoDS.hxx>
#include <Poly_Triangulation.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <TopoDS_Edge.hxx>
#include <Geom_TrimmedCurve.hxx>
#include <TopLoc_Location.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::cam::brake {
namespace {
constexpr auto half_pi=std::numbers::pi/2;
struct Section {
    BRepBuilderAPI_MakeWire wire;
    gp_Pnt first,last;
    explicit Section(gp_Pnt p):first(p),last(p){}
    void line(gp_Pnt p){
        wire.Add(BRepBuilderAPI_MakeEdge(last,p).Edge());
        last=p;
    }
    void arc(gp_Pnt via,gp_Pnt p){
        const GC_MakeArcOfCircle curve(last,via,p);
        if(!curve.IsDone())throw std::runtime_error("Invalid brake section.");
        wire.Add(BRepBuilderAPI_MakeEdge(curve.Value()).Edge());
        last=p;
    }
    TopoDS_Shape extrude(double length){
        line(first);
        const auto face=BRepBuilderAPI_MakeFace(wire.Wire(),true).Face();
        return BRepPrimAPI_MakePrism(face,gp_Vec(0.,0.,length)).Shape();
    }
};
TopoDS_Shape band_solid(const Station& row,double width,double gauge){
    const auto at=[&](double u,double d){
        const auto p=row.frame(u).at(0.,d);
        return gp_Pnt(p.x,p.y,p.z-width*.5);
    };
    const auto h=gauge*.5;
    Section shape(at(0.,-h));
    if(row.turn==0.)shape.line(at(1.,-h));else shape.arc(at(.5,-h),at(1.,-h));
    shape.line(at(1.,h));
    if(row.turn==0.)shape.line(at(0.,h));else shape.arc(at(.5,h),at(0.,h));
    return shape.extrude(width);
}
void require_solid(const TopoDS_Shape& s){
    if(s.IsNull()||!TopExp_Explorer(s,TopAbs_SOLID).More()||!BRepCheck_Analyzer(s).IsValid())
        throw std::invalid_argument("Invalid press brake solid.");
}
template<class Boolean>
TopoDS_Shape combine(const TopoDS_Shape& first,const TopoDS_Shape& second){
    Boolean op;
    NCollection_List<TopoDS_Shape> a,b;
    a.Append(first);b.Append(second);
    op.SetArguments(a);op.SetTools(b);
    op.SetNonDestructive(true);op.Build();
    if(!op.IsDone()||op.HasErrors()||op.HasWarnings()||op.Shape().IsNull()||
       !BRepCheck_Analyzer(op.Shape()).IsValid())throw std::runtime_error("Invalid press brake solid.");
    return op.Shape();
}
void fit_work_tool(std::vector<Solid>& group,const Solid& input,
                   const std::vector<TopoDS_Shape>& contact_boxes){
    // Validate the complete nose/shoulder across the working width. Loading
    // a generic body never implicitly makes it a safe working contact.
    require_solid(input.shape);
    const auto& nominal=group.front().shape;
    auto actual=BRepBuilderAPI_Copy(input.shape,true,false).Shape();
    for(const auto& box:contact_boxes){
        const auto cap=combine<BRepAlgoAPI_Common>(nominal,box);
        require_solid(cap);
        const auto missing=combine<BRepAlgoAPI_Cut>(cap,actual);
        if(TopExp_Explorer(missing,TopAbs_SOLID).More())
            throw std::invalid_argument("Invalid press brake setup.");
    }
    // Only the intersection with the analytic profile inherits the contact
    // rule. All protrusions, including short end segments, are obstacles.
    auto inside=combine<BRepAlgoAPI_Common>(actual,nominal);
    auto extra=combine<BRepAlgoAPI_Cut>(actual,nominal);
    group.front()={input.id,std::move(inside)};
    if(TopExp_Explorer(extra,TopAbs_SOLID).More())group.push_back({input.id,std::move(extra)});
}
Geometry tooling(const Strip& strip,const Setup& s,const Tooling& tools){
    const double a=half_pi-.5*tools.included_rad;
    const auto h=tools.height_mm,w=tools.die_half_width_mm,d=s.opening_mm*.5;
    const auto nose=s.nose_mm,shoulder=s.shoulder_mm;
    const auto width=strip.width_mm;
    if(!(a>0.&&a<half_pi&&h>nose&&w>d&&d>shoulder*std::sin(a)&&
         h>d*std::tan(a)-shoulder*(1./std::cos(a)-1.)))
        throw std::invalid_argument("Invalid press brake setup.");
    double z0=-.5*width,z1=.5*width;
    for(const auto* item:{&tools.punch,&tools.die})if(*item){
        require_solid((*item)->shape);
        Bnd_Box bounds;
        BRepBndLib::AddOptimal((*item)->shape,bounds,false,false);
        z0=std::min(z0,bounds.CornerMin().Z()-1.);
        z1=std::max(z1,bounds.CornerMax().Z()+1.);
    }
    const auto point=[&](double x,double y){return gp_Pnt(x,y,z0);};
    const auto round=[&](double t){return point(nose*std::sin(t),nose*(1.-std::cos(t)));};
    const double reach=nose*std::sin(a)+(h-nose*(1.-std::cos(a)))/std::tan(a);
    Section punch(point(-reach,h));
    punch.line(round(-a));
    if(nose>0.)punch.arc(round(0.),round(a));
    punch.line(point(reach,h));
    const auto lip=[&](double sign,double t){
        return point(sign*(d-shoulder*std::sin(t)),shoulder*(std::cos(t)-1.));
    };
    Section die(point(-w,-h));
    die.line(point(-w,0.));die.line(lip(-1.,0.));
    if(shoulder>0.)die.arc(lip(-1.,a*.5),lip(-1.,a));
    die.line(point(0.,-d*std::tan(a)+shoulder*(1./std::cos(a)-1.)));
    die.line(lip(1.,a));
    if(shoulder>0.)die.arc(lip(1.,a*.5),lip(1.,0.));
    die.line(point(w,0.));die.line(point(w,-h));
    Geometry g;
    g.ram.push_back({s.punch,punch.extrude(tools.punch?z1-z0:width)});
    g.bed.push_back({s.die,die.extrude(tools.die?z1-z0:width)});
    if(z0!=-.5*width){
        gp_Trsf center;center.SetTranslation(gp_Vec(0.,0.,-.5*width-z0));
        if(!tools.punch)g.ram.front().shape.Move(TopLoc_Location(center));
        if(!tools.die)g.bed.front().shape.Move(TopLoc_Location(center));
    }
    const auto region=[&](double x0,double x1,double bottom,double top){
        return BRepPrimAPI_MakeBox(gp_Pnt(x0,bottom,-width*.5),x1-x0,top-bottom,width).Shape();
    };
    if(tools.punch)fit_work_tool(g.ram,*tools.punch,
        {region(-reach-1.,reach+1.,-1.,nose*(1.-std::cos(a))+.1)});
    if(tools.die){
        const double inner=std::max(0.,d-shoulder*std::sin(a)-.1);
        const double bottom=-shoulder*(1.-std::cos(a))-.1;
        fit_work_tool(g.bed,*tools.die,{region(-d-.1,-inner,bottom,1.),region(inner,d+.1,bottom,1.)});
    }
    g.ram.insert(g.ram.end(),tools.ram.begin(),tools.ram.end());
    g.bed.insert(g.bed.end(),tools.bed.begin(),tools.bed.end());
    for(const auto* group:{&g.ram,&g.bed})for(const auto& part:*group)require_solid(part.shape);
    return g;
}
Geometry compose(const Strip& strip,const Placement& p,Geometry g){
    gp_Trsf move;
    move.SetTranslation(gp_Vec(0.,p.punch_y,0.));
    for(auto& s:g.ram)s.shape=s.shape.Moved(TopLoc_Location(move));
    for(std::size_t n=0;n<p.stations.size();++n)
        g.sheet.push_back({strip.bands.at(n).id,band_solid(p.stations[n],strip.width_mm,strip.gauge_mm)});
    return g;
}
}
Geometry geometry(const Strip& strip,const Setup& s,const Tooling& tools,const Placement& p){
    return compose(strip,p,tooling(strip,s,tools));
}


ToolMeshes preview_tooling(const Strip& strip,const Setup& s,const Tooling& tools){
    auto g=tooling(strip,s,tools);
    // Keep the fixed obstacles separately visible. Tooling appends these
    // fixtures after the working die and its non-prismatic extensions.
    g.bed.resize(g.bed.size()-tools.bed.size());
    double minimum_z=0.;
    auto mesh=[&](const auto& group,const char* owner){
        kernel::ViewerMesh out;
        for(const auto& part:group){
            Bnd_Box bounds;
            BRepBndLib::AddOptimal(part.shape,bounds,false,false);
            minimum_z=std::min(minimum_z,bounds.CornerMin().Z());
            BRepMesh_IncrementalMesh triangulate(part.shape,.02,false,.15,false);
            if(!triangulate.IsDone())throw std::runtime_error("Invalid press brake solid.");
            for(TopExp_Explorer it(part.shape,TopAbs_FACE);it.More();it.Next()){
                const auto& face=TopoDS::Face(it.Current());
                TopLoc_Location loc;
                const auto data=BRep_Tool::Triangulation(face,loc);
                if(data.IsNull())throw std::runtime_error("Invalid press brake solid.");
                const auto base=static_cast<std::uint32_t>(out.vertices.size());
                for(int j=1;j<=data->NbNodes();++j){
                    const auto p=data->Node(j).Transformed(loc.Transformation());
                    out.vertices.push_back({p.X(),p.Y(),p.Z()});
                }
                const auto key=part.id+"/"+std::to_string(base);
                for(int j=1;j<=data->NbTriangles();++j){
                    int a,b,c;data->Triangle(j).Get(a,b,c);
                    if(face.Orientation()==TopAbs_REVERSED)std::swap(a,c);
                    for(auto index:{a,b,c})out.triangles.push_back(base+index-1);
                    out.triangle_references.push_back({owner,key,{}});
                }
            }
        }
        return out;
    };
    return {mesh(g.ram,"ram"),mesh(g.bed,"bed"),mesh(tools.bed,"frame"),minimum_z};
}

namespace {
// An interval is accepted only with a separation certificate. Sampling an
// inconclusive interval more densely can end in Unknown, never in Clear.
struct Object {
    const Solid& solid;
    Bnd_Box bounds;
    explicit Object(const Solid& s):solid(s){
        BRepBndLib::AddOptimal(s.shape,bounds,false,false);
        if(bounds.IsVoid()||bounds.IsOpen())throw std::runtime_error("Invalid press brake solid.");
    }
};
std::vector<Object> objects(const std::vector<Solid>& solids){
    std::vector<Object> out;
    for(const auto& item:solids)out.emplace_back(item);
    return out;
}
struct Interval {
    const Limits& limits;
    Phase phase;
    double t,angle,tip;
    bool refine{};
    std::optional<Witness> hit;
    void pair(const Object& a,const Object& b,double motion){
        if(hit)return;
        const double required=limits.gap_mm+motion+limits.tolerance_mm;
        if(a.bounds.Distance(b.bounds)>required)return;
        BRepExtrema_DistShapeShape separation(a.solid.shape,b.solid.shape,limits.tolerance_mm*.1);
        if(!separation.IsDone()||separation.NbSolution()<1)
            throw std::runtime_error("Invalid press brake solid.");
        const double gap=separation.Value();
        if(!std::isfinite(gap)||gap<0.)throw std::runtime_error("Invalid press brake solid.");
        if(gap>required)return;
        bool blocked=gap+limits.tolerance_mm<limits.gap_mm;
        if(!blocked&&gap<=limits.tolerance_mm){
            BRepAlgoAPI_Common common;
            NCollection_List<TopoDS_Shape> left,right;
            left.Append(a.solid.shape);right.Append(b.solid.shape);
            common.SetArguments(left);common.SetTools(right);
            common.SetNonDestructive(true);common.Build();
            if(common.HasErrors()||!common.IsDone()||common.Shape().IsNull()||
                !BRepCheck_Analyzer(common.Shape()).IsValid())throw std::runtime_error("Invalid press brake solid.");
            GProp_GProps props;
            BRepGProp::VolumeProperties(common.Shape(),props,1.e-9,true,false);
            blocked=props.Mass()>std::pow(limits.tolerance_mm,3);
        }
        if(!blocked){refine=true;return;}
        const auto p=separation.PointOnShape1(1);
        hit=Witness{a.solid.id,b.solid.id,phase,t,angle,tip,{p.X(),p.Y(),p.Z()}};
    }
};
Trial check_motion(const Strip& strip,const std::vector<double>& before,const Operation& op,
                   const Setup& setup,const Tooling& tools,const Limits& limits,bool forward){
    strip.validate();
    const auto index=strip.index(op.bend);
    const auto& active=strip.bands[index];
    const auto half=std::abs(active.turn_rad)*.5;
    const auto die_width=.5*setup.opening_mm;
    const auto extra=.5*strip.gauge_mm+setup.shoulder_mm;
    if(!std::isfinite(limits.gap_mm)||limits.gap_mm<0.||!std::isfinite(limits.tolerance_mm)||
       limits.tolerance_mm<1.e-7||limits.subdivisions>24||half<=0.||!index||
       index+1>=strip.bands.size()||before.size()!=strip.bands.size())return {};
    if(half>half_pi-.5*tools.included_rad||setup.nose_mm>active.inside_mm)
        return {Verdict::Blocked};
    const auto baseline=tooling(strip,setup,tools);
    const auto curved=2.*half*(active.inside_mm+.5*strip.gauge_mm);
    const double change=std::abs(curved-active.developed_mm);
    const double longest=std::max(curved,active.developed_mm);
    const double c=std::cos(half);
    const double available=std::min(strip.bands[index-1].developed_mm,strip.bands[index+1].developed_mm);
    // Both contact points must remain on the incident walls. Refine the
    // support bound independently of broad-phase collision pruning.
    const auto support=[&](auto&& self,double lo,double hi,unsigned depth)->Verdict{
        const double first=std::lerp(active.developed_mm,curved,lo);
        const double last=std::lerp(active.developed_mm,curved,hi);
        const double a=half*lo,b=half*hi;
        const double low=.5*std::min(first,last)*(b==0.?1.:std::sin(b)/b)+extra*std::sin(a);
        const double high=.5*std::max(first,last)*(a==0.?1.:std::sin(a)/a)+extra*std::sin(b);
        if(die_width>=high&&(die_width-low)/std::cos(b)<=available)return Verdict::Clear;
        if(die_width<low||(die_width-high)/std::cos(a)>available)return Verdict::Blocked;
        if(!depth)return Verdict::Unknown;
        const auto left=self(self,lo,(lo+hi)*.5,depth-1);
        return left==Verdict::Clear?self(self,(lo+hi)*.5,hi,depth-1):left;
    };
    if(const auto ok=support(support,0.,1.,limits.subdivisions);ok!=Verdict::Clear)return {ok};
    // Bound displacements per unit stroke parameter by arc length. With the
    // crown as origin, each wing rotates at half the bend angle. The tip
    // moves with the crown while the die is stationary.
    const double lever=.5*longest+extra;
    const double lever_speed=.5*change+.5*longest*half+extra*half;
    const double drop_speed=die_width*half/(c*c)+lever_speed/c+lever*half*(1./c+1./(c*c));
    std::vector<double> speed(strip.bands.size());
    const double bend_speed=.5*change+half*(.5*longest+.5*strip.gauge_mm);
    speed[index]=bend_speed;
    for(int dir:{-1,1}){
        double reach=0.;
        for(auto j=static_cast<int>(index)+dir;j>=0&&j<static_cast<int>(speed.size());j+=dir){
            const auto& b=strip.bands[j];
            reach+=std::max(b.developed_mm,(b.inside_mm+.5*strip.gauge_mm)*std::abs(b.turn_rad));
            speed[j]=bend_speed+half*reach;
        }
    }
    const auto interval=[&](auto&& self,Phase phase,double lo,double hi,unsigned depth)->Trial{
        if(limits.stop&&limits.stop())return {};
        const double t=.5*(lo+hi),width=.5*(hi-lo);
        const auto p=stroke(strip,before,op,setup,phase,t);
        if(!p.supported)return {Verdict::Blocked};
        const auto g=compose(strip,p,baseline);
        const auto sheet=objects(g.sheet),ram=objects(g.ram),bed=objects(g.bed);
        Interval test{limits,phase,t,p.stations[index].turn,p.punch_y};
        const bool forming=phase==Phase::Bend;
        const double ram_travel=forming?drop_speed:setup.lift_mm;
        for(std::size_t i=0;i<sheet.size();++i){
            for(std::size_t j=i+2;j<sheet.size();++j){
                const bool relative=forming&&i<=index&&j>=index;
                test.pair(sheet[i],sheet[j],relative?width*(speed[i]+speed[j]):0.);
            }
            // Only the ideal nose, V and the two immediate support walls
            // have analytic working contact. Additional solids are never
            // exempt, even if they belong to the same tool assembly.
            const auto first=i+1>=index&&i<=index+1?1u:0u;
            for(std::size_t j=first;j<ram.size();++j)
                test.pair(sheet[i],ram[j],width*(forming?speed[i]:ram_travel));
            for(std::size_t j=first;j<bed.size();++j)
                test.pair(sheet[i],bed[j],forming?width*(speed[i]+drop_speed):0.);
        }
        for(const auto& a:ram)for(const auto& b:bed)test.pair(a,b,width*ram_travel);
        if(test.hit)return {Verdict::Blocked,test.hit};
        if(!test.refine)return {Verdict::Clear};
        if(!depth||lo==hi)return {};
        const auto left=forward?self(self,phase,lo,t,depth-1):self(self,phase,t,hi,depth-1);
        if(left.verdict!=Verdict::Clear)return left;
        return forward?self(self,phase,t,hi,depth-1):self(self,phase,lo,t,depth-1);
    };
    // For the two prismatic working tools the fully engaged position
    // contains every axial overlap. Additional 3D geometry is checked against
    // the complete straight sweep of each wall, including beyond the ends.
    const auto exchange=[&](Phase phase)->Trial{
        if(tools.ram.empty()&&tools.bed.empty()&&!tools.punch&&!tools.die)return {Verdict::Clear};
        const auto p=stroke(strip,before,op,setup,phase,phase==Phase::Insert?1.:0.);
        const auto g=compose(strip,p,baseline);
        const auto ram=objects(g.ram),bed=objects(g.bed);
        double run=1.05*strip.width_mm;
        for(const auto* group:{&ram,&bed})for(const auto& obj:*group)
            run=std::max(run,strip.width_mm*.55-obj.bounds.CornerMin().Z()+limits.gap_mm);
        Interval test{limits,phase,0.,p.stations[index].turn,p.punch_y};
        for(std::size_t n=0;n<p.stations.size();++n){
            auto row=p.stations[n];
            row.start.origin.z=-.5*run;
            Solid swept{strip.bands[n].id,band_solid(row,strip.width_mm+run,strip.gauge_mm)};
            const Object envelope(swept);
            const auto first=n+1>=index&&n<=index+1?1u:0u;
            for(const auto* group:{&ram,&bed})for(std::size_t j=first;j<group->size();++j)
                test.pair(envelope,group->at(j),0.);
            if(test.hit){
                // The extruded band is the union of translated sections.
                // Choose one pose containing the witness, without claiming
                // this is the earliest time of contact.
                const auto u=std::clamp(-test.hit->location.z/run,0.,1.);
                test.hit->fraction=phase==Phase::Insert?1.-u:u;
                return {Verdict::Blocked,test.hit};
            }
            if(test.refine)return {};
        }
        return {Verdict::Clear};
    };
    for(int j=0;j<3;++j){
        const auto phase=static_cast<Phase>(forward?j:2-j);
        for(double endpoint:{0.,1.}){
            const auto check=interval(interval,phase,endpoint,endpoint,0);
            if(check.verdict!=Verdict::Clear)return check;
        }
        const auto check=interval(interval,phase,0.,1.,limits.subdivisions);
        if(check.verdict!=Verdict::Clear)return check;
    }
    for(auto phase:{Phase::Insert,Phase::Withdraw}){
        const auto test=exchange(phase);
        if(test.verdict!=Verdict::Clear)return test;
    }
    return {Verdict::Clear};
}
}
Trial verify_stroke(const Strip& strip,const std::vector<double>& before,const Operation& op,
                    const Setup& s,const Tooling& tools,const Limits& limits,bool forward){
    try{return check_motion(strip,before,op,s,tools,limits,forward);}
    catch(const Standard_Failure&){return {};}
    catch(const std::exception&){return {};}
}
}
