// Compiled numeric expressions share the Relations parser, dependency checks
// and quantity rules. No reparsing, maps or temporary argument lists per sample.
namespace {
using Jet=RelationJet;
enum class Op {
    Add,Sub,Mul,Div,Rem,Pow,Neg,Abs,Min,Max,Sqrt,Sin,Cos,Tan,Asin,Acos,
    Atan,Atan2,Exp,Log,Log10,Floor,Ceil,Round
};
struct Instruction {
    Op op;
    std::size_t dst,a,b;
    double scale{1};
};
constexpr double rad=std::numbers::pi/180.;
Jet unary(Jet x,double value,double first,double second) {
    return {value,first*x.first,second*x.first*x.first+first*x.second};
}
Jet times(Jet a,double s){return {a.value*s,a.first*s,a.second*s};}
Jet plus(Jet a,Jet b){return {a.value+b.value,a.first+b.first,a.second+b.second};}
Jet product(Jet a, Jet b) {
    return {a.value*b.value,a.first*b.value+a.value*b.first,
            a.second*b.value+2*a.first*b.first+a.value*b.second};
}
Jet power(Jet a, Jet b) {
    const double x=a.value,y=b.value,p=std::pow(x,y);
    if(b.first==0&&b.second==0) {
        if(y==0)return {p};
        if(y==1)return a;
        return unary(a,p,y*std::pow(x,y-1),y*(y-1)*std::pow(x,y-2));
    }
    const auto exponent=product(b,unary(a,std::log(x),1/x,-1/(x*x)));
    return unary(exponent,p,p,p);
}
Jet apply_op(const Instruction& op,Jet a,Jet b,int side,double input,RelationSample& info) {
    const auto less=[&](Jet l,Jet r) {
        if(l.first!=r.first) {
            const auto step=(r.value-l.value)/(l.first-r.first);
            if(std::abs(step)<std::abs(info.branch_step))info.branch_step=step;
        }
        // A root such as sin(pi) may be one input rounding error away from
        // zero. Use the one-sided jet at that root, retaining the actual value.
        const auto uncertainty=4*std::numeric_limits<double>::epsilon()*std::abs(input)*std::abs(l.first-r.first);
        if(std::abs(l.value-r.value)>uncertainty)return l.value<r.value;
        info.on_branch=true;
        if(l.first!=r.first)return side*l.first<side*r.first;
        return l.second<r.second;
    };
    const double x=a.value,y=b.value;
    switch(op.op) {
    case Op::Add:return plus(a,b);
    case Op::Sub:return plus(a,times(b,-1));
    case Op::Neg:return times(a,-1);
    case Op::Mul:return product(a,b);
    case Op::Div:{
        const double v=x/y,d=(a.first-v*b.first)/y;
        return {v,d,(a.second-v*b.second-2*d*b.first)/y};
    }
    case Op::Rem:{
        auto result=plus(a,times(b,-std::trunc(x/y)));
        result.value=std::fmod(x,y);
        return result;
    }
    case Op::Pow:return power(a,b);
    case Op::Abs:{auto v=less(a,{})?times(a,-1):a;v.value=std::abs(x);return v;}
    case Op::Min:{auto v=less(b,a)?b:a;v.value=std::min(x,y);return v;}
    case Op::Max:{auto v=less(a,b)?b:a;v.value=std::max(x,y);return v;}
    case Op::Sqrt:{
        const auto v=std::sqrt(x);
        if(!a.first&&!a.second)return {v};
        return unary(a,v,.5/v,-.25/(x*v));
    }
    case Op::Sin:case Op::Cos:case Op::Tan:{
        a=times(a,op.scale);
        info.max_phase_rate=std::max(info.max_phase_rate,std::abs(a.first));
        const double c=std::cos(a.value),s=std::sin(a.value);
        if(op.op==Op::Sin)return unary(a,s,c,-s);
        if(op.op==Op::Cos)return unary(a,c,-s,-c);
        if(std::abs(c)<1.e-15)throw std::invalid_argument("Undefined tangent.");
        const double t=std::tan(a.value);
        return unary(a,t,1+t*t,2*t*(1+t*t));
    }
    case Op::Asin:case Op::Acos:{
        const bool pos=op.op==Op::Asin;
        const double v=(pos?std::asin(x):std::acos(x))/rad;
        if(!a.first&&!a.second)return {v};
        const auto w=1-x*x,d=(pos?1.:-1.)/(rad*std::sqrt(w));
        return unary(a,v,d,x*d/w);
    }
    case Op::Atan:{
        const auto d=1/(1+x*x);
        return unary(a,std::atan(x)/rad,d/rad,-2*x*d*d/rad);
    }
    case Op::Atan2:{
        const auto r=x*x+y*y,d=(y*a.first-x*b.first)/r;
        return {std::atan2(x,y)/rad,d/rad,
                (y*a.second-x*b.second-2*d*(x*a.first+y*b.first))/(r*rad)};
    }
    case Op::Exp:{const auto e=std::exp(x);return unary(a,e,e,e);}
    case Op::Log:return unary(a,std::log(x),1/x,-1/(x*x));
    case Op::Log10:return unary(a,std::log10(x),1/(x*std::numbers::ln10),-1/(x*x*std::numbers::ln10));
    case Op::Floor:return {std::floor(x)};
    case Op::Ceil:return {std::ceil(x)};
    case Op::Round:{
        if(y!=std::floor(y)||std::abs(y)>12)throw std::invalid_argument("Invalid rounding precision.");
        const double f=std::pow(10.,y);
        return {std::round(x*f)/f};
    }}
    throw std::invalid_argument("Invalid curve equation or parameter range.");
}
}
struct RelationFunction::Plan {
    std::vector<Instruction> operations;
    std::vector<std::size_t> outputs;
};

RelationFunction::RelationFunction(const RelationProgram& p,const RelationInputs& inputs,
        const std::string& variable,const std::vector<std::string>& outputs) {
    const auto initial=p.evaluate(inputs,12);
    auto plan=std::make_shared<Plan>();
    const auto lookup=[&](const std::string& name){
        return initial.contains(name)?initial.at(name):inputs.at(name).value;
    };
    const auto invalid=[](){throw std::invalid_argument("Invalid curve equation or parameter range.");};
    const auto scalar=[&](const RelationValue& v){
        if(!std::holds_alternative<double>(v.data)||v.units!=std::array<int,3>{})invalid();
        return std::get<double>(v.data);
    };
    registers_.push_back({scalar(inputs.at(variable).value),1,0});
    registers_.push_back({});
    std::map<std::string,Node> expressions;
    if(!p.data_->requirements.empty())invalid();
    for(const auto& row:p.data_->assignments) {
        if(!row.guards.empty()||!expressions.emplace(row.target,row.expression).second)invalid();
    }
    std::map<std::string,std::size_t> symbols{{variable,0}};
    const auto allocate=[&](double value=0.) {
        registers_.push_back({value});
        return registers_.size()-1;
    };
    static const std::map<std::string,Op> operations{
        {"+",Op::Add},{"-",Op::Sub},{"*",Op::Mul},{"/",Op::Div},{"%",Op::Rem},{"^",Op::Pow},
        {"unary-",Op::Neg},{"abs",Op::Abs},{"sqrt",Op::Sqrt},{"min",Op::Min},{"max",Op::Max},
        {"sin",Op::Sin},{"sind",Op::Sin},{"cos",Op::Cos},{"cosd",Op::Cos},{"tan",Op::Tan},{"tand",Op::Tan},
        {"asin",Op::Asin},{"asind",Op::Asin},{"acos",Op::Acos},{"acosd",Op::Acos},{"atan",Op::Atan},
        {"atand",Op::Atan},{"atan2",Op::Atan2},{"atan2d",Op::Atan2},{"exp",Op::Exp},
        {"ln",Op::Log},{"log",Op::Log},{"log10",Op::Log10},{"floor",Op::Floor},{"ceil",Op::Ceil},{"round",Op::Round}
    };
    const auto compile=[&](auto&& self,const Node& node)->std::size_t {
        const auto& e=*node;
        if(e.op=="literal")return allocate(number(e.value,e));
        if(e.op=="name") {
            const auto& name=std::get<std::string>(e.value.data);
            if(symbols.contains(name))return symbols.at(name);
            const auto id=expressions.contains(name)?self(self,expressions.at(name)):allocate(number(lookup(name),e));
            return symbols[name]=id;
        }
        auto a=self(self,e.args.front());
        if(e.op=="unary+")return a;
        const auto key=e.op.starts_with("call:")?e.op.substr(5):e.op;
        if(!operations.contains(key))invalid();
        const auto op=operations.at(key);
        double scale=1;
        if(op==Op::Sin||op==Op::Cos||op==Op::Tan)
            if(key.ends_with('d')||quantity_type(e.args.front(),lookup,1).units[1])scale=rad;
        for(std::size_t i=1;i<std::max<std::size_t>(2,e.args.size());++i) {
            const auto b=i<e.args.size()?self(self,e.args[i]):1;
            const auto dst=allocate();
            plan->operations.push_back({op,dst,a,b,scale});
            a=dst;
        }
        return a;
    };
    for(const auto& name:outputs) {
        scalar(initial.at(name));
        plan->outputs.push_back(compile(compile,expressions.at(name)));
    }
    plan_=std::move(plan);
}

RelationSample RelationFunction::evaluate(double input,std::span<RelationJet> output,int side) {
    if(output.size()!=plan_->outputs.size()||!std::isfinite(input)||(side!=1&&side!=-1))
        throw std::invalid_argument("Invalid curve equation or parameter range.");
    registers_[0].value=input;
    RelationSample info;
    for(const auto& op:plan_->operations) {
        auto result=apply_op(op,registers_[op.a],registers_[op.b],side,input,info);
        if(!std::isfinite(result.value))throw std::invalid_argument("The calculation has no finite real result.");
        registers_[op.dst]=result;
    }
    for(std::size_t i=0;i<output.size();++i)output[i]=registers_[plan_->outputs[i]];
    return info;
}
