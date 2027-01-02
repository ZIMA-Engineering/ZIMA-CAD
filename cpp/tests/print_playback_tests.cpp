#include <zima/cam/print_playback.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace zima::cam;
using namespace zima::cam::printing;
using Json = nlohmann::json;
constexpr Point bed{160,112,100}, initial{80,56,0};
constexpr double height = .25, width = .5;
void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}
void near(double a, double b, double error = 1.e-8) {
    check(std::abs(a-b) <= error, "Print quantity mismatch");
}
template<class F> void reject(F attempt) {
    try { attempt(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid print was accepted");
}

void contract() {
    const Point home{10,10,.25};
    std::vector<Layer> layers{
        {.25, {{{20,10,.25},Role::Wall,600,.5,1.25},
               {{20,20,.25},Role::Travel,1200},
               {{10,20,.25},Role::Interface,600,.5,1.0}}},
        {.50, {{{10,20,.50},Role::Travel,15},
               {{10,30,.50},Role::Bridge,300,.5,1.5}}}};
    const Timeline path(bed,home,layers);
    std::vector<RoadInstance> roads(path.road_count());
    path.write_instances(roads);
    check(roads.size()==3 && roads[1].x0==20 && roads[1].y0==20 && roads[1].dx==-10 && roads[1].dy==0 &&
          roads[1].role==static_cast<float>(Role::Interface) && roads[2].top==.5f && roads[2].height==.25f,
          "Invalid print instances");
    reject([&]{path.write_instances({});});
    const std::vector<Layer> edge{{.25,{{{151.00002,20,.25},Role::Wall,600,.5,.00000125}}}};
    const Timeline tiny(bed,{151.00001,20,.25},edge);
    std::vector<RoadInstance> strip(1);
    tiny.write_instances(strip);
    near(strip[0].dx,.00001,1.e-10);
    near(path.duration(),5.5);
    near(path.layer_start(0),0.);
    near(path.layer_start(1),2.5);
    check(path.at(-1.).tip == home && path.at(0.).move == 0,"Bad initial pose");
    const auto mid = path.at(.5);
    near(mid.tip.x,15.); near(mid.deposited.part_mm3,.625);
    const auto travel = path.at(1.25);
    check(path.at(0.).draw.count==0 && mid.draw.count==1 && mid.draw.last_fraction==.5 &&
          travel.draw.count==1 && travel.draw.last_fraction==1. &&
          path.at(1.5).draw.count==1 && path.at(5.5).draw.count==3,"Wrong GPU prefix");
    near(travel.tip.y,15.); near(travel.deposited.part_mm3,1.25);
    near(travel.deposited.support_mm3,0.);
    near(path.at(2.).deposited.support_mm3,.5);
    check(path.at(2.5).layer == 1 && path.at(2.5).fraction == 0.,"Ambiguous layer boundary");
    const auto finish = path.at(99.);
    const auto cut=path.through_layer(path.at(4.5).draw,0);
    check(cut.count==2 && cut.last_fraction==1. &&
          path.through_layer(mid.draw,0).last_fraction==.5 &&
          path.through_layer(path.at(4.5).draw,1).last_fraction==.5,
          "Section advanced the nozzle or truncated a completed road");
    auto travel_only=layers;
    travel_only.front().moves={{{10,20,.25},Role::Travel,1200}};
    const Timeline gap(bed,home,travel_only);
    std::vector<RoadInstance> after_gap(gap.road_count());
    gap.write_instances(after_gap);
    check(gap.through_layer(gap.at(gap.duration()).draw,0).count==0 &&
          after_gap.size()==1 && after_gap[0].height==.25f,"Empty slice changed the next layer height");
    near(finish.deposited.part_mm3,2.75); near(finish.deposited.support_mm3,1.);
    check(finish.move == 4 && finish.fraction == 1. && finish.tip == Point{10,30,.5},"Wrong end pose");
    near(path.at(.5).deposited.part_mm3,.625);
    near(zc_print_01_pose(finish.tip,56).plate_origin.y -
         zc_print_01_pose(home,56).plate_origin.y,-20.);
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    reject([&]{(void)path.at(nan);});
    reject([&]{Timeline invalid(bed,home,{});});
    reject([&]{Timeline invalid(bed,{-1,0,0},layers);});
    const auto invalid = [&](auto mutate) {
        auto copy = layers;
        mutate(copy);
        reject([&]{Timeline invalid(bed,home,copy);});
    };
    invalid([](auto& l){ l[1].top_mm = .25; });
    invalid([](auto& l){ l[0].moves.clear(); });
    invalid([](auto& l){ l[0].moves[0].feed_mm_min = 0.; });
    invalid([](auto& l){ l[0].moves[0].end.x = 159.9; }); // Width crosses the plate.
    invalid([](auto& l){ l[0].moves[1].end.z = 101.; });
    invalid([](auto& l){ l[0].moves[1].volume_mm3 = .01; });
    invalid([](auto& l){ l[0].moves[2].end.z = .26; });
    invalid([&](auto& l){ l[0].moves[0].volume_mm3 = nan; });
    invalid([&](auto& l){ l[0].moves[0].end = home; });
}

// Analytic bracket fixture. The explicit layer recipes exercise the player
// without requiring a slicer, printer Assembly or a connection to a device.
struct Bracket {
    Point cursor{initial};
    std::vector<Layer> layers;

    void go(double x, double y, Role role = Role::Travel) {
        auto& layer = layers.back();
        const Point end{x,y,layer.top_mm};
        if (cursor == end) return;
        const auto speed = role == Role::Travel ? 7200. : role == Role::Bridge ? 1200. : 2400.;
        const double w = role == Role::Travel ? 0. : width;
        layer.moves.push_back({end,role,speed,w,w * height * std::hypot(x-cursor.x,y-cursor.y)});
        cursor = end;
    }

    void box(double a, double b, double y, double t, Role role, bool dense, bool vertical) {
        const bool support = role == Role::Support || role == Role::Interface;
        const auto rim = support ? role : Role::Wall;
        const int walls = support ? 1 : 2;
        for (int j=0; j<walls; ++j) {
            const double d = (j+.5)*width;
            go(a+d,y+d); go(b-d,y+d,rim); go(b-d,t-d,rim);
            go(a+d,t-d,rim); go(a+d,y+d,rim);
        }
        const auto inset = width*walls;
        const double pitch = dense ? width : support ? 3. : 2.5;
        bool back = false;
        for (double s=(vertical?a:y)+inset+width/2.; s<(vertical?b:t)-inset; s+=pitch) {
            const auto low = (vertical?y:a)+inset, high = (vertical?t:b)-inset;
            const auto from = back ? high : low, to = back ? low : high;
            go(vertical?s:from, vertical?from:s);
            go(vertical?s:to, vertical?to:s,role);
            back = !back;
        }
    }

    explicit Bracket(bool flat, double length = 112.) {
        const double left = (bed.x-length)/2.;
        const double right = left + length;
        for (int i=1; i<=(flat?104:208); ++i) {
            layers.push_back({i*height,{}});
            go(cursor.x,cursor.y);
            const bool skin = i<=3 || i>(flat?101:205);
            if (flat) {
                for (double x : {left,left+46.}) box(x,x+24,30,70,Role::Fill,skin,i%2);
                box(left,right,70,82,Role::Fill,skin,i%2);
            } else if (i<=160) {
                for (double x : {left,left+46.}) box(x,x+24,43,69,Role::Fill,skin || i>157,i%2);
                // One empty layer above two dense contact layers.
                if (i<=159) box(left+71,right-1,44,68,i>=158?Role::Interface:Role::Support,i>=158,i%2);
            } else if (i == 161) {
                // The bridge spans only the 22 mm opening. Each line lands
                // on a post before the separately supported cantilever.
                for (double y=43.25; y<69.; y+=width) {
                    go(left+.25,y); go(left+24,y,Role::Fill);
                    go(left+46,y,Role::Bridge); go(right-.25,y,Role::Fill);
                }
            } else box(left,right,43,69,Role::Fill,skin || i<=163,i%2);
        }
    }
};

// Compact inspection output. Repeated layers share the same list of timed
// endpoints. Times and volumes come from the compiled trajectory.
Json recipes(const Timeline& path, std::size_t count) {
    Json rows=Json::array(), sequence=Json::array(), layer;
    double previous=0.;
    auto indexes = [&](const Json& value) {
        const auto it=std::find(rows.begin(),rows.end(),value);
        const auto id=std::distance(rows.begin(),it);
        if(it==rows.end()) rows.push_back(value);
        sequence.push_back(id);
    };
    for (const auto& step : path.segments()) {
        if (step.layer != sequence.size()) { indexes(layer); layer=Json::array(); }
        const auto& m=step.move;
        layer.push_back({static_cast<int>(m.role),m.end.x,m.end.y,
                         std::llround((step.end_seconds-previous)*1.e9),m.volume_mm3});
        previous=step.end_seconds;
    }
    indexes(layer);
    check(sequence.size()==count,"Incorrect layer index");
    return {{"steps",rows},{"layers",sequence},{"duration",path.duration()},
            {"part",path.at(previous).deposited.part_mm3},{"support",path.at(previous).deposited.support_mm3}};
}

void exercise(bool flat, Json* output) {
    const Bracket bracket(flat);
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    const Timeline path(bed,initial,bracket.layers);
    const auto ready=Clock::now();
    std::vector<RoadInstance> roads(path.road_count());
    path.write_instances(roads);
    const auto packed=Clock::now();
    const auto end=path.at(path.duration());
    check(end.deposited.part_mm3>0. && (flat == (end.deposited.support_mm3==0.)), "Support ledger");
    int bridges=0;
    double part=0., support=0., elapsed=0.;
    Point prev=initial;
    for (const auto& step : path.segments()) {
        const auto& m=step.move;
        const bool base = m.role==Role::Support || m.role==Role::Interface;
        if (base) check(!flat && m.end.x>=95 && m.end.z<=39.75,"Support outside contact footprint");
        if (m.role==Role::Bridge) {
            ++bridges; near(prev.x,48.); near(m.end.x,70.); near(m.end.z,40.25);
        }
        const auto dx=std::abs(m.end.x-prev.x),dy=std::abs(m.end.y-prev.y);
        if(m.role!=Role::Travel)(base?support:part)+=(dx+dy)*height*width;
        elapsed+=std::sqrt(dx*dx+dy*dy+std::pow(m.end.z-prev.z,2))*60./m.feed_mm_min;
        prev=m.end;
    }
    check(bridges==(flat?0:52),"Wrong bridge span count");
    near(end.deposited.part_mm3,part); near(end.deposited.support_mm3,support);
    near(path.duration(),elapsed,1.e-6);
    for(std::size_t i=0;i<bracket.layers.size();++i)
        check(path.at(path.layer_start(i)).layer==i,"Layer seek drift");
    const auto seek_start=Clock::now();
    for(int i=0;i<100000;++i) {
        const auto s=path.at(path.duration()*((i*7919)%100000)/100000.);
        const auto rig=zc_print_01_pose(s.tip,56.);
        if (s.draw.count && path.segments()[s.move].move.role!=Role::Travel && s.fraction>0.) {
            const auto& r=roads.at(s.draw.count-1);
            near(r.x0+r.dx*s.draw.last_fraction,s.tip.x);
            near(r.y0+r.dy*s.draw.last_fraction,s.tip.y);
            near(r.top,s.tip.z);
        }
        near(rig.tip.x-rig.plate_origin.x,s.tip.x);
        near(rig.tip.y-rig.plate_origin.y,s.tip.y);
        near(rig.tip.z-rig.plate_origin.z,s.tip.z);
    }
    const auto done=Clock::now();
    using Ms=std::chrono::duration<double,std::milli>;
    if (output) *output=recipes(path,bracket.layers.size());
    else std::cout<<(flat?"Flat":"Upright")<<" moves="<<path.segments().size()
        <<" build_ms="<<Ms(ready-start).count()<<" pack_ms="<<Ms(packed-ready).count()
        <<" instances="<<roads.size()<<" buffer_bytes="<<roads.size()*sizeof(RoadInstance)
        <<" seek_100k_ms="<<Ms(done-seek_start).count()
        <<" seconds="<<path.duration()<<" part_mm3="<<part<<" support_mm3="<<support<<'\n';
    const Bracket shorter(flat,102.);
    const Timeline edited(bed,initial,shorter.layers);
    check(edited.at(edited.duration()).deposited.part_mm3 < part,"Length edit missed the roof");
    near(path.at(path.duration()).deposited.part_mm3,part);
}
} // namespace

int main(int argc, char** argv) try {
    contract();
    const bool dump=argc==2 && std::string_view(argv[1])=="--fixture";
    Json result;
    exercise(false,dump?&result["standing"]:nullptr);
    exercise(true,dump?&result["flat"]:nullptr);
    if(dump)std::cout<<result.dump()<<'\n';
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
