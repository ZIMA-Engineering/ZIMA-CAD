#include <zima/document/relation_program.hpp>
#include <zima/document/catalogue.hpp>
#include <zima/document/relation_function.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <iomanip>
#include <locale>
#include <limits>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <vector>

namespace zima::document {
RelationError::RelationError(int l, int c, const std::string& m, std::string d)
    : std::invalid_argument("Line " + std::to_string(l) + ": " + m + (d.empty() ? "" : " " + d)),
      line(l), column(c), message(m), detail(std::move(d)) {}
namespace {
bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
struct Token { std::string text; int column{}; bool quoted{}; std::size_t end{}; };
struct Expr {
    std::string op;
    RelationValue value;
    std::vector<std::shared_ptr<Expr>> args;
    int line{}, column{};
    std::size_t argument_begin{}, call_close{}, call_end{};
};
using Node = std::shared_ptr<Expr>;
[[noreturn]] void fail(const Expr& e, const std::string& message, const std::string& detail = {}) {
    throw RelationError(e.line, e.column, message, detail);
}
std::vector<Token> lex(const std::string& text, int line) {
    std::vector<Token> out;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == ' ' || text[i] == '\t' || text[i] == '\r') { ++i; continue; }
        if (text[i] == '#') break;
        const int column = static_cast<int>(i + 1);
        const auto start = i;
        if (text[i] == '"') {
            ++i; std::string value; bool closed = false;
            while (i < text.size()) {
                char c = text[i++];
                if (c == '"') { closed = true; break; }
                if (c == '\\') {
                    if (i == text.size()) break;
                    c = text[i++];
                    if (c == 'n') c = '\n'; else if (c == 't') c = '\t'; else if (c == 'r') c = '\r';
                    else if (c != '\\' && c != '"') throw RelationError(line, column, "Invalid text escape.");
                }
                value += c;
            }
            if (!closed) throw RelationError(line, column, "Unterminated text.");
            out.push_back({value, column, true});
        } else if (letter(text[i])) {
            while (i < text.size() && (letter(text[i]) || digit(text[i]) || text[i] == '.')) ++i;
            out.push_back({text.substr(start, i - start), column});
        } else if (digit(text[i]) || text[i] == '.') {
            double value{};
            const auto parsed = std::from_chars(text.data() + i, text.data() + text.size(), value);
            if (parsed.ec != std::errc{} || parsed.ptr == text.data() + i || !std::isfinite(value))
                throw RelationError(line, column, "Invalid number.");
            i = static_cast<std::size_t>(parsed.ptr - text.data());
            out.push_back({text.substr(start, i - start), column});
        } else {
            std::string op(1, text[i++]);
            if (i < text.size() && text[i] == '=' && (op == "=" || op == "!" || op == "<" || op == ">")) op += text[i++];
            if (std::string("=<>!+-*/%^&(),").find(op.front()) == std::string::npos)
                throw RelationError(line, column, "Unexpected character.", op);
            out.push_back({op, column});
        }
        out.back().end=i;
    }
    return out;
}
const std::map<std::string, std::pair<int, int>> functions{
    {"on_step",{2,3}},{"one_of",{2,32}},
    {"abs",{1,1}},{"sqrt",{1,1}},{"sin",{1,1}},{"cos",{1,1}},{"tan",{1,1}},
    {"sind",{1,1}},{"cosd",{1,1}},{"tand",{1,1}},{"asin",{1,1}},{"acos",{1,1}},{"atan",{1,1}},
    {"asind",{1,1}},{"acosd",{1,1}},{"atand",{1,1}},{"atan2",{2,2}},{"atan2d",{2,2}},
    {"min",{2,32}},{"max",{2,32}},{"round",{1,2}},{"floor",{1,1}},{"ceil",{1,1}},
    {"exp",{1,1}},{"ln",{1,1}},{"log",{1,1}},{"log10",{1,1}}};
int precedence(const std::string& op) {
    if (op == "or") return 1;
    if (op == "and") return 2;
    if (op == "==" || op == "!=" || op == "<" || op == ">" || op == "<=" || op == ">=") return 3;
    if (op == "&") return 4;
    if (op == "+" || op == "-") return 5;
    if (op == "*" || op == "/" || op == "%") return 6;
    if (op == "^") return 8;
    return 0;
}
class ExpressionParser {
    const std::vector<Token>& tokens_; std::size_t pos_; int line_; int depth_{};
    Node expression(int minimum = 1) {
        if (++depth_ > 128) throw RelationError(line_, 1, "Expression nesting is too deep.");
        if (pos_ >= tokens_.size()) throw RelationError(line_, 1, "Expected an expression.");
        const auto token = tokens_[pos_++];
        auto left = std::make_shared<Expr>(); left->line = line_; left->column = token.column;
        if (token.quoted) { left->op = "literal"; left->value.data = token.text; }
        else if (token.text == "+" || token.text == "-" || token.text == "not") {
            left->op = "unary" + token.text; left->args = {expression(token.text == "not" ? 3 : 7)};
        } else if (token.text == "(") {
            left = expression(); require(")");
        } else if (digit(token.text.front()) || token.text.front() == '.') {
            double value{}; std::from_chars(token.text.data(), token.text.data() + token.text.size(), value);
            left->op = "literal"; left->value = {value, {}, true};
        } else if (letter(token.text.front())) {
            if (pos_ < tokens_.size() && tokens_[pos_].text == "(") {
                left->argument_begin=tokens_[pos_++].end; left->op = "call:" + token.text;
                if (pos_ < tokens_.size() && tokens_[pos_].text != ")") {
                    do {
                        if (left->args.size() >= 32) fail(*left, "Too many function arguments.");
                        left->args.push_back(expression());
                        if (pos_ >= tokens_.size() || tokens_[pos_].text != ",") break;
                        ++pos_;
                    } while (true);
                }
                require(")");
                left->call_close=tokens_[pos_-1].column-1;left->call_end=tokens_[pos_-1].end;
                const auto fn = functions.find(token.text);
                if (fn == functions.end()) fail(*left, "Unknown function.", token.text);
                if (left->args.size() < fn->second.first || left->args.size() > fn->second.second)
                    fail(*left, "Wrong function argument count.", token.text);
            } else if (token.text == "pi" || token.text == "e") {
                left->op = "literal"; left->value = {token.text == "pi" ? std::numbers::pi : std::numbers::e, {}, true};
            } else if (token.text == "true" || token.text == "false") {
                left->op = "literal"; left->value.data = token.text == "true";
            } else { left->op = "name"; left->value.data = token.text; }
        } else fail(*left, "Expected an expression.");
        while (pos_ < tokens_.size() && !tokens_[pos_].quoted) {
            const auto op = tokens_[pos_]; const int rank = precedence(op.text);
            if (rank < minimum) break;
            ++pos_; auto right = expression(rank + (op.text == "^" ? 0 : 1));
            left = std::make_shared<Expr>(Expr{op.text, {}, {left, right}, line_, op.column});
        }
        --depth_; return left;
    }
    void require(const std::string& token) {
        if (pos_ >= tokens_.size() || tokens_[pos_].quoted || tokens_[pos_++].text != token)
            throw RelationError(line_, 1, "Expected closing parenthesis.");
    }
public:
    ExpressionParser(const std::vector<Token>& tokens, std::size_t start, int line) : tokens_(tokens), pos_(start), line_(line) {}
    Node parse() {
        auto result = expression();
        if (pos_ != tokens_.size()) throw RelationError(line_, tokens_[pos_].column, "Unexpected token.", tokens_[pos_].text);
        return result;
    }
};
struct Guard { Node condition; bool expected{}; };
struct Requirement {
    Node condition;
    std::vector<Guard> guards;
};
struct Assignment {
    std::string target, source;
    Node expression;
    std::vector<Guard> guards;
    std::map<int, int> branches;
};
void names(const Node& node, std::set<std::string>& result) {
    if (node->op == "name") result.insert(std::get<std::string>(node->value.data));
    for (const auto& child : node->args) names(child, result);
}
double number(const RelationValue& v, const Expr& e) {
    if (const auto p = std::get_if<double>(&v.data)) return *p;
    fail(e, "A numeric value is required.");
}
bool truth(const RelationValue& v, const Expr& e) {
    if (const auto p = std::get_if<bool>(&v.data)) return *p;
    fail(e, "A condition must be true or false.");
}
std::array<int,3> compatible(const RelationValue& a, const RelationValue& b, const Expr& e) {
    if (a.units == b.units) return a.units;
    if (a.literal) return b.units;
    if (b.literal) return a.units;
    fail(e, "Incompatible units.");
}
bool on_step(double x,double step,double origin) {
    constexpr double eps=8*std::numeric_limits<double>::epsilon();
    const double delta=x-origin;
    const double tolerance=eps*std::max({std::abs(x),std::abs(origin),std::abs(delta)});
    return std::abs(std::remainder(delta,step))<=std::min(tolerance,step*1.e-8);
}
void check_numeric_arguments(const std::vector<RelationValue>& args,const Expr& e) {
    auto quantity=args.front();
    for(const auto& arg:args) {
        static_cast<void>(number(arg,e));
        quantity.units=compatible(quantity,arg,e);
        quantity.literal&=arg.literal;
    }
}
RelationValue evaluate(const Node& node, const std::function<RelationValue(const std::string&)>& lookup, int decimals,double degrees_per_angle_unit=1) {
    const auto& e = *node;
    if (e.op == "literal") return e.value;
    if (e.op == "name") return lookup(std::get<std::string>(e.value.data));
    auto a = evaluate(e.args.front(), lookup, decimals,degrees_per_angle_unit);
    if (e.op == "unarynot") return { !truth(a,e) };
    if (e.op == "unary+" || e.op == "unary-") { a.data = (e.op == "unary-" ? -1.0 : 1.0) * number(a,e); return a; }
    if (e.op == "and" && !truth(a,e)) return {false};
    if (e.op == "or" && truth(a,e)) return {true};
    RelationValue result;
    if (e.op.starts_with("call:")) {
        std::vector<RelationValue> args{a};
        for (std::size_t i=1;i<e.args.size();++i) args.push_back(evaluate(e.args[i],lookup,decimals,degrees_per_angle_unit));
        const auto fn=e.op.substr(5); double x=number(a,e), y=args.size()>1?number(args[1],e):0, r{};
        if(fn=="on_step"||fn=="one_of") {
            check_numeric_arguments(args,e);
            // Only admit representation error in these predicates. Preserve
            // exact comparison and remainder semantics in existing programs.
            constexpr double eps=8*std::numeric_limits<double>::epsilon();
            if(fn=="one_of") {
                for(std::size_t i=1;i<args.size();++i) {
                    const double candidate=number(args[i],e);
                    if(std::abs(x-candidate)<=eps*std::max(std::abs(x),std::abs(candidate)))return {true};
                }
                return {false};
            }
            if(!(y>0))fail(e,"The increment must be positive.");
            const double origin=args.size()==3?number(args[2],e):0;
            const double delta=x-origin;
            if(!std::isfinite(delta))fail(e,"The calculation has no finite real result.");
            return {on_step(x,y,origin)};
        }
        result.units=a.units; result.literal=a.literal;
        const auto scalar=[&] { if(a.units!=std::array<int,3>{}) fail(e,"A dimensionless value is required."); };
        if(fn=="abs") r=std::abs(x);
        else if(fn=="sqrt") {
            for(auto& power:result.units){if(power%2)fail(e,"Incompatible units.");power/=2;}
            r=std::sqrt(x);
        } else if(fn=="min"||fn=="max") {
            r=x;
            for(std::size_t i=1;i<args.size();++i){result.units=compatible(result,args[i],e);result.literal&=args[i].literal;r=fn=="min"?std::min(r,number(args[i],e)):std::max(r,number(args[i],e));}
        } else if(fn=="round") {
            if(args.size()>1&&(args[1].units!=std::array<int,3>{}||y!=std::floor(y)||y < -12||y>12))fail(e,"Invalid rounding precision.");
            const auto factor=std::pow(10.,y);r=std::round(x*factor)/factor;
        } else if(fn=="floor") r=std::floor(x);
        else if(fn=="ceil") r=std::ceil(x);
        else if(fn=="sin"||fn=="cos"||fn=="tan"||fn=="sind"||fn=="cosd"||fn=="tand") {
            if(a.units!=std::array<int,3>{}&&a.units!=std::array<int,3>{0,1,0})fail(e,"An angle is required.");
            if(a.units==std::array<int,3>{0,1,0})x*=degrees_per_angle_unit*std::numbers::pi/180.;
            else if(fn.ends_with('d'))x*=std::numbers::pi/180.;
            if(fn=="tan"||fn=="tand") {if(std::abs(std::cos(x))<1e-15)fail(e,"Undefined tangent.");r=std::tan(x);}
            else r=fn=="sin"||fn=="sind"?std::sin(x):std::cos(x);
            result.units={};result.literal=false;
        } else if(fn=="atan2"||fn=="atan2d") {
            static_cast<void>(compatible(a,args[1],e));r=std::atan2(x,y);result.units={0,1,0};result.literal=false;
            r*=180./std::numbers::pi/degrees_per_angle_unit;
        } else {
            scalar();result.units={};result.literal=false;
            if(fn=="asin"||fn=="asind")r=std::asin(x);
            else if(fn=="acos"||fn=="acosd")r=std::acos(x);
            else if(fn=="atan"||fn=="atand")r=std::atan(x);
            else if(fn=="exp")r=std::exp(x);
            else if(fn=="log"||fn=="ln")r=std::log(x);
            else r=std::log10(x);
            if(fn.starts_with("a")){result.units={0,1,0};r*=180./std::numbers::pi/degrees_per_angle_unit;}
        }
        result.data=r;
    } else {
        auto b=evaluate(e.args[1],lookup,decimals,degrees_per_angle_unit);
        if(e.op=="&") {
            auto left=relation_value_text(a,decimals),right=relation_value_text(b,decimals);
            if(left.size()+right.size()>1024*1024)fail(e,"Invalid relation source size or content.");
            return {left+right};
        }
        if(e.op=="and"||e.op=="or")return {truth(b,e)};
        if(e.op=="=="||e.op=="!="||e.op=="<"||e.op==">"||e.op=="<="||e.op==">=") {
            if(a.data.index()!=b.data.index())fail(e,"Incompatible value types.");
            if(std::holds_alternative<double>(a.data))static_cast<void>(compatible(a,b,e));
            return {e.op=="=="?a.data==b.data:e.op=="!="?a.data!=b.data:e.op=="<"?a.data<b.data:e.op==">"?a.data>b.data:e.op=="<="?a.data<=b.data:a.data>=b.data};
        }
        const double x=number(a,e),y=number(b,e); double r{};
        result.literal=a.literal&&b.literal;
        if(e.op=="+"||e.op=="-"||e.op=="%") {
            result.units=compatible(a,b,e);
            if(e.op=="%"&&y==0)fail(e,"Division by zero.");
            r=e.op=="+"?x+y:e.op=="-"?x-y:std::fmod(x,y);
        } else if(e.op=="*"||e.op=="/") {
            if(e.op=="/"&&y==0)fail(e,"Division by zero.");
            for(int i=0;i<3;++i)result.units[i]=a.units[i]+(e.op=="*"?1:-1)*b.units[i];
            r=e.op=="*"?x*y:x/y;
        } else {
            if(b.units!=std::array<int,3>{})fail(e,"A dimensionless value is required.");
            if(a.units!=std::array<int,3>{}&&(y!=std::floor(y)||std::abs(y)>16))fail(e,"Invalid quantity exponent.");
            for(int i=0;i<3;++i)result.units[i]=a.units[i]==0?0:a.units[i]*static_cast<int>(y);
            r=std::pow(x,y);
        }
        result.data=r;
    }
    for(const auto power:result.units)if(std::abs(power)>64)fail(e,"Invalid quantity exponent.");
    if(!std::isfinite(number(result,e)))fail(e,"The calculation has no finite real result.");
    return result;
}
} // namespace
struct RelationProgramData {
    std::vector<ComponentRelation> components;
    std::vector<RoutingPort> ports;
    std::vector<Assignment> assignments;
    std::vector<Requirement> requirements;
    std::vector<Node> conditions;
    std::string source;
};

static std::shared_ptr<const RelationProgramData> parse_program(const std::string& source) {
    if(source.size()>1024*1024||source.find('\0')!=std::string::npos)throw RelationError(1,1,"Invalid relation source size or content.");
    auto data=std::make_shared<RelationProgramData>();data->source=source;
    struct Block { int id{},branch{};bool otherwise{};std::vector<Node> conditions; };
    std::vector<Block> blocks;int next_block=0,line=0;std::istringstream input(source);std::string text;
    while(std::getline(input,text)) {
        ++line;auto tokens=lex(text,line);if(tokens.empty())continue;
        if(tokens.size()>512)throw RelationError(line,1,"Expression nesting is too deep.");
        const auto& first=tokens.front();
        if(!first.quoted&&(first.text=="if"||first.text=="elseif")) {
            auto condition=ExpressionParser(tokens,1,line).parse();
            data->conditions.push_back(condition);
            if(first.text=="if") {
                if(blocks.size()>=64)throw RelationError(line,1,"Conditional nesting is too deep.");
                blocks.push_back({++next_block,0,false,{condition}});
            } else {
                if(blocks.empty()||blocks.back().otherwise)throw RelationError(line,1,"Unexpected conditional keyword.");
                ++blocks.back().branch;blocks.back().conditions.push_back(condition);
            }
            continue;
        }
        if(!first.quoted&&(first.text=="else"||first.text=="endif")) {
            if(tokens.size()!=1||blocks.empty()||(first.text=="else"&&blocks.back().otherwise))throw RelationError(line,1,"Unexpected conditional keyword.");
            if(first.text=="endif")blocks.pop_back();else{++blocks.back().branch;blocks.back().otherwise=true;}
            continue;
        }
        if(data->assignments.size()+data->requirements.size()+data->components.size()+data->ports.size()>=4096)
            throw RelationError(line,1,"Too many relations.");
        if(!first.quoted&&first.text=="port"&&tokens.size()>1&&tokens[1].text=="("&&!tokens[1].quoted) {
            // port("name", face("owner","key","path"), axis(...), [face(...)])
            const auto invalid=[&] {throw RelationError(line,1,"Invalid routing port definition.");};
            if(!blocks.empty()||(tokens.size()!=22&&tokens.size()!=31)||tokens.back().quoted||
               tokens.back().text!=")"||!tokens[2].quoted||tokens[2].text.find_first_not_of(" \t")==std::string::npos||
               tokens[2].text.find_first_of("\r\n")!=std::string::npos)invalid();
            RoutingPort port{line,tokens[2].text};
            for(std::size_t row=0,i=3;i<tokens.size()-1;++row,i+=9) {
                const auto& kind=tokens[i+1].text;
                if(tokens[i].text!=","||tokens[i+2].text!="("||tokens[i+4].text!=","||
                   tokens[i+6].text!=","||tokens[i+8].text!=")"||
                   (kind!="face"&&(kind!="axis"||row==0)))invalid();
                for(unsigned j=0;j<9;++j)if(tokens[i+j].quoted!=(j==3||j==5||j==7))invalid();
                if(tokens[i+3].text.empty()||tokens[i+5].text.empty())invalid();
                port.references[row]={kind,tokens[i+3].text,tokens[i+5].text,tokens[i+7].text};
            }
            if(std::ranges::any_of(data->ports,[&](const auto& other){return port.name==other.name;}))
                throw RelationError(line,1,"Routing port names must be unique.",port.name);
            data->ports.push_back(std::move(port));
            continue;
        }
        if(!first.quoted&&(first.text=="input"||first.text=="drive")&&tokens.size()>1&&
           !tokens[1].quoted&&tokens[1].text=="(") {
            const bool drive=first.text=="drive";
            const auto identifier=[](const Token& t) {
                return !t.quoted&&!t.text.empty()&&letter(t.text.front())&&
                    std::ranges::all_of(t.text,[](char c){return letter(c)||digit(c);})&&
                    !(t.text.size()>1&&t.text.front()=='d'&&std::ranges::all_of(t.text.substr(1),digit))&&
                    t.text!="color"&&t.text!="pi"&&t.text!="e"&&t.text!="true"&&t.text!="false";
            };
            const auto pos=drive?4:2;
            if(!blocks.empty()||tokens.size()!=(drive?10:6)||tokens.back().text!=")"||
               std::ranges::any_of(tokens.begin()+(drive?3:2),tokens.end(),&Token::quoted)||
               !identifier(tokens[pos])||tokens[pos+1].text!=","||
               (tokens[pos+2].text!="angle"&&tokens[pos+2].text!="length")||
               (drive&&(!tokens[2].quoted||tokens[2].text.empty()||tokens[3].text!=","||
                        tokens[7].text!=","||!identifier(tokens[8]))))
                throw RelationError(line,1,"Invalid component input or drive statement.");
            ComponentRelation link{line,drive?tokens[2].text:"",tokens[pos].text,drive?tokens[8].text:"",
                tokens[pos+2].text=="angle"?std::array{0,1,0}:std::array{1,0,0}};
            for(const auto& other:data->components)
                if(other.occurrence==link.occurrence&&other.input==link.input)
                    throw RelationError(line,1,"The target is assigned more than once.",link.input);
            data->components.push_back(std::move(link));
            continue;
        }
        std::vector<Guard> guards;
        for(const auto& block:blocks)
            for(std::size_t i=0;i<block.conditions.size();++i)
                guards.push_back({block.conditions[i],!block.otherwise&&i+1==block.conditions.size()});
        // A precondition has no assignment target. Keep require = ... legal
        // for existing documents with a parameter of that name.
        if(!first.quoted&&first.text=="require"&&tokens.size()>1&&!tokens[1].quoted&&tokens[1].text=="(") {
            if(tokens.size()<4||tokens.back().quoted||tokens.back().text!=")")throw RelationError(line,1,"Expected require(condition).");
            tokens.pop_back();
            auto check=ExpressionParser(tokens,2,line).parse();
            data->conditions.push_back(check);
            data->requirements.push_back({check,std::move(guards)});
            continue;
        }
        if(tokens.size()<3||first.quoted||!letter(first.text.front())||
           !std::ranges::all_of(first.text,[](char c){return letter(c)||digit(c);})||tokens[1].text!="="||tokens[1].quoted||
           first.text=="pi"||first.text=="e"||first.text=="true"||first.text=="false"||first.text=="and"||first.text=="or"||first.text=="not")
            throw RelationError(line,1,"Expected target = expression.");
        Assignment assignment{first.text,text,ExpressionParser(tokens,2,line).parse(),std::move(guards)};
        for(const auto& block:blocks)assignment.branches[block.id]=block.branch;
        for(const auto& other:data->assignments)if(other.target==assignment.target) {
            const bool exclusive=std::ranges::any_of(assignment.branches,[&](const auto& branch){const auto found=other.branches.find(branch.first);return found!=other.branches.end()&&found->second!=branch.second;});
            if(!exclusive)throw RelationError(line,1,"The target is assigned more than once.",first.text);
        }
        data->assignments.push_back(std::move(assignment));
    }
    if(!blocks.empty())throw RelationError(line,1,"Missing endif.");
    return data;
}

RelationProgram::RelationProgram(const std::string& source):data_(parse_program(source)) {}

namespace {
using Lookup=std::function<RelationValue(const std::string&)>;
bool guards_match(const std::vector<Guard>& guards,const Lookup& lookup,int decimals,double degrees) {
    return std::ranges::all_of(guards,[&](const Guard& guard){
        return truth(evaluate(guard.condition,lookup,decimals,degrees),*guard.condition)==guard.expected;
    });
}
const Assignment* active_assignment(const std::vector<const Assignment*>& rows,
        const Lookup& lookup,int decimals,double degrees) {
    for(const auto* row:rows)if(guards_match(row->guards,lookup,decimals,degrees))return row;
    return nullptr;
}

// Missing geometry, absent Family cells and unfinished edits are unknown in
// a catalogue. They must not be evaluated as zero or as the last saved value.
struct Unavailable {};
std::vector<CatalogueInput> input_hints(const RelationProgramData& program,
        const std::map<std::string,std::string>& row,const Lookup& lookup={},
        int decimals=3,double degrees=1,bool* requirements_met=nullptr) {
    std::vector<CatalogueInput> inputs;
    std::map<std::string,std::size_t> index;
    for(const auto& link:program.components)if(link.occurrence.empty()) {
        index.emplace(link.input,inputs.size());
        inputs.push_back({link.input,link.units[1]!=0});
    }
    const auto literal=[](const Node& n)->std::optional<double> {
        const bool sign=n->op=="unary-"||n->op=="unary+";
        const auto& v=sign?n->args.front():n;
        if(v->op!="literal"||!std::holds_alternative<double>(v->value.data))return {};
        return std::get<double>(v->value.data)*(n->op=="unary-"?-1.:1.);
    };
    // Resolve only direct input overrides of the form "if L > 0 / d12 = L".
    // Zero retains the authored Family dimension, including in older readers.
    std::map<std::string,int> assigned;
    for(const auto& a:program.assignments)++assigned[a.target];
    std::set<std::string> linked;
    for(const auto& a:program.assignments) {
        if(a.guards.size()!=1||!a.guards[0].expected||a.expression->op!="name"||
           a.target.size()<2||a.target[0]!='d'||!std::ranges::all_of(a.target.substr(1),digit))continue;
        const auto& guard=a.guards[0].condition;
        if(guard->op!=">"||guard->args[0]->op!="name"||literal(guard->args[1])!=0.||
           guard->args[0]->value.data!=a.expression->value.data)continue;
        const auto key=std::get<std::string>(a.expression->value.data);
        if(!index.contains(key))continue;
        auto& item=inputs[index.at(key)];
        // A single control driving several targets has no unique default.
        if(!linked.insert(key).second||assigned.at(a.target)!=1)item.default_dimension.clear();
        else item.default_dimension=a.target;
    }
    for(std::size_t i=0;i<inputs.size();++i) {
        const auto& key=inputs[i].default_dimension;
        if(!key.empty())index.emplace(key,i);
    }
    // Only conditions on fixed numeric columns are known while browsing.
    // Expressions depending on edits still require normal model evaluation.
    const auto matches=[&](const Guard& guard){
        const auto& n=guard.condition;
        if(n->op!="=="||n->args[0]->op!="name")return false;
        const auto& key=std::get<std::string>(n->args[0]->value.data);
        if(assigned.contains(key)||!row.contains(key))return false;
        const auto& text=row.at(key);
        const auto rhs=literal(n->args[1]);
        double value{};
        const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
        return rhs&&error==std::errc{}&&end==text.data()+text.size()&&std::isfinite(value)&&
            ((value==*rhs)==guard.expected);
    };
    const auto numeric=[&](const Node& n)->std::optional<double> {
        if(!lookup)return literal(n);
        try {
            const auto v=evaluate(n,lookup,decimals,degrees);
            if(auto x=std::get_if<double>(&v.data))return *x;
        } catch(const Unavailable&) {} catch(const RelationError&) {}
        return {};
    };
    std::set<std::size_t> restricted;
    const auto collect=[&](const auto& self,const Node& n,bool active)->void {
        if(n->op=="and"){for(const auto& arg:n->args)self(self,arg,active);return;}
        if(n->args.size()<2||n->args.front()->op!="name")return;
        const auto found=index.find(std::get<std::string>(n->args.front()->value.data));
        if(found==index.end())return;
        auto& item=inputs[found->second];
        if(n->op=="call:one_of")item.has_choices=true;
        if(!active)return;
        const auto value=numeric(n->args[1]);
        if(!value)return;
        if(n->op=="call:one_of") {
            std::vector<double> choices;
            for(std::size_t i=1;i<n->args.size();++i) {
                const auto option=numeric(n->args[i]);
                if(!option)return;
                if(std::ranges::find(choices,*option)==choices.end())choices.push_back(*option);
            }
            if(restricted.insert(found->second).second)item.choices=std::move(choices);
            else std::erase_if(item.choices,[&](double v){return std::ranges::find(choices,v)==choices.end();});
        } else if(n->op=="call:on_step"&&*value>0) {
            const auto origin=n->args.size()==3?numeric(n->args[2]):std::optional<double>{0};
            if(origin){item.increment=value;item.origin=origin;}
        } else if(n->op==">="||n->op==">") {
            if(!item.minimum||*value>*item.minimum) {
                item.minimum=value;
                item.minimum_exclusive=n->op==">";
            } else if(*value==*item.minimum&&n->op==">")item.minimum_exclusive=true;
        } else if(n->op=="<="||n->op=="<") {
            if(!item.maximum||*value<*item.maximum) {
                item.maximum=value;
                item.maximum_exclusive=n->op=="<";
            } else if(*value==*item.maximum&&n->op=="<")item.maximum_exclusive=true;
        }
    };
    for(const auto& rule:program.requirements) {
        bool active=false;
        if(!lookup)active=std::ranges::all_of(rule.guards,matches);
        else try {
            active=guards_match(rule.guards,lookup,decimals,degrees);
            if(active&&!truth(evaluate(rule.condition,lookup,decimals,degrees),*rule.condition))
                *requirements_met=false;
        } catch(const Unavailable&) {
            // The complete model is still checked by the normal evaluator.
        } catch(const RelationError&) {*requirements_met=false;}
        collect(collect,rule.condition,active);
    }
    if(lookup)for(auto& input:inputs) {
        std::ranges::sort(input.choices);
        std::erase_if(input.choices,[&](double v){
            return (input.minimum&&(v<*input.minimum||(input.minimum_exclusive&&v==*input.minimum)))||
                   (input.maximum&&(v>*input.maximum||(input.maximum_exclusive&&v==*input.maximum)))||
                   (input.increment&&!on_step(v,*input.increment,*input.origin));
        });
    }
    return inputs;
}
} // namespace

std::vector<CatalogueInput> catalogue_inputs(const std::string& source,
        const std::map<std::string,std::string>& row) {
    if(source.find("input")==std::string::npos)return {};
    return input_hints(*parse_program(source),row);
}

CatalogueProgram::CatalogueProgram(const std::string& source):program_(parse_program(source)) {}

CatalogueState CatalogueProgram::preview(const std::map<std::string,std::string>& parameters,
        const std::map<std::string,std::string>& row,int decimals,bool radians) const {
    CatalogueState state;
    const auto degrees=radians?180./std::numbers::pi:1.;
    std::map<std::string,RelationValue> original,cache;
    const auto read=[&](const auto& cells,bool dimension) {
        for(const auto& [key,text]:cells) {
            double value{};
            const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
            if(error==std::errc{}&&end==text.data()+text.size()&&std::isfinite(value))
                original[key]={value,{},true};
            else if(!dimension)original[key]={text};
        }
    };
    read(parameters,false);
    read(row,true);
    for(const auto& link:program_->components)if(link.occurrence.empty()) {
        auto it=original.find(link.input);
        if(it==original.end()||!std::holds_alternative<double>(it->second.data)) {
            original.erase(link.input);
            state.requirements_met=false;
        } else {
            it->second.units=link.units;
            it->second.literal=false;
        }
    }

    std::map<std::string,std::vector<const Assignment*>> definitions;
    for(const auto& a:program_->assignments)definitions[a.target].push_back(&a);
    // Evaluate only the active dependency chain. Cache failures too, so a
    // missing physical result cannot leak into a downstream text expression.
    std::set<std::string> attempted;
    int depth=0;
    const Lookup lookup=[&](const std::string& name)->RelationValue {
        if(auto it=cache.find(name);it!=cache.end())return it->second;
        if(depth>256||!attempted.insert(name).second)throw Unavailable{};
        struct Scope {int& depth;~Scope(){--depth;}} scope{depth};
        ++depth;
        if(auto it=definitions.find(name);it!=definitions.end()) {
            if(const auto* a=active_assignment(it->second,lookup,decimals,degrees)) {
                auto value=evaluate(a->expression,lookup,decimals,degrees);
                state.outputs[name]=relation_value_text(value,decimals);
                return cache[name]=std::move(value);
            }
        }
        if(auto it=original.find(name);it!=original.end())return cache[name]=it->second;
        throw Unavailable{};
    };
    for(const auto& [name,rows]:definitions) {
        try {static_cast<void>(lookup(name));}
        catch(const Unavailable&) {state.outputs[name]=std::nullopt;}
        catch(const RelationError&) {state.outputs[name]=std::nullopt;}
    }
    state.inputs=input_hints(*program_,row,lookup,decimals,degrees,&state.requirements_met);
    return state;
}

RelationProgram RelationProgram::without_missing_dimensions(const RelationInputs& inputs,std::vector<RelationError>* skipped) const {
    const auto missing=[&](const std::string& name){return name.size()>1&&name[0]=='d'&&std::ranges::all_of(name.substr(1),digit)&&!inputs.contains(name);};
    std::map<std::string,std::set<std::string>> dependencies;
    std::map<std::string,std::vector<std::string>> dependents;
    std::map<std::string,std::string> unavailable;
    std::vector<std::string> pending;
    for(const auto& row:data_->assignments) {
        auto& names_used=dependencies[row.target];names(row.expression,names_used);
        for(const auto& guard:row.guards)names(guard.condition,names_used);
        std::string absent=missing(row.target)?row.target:std::string{};
        for(const auto& name:names_used)if(missing(name)){absent=name;break;}
        if(!absent.empty()&&unavailable.emplace(row.target,absent).second)pending.push_back(row.target);
    }
    for(const auto& [target,used]:dependencies)for(const auto& name:used)dependents[name].push_back(target);
    for(std::size_t i=0;i<pending.size();++i) {
        const auto name=pending[i];
        for(const auto& target:dependents[name])if(unavailable.emplace(target,unavailable.at(name)).second)pending.push_back(target);
    }
    if(unavailable.empty())return *this;
    auto active=std::make_shared<RelationProgramData>();active->source=data_->source;
    active->requirements=data_->requirements;
    active->components=data_->components;
    for(const auto& link:data_->components)if(unavailable.contains(link.driver)||unavailable.contains(link.input))
        throw RelationError(link.line,1,"Unknown name.",unavailable.at(unavailable.contains(link.driver)?link.driver:link.input));
    std::set<Node> conditions;
    std::set<Node> guarded_conditions;
    for(const auto& row:data_->assignments)for(const auto& guard:row.guards)guarded_conditions.insert(guard.condition);
    for(const auto& check:data_->requirements) {
        std::set<std::string> used;
        names(check.condition,used);
        for(const auto& guard:check.guards) {
            names(guard.condition,used);
            guarded_conditions.erase(guard.condition);
        }
        // A missing driving dimension must not turn a check into a test of
        // the last published parameter value.
        for(const auto& name:used)if(unavailable.contains(name))
            fail(*check.condition,"Unknown name.",unavailable.at(name));
    }
    // Empty conditional blocks still carry independent validation. Disabling
    // an unrelated deleted dimension must not hide their misspelled names.
    for(const auto& condition:data_->conditions)if(!guarded_conditions.contains(condition)) {
        conditions.insert(condition);active->conditions.push_back(condition);
    }
    for(const auto& row:data_->assignments) {
        if(const auto issue=unavailable.find(row.target);issue!=unavailable.end()) {
            if(skipped)skipped->emplace_back(row.expression->line,row.expression->column,
                "This relation refers to an unavailable dimension and will be skipped.",issue->second);
            continue;
        }
        active->assignments.push_back(row);
        for(const auto& guard:row.guards)if(conditions.insert(guard.condition).second)active->conditions.push_back(guard.condition);
    }
    return RelationProgram(std::move(active));
}

void RelationProgram::validate(const RelationInputs& inputs) const {
    std::map<std::string,std::set<std::string>> graph;
    std::map<std::string,const Expr*> locations;
    for(const auto& a:data_->assignments){graph[a.target];locations[a.target]=a.expression.get();}
    for(const auto& condition:data_->conditions) {
        std::set<std::string> dependencies;names(condition,dependencies);
        for(const auto& name:dependencies)if(!graph.contains(name)&&!inputs.contains(name))fail(*condition,"Unknown name.",name);
    }
    for(const auto& a:data_->assignments) {
        const auto found=inputs.find(a.target);
        if((found!=inputs.end()&&!found->second.writable)||(a.target.size()>1&&a.target[0]=='d'&&std::ranges::all_of(a.target.substr(1),digit)&&found==inputs.end()))fail(*a.expression,"The target is not an editable dimension or parameter.",a.target);
        auto& dependencies=graph[a.target];names(a.expression,dependencies);
        for(const auto& guard:a.guards)names(guard.condition,dependencies);
        for(const auto& name:dependencies)if(!graph.contains(name)&&!inputs.contains(name))fail(*a.expression,"Unknown name.",name);
    }
    std::map<std::string,int> state;std::map<std::string,bool> physical;
    std::function<bool(const std::string&,int)> visit=[&](const std::string& name,int depth) {
        if(depth>256)fail(*locations.at(name),"Relation dependencies are too deep.");
        if(state[name]==1)fail(*locations.at(name),"Circular relation dependency.",name);
        if(state[name]==2)return physical[name];
        state[name]=1;bool calculated=false;
        for(const auto& dependency:graph[name]) {
            if(graph.contains(dependency))calculated|=visit(dependency,depth+1);
            else calculated|=inputs.at(dependency).calculated;
        }
        if(name.size()>1&&name[0]=='d'&&std::ranges::all_of(name.substr(1),digit)&&calculated)
            fail(*locations.at(name),"Calculated geometry cannot drive a dimension.",name);
        state[name]=2;return physical[name]=calculated;
    };
    for(const auto& [name,deps]:graph)static_cast<void>(visit(name,0));
    // Component inputs are evaluated before any geometry or placement. Check
    // guards and inactive assignments too, so no feedback can be hidden in if.
    std::set<std::string> independent;
    std::function<void(const std::string&,int)> check_driver=[&](const std::string& name,int line) {
        if(!independent.insert(name).second)return;
        if(!graph.contains(name)&&!inputs.contains(name))throw RelationError(line,1,"Unknown name.",name);
        if((name.size()>1&&name.front()=='d'&&std::ranges::all_of(name.substr(1),digit))||
           (inputs.contains(name)&&inputs.at(name).calculated)||name=="color")
            throw RelationError(line,1,"A component driver must be independent of geometry.",name);
        if(graph.contains(name))for(const auto& dep:graph.at(name))check_driver(dep,line);
    };
    for(const auto& link:data_->components) {
        if(!link.occurrence.empty())check_driver(link.driver,link.line);
        else {
            const auto found=inputs.find(link.input);
            if(found==inputs.end()||!found->second.writable||found->second.calculated||
               !std::holds_alternative<double>(found->second.value.data)||graph.contains(link.input))
                throw RelationError(link.line,1,"A component input needs an unassigned numeric parameter.",link.input);
        }
    }
    for(const auto& check:data_->requirements) {
        std::set<std::string> used;
        names(check.condition,used);
        for(const auto& guard:check.guards)names(guard.condition,used);
        for(const auto& name:used)if(graph.contains(name)?physical.at(name):inputs.at(name).calculated)
            fail(*check.condition,"A requirement cannot depend on calculated geometry.",name);
    }
}

std::string routing_port_statement(const RoutingPort& port) {
    auto line="port("+quote_relation_text(port.name);
    for(const auto& ref:port.references)if(!ref.kind.empty())
        line+=", "+ref.kind+"("+quote_relation_text(ref.owner_id)+", "+quote_relation_text(ref.semantic_key)+
              ", "+quote_relation_text(ref.instance_path)+")";
    return line+")";
}
const std::vector<RoutingPort>& RelationProgram::routing_ports() const {return data_->ports;}
const std::vector<ComponentRelation>& RelationProgram::component_relations() const {
    return data_->components;
}
std::map<std::string,RelationValue> RelationProgram::component_drivers(
        const RelationInputs& inputs,int decimals,double degrees_per_angle_unit) const {
    return evaluate_impl(inputs,decimals,false,degrees_per_angle_unit,false,true);
}
std::map<std::string,RelationValue> RelationProgram::evaluate(const RelationInputs& inputs,int decimals,bool dimensions_only,double degrees_per_angle_unit) const {
    return evaluate_impl(inputs,decimals,dimensions_only,degrees_per_angle_unit,false);
}
std::map<std::string,RelationValue> RelationProgram::evaluate_physical_parameters(const RelationInputs& inputs,int decimals,double degrees_per_angle_unit) const {
    return evaluate_impl(inputs,decimals,false,degrees_per_angle_unit,true);
}
std::map<std::string,RelationValue> RelationProgram::evaluate_impl(const RelationInputs& inputs,int decimals,bool dimensions_only,double degrees_per_angle_unit,bool physical_only,bool drivers_only) const {
    validate(inputs);
    if(decimals<0||decimals>12)throw RelationError(1,1,"Invalid rounding precision.");
    if(!(degrees_per_angle_unit>0)||!std::isfinite(degrees_per_angle_unit))throw RelationError(1,1,"Incompatible units.");
    std::map<std::string,std::vector<const Assignment*>> assignments;
    for(const auto& a:data_->assignments)assignments[a.target].push_back(&a);
    const auto dimension=[](const std::string& name){return name.size()>1&&name[0]=='d'&&std::ranges::all_of(name.substr(1),digit);};
    std::map<std::string,bool> physical;
    std::function<bool(const std::string&)> depends_on_physical=[&](const std::string& name) {
        if(physical.contains(name))return physical.at(name);
        if(dimension(name)||name=="color")return false; // Stored geometry/appearance owns this value.
        if(!assignments.contains(name))return inputs.at(name).calculated;
        bool result=false;
        for(const auto* row:assignments.at(name)) {
            std::set<std::string> dependencies;names(row->expression,dependencies);
            for(const auto& guard:row->guards)names(guard.condition,dependencies);
            for(const auto& dependency:dependencies)result=depends_on_physical(dependency)||result;
        }
        return physical[name]=result;
    };
    std::map<std::string,RelationValue> values,output;
    std::function<RelationValue(const std::string&)> lookup=[&](const std::string& name)->RelationValue {
        if(values.contains(name))return values.at(name);
        if(physical_only&&(dimension(name)||name=="color"))return values[name]=inputs.at(name).value;
        const auto definitions=assignments.find(name);
        if(definitions!=assignments.end())if(const auto* a=active_assignment(definitions->second,lookup,decimals,degrees_per_angle_unit)) {
            auto value=document::evaluate(a->expression,lookup,decimals,degrees_per_angle_unit);
            if(const auto target=inputs.find(name);target!=inputs.end()&&name.size()>1&&name[0]=='d'&&std::ranges::all_of(name.substr(1),digit)) {
                static_cast<void>(number(value,*a->expression));
                // Unit-free formulas, like numeric literals, use the target's
                // document unit. Quantified expressions must still match it.
                value.units=value.units==std::array<int,3>{}?target->second.value.units:
                    compatible(target->second.value,value,*a->expression);value.literal=false;
            }
            output[name]=value;return values[name]=value;
        }
        const auto original=inputs.find(name);
        if(original==inputs.end())fail(*definitions->second.front()->expression,"No active assignment or previous value.",name);
        return values[name]=original->second.value;
    };
    for(const auto& link:data_->components)if(link.occurrence.empty()) {
        auto typed=inputs.at(link.input).value;
        typed.units=link.units;typed.literal=false;
        values[link.input]=typed;
    }
    if(drivers_only) {
        std::map<std::string,RelationValue> drivers;
        for(const auto& link:data_->components)if(!link.occurrence.empty()) {
            auto value=lookup(link.driver);
            const auto* x=std::get_if<double>(&value.data);
            if(!x||!std::isfinite(*x)||(value.units!=std::array<int,3>{}&&value.units!=link.units)||
               (drivers.contains(link.driver)&&drivers.at(link.driver).units!=link.units))
                throw RelationError(link.line,1,"Incompatible units.",link.driver);
            value.units=link.units;value.literal=false;
            drivers[link.driver]=value;
        }
        return drivers;
    }
    if(!physical_only)for(const auto& check:data_->requirements) {
        const auto active=guards_match(check.guards,lookup,decimals,degrees_per_angle_unit);
        if(active&&!truth(document::evaluate(check.condition,lookup,decimals,degrees_per_angle_unit),*check.condition))
            fail(*check.condition,"The required condition is not satisfied.");
    }
    for(const auto& [name,rows]:assignments)if(physical_only?(name!="color"&&depends_on_physical(name)):(!dimensions_only||dimension(name)))static_cast<void>(lookup(name));
    if(physical_only)std::erase_if(output,[&](const auto& value){return value.first=="color"||!depends_on_physical(value.first);});
    return output;
}

namespace {
// Static quantity inference deliberately visits inactive/short-circuited paths.
// It does not execute division, roots or transcendental functions on model data.
RelationValue quantity_type(const Node& node,const std::function<RelationValue(const std::string&)>& lookup,double degrees_per_angle_unit) {
    const auto& e=*node;
    if(e.op=="literal")return e.value;
    if(e.op=="name")return lookup(std::get<std::string>(e.value.data));
    auto a=quantity_type(e.args.front(),lookup,degrees_per_angle_unit);
    if(e.op=="unarynot"){static_cast<void>(truth(a,e));return {false};}
    if(e.op=="unary+"||e.op=="unary-"){static_cast<void>(number(a,e));return a;}
    std::vector<RelationValue> args{a};
    for(std::size_t i=1;i<e.args.size();++i)args.push_back(quantity_type(e.args[i],lookup,degrees_per_angle_unit));
    RelationValue result{0.,a.units,a.literal};
    if(e.op.starts_with("call:")) {
        for(const auto& value:args)static_cast<void>(number(value,e));
        const auto fn=e.op.substr(5);
        if(fn=="on_step"||fn=="one_of") {check_numeric_arguments(args,e);return {false};}
        if(fn=="sqrt")for(auto& power:result.units){if(power%2)fail(e,"Incompatible units.");power/=2;}
        else if(fn=="min"||fn=="max")for(std::size_t i=1;i<args.size();++i){result.units=compatible(result,args[i],e);result.literal&=args[i].literal;}
        else if(fn=="round") {if(args.size()>1&&args[1].units!=std::array<int,3>{})fail(e,"Invalid rounding precision.");}
        else if(fn=="sin"||fn=="cos"||fn=="tan"||fn=="sind"||fn=="cosd"||fn=="tand") {
            if(a.units!=std::array<int,3>{}&&a.units!=std::array<int,3>{0,1,0})fail(e,"An angle is required.");
            result.units={};result.literal=false;
        } else if(fn=="atan2"||fn=="atan2d") {
            static_cast<void>(compatible(a,args[1],e));result.units={0,1,0};result.literal=false;
        } else if(fn!="abs"&&fn!="floor"&&fn!="ceil"&&fn!="sqrt"&&fn!="min"&&fn!="max"&&fn!="round") {
            if(a.units!=std::array<int,3>{})fail(e,"A dimensionless value is required.");
            result.units=fn.starts_with('a')?std::array<int,3>{0,1,0}:std::array<int,3>{};result.literal=false;
        }
    } else {
        const auto& b=args[1];
        if(e.op=="&")return {std::string{}};
        if(e.op=="and"||e.op=="or"){static_cast<void>(truth(a,e));static_cast<void>(truth(b,e));return {false};}
        if(e.op=="=="||e.op=="!="||e.op=="<"||e.op==">"||e.op=="<="||e.op==">=") {
            if(a.data.index()!=b.data.index())fail(e,"Incompatible value types.");
            if(std::holds_alternative<double>(a.data))static_cast<void>(compatible(a,b,e));return {false};
        }
        static_cast<void>(number(a,e));static_cast<void>(number(b,e));result.literal=a.literal&&b.literal;
        if(e.op=="+"||e.op=="-"||e.op=="%")result.units=compatible(a,b,e);
        else if(e.op=="*"||e.op=="/")for(int i=0;i<3;++i)result.units[i]=a.units[i]+(e.op=="*"?1:-1)*b.units[i];
        else {
            if(b.units!=std::array<int,3>{})fail(e,"A dimensionless value is required.");
            if(a.units!=std::array<int,3>{}) {
                std::set<std::string> dependencies;names(e.args[1],dependencies);
                if(!dependencies.empty())fail(e,"Cannot safely convert relation units.");
                const double exponent=number(document::evaluate(e.args[1],lookup,3,degrees_per_angle_unit),e);
                if(exponent!=std::floor(exponent)||std::abs(exponent)>16)fail(e,"Invalid quantity exponent.");
                for(int i=0;i<3;++i)result.units[i]=a.units[i]*static_cast<int>(exponent);
            }
        }
    }
    for(const auto power:result.units)if(std::abs(power)>64)fail(e,"Invalid quantity exponent.");
    return result;
}
bool dimension_name(const std::string& name) {
    return name.size()>1&&name[0]=='d'&&std::ranges::all_of(name.substr(1),digit);
}
std::string conversion_number(double value) {
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17)<<value;return out.str();
}
}
std::string RelationProgram::reexpress_values(const std::map<std::string,double>& factors) const {
    for(const auto& [name,factor]:factors)if(!std::isfinite(factor)||factor==0)
        throw RelationError(1,1,"Cannot safely convert relation units.");
    std::vector<std::size_t> offsets{0};
    for(std::size_t i=0;i<data_->source.size();++i)if(data_->source[i]=='\n')offsets.push_back(i+1);
    struct Edit {std::size_t offset,length;std::string text;};std::vector<Edit> edits;
    std::set<std::pair<int,int>> visited;
    std::function<void(const Node&)> reads=[&](const Node& node) {
        if(!visited.emplace(node->line,node->column).second)return;
        if(node->op=="name") {
            const auto& name=std::get<std::string>(node->value.data);
            if(const auto f=factors.find(name);f!=factors.end()&&f->second!=1)
                edits.push_back({offsets.at(node->line-1)+node->column-1,name.size(),"("+name+" / "+conversion_number(f->second)+")"});
        }
        for(const auto& arg:node->args)reads(arg);
    };
    for(const auto& condition:data_->conditions)reads(condition);
    for(const auto& assignment:data_->assignments) {
        reads(assignment.expression);
        if(const auto f=factors.find(assignment.target);f!=factors.end()&&f->second!=1) {
            const auto tokens=lex(assignment.source,assignment.expression->line);
            const auto start=offsets.at(assignment.expression->line-1);
            edits.push_back({start+tokens[2].column-1,0,"("});
            edits.push_back({start+tokens.back().end,0,") * "+conversion_number(f->second)});
        }
    }
    std::sort(edits.begin(),edits.end(),[](const auto& a,const auto& b){return a.offset!=b.offset?a.offset>b.offset:a.length>b.length;});
    auto result=data_->source;for(const auto& edit:edits)result.replace(edit.offset,edit.length,edit.text);
    static_cast<void>(RelationProgram(result));return result;
}

RelationUnitConversion RelationProgram::convert_units(const RelationInputs& inputs,const std::array<double,3>& factors,const std::set<std::string>& fixed_unit_names,double degrees_per_angle_unit) const {
    validate(inputs);
    if(!(degrees_per_angle_unit>0)||!std::isfinite(degrees_per_angle_unit))throw RelationError(1,1,"Cannot safely convert relation units.");
    for(const double factor:factors)if(!(factor>0)||!std::isfinite(factor))throw RelationError(1,1,"Cannot safely convert relation units.");
    std::map<std::string,std::vector<const Assignment*>> assignments;
    for(const auto& a:data_->assignments)assignments[a.target].push_back(&a);
    std::map<std::string,RelationValue> types;
    for(const auto& link:data_->components)if(link.occurrence.empty()) {
        auto type=inputs.at(link.input).value;
        type.units=link.units;type.literal=false;types[link.input]=type;
    }
    std::function<RelationValue(const std::string&)> lookup=[&](const std::string& name)->RelationValue {
        if(types.contains(name))return types.at(name);
        if(!assignments.contains(name))return inputs.at(name).value;
        std::optional<RelationValue> result;
        for(const auto* row:assignments.at(name)) {
            auto type=quantity_type(row->expression,lookup,degrees_per_angle_unit);
            if(dimension_name(name)) {
                const auto& target=inputs.at(name).value;static_cast<void>(number(type,*row->expression));
                type.units=type.units==std::array<int,3>{}?target.units:compatible(target,type,*row->expression);type.literal=false;
            }
            if(result&&(result->units!=type.units||result->data.index()!=type.data.index()||result->literal!=type.literal))
                fail(*row->expression,"Cannot safely convert relation units.",name);
            result=type;
            // A conditional parameter can fall back to its stored input value.
            // Different quantities there cannot be inferred from current values.
            if(!row->guards.empty()&&!dimension_name(name))if(const auto input=inputs.find(name);input!=inputs.end())
                if(input->second.value.units!=type.units||input->second.value.data.index()!=type.data.index())
                    fail(*row->expression,"Cannot safely convert relation units.",name);
        }
        return types[name]=*result;
    };
    for(const auto& [name,rows]:assignments)static_cast<void>(lookup(name));
    for(const auto& condition:data_->conditions)static_cast<void>(truth(quantity_type(condition,lookup,degrees_per_angle_unit),*condition));
    const auto factor_for=[&](const RelationValue& type,const Expr& location) {
        double scale=1;for(int i=0;i<3;++i)scale*=std::pow(factors[i],type.units[i]);
        if(!(scale>0)||!std::isfinite(scale))fail(location,"Cannot safely convert relation units.");return scale;
    };
    std::vector<std::size_t> line_offsets{0};
    for(std::size_t i=0;i<data_->source.size();++i)if(data_->source[i]=='\n')line_offsets.push_back(i+1);
    struct Edit {std::size_t offset{},length{};std::string text;int priority{};};std::vector<Edit> edits;
    std::set<std::pair<int,int>> visited;
    std::function<void(const Node&)> convert_names=[&](const Node& node) {
        if(!visited.emplace(node->line,node->column).second)return;
        if(node->op=="name") {
            const auto& name=std::get<std::string>(node->value.data);const double factor=fixed_unit_names.contains(name)?1.:factor_for(lookup(name),*node);
            if(factor!=1)edits.push_back({line_offsets.at(node->line-1)+node->column-1,name.size(),"("+name+" / "+conversion_number(factor)+")"});
        }
        if(factors[1]!=1&&node->op.starts_with("call:")) {
            const auto fn=node->op.substr(5);const auto line=line_offsets.at(node->line-1);
            const auto factor=conversion_number(factors[1]);
            if(fn=="sin"||fn=="cos"||fn=="tan"||fn=="sind"||fn=="cosd"||fn=="tand") {
                if(quantity_type(node->args.front(),lookup,degrees_per_angle_unit).units==std::array<int,3>{0,1,0}) {
                    // The surrounding converted expression still works in old
                    // numbers. Restore the new typed angle basis at the call.
                    edits.push_back({line+node->argument_begin,0,"("});
                    edits.push_back({line+node->call_close,0,") * "+factor});
                }
            } else if(fn=="asin"||fn=="acos"||fn=="atan"||fn=="asind"||fn=="acosd"||fn=="atand"||fn=="atan2"||fn=="atan2d") {
                // Inverse functions return a typed angle in the new document
                // unit. Recover old numbers before enclosing arithmetic.
                edits.push_back({line+node->column-1,0,"("});
                edits.push_back({line+node->call_end,0," / "+factor+")",1});
            }
        }
        for(const auto& arg:node->args)convert_names(arg);
    };
    RelationUnitConversion converted{data_->source,{}};
    for(const auto& link:data_->components) {
        const double factor=factors[link.units[1]?1:0];
        if(factor==1)continue;
        if(link.occurrence.empty())converted.outputs[link.input]={link.units,factor,link.line};
        else if(lookup(link.driver).units!=link.units)
            throw RelationError(link.line,1,"Cannot safely convert relation units.",link.driver);
    }
    for(const auto& condition:data_->conditions)convert_names(condition);
    for(const auto& a:data_->assignments) {
        const auto type=lookup(a.target);const double factor=fixed_unit_names.contains(a.target)?1.:factor_for(type,*a.expression);
        if(std::holds_alternative<double>(type.data))converted.outputs[a.target]={type.units,factor,a.expression->line};
        // A direct physical quantity already follows the document unit. Keep
        // its empty value valid until deferred analysis publishes the number.
        if(a.expression->op=="name"){
            const auto& name=std::get<std::string>(a.expression->value.data);
            if(const auto it=inputs.find(name);it!=inputs.end()&&it->second.calculated&&
                    !fixed_unit_names.contains(name)&&factor==factor_for(it->second.value,*a.expression))continue;
        }
        convert_names(a.expression);
        if(factor!=1) {
            const auto tokens=lex(a.source,a.expression->line);const auto start=line_offsets.at(a.expression->line-1);
            edits.push_back({start+tokens[2].column-1,0,"("});
            edits.push_back({start+tokens.back().end,0,") * "+conversion_number(factor)});
        }
    }
    std::sort(edits.begin(),edits.end(),[](const Edit& a,const Edit& b){return a.offset!=b.offset?a.offset>b.offset:a.length!=b.length?a.length>b.length:a.priority<b.priority;});
    for(const auto& edit:edits)converted.source.replace(edit.offset,edit.length,edit.text);
    // Conversion must produce a valid program within ordinary parser limits.
    RelationProgram(converted.source).validate(inputs);
    return converted;
}
std::map<std::string,std::string> RelationProgram::target_expressions() const {
    std::map<std::string,std::string> result;
    for(const auto& a:data_->assignments){if(!result[a.target].empty())result[a.target]+='\n';result[a.target]+=a.source;}
    return result;
}
std::string relation_value_text(const RelationValue& value,int decimals) {
    if(const auto p=std::get_if<std::string>(&value.data))return *p;
    if(const auto p=std::get_if<bool>(&value.data))return *p?"true":"false";
    std::ostringstream stream;stream.imbue(std::locale::classic());stream<<std::fixed<<std::setprecision(std::clamp(decimals,0,12))<<std::get<double>(value.data);
    auto text=stream.str();if(text.find('.')!=std::string::npos){while(text.back()=='0')text.pop_back();if(text.back()=='.')text.pop_back();}return text;
}
std::string quote_relation_text(const std::string& text) {
    std::string result="\"";
    for(char c:text){if(c=='"'||c=='\\'){result+='\\';result+=c;}else if(c=='\n')result+="\\n";else if(c=='\r')result+="\\r";else if(c=='\t')result+="\\t";else result+=c;}
    return result+'"';
}
#include "relation_function.inc"
} // namespace zima::document
