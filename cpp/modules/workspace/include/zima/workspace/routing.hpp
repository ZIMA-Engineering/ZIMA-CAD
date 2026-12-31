#pragma once
#include <zima/workspace/frame_draft.hpp>
#include <zima/workspace/route_spline.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/workspace/routing_ports.hpp>
#include <zima/assembly/scene_reference_geometry.hpp>
#include <zima/document/engineering_metadata.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/precision.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <charconv>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>

namespace zima::workspace::frame {
// Convert a calculated route to the same one-row-per-source input used by
// Draft. Never feed stock joints back into the authored node solver.
inline assembly::FrameDefinition route_input(assembly::FrameDefinition frame){
    if(frame.route){
        frame.positions=std::move(frame.route->runs);
        frame.route->runs.clear();
    }else if(frame.division){
        frame.positions=std::move(frame.division->runs);
        frame.division->runs.clear();
    }
    return frame;
}

inline void append_route_sources(std::vector<SketchSource>& sources,const assembly::AssemblyDocument& doc){
    using namespace kernel;
    const auto mm=document::length_unit_mm(doc.document_units.at("Length"));
    for(const auto& path:doc.constructions){
        if(path.kind!=document::ConstructionKind::Curve3D||path.suppressed||!path.reference_valid||
           !doc.history_visible(path.id))continue;
        SketchSource source{path.id,path.name.empty()?path.id:path.name,path.entity_id,{}};
        if(path.curve_type==document::Curve3DType::InterpolatingSpline){
            if(path.curve_points.size()<2)continue;
            const auto spline=route_spline(path,mm);
            Line line{{{},doc.document_id,path.id,"curve:spline:"+path.id},
                spline->display.front().point,spline->display.back().point,
                path.curve_points.front().id,path.curve_points.back().id};
            line.spline=spline;
            source.lines.push_back(std::move(line));
            sources.push_back(std::move(source));
            continue;
        }
        const auto frame=annotation_frame(path.origin,path.rotation);
        const auto place=[&](Point p){return dimension_scale(frame.world(p),mm);};
        const auto route=document::curve3d_route(path);
        for(const auto& segment:route.segments){
            if(!segment.bezier_control_points.empty()||!segment.bezier_spans.empty())
                throw std::invalid_argument("Invalid route geometry");
            Line line{{{},doc.document_id,path.id,segment.source_id},place(segment.start),place(segment.end),
                segment.source_id+"/start",segment.source_id+"/end"};
            if(segment.arc_midpoint){
                // The exact half-angle point retains major arcs as well as fillets.
                const auto half=dimension_scale(dimension_sub(line.b,line.a),.5);
                const auto mid=dimension_add(line.a,half);
                const auto sag=dimension_sub(place(*segment.arc_midpoint),mid);
                const double h=std::sqrt(dimension_dot(sag,sag)),c=std::sqrt(dimension_dot(half,half));
                if(!(h>0.&&c>0.))throw std::invalid_argument("Invalid route geometry");
                line.arc={dimension_add(mid,dimension_scale(sag,.5*(1.-c*c/(h*h)))),
                    dimension_unit(dimension_cross(sag,half)),4.*std::atan2(h,c)};
                line.sketch_normal=line.arc.normal;
            }
            source.lines.push_back(std::move(line));
        }
        if(!source.lines.empty())sources.push_back(std::move(source));
    }
}

struct StockLimits {
    double minimum{},maximum{std::numeric_limits<double>::infinity()};
};
[[noreturn]] inline void infeasible_stock(){throw std::runtime_error("No feasible stock lengths.");}
inline StockLimits stock_limits(const document::PartDocument& stock,const Section& section,
                                const assembly::RouteDefinition& route){
    const auto declared=[&](const char* name){
        return stock.user_parameters.contains(name)||stock.relations.find(name)!=std::string::npos;
    };
    StockLimits limits;
    if((!route.minimum_mm&&declared("MIN_LENGTH"))||(!route.maximum_mm&&declared("MAX_LENGTH"))){
        auto part=stock;
        if(section.tube()){
            const auto table=document::parse_family_table(part.family_table);
            const auto row=std::ranges::find(table.instances,section.stock.substr(section.stock.find(' ')+1),&document::FamilyInstance::name);
            if(row==table.instances.end())infeasible_stock();
            apply_family_variant(part,table,*row);
        }
        const auto inputs=relation_inputs(part,document::physical_values(part,{}));
        const auto outputs=document::RelationProgram(part.relations).without_missing_dimensions(inputs).evaluate(inputs,
            int(document::precision_value(part.document_precision,"decimal_places",3)),false,
            part.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.);
        const auto read=[&](const char* name,double fallback){
            const auto* v=outputs.contains(name)?&outputs.at(name):inputs.contains(name)?&inputs.at(name).value:nullptr;
            if(!v)return fallback;
            const auto* value=std::get_if<double>(&v->data);
            if(!value||!std::isfinite(*value)||(v->units!=std::array<int,3>{}&&v->units!=std::array<int,3>{1,0,0}))
                infeasible_stock();
            return *value*document::length_unit_mm(part.document_units.at("Length"));
        };
        if(!route.minimum_mm)limits.minimum=read("MIN_LENGTH",0.);
        if(!route.maximum_mm)limits.maximum=read("MAX_LENGTH",limits.maximum);
    }
    if(route.minimum_mm)limits.minimum=*route.minimum_mm;
    if(route.maximum_mm)limits.maximum=*route.maximum_mm;
    return limits;
}

// Use millimetres. The tolerance only decides feasibility at a boundary.
// Actual stations always close exactly at the authored end.
inline std::vector<double> stock_lengths(double length,StockLimits limits,double tolerance=truss::tolerance_mm,bool equal=false){
    const auto [low,high]=limits;
    if(!(std::isfinite(length)&&length>tolerance&&low>=0.&&high>tolerance&&low<=high&&tolerance>=0.))
        infeasible_stock();
    const double count=std::max(1.,std::ceil((length-tolerance)/high));
    if(!std::isfinite(count)||count>10000.||count*low>length+tolerance)infeasible_stock();
    std::vector<double> result;
    result.reserve(std::size_t(count));
    double used=0.;
    for(auto remaining=std::size_t(count);remaining>0;--remaining){
        const auto available=length-used;
        const double piece=remaining==1?available:equal?length/count:std::min(high,available-low*(remaining-1));
        if(!(piece>tolerance&&piece>=low-tolerance&&piece<=high+tolerance))infeasible_stock();
        result.push_back(piece);
        used+=piece;
    }
    return result;
}

[[noreturn]] inline void invalid_seat(){throw std::runtime_error("Unmatched fitting ports.");}
using Fittings=std::map<std::string,std::vector<PortFrame>>;

// Resolve only selected component ports. A subassembly publishes its own
// ports, never the independent ports of its internal components.
template<class Visit>
inline Fittings fixed_fittings(const Workspace& live,const assembly::AssemblyDocument& doc,
                               const assembly::FrameDefinition& input,Visit visit){
    Fittings result;
    if(input.route->included.empty())return result;
    std::map<std::string,std::vector<document::RoutingPort>> declarations;
    std::vector<document::ConstructionReference> refs;
    for(const auto& id:input.route->included){
        const auto* part=doc.find_occurrence(id);
        if(!part||part->suppressed||part->derived_copy||!part->placement_valid||!doc.history_visible(id))invalid_seat();
        for(const auto& f:doc.frames)if(f.id==input.id)
            for(const auto& p:f.positions)if(p.occurrence==id&&
                !(f.route&&std::ranges::any_of(f.route->elbows,[&](const auto& e){return e.occurrence==id;})))invalid_seat();
        const auto& source=part->source_document_id;
        const auto& file=part->source_path;
        auto get_ports=[&](const auto& model){
            if(model.document_id!=source)invalid_seat();
            visit(id,model);
            return document::RelationProgram(model.relations).routing_ports();
        };
        auto& ports=declarations[id];
        if(part->source_kind==assembly::ComponentSourceKind::Part){
            if(const auto* opened=live.open_part(source))ports=get_ports(opened->session.document());
            else if(const auto* cached=live.cached_part_source_document(file,source))ports=get_ports(*cached);
            else if(source.find(":family:")!=std::string::npos){
                std::vector<kernel::BodyResult> bodies;
                ports=get_ports(read_family_part(&live,file,source,bodies));
            }else ports=get_ports(document::PartDocument::load(file));
        }else if(part->source_kind==assembly::ComponentSourceKind::Assembly){
            if(const auto* opened=live.open_assembly(source))ports=get_ports(opened->session.document());
            else if(const auto* cached=live.cached_assembly_source_document(file,source))ports=get_ports(*cached);
            else if(source.find(":family:")!=std::string::npos)
                ports=get_ports(read_family_assembly(&live,file,source,false));
            else ports=get_ports(assembly::AssemblyDocument::load(file));
        }
        if(ports.empty()||ports.size()>3)invalid_seat();
        for(auto& port:ports){
            port=occurrence_port(std::move(port),assembly::InstancePath{}.child(id));
            for(const auto& ref:port.references)if(!ref.kind.empty())
                refs.push_back({ref.instance_path,ref.owner_id,ref.semantic_key});
        }
    }
    const auto packet=assembly::selected_scene_reference_geometry(doc,refs);
    for(const auto& [id,ports]:declarations)for(const auto& port:ports){
        const auto frame=resolve_routing_port(port,packet);
        if(!frame)invalid_seat();
        result[id].push_back(*frame);
    }
    // A standalone extrusion may publish the same authored plane direction
    // on both end caps. Two distinct seats at the exact limits of the same
    // cylinder unambiguously define its outgoing ends, even after rotation.
    for(const auto& [id,ports]:declarations){
        using namespace kernel::sheet_material;
        auto& pair=result.at(id);
        if(ports.size()!=2||ports[0].references[1]!=ports[1].references[1]||
           dot(pair[0].outward,pair[1].outward)<1.-1.e-9)continue;
        const auto& axis=ports[0].references[1];
        for(const auto& face:packet.triangle_references)if(face.surface&&face.owner_id==axis.owner_id&&
                face.semantic_key==axis.semantic_key&&face.instance_path==axis.instance_path){
            const auto& s=*face.surface;
            if(s.kind!=kernel::SurfaceGeometry::Kind::Cylinder||s.axial_max-s.axial_min<=truss::tolerance_mm)break;
            const auto direction=unit(s.axis);
            const auto t0=dot(direction,sub(pair[0].point,s.origin)),t1=dot(direction,sub(pair[1].point,s.origin));
            if(std::abs(std::min(t0,t1)-s.axial_min)<=truss::tolerance_mm&&
               std::abs(std::max(t0,t1)-s.axial_max)<=truss::tolerance_mm){
                pair[0].outward=mul(direction,t0<t1?-1.:1.);
                pair[1].outward=mul(pair[0].outward,-1.);
            }
            break;
        }
    }
    return result;
}

inline Fittings fixed_fittings(const Workspace& live,const assembly::AssemblyDocument& doc,
                               const assembly::FrameDefinition& input){
    return fixed_fittings(live,doc,input,[](const auto&,const auto&){});
}
// Match both legs to their common vertex before clipping. A short run can
// end before the seat. Sorting such seats first would reverse their order.
struct FittingClearanceError : std::runtime_error {
    std::size_t position;
    double shortage_mm;
    FittingClearanceError(std::size_t i,double d):std::runtime_error("Insufficient fitting clearance."),
        position(i),shortage_mm(d){}
};
inline std::optional<Point> elbow_node(std::span<const PortFrame> ports){
    using namespace kernel;
    if(ports.size()!=2)return {};
    const auto& a=ports[0];const auto& b=ports[1];
    const auto n=dimension_cross(a.outward,b.outward);
    const auto d=dimension_dot(n,n);
    if(d<=1.e-16)return {};
    const auto v=dimension_sub(b.point,a.point);
    const auto u=dimension_dot(dimension_cross(v,b.outward),n)/d;
    const auto w=dimension_dot(dimension_cross(v,a.outward),n)/d;
    if(u>0.||w>0.)return {};
    const auto node=dimension_add(a.point,dimension_scale(a.outward,u));
    const auto delta=dimension_sub(node,dimension_add(b.point,dimension_scale(b.outward,w)));
    if(dimension_dot(delta,delta)>truss::tolerance_mm*truss::tolerance_mm)return {};
    return node;
}
struct Seat {double station;bool start;std::string fitting;std::size_t port{};};
// Preview needs every failed span so the designer can repair the path.
// Material and flow always use match_seats, which rejects any such span.
struct SeatLayout {
    std::vector<std::vector<Seat>> cuts;
    std::map<std::size_t,double> shortages;
};
inline SeatLayout inspect_seats(std::span<const Member> members,const Fittings& fittings){
    using namespace kernel;
    const auto distance=[](Point v){return std::hypot(v.x,v.y,v.z);};
    constexpr auto tolerance=truss::tolerance_mm;
    SeatLayout result;
    auto& [cuts,shortages]=result;
    cuts.resize(members.size());
    std::map<std::size_t,std::array<std::optional<double>,2>> takeoffs;
    for(const auto& [id,ports]:fittings){
        const auto corner=elbow_node(ports);
        std::map<std::size_t,std::vector<Seat>> hits;
        for(std::size_t index=0;index<ports.size();++index){
            const auto& port=ports[index];
            bool found=false;
            for(std::size_t i=0;i<members.size();++i){
                const auto& m=members[i];
                if(m.spline||m.bend_radius_mm||distance(dimension_cross(m.tangent,port.outward))>1.e-8)continue;
                const auto v=dimension_sub(port.point,m.midpoint);
                const auto t=dimension_dot(v,m.tangent);
                if(distance(dimension_sub(v,dimension_scale(m.tangent,t)))>tolerance)continue;
                const bool start=dimension_dot(m.tangent,port.outward)>0.;
                const double end=start?-m.endpoint_reach_mm:m.endpoint_reach_mm;
                if(corner){
                    if(distance(dimension_sub(*corner,dimension_add(m.midpoint,dimension_scale(m.tangent,end))))>tolerance)continue;
                }else if(std::abs(t)>m.endpoint_reach_mm+tolerance)continue;
                if(ports.size()==1){
                    // A cap can close a free end only. Never discard an arbitrary length of pipe.
                    if(std::abs(t-end)>tolerance)continue;
                    for(std::size_t j=0;j<members.size();++j)if(j!=i){
                        const auto& other=members[j];
                        for(double e:{-other.endpoint_reach_mm,other.endpoint_reach_mm})
                            if(distance(dimension_sub(port.point,dimension_add(other.midpoint,dimension_scale(other.tangent,e))))<=tolerance)
                                invalid_seat();
                    }
                }
                if(found)invalid_seat();
                hits[i].push_back({t,start,id,index});
                found=true;
            }
            if(!found)invalid_seat();
        }
        // Opposed ports on a through run delimit a single excluded interval.
        // On separate legs, every seat must face away from the same node.
        std::optional<Point> node;
        for(auto& [i,group]:hits){
            const auto& m=members[i];
            if(group.size()==1){
                auto& slot=takeoffs[i][group.front().start?0:1];
                if(slot)invalid_seat();
                slot=group.front().station;
                const auto end=dimension_add(m.midpoint,dimension_scale(m.tangent,
                    group.front().start?-m.endpoint_reach_mm:m.endpoint_reach_mm));
                if(node&&distance(dimension_sub(*node,end))>tolerance)invalid_seat();
                node=end;
            }else{
                std::ranges::sort(group,{},&Seat::station);
                if(group.size()!=2||group[0].start||!group[1].start||
                   group[1].station-group[0].station<=tolerance)invalid_seat();
            }
            cuts[i].insert(cuts[i].end(),group.begin(),group.end());
        }
        if(node)for(const auto& [i,group]:hits)if(group.size()==2){
            const auto& m=members[i];
            const auto v=dimension_sub(*node,m.midpoint);
            const auto t=dimension_dot(v,m.tangent);
            if(t<group[0].station||t>group[1].station||
               distance(dimension_sub(v,dimension_scale(m.tangent,t)))>tolerance)invalid_seat();
        }
    }
    for(const auto& [i,ends]:takeoffs){
        const auto half=members[i].endpoint_reach_mm;
        const double gap=ends[1].value_or(half)-ends[0].value_or(-half);
        if(gap<=tolerance)shortages.emplace(i,gap < -tolerance?-gap:0.);
    }
    for(std::size_t run=0;run<cuts.size();++run){
        if(shortages.contains(run))continue;
        auto& list=cuts[run];
        std::ranges::sort(list,{},&Seat::station);
        for(std::size_t i=1;i<list.size();++i)
            if(list[i].start==list[i-1].start||list[i].station-list[i-1].station<=tolerance||
               (list[i].start&&list[i].fitting!=list[i-1].fitting))invalid_seat();
    }
    return result;
}
inline std::vector<std::vector<Seat>> match_seats(std::span<const Member> members,const Fittings& fittings){
    auto analysis=inspect_seats(members,fittings);
    if(!analysis.shortages.empty()){
        const auto [i,missing]=*analysis.shortages.begin();
        throw FittingClearanceError(i,missing);
    }
    return std::move(analysis.cuts);
}

struct RoutePlan {
    assembly::FrameDefinition frame;
    std::vector<Member> pieces;
};

inline std::optional<double> tube_bore_mm(const assembly::FramePosition& p){
    if(!Section{p.section}.tube()||p.height_offset_mm!=0.)return {};
    const auto dims=std::string_view(p.section).substr(p.section.find(' ')+1);
    const auto x=dims.find('x');
    if(x==dims.npos)return {};
    const auto number=[](std::string_view s){
        double v=0;
        const auto end=s.data()+s.size();
        const auto [last,error]=std::from_chars(s.data(),end,v);
        if(error!=std::errc{}||last!=end||!std::isfinite(v)||!(v>0.))return 0.;
        return v;
    };
    const double d=number(dims.substr(0,x)),wall=number(dims.substr(x+1));
    if(!(wall>0.&&d>2.*wall)||std::abs(p.width-d)>1.e-6||std::abs(p.height-d)>1.e-6)return {};
    return d-2.*wall;
}
// Resolve the hole after seat trimming and stock subdivision. A tee occupied by
// a fitting no longer has a saddle on its branch, so it has no opening here.
inline void plan_tee_openings(RoutePlan& plan,std::span<const std::size_t> sources) {
    using namespace kernel;
    const auto& runs=plan.frame.route->runs;
    constexpr double eps=truss::tolerance_mm;
    const auto fail=[] {throw std::runtime_error("Invalid tee opening.");};
    for(std::size_t i=0;i<plan.pieces.size();++i)for(int e:{0,1}){
        const auto& branch=plan.pieces[i];
        if(!branch.tees[e]||branch.saddles[e].empty())continue;
        const auto& tee=*branch.tees[e];
        const auto branch_id=tube_bore_mm(runs.at(sources[i]));
        if(!branch_id||branch.bend_radius_mm||branch.settings.section.stock!=runs.at(sources[i]).section)fail();
        const auto radius=.5*(*branch_id);
        const auto axis=dimension_scale(branch.tangent,e?-1.:1.);
        Member* target=nullptr;
        Member::Opening opening{};
        for(std::size_t j=0;j<plan.pieces.size();++j){
            if(sources[j]!=tee.through)continue;
            auto& rail=plan.pieces[j];
            const auto inner=tube_bore_mm(runs.at(sources[j]));
            if(!inner||*branch_id>*inner+eps||rail.bend_radius_mm||
               rail.settings.section.stock!=runs.at(sources[j]).section)fail();
            const auto delta=dimension_sub(tee.point,rail.midpoint);
            const auto station=dimension_dot(delta,rail.tangent);
            const auto residual=dimension_sub(delta,dimension_scale(rail.tangent,station));
            if(dimension_dot(residual,residual)>eps*eps)fail();
            const auto a=dimension_dot(axis,rail.transverse),b=dimension_dot(axis,rail.tangent);
            const auto sine=std::abs(a);
            if(!(sine>1.e-8)||std::abs(a*a+b*b-1.)>1.e-10)fail();
            // The one-sided cutter starts inside the lumen. The longest
            // generator exits the outer cylinder at (R + r |cos|)/|sin|.
            const auto outer=.5*rail.settings.section.width_mm;
            const auto shift=b*outer/sine;
            const auto low=station+std::min(0.,shift)-radius/sine;
            const auto high=station+std::max(0.,shift)+radius/sine;
            if(low<=-rail.reach_mm[0]+outer*std::abs(rail.slope[0])+eps||
               high>=rail.reach_mm[1]-outer*std::abs(rail.slope[1])-eps)continue;
            if(target)fail();
            target=&rail;
            opening={station,-std::atan2(a,b)*180./std::numbers::pi,
                radius,(outer+radius*std::abs(b))/sine+1.};
        }
        if(!target)fail();
        target->openings.push_back(opening);
    }
}

inline Member stock_piece(const Member& m,double start,double finish,bool first,bool last){
    using namespace kernel;
    Member piece=m;
    const double half=(finish-start)*.5;
    double shift_origin=0.;
    if(first!=last&&m.settings.section.tube()){
        // One end is now square. On a short mitred pipe the other plane
        // can cross the nominal midsection without touching the square end.
        // Centre the extrusion sketch in the shortest remaining wall.
        const int e=first?0:1;
        const double inset=std::abs(m.slope[e])*.5*m.settings.width();
        if(inset>=half-truss::tolerance_mm&&!m.second_cut[e]&&!m.circular_cut[e]&&
           m.copes[e].empty()&&m.saddles[e].empty())shift_origin=(first?.5:-.5)*inset;
    }
    const double middle=std::midpoint(start,finish)+shift_origin;
    piece.midpoint=dimension_add(m.midpoint,dimension_scale(m.tangent,middle));
    piece.endpoint_reach_mm=half;
    piece.outline.clear();
    for(int e:{0,1}){
        piece.reach_mm[e]=half+(e?-shift_origin:shift_origin);
        if(e?last:first){
            const double shift=e?-middle:middle;
            if(auto& cut=piece.second_cut[e])cut->reach+=shift;
            if(auto& cut=piece.circular_cut[e])cut->axial+=shift;
        }else{
            piece.settings.correction_mm[e]=0.;
            piece.settings.profile_gap_mm[e].reset();
            piece.slope[e]=piece.cut_azimuth[e]=0.;
            piece.second_cut[e].reset();piece.circular_cut[e].reset();
            piece.saddles[e].clear();piece.copes[e].clear();piece.tees[e].reset();
        }
        const auto width=.5*piece.settings.width();
        for(double side:{-width,width}){
            const auto azimuth=piece.cut_azimuth[e];
            const double v=side*std::cos(azimuth),d=side*std::sin(azimuth);
            const double reach=piece.rim_reach(e,v,d);
            if(!(reach>truss::tolerance_mm))infeasible_stock();
            piece.outline.push_back(dimension_add(piece.midpoint,dimension_add(
                dimension_add(dimension_scale(piece.transverse,v),dimension_scale(dimension_cross(piece.tangent,piece.transverse),d)),
                dimension_scale(piece.tangent,e?reach:-reach))));
        }
    }
    return piece;
}

inline RoutePlan divide_route(assembly::FrameDefinition input,std::span<const Member> members,
        const assembly::FrameDefinition* previous,const std::function<StockLimits(const Section&)>& limits,const Fittings& fittings={}){
    using namespace kernel;
    if(!input.route||members.size()!=input.positions.size())throw std::invalid_argument("Invalid route geometry");
    RoutePlan plan;
    plan.frame=std::move(input);
    auto& frame=plan.frame;
    auto& runs=frame.route->runs;
    runs=std::move(frame.positions);
    frame.positions.clear();
    std::map<std::string,const assembly::FramePosition*> old;
    if(previous)for(const auto& p:previous->positions)old.emplace(p.segment,&p);
    const auto seats=match_seats(members,fittings);
    std::vector<std::size_t> piece_sources;
    for(std::size_t i=0;i<runs.size();++i){
        const auto& run=runs[i];
        const auto& member=members[i];
        if(!run.master.empty()||member.manual)throw std::invalid_argument("Invalid route geometry");
        std::string span_id=run.occurrence;
        auto emit_piece=[&](Member piece,std::size_t ordinal,bool split){
            auto p=run;
            p.segment=span_id+"/"+std::to_string(ordinal);
            const auto found=old.find(p.segment);
            p.occurrence=found!=old.end()?found->second->occurrence:make_stable_id();
            if(found!=old.end())p.source_stamp=found->second->source_stamp;
            if(split){
                p.first=dimension_sub(piece.midpoint,dimension_scale(piece.tangent,piece.reach_mm[0]));
                p.last=dimension_add(piece.midpoint,dimension_scale(piece.tangent,piece.reach_mm[1]));
                p.first_point=span_id+"/station/"+std::to_string(ordinal);
                p.last_point=span_id+"/station/"+std::to_string(ordinal+1);
                p.corrections=piece.settings.correction_mm;
                p.profile_gap_mm=piece.settings.profile_gap_mm;
                p.reach=piece.reach_mm;p.slope=piece.slope;
            }
            if(frame.route->open_tees)piece_sources.push_back(i);
            piece.position.source=frame.positions.size();
            frame.positions.push_back(std::move(p));
            plan.pieces.push_back(std::move(piece));
        };
        if(member.spline||member.bend_radius_mm){emit_piece(member,0,false);continue;}
        auto divide_span=[&](const Member& span,bool trimmed){
            const auto sizes=stock_lengths(span.blank_mm(),limits(span.settings.section));
            if(sizes.size()==1){emit_piece(span,0,trimmed);return;}
            double start=-span.reach_mm[0];
            double station=start;
            for(auto point:span.outline)
                station=std::min(station,dimension_dot(dimension_sub(point,span.midpoint),span.tangent));
            for(std::size_t j=0;j<sizes.size();++j){
                station+=sizes[j];
                const bool last=j+1==sizes.size();
                const auto finish=last?span.reach_mm[1]:station;
                emit_piece(stock_piece(span,start,finish,j==0,last),j,true);
                start=finish;
            }
        };
        if(seats[i].empty()){divide_span(member,false);continue;}
        double start=-member.reach_mm[0];
        bool first=true;
        for(const auto& seat:seats[i]){
            if(seat.start){
                start=seat.station;first=false;
                span_id=run.occurrence+"/after/"+seat.fitting;
            }else divide_span(stock_piece(member,start,seat.station,first,false),true);
        }
        if(seats[i].back().start)divide_span(stock_piece(member,start,member.reach_mm[1],false,true),true);
    }
    if(frame.route->open_tees)plan_tee_openings(plan,piece_sources);
    return plan;
}
} // namespace zima::workspace::frame
