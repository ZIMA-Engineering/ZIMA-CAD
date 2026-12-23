// SPDX-License-Identifier: GPL-3.0-or-later
#include "mcp_automation.hpp"
#include <QJsonDocument>
#include <QRegularExpression>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <zima/workspace/reference_sources.hpp>
#include <zima/workspace/assembly_collisions.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/material_library.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/family_operations.hpp>
#include "mcp_snapshot.inc"
#include <zima/workspace/history_policy.hpp>
#include <zima/workspace/history_operations.hpp>

namespace zima::cli {
namespace {
using Json=McpJson;
using Clock=std::chrono::steady_clock;
using State=workspace::DocumentState;
using Reply=CadAi::CommandSession::Reply;
Json parse(const QJsonObject& o){return Json::parse(QJsonDocument(o).toJson(QJsonDocument::Compact).toStdString());}
QJsonObject qt(const Json& j){return QJsonDocument::fromJson(QByteArray::fromStdString(j.dump())).object();}
Json failure(const std::string& code){return {{"ok",false},{"code",code}};}
using OriginalIds=std::set<std::tuple<std::string,std::string,std::string,std::string>>;
OriginalIds original_ids(const workspace::Workspace& w,const std::string& generic_id){
    OriginalIds ids;
    // Family members reidentify the document's own Origin. Compare that one
    // owner in the generic's namespace, keeping every feature and path exact.
    const auto& id=w.active_document_id();
    const auto* part=w.open_part(id);
    const bool member=part&&part->session.document().family.parent_id==generic_id;
    const auto origin=id+":origin",generic_origin=generic_id+":origin";
    workspace::visit_original_references(w,w.active_document_id(),[&](const auto& geometry,const auto& frame){
        auto add=[&](const char* kind,const auto& ref){
            if(!ref.valid())return;
            auto path=frame.path(ref.instance_path);
            const auto& owner=member&&path.empty()&&ref.owner_id==origin?generic_origin:ref.owner_id;
            ids.emplace(kind,owner,ref.semantic_key,std::move(path));
        };
        for(auto& f:geometry.triangle_references)add("face",f);
        for(auto& e:geometry.edges)add("edge",e.reference);
        for(auto& v:geometry.points)add("point",v.reference);
        for(auto& a:geometry.axes)add("axis",a.reference);
        return true;
    });
    return ids;
}
struct Definition { const char* name;const char* description; };
constexpr Definition definitions[]={
    {"cad_catalog","Query bundled part, table, material, bearing or fastener records. All dimensions in mm. Search names and use returned paths for open."},
    {"cad_components","Page occurrences by search or source. Pass instance_path for a native transform, point conversion and direct occurrence DOF. Set collisions=true to inspect overlaps in the last calculated Assembly."},
    {"cad_script","Bounded JSON program. Use set/value, repeat/index/do, if/then/else, call, assert, or a CAD command. Results use $id.field. Native topology and validation queries are allowed."},
    {"cad_batch","Run ordered in-memory CAD commands on one document. Use $id.field to reuse results. Atomic by default."},
    {"cad_checkpoint","Remember the current document state by name."},
    {"cad_checkpoint_list","List session checkpoints."},
    {"cad_checkpoint_delete","Forget a named checkpoint."},
    {"cad_restore","Restore a checkpoint of the same active document as one edit."},
    {"cad_validate","Inspect calculated Part geometry and check expectations."},
    {"cad_dry_run","Evaluate a batch or command without committing."},
    {"cad_snapshot","Return PNG views of the calculated model. Specify views such as ISO, FRONT, TOP or camera vectors."},
    {"cad_diagnose","Trial a command privately. Isolate edge routes and probe feasible fillet radii within a budget."},
    {"cad_parametric_test","Regenerate up to 256 isolated dimension combinations or native Family Table instances. Report validity and reference identity."},
    {"cad_topology","Use only native_reference for modelling. A fragment identifies a measured result at a history boundary. Owner and key filter originals."},
    {"cad_dependencies","List native history prerequisites, dependents and references. Optional what_if runs privately."},
    {"cad_delta","Compare current state to a checkpoint or a retained revision."}
};
std::uint64_t revision(const State& s){
    return std::visit([](const auto& x){
        if constexpr(requires{x.session;})return x.session.revision();
        else return x.revision();
    },s);
}
std::shared_ptr<const int> identity(const State& s){
    return std::visit([](const auto& v){return v.runtime_identity;},s);
}
State snapshot_state(const State& s){
    return std::visit([](const auto& x)->State{
        using T=std::decay_t<decltype(x)>;
        if constexpr(std::is_same_v<T,workspace::DrawingState>){
            workspace::DrawingState copy(x.document(),x.path);
            copy.runtime_identity=x.runtime_identity;
            return copy;
        }else{
            T copy{x.session.current_state_copy(),x.path};
            copy.runtime_identity=x.runtime_identity;
            if constexpr(std::is_same_v<T,workspace::AssemblyState>)copy.calculated_branches=x.calculated_branches;
            return copy;
        }
    },s);
}
// Reuse the pre-edit session to retain its ordinary saved state and Undo chain.
void publish(State& dest,const State& source){
    if(identity(dest)!=identity(source))throw std::invalid_argument("document_changed");
    std::visit([&](auto& live){
        using T=std::decay_t<decltype(live)>;
        const auto& src=std::get<T>(source);
        if constexpr(std::is_same_v<T,workspace::PartState>){
            live.session.commit(src.session.document(),src.session.calculated_boundaries());
            live.source_geometry.reset();
        }else if constexpr(std::is_same_v<T,workspace::AssemblyState>){
            live.session.commit(src.session.document());
            live.calculated_branches=src.calculated_branches;
        }else live.commit(src.document());
    },dest);
}
void resolve(Json& v,const Json& values,std::size_t& remaining,int depth=0){
    if(depth>32)throw std::invalid_argument("expression_depth");
    if(v.is_string()){
        auto text=v.get<std::string>();
        if(!text.starts_with("$"))return;
        if(text.starts_with("$$")){v=text.substr(1);return;}
        const Json* current=&values;
        std::size_t start=1;
        for(;;){
            auto next=text.find('.',start);
            auto key=text.substr(start,next-start);
            if(current->is_array()&&!key.empty()&&key.find_first_not_of("0123456789")==std::string::npos&&key.size()<9)
                current=&current->at(std::stoul(key));
            else if(current->contains(key))current=&current->at(key);
            else throw std::invalid_argument("missing_result");
            if(next==std::string::npos)break;
            start=next+1;
        }
        const auto size=current->dump().size();
        if(size>remaining)throw std::invalid_argument("expression_limit");
        remaining-=size;
        v=*current;
    }else if(v.is_structured()){
        for(auto& child:v)resolve(child,values,remaining,depth+1);
        if(v.is_object()&&v.contains("$at")){
            const auto& a=v.at("$at");
            if(v.size()!=1||!a.is_array()||a.size()!=2||!a[0].is_array()||!a[1].is_number_integer())
                throw std::invalid_argument("invalid_index");
            Json result=a[0].at(a[1].get<std::size_t>());
            v=std::move(result);
        }else if(v.is_object()&&v.contains("$compare")){
            const auto& a=v.at("$compare");
            if(v.size()!=1||!a.is_array()||a.size()!=3)throw std::invalid_argument("invalid_comparison");
            const auto& op=a[0];
            bool b;
            if(op=="==")b=a[1]==a[2];else if(op=="!=")b=a[1]!=a[2];
            else if(!a[1].is_number()||!a[2].is_number())throw std::invalid_argument("invalid_comparison");
            else if(op=="<")b=a[1]<a[2];else if(op==">")b=a[1]>a[2];
            else if(op=="<=")b=a[1]<=a[2];else if(op==">=")b=a[1]>=a[2];
            else throw std::invalid_argument("invalid_comparison");
            v=b;
        }else if(v.is_object()&&v.contains("$math")){
            auto& e=v.at("$math");
            if(v.size()!=1||!e.is_array()||e.size()<2||e.size()>3)throw std::invalid_argument("invalid_math");
            const auto op=e.at(0).get<std::string>();
            const auto x=e.at(1).get<double>();
            double r;
            if(e.size()==3){
                const double y=e.at(2).get<double>();
                if(op=="+")r=x+y;else if(op=="-")r=x-y;else if(op=="*")r=x*y;
                else if(op=="/"&&y!=0)r=x/y;else if(op=="pow")r=std::pow(x,y);
                else throw std::invalid_argument("invalid_math");
            }else if(op=="sin")r=std::sin(x);else if(op=="cos")r=std::cos(x);
            else if(op=="sqrt")r=std::sqrt(x);else if(op=="abs")r=std::abs(x);
            else throw std::invalid_argument("invalid_math");
            if(!std::isfinite(r))throw std::invalid_argument("invalid_math");
            v=r;
        }
    }
}
}
McpAutomation::McpAutomation(workspace::Workspace& ws,CadAi::CommandSession& session,bool writable,const Settings& settings)
    :ws_(ws),session_(session),writable_(writable){
    if(!settings.config_layers.empty())config_=settings.config_layers.front().parent_path();
}
void McpAutomation::publish_edit(workspace::DocumentState& live,const workspace::DocumentState& updated){
    publish(live,updated);
}
bool McpAutomation::handles(const QString& name){
    return std::ranges::any_of(definitions,[&](auto d){return name==d.name;});
}
QJsonArray McpAutomation::tools(bool modern){
    QJsonArray out;
    for(auto d:definitions){
        QJsonObject props;
        QJsonArray required;
        auto prop=[&](QString key,QString type){props[key]=QJsonObject{{"type",type}};};
        if(modern){prop("workspace","string");required.append("workspace");}
        const QString name(d.name);
        if(name=="cad_batch"||name=="cad_dry_run"||name=="cad_script"){
            props["commands"]=QJsonObject{{"type","array"},{"items",QJsonObject{{"type","object"}}}};
            if(name=="cad_script"){
                prop("functions","object");prop("timeout_ms","integer");required.append("commands");
            }else if(name=="cad_batch")required.append("commands");
            else {prop("command","string");prop("arguments","object");}
            for(auto key:{"atomic","rollback_on_error","dry_run"})prop(key,"boolean");
            for(auto key:{"response","regenerate"})prop(key,"string");
            prop("preview","object");prop("variables","object");prop("expected_revision","integer");
        }
        if(name=="cad_checkpoint"||name=="cad_restore"||name=="cad_checkpoint_delete"){
            prop("name","string");required.append("name");
        }
        if(name=="cad_validate"||name=="cad_batch"||name=="cad_dry_run"||name=="cad_script"){
            prop("expect","object");prop("level","string");prop("max_tolerance_mm","number");
        }
        if(name=="cad_snapshot"){
            prop("views","array");prop("width","integer");prop("height","integer");prop("wire","boolean");
            prop("owner","string");prop("instance_path","string");prop("highlight","string");prop("transparent","boolean");
        }
        if(name=="cad_diagnose"){
            prop("command","string");prop("arguments","object");prop("max_trials","integer");prop("timeout_ms","integer");
            required.append("command");required.append("arguments");
        }
        if(name=="cad_parametric_test"){
            prop("parameters","object");prop("instances","array");prop("combination_mode","string");
            prop("restore_original","boolean");prop("validate_references","boolean");prop("expect","object");
            prop("level","string");prop("timeout_ms","integer");prop("limit","integer");prop("offset","integer");
        }
        if(name=="cad_catalog"||name=="cad_components"){
            prop("search","string");prop("limit","integer");prop("offset","integer");
            if(name=="cad_catalog"){
                prop("kind","string");required.append("kind");
                for(auto key:{"bore_mm","outside_mm","width_mm","thread_mm","length_mm"})prop(key,"number");
            }else{
                prop("source","string");prop("instance_path","string");prop("point","array");
                prop("inverse","boolean");prop("recursive","boolean");prop("collisions","boolean");
            }
        }
        if(name=="cad_dependencies"){
            prop("object","string");required.append("object");prop("what_if","object");
        }
        if(name=="cad_topology"){
            for(auto key:{"kind","scope","type","owner","key","instance_path","sort"})prop(key,"string");
            for(auto key:{"normal","axis","direction","nearest","axis_point"})prop(key,"array");
            for(auto key:{"tolerance_mm","diameter_mm","radius_mm","min_length_mm"})prop(key,"number");
            for(auto key:{"boundary","offset","limit"})prop(key,"integer");
            prop("adjacent","boolean");prop("fragment","object");
        }
        if(name=="cad_delta"){prop("checkpoint","string");prop("since_revision","integer");}
        out.append(QJsonObject{{"name",name},{"description",d.description},{"inputSchema",QJsonObject{
            {"type","object"},{"properties",props},{"required",required},{"additionalProperties",false}}}});
    }
    return out;
}
McpJson McpAutomation::invoke(const std::string& name,const Json& args){
    auto r=session_.call("cad_command",qt({{"command",name},{"arguments",args},{"reason","MCP"}}));
    auto data=parse(r.data);
    data["ok"]=r.success;
    return data;
}

McpJson McpAutomation::state() const{
    const auto id=ws_.active_document_id();
    auto* active=ws_.find(id);
    if(!active)return Json::object();
    Json out={{"document",id},{"revision",revision(*active)},{"items",Json::object()},{"errors",Json::object()}};
    if(auto* part=ws_.open_part(id)){
        const auto& d=part->session.document();
        out["type"]="part";
        for(const auto& entry:d.history_order)out["items"][entry.id]=workspace::part_history_suppressed(d,entry.id);
        for(const auto& h:d.history)out["items"][h.id]={h.name,workspace::part_history_suppressed(d,h.id),h.feature.sides[0].length,h.feature.sides[1].length};
        out["active_body"]=d.body_history.active_body_id();
        out["body_count"]=d.body_history.order().size();
        const auto& results=part->session.calculated_boundaries();
        if(!results.empty()){
            const auto& body=results.back();
            out["errors"]=body.calculation_errors;
            if(body.physical_properties_current){
                out["volume_mm3"]=body.volume;
                out["area_mm2"]=body.surface_area;
                if(auto rho=document::material_density_kg_mm3(d))out["mass_kg"]=body.volume * *rho;
            }
        }
    }else if(auto* assembly=ws_.open_assembly(id)){
        out["type"]="assembly";
        auto& components=assembly->session.document().components;
        out["components"]=components.size();
        for(const auto& item:components){
            auto& p=item.placement;
            out["items"][item.occurrence_id]={item.source_document_id,item.name,item.suppressed,p.x,p.y,p.z,
                p.rotation_x,p.rotation_y,p.rotation_z,item.bom_ignore_variant,item.placement_valid};
        }
    }else out["type"]="drawing";
    out["occurrence"]=ws_.active_occurrence_path();
    out["units"]="mm";
    return out;
}
McpJson McpAutomation::compare(const Json& old,const Json& current)const{
    Json delta={{"document",current.at("document")},{"revision",current.at("revision")},
                {"from",old.value("revision",0)},{"added",Json::array()},{"removed",Json::array()},
                {"changed",Json::array()},{"new_errors",Json::object()},{"resolved",Json::array()}};
    if(old.contains("document")&&old.at("document")!=current.at("document"))throw std::invalid_argument("document_changed");
    auto items=old.value("items",Json::object()),errors=old.value("errors",Json::object());
    for(const auto& [key,v]:current.at("items").items()){
        if(!items.contains(key))delta["added"].push_back(key);
        else if(items.at(key)!=v)delta["changed"].push_back(key);
    }
    for(const auto& [key,v]:items.items())if(!current.at("items").contains(key))delta["removed"].push_back(key);
    for(const auto& [key,v]:current.at("errors").items())
        if(!errors.contains(key)||errors.at(key)!=v)delta["new_errors"][key]=v;
    for(const auto& [key,v]:errors.items())if(!current.at("errors").contains(key))delta["resolved"].push_back(key);
    for(auto key:{"volume_mm3","mass_kg","solid_count","area_mm2","components","body_count"})
        if(current.contains(key)&&old.contains(key))delta[key]=current.at(key).get<double>()-old.at(key).get<double>();
    return delta;
}
McpJson McpAutomation::inspect(const Json& args) const{
    auto report=measure_model(ws_,args);
    report["unmet"]=check_expectations(report,args.value("expect",Json::object()));
    report["ok"]=report["unmet"].empty();
    if(!report.at("ok").get<bool>())report["code"]="expectation_failed";
    return report;
}
void McpAutomation::record_command(const QJsonObject&,const Reply& reply){
    if(!reply.success)return;
    const auto now=state();
    if(now.empty())return;
    if(!recent_.empty()&&recent_.back()==now)return;
    if(recent_.size()>=32)recent_.pop_front();
    recent_.push_back(now);
}
McpJson McpAutomation::checkpoint(const std::string& tool,const Json& args){
    if(tool=="cad_checkpoint_list"){
        Json list=Json::array();
        for(auto& [key,cp]:checkpoints_)list.push_back({{"name",key},{"document",cp.report.at("document")},{"revision",cp.report.at("revision")}});
        return {{"ok",true},{"checkpoints",list}};
    }
    auto& id=ws_.active_document_id();
    auto* live=ws_.find(id);
    if(tool=="cad_delta"&&args.contains("since_revision")){
        auto r=args.at("since_revision").get<std::uint64_t>();
        for(auto it=recent_.rbegin();it!=recent_.rend();++it)
            if(it->at("document")==id&&it->at("revision")==r)return compare(*it,state());
        return failure("revision_unavailable");
    }
    auto key=args.at(tool=="cad_delta"?"checkpoint":"name").get<std::string>();
    if(key.empty()||key.size()>96)return failure("invalid_name");
    auto it=checkpoints_.find(key);
    if(tool=="cad_checkpoint_delete"){
        if(!checkpoints_.erase(key))return failure("checkpoint_missing");
        return {{"ok",true}};
    }
    if(!live)return failure("no_document");
    if(tool=="cad_checkpoint"){
        if(it!=checkpoints_.end())return failure("duplicate_checkpoint");
        if(checkpoints_.size()>=16)return failure("checkpoint_limit");
        checkpoints_.emplace(key,Checkpoint{snapshot_state(*live),ws_.active_occurrence_path(),ws_.displayed_document_id(),state()});
        return {{"ok",true},{"name",key},{"revision",revision(*live)}};
    }
    if(it==checkpoints_.end())return failure("checkpoint_missing");
    auto& cp=it->second;
    if(cp.report.at("document")!=id||identity(cp.state)!=identity(*live))return failure("document_changed");
    if(tool=="cad_delta")return compare(cp.report,state());
    if(!writable_||!session_.can_restore_active()||ws_.part_read_only(id)||cp.occurrence!=ws_.active_occurrence_path()||cp.displayed!=ws_.displayed_document_id())
        return failure("access_denied");
    if(cp.report.at("revision")==revision(*live))return {{"ok",true},{"changed",false}};
    State next=*live;
    publish(next,cp.state);
    *live=std::move(next);
    session_.resync_workspace();
    return {{"ok",true},{"revision",revision(*live)},{"changed",true}};
}

McpJson McpAutomation::dependencies(const Json& args){
    const auto& id=ws_.active_document_id();
    const auto target=args.at("object").get<std::string>();
    const auto* part=ws_.open_part(id);
    if(!part)return invoke("component.dependencies",{{"instance_path",target}});
    auto& d=part->session.document();
    const auto graph=workspace::part_history_dependency_graph(d);
    Json parents=Json::array(),children=Json::array(),refs=Json::array();
    if(!graph.owners.contains(target))return failure("unknown_object");
    const auto& root=graph.owners.at(target);
    for(auto& [a,b]:graph.edges){
        if(a==root)children.push_back(b);
        if(b==root)parents.push_back(a);
    }
    for(auto& [consumer,path,owner,key]:graph.references)
        if(consumer==root)refs.push_back({{"owner",owner},{"key",key},{"instance_path",path}});
    auto upstream=workspace::part_history_dependency_closure(d,root,false);
    auto downstream=workspace::part_history_dependency_closure(d,root,true);
    upstream.erase(root);downstream.erase(root);
    Json out={{"object",root},{"parents",parents},{"children",children},{"ancestors",upstream},
        {"dependents",downstream},{"references",refs}};
    if(args.contains("what_if")){
        const auto& trial=args.at("what_if");
        if(!trial.is_object())return failure("invalid_what_if");
        out["trial"]=run("cad_dry_run",trial);
        out["ok"]=out["trial"]["ok"];
    }
    return out;
}

McpJson McpAutomation::diagnose(const Json& args){
    const auto limit=args.value("max_trials",12);
    const auto time=args.value("timeout_ms",3000);
    if(limit<1||limit>64||time<1||time>30000)return failure("invalid_budget");
    const auto start=Clock::now();
    const auto cmd=args.at("command").get<std::string>();
    const auto input=args.at("arguments");
    int count=0;
    auto available=[&]{return count<limit&&Clock::now()-start<std::chrono::milliseconds(time);};
    auto trial=[&](const Json& data){
        ++count;
        return run("cad_dry_run",{{"command",cmd},{"arguments",data},{"response","minimal"},{"expect",{{"valid",true}}}});
    };
    Json out={{"result",trial(input)}};
    if(!out.at("result").at("ok").get<bool>()&&(cmd=="fillet.create"||cmd=="chamfer.create")&&input.contains("routes")){
        auto& routes=input.at("routes");
        Json cases=Json::array();
        for(std::size_t i=0;i<routes.size()&&available();++i){
            auto& edges=routes.at(i).at("edges");
            for(std::size_t j=0;j<edges.size()&&available();++j){
                auto single=input;
                single["routes"]=Json::array({routes.at(i)});
                single["routes"][0]["edges"]=Json::array({edges.at(j)});
                auto r=trial(single);
                cases.push_back({{"route",i},{"edge",j},{"ok",r.at("ok")},{"code",r.value("code","ok")}});
            }
        }
        out["isolated"]=std::move(cases);
        if(cmd=="fillet.create"&&input.value("radius_mm",0.)>0){
            auto data=input;
            double hi=input.at("radius_mm"),lo=0;
            for(int i=0;i<10&&available();++i){
                const auto r=(lo+hi)*.5;
                data["radius_mm"]=r;
                if(trial(data).at("ok").get<bool>())lo=r;else hi=r;
            }
            if(lo>0)out["tested_radius_mm"]=lo;
        }
    }
    out["trials"]=count;out["budget_exhausted"]=!available();out["committed"]=false;
    return out;
}

McpJson McpAutomation::parametric(const Json& args){
    const auto id=ws_.active_document_id();
    auto* part=ws_.open_part(id);
    if(!part)return failure("part_required");
    auto& session=part->session;
    const auto& original=session.document();
    if(!args.value("restore_original",true))return failure("private_trials_only");
    const auto start=Clock::now();
    const int limit=args.value("timeout_ms",30000);
    if(limit<1||limit>120000)return failure("invalid_budget");
    const auto family=workspace::family_table(ws_,id);
    const auto available=workspace::family_references(ws_,id);
    Json variants=Json::array();
    std::map<std::string,document::FamilyColumn> bindings;
    if(args.contains("parameters")){
        const auto& axes=args.at("parameters");
        if(!axes.is_object()||axes.empty()||axes.size()>16||args.contains("instances"))return failure("invalid_parameters");
        const auto mode=args.value("combination_mode","all");
        if(mode!="all"&&mode!="zip")return failure("invalid_combination");
        variants.push_back(Json::object());
        for(const auto& [key,values]:axes.items()){
            if(!values.is_array()||values.empty()||values.size()>256)return failure("invalid_values");
            std::vector<document::FamilyColumn> candidates;
            if(auto it=family.bindings.find(key);it!=family.bindings.end()&&it->second.kind=="dimension")
                candidates.push_back(it->second);
            else for(auto& ref:available){
                auto& b=ref.binding;
                if(b.kind=="dimension"&&(key==ref.name||key==b.semantic_key||key==b.owner_id+"/"+b.semantic_key))candidates.push_back(b);
            }
            if(candidates.size()!=1)return {{"ok",false},{"code",candidates.empty()?"unknown_dimension":"ambiguous_dimension"},{"parameter",key}};
            for(auto& [other,b]:bindings)if(b==candidates.front())return failure("duplicate_dimension");
            bindings[key]=candidates.front();
            for(auto& v:values)if(!v.is_number())return failure("invalid_value");
            if(mode=="zip"){
                if(bindings.size()==1)variants=std::vector<Json>(values.size(),Json::object());
                if(variants.size()!=values.size())return failure("unequal_axes");
                for(std::size_t i=0;i<values.size();++i)variants[i][key]=values[i];
            }else{
                if(variants.size()*values.size()>256)return failure("combination_limit");
                Json product=Json::array();
                for(auto& row:variants)for(auto& v:values){auto copy=row;copy[key]=v;product.push_back(std::move(copy));}
                variants=std::move(product);
            }
        }
    }else{
        if(args.contains("instances"))variants=args.at("instances");
        else for(auto& row:family.instances)variants.push_back(row.name);
        if(!variants.is_array()||variants.empty()||variants.size()>256)return failure("invalid_instances");
        for(auto& row:variants)
            if(!row.is_string()||std::ranges::find(family.instances,row.get<std::string>(),&document::FamilyInstance::name)==family.instances.end())
                return failure("unknown_instance");
    }
    const auto references=workspace::part_history_dependency_graph(original).references;
    const auto validate_refs=args.value("validate_references",true);
    const auto source_ids=validate_refs?original_ids(ws_,id):OriginalIds{};
    int passed=0;
    Json results=Json::array();
    for(auto& values:variants){
        if(progress&&!progress(static_cast<int>(results.size())))return failure("cancelled");
        if(Clock::now()-start>=std::chrono::milliseconds(limit))break;
        const auto t=Clock::now();
        Json row={{"input",values},{"ok",false}};
        try{
            workspace::Workspace isolated;
            kernel::OcctKernel engine;
            if(values.is_string()){
                auto base=original;
                base.family.evaluated.clear();
                isolated.add_part(std::move(base),session.calculated_boundaries());
                auto generated=workspace::open_family_instance(isolated,engine,id,values.get<std::string>(),true);
                isolated.activate(generated);
            }else{
                auto candidate=original;
                for(auto& [key,v]:values.items())
                    if(!workspace::assign_driving_dimension(candidate,bindings.at(key),v.get<double>()))
                        throw std::invalid_argument("unresolved_dimension");
                auto bodies=workspace::calculate_part_with_resolved_references(engine,candidate,&session.calculated_boundaries());
                isolated.add_part(std::move(candidate),std::move(bodies));
                isolated.activate(id);
            }
            auto check=measure_model(isolated,args);
            auto unmet=check_expectations(check,args.value("expect",Json::object()));
            bool valid=check.at("valid").get<bool>()&&unmet.empty();
            if(validate_refs){
                auto* item=isolated.open_part(isolated.active_document_id());
                const auto current=workspace::part_history_dependency_graph(item->session.document()).references;
                const auto ids=original_ids(isolated,id);
                std::size_t missing=0;
                for(auto& source:source_ids)if(!ids.contains(source)){
                    if(++missing<=8)row["missing_ids"].push_back(source);
                }
                row["missing_originals"]=missing;
                const bool stable=current==references&&missing==0;
                row["stable_references"]=stable;
                valid=valid&&stable;
            }
            row["ok"]=valid;
            for(auto k:{"volume_mm3","solid_count","bounding_box_mm","failed_features"})if(check.contains(k))row[k]=check.at(k);
            if(!valid){row["errors"]=check.at("errors");row["unmet"]=unmet;}
            else ++passed;
        }catch(const std::exception& e){row["code"]="variant_failed";row["detail"]=std::string(e.what()).substr(0,320);}
        catch(...){row["code"]="geometry_failed";}
        row["ms"]=std::chrono::duration<double,std::milli>(Clock::now()-t).count();
        results.push_back(std::move(row));
    }
    const auto offset=args.value("offset",0u),page_size=args.value("limit",32u);
    if(!page_size||page_size>64||offset>results.size())return failure("invalid_page");
    Json page=Json::array();
    for(std::size_t i=offset;i<results.size()&&page.size()<page_size;++i)page.push_back(std::move(results[i]));
    return {{"ok",passed==variants.size()},{"passed",passed},{"tested",results.size()},{"requested",variants.size()},{"checked_originals",source_ids.size()},
       {"budget_exhausted",results.size()!=variants.size()},{"revision",session.revision()},{"committed",false},
       {"cases",page},{"elapsed_ms",std::chrono::duration<double,std::milli>(Clock::now()-start).count()}};
}

// Scan only the configured factory root. No client-supplied path is opened.
McpJson McpAutomation::catalogue(const Json& q) const{
    namespace fs=std::filesystem;
    const auto kind=q.at("kind").get<std::string>();
    const bool bearings=kind=="bearing",materials=kind=="material",fasteners=kind=="fastener";
    if(!bearings&&!materials&&!fasteners&&kind!="part"&&kind!="table")return failure("invalid_kind");
    if(config_.empty())return failure("missing_configuration");
    auto base=materials?config_/"materials":config_/"lib"/"02-ENGINEERING-TABLES";
    if(bearings)base/="09-BEARINGS";
    if(fasteners)base/="05-FASTENERS";
    if(!fs::is_directory(base))return failure("catalogue_missing");
    const auto term=QString::fromStdString(q.value("search","")).trimmed();
    const auto limit=q.value("limit",12u),offset=q.value("offset",0u);
    if(limit<1||limit>64||term.size()>150)return failure("invalid_page");
    if((!bearings&&(q.contains("bore_mm")||q.contains("outside_mm")||q.contains("width_mm")))||
       (!fasteners&&(q.contains("thread_mm")||q.contains("length_mm"))))return failure("invalid_filter");
    std::vector<fs::path> paths;
    const auto extension=materials?".matz":kind=="table"?".html":".prtz";
    for(auto& entry:fs::recursive_directory_iterator(base)){
        if(entry.is_symlink()||!entry.is_regular_file()||entry.path().extension()!=extension)continue;
        if(kind=="table"&&entry.path().filename()!="index_en.html")continue;
        if(paths.size()>=50000)return failure("catalogue_limit");
        paths.push_back(entry.path());
    }
    std::ranges::sort(paths);
    unsigned total=0;
    Json rows=Json::array();
    auto accept=[&](){return total++>=offset&&rows.size()<limit;};
    const QRegularExpression thread(R"(-M(\d+(?:\.\d+)?)x(\d+(?:\.\d+)?)(?:-|\.prtz))");
    for(const auto& path:paths){
        const auto relative=QString::fromStdU16String(path.lexically_relative(base).generic_u16string());
        auto source=document::path_to_utf8(path);
        if(bearings){
            if(path.parent_path().parent_path().filename()!="02-ROLLING")continue;
            std::ifstream input(path,std::ios::binary);
            if(!input||fs::file_size(path)>64*1024*1024)return failure("catalogue_read_error");
            std::string line;
            while(std::getline(input,line)&&!line.starts_with("family_table=")){}
            if(!line.starts_with("family_table="))return failure("missing_family");
            auto family=document::parse_family_table(line.substr(13));
            for(const auto& row:family.instances){
                if(!relative.contains(term,Qt::CaseInsensitive)&&!QString::fromStdString(row.name).contains(term,Qt::CaseInsensitive))continue;
                Json values=Json::object();
                bool match=true;
                for(auto& [key,column]:std::map<std::string,std::string>{{"bore_mm","d1"},{"outside_mm","d9"},{"width_mm","d10"}}){
                    // These are the native bindings of the generated rolling series.
                    const auto& text=row.values.at(column);
                    bool ok=false;
                    auto value=QString::fromStdString(text).toDouble(&ok);
                    if(!ok||!std::isfinite(value))return failure("invalid_catalogue_dimension");
                    values[key]=value;
                    if(q.contains(key)&&q.at(key)!=value)match=false;
                }
                if(match&&accept())rows.push_back({{"path",source},{"instance",row.name},{"row",row.id},{"dimensions",values},{"values",row.values}});
            }
        }else{
            if(!relative.contains(term,Qt::CaseInsensitive))continue;
            Json record={{"path",source},{"name",document::path_to_utf8(path.stem())}};
            if(fasteners){
                auto match=thread.match(relative);
                if(match.hasMatch()){
                    record["thread_mm"]=match.captured(1).toDouble();
                    record["length_mm"]=match.captured(2).toDouble();
                }
                if(q.contains("thread_mm")&&record["thread_mm"]!=q.at("thread_mm"))continue;
                if(q.contains("length_mm")&&record["length_mm"]!=q.at("length_mm"))continue;
            }
            if(!accept())continue;
            if(materials){
                auto m=document::load_material_library(path);
                record["properties"]=m.properties;record["units"]=m.units;
            }
            rows.push_back(std::move(record));
        }
    }
    return {{"total",total},{"items",rows},{"more",offset+rows.size()<total}};
}
McpJson McpAutomation::summary(const Json& q) const{
    const auto detail=q.at("detail").get<std::string>();
    if(detail!="compact"&&detail!="detailed")return failure("invalid_detail");
    const auto id=ws_.active_document_id();
    Json out={{"document",id},{"write_enabled",writable_},{"tools",Json::array()}};
    for(auto& d:definitions)out["tools"].push_back(d.name);
    if(auto* p=ws_.open_part(id)){
        const auto& d=p->session.document();
        out["type"]="part";
        out["active_body"]=d.body_history.active_body_id();
        out["body_count"]=d.body_history.order().size();
        out["features"]=d.history_order.size();
        out["boundaries"]=p->session.calculated_boundaries().size();
        out["protected"]=ws_.part_read_only(id);
        out["parameters"]=d.user_parameters.size();
        out["has_relations"]=!d.relations.empty();
        if(!p->session.calculated_boundaries().empty()){
            const auto& result=p->session.calculated_boundaries().back();
            out["errors"]=result.calculation_errors.size();
            if(result.physical_properties_current)out["volume_mm3"]=result.volume;
        }
        if(detail=="detailed"){
            out["parameters"]=d.user_parameters;
            out["relations"]=d.relations;
            out["material"]=d.physical_parameters;
            out["units"]=d.physical_parameter_units;
            out["dimensions"]=Json::array();
            for(auto& ref:workspace::family_references(ws_,id)){
                if(ref.binding.kind!="dimension")continue;
                if(out["dimensions"].size()>=64){out["truncated"]=true;break;}
                out["dimensions"].push_back({{"name",ref.name},{"key",ref.binding.owner_id+"/"+ref.binding.semantic_key}});
            }
        }
    }else if(auto* a=ws_.open_assembly(id)){
        out["type"]="assembly";
        out["direct_components"]=a->session.document().components.size();
    }else if(ws_.find(id))out["type"]="drawing";
    if(auto* active=ws_.find(id))out["revision"]=revision(*active);
    return out;
}
McpJson McpAutomation::components(const Json& q){
    const auto id=ws_.active_document_id();
    auto* a=ws_.open_assembly(id);
    if(!a)return failure("assembly_required");
    auto& d=a->session.document();
    if(q.value("collisions",false)){
        for(const auto& [key,value]:q.items())
            if(key!="collisions"&&key!="offset"&&key!="limit")return failure("invalid_collision_options");
        const auto limit=q.value("limit",12),offset=q.value("offset",0);
        if(limit<1||limit>100||offset<0)return failure("invalid_page");
        const auto start=Clock::now();
        const auto input=workspace::collision_input(d,workspace::CollisionPaths::InstanceIds);
        const std::atomic_bool running{false};
        const auto report=workspace::check_collisions(input,cancellation?*cancellation:running);
        auto items=Json::array();
        for(std::size_t i=offset;i<report.overlaps.size()&&items.size()<limit;++i){
            const auto& pair=report.overlaps[i];
            items.push_back({{"first",pair.first},{"second",pair.second},{"volume_mm3",pair.volume_mm3}});
        }
        auto unavailable=Json::array();
        for(std::size_t i=offset;i<report.unavailable.size()&&unavailable.size()<limit;++i)
            unavailable.push_back(report.unavailable[i]);
        return {{"document",id},{"revision",a->session.revision()},{"total",report.overlaps.size()},
            {"complete",report.unavailable.empty()},{"objects",report.objects},{"candidates",report.candidates},
            {"unavailable_count",report.unavailable.size()},{"unavailable",unavailable},{"items",items},
            {"more",offset+items.size()<report.overlaps.size()||offset+unavailable.size()<report.unavailable.size()},
            {"elapsed_ms",std::chrono::duration<double,std::milli>(Clock::now()-start).count()}};
    }
    if(q.contains("instance_path")){
        const auto path=assembly::InstancePath::decode(q.at("instance_path").get<std::string>());
        auto reply=invoke("component.get",{{"instance_path",path.encoded()}});
        if(!reply.at("ok").get<bool>())return reply;
        auto& row=reply.at("data");
        using Point=kernel::Vec3;
        const auto x=ws_.occurrence_direction_to_scene(id,path,Point{1,0,0});
        const auto y=ws_.occurrence_direction_to_scene(id,path,Point{0,1,0});
        const auto z=ws_.occurrence_direction_to_scene(id,path,Point{0,0,1});
        const auto t=ws_.occurrence_point_to_scene(id,path,Point{});
        row["local_to_scene"]={{x.x,y.x,z.x,t.x},{x.y,y.y,z.y,t.y},{x.z,y.z,z.z,t.z},{0,0,0,1}};
        if(path.occurrence_ids.size()==1)
            row["remaining_dof"]=d.remaining_degrees_of_freedom(path.occurrence_ids.front());
        if(q.contains("point")){
            auto xyz=q.at("point").get<std::vector<double>>();
            if(xyz.size()!=3)return failure("invalid_point");
            Point p{xyz[0],xyz[1],xyz[2]};
            auto v=q.value("inverse",false)?ws_.occurrence_point_from_scene(id,path,p):ws_.occurrence_point_to_scene(id,path,p);
            row["point"]={v.x,v.y,v.z};
        }
        return row;
    }
    const auto limit=q.value("limit",12u),offset=q.value("offset",0u);
    if(limit<1||limit>100)return failure("invalid_page");
    const auto term=QString::fromStdString(q.value("search",""));
    auto items=Json::array();
    std::size_t count=0;
    auto visit=[&](auto&& self,const auto& nodes,assembly::InstancePath parent)->void{
        for(auto& node:nodes){
            auto path=parent.child(node.occurrence_id);
            if((!q.contains("source")||q.at("source").get<std::string>()==node.source_document_id)&&QString::fromStdString(node.name).contains(term,Qt::CaseInsensitive)){
                if(count++>=offset&&items.size()<limit)
                    items.push_back({{"instance_path",path.encoded()},{"source",node.source_document_id},{"name",node.name},
                        {"placement_valid",node.placement_valid},{"missing",node.source_missing}});
            }
            if(q.value("recursive",true)){
                if constexpr(requires{node.children;})self(self,node.children,path);
                else self(self,node.nested_snapshot,path);
            }
        }
    };
    visit(visit,d.components,{});
    return {{"document",id},{"revision",a->session.revision()},{"total",count},{"items",items},{"more",offset+items.size()<count}};
}

McpJson McpAutomation::batch(const Json& args,bool script){
    const auto& steps=args.at("commands");
    if(!steps.is_array()||steps.empty()||steps.size()>256)return failure("invalid_batch_size");
    const auto mode=args.value("response","compact"),regen=args.value("regenerate","automatic");
    const bool atomic=args.value("atomic",true),dry=args.value("dry_run",false);
    const bool rollback=args.value("rollback_on_error",atomic);
    if((atomic&&!rollback)||(regen!="automatic"&&regen!="each"&&regen!="end")||
        (mode!="compact"&&mode!="minimal"&&mode!="normal"&&mode!="detailed"&&mode!="diagnostic"))
        return failure("invalid_options");
    auto values=args.value("variables",Json::object());
    if(!values.is_object())return failure("invalid_variables");
    if(!script&&(args.contains("functions")||args.contains("timeout_ms")))return failure("invalid_batch_options");
    const auto before=state();
    if(args.contains("expected_revision")&&(!before.contains("revision")||args.at("expected_revision")!=before.at("revision")))
        return failure("revision_conflict");
    const auto start=Clock::now();
    workspace::Workspace trial(ws_);
    std::swap(trial,ws_);
    // This scope owns rollback even for malformed references and kernel exceptions.
    struct Guard{
        workspace::Workspace& live;
        workspace::Workspace& original;
        CadAi::CommandSession& session;
        bool keep=false;
        ~Guard(){
            if(!keep){
                live=std::move(original);
                try{session.resync_workspace();}catch(...){session.cancel();}
            }
        }
    } guard{ws_,trial,session_};
    ws_.file_reservation={};
    std::optional<State> blank;
    Json reply={{"ok",true},{"completed",0}},outputs=Json::object(),details=Json::array();
    int index=0,regenerations=0;
    std::size_t stored=0;
    auto stop=[&](const std::string& code,const std::string& name){
        reply["ok"]=false;reply["code"]=code;reply["failed_step"]=index;reply["id"]=name;
    };
    const auto functions=args.value("functions",Json::object());
    const int timeout=args.value("timeout_ms",60000);
    if(!functions.is_object()||timeout<1||timeout>120000)return failure("invalid_script_options");
    // All program nodes are borrowed from the immutable request. No text
    // evaluation, recursion on the C++ stack or eagerly expanded loop bodies.
    struct Frame{
        const Json* block;
        std::size_t pc=0;
        int iteration=0,count=1;
        std::string variable;
    };
    std::vector<Frame> stack{{&steps}};
    std::size_t budget=4*1024*1024;
    int instructions=0;
    while(!stack.empty()){
        if(progress&&!progress(index)){stop("cancelled","");break;}
        auto& frame=stack.back();
        if(frame.pc==frame.block->size()){
            if(++frame.iteration<frame.count)frame.pc=0;
            else{stack.pop_back();continue;}
        }
        if(++instructions>2048||stack.size()>24||index>=256){stop("operation_limit","");break;}
        if(Clock::now()-start>=std::chrono::milliseconds(timeout)){stop("timeout","");break;}
        const auto& step=frame.block->at(frame.pc++);
        std::string name;
        try{
            if(!step.is_object())throw std::invalid_argument("invalid_step");
            if(!frame.variable.empty())values[frame.variable]=frame.iteration;
            auto evaluate=[&](Json value){resolve(value,values,budget);return value;};
            auto push=[&](const Json& array,int times=1,const std::string& var={}){
                if(!array.is_array()||array.empty()||times<0||times>256||var.size()>64||var.find('.')!=std::string::npos)
                    throw std::invalid_argument("invalid_block");
                if(times)stack.push_back({&array,0,0,times,var});
            };
            if(script&&!step.contains("command")){
                if(step.contains("set")){
                    auto key=step.at("set").get<std::string>();
                    auto v=evaluate(step.at("value"));
                    auto bytes=v.dump().size();
                    if(bytes>budget||key.empty()||key.size()>64||key.find('.')!=std::string::npos)throw std::invalid_argument("variable_limit");
                    budget-=bytes;values[key]=std::move(v);
                }else if(step.contains("repeat")){
                    const auto n=evaluate(step.at("repeat"));
                    if(!n.is_number_integer()||n<0||n>256)throw std::invalid_argument("invalid_repeat");
                    push(step.at("do"),n.get<int>(),step.value("index","i"));
                }else if(step.contains("call"))push(functions.at(step.at("call").get<std::string>()));
                else if(step.contains("if")){
                    if(evaluate(step.at("if")).get<bool>())push(step.at("then"));
                    else if(step.contains("else"))push(step.at("else"));
                }else if(step.contains("assert")){
                    if(!evaluate(step.at("assert")).get<bool>())throw std::invalid_argument("assertion_failed");
                }else throw std::invalid_argument("invalid_instruction");
                continue;
            }
            name=step.value("id","");
            if(step.contains("id")&&(name.empty()||name.size()>64||name.find('.')!=std::string::npos||(!script&&values.contains(name))))
                throw std::invalid_argument("invalid_step_id");
            const auto cmd=step.at("command").get<std::string>();
            // Commands with external side effects or cross-document navigation
            // cannot be rolled back. The normal AI allowlist is still authoritative.
            static const std::set<std::string> blocked={"save","save_as","close","activate","open","cd","undo","redo",
                "fit","delete_file","rename_file","component.open","component.activate","component.deactivate",
                "document.family.open","document.family.set","drawing.title.set"};
            if(blocked.contains(cmd)||cmd.starts_with("export.")||cmd.starts_with("import.")||
               cmd.starts_with("template.")||cmd.starts_with("browser.")||(cmd=="new"&&(index!=0||progress)))
                throw std::invalid_argument("unsafe_batch_command");
            auto input=step.value("arguments",Json::object());
            if(!input.is_object())throw std::invalid_argument("invalid_arguments");
            resolve(input,values,budget);
            if(input.contains("document")&&input.at("document")!=ws_.active_document_id())
                throw std::invalid_argument("document_changed");
            Json result;
            if(script&&(cmd=="cad_topology"||cmd=="cad_validate")){
                auto query=run(cmd,input);
                result={{"ok",query.value("ok",true)},{"data",std::move(query)}};
            }else result=invoke(cmd,input);
            if(!result.at("ok").get<bool>()){
                stop(result.value("code","command_failed"),name);
                reply["error"]=result;
                break;
            }
            if(cmd=="new")blank=*ws_.find(ws_.active_document_id());
            const auto& data=result.at("data");
            if(cmd=="regenerate")++regenerations;
            if(!name.empty()||mode=="detailed"||mode=="diagnostic"){
                stored+=data.dump().size();
                if(stored>2*1024*1024)throw std::invalid_argument("result_limit");
            }
            if(!name.empty()){
                values[name]=data;
                if(mode!="minimal"){
                    if(mode!="compact")outputs[name]=data;
                    else for(auto key:{"body","sketch","geometry","feature","container","document","revision","occurrence","instance_path","id"})
                        if(data.contains(key))outputs[name][key]=data.at(key);
                }
            }
            if(mode=="detailed"||mode=="diagnostic")details.push_back(data);
            if((regen=="each"||(regen=="end"&&stack.size()==1&&frame.pc==frame.block->size()))&&cmd!="regenerate"){
                auto calc=invoke("regenerate",Json::object());
                ++regenerations;
                if(!calc.at("ok").get<bool>()){stop("regeneration_failed",name);reply["error"]=calc;break;}
            }
            reply["completed"]=++index;
        }catch(const std::invalid_argument& e){stop(e.what(),name);break;}
        catch(const std::exception&){stop("invalid_step",name);break;}
    }
    if(Clock::now()-start>=std::chrono::milliseconds(timeout)&&reply.at("ok").get<bool>())stop("timeout","");
    const auto id=ws_.active_document_id();
    auto* active=ws_.find(id);
    if((dry&&ws_.open_part(id))||args.contains("expect")){
        if(reply["ok"].get<bool>()){
            auto analysis=inspect(args);
            if(!analysis.at("ok").get<bool>())stop("expectation_failed","");
            reply["validation"]=std::move(analysis);
        }
    }
    if(dry&&reply["ok"].get<bool>()&&args.contains("preview")){
        auto picture=pictures(ws_,args.at("preview"));
        reply["images"]=std::move(picture.at("images"));
    }
    const bool ok=reply["ok"].get<bool>();
    const bool accept=!dry&&(ok||(!rollback&&index>0&&!args.contains("expect")));
    if(!outputs.empty())reply["results"]=std::move(outputs);
    if(!details.empty())reply["steps"]=std::move(details);
    if(active&&mode!="minimal")reply["delta"]=compare(blank?Json::object():before,state());
    if(accept&&active){
        auto* base=blank?&*blank:trial.find(id);
        if(!base||identity(*base)!=identity(*active))return failure("document_changed");
        if(revision(*base)!=revision(*active)){
            publish(*base,*active);
            *active=std::move(*base);
        }
        ws_.file_reservation=trial.file_reservation;
        if(blank)ws_.reserve_file(std::visit([](const auto& x){return x.path;},*active));
        session_.resync_workspace();
        reply["revision"]=revision(*active);
        if(reply.contains("delta"))reply["delta"]["revision"]=revision(*active);
        guard.keep=true;
    }
    reply["committed"]=guard.keep;
    reply["explicit_regenerations"]=regenerations;
    reply["elapsed_ms"]=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    return reply;
}
McpJson McpAutomation::run(const std::string& tool,const Json& args){
    if(tool=="cad_catalog")return catalogue(args);
    if(tool=="cad_components")return components(args);
    if(tool=="cad_snapshot")return pictures(ws_,args);
    if(tool=="cad_diagnose")return diagnose(args);
    if(tool=="cad_parametric_test")return parametric(args);
    if(tool=="cad_dependencies")return dependencies(args);
    if(tool=="cad_topology"){
        auto scope=args.value("scope","result");
        if(scope=="original"){
            auto q=args;q.erase("scope");
            return invoke(q.contains("key")?"reference.get":"reference.list",q);
        }
        if(scope!="result")return failure("invalid_scope");
        return query_topology(ws_,args);
    }
    if(tool=="cad_validate")return inspect(args);
    if(tool=="cad_script")return batch(args,true);
    if(tool=="cad_batch")return batch(args);
    if(tool=="cad_dry_run"){
        Json copy=args;copy["dry_run"]=true;
        if(!copy.contains("commands"))copy["commands"]=Json::array({{{"command",args.at("command")},{"arguments",args.value("arguments",Json::object())}}});
        return batch(copy);
    }
    return checkpoint(tool,args);
}
McpAutomation::Reply McpAutomation::call(const QString& tool,const QJsonObject& args){
    try{
        auto result=run(tool.toStdString(),parse(args));
        bool ok=result.value("ok",true);
        result["ok"]=ok;
        auto raw=result.dump();
        if(raw.size()>96*1024&&!result.contains("images")){
            result.erase("results");result.erase("steps");result.erase("delta");
            result["output_omitted"]=true;
            if(result.dump().size()>96*1024){
                if(!result.contains("committed"))return {qt(failure("reduce_page_size")),false};
                result.erase("validation");result.erase("error");
            }
        }
        return {qt(result),ok};
    }catch(const std::invalid_argument& e){return {qt(failure(e.what())),false};}
    catch(const Json::exception&){return {qt(failure("invalid_arguments")),false};}
    catch(...){return {qt(failure("analysis_failed")),false};}
}
}
