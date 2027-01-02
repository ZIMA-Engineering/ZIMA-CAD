#include <zima/cam/print_job.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <clipper2/clipper.h>
#include <BRepBndLib.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Builder.hxx>
#include <TopoDS_Compound.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepTools.hxx>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Quaternion.hxx>
#include <gp_Trsf.hxx>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>
#include <numbers>
#include <utility>

namespace zima::cam::printing {
namespace {
gp_Trsf machine_to_model(const Plate& plate,Point volume){
    const auto angle=plate.rotation_degrees;
    constexpr double rad=std::numbers::pi/180.;
    gp_Quaternion rotation;
    rotation.SetEulerAngles(gp_Extrinsic_XYZ,angle.x*rad,angle.y*rad,angle.z*rad);
    gp_Trsf transform;
    transform.SetRotation(rotation);
    const auto o=plate.origin;
    const auto center=gp_Vec(volume.x*.5,volume.y*.5,0).Transformed(transform);
    transform.SetTranslationPart(gp_Vec(o.x,o.y,o.z)-center);
    return transform;
}
namespace cl=Clipper2Lib;
using Paths=cl::Paths64;
using Ring=cl::Path64;
using P=cl::Point64;
using I=std::int64_t;
constexpr I unit=100000;
constexpr double width=road_width*unit;
constexpr auto rule=cl::FillRule::NonZero;
constexpr std::size_t max_moves=2000000;
void guard(std::stop_token stop) {
    if(stop.stop_requested())throw Failure(Issue::Cancelled);
}
Point orient(Point p,Up up){
    switch(up){
    case Up::Z:return p;
    case Up::MinusZ:return {p.x,-p.y,-p.z};
    case Up::X:return {p.y,p.z,p.x};
    case Up::MinusX:return {p.y,-p.z,-p.x};
    case Up::Y:return {p.x,-p.z,p.y};
    case Up::MinusY:return {p.x,p.z,-p.y};
    }
    throw Failure(Issue::Geometry);
}
Paths offset(const Paths& p,double distance){
    if(p.empty())return {};
    return cl::InflatePaths(p,distance,cl::JoinType::Round,cl::EndType::Polygon,2.,.003*unit);
}
Paths add(const Paths& a,const Paths& b){
    if(a.empty())return b;
    if(b.empty()||a==b)return a;
    return cl::Union(a,b,rule);
}
Paths subtract(const Paths& a,const Paths& b){
    if(a.empty()||a==b)return {};
    if(b.empty())return a;
    return cl::Difference(a,b,rule);
}
struct Segment { P a,b; };
struct Slice {
    double z{},middle{};
    Paths part,base,contact;
    int bridge{}; // 1 along X, 2 along Y
};

// Each crossing is computed from its lower endpoint. Half-open intervals
// count a vertex on the slicing plane exactly once per crossing. The same
// quantization is applied on both sides of every face seam.
using Key=std::pair<I,I>;
Key key(P p){return {p.x,p.y};}
Paths stitch(const std::vector<Segment>& cuts) {
    std::map<Key,std::vector<std::size_t>> links;
    for(std::size_t k=0;k<cuts.size();++k) {
        links[key(cuts[k].a)].push_back(k);
        links[key(cuts[k].b)].push_back(k);
    }
    for(const auto& [_,edges]:links)if(edges.size()%2)throw Failure(Issue::Section);
    std::vector<bool> used(cuts.size());
    Paths contours;
    for(std::size_t k=0;k<cuts.size();++k){
        if(used[k])continue;
        Ring loop;
        auto at=cuts[k].a;
        do {
            loop.push_back(at);
            auto& available=links.at(key(at));
            while(!available.empty()&&used[available.back()])available.pop_back();
            if(available.empty())throw Failure(Issue::Section);
            auto index=available.back();available.pop_back();used[index]=true;
            const auto& line=cuts[index];
            at=line.a==at?line.b:line.a;
        }while(at!=loop.front());
        if(loop.size()>=3)contours.push_back(std::move(loop));
    }
    // Even/odd also cancels a double trace at a local minimum.
    if(contours.empty())return {};
    auto rings=cl::Union(contours,cl::FillRule::EvenOdd);
    // A diagonal in a flat manufacturing face creates a moving split point.
    // Eliminate those points so vertical walls reuse identical skin masks.
    const auto less=[](P l,P r){return key(l)<key(r);};
    for(auto& ring:rings){
        ring=cl::TrimCollinear(ring);
        std::rotate(ring.begin(),std::min_element(ring.begin(),ring.end(),less),ring.end());
    }
    std::erase_if(rings,[](const Ring& r){return r.size()<3;});
    std::sort(rings.begin(),rings.end(),[&](const Ring& l,const Ring& r){
        return std::lexicographical_compare(l.begin(),l.end(),r.begin(),r.end(),less);
    });
    return rings;
}

std::vector<Slice> sections(const TopoDS_Shape& solid,const Settings& cfg,Point& size,std::stop_token stop,
                            std::span<const TopoDS_Shape> bodies) {
    Bnd_Box bounds;
    BRepBndLib::AddOptimal(solid,bounds,false,false);
    if(bounds.IsVoid()||bounds.IsOpen())throw Failure(Issue::Geometry);
    double x,y,z,u,v,w;bounds.Get(x,y,z,u,v,w);
    const auto a=orient({x,y,z},cfg.up),b=orient({u,v,w},cfg.up);
    size={std::abs(a.x-b.x),std::abs(a.y-b.y),std::abs(a.z-b.z)};
    if(!(size.x>0&&size.y>0&&size.z>0))throw Failure(Issue::Geometry);
    if(size.x>cfg.volume.x+1.e-6||size.y>cfg.volume.y+1.e-6||size.z>cfg.volume.z+1.e-6)
        throw Failure(Issue::Envelope);
    if(size.z<.05)throw Failure(Issue::TooThin);
    const Point shift=cfg.plate?Point{}:Point{(cfg.volume.x-size.x)*.5-std::min(a.x,b.x),
                      (cfg.volume.y-size.y)*.5-std::min(a.y,b.y),-std::min(a.z,b.z)};
    if(cfg.plate&&(x< -1.e-6||y< -1.e-6||z< -1.e-6||u>cfg.volume.x+1.e-6||
        v>cfg.volume.y+1.e-6||w>cfg.volume.z+1.e-6))throw Failure(Issue::Envelope);
    // Share any remainder over all layers to avoid a microscopic last skin.
    const auto build_height=cfg.plate?w:size.z;
    const auto count=std::size_t(std::max(1.,std::ceil((build_height-1.e-6)/cfg.height)));
    const double height=std::min(build_height,cfg.volume.z)/count;
    std::vector<Slice> result(count);
    for(std::size_t i=0;i<count;++i) {
        result[i].z=std::min((i+1)*height,cfg.volume.z);
        result[i].middle=(i+.5)*height;
    }
    // The B-rep is private to this explicit CAM calculation. Never slice an
    // interactive display packet, which depends on the viewer's quality.
    BRepTools::Clean(solid);
    BRepMesh_IncrementalMesh mesher(solid,.01,false,.12,true);
    if(!mesher.IsDone())throw Failure(Issue::Geometry);
    guard(stop);
    std::size_t total=0;
    const auto section_body=[&](const TopoDS_Shape& body){
      std::vector<Paths> layers(count);
      for(TopExp_Explorer part(body,TopAbs_SOLID);part.More();part.Next()){
        std::vector<std::vector<Segment>> cuts(count);
        for(TopExp_Explorer faces(part.Current(),TopAbs_FACE);faces.More();faces.Next()){
            guard(stop);
            TopLoc_Location location;
            const auto mesh=BRep_Tool::Triangulation(TopoDS::Face(faces.Current()),location);
            if(mesh.IsNull())throw Failure(Issue::Section);
            std::vector<Point> nodes(mesh->NbNodes()+1);
            for(int j=1;j<=mesh->NbNodes();++j){
                const auto p=mesh->Node(j).Transformed(location.Transformation());
                const auto q=orient({p.X(),p.Y(),p.Z()},cfg.up);
                nodes[j]={q.x+shift.x,q.y+shift.y,q.z+shift.z};
            }
            for(int j=1;j<=mesh->NbTriangles();++j){
                int ia,ib,ic;mesh->Triangle(j).Get(ia,ib,ic);
                std::array<Point,3> points{nodes[ia],nodes[ib],nodes[ic]};
                std::sort(points.begin(),points.end(),[](Point l,Point r){return l.z<r.z;});
                const auto [low,mid,high]=points;
                if(high.z<=low.z)continue;
                auto first=std::lower_bound(result.begin(),result.end(),low.z,
                    [](const Slice& s,double h){return s.middle<h;});
                for(auto it=first;it!=result.end()&&it->middle<high.z;++it){
                    const auto intersect=[&](Point l,Point h){
                        double t=(it->middle-l.z)/(h.z-l.z);
                        return P(std::llround(std::lerp(l.x,h.x,t)*unit),
                                 std::llround(std::lerp(l.y,h.y,t)*unit));
                    };
                    const auto p=intersect(low,high);
                    const auto q=it->middle<mid.z?intersect(low,mid):intersect(mid,high);
                    if(p==q)continue;
                    if(++total>8000000)throw Failure(Issue::Limit);
                    cuts[it-result.begin()].push_back({p,q});
                }
            }
        }
        for(std::size_t i=0;i<count;++i){
            guard(stop);
            if(cuts[i].empty())continue;
            auto loops=stitch(cuts[i]);
            if(layers[i].empty())layers[i]=std::move(loops);
            else layers[i]=add(layers[i],loops);
        }
      }
      if(std::ranges::all_of(layers,[](const auto& layer){return layer.empty();}))throw Failure(Issue::TooThin);
      // A nominal vertical gap can disappear on the layer grid. Test before
      // merging this source into the shared material and support calculation.
      if(bodies.size()>1)for(std::size_t i=0;i<count;++i){
          if(layers[i].empty())continue;
          for(auto j=i?i-1:0;j<=std::min(count-1,i+1);++j)
              if(!result[j].part.empty()&&!cl::Intersect(layers[i],result[j].part,rule).empty())
                  throw Failure(Issue::Clearance);
      }
      for(std::size_t i=0;i<count;++i){
          if(result[i].part.empty())result[i].part=std::move(layers[i]);
          else if(!layers[i].empty())result[i].part=add(result[i].part,layers[i]);
      }
    };
    if(bodies.empty())section_body(solid);
    else for(const auto& body:bodies)section_body(body);
    return result;
}

// Qualify only short, two-ended spans. Both full anchoring strips must
// already contain material. A free cantilever cannot qualify as a bridge.
int bridge_axis(const Ring& area,const Paths& lower){
    const auto b=cl::GetBounds(area);
    const auto backed=[&](I x,I y,I u,I v) {
        return subtract({Ring{{x,y},{u,y},{u,v},{x,v}}},lower).empty();
    };
    constexpr I pad=I(width);
    if(b.Width()<=24*unit&&backed(b.left-pad,b.top,b.left,b.bottom)&&
       backed(b.right,b.top,b.right+pad,b.bottom))return 1;
    if(b.Height()<=24*unit&&backed(b.left,b.top-pad,b.right,b.top)&&
       backed(b.left,b.bottom,b.right,b.bottom+pad))return 2;
    return 0;
}
bool support_plan(std::vector<Slice>& slices,const Settings& cfg,std::stop_token stop){
    bool unresolved=false;
    for(std::size_t i=1;i<slices.size();++i){
        guard(stop);
        auto& current=slices[i];
        const auto& lower=slices[i-1].part;
        if(current.part==lower)continue;
        auto over=subtract(current.part,lower);
        if(over.empty())continue;
        const double rise=(current.z-slices[i-1].z)*unit;
        auto contacts=subtract(current.part,offset(lower,rise));
        if(contacts.empty())continue;
        for(const auto& ring:over){
            if(!cl::IsPositive(ring))continue;
            const int axis=bridge_axis(ring,lower);
            if(axis&&(!current.bridge||current.bridge==axis)){
                current.bridge=axis;
                contacts=subtract(contacts,{ring});
            }
        }
        if(contacts.empty())continue;
        if(!cfg.supports||i<2){
            if(!offset(contacts,-.5*width).empty())unresolved=true;
            continue;
        }
        // One free layer below the contact and two dense interface layers.
        auto& top=slices[i-2];
        top.contact=add(top.contact,contacts);
    }
    Paths needed,previous;
    for(std::size_t j=slices.size();j-->0;){
        guard(stop);
        auto& s=slices[j];
        const auto seed=std::exchange(s.contact,Paths{});
        const auto dense=add(previous,seed);
        previous=seed;
        needed=add(needed,seed);
        if(needed.empty())continue;
        auto allowed=offset(s.part,.6*width);
        const auto remaining=subtract(needed,allowed);
        if(!offset(subtract(needed,remaining),-.5*width).empty())unresolved=true;
        needed=remaining;
        if(!dense.empty())s.contact=cl::Intersect(dense,needed,rule);
        s.base=subtract(needed,s.contact);
    }
    // Supports starting on the model or trapped inside it need another plan.
    // Preview only columns reachable by a straight pass from the plate.
    Paths reachable;
    for(std::size_t j=0;j<slices.size();++j){
        guard(stop);
        auto& s=slices[j];
        if(j){
            s.base=cl::Intersect(s.base,reachable,rule);
            s.contact=cl::Intersect(s.contact,reachable,rule);
        }
        reachable=add(s.base,s.contact);
    }
    return unresolved;
}

struct Builder {
    Point tip=print_start;
    std::size_t count{};
    std::vector<Layer> layers;
    double height{};
    int feed_percent{100};
    void move(Point to,Role role,double speed){
        if(to==tip)return;
        if(++count>max_moves)throw Failure(Issue::Limit);
        const double length=std::hypot(to.x-tip.x,to.y-tip.y);
        const double w=role==Role::Travel?0.:road_width;
        // Never publish a job with a road that the packed GPU format
        // cannot represent. The renderer must not fail inside paintGL.
        if(w&&float(to.x-tip.x)==0&&float(to.y-tip.y)==0)throw Failure(Issue::TooThin);
        if(w&&layers.size()==1)speed=std::min(speed,1200.);
        if(w)speed=std::round(speed*feed_percent/100.);
        layers.back().moves.push_back({to,role,speed,w,length*w*height});
        tip=to;
    }
    Point point(P p)const{return {double(p.x)/unit,double(p.y)/unit,layers.back().top_mm};}
    void start(P p){
        auto dest=point(p);
        if(dest.z>tip.z)move({tip.x,tip.y,dest.z},Role::Travel,300.);
        move({dest.x,dest.y,tip.z},Role::Travel,4800.);
        move(dest,Role::Travel,300.);
    }
    void perimeter(const Paths& area,Role role){
        for(const auto& ring:area){
            if(ring.size()<3)continue;
            const auto nearest=std::min_element(ring.begin(),ring.end(),[&](P a,P b){
                const auto d=[&](P q){return std::hypot(point(q).x-tip.x,point(q).y-tip.y);};
                return d(a)<d(b);
            });
            start(*nearest);
            for(std::size_t i=1;i<=ring.size();++i)
                move(point(ring[(i+std::size_t(nearest-ring.begin()))%ring.size()]),role,2100.);
        }
    }
    // Scan the full compound contour using half-open crossings. Sorting each
    // row once preserves holes, islands and concave notches in the same pass.
    void hatch(const Paths& area,bool vertical,double pitch,Role role) {
        if(area.empty())return;
        const auto bounds=cl::GetBounds(area);
        const auto first=vertical?bounds.left:bounds.top,last=vertical?bounds.right:bounds.bottom;
        if(last<=first)return;
        const auto n=std::max(1,int(std::ceil((last-first)/pitch-1.e-9)));
        std::vector<std::vector<I>> rows(n);
        const auto y=[&](int i){return first+(i+.5)*(last-first)/n;};
        for(const auto& ring:area){
            if(ring.empty())continue;
            P a=ring.back();
            for(auto b:ring){
                auto l=a,h=b;a=b;
                if(vertical){std::swap(l.x,l.y);std::swap(h.x,h.y);}
                if(h.y==l.y)continue;
                if(h.y<l.y)std::swap(l,h);
                const auto index=[&](I v){return std::clamp(int(std::ceil(double(v-first)*n/(last-first)-.5)),0,n);};
                for(int i=index(l.y),end=index(h.y);i<end;++i)
                    rows[i].push_back(std::llround(l.x+(y(i)-l.y)*double(h.x-l.x)/(h.y-l.y)));
            }
        }
        for(int i=0;i<n;++i){
            auto& row=rows[i];
            if(row.size()%2)throw Failure(Issue::Section);
            std::sort(row.begin(),row.end());
            if(i%2)std::reverse(row.begin(),row.end());
            auto pt=[&](I t){const I c=std::llround(y(i));return vertical?P(c,t):P(t,c);};
            for(std::size_t j=0;j<row.size();j+=2){
                if(std::abs(row[j+1]-row[j])<.02*unit)continue;
                start(pt(row[j]));
                move(point(pt(row[j+1])),role,role==Role::Bridge?1200.:2700.);
            }
        }
    }
};

Job plan(const TopoDS_Shape& solid,Settings cfg,std::stop_token stop,std::span<const TopoDS_Shape> bodies={}){
    if(!std::isfinite(cfg.height)||cfg.height<.1||cfg.height>.3||
       cfg.fill_percent<1||cfg.fill_percent>100||cfg.feed_percent<10||cfg.feed_percent>100)throw Failure(Issue::Limit);
    Point size;
    auto slices=sections(solid,cfg,size,stop,bodies);
    bool unresolved=support_plan(slices,cfg,stop);
    Builder print;print.tip=start_position(cfg.volume);print.feed_percent=cfg.feed_percent;
    print.layers.reserve(slices.size());
    for(std::size_t i=0;i<slices.size();++i){
        guard(stop);
        const auto& s=slices[i];
        print.height=s.z-(i?slices[i-1].z:0.);
        print.layers.push_back({s.z,{}});
        const auto supports=[&](const Paths& p,Role role,double pitch){
            if(p.empty())return;
            auto boundaries=offset(p,-.5*width);
            if(boundaries.empty()){unresolved=true;return;}
            print.perimeter(boundaries,role);
            print.hatch(offset(p,-width),i%2,pitch,role);
        };
        supports(s.base,Role::Support,5.*width);
        supports(s.contact,Role::Interface,width);
        if(!s.part.empty()){
            const auto walls=offset(s.part,-.5*width);
            if(walls.empty())throw Failure(Issue::TooThin);
            // An island can disappear independently of the wider parts of
            // a layer. Reject a lost island even if other walls survived.
            if(std::count_if(s.part.begin(),s.part.end(),[](const Ring& r){return cl::IsPositive(r);})>1){
                for(const auto& island:s.part){
                    if(!cl::IsPositive(island))continue;
                    if(std::none_of(walls.begin(),walls.end(),[&](const Ring& wall){
                        return cl::IsPositive(wall)&&cl::PointInPolygon(wall.front(),island)!=cl::PointInPolygonResult::IsOutside;
                    }))throw Failure(Issue::TooThin);
                }
            }
            print.perimeter(offset(s.part,-1.5*width),Role::Wall);
            print.perimeter(walls,Role::Wall);
            auto core=offset(s.part,-2.*width);
            auto sparse=core;
            if(cfg.fill_percent==100||i<3||i+3>=slices.size()||s.bridge)sparse.clear();
            else for(int step=1;step<=3&&!sparse.empty();++step){
                for(auto j:{i-step,i+step}){
                    if(slices[j].part!=s.part)
                        sparse=cl::Intersect(sparse,offset(slices[j].part,-2.*width),rule);
                }
            }
            print.hatch(subtract(core,sparse),s.bridge?s.bridge==2:bool(i%2),width,
                        s.bridge?Role::Bridge:Role::Fill);
            print.hatch(sparse,i%2,width*100./cfg.fill_percent,Role::Fill);
        }
        if(print.layers.back().moves.empty()){
            if(!s.part.empty())throw Failure(Issue::TooThin);
            // A completely elevated island still has a free contact layer.
            // Preserve a Z-only travel across that gap.
            if(!i&&s.base.empty()&&s.contact.empty())unresolved=true;
            print.move({print.tip.x,print.tip.y,s.z},Role::Travel,300.);
        }
    }
    if(!std::ranges::any_of(slices,[](const Slice& s){return !s.part.empty();}))throw Failure(Issue::TooThin);
    Timeline timeline(cfg.volume,start_position(cfg.volume),print.layers);
    return {cfg,size,slices.size(),std::move(timeline),unresolved};
}
} // namespace

Point ModelFrame::model(Point p)const{
    return {origin.x+x.x*p.x+y.x*p.y+z.x*p.z,origin.y+x.y*p.x+y.y*p.y+z.y*p.z,
        origin.z+x.z*p.x+y.z*p.y+z.z*p.z};
}
ModelFrame model_frame(const Plate& plate,Point volume){
    const auto transform=machine_to_model(plate,volume);
    auto axis=[&](gp_Vec v){v.Transform(transform);return Point{v.X(),v.Y(),v.Z()};};
    auto t=transform.TranslationPart();
    return {{t.X(),t.Y(),t.Z()},axis({1,0,0}),axis({0,1,0}),axis({0,0,1})};
}
Plate suggested_plate(const kernel::BodyResult& body){
    try{
        const auto shape=kernel::read_calculated_body_shape(body);
        Bnd_Box b;BRepBndLib::AddOptimal(shape,b,false,false);
        if(b.IsVoid()||b.IsOpen())throw Failure(Issue::Geometry);
        double x,y,z,u,v,w;b.Get(x,y,z,u,v,w);
        return {{std::midpoint(x,u),std::midpoint(y,v),z},{}};
    }catch(const Standard_Failure&){throw Failure(Issue::Geometry);}
}

namespace {
void check_volume(Point v){
    for(auto n:{v.x,v.y,v.z})
        if(!std::isfinite(n)||n<1||n>10000)throw Failure(Issue::Envelope);
}
Bnd_Box bounds_of(const TopoDS_Shape& shape){
    Bnd_Box b;BRepBndLib::AddOptimal(shape,b,false,false);
    if(b.IsVoid()||b.IsOpen())throw Failure(Issue::Geometry);
    return b;
}
TopoDS_Shape input_shape(const kernel::BodyResult& body){
    if(!body.solid_present||body.invalid_imported_geometry||!body.calculation_errors.empty())
        throw Failure(Issue::Geometry);
    auto shape=kernel::read_calculated_body_shape(body);
    if(shape.IsNull()||!TopExp_Explorer(shape,TopAbs_SOLID).More())throw Failure(Issue::Geometry);
    return shape;
}
struct Layout {
    std::vector<TopoDS_Shape> shapes;
    std::vector<Point> offsets;
};
// Use the same exact machine-space bounds for seating, preview and slicing.
// CAM offsets are transient, never written back to the Part's Body placements.
Layout layout(const Inputs& bodies,const Settings& cfg,bool check,std::stop_token stop={}){
    check_volume(cfg.volume);
    if(bodies.empty()||(!cfg.centres.empty()&&cfg.centres.size()!=bodies.size())||
        (!cfg.centres.empty()&&!cfg.plate)||(cfg.plate&&cfg.up!=Up::Z))throw Failure(Issue::Geometry);
    if(!std::isfinite(cfg.minimum_gap)||cfg.minimum_gap<0)throw Failure(Issue::Clearance);
    Layout out;
    const auto to_model=cfg.plate?machine_to_model(*cfg.plate,cfg.volume):gp_Trsf{};
    const TopLoc_Location to_plate(to_model.Inverted());
    std::vector<Bnd_Box> boxes;
    for(std::size_t i=0;i<bodies.size();++i){
        guard(stop);
        auto shape=input_shape(bodies[i].get());
        if(check&&!BRepCheck_Analyzer(shape).IsValid())throw Failure(Issue::Geometry);
        if(cfg.plate)shape=shape.Moved(to_plate);
        auto bounds=bounds_of(shape);
        gp_Vec shift(0,0,0);
        if(!cfg.centres.empty()){
            const auto c=cfg.centres[i];
            if(!std::isfinite(c.x)||!std::isfinite(c.y)||c.z!=0)throw Failure(Issue::Envelope);
            double x,y,z,u,v,w;bounds.Get(x,y,z,u,v,w);
            shift={cfg.volume.x*.5+c.x-std::midpoint(x,u),cfg.volume.y*.5+c.y-std::midpoint(y,v),-z};
            gp_Trsf move;move.SetTranslation(shift);
            shape=shape.Moved(TopLoc_Location(move));bounds=bounds.Transformed(move);
        }
        if(check){
            constexpr double tol=1.e-7;
            for(std::size_t j=0;j<i;++j){
                guard(stop);
                if(bounds.Distance(boxes[j])>cfg.minimum_gap+tol)continue;
                BRepExtrema_DistShapeShape distance(shape,out.shapes[j]);
                if(!distance.IsDone())throw Failure(Issue::Geometry);
                if(distance.InnerSolution()||distance.Value()<=tol||distance.Value()+tol<cfg.minimum_gap)
                    throw Failure(Issue::Clearance);
            }
        }
        boxes.push_back(bounds);out.shapes.push_back(shape);
        shift.Transform(to_model);
        out.offsets.push_back({shift.X(),shift.Y(),shift.Z()});
    }
    return out;
}
} // namespace

Plate suggested_plate(const Inputs& bodies)try{
    if(bodies.empty())throw Failure(Issue::Geometry);
    Bnd_Box b;
    for(const auto& item:bodies)b.Add(bounds_of(input_shape(item.get())));
    double x,y,z,u,v,w;b.Get(x,y,z,u,v,w);
    return {{std::midpoint(x,u),std::midpoint(y,v),z},{}};
}catch(const Standard_Failure&){throw Failure(Issue::Geometry);}

std::vector<Point> body_offsets(const Inputs& bodies,const Settings& cfg)try{
    if(cfg.centres.empty())return {};
    return layout(bodies,cfg,false).offsets;
}catch(const Standard_Failure&){throw Failure(Issue::Geometry);}

std::vector<Point> arrange(const Inputs& bodies,const Plate& plate,double gap,Point volume)try{
    check_volume(volume);
    if(bodies.empty()||!std::isfinite(gap)||gap<0)throw Failure(Issue::Geometry);
    const TopLoc_Location to_plate(machine_to_model(plate,volume).Inverted());
    struct Item{std::size_t index;double width,depth;};
    std::vector<Item> items;
    for(const auto& source:bodies){
        double x,y,z,u,v,w;bounds_of(input_shape(source.get()).Moved(to_plate)).Get(x,y,z,u,v,w);
        if(u-x>volume.x+1.e-6||v-y>volume.y+1.e-6||w-z>volume.z+1.e-6)throw Failure(Issue::Envelope);
        items.push_back({items.size(),u-x,v-y});
    }
    std::stable_sort(items.begin(),items.end(),[](auto a,auto b){return a.depth>b.depth;});
    std::vector<Point> centres(items.size());
    const double pitch=std::max(3.,gap);
    double top=0;
    for(std::size_t first=0;first<items.size();){
        auto end=first+1;
        double width=items[first].width;
        while(end<items.size()&&width+pitch+items[end].width<=volume.x+1.e-6)
            width+=pitch+items[end++].width;
        if(first)top+=pitch;
        double left=-width*.5;
        for(auto i=first;i<end;++i){
            const auto& item=items[i];
            centres[item.index]={left+item.width*.5,top+item.depth*.5,0};
            left+=item.width+pitch;
        }
        top+=items[first].depth;first=end;
    }
    if(top>volume.y+1.e-6)throw Failure(Issue::Envelope);
    for(auto& c:centres)c.y-=top*.5;
    return centres;
}catch(const Standard_Failure&){throw Failure(Issue::Geometry);}

Job slice_bodies(const Inputs& bodies,Settings cfg,std::stop_token stop)try{
    guard(stop);
    if(bodies.size()==1&&cfg.centres.empty())return slice_body(bodies.front().get(),cfg,stop);
    auto placed=layout(bodies,cfg,true,stop);
    BRep_Builder builder;
    TopoDS_Compound all;builder.MakeCompound(all);
    for(const auto& shape:placed.shapes)builder.Add(all,shape);
    return plan(all,cfg,stop,placed.shapes);
}catch(const Failure&){throw;}
catch(const Standard_Failure&){throw Failure(Issue::Geometry);}
catch(const std::bad_alloc&){throw Failure(Issue::Limit);}
catch(const std::exception&){throw Failure(Issue::Section);}

Job slice_body(const kernel::BodyResult& body,Settings cfg,std::stop_token stop){
    guard(stop);
    check_volume(cfg.volume);
    if(!cfg.centres.empty())throw Failure(Issue::Geometry);
    try{
        auto shape=input_shape(body);
        if(!BRepCheck_Analyzer(shape).IsValid())throw Failure(Issue::Geometry);
        if(cfg.plate){
            if(cfg.up!=Up::Z)throw Failure(Issue::Geometry);
            shape=shape.Moved(TopLoc_Location(machine_to_model(*cfg.plate,cfg.volume).Inverted()));
        }
        return plan(shape,cfg,stop);
    }catch(const Failure&){throw;}
    catch(const Standard_Failure&){throw Failure(Issue::Geometry);}
    catch(const std::bad_alloc&){throw Failure(Issue::Limit);}
    catch(const std::exception&){throw Failure(Issue::Section);}
}
} // namespace zima::cam::printing
