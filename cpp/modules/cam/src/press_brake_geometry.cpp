#include <zima/cam/press_brake_geometry.hpp>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepOffsetAPI_ThruSections.hxx>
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
double punch_angle_rad(const Tooling& tools){
    if(tools.deep==DeepPunch::H250)return 85.*std::numbers::pi/180.;
    if(tools.deep==DeepPunch::H163)return 80.*std::numbers::pi/180.;
    return tools.slim_punch||tools.gooseneck?78.*std::numbers::pi/180.:tools.included_rad;
}
Geometry tooling(const Strip& strip,const Setup& s,const Tooling& tools){
    const double a=half_pi-.5*(tools.die78?78.*std::numbers::pi/180.:tools.included_rad);
    const double tip=half_pi-.5*punch_angle_rad(tools);
    const auto deep=tools.deep!=DeepPunch::None;
    const auto tall=tools.deep==DeepPunch::H250;
    if(deep&&(tools.slim_punch||tools.gooseneck||tools.punch||std::abs(s.nose_mm-3.)>1.e-9))
        throw std::invalid_argument("Invalid press brake setup.");
    const double die_height=tools.die78?90.:tools.height_mm;
    const auto h=deep?(tall?250.:163.):tools.height_mm,w=tools.die_half_width_mm,d=s.opening_mm*.5;
    const auto nose=s.nose_mm,shoulder=s.shoulder_mm;
    const auto width=strip.converted&&s.punch_length_mm>0.?s.punch_length_mm:strip.width_mm;
    if(!(a>0.&&a<half_pi&&tip>0.&&tip<half_pi&&h>nose&&w>d&&d>shoulder*std::sin(a)&&
         die_height>d*std::tan(a)-shoulder*(1./std::cos(a)-1.)))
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
    const double reach=nose*std::sin(tip)+(h-nose*(1.-std::cos(tip)))/std::tan(tip);
    const auto shank=(tools.slim_punch||tools.gooseneck)?6.:reach;
    if((tools.slim_punch||tools.gooseneck)&&(tools.punch||shank<=nose*std::sin(tip)||shank>=reach))
        throw std::invalid_argument("Invalid press brake setup.");
    const auto join=nose*(1.-std::cos(tip))+(shank-nose*std::sin(tip))*std::tan(tip);
    Section punch(point(deep?-10.:-shank,h));
    if(deep){
        // Prototype sections based on 14.168 and 19.225. Working heights,
        // throat offsets, web widths, angles and R3 are nominal. The shoulder
        // transitions and head envelope are modeled, without a tool holder.
        // Both flanks leave the exact nose tangentially. Keep the entire back
        // inside that wedge for the adjacent-wall working contact exemption.
        punch.line(point(-10.,tall?188.:160.));
        punch.line(point(-34.,tall?188.:160.));
        punch.line(point(-50.,tall?178.:143.));
        punch.line(point(-50.,nose*(1.-std::cos(tip))+(50.-nose*std::sin(tip))*std::tan(tip)));
    }else if(tools.gooseneck){
        // The entire 12 mm web stays inside the tangent wedge. Its 18 mm
        // offset over a 24 mm rise leaves room on the positive feed side.
        if(tools.slim_punch||join+51.>=h)throw std::invalid_argument("Invalid press brake setup.");
        punch.line(point(-shank,join+51.));
        punch.line(point(-shank-18.,join+40.));
        punch.line(point(-shank-18.,join+24.));
    }
    if(tools.slim_punch||tools.gooseneck)punch.line(point(-shank,join));
    punch.line(round(-tip));
    if(nose>0.)punch.arc(round(0.),round(tip));
    if(tools.slim_punch||tools.gooseneck)punch.line(point(shank,join));
    if(deep){
        const double throat=tall?22.:21.;
        const double face=(tall?9.:10.2)/(2.*std::sin(tip));
        const double y=nose*(1.-std::cos(tip))+(face-nose*std::sin(tip))*std::tan(tip);
        punch.line(point(face,y));
        punch.line(point(-throat,tall?48.:66.));
        punch.line(point(-throat,tall?158.:102.));
        punch.line(point(10.,tall?177.:134.));
    }else if(tools.gooseneck){
        punch.line(point(shank-18.,join+24.));
        punch.line(point(shank-18.,join+40.));
        punch.line(point(shank,join+51.));
    }
    punch.line(point(deep?10.:shank,h));
    const auto lip=[&](double sign,double t){
        return point(sign*(d-shoulder*std::sin(t)),shoulder*(std::cos(t)-1.));
    };
    if(tools.die78&&tools.die)throw std::invalid_argument("Invalid press brake setup.");
    Section die(point(-w,-die_height));
    die.line(point(-w,0.));die.line(lip(-1.,0.));
    if(shoulder>0.)die.arc(lip(-1.,a*.5),lip(-1.,a));
    die.line(point(0.,-d*std::tan(a)+shoulder*(1./std::cos(a)-1.)));
    die.line(lip(1.,a));
    if(shoulder>0.)die.arc(lip(1.,a*.5),lip(1.,0.));
    die.line(point(w,0.));die.line(point(w,-die_height));
    Geometry g;
    const auto die_length=s.die_length_mm==0.?width:s.die_length_mm;
    if(!std::isfinite(die_length)||die_length<width||(tools.die&&s.die_length_mm!=0.))
        throw std::invalid_argument("Invalid press brake setup.");
    const auto at_z=[&](TopoDS_Shape shape,double start){
        if(z0!=start){
            gp_Trsf move;move.SetTranslation(gp_Vec(0.,0.,start-z0));
            shape.Move(TopLoc_Location(move));
        }
        return shape;
    };
    if(tools.layout.stock.empty()){
        g.ram.push_back({s.punch,tools.punch?punch.extrude(z1-z0):at_z(punch.extrude(width),-.5*width)});
    }else{
        const auto& layout=tools.layout;
        if(!tools.slim_punch||!layout.valid()||tools.segment_ids.size()!=layout.stock.size()||
           std::abs(layout.span()-width)>1.e-7)
            throw std::invalid_argument("Invalid press brake setup.");
        punch.line(punch.first);
        const auto profile=BRepBuilderAPI_MakeFace(punch.wire.Wire(),true).Face();
        double z=-.5*layout.span();
        for(std::size_t n=0;n<layout.stock.size();++n){
            if(n==layout.split)z+=layout.gap_mm;
            const auto& piece=punch_stock[layout.stock[n]];
            const auto length=piece.length_mm;
            auto shape=at_z(BRepPrimAPI_MakePrism(profile,gp_Vec(0.,0.,length),true).Shape(),z);
            // Prototype end window. Preserve the full nose and the shank
            // above the opening. The centre of each piece is unrelieved.
            const std::string_view type=piece.type;
            if(type=="left"||type=="right"){
                const auto cut=type=="left"?z-1.:z+length-20.;
                if(join>=12.)throw std::invalid_argument("Invalid press brake setup.");
                shape=combine<BRepAlgoAPI_Cut>(shape,
                    BRepPrimAPI_MakeBox(gp_Pnt(-7.,12.,cut),14.,36.,21.).Shape());
            }
            g.ram.push_back({tools.segment_ids[n],std::move(shape)});
            z+=length;
        }
    }
    g.bed.push_back({s.die,tools.die?die.extrude(z1-z0):at_z(die.extrude(die_length),-.5*die_length)});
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
TopoDS_Shape sheet_band(const Strip& strip,const Placement& p,std::size_t n){
    const auto& station=p.stations[n];
    if(!strip.converted||n%2==0||n>=9)return band_solid(station,p.width(strip,n,0.),strip.gauge_mm);
    // The width law is tied to the developed coordinate, also when flat.
    // This loft is used for explicit geometry queries only.
    BRepOffsetAPI_ThruSections loft(true,false,1.e-7);
    loft.CheckCompatibility(false);
    const auto h=.5*strip.gauge_mm;
    for(int i=0;i<=24;++i){
        const double u=i/24.,w=.5*p.width(strip,n,u);
        const auto frame=station.frame(u);
        const auto at=[&](double d,double z){
            const auto v=frame.at(0.,d);
            return gp_Pnt(v.x,v.y,v.z+z);
        };
        Section ring(at(-h,-w));
        ring.line(at(h,-w));ring.line(at(h,w));ring.line(at(-h,w));ring.line(at(-h,-w));
        loft.AddWire(ring.wire.Wire());
    }
    loft.Build();
    if(!loft.IsDone())throw std::runtime_error("Invalid press brake solid.");
    require_solid(loft.Shape());
    return loft.Shape();
}
Geometry compose(const Strip& strip,const Placement& p,Geometry g){
    gp_Trsf move;
    move.SetTranslation(gp_Vec(0.,p.punch_y,0.));
    for(auto& s:g.ram)s.shape=s.shape.Moved(TopLoc_Location(move));
    for(std::size_t n=0;n<p.stations.size();++n){
        auto solid=sheet_band(strip,p,n);
        if(!p.axes.empty()){
            const auto& a=p.axes.at(n);
            gp_Trsf transform;
            transform.SetValues(a.along.x,a.up.x,a.axis.x,a.origin.x,
                                a.along.y,a.up.y,a.axis.y,a.origin.y,
                                a.along.z,a.up.z,a.axis.z,a.origin.z);
            solid.Move(TopLoc_Location(transform));
        }
        g.sheet.push_back({strip.bands.at(n).id,std::move(solid)});
    }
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
// Position the fingers before the sheet enters. Check the full beam sweep
// against the raised punch and the fixed bed. The intervals below check
// the ram against the stationary gauge and the simultaneous return.
Trial check_gauge(const Backgauge& stops,const Geometry& base,double tip,const Limits& limits){
    if(stops.offset_z<=0.||stops.park_x>stops.spec.max_x)return {Verdict::Blocked};
    const double gap=limits.gap_mm+limits.tolerance_mm;
    if(stops.spec.park_margin<=gap)return {};
    gp_Trsf lift;lift.SetTranslation(gp_Vec(0.,tip,0.));
    Interval test{limits,Phase::Approach,0.,0.,tip};
    for(const auto& block:stops.blocks(stops.x)){
        const auto a=block.low,b=block.high;
        Solid swept{"gauge",BRepPrimAPI_MakeBox(gp_Pnt(a.x,a.y,a.z),
            b.x-a.x+stops.park_x-stops.x,b.y-a.y,b.z-a.z).Shape()};
        const Object travel(swept);
        for(const auto& item:base.bed)test.pair(travel,Object(item),0.);
        for(const auto& item:base.ram){
            Solid raised{item.id,item.shape.Moved(TopLoc_Location(lift))};
            const Object ram(raised);
            if(ram.bounds.CornerMax().X()+gap>=stops.park_x)return {};
            test.pair(travel,ram,0.);
        }
        if(test.hit)return {Verdict::Blocked};
    }
    return {test.refine?Verdict::Unknown:Verdict::Clear};
}
Solid gauge_block(const GaugeBlock& b){
    return {"gauge",BRepPrimAPI_MakeBox(gp_Pnt(b.low.x,b.low.y,b.low.z),
        gp_Pnt(b.high.x,b.high.y,b.high.z)).Shape()};
}
// X and Y bounds are evaluated on analytic bands. The material moves in
// from -X at die height. Its rear support remains on or ahead of the
// fixed stop during insertion and forming. No section crosses a tool end.
FrontTransfer front_transfer(const Strip& strip,const std::vector<double>& before,
        const Operation& op,const Setup& setup,const Tooling& tools,const Limits& limits,
        const Backgauge& stops){
    const auto active=strip.index(op.bend);
    const auto start=stroke(strip,before,op,setup,Phase::Approach,0.);
    const auto end=stroke(strip,before,op,setup,Phase::Bend,1.);
    const auto gap=limits.gap_mm+limits.tolerance_mm;
    const auto h=.5*strip.gauge_mm;
    const auto half=.5*std::abs(strip.bands[active].turn_rad);
    const auto allowance=.5*strip.bands[active].developed_mm;
    double reach=0.,bottom=0.,tool_front=0.;
    const auto baseline=tooling(strip,setup,tools);
    for(const auto* group:{&baseline.ram,&baseline.bed})
        for(const auto& item:*group)tool_front=std::min(tool_front,Object(item).bounds.CornerMin().X());
    for(std::size_t n=0;n<strip.bands.size();++n){
        const auto bounds=[&](const Placement& pose){
            Solid band{"",band_solid(pose.stations[n],strip.width_mm,strip.gauge_mm)};
            return Object(band).bounds;
        };
        const auto blank=bounds(start);
        if(blank.CornerMin().Y()<-limits.tolerance_mm)return {};
        if(n!=active&&((n<active)!=op.reversed)){
            // Front wing rotates up and towards the stops. The free tip of
            // the active arc stays in front of X=0. Bound the rotating wing
            // relative to it, allowing for the tangent slide towards -X.
            const auto x=blank.CornerMax().X()+allowance;
            const auto y=blank.CornerMax().Y()-h;
            if(std::max(x,x*std::cos(half))+std::max(0.,y*std::sin(half))+gap>=stops.x)return {};
        }
        const auto formed=bounds(end);
        reach=std::max(reach,formed.CornerMax().X());
        bottom=std::min(bottom,formed.CornerMin().Y());
    }
    // Reject a support that would still constrain the completed part.
    if(reach>stops.x+limits.tolerance_mm)return {};
    const auto margin=gap+10.-tool_front;
    return {stops.x,stops.x+margin,-bottom+gap+1.,reach+margin};
}
Trial check_motion(const Strip& strip,const std::vector<double>& before,const Operation& op,
                   const Setup& setup,const Tooling& tools,const Limits& limits,bool forward,
                   const std::optional<Backgauge>& stops){
    strip.validate();
    const auto index=strip.index(op.bend);
    const auto& active=strip.bands[index];
    const auto half=std::abs(active.turn_rad)*.5;
    const auto die_width=.5*setup.opening_mm;
    const auto extra=.5*strip.gauge_mm+setup.shoulder_mm;
    if(!std::isfinite(limits.gap_mm)||limits.gap_mm<0.||!std::isfinite(limits.tolerance_mm)||
       limits.tolerance_mm<1.e-7||limits.subdivisions>24||half<=0.||!index||
       index+1>=strip.bands.size()||before.size()!=strip.bands.size())return {};
    const double punch_angle=punch_angle_rad(tools);
    const double die_angle=tools.die78?78.*std::numbers::pi/180.:tools.included_rad;
    if(half>half_pi-.5*std::max(punch_angle,die_angle)||setup.nose_mm>active.inside_mm+1.e-9)
        return {Verdict::Blocked};
    const auto baseline=tooling(strip,setup,tools);
    std::vector<Solid> gauge_sweep;
    if(stops){
        auto gauge=check_gauge(*stops,baseline,setup.lift_mm+strip.gauge_mm,limits);
        if(gauge.verdict!=Verdict::Clear)return gauge;
        // The entire outward excursion of both fingers and the beam
        // bounds their travel even as the ram rises at the same time.
        for(auto block:stops->blocks(stops->x)){
            block.high.x+=stops->park_x-stops->x;
            gauge_sweep.push_back(gauge_block(block));
        }
    }
    const auto gauge_solids=objects(gauge_sweep);
    const auto curved=2.*half*(active.inside_mm+.5*strip.gauge_mm);
    const double change=std::abs(curved-active.developed_mm);
    const double longest=std::max(curved,active.developed_mm);
    const double c=std::cos(half);
    const double available=std::min(strip.bands[index-1].developed_mm,strip.bands[index+1].developed_mm);
    // For a positive tangent slide, R(1-cos b) <= H sin b + D t,
    // where R is the seated reach past the active band, H half the
    // thickness and D half the allowance change. This bounds both slide
    // and its speed, including the switch between contact and release.
    const double h=.5*strip.gauge_mm;
    const double slack=stops?h+.5*change/std::sin(half):0.;
    const double slide_speed=stops?(.5*change+.5*longest*half+
        half*(h+2.*slack+slack*std::tan(half)))/c:0.;
    const auto max_slide=[&](double lo,double hi){
        if(!stops)return 0.;
        const auto reach=stops->x-.5*active.developed_mm;
        const double excess=.5*change*hi+h*std::sin(half*hi)-reach*(1.-std::cos(half*lo));
        return std::max(0.,excess)/std::cos(half*hi);
    };
    // Both contact points must remain on the incident walls. Refine the
    // support bound independently of broad-phase collision pruning.
    const auto support=[&](auto&& self,double lo,double hi,unsigned depth)->Verdict{
        const double first=std::lerp(active.developed_mm,curved,lo);
        const double last=std::lerp(active.developed_mm,curved,hi);
        const double a=half*lo,b=half*hi;
        const double low=.5*std::min(first,last)*(b==0.?1.:std::sin(b)/b)+extra*std::sin(a);
        const double high=.5*std::max(first,last)*(a==0.?1.:std::sin(a)/a)+extra*std::sin(b);
        if(die_width>=high&&(die_width-low)/std::cos(b)+max_slide(lo,hi)<=available)return Verdict::Clear;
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
            speed[j]=bend_speed+half*(reach+slack*std::tan(half))+slide_speed;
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
        const auto& w=op.withdrawal;
        const bool shifting=w.shift_mm>0.&&phase==Phase::Retract;
        const bool exchange=phase==Phase::Insert||phase==Phase::Withdraw;
        const bool pulling=phase==Phase::Withdraw&&(w.shift_mm>0.||lo>=.5);
        const double ram_travel=forming?drop_speed:exchange?0.:setup.lift_mm;
        // Intervals are split at the velocity changes below. The rigid
        // motion of every band is affine on each interval after forming.
        double sheet_travel=0.;
        if(phase==Phase::Insert)sheet_travel=op.front.feed_mm;
        else if(phase==Phase::Withdraw)sheet_travel=w.shift_mm>0.?w.pull_mm:
            2.*(pulling?op.front.pull_mm:op.front.raise_mm);
        else if(shifting&&lo>=w.shift_start&&hi<=w.shift_end)sheet_travel=w.shift_mm/(w.shift_end-w.shift_start);
        else if(shifting&&lo>=w.lift_start&&hi<=w.shift_start)sheet_travel=w.raise_mm/(w.shift_start-w.lift_start);
        const auto gap=limits.gap_mm+limits.tolerance_mm;
        for(std::size_t i=0;i<sheet.size();++i){
            if(!exchange)for(std::size_t j=i+2;j<sheet.size();++j){
                const bool relative=forming&&i<=index&&j>=index;
                const bool slides=forming&&stops&&(i==index+1||j==index-1);
                test.pair(sheet[i],sheet[j],relative?width*(speed[i]+speed[j]):slides?width*slide_speed:0.);
            }
            if(exchange){
                // During horizontal travel the Y separation is invariant.
                // During the initial vertical lift the die contacts open.
                for(const auto& item:ram){
                    if((pulling||phase==Phase::Insert)&&
                       sheet[i].bounds.CornerMax().Y()+gap<item.bounds.CornerMin().Y())continue;
                    test.pair(sheet[i],item,width*sheet_travel);
                }
                for(std::size_t j=0;j<bed.size();++j){
                    if(!j&&!pulling&&(phase==Phase::Insert||(i+1>=index&&i<=index+1)))continue;
                    if(sheet[i].bounds.CornerMin().Y()>bed[j].bounds.CornerMax().Y()+gap)continue;
                    test.pair(sheet[i],bed[j],width*sheet_travel);
                }
                continue;
            }
            // Only the ideal nose, V and the two immediate support walls
            // have analytic working contact. Additional solids are never
            // exempt, even if they belong to the same tool assembly.
            const auto first=i+1>=index&&i<=index+1?1u:0u;
            const auto skip=first?std::max<std::size_t>(1,tools.layout.stock.size()):0;
            // The incident bands are free of the nose before the lift.
            // Their initial vertical lift separates the support tangencies.
            // From the start of lateral motion test every die surface too.
            for(std::size_t j=pulling||(shifting&&lo>=w.lift_start)?0:skip;j<ram.size();++j)
                test.pair(sheet[i],ram[j],width*(forming?speed[i]:ram_travel+sheet_travel));
            for(std::size_t j=pulling||(shifting&&lo>=w.shift_start)?0:first;j<bed.size();++j)
                test.pair(sheet[i],bed[j],width*(forming?speed[i]+drop_speed:sheet_travel));
        }
        for(const auto& a:ram){
            for(const auto& b:bed)test.pair(a,b,width*ram_travel);
            for(const auto& g:gauge_solids)
                if(a.bounds.CornerMax().X()+gap>=g.bounds.CornerMin().X())
                    test.pair(a,g,width*ram_travel);
        }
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
    if(stops){
        const auto feed=interval(interval,Phase::Insert,0.,1.,limits.subdivisions);
        if(feed.verdict!=Verdict::Clear)return feed;
    }
    for(int j=0;j<3;++j){
        const auto phase=static_cast<Phase>(forward?j:2-j);
        if(op.withdrawal.shift_mm>0.&&phase==Phase::Retract){
            using W=Withdrawal;
            const double times[]{0.,W::lift_start,W::shift_start,W::shift_end,1.};
            for(int k=0;k<4;++k){
                const auto n=forward?k:3-k;
                const auto test=interval(interval,phase,times[n],times[n+1],limits.subdivisions);
                if(test.verdict!=Verdict::Clear)return test;
            }
            const auto pull=interval(interval,Phase::Withdraw,0.,1.,limits.subdivisions);
            if(pull.verdict!=Verdict::Clear)return pull;
            continue;
        }
        for(double endpoint:{0.,1.}){
            const auto check=interval(interval,phase,endpoint,endpoint,0);
            if(check.verdict!=Verdict::Clear)return check;
        }
        const auto check=interval(interval,phase,0.,1.,limits.subdivisions);
        if(check.verdict!=Verdict::Clear)return check;
    }
    if(stops){
        if(op.withdrawal.shift_mm>0.)return {Verdict::Clear};
        for(int i=0;i<2;++i){
            const auto start=forward?.5*i:.5*(1-i);
            const auto test=interval(interval,Phase::Withdraw,start,start+.5,limits.subdivisions);
            if(test.verdict!=Verdict::Clear)return test;
        }
        return {Verdict::Clear};
    }
    for(auto phase:{Phase::Insert,Phase::Withdraw}){
        const auto test=exchange(phase);
        if(test.verdict!=Verdict::Clear)return test;
    }
    return {Verdict::Clear};
}

// A failed axial exit can still permit a lift, roll around the active
// bend centre and pull towards the operator (-X). Only built-in tools
// with an unobstructed front and two upright end walls qualify.
std::optional<Withdrawal> front_exit(const Strip& part,const BoxSection& section,
        const std::vector<double>& before,const Operation& op,const Setup& setup,
        const Tooling& tools,const Limits& limits,const std::optional<Backgauge>& stops,
        const Placement& p){
    if(!limits.allow_tilt||!part.converted||op.reversed||(!tools.gooseneck&&!tools.slim_punch)||
       !tools.layout.stock.empty()||op.withdrawal.tilt_rad!=0.)return {};
    const auto h=.5*part.gauge_mm,r=part.bands[section.root].inside_mm;
    const auto centre=p.stations[section.root].frame(.5).at(0.,r+h);
    const double gap=limits.gap_mm+limits.tolerance_mm+1.e-6;
    // U runs along the base away from the active bend, V up its wall.
    // Once folded, every skin is a line or an axis-aligned quarter
    // circle in UV. Its extrema are attained on its two end sections.
    struct Bounds {double u0=1.e100,u1=-1.e100,v0=1.e100,v1=-1.e100;};
    std::vector<Bounds> bands;
    const auto k=std::sqrt(.5);
    for(auto i:section.indices){
        Bounds b;
        for(double end:{0.,1.})for(double d:{-h,h}){
            const auto pt=p.point(i,end,d,0.);
            const double x=pt.x-centre.x,y=pt.y-centre.y;
            const double u=k*(y-x),v=k*(y+x);
            b.u0=std::min(b.u0,u);b.u1=std::max(b.u1,u);
            b.v0=std::min(b.v0,v);b.v1=std::max(b.v1,v);
        }
        bands.push_back(b);
    }
    const auto longitudinal=bands.size();
    for(auto j:{section.near_bend,section.far_bend}){
        if(!before[j]||part.return_bend(j)||.5*(part.base_span(section.root)-setup.punch_length_mm)<=gap)return {};
        // These sides stay beyond the punch ends throughout the motion.
        bands.push_back({-r,part.base_span(j)+r,-r-2.*h,part.bands[j+1].developed_mm});
    }
    // Clear the entire die top before rolling. The initial vertical
    // translation separates the existing shoulder contacts monotonically.
    double y=0.;
    for(const auto& b:bands)y=std::max(y,std::hypot(std::min(0.,b.u0),std::min(0.,b.v0)));
    y+=gap+.5;
    const double tip=p.punch_y-y;
    if(tip<=gap||y<=centre.y)return {};
    const double left=tools.gooseneck?24.:6.;
    for(int degrees=1;degrees<=35;++degrees){
        if(limits.stop&&limits.stop())return {};
        const double angle=degrees*std::numbers::pi/180.;
        const double s=std::sin(.5*half_pi+angle),c=std::cos(.5*half_pi+angle);
        // For every intermediate angle the punch lies above these two
        // support planes. The offset web grows by at most 18 mm over
        // 24 mm rise, so its lower support is bounded by the two ends.
        const double min_u=k*(tip-6.);
        const double min_v=std::min(tip*c-6.*s,(tip+24.)*c-left*s);
        double max_x=0.;
        bool clear=true;
        for(std::size_t n=0;n<bands.size();++n){
            const auto& b=bands[n];
            // X = -U cos + V sin. Bound the entire angle interval, then
            // the complete straight pull at the chosen angle.
            const double right=std::max(-b.u0*k,-b.u0*c)+std::max(b.v1*k,b.v1*s);
            max_x=std::max(max_x,right);
            if(n>=longitudinal||right<-left-gap||b.v1<min_v-gap)continue;
            // A band separated along U during rotation must pass under
            // the tip during the pull, when U separation can disappear.
            if(b.u1>=min_u-gap||b.u1*s+b.v1*c>=tip-gap){clear=false;break;}
        }
        if(!clear||(stops&&max_x+gap>=stops->park_x))continue;
        return Withdrawal{y-centre.y,angle,max_x+std::max(left,tools.die_half_width_mm)+gap+10.};
    }
    return {};
}

// With centred, equal-width tooling the two end flaps stay beyond the
// tool ends throughout forming. In the base frame every flap remains in
// its own exterior half-space. Perpendicular flaps are separated by at
// least the end setback, even while the active arc changes radius.
Trial check_box(const Strip& part,const std::vector<double>& before,const Operation& op,
                const Setup& setup,const Tooling& tools,const Limits& limits,bool forward){
    const auto section=box_section(part,before,op);
    const auto width=section.route.width_mm;
    const auto active=part.index(op.bend);
    const bool forming_return=active>=9;
    if(!part.returns.empty()){
        for(std::size_t n=1;n<part.bands.size();n+=2){
            const auto group=part.forming_group(n),current=part.forming_group(active);
            if((group<current&&before[n]!=1.)||(group>current&&before[n]!=0.))return {};
        }
    }
    const double inset=.5*(part.base_span(section.root)-width);
    if(part.converted&&std::abs(setup.punch_length_mm-width)>1.e-7)return {};
    if(tools.punch||tools.die||!tools.ram.empty()||!tools.bed.empty()||
       (!forming_return&&inset<=limits.gap_mm+limits.tolerance_mm)||.05*width<=limits.gap_mm+limits.tolerance_mm)
        return {};
    std::optional<Backgauge> stops;
    if(tools.backgauge)stops=locate_backgauge(part,before,op,setup,*tools.backgauge);
    auto main=check_motion(section.route,section.state,op,setup,tools,limits,forward,stops);
    if(main.verdict==Verdict::Blocked&&main.witness&&main.witness->phase==Phase::Retract&&
       limits.allow_shift&&part.converted&&!op.reversed&&!forming_return&&part.returns.size()==1&&
       part.return_bend(active)&&tools.deep!=DeepPunch::None&&tools.layout.stock.empty()&&
       before[section.near_bend]&&before[section.far_bend]){
        // In the final bend the two transverse walls stay outside both
        // punch ends. They rise from the same base support tangent and
        // stay above the die throughout a vertical lift, then XY travel.
        // Bound the rearward excursion by the unused gauge park margin.
        const auto gap=limits.gap_mm+limits.tolerance_mm;
        const auto engaged=stroke(section.route,section.state,op,setup,Phase::Retract,0.);
        Operation candidate=op;
        auto& w=candidate.withdrawal;
        w.raise_mm=part.gauge_mm+std::max(0.,-engaged.punch_y)+gap+1.;
        w.shift_mm=12.+gap;
        const auto lip=part.return_bend(active);
        const double reach=part.bands[active+1].developed_mm+part.bands[lip+1].developed_mm+
            part.bands[active].inside_mm+part.bands[lip].inside_mm+2.*part.gauge_mm;
        w.pull_mm=w.shift_mm+reach+std::max(50.,tools.die_half_width_mm)+gap+10.;
        if((!stops||w.shift_mm+gap<stops->spec.park_margin)&&
           check_motion(section.route,section.state,candidate,setup,tools,limits,forward,stops).verdict==Verdict::Clear)
            main={Verdict::Clear,{},w};
    }
    if(stops){
        // Front exchange preserves Z. The transverse flaps stay beyond
        // the punch ends and outside both finger tracks. Flat wings on
        // the first return stroke project into the base. Upright wings
        // can lean towards the beam by at most their full height.
        const double gap=limits.gap_mm+limits.tolerance_mm;
        if(stops->offset_z+.5*stops->spec.bar_width+gap>=.5*part.base_span(section.root))return {};
        for(auto j:{section.near_bend,section.far_bend}){
            const auto lip=part.return_bend(j);
            const double height=before[j]?part.bands[j].inside_mm+part.gauge_mm+
                part.bands[j+1].developed_mm+(lip?part.bands[lip].inside_mm:0.):
                lip&&before[lip]?part.bands[lip].inside_mm+part.gauge_mm+part.bands[lip+1].developed_mm:0.;
            if(height+gap>=stops->spec.bar_length)return {};
        }
        if(main.verdict!=Verdict::Clear&&main.witness&&main.witness->phase==Phase::Withdraw&&!forming_return){
            const auto p=stroke(part,before,op,setup,Phase::Retract,1.);
            if(auto path=front_exit(part,section,before,op,setup,tools,limits,stops,p))
                return {Verdict::Clear,{},*path};
        }
        return main;
    }
    if(main.verdict!=Verdict::Clear)return main;
    // During return strokes all transverse wings are still flat. Their XY
    // projections are covered by the base and its two straight extensions.
    if(forming_return)return main;

    // A longer die remains below the same support tangent.
    // During axial exchange only the far end crosses the tools. Projection
    // onto XY is exact for each full-width straight or quarter-circle band:
    // its local height covers a complete interval. The V supports the
    // underside of the base. Every projection is above that same support
    // tangent, so the end can slide across the die without penetration.
    const auto i=section.far_bend;
    const auto half=.5*part.gauge_mm;
    std::vector<std::size_t> crossing{i,i+1};
    if(const auto j=part.return_bend(i)){
        if(before[i]!=0.)return {};
        crossing.insert(crossing.end(),{j,j+1});
    }
    const auto baseline=tooling(part,setup,tools);
    for(auto phase:{Phase::Insert,Phase::Withdraw}){
        if(limits.stop&&limits.stop())return {};
        // The shifted path has been checked through the complete front
        // pull. It never sweeps a transverse wall across the punch.
        if(phase==Phase::Withdraw&&main.withdrawal.shift_mm>0.)return main;
        const auto p=stroke(part,before,op,setup,phase,phase==Phase::Insert?1.:0.);
        const auto& axes=p.axes[i];
        const auto mid=p.stations[0].frame(.5);
        gp_Trsf lift;lift.SetTranslation(gp_Vec(0.,p.punch_y,0.));
        for(const auto& piece:baseline.ram){
            Solid raised{piece.id,piece.shape.Moved(TopLoc_Location(lift))};
            const Object punch(raised);
            for(auto j:crossing){
                const auto root=j%2?j:j-1;
                const bool formed=before[root]!=0.;
                const auto& bend=part.bands[root];
                const auto& wall=part.bands[root+1];
                const auto radius=bend.inside_mm+half;
                const auto low=formed&&j==root+1?radius:-half;
                const auto high=!formed?half:j==root?radius:radius+wall.developed_mm;
                // The widest transverse section bounds the full corner.
                // A hit in the widening bend margin needs a real witness.
                const auto span=p.width(part,j,1.);
                const auto centre=mid.at(-.5*span,0.);
                const auto shift=.5*(low+high);
                Station band{{{centre.x+axes.up.x*shift,centre.y+axes.up.y*shift,0.},mid.heading},span,0.};
                Solid sweep{part.bands[j].id,band_solid(band,width,high-low)};
                Interval test{limits,phase,0.,p.stations[part.index(op.bend)].turn,p.punch_y};
                test.pair(Object(sweep),punch,0.);
                if(test.hit){
                    if(phase==Phase::Withdraw)
                        if(auto path=front_exit(part,section,before,op,setup,tools,limits,stops,p))
                            return {Verdict::Clear,{},*path};
                    // Recover a real point on the moving flap at this segment's midspan.
                    // The arc at a given height intersects the outer cylinder.
                    auto& w=*test.hit;
                    const double y=std::clamp((w.location.x-mid.origin.x)*axes.up.x+
                                              (w.location.y-mid.origin.y)*axes.up.y,low,high);
                    if(part.converted&&j==i){
                        const double x=std::abs((w.location.x-mid.origin.x)*std::cos(mid.heading)+
                                                (w.location.y-mid.origin.y)*std::sin(mid.heading));
                        if(x>.5*part.base_span(j))return {};
                    }
                    const double outer=radius+half;
                    const auto offset=p.stations[root].start.origin.x+
                        (!formed?(j==root?.5*bend.developed_mm:bend.developed_mm+.5*wall.developed_mm)
                        :j==root?std::sqrt(std::max(0.,outer*outer-(radius-y)*(radius-y))):radius);
                    w.location.z=.5*(punch.bounds.CornerMin().Z()+punch.bounds.CornerMax().Z());
                    const double u=(axes.origin.z+offset-w.location.z)/p.travel_mm;
                    w.fraction=phase==Phase::Insert?1.-u:u;
                    return {Verdict::Blocked,w};
                }
                if(test.refine)return {};
            }
        }
    }
    return {Verdict::Clear};
}
}
Trial verify_stroke(const Strip& strip,const std::vector<double>& before,const Operation& op,
                    const Setup& s,const Tooling& tools,const Limits& limits,bool forward){
    try{
        Operation path{op.bend,op.setup,op.reversed};
        std::optional<Backgauge> stops;
        if(tools.backgauge){
            stops=locate_backgauge(strip,before,path,s,*tools.backgauge);
            if(stops->offset_z<=0.||stops->park_x>stops->spec.max_x)return {Verdict::Blocked};
            if(strip.four_wall_box){
                const auto section=box_section(strip,before,path);
                if(strip.converted&&std::abs(s.punch_length_mm-section.route.width_mm)>1.e-7)return {};
                path.front=front_transfer(section.route,section.state,path,s,tools,limits,*stops);
            }else path.front=front_transfer(strip,before,path,s,tools,limits,*stops);
            if(!(path.front.feed_mm>0.))return {};
        }
        auto trial=strip.four_wall_box?check_box(strip,before,path,s,tools,limits,forward):
            check_motion(strip,before,path,s,tools,limits,forward,stops);
        trial.front=path.front;
        if((op.front!=FrontTransfer{}&&op.front!=trial.front)||
           (op.withdrawal!=Withdrawal{}&&op.withdrawal!=trial.withdrawal))return {};
        return trial;
    }
    catch(const Standard_Failure&){return {};}
    catch(const std::exception&){return {};}
}
}
