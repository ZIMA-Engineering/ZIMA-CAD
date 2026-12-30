#include <zima/workspace/tolerance_analysis.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <charconv>
#include <zima/kernel/feature_side_identity.hpp>
#include <set>
#include <zima/document/feature_sketches.hpp>
#include <numeric>
#include <algorithm>
#include <cmath>

namespace zima::workspace::tolerance {
using namespace kernel;

std::optional<double> general(const ManufacturingTolerance& rule,std::string_view kind,double size){
    if(!std::isfinite(size)||size<=0.)return {};
    if(!rule.ranges.empty()){
        for(const auto& r:rule.ranges)
            if(r.kind==kind&&size>=r.from&&size<=r.through)return r.deviation;
        return {};
    }
    const auto index=std::string_view("fmcv").find(rule.grade);
    if(rule.grade.size()!=1||index>=4)return {};
    // ISO 2768-1:1989 tables 1-3. Boundaries belong to the smaller interval.
    if(kind=="angle"){
        // Argument is the length of the shorter leg, never the angle itself.
        constexpr double arcmin[][5]={{60,30,20,10,5},{60,30,20,10,5},{90,60,30,15,10},{180,120,60,30,20}};
        return arcmin[index][(size>10)+(size>50)+(size>120)+(size>400)]/60.;
    }
    if(size<.5)return {};
    if(kind=="edge")return (index<2?1.:2.)*(size<=3?.2:size<=6?.5:1.);
    if(kind!="linear"||size>4000)return {};
    constexpr double limit[]{3,6,30,120,400,1000,2000,4000};
    constexpr double mm[][8]={{.05,.05,.1,.15,.2,.3,.5,0},{.1,.1,.2,.3,.5,.8,1.2,2},
                              {.2,.3,.5,.8,1.2,2,3,4},{0,.5,1,1.5,2.5,4,6,8}};
    const double v=mm[index][std::ranges::lower_bound(limit,size)-std::begin(limit)];
    return v?std::optional<double>(v):std::nullopt;
}

Range deviations(const DimensionTextStyle& style,bool angular){
    const auto& mode=style.tolerance_mode;
    if(mode.empty()||mode=="basic")return {};
    double unit;
    try{unit=dimension_annotation_scale(style.value_unit,angular?ViewerDimensionKind::Angular:ViewerDimensionKind::Linear);}
    catch(const std::invalid_argument&){return {};}
    const auto parse=[&](std::string text)->std::optional<double>{
        std::replace(text.begin(),text.end(),',','.');
        if(text.starts_with('+'))text.erase(0,1);
        double value{};
        auto [p,ec]=std::from_chars(text.data(),text.data()+text.size(),value);
        if(ec!=std::errc{}||p!=text.data()+text.size()||!std::isfinite(value*unit))return {};
        return value*unit;
    };
    if(mode=="symmetric"){
        auto v=parse(style.symmetric_tolerance);
        if(v&&*v>=0.)return std::pair{-*v,*v};
    }else if(mode=="single_deviation"){
        if(auto v=parse(style.single_tolerance))return std::pair{std::min(*v,0.),std::max(*v,0.)};
    }else if(mode=="deviations"){
        auto lo=parse(dimension_signed_deviation(style.lower_tolerance,'-'));
        auto hi=parse(dimension_signed_deviation(style.upper_tolerance,'+'));
        if(lo&&hi&&*lo<=*hi)return std::pair{*lo,*hi};
    }
    return {};
}

namespace {
template<class Doc> std::vector<Dimension> collect(const Doc& doc,const std::map<std::string,RelationDimension>& inputs){
    using Key=std::pair<std::string,std::string>;
    std::map<Key,DimensionTextStyle> styles;
    std::set<Key> inactive;
    const auto sketch=[&](const sketcher::Sketch& s){
        for(const auto& d:s.dimensions){
            const Key key{s.id,"dimension:"+d.id};
            if(!d.driving||d.suppressed)inactive.insert(key);
            auto& style=styles[key];
            style.tolerance_mode=d.tolerance_mode;style.value_unit=d.value_unit;
            style.symmetric_tolerance=d.symmetric_tolerance;style.single_tolerance=d.single_tolerance;
            style.lower_tolerance=d.lower_tolerance;style.upper_tolerance=d.upper_tolerance;
        }
    };
    for(const auto& s:doc.sketches)sketch(s);
    std::set<std::string> suppressed;
    if constexpr(requires{doc.history;})for(const auto& f:doc.history){
        if(f.suppressed)suppressed.insert(f.id);
        document::visit_feature_sketches(f,[&](const auto& data,std::size_t){
            auto s=sketcher::Sketch::from_serialized(data);if(f.suppressed)suppressed.insert(s.id);sketch(s);
        });
    }
    for(const auto& l:doc.dimension_layouts)if(l.layout.text_style)
        styles[{l.owner_id,l.semantic_key}]=*l.layout.text_style;
    std::vector<Dimension> result;
    for(const auto& [id,d]:inputs){
        const auto& units=d.input.value.units;
        const auto* nominal=std::get_if<double>(&d.input.value.data);
        Key key{d.binding.owner_id,d.binding.semantic_key};
        if(!nominal||(!units[0]&&!units[1])||suppressed.contains(key.first)||inactive.contains(key))continue;
        Dimension value;
        auto& term=value.term;
        term.source="dimension";term.nominal=*nominal*d.native_scale;term.name=id;
        term.owner=key.first;term.key=key.second;
        value.scale=d.native_scale;value.id=id;value.angular=units[1]!=0;
        const auto& style=styles[key];
        if(style.tolerance_mode=="basic"||d.input.calculated)continue;
        if(!style.tolerance_mode.empty()){
            value.source="individual";
            if(auto range=deviations(style,value.angular)){
                term.lower=range->first;term.upper=range->second;
            }
        }else if constexpr(requires{doc.manufacturing_tolerance;}){
            // A datum offset or rotation is not a manufacturing requirement.
            // Angles need a known shorter leg. Avoid guessing from the angle.
            if(!value.angular&&!key.second.starts_with("parameter:placement:")&&!key.second.starts_with("parameter:flexibility_")){
                const auto kind=key.second.starts_with("corner_dimension:")||key.second.find("chamfer")!=std::string::npos?"edge":"linear";
                if(auto limit=general(doc.manufacturing_tolerance,kind,std::abs(term.nominal))){
                    term.lower=-*limit;term.upper=*limit;value.source=doc.manufacturing_tolerance.grade;
                }
            }
        }
        result.push_back(std::move(value));
    }
    return result;
}
}
std::vector<Dimension> dimensions(const document::PartDocument& d,const std::map<std::string,RelationDimension>& v){return collect(d,v);}
std::vector<Dimension> dimensions(const assembly::AssemblyDocument& d,const std::map<std::string,RelationDimension>& v){return collect(d,v);}
void append_inputs(document::RelationInputs& inputs,const std::vector<Dimension>& values){
    for(const auto& d:values){
        const auto& t=d.term;
        const auto put=[&](const std::string& field,double x){
            auto value=inputs.at(d.id).value;value.data=x/d.scale;
            inputs.try_emplace(d.id+"."+field,document::RelationInput{value,false,true});
        };
        put("NOMINAL",t.nominal);
        if(t.lower&&t.upper){
            put("LOWER",*t.lower);put("UPPER",*t.upper);put("TOL",*t.upper-*t.lower);
            put("MIN",t.nominal+*t.lower);put("MAX",t.nominal+*t.upper);
        }
    }
}

Result evaluate(std::span<const ToleranceTerm> terms){
    Result r;
    if(terms.empty())return r;
    std::map<std::tuple<std::string,std::string,std::string,std::string>,std::size_t> keys;
    std::vector<std::size_t> indices;
    for(const auto& t:terms){
        if(!std::isfinite(t.nominal)||!std::isfinite(t.factor))return {};
        if(t.source=="dimension"||t.source=="parameter"||t.source=="mate"){
            auto [it,inserted]=keys.try_emplace({t.source,t.path,t.owner,t.key},r.variables.size());
            if(!inserted){
                auto& v=r.variables[it->second];
                if(v.nominal!=t.nominal||v.lower!=t.lower||v.upper!=t.upper||
                    v.mean!=t.mean||v.sigma!=t.sigma||v.uniform!=t.uniform)return {};
                v.factor+=t.factor;indices.push_back(it->second);continue;
            }
        }
        indices.push_back(r.variables.size());r.variables.push_back(t);
    }
    r.complete=true;
    for(auto& t:r.variables){
        const double a=t.factor;
        r.nominal+=a*t.nominal;
        if(a==0.)continue;
        if(!t.lower||!t.upper||*t.lower>*t.upper){r.complete=false;continue;}
        const double l=t.nominal+*t.lower,h=t.nominal+*t.upper;
        r.min+=std::min(a*l,a*h);r.max+=std::max(a*l,a*h);
        const double mean=t.mean.value_or(std::midpoint(l,h));
        const double sigma=t.sigma.value_or((h-l)/(t.uniform?std::sqrt(12.):6.));
        if(sigma<0.||!std::isfinite(sigma)||!std::isfinite(mean))return {};
        t.mean=mean;t.sigma=sigma;
        r.mean+=a*mean;r.sigma=std::hypot(r.sigma,a*sigma);
        if(t.uniform)r.normal=false;
    }
    r.complete=r.complete&&std::isfinite(r.min)&&std::isfinite(r.max)&&std::isfinite(r.nominal)&&std::isfinite(r.mean)&&std::isfinite(r.sigma);
    if(!r.complete)return r;
    for(std::size_t i=0;i<terms.size();++i){
        const auto& v=r.variables[indices[i]];
        const double share=v.factor?terms[i].factor/v.factor:0.;
        r.influence.push_back(r.max>r.min&&share?100.*share*std::abs(v.factor)*(*v.upper-*v.lower)/(r.max-r.min):0.);
        r.variance.push_back(r.sigma&&share?100.*share*std::pow(v.factor * *v.sigma/r.sigma,2):0.);
    }
    return r;
}
Simulation simulate(const Result& r,std::optional<double> low,std::optional<double> high,std::size_t n,
                    std::uint64_t seed,const std::function<bool()>& cancel){
    Simulation sim;
    if(!r.complete||!n||n>10000000)return sim;
    std::mt19937_64 gen(seed);
    std::normal_distribution<double> normal;
    std::uniform_real_distribution<double> uniform(-std::sqrt(3.),std::sqrt(3.));
    std::vector<double> draws(n);
    for(std::size_t i=0;i<n;++i){
        if(i%256==0&&cancel&&cancel())return {};
        double x=r.mean;
        for(const auto& v:r.variables)if(v.factor&&*v.sigma)
            x+=v.factor * *v.sigma*(v.uniform?uniform(gen):normal(gen));
        sim.failed+=(low&&x<*low)||(high&&x>*high);sim.interference+=x<0.;
        draws[i]=x;
    }
    sim.trials=n;
    const auto mm=std::ranges::minmax(draws);sim.min=mm.min;sim.max=mm.max;
    for(double x:draws)++sim.bins[sim.max==sim.min?0:std::min(std::size_t((x-sim.min)/(sim.max-sim.min)*sim.bins.size()),sim.bins.size()-1)];
    return sim;
}

// Directed separations of exact supports. A displayed triangle may supply
// the in-plane label anchor, never the offset, normal or diameter.
namespace {
constexpr double eps=1.e-7;
std::optional<std::pair<Vec3,Vec3>> plane_of(const Geometry& g){
    if(g.reference.kind==MeasurementKind::Plane)return g.plane;
    if(g.reference.kind!=MeasurementKind::Face||g.source_faces.size()!=1)return {};
    const auto& s=g.source_faces.front().surface;
    if(!s||s->kind!=SurfaceGeometry::Kind::Plane)return {};
    return std::pair{s->origin,dimension_unit(s->axis)};
}
bool parallel(Vec3 a,Vec3 b){
    auto n=dimension_cross(a,b);
    return dimension_dot(n,n)<1.e-18&&dimension_dot(a,a)>.99&&dimension_dot(b,b)>.99;
}
}
std::optional<Distance> distance(const Geometry& a,const Geometry& b,std::optional<Vec3> direction){
    const auto pa=plane_of(a),pb=plane_of(b);
    const auto position=[](const Geometry& g,const auto& plane)->std::optional<Vec3>{
        if(plane)return plane->first;
        if(g.reference.kind==MeasurementKind::Point&&!g.approximate)return g.values.position;
        return {};
    };
    const auto p=position(a,pa),q=position(b,pb);
    if(!p||!q)return {};
    const auto delta=dimension_sub(*q,*p);
    auto axis=direction.value_or(pa?pa->second:pb?pb->second:dimension_unit(delta));
    if((pa&&!parallel(axis,pa->second))||(pb&&!parallel(axis,pb->second))||dimension_dot(axis,axis)<.99)return {};
    if(!direction&&dimension_dot(axis,delta)<0.)axis=dimension_scale(axis,-1.);
    const double value=dimension_dot(axis,delta);
    Vec3 start=*p;
    if(pa&&!pb)start=dimension_sub(*q,dimension_scale(axis,value));
    else if(pa&&!a.triangles.empty()){
        const auto& tri=a.triangles.front();
        auto center=dimension_scale(dimension_add(tri[0],dimension_add(tri[1],tri[2])),1./3.);
        start=dimension_sub(center,dimension_scale(axis,dimension_dot(axis,dimension_sub(center,*p))));
    }
    return Distance{value,start,dimension_add(start,dimension_scale(axis,value)),axis};
}

Catalogue catalogue(const Workspace& live,const std::string& id,const std::set<std::string>& paths){
    Catalogue result;
    using Path=assembly::InstancePath;
    const auto add=[&](const auto& doc,const std::string& path,const std::string& label){
        for(auto& d:dimensions(doc,relation_dimensions(doc))){
            if(d.angular)continue;
            d.term.path=path;d.term.name=label+d.id;
            result.values.push_back(std::move(d));
        }
    };
    if(const auto* part=live.open_part(id)){add(part->session.document(),{},{});return result;}
    const auto* top=live.open_assembly(id);if(!top)return result;
    std::set<std::string> active;
    const auto walk=[&](auto&& self,const assembly::AssemblyDocument& doc,Path parent,const std::string& name)->void{
        add(doc,parent.encoded(),name);
        const auto ref=[&](const assembly::MateReference& r){
            auto path=parent;
            for(const auto& item:r.instance_path.occurrence_ids)path=path.child(item);
            return Ref{MeasurementKind::Face,r.owner_id,r.semantic_key,path.encoded()};
        };
        for(const auto& c:doc.components){
            if(c.suppressed||c.source_missing||!c.placement_valid||c.source_kind==assembly::ComponentSourceKind::Pattern)continue;
            const auto path=parent.child(c.occurrence_id);
            const auto key=path.encoded();
            for(const auto& m:c.placement_references){
                if(m.mate_type!=assembly::MateKind::PlaneCoincident||
                   m.component_reference.kind!=assembly::MateReferenceKind::Face||
                   m.target_reference.kind!=assembly::MateReferenceKind::Face)continue;
                ToleranceTerm t;
                t.source="mate";t.key=m.id;t.owner=c.occurrence_id;t.path=key;t.name=name+c.name;
                t.nominal=m.offset;
                // An ideal coincidence is a shared station, not an untoleranced size.
                if(m.offset==0.&&!m.lower_limit&&!m.upper_limit)t.lower=t.upper=0.;
                t.supports={ref(m.component_reference),ref(m.target_reference)};
                result.contacts.push_back(std::move(t));
            }
            if(!paths.empty()&&std::ranges::none_of(paths,[&](const auto& p){return p==key||p.starts_with(key);}))continue;
            auto& source=c.source_document_id;
            if(!active.insert(source).second)continue;
            try{
                const auto label=name+c.name+" / ";
                if(c.source_kind==assembly::ComponentSourceKind::Part){
                    if(auto* opened=live.open_part(source))add(opened->session.document(),key,label);
                    else{
                        std::vector<kernel::BodyResult> bodies;
                        add(read_family_part(&live,live.occurrence_source_file(id,path).value_or(c.source_path),source,bodies),key,label);
                    }
                }else if(auto* opened=live.open_assembly(source))self(self,opened->session.document(),path,label);
                else self(self,read_family_assembly(&live,live.occurrence_source_file(id,path).value_or(c.source_path),source,false),path,label);
            }catch(const std::exception&){/* Missing sources stay unresolved. */}
            active.erase(source);
        }
    };
    walk(walk,top->session.document(),{},{});
    return result;
}

// Only bridge explicitly mated supports and the two authored caps of the
// same extrusion region. Equal numeric values alone cannot identify a size.
std::vector<std::vector<ToleranceTerm>> chains(const Catalogue& c,const Ref& start,const Ref& end,const Distance& target,const Resolve& resolve){
    using Chain=std::vector<ToleranceTerm>;
    std::vector<Chain> result;
    if(start==end)return result;
    std::vector<Ref> refs;
    std::map<std::tuple<std::string,std::string,std::string,MeasurementKind>,size_t> ids;
    const auto node=[&](const Ref& r){
        auto [it,added]=ids.try_emplace({r.instance_path,r.owner_id,r.semantic_key,r.kind},refs.size());
        if(added)refs.push_back(r);return it->second;
    };
    node(start);node(end);
    for(const auto& t:c.contacts)for(const auto& r:t.supports)node(r);
    std::vector<std::optional<double>> station(refs.size());
    for(size_t i=0;i<refs.size();++i)if(auto g=resolve(refs[i]))
        if(auto p=plane_of(*g);p&&parallel(target.axis,p->second))
            station[i]=dimension_dot(target.axis,dimension_sub(p->first,target.first));
    struct Edge{size_t to;ToleranceTerm term;};
    std::vector<std::vector<Edge>> graph(refs.size());
    const auto connect=[&](size_t a,size_t b,ToleranceTerm t){
        if(!station[a]||!station[b]||a==b)return;
        const double offset=*station[b]-*station[a];
        if(std::abs(std::abs(offset)-std::abs(t.nominal))>eps)return;
        t.factor=offset*t.nominal<0.?-1.:1.;
        t.supports={refs[a],refs[b]};
        graph[a].push_back({b,t});
        std::swap(t.supports[0],t.supports[1]);t.factor=-t.factor;
        graph[b].push_back({a,std::move(t)});
    };
    for(const auto& t:c.contacts)if(t.supports.size()==2)connect(node(t.supports[0]),node(t.supports[1]),t);
    std::map<std::pair<std::string,std::string>,std::vector<size_t>> caps;
    for(size_t i=0;i<refs.size();++i)if(refs[i].semantic_key.starts_with("start:from:"))
        caps[{refs[i].instance_path,refs[i].owner_id}].push_back(i);
    for(const auto& d:c.values){
        const auto& t=d.term;
        if(d.angular||(t.key!="parameter:side0_length"&&t.key!="parameter:length_forward"&&
            t.key!="parameter:side1_length"&&t.key!="parameter:length_reverse"))continue;
        auto found=caps.find({t.path,t.owner});if(found==caps.end())continue;
        for(auto i:found->second){
            auto r=refs[i];
            auto ancestry=std::string_view(r.semantic_key).substr(11);
            auto count=ancestry.find(':');
            if(count==ancestry.npos)continue;
            if(auto side=feature_side_parent(ancestry.substr(count+1))){
                if((side->side==FeatureSide::End)!=(t.key=="parameter:side0_length"))continue;
            }
            r.semantic_key="end"+r.semantic_key.substr(5);
            auto it=ids.find({r.instance_path,r.owner_id,r.semantic_key,r.kind});
            if(it!=ids.end())connect(i,it->second,t);
        }
    }
    // Bound candidate enumeration even for dense redundant mate graphs.
    std::vector<int> depth(refs.size(),-1);
    std::vector<size_t> queue{1};depth[1]=0;
    for(size_t i=0;i<queue.size();++i)for(const auto& e:graph[queue[i]])if(depth[e.to]<0){
        depth[e.to]=depth[queue[i]]+1;queue.push_back(e.to);
    }
    if(depth[0]<0||depth[0]>512)return result;
    Chain draft;
    int budget=10000;
    const auto visit=[&](auto&& self,size_t i)->void{
        if(i==1){
            if(!draft.empty()&&std::abs(evaluate(draft).nominal-target.value)<=eps)result.push_back(draft);
            return;
        }
        for(const auto& e:graph[i])if(depth[e.to]==depth[i]-1){
            if(result.size()>=16||--budget<0)return;
            draft.push_back(e.term);self(self,e.to);draft.pop_back();
        }
    };
    visit(visit,0);return result;
}
}
