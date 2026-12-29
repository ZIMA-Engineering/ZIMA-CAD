#pragma once
#include <zima/assembly/assembly_document.hpp>
#include <nlohmann/json.hpp>
#include <cmath>

namespace zima::assembly::detail {
inline void validate_sets(const AssemblyDocument& doc) {
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Invalid Assembly Container data");};
    std::map<std::string,const ComponentSet*> ids;
    std::set<std::string> owned;
    for(const auto& set:doc.component_sets){
        require(!set.id.empty()&&!set.name.empty()&&ids.emplace(set.id,&set).second);
        require(set.unresolved||!set.sides[0].empty()||!set.sides[1].empty());
        const auto& r=set.supports;
        require(r[0].kind=="face"&&(r[1].kind=="axis"||r[1].kind=="face"));
        require(set.grip_mm ? r[3].kind.empty()&&std::isfinite(*set.grip_mm)&&*set.grip_mm>0. : r[3].kind=="face");
        for(const auto& ref:r){
            if(ref.kind.empty()){require(ref==document::PortReference{});continue;}
            require((ref.kind=="face"||ref.kind=="axis")&&!ref.owner_id.empty()&&!ref.semantic_key.empty());
            if(!ref.instance_path.empty())require(InstancePath::decode(ref.instance_path).encoded()==ref.instance_path);
        }
        for(const auto& side:set.sides)for(const auto& layer:side){
            const auto* part=doc.find_occurrence(layer.occurrence);
            require(part&&!part->derived_copy&&owned.insert(layer.occurrence).second&&
                !layer.contact.empty()&&!layer.outside.empty()&&layer.contact!=layer.outside);
        }
    }
    for(const auto& set:doc.component_sets){
        if(!set.master.empty()){
            const auto master=ids.find(set.master);
            require(master!=ids.end()&&master->second->master.empty());
        }
        // Do not admit a dependency loop through another managed bearing.
        for(const auto& r:set.supports)if(!r.instance_path.empty()){
            const auto path=InstancePath::decode(r.instance_path);
            require(!path.occurrence_ids.empty()&&!owned.contains(path.occurrence_ids.front()));
        }
    }
}
inline nlohmann::json save_sets(const AssemblyDocument& doc){
    validate_sets(doc);
    using Json=nlohmann::json;
    auto rows=Json::array();
    for(const auto& set:doc.component_sets){
        Json record{{"id",set.id},{"name",set.name},{"master",set.master},{"unresolved",set.unresolved}};
        if(set.grip_mm)record["grip_mm"]=*set.grip_mm;
        for(const auto& ref:set.supports)
            record["supports"].push_back(Json::array({ref.kind,ref.owner_id,ref.semantic_key,ref.instance_path}));
        for(const auto& side:set.sides){
            auto layers=Json::array();
            for(const auto& l:side)layers.push_back({{"occurrence",l.occurrence},{"contact",l.contact},
                {"outside",l.outside},{"automatic_length",l.automatic_length}});
            record["sides"].push_back(std::move(layers));
        }
        rows.push_back(std::move(record));
    }
    return rows;
}
inline void read_sets(AssemblyDocument& doc,const nlohmann::json& rows){
    auto require=[](bool ok){if(!ok)throw std::runtime_error("Invalid Assembly Container data");};
    require(rows.is_array());
    for(const auto& record:rows){
        auto& set=doc.component_sets.emplace_back();
        record.at("id").get_to(set.id);
        record.at("name").get_to(set.name);
        record.at("master").get_to(set.master);
        record.at("unresolved").get_to(set.unresolved);
        if(record.contains("grip_mm")){
            require(record.at("grip_mm").is_number());
            set.grip_mm=record.at("grip_mm").get<double>();
        }
        const auto& supports=record.at("supports");
        const auto& sides=record.at("sides");
        require(supports.is_array()&&supports.size()==set.supports.size()&&
                sides.is_array()&&sides.size()==set.sides.size());
        for(std::size_t i=0;i<supports.size();++i){
            const auto& ref=supports[i];
            require(ref.is_array()&&ref.size()==4);
            set.supports[i]={ref[0].get<std::string>(),ref[1].get<std::string>(),
                ref[2].get<std::string>(),ref[3].get<std::string>()};
        }
        for(std::size_t i=0;i<sides.size();++i){
            require(sides[i].is_array());
            for(const auto& layer:sides[i]){
                auto& item=set.sides[i].emplace_back();
                layer.at("occurrence").get_to(item.occurrence);
                layer.at("contact").get_to(item.contact);
                layer.at("outside").get_to(item.outside);
                layer.at("automatic_length").get_to(item.automatic_length);
            }
        }
    }
    validate_sets(doc);
}
}
