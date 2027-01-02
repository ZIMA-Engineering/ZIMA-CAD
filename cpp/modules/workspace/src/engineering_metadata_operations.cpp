#include <zima/workspace/stock_measurements.hpp>
#include <zima/workspace/engineering_metadata_operations.hpp>
#include <zima/workspace/relation_operations.hpp>
#include <zima/document/precision.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/feature_groups.hpp>
#include <zima/document/metadata.hpp>
#include "metadata_transaction.hpp"
#include <algorithm>
#include <numbers>
namespace zima::workspace {
void group_features(Workspace& live,const std::string& id,const std::vector<std::string>& members) {
    if(members.size()<2||family_owner(live,id)!=id||live.part_read_only(id))
        throw std::invalid_argument("Invalid feature group.");
    const auto refs=family_references(live,id);
    std::set<std::string> available;
    for(const auto& ref:refs)if(ref.binding.kind!="dimension"&&ref.binding.kind!="position"&&ref.binding.kind!="group")
        available.insert(ref.binding.owner_id);
    metadata_detail::write(live,id,[&](auto& doc){
        int number=1;
        for(const auto& group:doc.feature_groups){
            number=std::max(number,group.number+1);
            for(const auto& member:group.members)available.erase(member);
        }
        for(const auto& member:members)if(!available.erase(member))throw std::invalid_argument("Invalid feature group.");
        doc.feature_groups.push_back({kernel::make_stable_id(),number,members});
    },[](const auto& a,const auto& b){return a.feature_groups==b.feature_groups;});
}
void ungroup_features(Workspace& live,const std::string& id,const std::string& group) {
    if(family_owner(live,id)!=id||live.part_read_only(id))throw std::invalid_argument("Invalid feature group.");
    metadata_detail::write(live,id,[&](auto& doc){
        for(const auto& [name,binding]:document::parse_family_table(doc.family_table).bindings)
            if(binding.kind=="group"&&binding.owner_id==group)
                throw std::invalid_argument("Remove the group column from the Family Table first.");
        if(!std::erase_if(doc.feature_groups,[&](const auto& row){return row.id==group;}))
            throw std::invalid_argument("Invalid feature group.");
    },[](const auto& a,const auto& b){return a.feature_groups==b.feature_groups;});
}
namespace {
template<class Doc> document::MaterialData material(const Doc& doc) {
    return {doc.physical_parameters,doc.physical_parameter_units,doc.material_parameter_descriptions};
}
}
RelationData model_relations(const Workspace& live,const std::string& id) {
    auto result=metadata_detail::read(live,id,[](const auto& doc) {
        document::validate_file_settings({doc.document_units,doc.document_precision});
        return RelationData{doc.relations,doc.user_parameters,{},static_cast<int>(document::precision_value(doc.document_precision,"decimal_places",3))};
    });
    if(const auto* part=live.open_part(id))result.model_values=document::physical_values(part->session.document(),part->session.calculated_boundaries());
    else result.model_values=assembly::physical_values(live.open_assembly(id)->session.document());
    return result;
}
bool set_model_relations(Workspace& live,const std::string& id,std::string relations) {
    const document::RelationProgram program(relations);const auto before=model_relations(live,id);
    metadata_detail::read(live,id,[&](const auto& doc){
        // Validate against current persisted values without publishing results
        // or calculating geometry. Pending physical analysis still has known
        // quantity types, so use finite validation placeholders only for the
        // missing values. Regenerate/Save remain the evaluation commits.
        auto validation_values=before.model_values;
        for(const auto* name:{"model.mass","model.area","model.volume","material.density"})
            validation_values.try_emplace(name,0.);
        for(const auto* name:part_length_inputs)validation_values.try_emplace(name,0.);
        auto draft=doc;draft.relations=relations;
        for(const auto& port:program.routing_ports())for(const auto& ref:port.references) {
            if(ref.instance_path.empty())continue;
            if constexpr(requires{doc.components;}) {
                try {if(assembly::InstancePath::decode(ref.instance_path).encoded()==ref.instance_path)continue;}
                catch(const std::invalid_argument&) {}
            }
            throw document::RelationError(port.line,1,"Invalid routing port definition.",port.name);
        }
        if(!program.component_relations().empty()) {
            for(const auto& link:program.component_relations())if(!link.occurrence.empty()) {
                if constexpr(requires{doc.find_occurrence(link.occurrence);}) {
                    if(doc.find_occurrence(link.occurrence))continue;
                }
                throw document::RelationError(link.line,1,"Select an original immediate component.",link.occurrence);
            }
            static_cast<void>(program.component_drivers(relation_inputs(draft,validation_values),before.decimal_places,
                draft.document_units.at("Angle")=="rad"?180./std::numbers::pi:1.));
        }
        apply_relation_parameters(draft,validation_values);return true;
    });
    return metadata_detail::write(live,id,[&](auto& doc) {
        doc.relations=std::move(relations);
    },[](const auto& a,const auto& b){return a.relations==b.relations;});
}
document::MaterialData material_data(const Workspace& live,const std::string& id) {
    const auto* part=live.open_part(id);
    if(!part)throw std::invalid_argument("Material requires an open Part document.");
    return material(part->session.document());
}
bool set_material_data(Workspace& live,const std::string& id,document::MaterialData values) {
    auto* part=live.open_part(id);
    if(!part)throw std::invalid_argument("Material requires an open Part document.");
    document::validate_material(values);
    std::erase_if(values.units,[](const auto& entry){return entry.second.empty();});
    std::erase_if(values.descriptions,[](const auto& entry){return entry.second.empty();});
    auto next=part->session.document();
    next.physical_parameters=std::move(values.properties);next.physical_parameter_units=std::move(values.units);
    next.material_parameter_descriptions=std::move(values.descriptions);
    if(material(next)==material(part->session.document()))return false;
    // Publish the template's derived metadata in this same Undo step.
    // Parts without material relations keep manual parameter ownership.
    if(next.relations.find("material.name")!=std::string::npos ||
       next.relations.find("material.condition")!=std::string::npos)
        apply_physical_relation_parameters(next,part_relation_values(next,part->session.calculated_boundaries()));
    commit_part_document(live,id,std::move(next),part->session.calculated_boundaries());
    return true;
}
document::FamilyTable family_table(const Workspace& live,const std::string& requested) {
    const auto id=family_owner(live,requested);
    return metadata_detail::read(live,id,[](const auto& doc){return document::parse_family_table(doc.family_table);});
}
document::FamilyTable prepare_unbend_family_table(const Workspace& live,const std::string& requested,
        const std::string& unbend,std::string name) {
    const auto owner=family_owner(live,requested);
    const auto* generic=live.open_part(owner);
    const auto* source=live.open_part(requested);
    const auto* feature=generic?generic->session.document().find_container(unbend):nullptr;
    if(!source||!feature||feature->feature_kind!=document::FeatureKind::Unbend)
        throw std::invalid_argument("Select an Unbend in an open Part.");
    auto table=family_table(live,owner);
    document::FamilyInstance row;
    const auto& member=source->session.document().family;
    if(!member.parent_id.empty()) {
        const auto original=std::ranges::find(table.instances,member.row_id,&document::FamilyInstance::id);
        if(original==table.instances.end())throw std::invalid_argument("Family variant no longer exists.");
        row.values=original->values;
    }
    const auto base=name;
    const auto used=[&](const std::string& candidate) {
        return candidate==generic->session.document().name||
            std::ranges::any_of(table.instances,[&](const auto& instance){return instance.name==candidate;});
    };
    for(int suffix=2;used(name);++suffix)name=base+"_"+std::to_string(suffix);
    row.name=std::move(name);
    const document::FamilyColumn binding{"feature",unbend,{}};
    auto column=std::ranges::find_if(table.bindings,[&](const auto& entry){return entry.second==binding;});
    std::string column_name;
    if(column!=table.bindings.end())column_name=column->first;
    else {
        column_name=feature->name;
        for(int suffix=2;table.bindings.contains(column_name);++suffix)
            column_name=feature->name+" ("+std::to_string(suffix)+")";
        table.columns.push_back(column_name);table.bindings.emplace(column_name,binding);
    }
    row.values[column_name]="yes";
    table.instances.push_back(std::move(row));
    document::validate_family_table(table,generic->session.document().name);
    validate_family_references(live,owner,table);
    return table;
}
bool set_family_table(Workspace& live,const std::string& requested,document::FamilyTable values) {
    const auto id=family_owner(live,requested);
    const auto name=metadata_detail::read(live,id,[](const auto& doc){return doc.name;});
    document::validate_family_table(values,name);
    validate_family_references(live,id,values);
    live.require_part_write(id);
    const auto previous=family_table(live,id);
    for(auto& row:values.instances)if(row.id.empty()) {
        const auto old=std::ranges::find(previous.instances,row.name,&document::FamilyInstance::name);
        row.id=old==previous.instances.end()?document::PartDocument::create_default().document_id:old->id;
    }

    for(auto& instance:values.instances)for(const auto& column:values.columns)instance.values.try_emplace(column,"");
    const auto serialized=document::serialize_family_table(values);
    return metadata_detail::write(live,id,[&](auto& doc){doc.family_table=serialized;},[](const auto& a,const auto& b){return a.family_table==b.family_table;});
}
}
