#include <zima/workspace/frame_layout.hpp>
#include <zima/workspace/frame_division.hpp>
#include <zima/workspace/pipe_route.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <source_location>
using namespace zima::workspace::frame;
using namespace zima::kernel;
namespace {
void check(bool valid,std::source_location at=std::source_location::current()){
    if(!valid)throw std::runtime_error("frame check failed at "+std::to_string(at.line()));
}
void near(double a,double b){if(!(std::abs(a-b)<1.e-7))throw std::runtime_error(std::to_string(a)+" vs "+std::to_string(b));}
Line segment(int i,Point a,Point b){return {{"","assembly","sketch"+std::to_string(i%2),std::to_string(i)},a,b,"a","b"};}
Settings shs{{"SHS40",40,40}};
Node& node(Layout& g,Joint kind){
    auto it=std::ranges::find(g.nodes,kind,&Node::kind);
    check(it!=g.nodes.end());return *it;
}
void spatial_route(){
    Settings tube{{"PT-EN10216-1 60.3x2.9",60.3,60.3}};
    const Point a{0,0,0},b{400,0,0},c{400,500,0};
    for(double deg:{-90.,-33.,48.,90.})for(int reverse=0;reverse<8;++reverse){
        const auto angle=deg*std::numbers::pi/180.;
        const Point out{std::cos(angle),0,std::sin(angle)};
        const auto d=dimension_add(c,dimension_scale(out,300.));
        std::array lines{segment(0,a,b),segment(1,b,c),segment(2,c,d)};
        for(int i=0;i<3;++i)if(reverse&(1<<i))std::swap(lines[i].a,lines[i].b);
        bool frame_rejected=false;
        try{prepare(lines);}catch(const std::invalid_argument&){frame_rejected=true;}
        check(frame_rejected);
        const auto g=prepare(lines,true);
        check(g.spatial&&!g.independent);
        const auto members=solve(g,tube);
        for(int i=0;i<3;++i){
            const auto& m=members[i];
            check(!m.manual);
            near(m.blank_mm(),path_length(lines[i])+(i==1?60.3:30.15));
            for(int e:{0,1}){
                const auto station=e?lines[i].b:lines[i].a;
                const auto normal=station==b?Point{1,1,0}:station==c?dimension_add(Point{0,1,0},out):m.tangent;
                for(int k=0;k<16;++k){
                    const double v=30.15*std::cos(k*std::numbers::pi/8.);
                    const double h=30.15*std::sin(k*std::numbers::pi/8.);
                    auto p=dimension_add(m.midpoint,dimension_scale(m.tangent,(e?1.:-1.)*m.rim_reach(e,v,h)));
                    p=dimension_add(p,dimension_scale(m.transverse,v));
                    p=dimension_add(p,dimension_scale(dimension_cross(m.tangent,m.transverse),h));
                    near(dimension_dot(dimension_sub(p,station),normal),0.);
                }
            }
        }
    }
}
void pipe_network(){
    using namespace zima;
    namespace flow=workspace::pipe;
    using B=flow::Boundary;
    const flow::Fluid water;
    flow::Network network{{{0,{B::Flow,.000001}},{0,{B::Pressure,0}}},{{0,1,10,.02,.00001}}};
    auto r=flow::solve(network,water);
    near(r.flow.at(0),.000001);
    const auto friction=128.*water.viscosity*10*.000001/(std::numbers::pi*std::pow(.02,4));
    near(r.total[0],friction);
    network.nodes[0].condition={B::Pressure,friction};
    near(flow::solve(network,water).flow[0]*1.e6,1.);
    network.nodes[1].condition={B::Atmosphere,0.};
    const auto free_exit=flow::solve(network,water);
    const auto speed=free_exit.flow[0]/network.edges[0].area();
    near(free_exit.total[1],.5*water.density*speed*speed);
    near(free_exit.total[0]-free_exit.total[1],flow::loss(network.edges[0],water,free_exit.flow[0]));
    network.nodes[1].condition={B::Pressure,0.};
    network.nodes[1].elevation=1.;
    network.nodes[0].condition={B::Pressure,9.80665*water.density};
    near(flow::solve(network,water).flow[0],0.);
    network.nodes[0].condition={B::Velocity,-.01};
    near(flow::solve(network,water).flow[0],-.01*network.edges[0].area());
    const auto rejects=[&](auto&& test,flow::Error reason){
        try{test();check(false);}catch(flow::Error e){check(e==reason);}
    };
    network.nodes[1].condition={B::Flow,0.};
    rejects([&]{flow::solve(network,water);},flow::Error::Boundary);
    near(flow::loss({0,1,0.,.02,0.,0.,3.6},water,.001),99820.);
    const flow::Fluid air{1.204,.0000181,true};
    network.nodes[1].condition={B::Pressure,0};
    network.nodes[0].condition={B::Pressure,10000.};
    rejects([&]{flow::solve(network,air);},flow::Error::AirRange);
    network.nodes[0].condition={B::Pressure,50.};
    check(flow::solve(network,air).flow[0]>0.);
    flow::Network parallel{{{0,{B::Pressure,18000}},{0,{}},{0,{B::Pressure,0}}},
        {{0,1,5.,.04,.00001},{0,1,5.,.04,.00001},{1,2,5.,.04,.00001}}};
    const auto loop=flow::solve(parallel,water);
    near(loop.flow[0],loop.flow[1]);near(loop.flow[0]*2.,loop.flow[2]);
    for(std::size_t i=0;i<parallel.edges.size();++i){
        const auto& e=parallel.edges[i];
        near(loop.total[e.a]-loop.total[e.b],flow::loss(e,water,loop.flow[i]));
    }
    assembly::FrameDefinition route;route.id="pipe";
    auto& runs=route.route.emplace().runs;
    for(const auto& l:{segment(1,{0,0,0},{1000,0,0}),segment(2,{500,0,0},{500,500,0})}){
        auto& p=runs.emplace_back();p.section="CHS-EN10219 42.4x2.5";p.width=p.height=42.4;
        p.occurrence=l.source.segment;p.segment=l.source.segment;p.sketch=l.source.sketch;
        p.first=l.a;p.last=l.b;p.first_point="a";p.last_point="b";
    }
    auto tee=flow::route_model(route,{},{},.01);
    check(tee.ends().size()==3&&tee.net.edges.size()==3);
    for(auto end:tee.ends())tee.net.nodes[end].condition={B::Pressure,tee.points[end].x==0.?1000.:0.};
    const auto t=flow::solve(tee.net,water);
    near(t.flow[0],2*t.flow[1]);near(t.flow[1],t.flow[2]);
    runs.pop_back();
    auto valve=flow::route_model(route,{{"v",{{{200,0,0},{-1,0,0}},{{300,0,0},{1,0,0}}}}},
        {{"v",{{4.,0.},{0.,0.}}}},.01);
    near(valve.net.edges[0].length,.2);near(valve.net.edges[1].length,.7);
    near(valve.net.edges[0].bore,.0374);
    valve.net.nodes.front().condition={B::Velocity,1.};
    valve.net.nodes.back().condition={B::Pressure,0.};
    const auto v=flow::solve(valve.net,water);
    near(v.total[0],flow::loss({0,1,.9,.0374,.00001},water,v.flow[0])+4.*water.density/2.);
    std::cout<<"1D pipe flow passed, tee in "<<t.iterations<<" iterations\n";
}
void routing(){
    using namespace zima;
    check(stock_lengths(13200,{500,6000})==std::vector<double>{6000,6000,1200});
    check(stock_lengths(12200,{500,6000})==std::vector<double>{6000,5700,500});
    check(stock_lengths(12000,{500,6000})==std::vector<double>{6000,6000});
    check(stock_lengths(20000,{5000,6000})==std::vector<double>{5000,5000,5000,5000});
    check(stock_lengths(12000+1.e-9,{500,6000}).size()==2);
    check(stock_lengths(12000,{})==std::vector<double>{12000});
    for(auto invalid:{StockLimits{5000,6000},StockLimits{0,0},StockLimits{-1,6},StockLimits{2,1}}){
        try{(void)stock_lengths(12200,invalid);check(false);}catch(const std::runtime_error& e){
            check(std::string_view(e.what())=="No feasible stock lengths.");
        }
    }
    auto stock=document::PartDocument::create_default();
    stock.relations="MIN_LENGTH = 250 * 2\nMAX_LENGTH = MIN_LENGTH * 12\n";
    auto limit=stock_limits(stock,shs.section,{});
    near(limit.minimum,500);near(limit.maximum,6000);
    auto doc=assembly::AssemblyDocument::create_default();
    auto curve=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Curve3D);
    curve.origin={7200,0,0};curve.rotation={90,0,0};curve.curve_rounding_enabled=true;
    for(Point p:{Point{0,0,0},Point{0,600,0},Point{300,600,0}}){
        auto child=document::create_owned_point(curve.id);child.origin=p;child.curve_radius=100.;
        curve.curve_points.push_back(child);
    }
    doc.constructions.push_back(curve);
    doc.insert_history_entry(assembly::AssemblyDocument::HistoryKind::Construction,curve.id);
    std::vector<SketchSource> sources;
    append_route_sources(sources,doc);
    check(sources.size()==1&&sources.front().lines.size()==3);
    auto lines=sources.front().lines;
    near(lines[0].a.x,7200);near(lines[0].b.z,500);
    near(path_length(lines[1]),std::numbers::pi*50.);
    near(dimension_dot(path_tangent(lines[1],0.),path_tangent(lines[0],1.)),1.);
    const auto rail=segment(0,{0,0,0},{12200,0,0});
    lines.insert(lines.begin(),rail);
    auto layout=prepare(lines);
    Draft draft({});
    draft.original.route.emplace();draft.defaults=shs;draft.selected={rail.source.sketch,curve.id};
    draft.restore(layout);draft.remember(layout);
    const auto members=solve(layout,shs,draft.edits);
    check(node(layout,Joint::Tee).through==0);
    near(members[1].span_mm(),480.);
    int errors=0;
    auto input=draft.definition(layout,members,errors);
    check(!errors);
    const auto divide=[&](const assembly::FrameDefinition* previous){
        return divide_route(input,members,previous,[](const Section&){return StockLimits{100.,6000.};});
    };
    auto plan=divide(nullptr);
    check(plan.pieces.size()==6&&plan.frame.route->runs.size()==4);
    near(plan.pieces[0].blank_mm(),6000);near(plan.pieces[2].blank_mm(),200);
    near(plan.pieces[4].bend_radius_mm,100.);
    check(divide(&plan.frame).frame==plan.frame);
    check(route_input(plan.frame)==input);
    const auto fitted=[&](const Fittings& fittings){
        return divide_route(input,members,nullptr,[](const Section&){return StockLimits{100.,6000.};},fittings);
    };
    Fittings valve{{"valve",{{{5900,0,0},{-1,0,0}},{{6300,0,0},{1,0,0}}}}};
    const auto around=fitted(valve);
    near(around.pieces[0].span_mm(),5900);near(around.pieces[1].span_mm(),5900);
    near(around.frame.positions[0].last.x,5900);near(around.frame.positions[1].first.x,6300);
    valve.at("valve")[0].point.y=.1;
    try{(void)fitted(valve);check(false);}catch(const std::runtime_error& e){
        check(std::string_view(e.what())=="Unmatched fitting ports.");
    }
    const auto tee=fitted({{"tee",{{{7100,0,0},{-1,0,0}},{{7300,0,0},{1,0,0}},{{7200,0,100},{0,0,1}}}}});
    near(tee.pieces[0].span_mm(),6000);near(tee.pieces[1].span_mm(),1100);
    near(tee.pieces[2].span_mm(),4900);near(tee.pieces[3].span_mm(),400);
    near(tee.frame.positions[3].first.z,100.);
    // The middle run is shorter than two R76 elbows, or even one.
    // Reversing the source changes the station signs, never the shortage.
    for(const double span:{60.,140.,152.,175.})for(bool flip:{false,true}){
        const Point a{},b{span,0,0};
        const auto shape=prepare(std::array{segment(0,a,{0,500,0}),segment(1,flip?b:a,flip?a:b),
                                           segment(2,b,{span,-500,0})});
        const auto legs=solve(shape,shs);
        Fittings pair{{"left",{{{0,76,0},{0,1,0}},{{76,0,0},{1,0,0}}}},
                      {"right",{{{span-76,0,0},{-1,0,0}},{{span,-76,0},{0,-1,0}}}}};
        if(flip)std::ranges::reverse(pair.at("left"));
        try{
            const auto cuts=match_seats(legs,pair);
            check(span>152.&&cuts[1].size()==2);
            near(cuts[1][1].station-cuts[1][0].station,23.);
        }catch(const FittingClearanceError& e){
            check(span<=152.&&e.position==1);near(e.shortage_mm,152.-span);
        }
    }
    const auto single=solve(prepare(std::array{rail}),shs);
    const auto capped=match_seats(single,{{"head",{{{12200,0,0},{-1,0,0}}}}});
    check(capped[0].size()==1&&!capped[0].front().start);
    try{(void)match_seats(single,{{"head",{{{7700,0,0},{-1,0,0}}}}});check(false);}
    catch(const std::runtime_error& e){check(std::string_view(e.what())=="Unmatched fitting ports.");}

}
void suppression(){
    const std::array lines{segment(0,{0,0,0},{400,0,0}),segment(1,{0,0,0},{0,300,0})};
    for(int extended:{-1,0,1})for(int off:{0,1}){
        auto g=prepare(lines);
        Draft draft({});
        draft.defaults=shs;draft.restore(g);
        auto& joint=node(g,Joint::Mitre);
        joint.gap_mm=1.5;
        if(extended>=0)joint.extended=extended;
        draft.remember(g);
        int errors=0;
        const auto initial=draft.definition(g,draft.solve_members(g),errors);
        const auto id=initial.positions[off].occurrence;
        Draft suppressed(initial);
        g=prepare(lines);
        suppressed.restore(g,{{id,Activity::Suppressed}});
        check(g.independent&&g.inactive.contains(off));
        const auto m=suppressed.solve_members(g);
        near(m[1-off].blank_mm(),off?400.:300.);
        near(m[1-off].slope[0],0.);
        suppressed.remember(g);
        const auto saved=suppressed.definition(g,m,errors);
        if(saved.positions[off]!=initial.positions[off]||saved.gaps!=initial.gaps){
            std::cerr<<"Corner "<<extended<<"/"<<off<<", gaps "<<saved.gaps.size()<<"/"<<initial.gaps.size()
                     <<", reach "<<saved.positions[off].reach[0]<<"/"<<initial.positions[off].reach[0]
                     <<", slope "<<saved.positions[off].slope[0]<<"/"<<initial.positions[off].slope[0]<<std::endl;
            check(false);
        }
        Draft restored(saved);
        g=prepare(lines);restored.restore(g);
        restored.remember(g);
        check(restored.definition(g,restored.solve_members(g),errors)==initial&&!errors);
    }
    // At a tee the branch must extend to the old rail axis, including its
    // authored end correction. Hiding a member does not participate here.
    const std::array tee{segment(0,{-200,0,0},{200,0,0}),segment(1,{0,0,0},{0,300,0})};
    auto g=prepare(tee);
    Draft d({});d.defaults=shs;d.restore(g);
    auto m=d.solve_members(g);
    near(m[1].blank_mm(),280.);
    d.edits[m[1].position]=shs;
    d.edits.at(m[1].position).correction_mm[0]=2.;
    d.remember(g);
    d.restore(g,{{d.cached.at(Draft::key(tee[0])).occurrence,Activity::Suppressed}});
    near(d.solve_members(g)[1].blank_mm(),302.);
}
void corners(){
    suppression();
    for(double angle:{.53,1.5707963267948966,2.4,-1.2,std::numbers::pi/12,std::numbers::pi/6,
                      5.*std::numbers::pi/12,std::numbers::pi/3})for(double w:{40.,65.})for(bool flip:{false,true}){
        const Point start{},a{600,0,0},b{600*std::cos(angle),600*std::sin(angle),0};
        auto g=prepare(std::array{segment(1,flip?a:start,flip?start:a),segment(2,start,b)});
        auto& n=node(g,Joint::Mitre);
        auto m=solve(g,shs);
        std::map<Position,Settings> settings{{m[1].position,{{"RHS",w,40}}}};
        m=solve(g,shs,settings);
        const auto i=flip?1:0;
        check(!m[0].manual&&!m[1].manual);
        near(m[0].midpoint.x,300);
        for(auto p:{m[0].outline[i],m[0].outline[3-i]}){
            near(std::abs(p.y),20);
            near(std::abs(-p.x*std::sin(angle)+p.y*std::cos(angle)),w*.5);
            check(std::min(std::hypot(p.x-m[1].outline[0].x,p.y-m[1].outline[0].y),
                           std::hypot(p.x-m[1].outline[3].x,p.y-m[1].outline[3].y))<1.e-7);
        }
        auto normal=dimension_unit(dimension_cross(g.normal,dimension_sub(m[0].outline[i],m[0].outline[3-i])));
        n.gap_mm=3;
        m=solve(g,shs,settings);
        for(auto p:{m[0].outline[i],m[0].outline[3-i]})for(auto q:{m[1].outline[0],m[1].outline[3]})
            near(std::abs(dimension_dot(dimension_sub(p,q),normal)),3.);
        set_mitre_gaps(n,m,settings,{.75,2.25});
        m=solve(g,shs,settings);
        const auto split=mitre_gaps(n,m);
        near(split[0],.75);near(split[1],2.25);
        for(auto p:{m[0].outline[i],m[0].outline[3-i]})
            near(std::abs(dimension_dot(dimension_sub(p,start),normal)),.75);
        for(auto p:{m[1].outline[0],m[1].outline[3]})
            near(std::abs(dimension_dot(dimension_sub(p,start),normal)),2.25);
        near(m[0].reach_mm[1-i],300.);near(m[1].reach_mm[1],300.);
        set_mitre_gaps(n,m,settings,{1.,1.});
        m=solve(g,shs,settings);
        near(m[0].settings.correction_mm[i],0.);near(m[1].settings.correction_mm[0],0.);
        check(can_extend(g,n));
        for(int extended:{0,1})for(bool turn:{false,true}){
            n.extended=extended;
            settings.at(m[1].position).quarter_turn=turn;
            auto butt=solve(g,shs,settings);
            for(int j:{0,1}){
                const int end=j?0:i;
                const double half=j?20.:(turn?40.:w)*.5;
                const double offset=j==extended?-half:half+n.gap_mm;
                check(!butt[j].manual&&butt[j].outline.size()==4);
                for(auto p:{butt[j].outline[end],butt[j].outline[3-end]}){
                    // Independent signed distances to the two authored axes.
                    const auto d=j?p.y:p.x*std::sin(angle)-p.y*std::cos(angle);
                    near(angle>0?d:-d,offset);
                }
                near(butt[j].reach_mm[end],300.-offset/std::abs(std::sin(angle)));
                near(butt[j].reach_mm[1-end],300.);
            }
        }
    }
}
void branches(){
    for(double sign:{1.,-1.}){
        auto g=prepare(std::array{segment(1,{-600,0,0},{600,0,0}),segment(2,{60,0,0},{250,400*sign,0})});
        node(g,Joint::Tee).gap_mm=2;
        auto m=solve(g,shs);
        check(m.size()==2);near(m[0].span_mm(),1200);
        near(m[1].outline[0].y,sign*22);near(m[1].outline[3].y,sign*22);
        const auto initial=m[1].reach_mm;
        m=solve(g,shs,{{m[1].position,{shs.section,{10,-3}}}});
        near(m[1].reach_mm[0],initial[0]+10);near(m[1].reach_mm[1],initial[1]-3);
    }
    auto g=prepare(std::array{segment(1,{-600,0,0},{600,0,0}),segment(2,{0,-400,0},{0,400,0})});
    check(solve(g,shs).size()==2);
    check(std::ranges::all_of(g.nodes,[](const auto& n){return n.kind==Joint::Free;}));
    for(bool reverse:{false,true}){
        auto h=prepare(std::array{segment(1,{-600,0,0},{600,0,0}),
            segment(2,reverse?Point{}:Point{0,-400,0},reverse?Point{0,-400,0}:Point{}),
            segment(3,{0,0,0},{0,400,0})});
        auto& n=node(h,Joint::Cross);
        check(n.through==0);n.gap_mm=2.;
        auto m=solve(h,shs);
        check(m.size()==3);
        for(const auto& part:m)near(part.span_mm(),part.position.source==0?1200.:378.);
        check(find_matches(m)[2]==1);
    }
    auto straight=prepare(std::array{segment(1,{-60,0,0},{}),segment(2,{},{60,0,0})});
    check(!can_extend(straight,node(straight,Joint::Mitre)));
    node(straight,Joint::Mitre).gap_mm=2.;
    auto m=solve(straight,shs);near(m[0].span_mm(),59.);near(m[1].span_mm(),59.);
}
void grouping(){
    auto g=prepare(std::array{segment(1,{0,0,0},{400,0,0}),segment(2,{0,300,0},{400,300,0}),
        segment(3,{0,0,0},{0,300,0}),segment(4,{400,0,0},{400,300,0})});
    auto m=solve(g,shs);
    near(m.front().blank_mm(),440);
    check(find_matches(m)==std::vector<std::size_t>{0,0,2,2});
    const auto old=m[1].position;
    m=solve(g,shs,{{old,{shs.section,{0,10}}}});
    check(find_matches(m)==std::vector<std::size_t>{0,1,2,2});
    check(!match(m[0],m[1]));
    m=solve(g,shs,{{old,{shs.section,{-200,0}}}});
    check(!m[1].manual);
    m=solve(g,shs,{{old,{shs.section,{-450,0}}}});
    check(m[1].manual);
    m=solve(g,shs);
    m[1].settings.section.stock="other";
    check(!match(m[0],m[1]));
    m[1].settings.section.stock="SHS40";
    m[1].slope[0]*=-1;
    check(!match(m[0],m[1]));
    g.nodes.front().gap_mm=-1;
    try{solve(g,shs);check(false);}catch(const std::invalid_argument&){}
    try{prepare(std::array{segment(1,{},{10,0,0}),segment(2,{0,10,1},{0,0,2}),segment(3,{},{0,10,0})});check(false);}
    catch(const std::invalid_argument&){}
    auto v=prepare(std::array{segment(1,{},{0,0,200}),segment(2,{},{0,200,0})});
    near(solve(v,shs)[0].blank_mm(),220);
}
void vee(){
    for(bool reverse:{false,true})for(bool flip:{false,true})for(double angle:{0.,15.,30.,90.}){
        Line rail=segment(1,{-800,0,0},{800,0,0});
        Line left=segment(2,{},{-240,900,0}),right=segment(3,{},{320,920,0});
        if(reverse){std::swap(left.a,left.b);std::swap(rail.a,rail.b);}
        const auto g=prepare(flip?std::array{right,left,rail}:std::array{rail,left,right});
        const auto& n=g.nodes[g.stations[1][reverse?1:0]];
        check(n.kind==Joint::Vee&&n.through==(flip?2:0));
        Settings a{{"RHS",60.,20.}};a.set_angle(angle);
        const auto m=solve(g,shs,{{solve(g,shs)[1].position,a}});
        near(m[*n.through].span_mm(),1600.);
        const auto u=dimension_unit(Point{-240,900,0}),v=dimension_unit(Point{320,920,0});
        const auto divider=dimension_unit(dimension_add(dimension_scale(u,40.),dimension_scale(v,a.width())));
        for(auto i:{1,flip?0:2}){
            const auto& p=m[i];
            check(!p.manual&&p.second_cut[i==1&&reverse]);
            bool contact=false,mitre=false;
            for(const auto& q:p.outline){
                const auto d=dimension_cross(divider,q).z*(i==1?1.:-1.);
                check(q.y>=20.-1.e-7&&d>=-1.e-7);
                contact|=std::abs(q.y-20.)<1.e-7;mitre|=std::abs(d)<1.e-7;
            }
            check(contact&&mitre);
        }
    }
}
void brace(){
    auto straight=prepare(std::array{segment(1,{},{100,0,0})});
    const auto position=solve(straight,shs).front().position;
    check(solve(straight,shs,{{position,{shs.section,{-55,0}}}}).front().manual);
    auto layout=prepare(std::array{segment(1,{0,-100,0},{0,100,0}),
        segment(2,{-60,-100,0},{140,100,0}),segment(3,{0,0,0},{40,0,0})});
    // Both supports also cross each other. Leave that independent crossing open.
    const auto m=solve(layout,shs).at(2);
    check(!m.manual&&m.outline.size()==3);
    for(auto p:m.outline){
        check(p.x>=20.-1.e-7&&p.y<=20.+1.e-7&&p.x-p.y<=40.-20.*std::sqrt(2.)+1.e-7);
    }
    near(m.blank_mm(),40.-20.*std::sqrt(2.));
}
void junctions(){
    // Three separate straight pieces meeting in a T keep their identities.
    for(int reverse=0;reverse<8;++reverse){
        std::array bars{segment(0,{}, {-500,0,0}),segment(1,{}, {500,0,0}),segment(2,{}, {0,500,0})};
        for(int j=0;j<3;++j)if(reverse&(1<<j))std::swap(bars[j].a,bars[j].b);
        auto g=prepare(bars);
        check(node(g,Joint::Radial).sources.size()==3);
        auto m=solve(g,shs);
        check(m.size()==3);
        for(const auto& part:m)check(!part.manual);
    }
    for(int reverse=0;reverse<16;++reverse){
        const Point top{0,1000,0};
        std::array bars{segment(0,{2000,-1000,0},{-2000,-1000,0}),segment(1,top,{}),
                        segment(2,top,{-1500,0,0}),segment(3,top,{1500,0,0})};
        bars[0].arc={{0,-1000,0},{0,0,1},std::numbers::pi};
        for(int j=0;j<4;++j)if(reverse&(1<<j))std::swap(bars[j].a,bars[j].b);
        if(reverse&1)bars[0].arc.sweep*=-1.;
        auto g=prepare(bars);
        auto& crown=node(g,Joint::Tee);
        check(crown.through==0&&crown.crown_post==1);
        for(double gap:{0.,1.5}){
            crown.gap_mm=gap;
            const auto m=solve(g,shs);
            for(int j=1;j<=3;++j){
                const int end=bool(reverse&(1<<j));
                check(!m[j].manual&&m[j].circular_cut[end]&&bool(m[j].second_cut[end])==(j!=1));
                for(double y=-20.;y<=20.;y+=.5){
                    const auto p=dimension_add(dimension_add(m[j].midpoint,dimension_scale(m[j].transverse,y)),
                        dimension_scale(m[j].tangent,(end?1.:-1.)*m[j].rim_reach(end,y,0.)));
                    const auto arch=1980.-gap-std::hypot(p.x,p.y+1000.);
                    const auto post=j==1?100.:std::abs(p.x)-20.-gap;
                    near(std::min(arch,post),0.);
                }
            }
        }
    }
    for(double angle:{.96,1.5707963267948966,2.1})for(bool flip:{false,true})for(bool short_tip:{false,true}){
        const auto ray=[](double a){return Point{800*std::cos(a),800*std::sin(a),0};};
        const auto inside=ray(angle*(short_tip?.15:.5));
        auto g=prepare(std::array{segment(0,flip?inside:Point{},flip?Point{}:inside),
            segment(1,{},ray(0)),segment(2,ray(angle),{})});
        auto& n=node(g,Joint::Mitre);
        check(n.brace==0&&n.sources.back()==0);
        n.brace_gap_mm=1.5;
        const auto ends=g.stations[0];
        const std::map<Position,Settings> settings{{{0,ends.front(),ends.back()},{{"RHS",20.,40.}}}};
        auto members=solve(g,shs,settings);
        const auto& brace=members[0];
        check(!brace.manual&&brace.second_cut[flip].has_value()!=short_tip);
        for(auto p:brace.outline){
            check(p.y>=21.5-1.e-7&&p.x*std::sin(angle)-p.y*std::cos(angle)>=21.5-1.e-7);
        }
        if(!short_tip){
            const auto tip=Point{21.5/std::tan(angle*.5),21.5,0};
            check(std::ranges::any_of(brace.outline,[&](Point p){return std::hypot(p.x-tip.x,p.y-tip.y)<1.e-7;}));
        }
        n.extended=1;
        const auto changed=solve(g,shs,settings);
        check(changed[0].outline==brace.outline&&changed[1].slope!=members[1].slope);
    }
    for(bool reverse:{false,true}){
        const std::array angles{2.1,4.0,0.};
        std::vector<Line> lines;
        for(double a:angles){
            Point p{500*std::cos(a),500*std::sin(a),0};
            lines.push_back(segment(int(lines.size()),reverse?p:Point{},reverse?Point{}:p));
        }
        auto g=prepare(lines);
        auto& n=node(g,Joint::Radial);
        for(double gap:{0.,2.}){
            n.gap_mm=gap;
            const auto result=solve(g,shs);
            for(int i=0;i<3;++i){
                const auto& m=result[i];
                check(!m.manual&&m.second_cut[reverse]);
                for(int j=0;j<3;++j)if(i!=j){
                    const double x=std::cos(angles[i])-std::cos(angles[j]),y=std::sin(angles[i])-std::sin(angles[j]);
                    int contacts=0;
                    for(auto p:m.outline){
                        double distance=(x*p.x+y*p.y)/std::hypot(x,y);
                        check(distance>=gap*.5-1.e-7);
                        if(std::abs(distance-gap*.5)<1.e-7)++contacts;
                    }
                    check(contacts==2);
                }
            }
        }
    }
    std::vector<Line> posts;
    for(double x:{0.,600.})for(double y:{0.,400.})posts.push_back(segment(int(posts.size()),{x,y,10},{x,y,1010}));
    auto g=prepare(posts);
    check(g.spatial&&g.independent);
    const auto members=solve(g,shs);
    auto adjusted=solve(g,shs,{{members[1].position,{shs.section,{10.,-5.},true}}});
    for(int i=0;i<4;++i){
        const auto& m=adjusted[i];
        near(m.midpoint.x,posts[i].a.x);near(m.midpoint.y,posts[i].a.y);
        near(m.midpoint.z-m.reach_mm[0],i==1?0.:10.);
        near(m.midpoint.z+m.reach_mm[1],i==1?1005.:1010.);
        check(m.slope[0]==0&&m.slope[1]==0&&!m.manual);
    }
}
void heights(){
    // A tilted roof, a tall outer rail and a smaller transverse beam.
    const Point normal{0.,-.6,.8};
    for(bool reverse:{false,true}){
        auto rail=segment(1,{-400,0,0},{400,0,0});
        auto brace=segment(2,{0,0,0},{0,400,300});
        if(reverse)std::swap(brace.a,brace.b);
        rail.sketch_normal=brace.sketch_normal=normal;
        const auto g=prepare(std::array{rail,brace});
        const auto base=solve(g,shs);
        const auto key=base[1].position;
        const Settings outer{{"SHS80",80,80}};
        const auto flat=solve(g,outer,{{key,shs}});
        for(double dz:{20.,-20.,0.}){
            auto raised=shs;raised.height_offset_mm=dz;
            const auto result=solve(g,outer,{{key,raised}});
            check(result[1].reach_mm==flat[1].reach_mm&&result[1].slope==flat[1].slope);
            check(result[0].outline==flat[0].outline&&match(flat[1],result[1]).has_value());
            near(result[1].blank_mm(),460.);
            for(std::size_t j=0;j<result[1].outline.size();++j){
                const auto p=result[1].outline[j];
                const auto d=dimension_sub(p,flat[1].outline[j]);
                near(d.x,0.);near(d.y,-.6*dz);near(d.z,.8*dz);
                if(dz==20.)near(dimension_dot(p,normal)+20.,40.);
            }
        }
    }
}
void circular_members(){
    constexpr double pi=std::numbers::pi;
    for(double sweep:{pi*.5,-pi*.5,pi*1.5,-pi*1.5}){
        auto arc=segment(1,{300,0,0},{300*std::cos(sweep),300*std::sin(sweep),0});
        arc.arc={{},{0,0,1},sweep};arc.sketch_normal={0,0,1};
        Settings settings{{"RHS",60,40},{-8.,12.},false,15.};
        const auto g=prepare(std::array{arc});
        const auto m=solve(g,settings).front();
        near(m.bend_radius_mm,300);
        near(m.blank_mm(),300*std::abs(sweep)+4.);
        near(m.midpoint.x,300*std::cos(.5*sweep));
        near(m.midpoint.y,300*std::sin(.5*sweep));near(m.midpoint.z,15.);
        near(m.tangent.x,-std::sin(.5*sweep)*std::copysign(1.,sweep));
        near(m.tangent.y,std::cos(.5*sweep)*std::copysign(1.,sweep));
        check(!m.manual&&m.outline.size()>4&&match(m,m).has_value());
        const auto n=m.outline.size()/2;
        for(std::size_t i=0;i<2*n;++i){
            const auto v=m.outline[i];
            near(std::hypot(v.x,v.y),i<n?330.:270.);near(v.z,15.);
        }
        const auto start=std::copysign(8./300,sweep),end=sweep+std::copysign(12./300,sweep);
        near(m.outline[0].x,330*std::cos(start));near(m.outline[0].y,330*std::sin(start));
        near(m.outline[n-1].x,330*std::cos(end));near(m.outline[n-1].y,330*std::sin(end));
        settings.quarter_turn=true;
        const auto rolled=solve(g,settings).front();
        near(std::hypot(rolled.outline[0].x,rolled.outline[0].y),320.);
        check(!match(m,rolled));
        auto straight=m;straight.bend_radius_mm=0.;check(!match(m,straight));
        settings.correction_mm[1]=2000.;check(solve(g,settings).front().manual);
    }
    auto arc=segment(1,{300,0,0},{-300,0,0});
    arc.arc={{},{0,0,1},pi};
    auto uprights=prepare(std::array{segment(2,{300,-400,0},arc.a),arc,segment(3,arc.b,{-300,-400,0})});
    auto& joint=node(uprights,Joint::Mitre);
    check(!can_extend(uprights,joint));
    joint.gap_mm=4.;
    const auto parts=solve(uprights,shs);
    for(const auto& part:parts)check(!part.manual);
    near(parts[1].blank_mm(),300*pi-2.);
    near(parts[0].blank_mm(),398.);
    auto second=segment(2,arc.b,arc.a);second.arc=arc.arc;
    auto ring=prepare(std::array{arc,second});
    check(ring.nodes.size()==2);
    ring.nodes[1].gap_mm=6.;
    const auto halves=solve(ring,shs);
    near(halves[0].reach_mm[1],150*pi-3.);
    near(halves[1].reach_mm[0],150*pi-3.);
    near(mitre_gaps(ring.nodes[1],halves)[0],3.);
    check(!solve(prepare(std::array{arc}),shs).front().manual);
    check(solve(prepare(std::array{arc}),Settings{{"oversize",610,40}}).front().manual);
    auto angle=prepare(std::array{arc,segment(2,arc.a,{450,0,0})});
    const auto radial=solve(angle,shs);
    check(!radial.front().manual&&radial.back().circular_cut[0].has_value());
}
void division(){
    using namespace zima;
    auto stock=document::PartDocument::create_default();
    stock.relations="input(L, length)\nrequire(L >= 1 and L <= 4800 and on_step(L, 1))";
    const auto custom=frame_stock_limits(stock,shs.section);
    near(custom.minimum,1.);near(custom.maximum,4800.);
    for(const bool equal:{false,true}){
        check(stock_lengths(13200,{1,6000},1.e-7,equal)==(equal?std::vector<double>{4400,4400,4400}:
            std::vector<double>{6000,6000,1200}));
        for(double sweep:{-4.9,-1.7,1.7,4.9}){
            const auto r=4000.;
            auto arc=segment(0,{r,0.,0.},{r*std::cos(sweep),r*std::sin(sweep),0.});
            arc.arc={{},{0.,0.,1.},sweep};
            auto layout=prepare(std::array{arc});
            Draft draft({});
            draft.defaults=shs;draft.selected={"sketch0"};
            draft.restore(layout);draft.remember(layout);
            auto members=solve(layout,shs);
            int errors=0;
            auto input=draft.definition(layout,members,errors);
            input.division.emplace().equal=equal;
            auto plan=divide_frame(input,members,nullptr,[](const auto&){return StockLimits{1.,6000.};});
            double sum=0.;
            check(plan.pieces.size()==std::size_t(std::ceil(std::abs(sweep)*r/6000.)));
            for(const auto& part:plan.pieces){
                const double size=part.blank_mm();
                near(size,equal?std::abs(sweep)*r/plan.pieces.size():std::min(6000.,std::abs(sweep)*r-sum));
                const auto angle=std::copysign((sum+size*.5)/r,sweep);
                near(part.midpoint.x,r*std::cos(angle));near(part.midpoint.y,r*std::sin(angle));
                near(part.tangent.x,-std::copysign(1.,sweep)*std::sin(angle));
                near(part.tangent.y,std::copysign(1.,sweep)*std::cos(angle));
                for(int end:{0,1}){
                    const auto p=stock_axis_point(part,end?part.reach_mm[1]:-part.reach_mm[0]);
                    const auto a=std::copysign((sum+end*size)/r,sweep);
                    near(p.x,r*std::cos(a));near(p.y,r*std::sin(a));
                }
                sum+=size;
            }
            near(sum,r*std::abs(sweep));
        }
    }
}
void curved_corners(){
    for(double angle:{-.45,.2,.6})for(bool outside:{false,true})
    for(bool reverse:{false,true})for(bool swap:{false,true}){
        auto arc=segment(1,{500,0,0},{0,500,0});
        arc.arc={{},{0,0,1},std::numbers::pi/2};
        auto post=segment(2,arc.a,{500.+(outside?1.:-1.)*280.*std::cos(angle),280.*std::sin(angle),0});
        if(reverse){
            std::swap(arc.a,arc.b);arc.arc.sweep*=-1.;
            std::swap(post.a,post.b);
        }
        auto g=prepare(swap?std::array{post,arc}:std::array{arc,post});
        auto& n=node(g,Joint::Tee);
        check(n.corner_arc==unsigned(swap)&&n.through==n.corner_arc);
        const auto initial=solve(g,shs);
        check(initial[!swap].circular_cut[reverse].has_value());
        n.set_arc_mitre(true);
        Settings rhs{{"RHS",60,20}};rhs.set_angle(17.);
        std::map<Position,Settings> edits{{initial[swap].position,rhs}};
        auto m=solve(g,shs,edits);
        check(!m[0].manual&&!m[1].manual&&m[swap].arc_mitre[reverse]);
        const auto ends=[&](const Member& member){
            const auto& p=member.outline;
            const auto i=reverse?p.size()/2-1:0;
            return std::array{p[i],p[p.size()-1-i]};
        };
        const auto ends_arc=ends(m[swap]),ends_post=ends(m[!swap]);
        const auto norm=[](Point p){return std::hypot(p.x,p.y,p.z);};
        for(auto p:ends_arc){
            near(std::abs(norm(p)-500.),rhs.width()*.5);
            near(std::min(norm(dimension_sub(p,ends_post[0])),norm(dimension_sub(p,ends_post[1]))),0.);
        }
        // Divide the bent member at its midpoint and compare the two
        // physical corners of the retained cut with the unsplit solution.
        const auto& original=m[swap];
        const auto split=arc_stock_piece(original,reverse?0.:-original.reach_mm[0],
            reverse?original.reach_mm[1]:0.,!reverse,reverse);
        check(split.arc_mitre[reverse]&&!split.arc_mitre[!reverse]);
        for(double y:{-.5*rhs.width(),.5*rhs.width()}){
            const auto a=(reverse?1.:-1.)*split.arc_reach(reverse,y)/500.;
            const auto p=dimension_scale(dimension_sub(dimension_scale(split.tangent,std::sin(a)),
                dimension_scale(split.transverse,std::cos(a))),500.-y);
            near(std::min(norm(dimension_sub(p,ends_arc[0])),norm(dimension_sub(p,ends_arc[1]))),0.);
        }
        const auto normal=dimension_unit(dimension_cross(g.normal,dimension_sub(ends_arc[1],ends_arc[0])));
        set_mitre_gaps(n,m,edits,{.75,2.25});
        m=solve(g,shs,edits);
        for(int i:{0,1})for(auto p:ends(m[i]))
            near(std::abs(dimension_dot(dimension_sub(p,ends_arc[0]),normal)),i?2.25:.75);
        n.set_arc_mitre(false);
        check(solve(g,shs)[!swap].circular_cut[reverse].has_value());
    }
}
void many(){
    std::vector<Line> lines;
    for(int i=0;i<1000;++i)lines.push_back(segment(i,{0.,i*60.,0},{i%2?450.:620.,i*60.,0}));
    const auto start=std::chrono::steady_clock::now();
    auto parts=solve(prepare(lines),shs);
    auto result=find_matches(parts);
    auto end=std::chrono::steady_clock::now();
    for(std::size_t i=0;i<1000;++i)check(result.at(i)==i%2);
    std::cout<<"1000 positions to 2 masters in "<<std::chrono::duration<double,std::milli>(end-start).count()<<" ms\n";
}
}
int main(){try{spatial_route();pipe_network();routing();corners();branches();grouping();vee();brace();junctions();heights();circular_members();division();curved_corners();many();}catch(zima::workspace::pipe::Error e){std::cerr<<"Pipe error "<<int(e);return 1;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
