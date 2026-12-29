#include <zima/cam/press_brake.hpp>
#include <algorithm>
#include <cmath>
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
       !nonnegative(s.nose_mm)||!positive(s.lift_mm))throw std::invalid_argument("Invalid press brake setup.");
}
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
    if(fractions.size()!=strip.bands.size())throw std::invalid_argument("Invalid bend state.");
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
Placement stroke(const Strip& strip,const std::vector<double>& before,const Operation& step,
                 const Setup& setup,Phase phase,double t){
    fraction(t);validate_setup(setup);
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
    const bool axial=phase==Phase::Insert||phase==Phase::Withdraw;
    const double lift=phase==Phase::Bend?0.:setup.lift_mm*(axial?1.:phase==Phase::Approach?1.-t:t);
    if(axial)for(auto& row:rows)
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
        auto result=check(state,op,forward);
        if(result.verdict==Verdict::Unknown)unknown=true;
        if(!best.obstruction&&result.verdict==Verdict::Blocked&&result.witness)
            best.obstruction=Obstruction{op,state,*result.witness};
        const auto clear=result.verdict==Verdict::Clear;
        cache.emplace(key,std::move(result));
        return clear;
    };
    auto state=strip.fractions(true);
    std::vector<Operation> back;
    const auto search=[&](auto&& self,double cost)->void{
        if(timed_out||(!best.operations.empty()&&(options.first_valid||cost>=best.cost)))return;
        if(std::chrono::steady_clock::now()>=options.deadline){timed_out=true;return;}
        if(back.size()==bends.size()){
            auto first=strip.fractions(false);
            for(auto it=back.rbegin();it!=back.rend();++it){
                const auto i=strip.index(it->bend);
                if(!probe(first,i,*it,true))return;
                first[i]=1.;
            }
            best.cost=cost;
            best.operations.assign(back.rbegin(),back.rend());
            return;
        }
        const auto pos=bends.size()-back.size()-1;
        const auto lock=options.locked.empty()?std::optional<Operation>{}:options.locked[pos];
        struct Candidate {std::size_t i;Operation op;double extra;};
        std::vector<Candidate> candidates;
        for(auto i:bends)if(state[i]!=0.){
            const auto& id=strip.bands[i].id;
            if(lock?id!=lock->bend:fixed.contains(id))continue;
            for(std::size_t j=0;j<options.setups.size();++j)for(bool mirror:{false,true}){
                if(lock&&(j!=lock->setup||mirror!=lock->reversed))continue;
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
    }else best.status=timed_out?Status::Timeout:unknown?Status::Unsupported:Status::Infeasible;
    return best;
}
}
