#include <zima/cam/press_brake.hpp>
#include <algorithm>
#include <cmath>
#include <future>
#include <map>
#include <numbers>
#include <set>
#include <stdexcept>
#include <tuple>

namespace zima::cam::brake {
namespace {
constexpr double pi=std::numbers::pi;
bool positive(double x){return std::isfinite(x)&&x>0.;}
bool nonnegative(double x){return std::isfinite(x)&&x>=0.;}
void fraction(double x){
    if(!nonnegative(x)||x>1.)throw std::invalid_argument("Invalid bend fraction.");
}
double sinc(double a){
    return std::abs(a)<1.e-5?1.-a*a/6.:std::sin(a)/a;
}
void validate_setup(const Setup& s){
    if(s.punch.empty()||s.die.empty()||!positive(s.opening_mm)||!nonnegative(s.shoulder_mm)||
       !nonnegative(s.nose_mm)||!positive(s.lift_mm)||!nonnegative(s.die_length_mm))throw std::invalid_argument("Invalid press brake setup.");
}
}
double PunchLayout::span()const{
    double total=gap_mm;
    for(auto i:stock)total+=punch_stock.at(i).length_mm;
    return total;
}
bool PunchLayout::valid()const{
    if(stock.empty()||!nonnegative(gap_mm)||split>=stock.size()||(gap_mm>0.&&split==0))return false;
    std::array<bool,punch_stock.size()> used{};
    for(std::size_t n=0;n<stock.size();++n){
        const auto i=stock[n];
        if(i>=used.size()||used[i]||(i==0&&stock.size()!=1)||(i==1&&n!=0)||
           (i==used.size()-1&&n+1!=stock.size()))return false;
        used[i]=true;
    }
    return span()<=prototype_width_mm;
}
void PunchLayout::centre_gap(){
    split=0;
    if(stock.size()<2){gap_mm=0.;return;}
    const double length=span()-gap_mm;
    double left=0.,best=length;
    for(std::size_t i=1;i<stock.size();++i){
        left+=punch_stock.at(stock[i-1]).length_mm;
        const double delta=std::abs(2.*left-length);
        if(delta<best){split=i;best=delta;}
    }
}
PunchLayout suggest_punch(double width){
    // Each bit represents a real piece, including the two separate 25s.
    // Corners require explicit selection of handedness and relief.
    if(!positive(width)||width>prototype_width_mm)return {};
    if(width==508.)return {{0}};
    PunchLayout best;
    double covered=0.;
    for(unsigned mask=1;mask<(1u<<8);++mask){
        PunchLayout row;
        for(unsigned j=0;j<8;++j)if(mask&(1u<<j))row.stock.push_back(j+2);
        const auto length=row.span();
        if(length>width||length<covered||(length==covered&&row.stock.size()>=best.stock.size()))continue;
        if(length<width&&row.stock.size()<2)continue;
        row.gap_mm=width-length;
        row.centre_gap();
        best=std::move(row);covered=length;
    }
    return best;
}
double BackgaugeSpec::pitch(double width)const{
    const double limit=std::min({width-2.*end_margin-bar_width,max_pitch,beam_width-bar_width});
    return positive(width)&&positive(bar_width)&&nonnegative(end_margin)&&positive(min_pitch)&&
           positive(max_pitch)&&positive(beam_width)&&limit>=std::max(min_pitch,bar_width)?limit:0.;
}
std::array<GaugeBlock,3> Backgauge::blocks(double nose)const{
    const auto& s=spec;
    const double bottom=std::max(std::min(y,.1),y-.5*s.bar_height);
    const double back=nose+s.bar_length;
    const auto bar=[&](double z){
        return GaugeBlock{{nose,bottom,z-.5*s.bar_width},{back,bottom+s.bar_height,z+.5*s.bar_width}};
    };
    return {bar(-offset_z),bar(offset_z),GaugeBlock{{back,bottom,-.5*s.beam_width},
            {back+s.beam_depth,bottom+s.beam_height,.5*s.beam_width}}};
}
CyclePose prototype_cycle(double t){
    fraction(t);
    // The ram is fully up while the beam positions and the sheet enters.
    if(t<.12)return {Phase::Insert,0.,true};
    if(t<.32)return {Phase::Insert,(t-.12)/.20};
    if(t<.46)return {Phase::Approach,(t-.32)/.14};
    if(t<.64)return {Phase::Bend,(t-.46)/.18};
    if(t<.84)return {Phase::Retract,(t-.64)/.20};
    return {Phase::Withdraw,std::min(1.,(t-.84)/.16)};
}
double Backgauge::position(double t)const{
    const auto frame=prototype_cycle(t);
    if(frame.positioning)return std::lerp(park_x,x,t/.12);
    return position(frame.phase,frame.fraction);
}
double Backgauge::position(Phase phase,double t)const{
    fraction(t);
    if(phase==Phase::Retract)return std::lerp(x,park_x,std::min(1.,t/Withdrawal::shift_start));
    return phase==Phase::Withdraw?park_x:x;
}
Backgauge locate_backgauge(const Strip& part,const std::vector<double>& state,
                           const Operation& op,const Setup& setup,const BackgaugeSpec& spec){
    // Only the longitudinal section intersects the two finger tracks.
    if(part.four_wall_box){
        const auto section=box_section(part,state,op);
        auto stops=locate_backgauge(section.route,section.state,op,setup,spec);
        // During the stroke an upright transverse wing rotates with the base.
        double height=0.;
        for(auto i:{section.far_bend,section.near_bend}){
            const auto j=part.return_bend(i);
            if(state.at(i)>0.)height=std::max(height,part.bands[i].inside_mm+
                part.gauge_mm+part.bands[i+1].developed_mm+(j?part.bands[j].inside_mm:0.));
            else if(j&&state.at(j)>0.)height=std::max(height,part.bands[j].inside_mm+
                part.gauge_mm+part.bands[j+1].developed_mm);
        }
        stops.park_x+=height;
        return stops;
    }
    const auto p=stroke(part,state,op,setup,Phase::Approach,0.);
    if(!positive(spec.bar_length)||!positive(spec.bar_height)||!positive(spec.beam_height)||
       !positive(spec.beam_depth)||!positive(spec.park_margin)||!positive(spec.max_x))
        throw std::invalid_argument("Invalid backgauge dimensions.");
    Backgauge gauge{spec,0.,0.,.5*spec.pitch(part.width_mm),0.};
    const double half=.5*part.gauge_mm;
    double reach=part.gauge_mm;
    for(std::size_t i=0;i<part.bands.size();++i){
        const auto& row=p.stations[i];
        const auto& band=part.bands[i];
        reach+=std::max(band.developed_mm,(band.inside_mm+half)*std::abs(band.turn_rad));
        const auto inspect=[&](double u){
            const auto f=row.frame(u);
            for(double d:{-half,0.,half}){
                const auto q=f.at(0.,d);
                if(q.x>gauge.x+1.e-10||(std::abs(q.x-gauge.x)<=1.e-10&&
                    std::abs(q.y-half)<std::abs(gauge.y-half))){
                    gauge.x=q.x;gauge.y=q.y;
                }
            }
        };
        // Include both skins and both ends of inclined walls. A circular
        // skin can also have a supporting vertical tangent in its interior.
        inspect(0.);inspect(1.);
        if(row.turn!=0.){
            const auto lo=std::min(row.start.heading,row.start.heading+row.turn);
            const auto hi=lo+std::abs(row.turn);
            const auto a=.5*pi+pi*std::ceil((lo-.5*pi)/pi);
            if(a>lo&&a<hi)inspect((a-row.start.heading)/row.turn);
        }
    }
    gauge.park_x=std::max(reach,gauge.x)+spec.park_margin;
    return gauge;
}
std::size_t Strip::root_bend(std::size_t bend)const{
    return bend<9?bend:returns.at((bend-9)/2).parent;
}
std::size_t Strip::return_bend(std::size_t root)const{
    for(std::size_t j=0;j<returns.size();++j)if(returns[j].parent==root)return 9+2*j;
    return 0;
}
int Strip::forming_group(std::size_t bend)const{
    // Certify only lip-first plans. Form the plain walls before enclosing
    // them with the returned pair so no transverse lip lies over a punch.
    if(returns.empty()||bend>=9)return 0;
    return return_bend(bend)||return_bend((bend+4)%8)?2:1;
}
double Strip::base_span(std::size_t bend)const{
    if(!converted)return bands.front().developed_mm;
    return root_bend(bend)%4==1?converted->first_mm:converted->second_mm;
}
double Strip::punch_span(std::size_t bend)const{
    // One millimetre of axial relief at each end of a closed corner.
    if(converted&&bend>=9)return returns.at((bend-9)/2).span_mm;
    return converted?base_span(bend)-2.:width_mm;
}
double Placement::width(const Strip& strip,std::size_t n,double u)const{
    if(!strip.four_wall_box)return strip.width_mm;
    if(!n)return strip.base_span(active_bend);
    if(!strip.converted)return strip.width_mm;
    if(n>=9)return strip.returns.at((n-9)/2).span_mm;
    const auto bend=n%2?n:n-1;
    // The opposite bend is traversed from wall to base in the planar route.
    const double v=n%2?(bend==(active_bend+4)%8?1.-u:u):1.;
    return strip.base_span(bend)+2.*strip.converted->extension_mm*std::sin(.5*pi*v);
}
void Strip::validate()const {
    if(!positive(gauge_mm)||!positive(width_mm)||bands.size()<3||body_id.empty())
        throw std::invalid_argument("Invalid press brake strip.");
    std::set<std::string> seen;
    bool curved=false,has_bend=false;
    for(const auto& b:bands){
        if(b.id.empty()||!seen.insert(b.id).second||!positive(b.developed_mm)||!std::isfinite(b.turn_rad)||
           !nonnegative(b.inside_mm)||std::abs(b.turn_rad)>=pi)
            throw std::invalid_argument("Invalid brake band.");
        if(b.turn_rad!=0.){
            if(curved||&b==&bands.front()||&b==&bands.back()||!positive(b.inside_mm))
                throw std::invalid_argument("A bend needs two supporting walls.");
            const double rn=b.developed_mm/std::abs(b.turn_rad);
            if(rn<b.inside_mm-1.e-9||rn>b.inside_mm+gauge_mm+1.e-9)
                throw std::invalid_argument("The neutral layer is outside the sheet.");
            has_bend=true;
        }
        curved=b.turn_rad!=0.;
    }
    if(!four_wall_box&&!returns.empty())throw std::invalid_argument("Invalid box returns.");
    if(converted&&(!four_wall_box||!positive(punch_span(1))||!positive(punch_span(3))||
        !positive(converted->extension_mm)||converted->second_mm!=bands.front().developed_mm||
        std::max(converted->first_mm,converted->second_mm)!=width_mm))
        throw std::invalid_argument("Invalid converted box.");
    if(four_wall_box){
        if(bands.size()!=9+2*returns.size()||(!converted&&bands.front().developed_mm<=width_mm))
            throw std::invalid_argument("Invalid square box base.");
        if(!returns.empty()){
            if(!converted||returns.size()>2||(returns.size()==2&&returns[1].parent!=(returns[0].parent+4)%8))
                throw std::invalid_argument("Invalid box returns.");
            double reach=0.;
            for(std::size_t n=9;n<bands.size();n+=2){
                const auto root=root_bend(n);
                if(root>7||root%2==0||!positive(punch_span(n))||
                   punch_span(n)>base_span(root)+2.*converted->extension_mm+1.e-7||
                   std::abs(bands[n].turn_rad-pi*.5)>1.e-12||bands[n+1].turn_rad!=0.||
                   bands[root+1].developed_mm<=converted->extension_mm)
                    throw std::invalid_argument("Invalid box return.");
                reach+=bands[n].inside_mm+bands[n+1].developed_mm;
            }
            if(reach>=base_span((returns[0].parent+2)%8))throw std::invalid_argument("Invalid box returns.");
        }
        for(std::size_t n=1;n<9;n+=2)
            if(std::abs(bands[n].turn_rad-pi*.5)>1.e-12||
               (converted&&std::abs(converted->extension_mm-bands[n].inside_mm)>1.e-8))
                throw std::invalid_argument("Expected four right angle bends.");
    }
    if(!has_bend)throw std::invalid_argument("The strip has no bends.");
}
std::size_t Strip::index(const std::string& id)const{
    const auto found=std::ranges::find(bands,id,&Band::id);
    if(found==bands.end())throw std::invalid_argument("Missing brake band.");
    return static_cast<std::size_t>(found-bands.begin());
}
std::vector<double> Strip::fractions(bool formed)const{
    std::vector<double> result;
    result.reserve(bands.size());
    for(const auto& b:bands)result.push_back(formed&&b.turn_rad!=0.?1.:0.);
    return result;
}
kernel::Vec3 Frame::at(double along,double depth,double axial)const{
    const double s=std::sin(heading),c=std::cos(heading);
    return {origin.x+c*along-s*depth,origin.y+s*along+c*depth,origin.z+axial};
}
Frame Station::frame(double u)const{
    fraction(u);
    // Evaluate the circular displacement as a chord. The straight limit has
    // no singular radius or subtraction of nearly equal large coordinates.
    const double half=.5*u*turn;
    const auto d=mid_length*u*sinc(half);
    return {start.at(d*std::cos(half),d*std::sin(half)),start.heading+2.*half};
}
std::vector<Station> pose(const Strip& strip,const std::vector<double>& fractions){
    if(strip.four_wall_box||fractions.size()!=strip.bands.size())throw std::invalid_argument("Invalid bend state.");
    std::vector<Station> result;
    result.reserve(strip.bands.size());
    Frame f{};
    for(std::size_t i=0;i<fractions.size();++i){
        const auto& b=strip.bands[i];
        const double t=fractions[i];
        fraction(t);
        if(t!=0.&&b.turn_rad==0.)throw std::invalid_argument("Cannot turn a rigid wall.");
        // Rn(t) * |angle(t)| = allowance. The mid-surface maintains its
        // physical offset from this neutral fibre at every angle.
        const double mid=(1.-t)*b.developed_mm+
            t*std::abs(b.turn_rad)*(b.inside_mm+.5*strip.gauge_mm);
        result.push_back({f,mid,t*b.turn_rad});
        f=result.back().frame(1.);
    }
    return result;
}
kernel::Vec3 BandAxes::map(kernel::Vec3 p)const{
    return {origin.x+along.x*p.x+up.x*p.y+axis.x*p.z,
            origin.y+along.y*p.x+up.y*p.y+axis.y*p.z,
            origin.z+along.z*p.x+up.z*p.y+axis.z*p.z};
}
kernel::Vec3 Placement::point(std::size_t n,double u,double depth,double axial)const{
    const auto p=stations.at(n).frame(u).at(0.,depth,axial);
    return axes.empty()?p:axes.at(n).map(p);
}
BoxSection box_section(const Strip& part,const std::vector<double>& before,const Operation& step){
    part.validate();
    const auto i=part.index(step.bend);
    if(!part.four_wall_box||i%2!=1||before.size()!=part.bands.size()||before[i]!=0.)
        throw std::invalid_argument("Invalid box stroke.");
    for(std::size_t j=0;j<before.size();++j)
        if(before[j]!=0.&&(j%2!=1||before[j]!=1.))throw std::invalid_argument("Invalid box bend state.");
    const auto root=part.root_bend(i),opposite=(root+4)%8;
    BoxSection out;
    out.root=root;
    out.indices={opposite+1,opposite,0,root,root+1};
    if(const auto j=part.return_bend(opposite))out.indices.insert(out.indices.begin(),{j+1,j});
    if(const auto j=part.return_bend(root))out.indices.insert(out.indices.end(),{j,j+1});
    out.route.body_id=part.body_id;
    out.route.gauge_mm=part.gauge_mm;
    out.route.width_mm=part.punch_span(i);
    for(auto j:out.indices){
        out.route.bands.push_back(part.bands[j]);
        out.state.push_back(before[j]);
    }
    out.far_bend=(root+(step.reversed?2:6))%8;
    out.near_bend=(root+(step.reversed?6:2))%8;
    out.route.bands[out.route.index(part.bands.front().id)].developed_mm=part.base_span(out.far_bend);
    // Leave the entire blank clear of the tool end, even when the
    // transverse flap is still flat and projects by its full allowance.
    const auto& b=part.bands[out.far_bend];
    out.travel_mm=.5*(part.base_span(i)+out.route.width_mm)
        +std::max(b.developed_mm+part.bands[out.far_bend+1].developed_mm,b.inside_mm+part.gauge_mm)
        +.05*out.route.width_mm;
    if(const auto j=part.return_bend(out.far_bend))
        out.travel_mm+=part.bands[j].developed_mm+part.bands[j+1].developed_mm;
    return out;
}
namespace {
Placement box_stroke(const Strip& part,const std::vector<double>& before,const Operation& step,
                     const Setup& setup,Phase phase,double t){
    const auto section=box_section(part,before,step);
    const auto core=stroke(section.route,section.state,step,setup,phase,t);
    Placement p;
    p.punch_y=core.punch_y;p.shoulder_run=core.shoulder_run;p.supported=core.supported;
    p.active_bend=section.root;
    p.travel_mm=section.travel_mm+.5*std::max(0.,setup.die_length_mm-section.route.width_mm);
    p.stations.resize(part.bands.size());p.axes.resize(part.bands.size());
    const bool tilt=phase==Phase::Withdraw&&step.withdrawal.tilt_rad>0.;
    const double z=step.front.feed_mm>0.?0.:-p.travel_mm*(phase==Phase::Insert?1.-t:phase==Phase::Withdraw&&!tilt&&!step.withdrawal.shift_mm?t:0.);
    for(std::size_t j=0;j<section.indices.size();++j){
        auto& row=p.stations[section.indices[j]];
        row=core.stations[j];row.start.origin.z=z;
    }
    const auto mid=p.stations.front().frame(.5);
    const auto feed=step.reversed?-1.:1.;
    const double vx=-feed*std::sin(mid.heading),vy=feed*std::cos(mid.heading);
    for(auto n:{section.far_bend,section.near_bend}){
        const auto sign=n==section.far_bend?1.:-1.;
        const auto& b=part.bands[n];
        auto& axes=p.axes[n];
        axes.origin=mid.origin;axes.origin.z+=sign*.5*part.base_span(p.active_bend);
        axes.along={0.,0.,sign};axes.up={vx,vy,0.};axes.axis={-sign*vy,sign*vx,0.};
        p.axes[n+1]=axes;
        p.stations[n]={{},before[n]==0.?b.developed_mm:b.turn_rad*(b.inside_mm+.5*part.gauge_mm),
                       before[n]*b.turn_rad};
        p.stations[n+1]={p.stations[n].frame(1.),part.bands[n+1].developed_mm,0.};
        if(const auto j=part.return_bend(n)){
            const auto& lip=part.bands[j];
            p.axes[j]=p.axes[j+1]=axes;
            p.stations[j]={p.stations[n+1].frame(1.),before[j]==0.?lip.developed_mm:
                lip.turn_rad*(lip.inside_mm+.5*part.gauge_mm),before[j]*lip.turn_rad};
            p.stations[j+1]={p.stations[j].frame(1.),part.bands[j+1].developed_mm,0.};
        }
    }
    if(tilt){
        // Apply one rigid transform to every band frame, including the two
        // transverse sides. The ram remains at its actual retracted height.
        const auto& w=step.withdrawal;
        const auto pivot=p.stations[section.root].frame(.5).at(0.,part.bands[section.root].inside_mm+.5*part.gauge_mm);
        const auto dy=w.raise_mm*std::clamp(t*4.,0.,1.);
        const auto a=w.tilt_rad*std::clamp((t-.25)*4.,0.,1.);
        const auto dx=-w.pull_mm*std::clamp((t-.5)*2.,0.,1.);
        const auto rotate=[c=std::cos(a),s=std::sin(a)](kernel::Vec3 v){
            return kernel::Vec3{c*v.x+s*v.y,-s*v.x+c*v.y,v.z};
        };
        for(auto& row:p.axes){
            auto& o=row.origin;
            o=rotate({o.x-pivot.x,o.y-pivot.y,o.z});
            o.x+=pivot.x+dx;o.y+=pivot.y+dy;
            row.along=rotate(row.along);row.up=rotate(row.up);row.axis=rotate(row.axis);
        }
    }
    return p;
}
}
Placement stroke(const Strip& strip,const std::vector<double>& before,const Operation& step,
                 const Setup& setup,Phase phase,double t){
    fraction(t);validate_setup(setup);
    if(strip.four_wall_box)return box_stroke(strip,before,step,setup,phase,t);
    const auto i=strip.index(step.bend);
    const auto& bend=strip.bands[i];
    if(!i||i+1>=strip.bands.size()||bend.turn_rad==0.||before.size()!=strip.bands.size()||before[i]!=0.)
        throw std::invalid_argument("Invalid active bend.");
    auto state=before;
    state[i]=phase==Phase::Bend?t:(phase==Phase::Retract||phase==Phase::Withdraw?1.:0.);
    auto rows=pose(strip,state);
    const auto anchor=rows[i].frame(.5);
    const auto half=std::abs(rows[i].turn)*.5;
    const double c=std::cos(half),s=std::sin(half);
    // Separation between shoulder centres is the effective support span.
    // Contacts travel along both shoulders as the sheet rotates.
    const double d=.5*setup.opening_mm;
    const double lever=.5*rows[i].mid_length*sinc(half)+(.5*strip.gauge_mm+setup.shoulder_mm)*s;
    const double run=(d-lever)/c;
    const double drop=(d*s-lever*std::tan(.5*half))/c;
    const double y=.5*strip.gauge_mm-drop;
    const double sense=bend.turn_rad<0.?-1.:1.,feed=step.reversed?-1.:1.;
    const double ca=std::cos(anchor.heading),sa=std::sin(anchor.heading);
    for(auto& row:rows){
        const auto dx=row.start.origin.x-anchor.origin.x,dy=row.start.origin.y-anchor.origin.y;
        row.start.origin={feed*(dx*ca+dy*sa),y+sense*(dy*ca-dx*sa),0.};
        row.start.heading=(step.reversed?pi:0.)+sense*feed*(row.start.heading-anchor.heading);
        row.turn*=sense*feed;
    }
    const bool exchange=phase==Phase::Insert||phase==Phase::Withdraw;
    const double lift=phase==Phase::Bend?0.:setup.lift_mm*(exchange?1.:phase==Phase::Approach?1.-t:t);
    const auto& w=step.withdrawal;
    const auto& front=step.front;
    if(front.feed_mm>0.&&phase==Phase::Bend){
        // While the rear end is in contact, material can slide through
        // the tangent zones. Bound its outer skin by the seated rear
        // support plane rotated through the half angle. Transfer only
        // the excess along the tangent from the rear to the front flat.
        // The allowance and the sum of the two straight runs are constant.
        const double reach=front.stop_x-.5*bend.developed_mm;
        const double excess=.5*rows[i].mid_length*sinc(half)+.5*strip.gauge_mm*s+
                            reach*c-front.stop_x;
        const double slide=std::max(0.,excess)/c;
        if(slide>1.e-9&&t==1.)throw std::invalid_argument("Invalid press brake setup.");
        if(slide>0.){
            for(std::size_t n=0;n<rows.size();++n){
                if(n==i)continue;
                const auto back=(n>i)!=step.reversed;
                if(n+1==i)rows[n].mid_length+=back?-slide:slide;
                if(n==i+1){
                    rows[n].mid_length+=back?-slide:slide;
                    continue;
                }
                rows[n].start.origin.x-=slide*c;
                rows[n].start.origin.y+=back?-slide*s:slide*s;
            }
        }
    }
    if(w.shift_mm>0.&&(phase==Phase::Retract||phase==Phase::Withdraw)){
        const auto ramp=[&](double start,double end){
            return phase==Phase::Withdraw?1.:std::clamp((t-start)/(end-start),0.,1.);
        };
        const double dy=w.raise_mm*ramp(w.lift_start,w.shift_start);
        const double dx=w.shift_mm*ramp(w.shift_start,w.shift_end)-(phase==Phase::Withdraw?t*w.pull_mm:0.);
        for(auto& row:rows){row.start.origin.x+=dx;row.start.origin.y+=dy;}
    }else if(exchange&&front.feed_mm>0.){
        // A tilted box exit applies the transform once in box_stroke.
        if(phase==Phase::Insert||w.tilt_rad==0.){
            const auto dx=phase==Phase::Insert?(t-1.)*front.feed_mm:
                -front.pull_mm*std::max(0.,2.*t-1.);
            const auto dy=phase==Phase::Insert?0.:front.raise_mm*std::min(1.,2.*t);
            for(auto& row:rows){row.start.origin.x+=dx;row.start.origin.y+=dy;}
        }
    }else if(exchange)for(auto& row:rows)
        row.start.origin.z=-1.05*strip.width_mm*(phase==Phase::Insert?1.-t:t);
    const bool supported=setup.nose_mm<=bend.inside_mm+1.e-9&&run>=0.&&
        run<=std::min(rows[i-1].mid_length,rows[i+1].mid_length);
    return {std::move(rows),strip.gauge_mm-drop+lift,run,supported};
}


Plan solve(const Strip& strip,const Search& options,const Check& check){
    Plan best;
    if(!check||options.setups.empty()||!nonnegative(options.setup_cost)||!nonnegative(options.reverse_cost))return best;
    try{
        strip.validate();
        for(const auto& setup:options.setups)validate_setup(setup);
    }catch(const std::invalid_argument&){return best;}
    std::vector<std::size_t> bends;
    for(std::size_t i=0;i<strip.bands.size();++i)if(strip.bands[i].turn_rad!=0.)bends.push_back(i);
    if(!options.locked.empty()&&options.locked.size()!=bends.size())return best;
    std::set<std::string> fixed;
    for(const auto& lock:options.locked)if(lock){
        if(lock->setup>=options.setups.size()||!fixed.insert(lock->bend).second||
           std::ranges::none_of(bends,[&](auto i){return strip.bands[i].id==lock->bend;}))return best;
    }
    // The cache belongs to one solve with immutable geometry, tooling and
    // limits. Never share results across input revisions or scan directions.
    using Key=std::tuple<std::vector<double>,std::size_t,std::size_t,bool,bool>;
    std::map<Key,Trial> cache;
    bool unknown=false,timed_out=false;
    const auto record=[&](const Key& key,const Operation& op,Trial result){
        if(result.verdict==Verdict::Unknown)unknown=true;
        if(!best.obstruction&&result.verdict==Verdict::Blocked&&result.witness)
            best.obstruction=Obstruction{{op.bend,op.setup,op.reversed,result.withdrawal,result.front},
                std::get<0>(key),*result.witness};
        const auto clear=result.verdict==Verdict::Clear;
        cache.emplace(key,std::move(result));
        return clear;
    };
    const auto probe=[&](const std::vector<double>& state,std::size_t i,const Operation& op,bool forward){
        const Key key{state,i,op.setup,op.reversed,forward};
        if(const auto prior=cache.find(key);prior!=cache.end()){
            ++best.cache_hits;
            return prior->second.verdict==Verdict::Clear;
        }
        if(best.trials>=options.max_trials||std::chrono::steady_clock::now()>=options.deadline){
            timed_out=true;return false;
        }
        ++best.trials;
        return record(key,op,check(state,op,forward));
    };
    auto state=strip.fractions(true);
    std::vector<Operation> back;
    const auto search=[&](auto&& self,double cost)->void{
        if(timed_out||(!best.operations.empty()&&(options.first_valid||cost>=best.cost)))return;
        if(std::chrono::steady_clock::now()>=options.deadline){timed_out=true;return;}
        if(back.size()==bends.size()){
            auto first=strip.fractions(false);
            std::vector<Operation> verified(back.rbegin(),back.rend());
            // The input to each forward trial is fixed by the candidate
            // order. Keep the search, cache and witness selection serial.
            // Limit the number of simultaneous independent OCCT checks.
            const auto workers=std::clamp(options.forward_workers,1u,4u);
            for(std::size_t start=0;start<verified.size();start+=workers){
                const auto end=std::min(start+workers,verified.size());
                std::vector<std::pair<Key,std::future<Trial>>> jobs;
                for(auto n=start;n<end;++n){
                    const auto& op=verified[n];
                    const auto i=strip.index(op.bend);
                    const Key key{first,i,op.setup,op.reversed,true};
                    if(workers==1){
                        if(!probe(first,i,op,true))return;
                        const auto& result=cache.at(key);
                        verified[n].withdrawal=result.withdrawal;
                        verified[n].front=result.front;
                        first[i]=1.;
                        continue;
                    }
                    std::future<Trial> job;
                    if(cache.contains(key))++best.cache_hits;
                    else{
                        if(best.trials>=options.max_trials||std::chrono::steady_clock::now()>=options.deadline){
                            timed_out=true;return;
                        }
                        ++best.trials;
                        const auto policy=n+1==end?std::launch::deferred:std::launch::async;
                        job=std::async(policy,[&check,first,op]{return check(first,op,true);});
                    }
                    jobs.emplace_back(key,std::move(job));
                    first[i]=1.;
                }
                if(!jobs.empty()&&jobs.back().second.valid())jobs.back().second.wait();
                bool valid=true;
                for(std::size_t j=0;j<jobs.size();++j){
                    auto& [key,job]=jobs[j];
                    auto& op=verified[start+j];
                    if(job.valid())record(key,op,job.get());
                    const auto found=cache.find(key);
                    if(found==cache.end()||found->second.verdict!=Verdict::Clear){valid=false;continue;}
                    op.withdrawal=found->second.withdrawal;
                    op.front=found->second.front;
                }
                if(!valid)return;
            }
            best.cost=cost;
            best.operations=std::move(verified);
            return;
        }
        const auto pos=bends.size()-back.size()-1;
        const auto lock=options.locked.empty()?std::optional<Operation>{}:options.locked[pos];
        struct Candidate {std::size_t i;Operation op;double extra;};
        std::vector<Candidate> candidates;
        for(auto i:bends)if(state[i]!=0.){
            if(!strip.returns.empty()&&std::ranges::any_of(bends,[&](auto j){
                return state[j]!=0.&&strip.forming_group(j)>strip.forming_group(i);
            }))continue;
            const auto& id=strip.bands[i].id;
            if(lock?id!=lock->bend:fixed.contains(id))continue;
            for(std::size_t j=0;j<options.setups.size();++j)for(bool mirror:{false,true}){
                if(lock&&(j!=lock->setup||mirror!=lock->reversed))continue;
                if(strip.converted&&std::abs(options.setups[j].punch_length_mm-strip.punch_span(i))>1.e-7)continue;
                double extra=0.;
                if(!back.empty()){
                    if(j!=back.back().setup)extra+=options.setup_cost;
                    if(mirror!=back.back().reversed)extra+=options.reverse_cost;
                }
                candidates.push_back({i,{id,j,mirror},extra});
            }
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.extra<b.extra;});
        for(const auto& c:candidates){
            if(timed_out||(!best.operations.empty()&&(options.first_valid||cost+c.extra>=best.cost)))return;
            state[c.i]=0.;
            if(probe(state,c.i,c.op,false)){
                back.push_back(c.op);
                self(self,cost+c.extra);
                back.pop_back();
            }
            state[c.i]=1.;
        }
    };
    search(search,0.);
    if(!best.operations.empty()){
        best.status=(!timed_out&&!unknown&&!options.first_valid)?Status::Optimal:Status::Found;
        best.obstruction.reset();
    }else best.status=timed_out?Status::Timeout:(unknown||!strip.returns.empty())?Status::Unsupported:Status::Infeasible;
    return best;
}
}
