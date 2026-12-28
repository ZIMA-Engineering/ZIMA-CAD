#pragma once
#include <zima/workspace/routing.hpp>
#include <zima/workspace/pipe_flow.hpp>
#include <charconv>

namespace zima::workspace::pipe {
struct Model {
    Network net;
    std::vector<kernel::Vec3> points;
    std::vector<std::string> keys;
    struct Span {std::size_t run;double start_mm;double zeta,kv;};
    std::vector<Span> spans;
    std::vector<std::size_t> ends() const {
        std::vector<unsigned> degree(net.nodes.size());
        for(const auto& edge:net.edges){++degree[edge.a];++degree[edge.b];}
        std::vector<std::size_t> result;
        for(std::size_t i=0;i<degree.size();++i)if(degree[i]==1)result.push_back(i);
        return result;
    }
};
struct Resistance {double zeta{},kv{};};
using Characteristics=std::map<std::string,std::vector<Resistance>>;
template<class Document>
inline std::vector<Resistance> fitting_losses(const Document& doc){
    const auto inputs=relation_inputs(doc,{});
    const document::RelationProgram program(doc.relations);
    const auto outputs=program.without_missing_dimensions(inputs).evaluate(inputs,
        int(document::precision_value(doc.document_precision,"decimal_places",3)),false,
        doc.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.);
    const auto read=[&](const std::string& key)->std::optional<double>{
        const auto* v=outputs.contains(key)?&outputs.at(key):inputs.contains(key)?&inputs.at(key).value:nullptr;
        if(!v)return {};
        const auto* value=std::get_if<double>(&v->data);
        if(!value||!std::isfinite(*value)||*value<0.||v->units!=std::array<int,3>{})throw Error::Characteristic;
        return *value;
    };
    const auto ports=program.routing_ports();
    std::vector<Resistance> result(ports.size());
    const auto kv=read("FLOW_KV"),k=read("FLOW_ZETA");
    if(ports.size()==2&&(kv||k)){
        if((kv&&k)||(kv&&!*kv))throw Error::Characteristic;
        // A two-port coefficient uses the first declared port as its velocity section.
        result.front()={k.value_or(0.),kv.value_or(0.)};
    }else{
        if(kv||k)throw Error::Characteristic;
        for(std::size_t i=0;i<ports.size();++i){
            const auto leg=read("FLOW_ZETA_"+ports[i].name);
            if(!leg)throw Error::Characteristic;
            result[i].zeta=*leg;
        }
    }
    return result;
}
inline double tube_bore(const assembly::FramePosition& p){
    if(!frame::Section{p.section}.tube()||p.height_offset_mm!=0.)throw Error::Geometry;
    const auto dims=std::string_view(p.section).substr(p.section.find(' ')+1);
    const auto x=dims.find('x');
    if(x==dims.npos)throw Error::Geometry;
    const auto number=[](std::string_view s){
        double v=0;
        const auto end=s.data()+s.size();
        const auto [last,error]=std::from_chars(s.data(),end,v);
        if(error!=std::errc{}||last!=end||!(v>0.))throw Error::Geometry;
        return v;
    };
    const double d=number(dims.substr(0,x)),wall=number(dims.substr(x+1));
    if(!(d>2.*wall)||std::abs(p.width-d)>1.e-6||std::abs(p.height-d)>1.e-6)throw Error::Geometry;
    return (d-2.*wall)*.001;
}
inline Model route_model(const assembly::FrameDefinition& route,const frame::Fittings& fittings,
                         const Characteristics& losses,double roughness_mm){
    using namespace kernel;
    if(!route.route||route.unresolved||route.route->runs.empty())throw Error::Geometry;
    const auto& runs=route.route->runs;
    std::vector<frame::Line> lines;
    std::vector<frame::Member> spans;
    for(const auto& p:runs){
        const auto& arc=p.arc;
        lines.push_back({{{},route.id,p.sketch,p.segment},p.first,p.last,p.first_point,p.last_point,
                         {arc.center,arc.normal,arc.sweep},arc.normal});
        auto& m=spans.emplace_back();
        m.midpoint=dimension_scale(dimension_add(p.first,p.last),.5);
        m.tangent=frame::path_tangent(lines.back(),.5);
        m.endpoint_reach_mm=frame::path_length(lines.back())*.5;
        m.bend_radius_mm=arc.sweep!=0.?1.:0.;
    }
    const auto g=frame::prepare(lines,true);
    const auto seats=frame::match_seats(spans,fittings);
    Model model;
    std::map<std::string,std::size_t> indices;
    struct Stop {double t;std::string key;Vec3 point;Resistance loss{};};
    const auto node=[&](const Stop& s){
        const auto [it,inserted]=indices.emplace(s.key,indices.size());
        if(inserted){
            model.net.nodes.push_back({s.point.z*.001});
            model.points.push_back(s.point);
            model.keys.push_back(s.key);
        }
        return it->second;
    };
    // Use the unsplit design runs. A stock splice never adds a loss. Replace
    // the interval between a fitting's seats by a common hydraulic junction.
    for(std::size_t i=0;i<runs.size();++i){
        const auto& p=runs[i];const auto& m=spans[i];
        const double half=m.endpoint_reach_mm,d=tube_bore(p);
        std::vector<Stop> stops;
        for(auto index:g.stations[i]){
            const auto& n=g.nodes[index];
            double t=dimension_dot(m.tangent,dimension_sub(n.location,m.midpoint));
            std::string key="node/"+std::to_string(index);
            if(index==g.stations[i].front()||index==g.stations[i].back()){
                const bool first=index==g.stations[i].front();
                t=first?-half:half;
                if(n.sources.size()==1)key=p.occurrence+"/"+(first?p.first_point:p.last_point);
            }else if(p.arc.sweep!=0.)throw Error::Geometry;
            stops.push_back({t,key,n.location});
        }
        const auto add=[&](const Stop& from,const Stop& to){
            const auto length=(to.t-from.t)*.001;
            if(length<1.e-9)throw Error::Geometry;
            Edge edge{node(from),node(to),length,d,roughness_mm*.001,from.loss.zeta+to.loss.zeta};
            for(const auto loss:{from.loss,to.loss})if(loss.kv>0.){
                if(edge.kv==0.)edge.kv=loss.kv;
                else edge.kv=1./std::hypot(1./edge.kv,1./loss.kv);
            }
            model.net.edges.push_back(edge);model.spans.push_back({i,from.t+half,from.loss.zeta,from.loss.kv});
        };
        auto connect=[&](Stop start,Stop finish){
            for(const auto& point:stops)if(point.t>start.t+truss::tolerance_mm&&point.t<finish.t-truss::tolerance_mm){
                add(start,point);start=point;
            }
            add(start,finish);
        };
        std::optional<Stop> start=stops.front();
        for(const auto& s:seats[i]){
            const auto& point=fittings.at(s.fitting).at(s.port).point;
            Stop fitting{s.station,"fitting/"+s.fitting,point,losses.at(s.fitting).at(s.port)};
            if(s.start)start=fitting;
            else{
                if(!start)throw Error::Geometry;
                connect(*start,fitting);start.reset();
            }
        }
        if(start)connect(*start,stops.back());
    }
    return model;
}
inline Model route_model(const Workspace& live,const assembly::AssemblyDocument& doc,
                         const assembly::FrameDefinition& route,double roughness_mm){
    if(!route.route||route.unresolved||route.positions.empty())throw Error::Geometry;
    const auto order=doc.complete_history_order();
    std::set<std::string> active;
    for(std::size_t n=0;n<std::min(doc.history_cursor,order.size());++n)active.insert(order[n].id);
    for(const auto& p:route.positions){
        const auto* c=doc.find_occurrence(p.occurrence);
        if(!c||!active.contains(p.occurrence)||c->suppressed||!c->placement_valid)throw Error::Geometry;
    }
    Characteristics losses;
    // A three-piece joint needs one loss characteristic over both pipe seats.
    // Do not silently substitute uninterrupted pipe or count each ring separately.
    if(!route.route->flange_sets.empty())throw Error::Characteristic;
    // A manufactured elbow also needs an explicit loss characteristic.
    auto selected=route;
    for(const auto& e:route.route->elbows)selected.route->included.push_back(e.occurrence);
    const auto fittings=frame::fixed_fittings(live,doc,selected,[&](const auto& id,const auto& part){
        try{losses[id]=fitting_losses(part);}
        catch(...){throw Error::Characteristic;}
    });
    return route_model(route,fittings,losses,roughness_mm);
}
} // namespace zima::workspace::pipe
