#include <zima/assembly/motion_program.hpp>
#include <zima/assembly/mechanism_point_attachment.hpp>
#include <zima/assembly/component_positions.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/kernel/placement_route.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <cmath>
#include <map>

namespace zima::assembly {
namespace {
using kernel::Vec3;
using Frame=kernel::RigidTransform;
Vec3 lerp(Vec3 a,Vec3 b,double t) {
    return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t),std::lerp(a.z,b.z,t)};
}
double distance(Vec3 a,Vec3 b) {return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);}
void require(bool ok) {
    if(!ok)throw std::invalid_argument("Check the program targets, path and timing.");
}

// Shortest rotation in the start frame. Near pi recover the axis from
// the symmetric part, where the skew part loses its sign and magnitude.
struct Rotation {
    Vec3 axis{1,0,0};
    double angle{};
    Rotation(const Frame& a,const Frame& b) {
        const auto r=(a.inverse()*b).rotation;
        const double c=std::clamp((r[0]+r[4]+r[8]-1.)*.5,-1.,1.);
        const Vec3 v{r[7]-r[5],r[2]-r[6],r[3]-r[1]};
        const auto n=std::hypot(v.x,v.y,v.z);
        angle=std::atan2(n*.5,c);
        if(c<-.99) {
            const int i=r[0]>r[4]?(r[0]>r[8]?0:2):(r[4]>r[8]?1:2);
            double u[3]{};
            u[i]=std::sqrt((r[4*i]-c)/(1.-c));
            for(int j=0;j<3;++j)if(i!=j)u[j]=(r[3*i+j]+r[3*j+i])/(2.*(1.-c)*u[i]);
            const double sign=u[0]*v.x+u[1]*v.y+u[2]*v.z<0?-1.:1.;
            axis={sign*u[0],sign*u[1],sign*u[2]};
        } else if(n>0)axis={v.x/n,v.y/n,v.z/n};
    }
    kernel::Matrix3 at(const Frame& a,double t) const {
        const auto [x,y,z]=axis;
        const double c=std::cos(angle*t),s=std::sin(angle*t),d=1.-c;
        return (a*Frame{{c+x*x*d,x*y*d-z*s,x*z*d+y*s,
                         y*x*d+z*s,c+y*y*d,y*z*d-x*s,
                         z*x*d-y*s,z*y*d+x*s,c+z*z*d},{}}).rotation;
    }
};

// Own the native curve definitions behind the route pieces. The station
// map is prepared once. Display strokes never participate in a solve.
struct Route {
    std::vector<kernel::ViewerEdge> edges;
    std::vector<kernel::PlacementRoutePiece> pieces;
    std::vector<double> ends;
    bool closed{};
    Route(const AssemblyDocument& doc,const MechanismProgramStep& step) {
        if(step.sketch_entity_id.empty()) {
            const auto* c=doc.find_construction(step.curve_id);
            require(c&&c->kind==document::ConstructionKind::Curve3D&&!c->suppressed&&c->reference_valid);
            const auto frame=kernel::annotation_frame(c->origin,c->rotation);
            for(const auto& segment:document::curve3d_route(*c).segments) {
                auto curve=kernel::exact_path_segment_geometry(segment);
                for(auto& pole:curve.poles)pole=frame.world(pole);
                edges.emplace_back().exact_spline=std::move(curve);
            }
            for(const auto& e:edges)pieces.push_back({&e,false});
        } else {
            const auto s=std::ranges::find(doc.sketches,step.curve_id,&sketcher::Sketch::id);
            require(s!=doc.sketches.end()&&!s->suppressed);
            const auto* owner=doc.find_sketch_container(s->owner_container_id);
            require(owner&&!owner->suppressed&&owner->placement.reference_valid);
            edges=s->placement_reference_geometry().edges;
            pieces=kernel::placement_route_pieces(edges,s->id,step.sketch_entity_id,{});
        }
        require(!pieces.empty());
        double total=0;
        for(std::size_t i=0;i<pieces.size();++i) {
            require(pieces[i].edge->exact_spline.has_value());
            if(i)require(distance(pieces[i-1].point(1.),pieces[i].point(0.))<1e-7);
            const double length=pieces[i].length();
            require(std::isfinite(length)&&length>1e-10);
            ends.push_back(total+=length);
        }
        closed=kernel::same_route_point(pieces.front().point(0),pieces.back().point(1));
    }
    double station(Vec3 p) const {
        const auto span=kernel::placement_route_span(pieces,p);
        require(span.has_value());
        return span->start;
    }
    Vec3 point(double x) const {
        if(closed) {
            x=std::fmod(x,ends.back());
            if(x<0)x+=ends.back();
        }
        x=std::clamp(x,0.,ends.back());
        const auto i=std::size_t(std::lower_bound(ends.begin(),ends.end(),x)-ends.begin());
        const auto& piece=pieces[i];
        const double start=i?ends[i-1]:0.,required=x-start;
        double lower=0.,upper=1.,t=required/(ends[i]-start);
        for(int j=0;j<48;++j) {
            const double error=piece.length(t)-required;
            if(std::abs(error)<1e-9)break;
            if(error<0)lower=t;else upper=t;
            const auto v=kernel::bspline_derivative(*piece.edge->exact_spline,piece.reversed?1.-t:t);
            const double speed=std::hypot(v.x,v.y,v.z);
            const double next=speed>1e-12?t-error/speed:lower;
            t=next>lower&&next<upper?next:.5*(lower+upper);
        }
        return piece.point(t);
    }
};
struct Blend {
    Vec3 entry,via,exit;
    double trim{};
    Vec3 point(double t) const {return lerp(lerp(entry,via,t),lerp(via,exit,t),t);}
};
struct Segment {
    Frame from,to;
    Rotation rotation;
    double length{},start{},duration{},wait{},station{},increment{};
    bool reverse{},joints{},stop{},depart{};
    const Route* route{};
    Blend in,out;
    Segment(Frame a,Frame b):from(a),to(b),rotation(a,b),length(distance(a.translation,b.translation)){}
    Frame at(double t) const {
        if(t==1&&out.trim==0)return to;
        if(stop&&depart)t=t*t*(3.-2.*t);
        else if(stop)t=t*(1.+t*(1.-t));
        else if(depart)t=t*t*(2.-t);
        const double d=length*t;
        Vec3 p;
        if(route)p=route->point(station+(reverse?-d:d));
        else if(in.trim>0&&d<in.trim)p=in.point(.5+.5*d/in.trim);
        else if(out.trim>0&&length-d<out.trim)p=out.point(.5-.5*(length-d)/out.trim);
        else p=lerp(from.translation,to.translation,t);
        return {rotation.at(from,t),p};
    }
};
}

struct MotionProgramPlayer::State {
    const AssemblySession& source;
    PreparedSpatialMotion& motion;
    std::size_t body{},index{};
    Frame local;
    std::map<std::pair<std::string,std::string>,Route> routes;
    std::vector<Segment> steps;
    double now{},total{};
    std::vector<double> initial,goal;

    State(const AssemblySession& session,PreparedSpatialMotion& prepared,const MechanismProgram& program)
        :source(session),motion(prepared) {
        validate_motion_program(program);
        require(motion.source_current(source));
        const auto& doc=source.document();
        const auto* point=doc.find_construction(program.point_id);
        require(point&&!point->suppressed&&point->reference_valid);
        const auto occurrence=mechanism_point_occurrence(*point);
        require(occurrence.has_value());
        const auto& bodies=motion.definition().bodies;
        const auto it=std::ranges::find(bodies,*occurrence,&mechanisms::TransmissionBody::id);
        require(it!=bodies.end()&&!it->grounded);
        body=std::size_t(it-bodies.begin());
        Frame start{kernel::inertia_frame(point->rotation),point->origin};
        local=it->construction.inverse()*start;
        std::map<std::string,Frame> targets;
        const auto target=[&](const std::string& id)->Frame {
            if(auto existing=targets.find(id);existing!=targets.end())return existing->second;
            Frame result;
            if(id.starts_with("position:")) {
                auto candidate=doc;
                auto* member=candidate.find_occurrence(*occurrence);
                require(member!=nullptr);
                recall_position(*member,id.substr(9));
                candidate.calculate_placement_references();
                member=candidate.find_occurrence(*occurrence);
                require(member&&member->placement_valid&&!member->suppressed);
                const auto& p=member->placement;
                result=Frame{kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z}),{p.x,p.y,p.z}}*local;
            } else {
                const auto* p=doc.find_construction(id);
                require(p&&p->kind==document::ConstructionKind::Point&&!p->suppressed&&p->reference_valid);
                for(const auto& r:p->references) {
                    const auto path=InstancePath::decode(r.instance_path);
                    if(path.occurrence_ids.empty())continue;
                    const auto b=std::ranges::find(bodies,path.occurrence_ids.front(),&mechanisms::TransmissionBody::id);
                    require(b==bodies.end()||b->grounded);
                }
                result={kernel::inertia_frame(p->rotation),p->origin};
            }
            require(result.valid());
            targets.emplace(id,result);
            return result;
        };
        if(!program.start_id.empty())start=target(program.start_id);
        auto from=start;
        steps.reserve(program.steps.size());
        for(std::size_t i=0;i<program.steps.size();++i) {
            const auto& row=program.steps[i];
            auto to=target(row.target_id);
            to.translation=to.point(row.offset);
            if(row.keep_orientation)to.rotation=from.rotation;
            auto& step=steps.emplace_back(from,to);
            step.joints=row.path=="joints";
            step.depart=i==0||steps[i-1].stop;
            step.stop=row.arrival=="stop";
            step.wait=row.dwell;
            if(row.path=="curve") {
                step.route=&routes.try_emplace(std::pair{row.curve_id,row.sketch_entity_id},doc,row).first->second;
                step.reverse=row.reverse;
                step.station=step.route->station(from.translation);
                const auto end=step.route->station(to.translation);
                step.length=(end-step.station)*(row.reverse?-1.:1.);
                if(step.length< -1e-7&&step.route->closed)step.length+=step.route->ends.back();
                require(step.length>=-1e-7&&(step.route->closed||!row.laps));
                step.length=std::max(0.,step.length)+row.laps*step.route->ends.back();
                require(step.length>1e-9);
            }
            if(i&&program.steps[i-1].arrival=="blend") {
                auto& prev=steps[i-1];
                require(!step.joints&&!prev.joints&&!step.route&&!prev.route);
                // The convex hull of this quadratic stays inside the permitted ball.
                const double trim=std::min({program.steps[i-1].tolerance,.45*prev.length,.45*step.length});
                require(trim>1e-9);
                step.in=prev.out=Blend{lerp(from.translation,prev.from.translation,trim/prev.length),
                    from.translation,lerp(from.translation,to.translation,trim/step.length),trim};
            }
            step.start=total;
            step.duration=row.by_speed?step.length/row.timing:row.timing;
            total+=step.duration+step.wait;
            require(std::isfinite(total)&&step.start+step.duration>step.start);
            const double samples=std::max({2.,std::ceil(64.*(row.laps+1)),std::ceil(step.rotation.angle/.04)});
            step.increment=std::min(1./60.,step.duration/samples);
            require(step.start+step.increment>step.start);
            from=to;
        }
        const auto saved=motion.capture_pose();
        motion.reset();
        if(!program.start_id.empty()&&!motion.move_frame(source,body,local,start).valid()) {
            static_cast<void>(motion.restore_pose(source,saved));
            require(false);
        }
    }

    bool move(const Segment& step,double t) {
        if(!step.joints)return motion.move_frame(source,body,local,step.at(t)).valid();
        const auto saved=motion.capture_pose();
        const auto& joints=motion.definition().joints;
        if(initial.empty()) {
            for(std::size_t i=0;i<joints.size();++i)initial.push_back(motion.coordinate(i));
            if(!motion.move_frame(source,body,local,step.to).valid()){initial.clear();return false;}
            for(std::size_t i=0;i<joints.size();++i)goal.push_back(motion.coordinate(i));
            if(!motion.restore_pose(source,saved))return false;
        }
        if(step.stop&&step.depart)t=t*t*(3.-2.*t);
        for(std::size_t i=0;i<joints.size();++i) {
            const auto value=std::lerp(initial[i],goal[i],t);
            if(joints[i].fixed||std::abs(value-motion.coordinate(i))<1e-12)continue;
            if(!motion.move_joint(source,i,value).valid()) {
                static_cast<void>(motion.restore_pose(source,saved));return false;
            }
        }
        return true;
    }

    bool advance(double seconds) {
        if(!std::isfinite(seconds)||seconds<now||!motion.source_current(source))return false;
        while(index<steps.size()) {
            const auto& step=steps[index];
            const double end=step.start+step.duration;
            while(now<std::min(end,seconds)) {
                const double next=std::min({end,seconds,now+step.increment});
                if(next<=now||!move(step,next==end?1.:(next-step.start)/step.duration))return false;
                now=next;
            }
            if(seconds<end+step.wait){now=seconds;break;}
            now=end+step.wait;
            ++index;
            initial.clear();goal.clear();
        }
        return true;
    }
};

MotionProgramPlayer::MotionProgramPlayer(const AssemblySession& source,PreparedSpatialMotion& motion,
        const MechanismProgram& program):state_(std::make_unique<State>(source,motion,program)) {}
MotionProgramPlayer::~MotionProgramPlayer()=default;
bool MotionProgramPlayer::advance(double seconds){return state_->advance(seconds);}
bool MotionProgramPlayer::finished() const{return state_->index==state_->steps.size();}
std::size_t MotionProgramPlayer::step() const{return state_->index;}
double MotionProgramPlayer::duration() const{return state_->total;}
}
