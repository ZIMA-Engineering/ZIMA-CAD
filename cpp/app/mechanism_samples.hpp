#pragma once
#include <zima/assembly/mechanism_point_attachment.hpp>
#include <zima/assembly/spatial_motion.hpp>
#include <zima/mechanisms/wankel_chamber.hpp>
#include <QObject>
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

namespace zima::app {

// The player owns one sample set per motion source. Values are in the owning
// Assembly frame. A joint angle is relative to its parent, a body angle is not.
struct MechanismSamples {
    enum class Kind { Angle, Slide, Point };
    enum Quantity { Rotation, AngularSpeed, AngularAcceleration, Slide, SlideSpeed,
                    SlideAcceleration, Distance, Speed, Acceleration, X, Y, Z };
    struct Signal {
        Kind kind;
        QString name;
        std::size_t index;
        kernel::Vec3 origin{};
        bool body{};
        std::vector<std::pair<std::size_t,double>> axes;
        std::vector<kernel::Vec3> values;
    };
    std::vector<Signal> channels;
    double duration{};
    std::optional<std::size_t> drive_channel;
    std::string rotor_id;

    // Offer the dimensioned demonstration only for a matching journal and
    // resolved relative gear rate. Names and the stored fallback ratio can change.
    static std::optional<std::size_t> chamber_rotor(const mechanisms::TransmissionDefinition& d,std::size_t drive) {
        const auto& shaft=d.joints.at(drive);
        if(!d.bodies.at(shaft.parent).grounded||shaft.construction_coordinate!=0.)return {};
        const auto& base=d.bodies.at(shaft.parent).construction;
        const auto origin=base.point(shaft.point),axis=base.direction(shaft.direction);
        for(const auto& pair:d.couplings) {
            if(pair.kind!=mechanisms::TransmissionCouplingKind::RotationRatio||
                (pair.first!=drive&&pair.second!=drive))continue;
            const auto& rotor=d.joints.at(pair.first==drive?pair.second:pair.first);
            if(rotor.parent!=shaft.child||rotor.fixed||rotor.kind!=mechanisms::JointKind::Revolute||
                rotor.construction_coordinate!=0.)continue;
            const auto& frame=d.bodies.at(rotor.parent).construction;
            const auto p=frame.point(rotor.point),n=frame.direction(rotor.direction);
            const auto alignment=n.x*axis.x+n.y*axis.y+n.z*axis.z;
            const double x=p.x-origin.x,y=p.y-origin.y,z=p.z-origin.z;
            const auto offset=std::hypot(y*axis.z-z*axis.y,z*axis.x-x*axis.z,x*axis.y-y*axis.x);
            const auto ratio=pair.first==drive?pair.value:1./pair.value;
            if(std::abs(std::abs(alignment)-1.)<1.e-12&&std::abs(ratio*alignment+2./3.)<1.e-10&&
                std::abs(offset-mechanisms::WankelChamber::eccentricity)<1.e-7)return rotor.child;
        }
        return {};
    }
    static Kind kind(int quantity) {
        return quantity<Slide?Kind::Angle:quantity<Distance?Kind::Slide:Kind::Point;
    }
    // A single unwrapped body angle is meaningful only along a parallel-axis
    // chain. Use the root joint's positive axis, including reversed bearings.
    static bool rotation_chain(const mechanisms::TransmissionDefinition& d,Signal& signal) {
        auto body=signal.index;
        std::vector<std::size_t> joints;
        for(std::size_t n=0;!d.bodies.at(body).grounded;++n) {
            if(n>=d.bodies.size())return false;
            const auto j=std::ranges::find(d.joints,body,&mechanisms::TransmissionJoint::child);
            if(j==d.joints.end())return false;
            if(!j->fixed&&j->kind==mechanisms::JointKind::Revolute)joints.push_back(j-d.joints.begin());
            body=j->parent;
        }
        if(joints.empty())return false;
        const auto axis=[&](auto i) {
            const auto& j=d.joints[i];
            return d.bodies[j.parent].construction.direction(j.direction);
        };
        const auto a=axis(joints.back());
        for(auto i:joints) {
            const auto b=axis(i);
            if(std::hypot(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x)>1.e-9)return false;
            signal.axes.emplace_back(i,a.x*b.x+a.y*b.y+a.z*b.z<0?-1.:1.);
        }
        return true;
    }
    void prepare(const assembly::AssemblyDocument& doc,const assembly::PlanarMechanismDefinition& def,
                 const assembly::PreparedSpatialMotion* spatial,const assembly::PreparedPlanarMotion* planar) {
        const auto& poses=spatial?spatial->poses():planar->poses();
        std::vector<Signal> points;
        for(std::size_t i=0;i<poses.size();++i) {
            const auto& id=poses[i].occurrence_id;
            const auto* part=doc.find_occurrence(id);
            if(!part||part->suppressed)continue;
            const auto member=std::ranges::find_if(def.components,[&](const auto& m){return m.occurrence_id==id;});
            if(member==def.components.end()||member->grounded)continue;
            const auto name=QString::fromStdString(part->name);
            const auto& p=part->placement;
            points.push_back({Kind::Point,QObject::tr("Origin · %1").arg(name),i,{p.x,p.y,p.z}});
            Signal angle{Kind::Angle,QObject::tr("Part · %1").arg(name),i,{},true};
            if(!spatial||rotation_chain(spatial->definition(),angle))channels.push_back(std::move(angle));
        }
        const auto add_joints=[&](const auto& joints) {
            for(std::size_t i=0;i<joints.size();++i) {
                const auto& j=joints[i];
                if constexpr(requires {j.fixed;})if(j.fixed)continue;
                const auto src=std::ranges::find(def.joints,j.id,&assembly::MechanismJoint::id);
                const auto name=src!=def.joints.end()&&!src->name.empty()?QString::fromStdString(src->name):QString::number(i+1);
                if(j.id==def.driven_joint_id&&j.kind==mechanisms::JointKind::Revolute) {
                    drive_channel=channels.size();
                    if(spatial)if(auto rotor=chamber_rotor(spatial->definition(),i))
                        rotor_id=poses.at(*rotor).occurrence_id;
                }
                channels.push_back({j.kind==mechanisms::JointKind::Revolute?Kind::Angle:Kind::Slide,
                    QObject::tr("Joint · %1").arg(name),i});
            }
        };
        if(spatial)add_joints(spatial->definition().joints);
        else add_joints(planar->definition().joints);
        for(const auto& p:doc.constructions) {
            if(p.suppressed||!p.reference_valid)continue;
            const auto id=assembly::mechanism_point_occurrence(p);
            if(!id)continue;
            const auto pose=std::ranges::find(poses,*id,&assembly::OccurrenceMotionPose::occurrence_id);
            if(pose!=poses.end())points.push_back({Kind::Point,QObject::tr("Point · %1").arg(QString::fromStdString(p.name)),
                std::size_t(pose-poses.begin()),p.origin});
        }
        for(auto& p:points)channels.push_back(std::move(p));
    }
    bool record(const assembly::PreparedSpatialMotion* spatial,const assembly::PreparedPlanarMotion* planar) {
        for(auto& signal:channels) {
            kernel::Vec3 p{};
            if(signal.kind==Kind::Point) {
                p=(spatial?spatial->poses():planar->poses()).at(signal.index).point(signal.origin);
            }else if(!signal.body) {
                p.x=spatial?spatial->coordinate(signal.index):planar->coordinate(signal.index);
            }else if(spatial) {
                for(const auto& [i,sign]:signal.axes)p.x+=sign*spatial->coordinate(i);
            }else p.x=planar->planar_poses().at(signal.index).angle;
            if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return false;
            signal.values.push_back(p);
        }
        return true;
    }
    // Differentiate the coordinates before taking a norm. A point moving at
    // constant speed on a circle still has centripetal acceleration. Shift
    // the five-point stencil at the ends instead of wrapping nonperiodic data.
    static kernel::Vec3 derivative(const std::vector<kernel::Vec3>& v,std::size_t i,double h,bool second) {
        constexpr int first[3][5]={{-25,48,-36,16,-3},{-3,-10,18,-6,1},{1,-8,0,8,-1}};
        constexpr int next[3][5]={{35,-104,114,-56,11},{11,-20,6,4,-1},{-1,16,-30,16,-1}};
        const auto last=v.size()-1;
        const bool reversed=i>last-2;
        const auto row=std::min<std::size_t>(2,reversed?last-i:i);
        const auto scale=second?1./(12*h*h):(reversed?-1.:1.)/(12*h);
        kernel::Vec3 result{};
        for(int k=0;k<5;++k) {
            const auto& p=v[reversed?last-k:i-row+k];
            const double a=(second?next:first)[row][k]*scale;
            result.x+=a*(p.x-v[i].x);result.y+=a*(p.y-v[i].y);result.z+=a*(p.z-v[i].z);
        }
        return result;
    }
    std::vector<double> series(std::size_t index,int quantity) const {
        const auto& s=channels.at(index);
        const auto& v=s.values;
        if(kind(quantity)!=s.kind||v.size()<5)return {};
        std::vector<double> result(v.size());
        const auto h=duration/(v.size()-1);
        double previous=0;
        for(std::size_t i=0;i<v.size();++i) {
            double value{};
            if(quantity==Rotation||quantity==Slide)value=v[i].x-v.front().x;
            else if(quantity>=X)value=quantity==X?v[i].x:quantity==Y?v[i].y:v[i].z;
            else {
                const auto d=derivative(v,i,h,quantity==AngularAcceleration||quantity==SlideAcceleration||quantity==Acceleration);
                value=s.kind==Kind::Point?std::hypot(d.x,d.y,d.z):d.x;
                if(quantity==Distance) {
                    const auto speed=value;
                    value=i?result[i-1]+.5*h*(speed+previous):0.;
                    previous=speed;
                }
            }
            if(s.kind==Kind::Angle)value*=180./std::numbers::pi;
            if(!std::isfinite(value))return {};
            result[i]=value;
        }
        return result;
    }
};
}
