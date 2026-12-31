#pragma once
#include <zima/assembly/frame_copy_sources.hpp>
#include <zima/workspace/stock_measurements.hpp>
#include <zima/workspace/frame_division.hpp>
#include <zima/workspace/route_flange_sets.hpp>
#include <zima/workspace/route_stations.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/appearance_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <zima/kernel/feature_side_identity.hpp>
#include <nlohmann/json.hpp>
#include <zima/workspace/frame_source_stamp.hpp>
#include <cmath>
#include <numbers>
#include <sstream>
#include <iomanip>

namespace zima::workspace::frame {
namespace fs=std::filesystem;
using StockPaths=std::map<std::string,fs::path>;
// Offset of the envelope centre in factory Sketch coordinates. Channels
// start at the back of the web, angles at the heel and tees at the flange.
inline kernel::Vec3 section_center(const Section& s){
    const bool angle=s.stock.starts_with("EA ")||s.stock.starts_with("UA ");
    return {(angle||s.stock.starts_with("UPN ")||s.stock.starts_with("UPE "))?.5*s.height_mm:0.,
            (angle||s.stock.starts_with("T "))?.5*s.width_mm:0.,0.};
}
inline assembly::ComponentPlacement member_placement(const Member& source,const Member& site,Match fit){
    using namespace kernel;
    const auto offset=[](const Member& m){return m.bend_radius_mm?0.:(m.reach_mm[1]-m.reach_mm[0])*.5;};
    const auto z=dimension_scale(site.tangent,fit.reverse_ends?-1.:1.);
    auto origin=dimension_sub(dimension_add(site.midpoint,dimension_scale(site.tangent,offset(site))),
                                     dimension_scale(z,offset(source)));
    // Factory RHS Sketch b is along local X, h along Y. A square section
    // rolled through 90 degrees can still reuse a sloping cut on its Y side.
    const auto across=dimension_scale(site.transverse,fit.reverse_width?-1.:1.);
    const bool square=site.settings.section.stock.starts_with("SHS ")&&site.settings.section.width_mm==site.settings.section.height_mm;
    const auto& roll=square?source.settings:site.settings;
    const auto x=dimension_add(dimension_scale(across,roll.sine()),
                               dimension_scale(dimension_cross(across,z),roll.cosine()));
    const auto y=dimension_cross(z,x);
    const auto center=section_center(site.settings.section);
    origin=dimension_sub(origin,dimension_add(dimension_scale(x,center.x),dimension_scale(y,center.y)));
    const auto c=std::hypot(x.x,x.y);
    constexpr double rad=180./std::numbers::pi;
    return {origin.x,origin.y,origin.z,c>1.e-10?std::atan2(y.z,z.z)*rad:0.,
        std::atan2(-x.z,c)*rad,(c>1.e-10?std::atan2(x.y,x.x):std::atan2(-y.x,y.y))*rad};
}

// Trim the end with an editable, two-sided subtractive extrusion. Its
// Sketch lies in the axial plane of the post. Only the exact circular arc
// crosses the stock, the three closing segments are outside the envelope.
inline void trim_to_arch(document::PartDocument& part,const Member& m,int end){
    using namespace document;
    const auto& arc=*m.circular_cut[end];
    const auto& s=m.settings;
    const auto center=section_center(s.section);
    const auto sign=end?1.:-1.;
    const double half=.5*s.width();
    const double depth=.5*s.depth();
    const double reach=half+std::min(1.,.5*(arc.radius-std::abs(arc.across)-half));
    const auto axis=sign*arc.axial;
    const double top=sign*(std::max({arc.reach(-reach),arc.reach(reach),
        arc.reach(std::clamp(arc.across,-reach,reach))})+2.);
    auto profile=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(profile.id);
    profile.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    auto& p=owner.placement;
    if(s.quarter_turn)p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=90.;
    else p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=-90.;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=-s.roll_degrees;
    const auto xy=[&](double v,double z){
        return s.quarter_turn?std::pair{v+center.x,z}:std::pair{z,v+center.y*s.cosine()+center.x*s.sine()};
    };
    const auto [cx,cy]=xy(arc.across,axis);
    const auto [ax,ay]=xy(-reach,sign*arc.reach(-reach));
    const auto [bx,by]=xy( reach,sign*arc.reach( reach));
    const auto [dx,dy]=xy(-reach,top);
    const auto [ex,ey]=xy( reach,top);
    const bool clockwise=(ax-cx)*(by-cy)-(ay-cy)*(bx-cx)<0.;
    (void)profile.add_arc(cx,cy,ax,ay,bx,by,false,1.e-7,clockwise);
    (void)profile.add_segment(bx,by,ex,ey,1.e-7);
    (void)profile.add_segment(ex,ey,dx,dy,1.e-7);
    (void)profile.add_segment(dx,dy,ax,ay,1.e-7);
    for(auto& side:owner.feature.sides){
        side.operation=FeatureSideOperation::Extrusion;
        side.length=depth+std::abs(center.x*s.cosine()-center.y*s.sine())+1.;
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(profile));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

// Cut a revolved blank in its bend plane. The straight edge spans both
// stock boundaries. Two concentric arcs and a radial cap close the tool
// outside the stock, so a long bend cannot be cut again on its far side.
inline void trim_arc_corner(document::PartDocument& part,const Member& m,int end,double blank){
    using namespace document;
    const auto& s=m.settings;
    const auto center=section_center(s.section);
    const double r=m.bend_radius_mm,half=.5*s.width(),sign=end?1.:-1.;
    const double pad=m.arc_cut_margin(end);
    const auto position=[&](double v,double reach){
        const auto angle=reach/r;
        return std::pair{sign*(r-v)*std::sin(angle),r-(r-v)*std::cos(angle)};
    };
    const auto v=half+pad;
    const auto cap=std::max({blank,m.arc_reach(end,v),m.arc_reach(end,-v)})+pad;
    const auto [ax,ay]=position(-v,m.arc_reach(end,-v));
    const auto [bx,by]=position( v,m.arc_reach(end, v));
    const auto [cx,cy]=position( v,cap);
    const auto [dx,dy]=position(-v,cap);
    auto sketch=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    auto& p=owner.placement;
    p.x=center.x;p.y=center.y;
    p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=-90.;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=-s.angle();
    (void)sketch.add_segment(ax,ay,bx,by,1.e-7);
    (void)sketch.add_arc(0.,r,bx,by,cx,cy,false,1.e-7,!end);
    (void)sketch.add_segment(cx,cy,dx,dy,1.e-7);
    (void)sketch.add_arc(0.,r,dx,dy,ax,ay,false,1.e-7,bool(end));
    for(auto& side:owner.feature.sides){
        side.operation=FeatureSideOperation::Extrusion;
        side.length=.5*s.depth()+1.;
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(sketch));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

// The cutter is solid, even though its supporting tube is hollow. Its
// local Z axis lies along the peer. The rough end stops on the axis plane,
// so no material survives on the far side of the cutter.
inline void cope_tube(document::PartDocument& part,const Member& m,int end,Member::Saddle cut){
    using namespace document;
    auto sketch=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    const auto sign=end?1.:-1.;
    auto& p=owner.placement;
    p.z=sign*m.reach_mm[end];
    const double angle=std::atan2(1.,sign*cut.slope)*180./std::numbers::pi;
    if(m.settings.quarter_turn)p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=angle;
    else p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=-angle;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=-m.settings.roll_degrees;
    (void)sketch.add_circle(0.,0.,cut.radius);
    for(auto& side:owner.feature.sides){
        side.operation=FeatureSideOperation::Extrusion;
        side.length=.5*m.settings.section.width_mm*std::hypot(1.,cut.slope)+
            cut.radius*std::abs(cut.slope)+1.;
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(sketch));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

inline void pierce_tee(document::PartDocument& part,const Member& m,const Member::Opening& opening){
    using namespace document;
    auto sketch=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    auto& p=owner.placement;
    p.z=opening.station;
    p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=opening.angle;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=-m.settings.angle();
    (void)sketch.add_circle(0.,0.,opening.radius);
    owner.feature.sides[0].operation=FeatureSideOperation::Extrusion;
    owner.feature.sides[0].length=opening.depth;
    owner.feature.sides[1].operation=FeatureSideOperation::None;
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(sketch));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

// Offset the closed stock outline along its edge normals. Factory rolled
// sections have a single polygonal sketch (the wall is a feature setting).
// Intersect neighbouring parallels so sloping flanges keep the same gap.
inline std::vector<Point> offset_section(const sketcher::Sketch& stock,double gap){
    using namespace kernel;
    const auto invalid=[](){throw std::invalid_argument("Invalid planar frame layout");};
    std::map<std::string,Point> points;
    for(const auto& p:stock.points)points[p.id]={p.x,p.y,0.};
    // Factory angles have reversed and out-of-order edges. Walk the
    // closed loop by native point identity, preserving the first edge.
    std::map<std::string,std::vector<std::string>> adjacent;
    std::string first;
    for(const auto& s:stock.segments)if(!s.construction&&!s.centerline){
        if(adjacent.empty())first=s.first_point_id;
        adjacent[s.first_point_id].push_back(s.second_point_id);
        adjacent[s.second_point_id].push_back(s.first_point_id);
    }
    if(adjacent.size()<3||!stock.arcs.empty()||!stock.circles.empty())invalid();
    std::vector<Point> loop;
    std::string previous,current=first;
    do{
        auto it=adjacent.find(current);
        if(it==adjacent.end()||it->second.size()!=2||!points.contains(current))invalid();
        const auto& edges=it->second;
        loop.push_back(points.at(current));
        const auto next=edges[edges[0]==previous?1:0];
        adjacent.erase(it);
        previous=current;
        current=next;
    }while(current!=first);
    if(!adjacent.empty()||loop.size()<3)invalid();
    if(gap==0.)return loop;
    const auto count=loop.size();
    double area=0.;
    std::vector<Point> normals;
    for(std::size_t i=0;i<count;++i){
        const auto a=loop[i],b=loop[(i+1)%count];
        area+=dimension_cross(a,b).z;
        normals.push_back(dimension_unit(Point{b.y-a.y,a.x-b.x,0.}));
    }
    std::vector<Point> offset;
    for(std::size_t i=0;i<count;++i){
        const auto u=normals[(i+count-1)%count],v=normals[i];
        const auto d=1.+dimension_dot(u,v);
        if(d<=1.e-10)invalid();
        offset.push_back(dimension_add(loop[i],dimension_scale(dimension_add(u,v),std::copysign(gap,area)/d)));
    }
    for(std::size_t i=0;i<count;++i){
        const auto j=(i+1)%count;
        if(dimension_dot(dimension_sub(offset[j],offset[i]),dimension_sub(loop[j],loop[i]))<=0.)invalid();
    }
    return offset;
}
inline void cope_to_section(document::PartDocument& part,const Member& m,int end,const Member::Cope& cut,
                            const document::PartDocument& rail){
    using namespace document;
    using namespace kernel;
    const double sign=end?1.:-1.;
    const auto center=section_center(m.settings.section);
    const auto s=m.settings.sine(),c=m.settings.cosine();
    const Point depth{-c,s,0};
    const auto x=dimension_unit(Point{s*cut.slope,c*cut.slope,-sign});
    const auto z=dimension_cross(x,depth);
    auto sketch=sketcher::Sketch::create_default();
    auto owner=PartDocument::create_feature_container(sketch.id);
    sketch.owner_container_id=owner.id;
    owner.combine_mode=CombineMode::Subtract;
    auto& p=owner.placement;
    p.x=center.x+depth.x*cut.depth_shift;p.y=center.y+depth.y*cut.depth_shift;
    p.z=sign*(m.reach_mm[end]+cut.axial_offset);
    const double xy=std::hypot(x.x,x.y),deg=180./std::numbers::pi;
    p.rotation_x=p.absolute_rotation_x=p.rotation_offset_x=xy>1.e-10?std::atan2(depth.z,z.z)*deg:0.;
    p.rotation_y=p.absolute_rotation_y=p.rotation_offset_y=std::atan2(-x.z,xy)*deg;
    p.rotation_z=p.absolute_rotation_z=p.rotation_offset_z=(xy>1.e-10?std::atan2(x.y,x.x):std::atan2(-depth.x,depth.y))*deg;
    if(cut.section.tube())(void)sketch.add_circle(0.,0.,.5*cut.section.width_mm+cut.gap);
    else{
        const auto origin=section_center(cut.section);
        Settings settings{cut.section};settings.set_angle(cut.angle);
        auto points=offset_section(rail.sketches.at(0),cut.gap);
        for(auto& q:points){
            const auto v=dimension_sub(q,origin);
            q={cut.across_sign*(v.x*settings.sine()+v.y*settings.cosine()),
               cut.depth_sign*(v.y*settings.sine()-v.x*settings.cosine()),0.};
        }
        auto prev=points.back();
        for(const auto& q:points){
            (void)sketch.add_segment(prev.x,prev.y,q.x,q.y,1.e-7);
            prev=q;
        }
    }
    if(cut.radius){
        const auto axis=cut.across_sign*cut.radius;
        owner.feature.axis_segment_id=sketch.add_segment(axis,-1.,axis,1.);
        sketch.set_segment_centerline(owner.feature.axis_segment_id,true);
    }
    for(auto& side:owner.feature.sides){
        if(cut.radius){
            side.operation=FeatureSideOperation::Revolution;
            side.rotation_extent=FeatureRotationExtent::Angle;
            side.angle_degrees=90.;
        }else{
            side.operation=FeatureSideOperation::Extrusion;
            side.length=.5*m.settings.width()*std::hypot(1.,cut.slope)+
                (std::hypot(cut.section.width_mm,cut.section.height_mm)+cut.gap)*std::abs(cut.slope)+1.;
        }
    }
    part.history.push_back(std::move(owner));
    part.sketches.push_back(std::move(sketch));
    part.insert_history_entry(PartHistoryKind::Feature,part.history.back().id);
}

// A curved tube keeps its circular seats but has no cylindrical bore. Bind
// each seat to the exact tangent of its own feature side. A mitre or saddle
// has no square seating plane, so omit only that generated stock interface.
inline void tube_interfaces(document::PartDocument& part,const kernel::ViewerReferenceGeometry& refs,
                            const Member& member){
    const auto ports=document::RelationProgram(part.relations).routing_ports();
    for(const auto& source:ports){
        const auto& seat=source.references[0];
        const auto& axis=source.references[1];
        if(axis.kind!="face"||!axis.semantic_key.starts_with("generated:feature-side:")||
           !source.references[2].kind.empty())continue;
        const int e=seat.semantic_key.starts_with("start:from:")?0:seat.semantic_key.starts_with("end:from:")?1:-1;
        if(e<0||source.name!=(e?"B":"A"))continue;
        const auto old=document::routing_port_statement(source);
        const auto at=part.relations.find(old);
        if(at==std::string::npos)continue; // Preserve user-authored statements.
        if(member.slope[e]!=0.||member.second_cut[e]||member.arc_mitre[e]||member.circular_cut[e]||
           !member.saddles[e].empty()||!member.copes[e].empty()){
            part.relations.erase(at,old.size());
        }else if(member.bend_radius_mm){
            auto port=source;
            const std::string prefix=std::string("axis:section:")+(e?"end":"start")+":from:centerline:from:centroid:";
            for(const auto& candidate:refs.axes){
                const auto& r=candidate.reference;
                if(r.owner_id!=seat.owner_id||!r.semantic_key.starts_with(prefix))continue;
                const auto side=kernel::feature_side_parent(std::string_view(r.semantic_key).substr(prefix.size()));
                if(side&&side->side==(e?kernel::FeatureSide::End:kernel::FeatureSide::Start)){
                    port.references[1]={"axis",r.owner_id,r.semantic_key,{}};
                    break;
                }
            }
            if(!resolve_routing_port(port,refs))invalid_seat();
            part.relations.replace(at,old.size(),document::routing_port_statement(port));
        }
    }
}

inline assembly::ComponentPlacement spline_placement(const truss::RouteSpline& spline){
    const auto& p=*spline.path;
    return {p.origin.x,p.origin.y,p.origin.z,p.rotation.x,p.rotation.y,p.rotation.z};
}

inline assembly::PartOccurrence make_spline_member(const kernel::OcctKernel& engine,
        document::PartDocument stock,const fs::path& path,const assembly::FramePosition& p,
        const truss::RouteSpline& spline){
    using namespace document;
    const auto bore=tube_bore_mm(p);
    if(!bore)throw std::invalid_argument("Invalid route geometry");
    const auto table=parse_family_table(stock.family_table);
    const auto row=std::ranges::find(table.instances,p.section.substr(p.section.find(' ')+1),&FamilyInstance::name);
    if(row==table.instances.end())throw std::invalid_argument("Invalid route geometry");
    apply_family_variant(stock,table,*row);
    apply_relation_dimensions(stock,physical_values(stock,{}));
    // Check both circles of the selected stock against the nominal dimensions.
    // The Sweep owns an independent profile and no library length constraints.
    if(stock.sketches.empty())throw std::invalid_argument("Invalid route geometry");
    const auto& circles=stock.sketches.back().circles;
    const auto matches=[&](double d){
        return std::ranges::any_of(circles,[&](const auto& c){return !c.construction&&std::abs(2*c.radius-d)<1.e-6;});
    };
    if(!matches(p.width)||!matches(*bore))throw std::invalid_argument("Invalid route geometry");
    auto part=PartDocument::create_default();
    part.name=path_to_utf8(path.stem());
    part.physical_parameters=stock.physical_parameters;
    part.physical_parameter_units=stock.physical_parameter_units;
    part.material_parameter_descriptions=stock.material_parameter_descriptions;
    for(const auto* key:{"name","standard","material","stock"})
        if(stock.user_parameters.contains(key))part.user_parameters[key]=stock.user_parameters.at(key);
    part.user_parameters["stock"]=row->name;
    part.appearance=stock.appearance;part.body_color=stock.body_color;
    auto c=PartDocument::create_sweep3d_container();
    PartDocument::set_sweep3d_owned_path(c,*spline.path);
    auto& sweep=c.sweep3d;
    sweep.result_type=ProfileResultType::Thin;
    sweep.thin_mode=ThinMode::OneSide;
    sweep.thickness=(p.width-*bore)*.5;
    auto sketch=sketcher::Sketch::create_default();
    sketch.owner_container_id=c.id;
    static_cast<void>(sketch.add_circle(0,0,p.width*.5));
    sweep.profiles.push_back({kernel::make_stable_id(),sweep.path.curve_points.front().id,sketch.id,sketch.serialized()});
    part.insert_history_entry(PartHistoryKind::Feature,c.id);
    part.history.push_back(std::move(c));
    part.resolve_constructions();
    part.synchronize_dimension_identifiers();
    PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
    auto results=calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(results.empty()||!results.back().calculation_errors.empty())throw std::runtime_error("Invalid route geometry");
    auto& solid=results.back();
    const auto nominal=std::numbers::pi*.25*(p.width*p.width-(*bore)*(*bore))*spline.length;
    if(!(std::abs(solid.volume-nominal)<nominal*1.e-4))throw std::runtime_error("Invalid route geometry");
    for(bool start:{true,false}){
        document::RoutingPort port;
        port.name=start?"A":"B";
        const auto side=std::string(start?"start:from:":"end:from:")+
            (start?spline.segment_keys.front():spline.segment_keys.back());
        const auto& id=part.history.front().id;
        port.references[0]={"face",id,"sweep:cap:"+side,{}};
        port.references[1]={"axis",id,"axis:section:"+side,{}};
        if(!resolve_routing_port(port,solid.mesh.original_references))invalid_seat();
        part.relations+=document::routing_port_statement(port)+"\n";
    }
    part.save(path,results);
    solid.body_boundaries.clear();solid.body_inputs.clear();
    auto item=assembly::AssemblyDocument::create_part_occurrence(path_to_utf8(path.filename()),part.document_id,path,std::move(solid));
    item.source_name=part.name;assembly::capture_part_mass(item,part);
    item.body_color=part.body_color;item.appearance=part_appearance(part);
    return item;
}

// A catalogue blank is centred on its Sketch. In a frame both ends instead
// belong to the member (cuts, different reaches and curved sides included).
// Only replace the factory rules for the two actual extrusion dimensions.
inline std::string catalogue_length_rules(const document::PartDocument& part,const std::string& owner) {
    const auto first=part.dimension_identifiers.identifier(owner,"parameter:side0_length");
    const auto second=part.dimension_identifiers.identifier(owner,"parameter:side1_length");
    if(first.empty()||second.empty())throw std::invalid_argument("Invalid planar frame layout");
    // Only consume the factory block. Keep all other requirements intact
    // and accept a changed stock range or increment without baking in 6 m.
    constexpr std::string_view header="input(L, length)\nrequire(L >= ";
    const auto at=part.relations.find(header);
    if(at==std::string::npos)throw std::invalid_argument("Invalid planar frame layout");
    std::string_view tail(part.relations);
    tail.remove_prefix(at+header.size());
    const auto consume=[&](std::string_view suffix){
        double value{};
        auto [end,error]=std::from_chars(tail.data(),tail.data()+tail.size(),value);
        tail.remove_prefix(end-tail.data());
        if(error!=std::errc{}||!std::isfinite(value)||!tail.starts_with(suffix))
            throw std::invalid_argument("Invalid planar frame layout");
        tail.remove_prefix(suffix.size());
    };
    consume(" and L <= ");
    consume(" and on_step(L, ");
    consume("))\n"+first+" = L / 2\n"+second+" = L / 2");
    if(!tail.empty()&&tail.front()!='\n')throw std::invalid_argument("Invalid planar frame layout");
    return part.relations.substr(at,part.relations.size()-at-tail.size());
}

inline assembly::PartOccurrence make_member(const kernel::OcctKernel& engine,
        const document::PartDocument& stock,const fs::path& source,const fs::path& path,const Member& m,
        const std::function<const document::PartDocument&(const std::string&)>& rail_stock={}){
    using namespace document;
    auto part=PartDocument::from_serialized(stock.serialized({},{kernel::make_stable_id(),source,path}));
    const auto& section=m.settings.section;
    const std::size_t stock_index=section.tube()?1:0;
    if(part.history.size()!=stock_index+1||part.sketches.size()!=stock_index+1||m.manual)
        throw std::invalid_argument("Invalid planar frame layout");
    if(section.tube()){
        const auto table=parse_family_table(part.family_table);
        const auto row=std::ranges::find(table.instances,section.stock.substr(section.stock.find(' ')+1),&FamilyInstance::name);
        if(row==table.instances.end())throw std::invalid_argument("Invalid planar frame layout");
        apply_family_variant(part,table,*row);
        apply_relation_dimensions(part,document::physical_values(part,{}));
        // Keep the family's driving sketch and its relations. Frame Parts
        // use local Z for length, whereas the tube catalogue uses local X.
        part.sketches.back().plane=sketcher::SketchPlane::XY;
    }
    part.name=document::path_to_utf8(path.stem());
    auto& feature=part.history.at(stock_index).feature;
    auto graph=part.body_history;
    const auto* body=graph.owner(part.history.at(stock_index).id);
    if(!body||body->entries.size()!=stock_index+1||feature.reversed_sides||feature.symmetric)
        throw std::invalid_argument("Invalid planar frame layout");
    graph.activate(body->scope.id);
    graph.set_history_cursor(graph.active_body_id(),stock_index);
    const auto center=section_center(m.settings.section);
    const bool limits=m.has_copes()||!m.saddles[0].empty()||!m.saddles[1].empty()||m.circular_cut[0]||m.circular_cut[1]||m.slope[0]!=0.||m.slope[1]!=0.||m.second_cut[0]||m.second_cut[1]||
        m.reach_mm[0]!=m.endpoint_reach_mm||m.reach_mm[1]!=m.endpoint_reach_mm;
    if(const auto radius=m.bend_radius_mm){
        // The middle section stays at the stock Sketch origin. Local +Z
        // follows the tangent. The signed path is carried by the placement.
        auto& sketch=part.sketches.at(stock_index);
        const auto half=m.settings.depth(),s=m.settings.sine(),c=m.settings.cosine();
        const auto x=center.x+s*radius,y=center.y+c*radius;
        feature.axis_segment_id=sketch.add_segment(x-half*c,y+half*s,x+half*c,y-half*s);
        sketch.set_segment_centerline(feature.axis_segment_id,true);
    }
    auto blank=m.reach_mm;
    for(int end:{0,1}){
        auto& side=feature.sides[1-end];
        if(side.operation!=FeatureSideOperation::Extrusion||side.extrusion_extent!=EndCondition::Length)
            throw std::invalid_argument("Invalid planar frame layout");
        if(m.bend_radius_mm){
            side.operation=FeatureSideOperation::Revolution;
            side.rotation_extent=FeatureRotationExtent::Angle;
            if(m.arc_mitre[end])blank[end]=m.arc_blank_reach(end)+m.arc_cut_margin(end);
            side.angle_degrees=blank[end]/m.bend_radius_mm*180./std::numbers::pi;
            continue;
        }
        if(const auto& arc=m.circular_cut[end];arc&&!m.second_cut[end]){
            const double half=.5*m.settings.width();
            side.length=std::max({arc->reach(-half),arc->reach(half),arc->reach(std::clamp(arc->across,-half,half))})+1.;
            continue;
        }
        side.length=limits?std::max(1.e-5,m.reach_mm[end]):m.reach_mm[end];
        if(!limits)continue;
        // z = sign * (reach + slope * transverse). An inside brace uses
        // the nearer patch of each of two intersecting datum planes.
        const double sign=end?1.:-1.;
        side.extrusion_extent=EndCondition::UpTo;
        // Up To translates the cap along the extrusion direction. The solver
        // already projected all normal gaps onto that axis. Both patches of a
        // pointed end share this translation and retain their relative offset.
        side.up_to.length_correction=m.reach_mm[end]-m.endpoint_reach_mm;
        side.targets.clear();
        const auto add_limit=[&](Member::EndPlane limit){
            auto plane=PartDocument::create_construction(ConstructionKind::Plane);
            plane.base_plane=LocalDatumPlane::XY;plane.base_plane_auto=false;
            plane.origin=plane.entity_origin={center.x,center.y,sign*(m.endpoint_reach_mm+(limit.reach-m.reach_mm[end]))};
            const auto angle=std::atan(sign*limit.slope)*180./std::numbers::pi;
            if(m.settings.quarter_turn)plane.rotation.y=-angle;
            else plane.rotation.x=angle;
            plane.rotation.z=m.cut_azimuth[end]*180./std::numbers::pi-m.settings.roll_degrees;
            plane.absolute_rotation=plane.rotation;
            graph.insert({PartHistoryKind::Construction,plane.id});
            side.targets.push_back({EndTargetKind::Plane,{plane.entity_id,"plane",{}},plane.name});
            part.constructions.push_back(std::move(plane));
        };
        if(m.circular_cut[end]){
            // First clip the diagonal to the post plane. The usual arch
            // subtraction below then removes only the protruding corner.
            add_limit(*m.second_cut[end]);
            continue;
        }
        add_limit({m.reach_mm[end],m.slope[end]});
        if(m.second_cut[end]){
            add_limit(*m.second_cut[end]);
            const auto& a=side.targets[0].reference;
            const auto& b=side.targets[1].reference;
            side.up_to.primary_cap_source=a;
            side.up_to.set_retained_side(a,b,end==0);
            side.up_to.set_retained_side(b,a,end==0);
        }
    }
    // Keep the catalogue designation linked to the finished member even
    // when an editable end cut replaces a blind length or the frame dissolves.
    if(part.relations.find("input(L, length)")!=std::string::npos) {
        const auto controls=catalogue_length_rules(part,part.history.at(stock_index).id);
        const auto start=part.relations.find(controls);
        if(start==std::string::npos)throw std::invalid_argument("Invalid planar frame layout");
        part.relations.replace(start,controls.size(),"L = model.stock_length");
    } else {
        const auto start=part.relations.find("L = ");
        if(start==std::string::npos)throw std::invalid_argument("Invalid planar frame layout");
        part.relations.replace(start,part.relations.find('\n',start)-start,"L = model.stock_length");
    }
    if(limits||m.bend_radius_mm||!m.openings.empty()){
        feature.centroid_centerline=section.tube()&&m.bend_radius_mm;
        graph.set_history_cursor(graph.active_body_id(),part.constructions.size()+stock_index+1);
        part.set_body_history(std::move(graph));
        for(int e:{0,1})if(m.arc_mitre[e])trim_arc_corner(part,m,e,blank[e]);
        for(int e:{0,1})if(m.circular_cut[e])trim_to_arch(part,m,e);
        for(int e:{0,1})for(const auto& cut:m.saddles[e])cope_tube(part,m,e,cut);
        for(int e:{0,1})for(const auto& cut:m.copes[e])cope_to_section(part,m,e,cut,rail_stock(cut.section.stock));
        for(const auto& opening:m.openings)pierce_tee(part,m,opening);
        part.resolve_constructions();
        part.synchronize_dimension_identifiers();
    }
    PartCalculationPolicy policy;policy.reject_errors=true;policy.refresh_physical_properties=true;
    auto result=calculate_part_with_resolved_references(engine,part,nullptr,policy);
    if(result.empty()||!(result.back().volume>0.)||!result.back().calculation_errors.empty())
        throw std::runtime_error("Invalid planar frame layout");
    if(section.tube()&&(limits||m.bend_radius_mm||!m.openings.empty()))
        tube_interfaces(part,result.back().mesh.original_references,m);
    apply_relation_parameters(part,part_relation_values(part,result));
    part.save(path,result);
    auto& solid=result.back();
    solid.body_boundaries.clear();solid.body_inputs.clear();
    auto item=assembly::AssemblyDocument::create_part_occurrence(document::path_to_utf8(path.filename()),part.document_id,path,std::move(solid));
    item.source_name=part.name;
    assembly::capture_part_mass(item,part);
    item.body_color=part.body_color;item.appearance=part_appearance(part);item.face_colors=part.face_colors;
    return item;
}

// A fresh output directory per changed batch keeps previous Part sources
// available to Undo, other assemblies and the last saved assembly on disk.
struct Output {
    std::vector<fs::path> folders,created;
    bool committed{};
    ~Output(){
        if(committed)return;
        std::error_code ec;
        for(const auto& path:created)fs::remove(path,ec);
        for(const auto& path:folders)fs::remove(path,ec);
    }
    fs::path next(const fs::path& assembly_path,std::size_t n,const fs::path& previous){
        const auto name=std::to_string(n+1);
        const auto filename=previous.empty()?fs::path("Profile-"+(n<9?"0"+name:name)+".prtz"):previous.filename();
        // Renamed members from different batches can share a filename.
        if(folders.empty()||fs::exists(folders.back()/filename)){
            const auto directory=assembly_path.parent_path()/("Frame-"+kernel::make_stable_id());
            if(!fs::create_directory(directory))throw std::runtime_error("Cannot create frame folder.");
            folders.push_back(directory);
        }
        auto file=folders.back()/filename;
        if(fs::exists(file))throw std::runtime_error("Cannot create frame folder.");
        created.push_back(file);
        return file;
    }
};
// FrameDivision orders stock under the run's first occurrence. Read the
// Assembly's manual suppression only, never visibility or a dependency mask.
inline void visit_stock(const assembly::FrameDefinition& frame,auto visit){
    std::size_t next=0;
    const auto& runs=frame.design_positions();
    for(const auto& p:frame.positions){
        if(next<runs.size()&&runs[next].occurrence==p.occurrence)++next;
        if(next)visit(runs[next-1].occurrence,p.occurrence);
    }
}
inline Activities frame_activity(const assembly::AssemblyDocument& doc,const assembly::FrameDefinition& frame){
    Activities result;
    if(frame.route||frame.positions.empty())return result;
    std::set<std::string> suppressed;
    for(const auto& c:doc.components)if(c.suppressed)suppressed.insert(c.occurrence_id);
    if(suppressed.empty())return result;
    visit_stock(frame,[&](const auto& run,const auto& id){
        const auto value=suppressed.contains(id)?Activity::Suppressed:Activity::Active;
        if(run==id)result[run]=value;
        else if(result[run]!=value)result[run]=Activity::Partial;
    });
    std::erase_if(result,[](const auto& row){return row.second==Activity::Active;});
    return result;
}

inline std::vector<Line> published_lines(std::span<const assembly::FramePosition> positions){
    std::vector<Line> lines;
    for(const auto& p:positions)
        lines.push_back({{{},{},p.sketch,p.segment},p.first,p.last,p.first_point,p.last_point,
            {p.arc.center,p.arc.normal,p.arc.sweep}});
    return lines;
}
// Compare cuts derived from neighbouring members as well as the primary
// reach and slope. Reconstruct the old layout from its authored inputs.
using DerivedCuts=std::tuple<decltype(Member::second_cut),decltype(Member::circular_cut),decltype(Member::saddles),decltype(Member::copes)>;
inline std::map<std::string,DerivedCuts> previous_secondary_cuts(const assembly::FrameDefinition& frame,const Activities& activity={}){
    const auto lines=published_lines(frame.positions);
    auto layout=prepare(lines);
    std::map<std::string,DerivedCuts> result;
    if(std::ranges::none_of(frame.positions,[](const auto& p){return Section{p.section}.tube()||p.profile_gap_mm[0]||p.profile_gap_mm[1];})&&
       std::ranges::none_of(layout.nodes,[&](const auto& n){
        return n.brace||n.kind==Joint::Vee||n.kind==Joint::Radial||(n.through&&lines[*n.through].arc.sweep);
    }))return result;
    Draft previous(frame);
    previous.restore(layout,activity);
    // Height translates ordinary planar cuts, but changes the relative
    // depth of a profile cutter. Without the old Sketch normal a previous
    // offset cope cannot be certified for reuse.
    bool offset=false;
    for(auto& [key,setting]:previous.edits){
        offset|=setting.height_offset_mm!=0.;
        setting.height_offset_mm=0.;
    }
    for(const auto& m:previous.solve_members(layout)){
        if(offset&&m.has_copes())continue;
        result.emplace(frame.positions[m.position.source].occurrence,DerivedCuts{m.second_cut,m.circular_cut,m.saddles,m.copes});
    }
    return result;
}

inline void prepare_members(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,assembly::FrameDefinition frame,const StockPaths& paths,
        std::span<const Member> members,Output& output,std::span<const FlangeLayer> layers={}){
    using namespace assembly;
    const auto frame_id=frame.id;
    std::set<std::string> added;
    auto saved=std::ranges::find(next.frames,frame.id,&FrameDefinition::id);
    std::map<std::string,FramePosition> previous;
    decltype(previous_secondary_cuts(frame)) secondary;
    const bool repairing=saved!=next.frames.end()&&saved->unresolved;
    // Turning or detaching a copy is safe even if the original has since
    // been drilled. Leave its authored source, stamp and other sites intact.
    bool copies_only=false;
    if(!repairing&&saved!=next.frames.end()&&saved->positions.size()==members.size()&&
       members.size()==frame.positions.size()&&frame!=*saved){
        auto design=frame;
        for(std::size_t i=0;i<frame.positions.size();++i){
            auto& p=design.positions[i];
            const auto& old=saved->positions[i];
            if(p.master.empty())p.master=old.master;
            p.copy_orientation=old.copy_orientation;
        }
        copies_only=design==*saved;
    }
    if(saved!=next.frames.end()){
        for(const auto& p:saved->positions)previous.emplace(p.occurrence,p);
        if(!repairing&&!copies_only&&!saved->route&&!saved->division)secondary=previous_secondary_cuts(*saved,frame_activity(next,*saved));
    }
    if(frame.positions.size()!=members.size()||members.empty())throw std::invalid_argument("Invalid planar frame layout");
    std::map<std::string,std::size_t> masters;
    std::map<std::string,document::PartDocument> definitions;
    std::map<fs::path,std::string> stamps;
    for(std::size_t i=0;i<members.size();++i){
        auto& p=frame.positions[i];
        const auto& m=members[i];
        const auto master=p.master.empty()?i:masters.at(p.master);
        const bool elbow=frame.route&&std::ranges::any_of(frame.route->elbows,[&](const auto& e){return e.occurrence==p.occurrence;});
        const auto layer=std::ranges::find_if(layers,[&](const auto& a){return a.position.occurrence==p.occurrence;});
        const bool stacked=layer!=layers.end();
        const auto fit=elbow||stacked||m.spline?std::optional{Match{}}:
            p.copy_orientation?std::optional{Match::from_orientation(p.copy_orientation)}:match(members[master],m);
        if(!fit)throw std::invalid_argument("Invalid planar frame layout");
        auto* current=next.find_occurrence(p.occurrence);
        const auto old=previous.find(p.occurrence);
        const bool published=old!=previous.end()&&(!repairing||!old->second.source_stamp.empty());
        if(published!=(current!=nullptr))throw std::runtime_error("Frame source changed.");
        bool reuse=false;
        if(copies_only){
            const auto& before=old->second;
            if(p.master.empty())masters.emplace(p.occurrence,i);
            if(p==before)continue;
            const auto* source=next.find_occurrence(before.master);
            if(!source||source->source_document_id!=current->source_document_id||
               !current->placement_references.empty())throw std::runtime_error("Frame source changed.");
            if(!p.master.empty()){
                current->placement=member_placement(members[master],m,*fit);
                continue;
            }
            // Detached positions receive a new Part from their own design.
        }else if(current){
            const auto& before=old->second;
            auto [stamp,fresh]=stamps.try_emplace(current->source_path);
            if(fresh)stamp->second=source_stamp(current->source_path);
            const auto* open=live.open_part(current->source_document_id);
            if(stamp->second.empty()||stamp->second!=before.source_stamp||(open&&open->session.is_dirty())||
               !current->placement_references.empty())throw std::runtime_error("Frame source changed.");
            reuse=!repairing&&before.master.empty()&&before.section==p.section&&before.quarter_turn==p.quarter_turn&&before.roll_degrees==p.roll_degrees&&
                before.reach==p.reach&&before.slope==p.slope&&before.arc==p.arc;
            // Route cuts may refer to a rail outside this stock piece.
            // Their former support geometry cannot be reconstructed from
            // the manufactured positions alone.
            if((frame.route||frame.division||saved->division)&&(m.settings.section.tube()||before.profile_gap_mm[0]||before.profile_gap_mm[1]||
                m.settings.profile_gap_mm[0]||m.settings.profile_gap_mm[1]||before.slope[0]||before.slope[1]))reuse=false;
            if(reuse&&m.bend_radius_mm){
                // A changed source arc can have the same radius and cut
                // station with a different end tangent.
                reuse=before.first==p.first&&before.last==p.last;
            }
            if(reuse&&!m.bend_radius_mm){
                const auto a=kernel::dimension_sub(before.last,before.first);
                const auto b=kernel::dimension_sub(p.last,p.first);
                reuse=std::abs(std::sqrt(kernel::dimension_dot(a,a))-std::sqrt(kernel::dimension_dot(b,b)))<=truss::tolerance_mm;
            }
            if(reuse){
                const auto it=secondary.find(p.occurrence);
                reuse=(it==secondary.end()?DerivedCuts{}:it->second)==DerivedCuts{m.second_cut,m.circular_cut,m.saddles,m.copes};
            }
        }
        PartOccurrence item;
        if(master!=i){
            const auto& donor=frame.positions[master];
            item=*next.find_occurrence(donor.occurrence);
            p.source_stamp=donor.source_stamp;
        }else{
            masters.emplace(p.occurrence,i);
            if(reuse){item=*current;p.source_stamp=old->second.source_stamp;}
            else{
                const std::string key=stacked?layer->size.series:elbow?elbow_series:p.section;
                if(!paths.contains(key))throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
                const auto& path=paths.at(key);
                auto stock=[&](const std::string& id)->const document::PartDocument&{
                    auto [def,added]=definitions.try_emplace(id);
                    if(added)def->second=document::PartDocument::load(paths.at(id));
                    return def->second;
                };
                const auto previous_file=current&&old->second.master.empty()?current->source_path:fs::path{};
                const auto target=output.next(assembly_path,i,previous_file);
                item=m.spline?make_spline_member(engine,stock(key),target,p,*m.spline):
                    elbow||stacked?make_route_fitting(engine,stock(key),path,target,p):make_member(engine,stock(key),path,target,m,stock);
                p.source_stamp=source_stamp(item.source_path);
                if(p.source_stamp.empty())throw std::runtime_error("Cannot create frame folder.");
            }
        }
        item.occurrence_id=p.occurrence;
        item.placement=m.spline?spline_placement(*m.spline):stacked?layer->placement:elbow?elbow_placement(p):member_placement(members[master],m,*fit);
        item.grounded=true;
        item.suppressed=current&&current->suppressed;
        item.visible=!current||current->visible;
        item.appearance_override=current?current->appearance_override:std::nullopt;
        item.body_color_override=current?current->body_color_override:std::nullopt;
        if(current)*current=std::move(item);
        else{
            if(!next.frame_copy_sources.empty())added.insert(item.occurrence_id);
            next.insert_history_entry(AssemblyDocument::HistoryKind::Component,item.occurrence_id);
            next.components.push_back(std::move(item));
        }
    }
    if(frame.division){
        std::map<std::string,const std::string*> stamps;
        for(const auto& p:frame.positions)stamps.emplace(p.occurrence,&p.source_stamp);
        for(auto& run:frame.division->runs)run.source_stamp=*stamps.at(run.occurrence);
    }
    // Deselected sketches release their occurrences as ordinary Parts.
    if(saved==next.frames.end())next.frames.push_back(std::move(frame));
    else *saved=std::move(frame);
    refresh_frame_sources(next,frame_id,added);
}

inline void remove_replaced_stock(Workspace& live,assembly::AssemblyDocument& next,
        const assembly::FrameDefinition* previous,const assembly::FrameDefinition& replacement){
    // A shortened run must not leave the former tail overlaid on new stock.
    // Keep user-edited or independently referenced Parts intact on failure.
    if(previous){
        std::set<std::string> keep,removed;
        for(const auto& p:replacement.positions)keep.insert(p.occurrence);
        // Deselecting a Sketch deliberately detaches all of its Parts.
        if(previous->division)for(const auto& p:previous->positions)
            if(std::ranges::find(replacement.sketches,p.sketch)==replacement.sketches.end())keep.insert(p.occurrence);
        for(const auto& p:previous->positions)if(!keep.contains(p.occurrence)){
            if(previous->unresolved&&p.source_stamp.empty())continue;
            const auto* part=next.find_occurrence(p.occurrence);
            if(!part)throw std::runtime_error("Frame source changed.");
            const auto dep=component_removal_dependencies(next,p.occurrence);
            const auto* open=live.open_part(part->source_document_id);
            if(dep.blocked()||!dep.placement_components.empty()||!part->placement_references.empty()||
               (open&&open->session.is_dirty())||source_stamp(part->source_path)!=p.source_stamp||
               std::ranges::any_of(next.cuts,[&](const auto& cut){
                   return std::ranges::find(cut.target_occurrence_ids,p.occurrence)!=cut.target_occurrence_ids.end();
               })||std::ranges::any_of(next.components,[&](const auto& c){
                   return c.derived_copy&&std::ranges::find(c.derived_copy->source_ids,p.occurrence)!=c.derived_copy->source_ids.end();
               }))throw std::runtime_error("Frame source changed.");
            removed.insert(p.occurrence);
        }
        if(!removed.empty()){
            std::erase_if(next.components,[&](const auto& c){return removed.contains(c.occurrence_id);});
            std::erase_if(next.dependencies,[&](const auto& edge){return removed.contains(edge.dependent_occurrence_id);});
            next.synchronize_history();
        }
    }
}

inline bool prepare_frame(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,assembly::FrameDefinition frame,const StockPaths& paths,
        std::span<const Member> members,Output& output,const Activities& changes={}){
    const auto row=std::ranges::find(next.frames,frame.id,&assembly::FrameDefinition::id);
    const auto* previous=row==next.frames.end()?nullptr:&*row;
    const auto before=previous?frame_activity(next,*previous):Activities{};
    auto states=before;
    for(const auto& [id,state]:changes)states[id]=state;
    // A perpendicular saddle or section cope may change without any
    // difference in centre-line reach or slope.
    const auto same_cuts=[&]{
        if(changes.empty())return true;
        const auto old=previous_secondary_cuts(route_input(*previous),before);
        for(const auto& m:members){
            const auto& run=previous->design_positions().at(m.position.source);
            const auto it=old.find(run.occurrence);
            if((it==old.end()?DerivedCuts{}:it->second)!=DerivedCuts{m.second_cut,m.circular_cut,m.saddles,m.copes})return false;
        }
        return true;
    };
    const auto id=frame.id;
    const auto finish=[&](bool generated){
        if(states.empty())return generated;
        const auto& result=*std::ranges::find(next.frames,id,&assembly::FrameDefinition::id);
        std::map<std::string,bool> updates;
        visit_stock(result,[&](const auto& run,const auto& piece){
            const auto it=states.find(run);
            if(it!=states.end()&&it->second!=Activity::Partial)
                updates.emplace(piece,it->second==Activity::Suppressed);
        });
        bool changed=false;
        for(auto& c:next.components){
            const auto it=updates.find(c.occurrence_id);
            if(it==updates.end()||c.suppressed==it->second)continue;
            c.suppressed=it->second;
            changed=true;
        }
        if(changed)next.calculate_placement_references();
        return generated||changed;
    };
    if(!frame.division){
        if(previous&&*previous==frame&&!changes.empty()&&same_cuts())return finish(false);
        if(previous&&previous->division)remove_replaced_stock(live,next,previous,frame);
        prepare_members(live,assembly_path,engine,next,std::move(frame),paths,members,output);
        return finish(true);
    }
    std::map<std::string,StockLimits> limits;
    auto plan=divide_frame(std::move(frame),members,previous,[&](const Section& section){
        auto [it,added]=limits.try_emplace(section.stock);
        if(added){
            if(!paths.contains(section.stock))throw std::runtime_error("Cannot create frame parts. Check the sections, cuts and output folder.");
            it->second=frame_stock_limits(document::PartDocument::load(paths.at(section.stock)),section);
        }
        return it->second;
    });
    if(previous&&plan.frame==*previous&&same_cuts())return finish(false);
    remove_replaced_stock(live,next,previous,plan.frame);
    prepare_members(live,assembly_path,engine,next,std::move(plan.frame),paths,plan.pieces,output);
    return finish(true);
}

// A route is solved once on its full sources. Resolve the catalogue once
// per section, then feed only manufactured pieces to the normal publisher.
inline bool prepare_route(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,const assembly::FrameDefinition& input,const StockPaths& paths,
        std::span<const Member> members,Output& output){
    if(members.empty()||(members.front().spline&&(!input.route->elbows.empty()||
            !input.route->flange_sets.empty()||!input.route->included.empty())))throw std::invalid_argument("Invalid route geometry");
    const auto row=std::ranges::find(next.frames,input.id,&assembly::FrameDefinition::id);
    const auto* previous=row==next.frames.end()?nullptr:&*row;
    std::map<std::string,StockLimits> limits;
    auto fittings=fixed_fittings(live,next,input);
    const auto poses=design_stations(input,members,fittings,[&](const std::string& id){
        return station_ports(live,next,input.id,id);
    });
    const auto place_stations=[&]{
        bool changed=false;
        for(const auto& [id,pose]:poses){
            auto* part=next.find_occurrence(id);
            if(!part)invalid_seat();
            changed|=part->placement!=pose||!part->grounded;
            part->placement=pose;
            part->grounded=true;
        }
        return changed;
    };
    std::vector<assembly::FramePosition> elbows;
    if(!input.route->elbows.empty()){
        if(!paths.contains(elbow_series))unsupported_elbow();
        const auto& file=paths.at(elbow_series);
        elbows=design_elbows(input,members,document::PartDocument::load(file),fittings);
    }
    std::vector<FlangeLayer> layers;
    if(!input.route->flange_sets.empty())
        layers=design_flange_sets(input,members,flange_catalogue(paths),fittings);
    auto plan=divide_route(input,members,previous,[&](const Section& section){
        auto [it,inserted]=limits.try_emplace(section.stock);
        if(inserted){
            if(!paths.contains(section.stock))throw std::runtime_error("Frame source changed.");
            const auto& file=paths.at(section.stock);
            const auto open_id=live.document_id_for_path(file);
            const auto* open=open_id?live.open_part(*open_id):nullptr;
            if(open)it->second=stock_limits(open->session.document(),section,*input.route);
            else it->second=stock_limits(document::PartDocument::load(file),section,*input.route);
        }
        return it->second;
    },fittings);
    for(auto& p:elbows){
        if(previous)for(const auto& old:previous->positions)
            if(old.occurrence==p.occurrence)p.source_stamp=old.source_stamp;
        auto bend=elbow_member(p);
        bend.position.source=plan.frame.positions.size();
        plan.frame.positions.push_back(std::move(p));
        plan.pieces.push_back(std::move(bend));
    }
    for(auto& layer:layers){
        auto& p=layer.position;
        if(previous)for(const auto& old:previous->positions)
            if(old.occurrence==p.occurrence)p.source_stamp=old.source_stamp;
        Member m{};
        m.position.source=plan.frame.positions.size();
        m.settings.section={p.section,p.width,p.height};
        plan.frame.positions.push_back(p);
        plan.pieces.push_back(std::move(m));
    }
    if(previous&&*previous==plan.frame){
        if(!members.front().spline)return place_stations();
        // A shape can change without altering either endpoint or even the
        // total length. Compare the full input against the native Sweep.
        const auto* old=next.find_occurrence(previous->positions.front().occurrence);
        if(!old)throw std::runtime_error("Frame source changed.");
        const auto& curve=*members.front().spline;
        const auto source=document::PartDocument::load(old->source_path);
        if(old->placement==spline_placement(curve)&&source.history.size()==1&&
           source.history.front().feature_kind==document::FeatureKind::Sweep3D&&
           same_spline(*curve.path,source.history.front().sweep3d.path))return false;
    }
    remove_replaced_stock(live,next,previous,plan.frame);
    prepare_members(live,assembly_path,engine,next,std::move(plan.frame),paths,plan.pieces,output,layers);
    place_stations();
    return true;
}

// Preserve the identities and order of existing positions. The user must
// review topology changes in Properties before binding any new segments.
using SourceLines=std::map<Draft::SourceKey,const Line*>;
inline bool refresh_frame(Workspace& live,const fs::path& assembly_path,const kernel::OcctKernel& engine,
        assembly::AssemblyDocument& next,const assembly::FrameDefinition& saved,const SourceLines& sources,
        const std::function<const StockPaths&()>& catalogue,Output& output,const Activities& changes={}){
    std::vector<Line> lines;
    bool changed=saved.unresolved||saved.route.has_value()||saved.division.has_value();
    for(const auto& p:saved.design_positions()){
        const auto it=sources.find({p.sketch,p.segment});
        if(it==sources.end())throw std::runtime_error("Missing sketch geometry. Restore the sketch or deselect it to keep its parts independent.");
        const auto& l=*it->second;
        if(p.arc!=assembly::FrameArc{l.arc.center,l.arc.normal,l.arc.sweep})changed=true;
        // A sketch may rotate about the selected line without moving its ends.
        if(l.a!=p.first||l.b!=p.last||l.first_point!=p.first_point||l.second_point!=p.last_point||
                p.height_offset_mm!=0.)changed=true;
        lines.push_back(l);
    }
    // A Tree suppression or restore can change a cut without moving a
    // single Sketch point. Compare the inexpensive joint solution as well.
    if(!changed&&changes.empty()&&lines.size()<2)return false;
    Draft draft(route_input(saved));
    auto layout=prepare(lines,saved.route.has_value());
    auto activity=frame_activity(next,saved);
    for(const auto& [id,state]:changes)activity[id]=state;
    draft.restore(layout,activity);
    auto members=draft.solve_members(layout);
    draft.remember(layout);
    int errors=0;
    auto frame=draft.definition(layout,members,errors);
    if(errors)throw std::runtime_error("Frame source changed.");
    if(saved.route){
        if(assembly_path.empty()||!fs::is_regular_file(assembly_path))throw std::runtime_error("Save the assembly first.");
        return prepare_route(live,assembly_path,engine,next,frame,catalogue(),members,output);
    }
    if(frame==saved&&changes.empty()){
        bool moved=false;
        for(const auto& m:members)if(m.settings.height_offset_mm!=0.){
            const auto& p=frame.positions[m.position.source];
            const auto* part=next.find_occurrence(p.occurrence);
            const auto& master=draft.pairs.contains(m.position)?members.at(draft.pairs.at(m.position).source):m;
            const auto fit=p.copy_orientation?Match::from_orientation(p.copy_orientation):match(master,m).value();
            if(!part||part->placement!=member_placement(master,m,fit))moved=true;
        }
        if(!moved)return false;
    }
    if(assembly_path.empty()||!fs::is_regular_file(assembly_path))throw std::runtime_error("Save the assembly first.");
    return prepare_frame(live,assembly_path,engine,next,std::move(frame),catalogue(),members,output,changes);
}

inline void publish(Workspace& live,AssemblyState& state,const kernel::OcctKernel& engine,
        assembly::FrameDefinition frame,const StockPaths& paths,std::span<const Member> members){
    auto next=state.session.document();
    Output output;
    if(!prepare_frame(live,state.path,engine,next,std::move(frame),paths,members,output))return;
    state.session.commit(std::move(next));
    output.committed=true;
}
} // namespace zima::workspace::frame
