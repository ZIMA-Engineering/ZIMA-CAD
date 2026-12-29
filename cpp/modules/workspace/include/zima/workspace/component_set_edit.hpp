#pragma once
#include <zima/workspace/component_set_operations.hpp>
#include <zima/workspace/component_operations.hpp>
#include <zima/workspace/component_copy.hpp>
#include <zima/workspace/modeling_confirmation.hpp>
#include <zima/document/precision.hpp>

namespace zima::workspace::component_set {
// Keep unconfirmed file loads, Family evaluations and insert history private.
// Only the owner's finished Assembly is published in a single transaction.
struct Source {
    std::filesystem::path file;
    std::string generic,row;
    bool independent{};
    bool operator==(const Source&) const = default;
};
inline Source source_of(const Occurrence& part){
    const auto& id=part.source_document_id;
    const auto split=id.find(":family:");
    return {part.source_path,id.substr(0,split),split==std::string::npos?"":id.substr(split+8)};
}
inline std::string load(Workspace& live,const std::filesystem::path& path){
    auto prepared=read_native_document(path,native_source_resolver(live));
    const auto id=prepared.id();
    if(!live.find(id))return insert_native_document(live,std::move(prepared));
    const auto* part=live.open_part(id);
    const auto* assembly=live.open_assembly(id);
    std::error_code ec;
    if((!part&&!assembly)||!std::filesystem::equivalent(part?part->path:assembly->path,path,ec))
        throw std::runtime_error(missing);
    return id;
}
inline std::string family_column(const std::string& line){
    // RelationProgram returns the whole source line including the target.
    // Only a direct Family column assignment can select rows.
    const auto equal=line.find('=');
    const auto first=line.find_first_not_of(" \t",equal+1);
    if(equal==std::string::npos||first==std::string::npos||line.find('\n')!=std::string::npos)
        throw std::runtime_error(bad_size);
    return line.substr(first,line.find_last_not_of(" \t\r")-first+1);
}
struct WasherRow {
    std::string id;
    double bore,nominal,thickness;
};
// The metric designation belongs to the catalogue. A clearance bore does
// not specify a nominal thread and must never be rounded to one.
inline std::vector<WasherRow> washer_rows(const Workspace& live,const std::string& generic){
    const auto* p=live.open_part(generic);
    if(!p)return {};
    const auto& part=p->session.document();
    if(!part.user_parameters.contains("SET_BORE")||!part.user_parameters.contains("SET_SIZE")||
       part.user_parameters.contains("SET_LENGTH"))return {};
    const auto expressions=document::RelationProgram(part.relations).target_expressions();
    const auto bore=family_column(expressions.at("SET_BORE"));
    const auto thickness=family_column(expressions.at("SET_THICKNESS"));
    std::vector<WasherRow> rows;
    const auto table=family_table(live,generic);
    for(const auto& row:table.instances){
        if(!row.name.starts_with("M"))return {};
        rows.push_back({row.id,number(row.values.at(bore)),number(row.name.substr(1)),number(row.values.at(thickness))});
    }
    return rows;
}
inline const WasherRow* match_washer(std::span<const WasherRow> rows,
        std::optional<double> bore,std::optional<Size> thread){
    const WasherRow* result=nullptr;
    for(const auto& row:rows){
        const bool ok=thread?std::abs(row.nominal-thread->diameter)<1.e-6:bore&&std::abs(row.bore-*bore)<1.e-6;
        if(!ok)continue;
        if(result)return nullptr;
        result=&row;
    }
    return result;
}
inline std::vector<Option> options(const Workspace& live,const std::string& generic){
    const auto* p=live.open_part(generic);
    if(!p)throw std::runtime_error(bad_size);
    const auto& part=p->session.document();
    const auto& parameters=part.user_parameters;
    const auto expressions=document::RelationProgram(part.relations).target_expressions();
    auto column=expressions.find("SET_LENGTH");
    if(column==expressions.end()||!parameters.contains("SET_SIZE")||!parameters.contains("SET_PITCH"))
        throw std::runtime_error(bad_size);
    const auto name=family_column(column->second);
    Option choice{generic,{},Size{number(parameters.at("SET_SIZE")),number(parameters.at("SET_PITCH"))}};
    for(const auto& [key,v]:parameters)if(key.starts_with("SET_CLEARANCE_"))choice.clearance.push_back(number(v));
    const auto table=family_table(live,generic);
    std::vector<Option> result;
    for(const auto& row:table.instances){
        const auto value=row.values.find(name);
        if(value==row.values.end()||value->second.empty())continue;
        choice.row=row.id;choice.length=number(value->second);
        result.push_back(choice);
    }
    return result;
}
struct Files {
    std::vector<std::filesystem::path> created;
    bool committed{};
    ~Files(){
        if(!committed)for(const auto& path:created){
            std::error_code ignore;std::filesystem::remove(path,ignore);
        }
    }
};
inline Occurrence insert(Workspace& work,const kernel::OcctKernel& engine,const std::string& owner,
                         Source source,Files& files){
    if(source.generic.empty()||!work.find(source.generic)){
        auto id=load(work,source.file);
        if(!source.generic.empty()&&source.generic!=id)throw std::runtime_error(missing);
        source.generic=std::move(id);
    }
    if(source.independent){
        const auto& path=work.open_assembly(owner)->path;
        if(path.empty()||!std::filesystem::is_regular_file(path))throw std::runtime_error("Save the assembly first.");
        auto file=path.parent_path()/(std::filesystem::path("Set-"+kernel::make_stable_id()+"-")+=source.file.filename());
        if(std::filesystem::exists(file))throw std::runtime_error(missing);
        copy_component_part(work,source.generic,file);
        files.created.push_back(file);
        source.generic=load(work,file);
    }
    std::string name=document::path_to_utf8(source.file.stem()),id=source.generic;
    if(!source.row.empty()){
        const auto table=family_table(work,id);
        auto it=std::ranges::find(table.instances,source.row,&document::FamilyInstance::id);
        if(it==table.instances.end())throw std::runtime_error("Family variant no longer exists.");
        id=open_family_instance(work,engine,id,it->name,false);
        name+=" "+it->name;
    }
    if(id==owner||family_owner(work,id)==owner)throw std::runtime_error(missing);
    const auto occ=work.open_part(id)?work.insert_open_part(owner,id,name):work.insert_open_assembly(owner,id,name);
    const auto value=*work.open_assembly(owner)->session.document().find_occurrence(occ);
    if(assembly::is_skeleton(value))throw std::runtime_error(bad_ports);
    return value;
}
inline void assign(Assembly& doc,const std::string& key,Occurrence part){
    part.occurrence_id=key;
    if(auto* old=doc.find_occurrence(key)){
        if(old->derived_copy||!old->placement_references.empty()||!old->positions.empty()||
           doc.owns_component_result(key))throw std::runtime_error(bad_link);
        part.placement=old->placement;
        part.visible=old->visible;
        part.appearance_override=old->appearance_override;
        part.body_color_override=old->body_color_override;
        if(part.source_document_id==old->source_document_id)part.name=old->name;
        *old=std::move(part);
    }else{
        doc.insert_history_entry(Assembly::HistoryKind::Component,key);
        doc.components.push_back(std::move(part));
    }
}
inline void remove_surplus(Assembly& doc,const Set& before,const Set& next){
    std::set<std::string> retired;
    for(const auto& side:before.sides)for(const auto& item:side)
        if(!owns(next,item.occurrence))retired.insert(item.occurrence);
    if(retired.empty())return;
    for(const auto& id:retired){
        auto deps=component_removal_dependencies(doc,id);
        deps.dependency_components.erase(before.id);
        if(deps.blocked()||!deps.placement_components.empty()||doc.owns_component_result(id))
            throw std::runtime_error("The component is used by a dependent object or assembly sketch.");
    }
    auto order=doc.complete_history_order();
    auto cursor=doc.effective_history_cursor();
    for(std::size_t n=order.size();n-->0;)if(retired.contains(order[n].id)){
        if(n<cursor)--cursor;
        order.erase(order.begin()+n);
    }
    doc.history_order=std::move(order);doc.history_cursor=cursor;
    std::erase_if(doc.components,[&](const auto& c){return retired.contains(c.occurrence_id);});
}
inline void check_location(const Assembly& doc,const Set& set,const Grip& here){
    using namespace kernel::sheet_material;
    for(const auto& other:doc.component_sets)if(other.id!=set.id){
        if(other.supports[1]==set.supports[1]&&other.supports[0]==set.supports[0])
            throw std::runtime_error(duplicate);
        const auto there=bearings(doc,other);
        if(!there)continue;
        for(const auto& a:{here.first,here.second})for(const auto& b:{there->first,there->second}){
            const auto v=sub(a.point,b.point);
            if(dot(v,v)<1.e-14&&std::abs(dot(a.outward,b.outward))>1.-1.e-10)throw std::runtime_error(duplicate);
        }
    }
}
inline bool fit(Workspace& work,const kernel::OcctKernel& engine,Assembly& doc,Set& set,Files& files){
    bool replaced=false;
    auto result=calculate(work,doc,set,true);
    check_location(doc,set,result.seat);
    if(const auto* layer=result.automatic){
        const auto& key=layer->occurrence;
        auto source=source_of(*doc.find_occurrence(key));
        if(!work.find(source.generic)&&load(work,source.file)!=source.generic)throw std::runtime_error(missing);
        const auto row=fitted_row(doc,result,options(work,source.generic));
        if(source.row!=row){
            source.row=row;
            auto replacement=insert(work,engine,doc.document_id,source,files);
            auto* old=doc.find_occurrence(key);
            auto previous=*old;
            try{
                assign(doc,key,std::move(replacement));
                result=calculate(work,doc,set);
                replaced=true;
            }catch(...){
                *old=std::move(previous);
                throw;
            }
        }
    }
    return apply(doc,set,result)||replaced;
}
// Explicit Regenerate may need to evaluate a different Family row. Keep
// temporary row documents and insertion history out of the user's tabs.
inline bool regenerate(const Workspace& live,const kernel::OcctKernel& engine,Assembly& doc){
    bool changed=false;
    std::optional<Workspace> scratch;
    Files files;
    for(auto& set:doc.component_sets){
        try{
            const bool automatic=std::ranges::any_of(set.sides,[](const auto& side){
                return std::ranges::any_of(side,&assembly::SetLayer::automatic_length);
            });
            if(automatic){
                if(!scratch)scratch.emplace(live);
                changed|=fit(*scratch,engine,doc,set,files);
            }else{
                const auto result=calculate(live,doc,set);
                check_location(doc,set,result.seat);
                changed|=apply(doc,set,result);
            }
        }catch(const std::exception&){changed|=invalidate(doc,set);}
    }
    return changed;
}
inline Set copy_of(const Set& source,const Reference& axis){
    Set copy=source;
    copy.master=source.id;copy.id=kernel::make_stable_id();copy.supports[1]=axis;
    for(auto& side:copy.sides)for(auto& item:side)item.occurrence=kernel::make_stable_id();
    return copy;
}
inline void sync(Assembly& doc,const Set& source,Set& copy,const Set* previous=nullptr){
    // Reordering or deleting a layer must not transfer its occurrence identity
    // (and dependent references) to a different layer in a linked copy.
    std::map<std::string,std::string> identities;
    if(previous)for(int side:{0,1}){
        if(previous->sides[side].size()!=copy.sides[side].size())throw std::runtime_error(bad_link);
        for(std::size_t i=0;i<copy.sides[side].size();++i)
            identities.emplace(previous->sides[side][i].occurrence,copy.sides[side][i].occurrence);
    }
    Set next=copy;
    next.sides=source.sides;
    for(int i:{0,1})for(std::size_t j=0;j<next.sides[i].size();++j){
        auto& item=next.sides[i][j];
        const auto* p=doc.find_occurrence(item.occurrence);
        if(!p||source.unresolved)throw std::runtime_error(bad_link);
        if(previous){
            const auto id=identities.find(item.occurrence);
            item.occurrence=id==identities.end()?kernel::make_stable_id():id->second;
        }else item.occurrence=copy.sides[i].at(j).occurrence;
        assign(doc,item.occurrence,*p);
    }
    remove_surplus(doc,copy,next);
    copy=std::move(next);
}
inline void detach(Assembly& doc,const std::string& id,bool group){
    auto it=find_set(doc,id);
    if(it==doc.component_sets.end())throw std::runtime_error(missing);
    if(group){
        const auto master=it->master.empty()?id:it->master;
        for(auto& copy:doc.component_sets)if(copy.master==master)copy.master.clear();
    }else it->master.clear();
}
inline void dissolve(Assembly& doc,const std::string& id){
    auto it=find_set(doc,id);
    if(it==doc.component_sets.end()||!it->master.empty()||it->unresolved||
       std::ranges::any_of(doc.component_sets,[&](const Set& copy){return copy.master==id;}))
        throw std::runtime_error(bad_link);
    for(const auto& side:it->sides)for(const auto& item:side)
        if(auto* part=doc.find_occurrence(item.occurrence))part->grounded=false;
    doc.component_sets.erase(it);
}
} // namespace zima::workspace::component_set

namespace zima::workspace::component_set {
using Sources=std::map<std::string,Source>;
inline void publish(Workspace& live,const kernel::OcctKernel& engine,const std::string& owner,
                    Set draft,const Sources& sources,const std::vector<Reference>& holes,
                    ModelingConfirmation& confirmation){
    auto* opened=live.open_assembly(owner);
    if(!opened||draft.name.empty()||draft.id.empty())throw std::runtime_error(missing);
    const auto& original=opened->session.document();
    const auto existing=find_set(original,draft.id);
    if(existing!=original.component_sets.end()&&*existing==draft&&sources.empty()&&holes.empty())return;
    if(existing!=original.component_sets.end()&&!existing->master.empty())throw std::runtime_error(bad_link);
    if(draft.sides[0].empty()&&draft.sides[1].empty())throw std::runtime_error(bad_ports);
    Assembly next=original;
    Workspace work=live;
    Files files;
    for(const auto& [key,source]:sources){
        if(!owns(draft,key))throw std::runtime_error(missing);
        assign(next,key,insert(work,engine,owner,source,files));
    }
    const auto previous=find_set(next,draft.id);
    const auto key=draft.id;
    if(previous==next.component_sets.end())next.component_sets.push_back(draft);
    else{
        remove_surplus(next,*previous,draft);
        *previous=draft;
    }
    auto& set=*find_set(next,key);
    if(!set.master.empty()){
        const auto origin=find_set(next,set.master);
        if(origin==next.component_sets.end()||!origin->master.empty())throw std::runtime_error(bad_link);
        sync(next,*origin,set);
    }
    if(!holes.empty()&&set.master.empty())throw std::runtime_error(bad_link);
    // Duplicate seats and incomplete references are structural errors.
    if(set.supports[0].kind!="face"||set.supports[1].kind.empty()||
       (set.grip_mm.has_value()==!set.supports[3].kind.empty()))throw std::runtime_error(bad_seat);
    if(const auto seat=bearings(next,set))check_location(next,set,*seat);
    ModelingConfirmationAttempt attempt(confirmation,live,owner);
    attempt.validate_set(draft,[&]{fit(work,engine,next,set,files);});
    if(attempt.accepted(key)){
        // Preserve the last frame for each previously published layer.
        for(const auto& side:set.sides)for(const auto& layer:side){
            auto* p=next.find_occurrence(layer.occurrence);
            if(const auto* old=original.find_occurrence(layer.occurrence))p->placement=old->placement;
        }
        invalidate(next,set);
    }
    if(set.master.empty()){
        for(auto& linked:next.component_sets)if(linked.master==key){
            if(set.unresolved){invalidate(next,linked);continue;}
            if(existing==original.component_sets.end())throw std::runtime_error(bad_link);
            sync(next,set,linked,&*existing);
            fit(work,engine,next,linked,files);
        }
    }else if(!holes.empty()){
        if(set.unresolved)throw std::runtime_error(bad_seat);
        const auto master=set.master;
        for(const auto& ref:holes){
            const auto& base=*find_set(next,master);
            auto copy=copy_of(base,ref);
            copy.supports=find_set(next,key)->supports;copy.supports[1]=ref;copy.grip_mm=draft.grip_mm;
            sync(next,base,copy);
            fit(work,engine,next,copy,files);
            next.component_sets.push_back(std::move(copy));
        }
    }
    opened->session.commit(std::move(next));
    files.committed=true;
}
} // namespace zima::workspace::component_set
