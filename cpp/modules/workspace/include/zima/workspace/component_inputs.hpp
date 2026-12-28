#pragma once
// Stage component parameters in native document units before local regeneration.
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/relation_program.hpp>
#include <zima/assembly/assembly_document.hpp>
#include <zima/document/part_document.hpp>
#include <zima/document/physical_properties.hpp>
#include <cmath>
#include <format>
#include <numbers>
#include <set>

namespace zima::workspace::component_inputs {
using Dependencies=std::map<std::string,std::set<std::string>>; // prerequisite -> consumers
using Port=std::pair<std::string,std::string>; // source document ID, declared input name
using Units=std::array<int,3>;
constexpr Units angle{0,1,0},length{1,0,0};

// The caller supplies existing dependencies between evaluation stages,
// including any upstream geometry used to measure a binding.
inline std::vector<std::string> check_order(const Dependencies& edges) {
    std::map<std::string,std::size_t> incoming;
    for(const auto& [from,targets]:edges) {
        incoming.try_emplace(from,0);
        for(const auto& to:targets)++incoming[to];
    }
    std::vector<std::string> ready;
    for(const auto& [stage,count]:incoming)if(!count)ready.push_back(stage);
    for(std::size_t i=0;i<ready.size();++i) {
        const auto it=edges.find(ready[i]);
        if(it!=edges.end())for(const auto& to:it->second)if(!--incoming.at(to))ready.push_back(to);
    }
    if(ready.size()!=incoming.size())throw document::RelationError(1,1,"Circular relation dependency.");
    return ready;
}

struct Binding {
    const assembly::AssemblyDocument& owner;
    std::string occurrence,input;
    document::RelationInput measurement; // canonical degrees or mm
    int line{1};
};

class DraftInputs {
    std::map<Port,double> pending;
    std::map<Port,Units> declarations;
public:
    DraftInputs(std::map<Port,Units> exposed,Dependencies edges,const std::vector<Binding>& requests)
        :declarations(std::move(exposed)) {
        for(const auto& request:requests) {
            add(request);
            edges[request.owner.document_id].insert(request.owner.find_occurrence(request.occurrence)->source_document_id);
        }
        check_order(edges);
    }

    bool requested(const Port& port) const {return pending.contains(port);}
    void add(const Binding& request) {
        const auto* occurrence=request.owner.find_occurrence(request.occurrence);
        if(!occurrence||occurrence->suppressed||occurrence->derived_copy||occurrence->source_missing||occurrence->source_document_id.empty())
            throw document::RelationError(request.line,1,"Select an original immediate component.",request.occurrence);
        const auto& id=occurrence->source_document_id;
        const Port port{id,request.input};
        const auto& value=request.measurement.value;
        const auto* x=std::get_if<double>(&value.data);
        if(!declarations.contains(port)||declarations.at(port)!=value.units||
           (value.units!=angle&&value.units!=length)||!x||!std::isfinite(*x)||request.measurement.calculated)
            throw document::RelationError(request.line,1,"Component input is unavailable or has incompatible units.",request.input);
        const auto [it,first]=pending.emplace(port,*x);
        if(!first&&std::abs(it->second-*x)>1e-10)
            throw document::RelationError(request.line,1,"Conflicting requests on a shared component.",request.input);
    }

    template<class Doc> Doc prepare(const Doc& source,bool apply_dimensions=true) const {
        auto draft=source;
        const auto inputs=workspace::relation_inputs(source,{});
        const document::RelationProgram program(source.relations);
        const auto assigned=program.target_expressions();
        auto typed=inputs;
        for(const auto& [port,x]:pending) {
            const auto& [id,name]=port;
            if(id!=source.document_id)continue;
            if(!source.user_parameters.contains(name)||assigned.contains(name)||!inputs.contains(name)||
               !inputs.at(name).writable||inputs.at(name).calculated||
               !std::holds_alternative<double>(inputs.at(name).value.data))
                throw document::RelationError(1,1,"A component input needs an unassigned numeric parameter.",name);
            const auto units=declarations.at(port);
            const auto scale=units==angle?(source.document_units.at("Angle")=="rad"?180/std::numbers::pi:1.):
                document::length_unit_mm(source.document_units.at("Length"));
            const auto text=std::format("{}",x/scale);
            draft.user_parameters[name]=text;
            draft.user_parameter_values[name][""]=text;
            typed.at(name).value={x/scale,units,false};
        }
        program.validate(typed);
        if(apply_dimensions)workspace::apply_relation_dimensions(draft,{});
        return draft;
    }
};
} // namespace zima::workspace::component_inputs
