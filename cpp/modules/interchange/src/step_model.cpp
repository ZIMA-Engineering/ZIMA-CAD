#include <zima/document/file_path.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/document/component_source.hpp>
#include <zima/interchange/step_model.hpp>
#include <zima/assembly/physical_properties.hpp>
#include <zima/interchange/step.hpp>
#include "history_recovery.hpp"
#include "ifc_labels.hpp"
#include <zima/document/precision.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/step_source_document.hpp>
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <iomanip>
#include <memory>
#include <stdexcept>
#include <chrono>
#include <cstdio>
#include <cstdlib>
namespace zima::interchange {
namespace {
std::string insert_body(document::PartDocument& doc, document::BodyHistoryGraph& graph,
        document::HistoryContainer container,
        const StepPart& node, bool global, std::size_t import_index = 0) {
    if(graph.bodies().empty()&&!doc.history.empty()) {
        static_cast<void>(document::create_origin_bound_body(graph, doc.document_id, doc.name));
        for(const auto& entry:doc.history_order)graph.insert(entry);
        if(doc.history_order.empty())for(const auto& old:doc.history)
            graph.insert({document::PartHistoryKind::Feature,old.id});
    }
    const auto id=document::create_origin_bound_body(graph, doc.document_id, node.name);
    graph.insert({document::PartHistoryKind::Feature,container.id});
    if(global) {
        auto body=*graph.find(id);
        body.scope.placement={node.global_x,node.global_y,node.global_z,
            node.global_rotation_x,node.global_rotation_y,node.global_rotation_z};
        body.scope.placement.absolute_rotation_x=node.global_rotation_x;
        body.scope.placement.absolute_rotation_y=node.global_rotation_y;
        body.scope.placement.absolute_rotation_z=node.global_rotation_z;
        body.scope.placement=document::body_origin_attachment(doc.document_id, body.scope.placement);
        graph.update_body(std::move(body));
    }
    if(global)graph.move_body(id,import_index);
    doc.history.push_back(std::move(container));
    return id;
}
void apply_imported_appearance(document::PartDocument& doc,
        const std::string& body_id,kernel::Appearance appearance) {
    if(!appearance.body.color.empty())
        doc.appearance.bodies[body_id]=appearance.body;
    for(auto& group:appearance.groups) {
        group.body_id=body_id;
        doc.appearance.groups.push_back(std::move(group));
    }
}
std::string shape_key(const kernel::BodyResult& body) {
    std::ostringstream key;
    key << std::hash<std::string>{}(body.kernel_shape) << std::setprecision(17);
    for (const auto& placement : body.kernel_placements)
        key << '|' << placement.translation.x << ',' << placement.translation.y << ',' << placement.translation.z
            << ',' << placement.rotation_degrees.x << ',' << placement.rotation_degrees.y << ',' << placement.rotation_degrees.z;
    for (const auto& id : body.kernel_compound_bodies) {
        const auto child = shape_key(body.body_outputs.at(id));
        key << '|' << child.size() << ':' << child;
    }
    return key.str();
}
std::string appearance_key(const kernel::Appearance& appearance) {
    std::ostringstream key;
    key<<appearance.body.color;
    for(const auto& [id,style]:appearance.bodies)
        key<<'|'<<id<<'='<<style.color;
    for(const auto& group:appearance.groups) {
        key<<'|'<<group.id<<'='<<group.body_id<<'='<<group.style.color;
        for(const auto& face:group.faces)key<<':'<<face;
    }
    return std::to_string(std::hash<std::string>{}(key.str()));
}
void identify_assembly(kernel::StepProduct& product) {
    std::ostringstream identity;identity<<product.definition_id<<std::setprecision(17);
    for(const auto& child:product.children)identity<<'|'<<child.definition_id<<':'
        <<child.translation.x<<','<<child.translation.y<<','<<child.translation.z<<','
        <<child.rotation_degrees.x<<','<<child.rotation_degrees.y<<','<<child.rotation_degrees.z;
    product.definition_id=identity.str();
}
std::optional<kernel::StepProduct> snapshot_product(const assembly::OccurrenceSnapshot& node,
        const kernel::BodyResult& body,bool include_skeletons,
        const kernel::Appearance& appearance) {
    if(!node.visible||node.manually_suppressed||node.dependency_suppressed)return std::nullopt;
    if(!include_skeletons&&assembly::is_skeleton(node))return std::nullopt;
    kernel::StepProduct product;product.name=node.name;product.definition_id=node.source_document_id;
    product.translation={node.placement.x,node.placement.y,node.placement.z};
    product.rotation_degrees={node.placement.rotation_x,node.placement.rotation_y,node.placement.rotation_z};
    // An Assembly-owned body operation publishes the final compound here.
    // That result is authoritative; recursing would resurrect its uncut
    // children in STEP/IGES.
    if(node.source_kind==assembly::ComponentSourceKind::Assembly&&
       body.kernel_shape.empty()) {
        if(node.children.empty())throw StepProductError(
            StepProductError::Code::CalculationRequired,
            "Podsestava nema ulozenou geometrii ani snimek komponent pro STEP. Provedte Regenerovat.");
        for(const auto& child:node.children) {
            if(!child.visible||child.manually_suppressed||child.dependency_suppressed)continue;
            const auto found=body.body_outputs.find(child.occurrence_id);
            if(found==body.body_outputs.end())throw StepProductError(
                StepProductError::Code::CalculationRequired,
                "Podsestava nemá uloženou geometrii komponent pro STEP. Proveďte Regenerovat.");
            if(auto value=snapshot_product(child,found->second,
                    include_skeletons,appearance))
                product.children.push_back(std::move(*value));
        }
        if(product.children.empty())return std::nullopt;
        identify_assembly(product);
    } else {
        if(body.kernel_shape.empty())throw StepProductError(
            StepProductError::Code::CalculationRequired,
            "STEP díl nemá vypočtené těleso. Proveďte Regenerovat.");
        product.body=body;product.definition_id+=':'+shape_key(body)+
            ":appearance:"+appearance_key(appearance);
        product.appearance=appearance;
    }
    return product;
}
}
StepImportedPart import_step_part(document::PartDocument doc,
        const std::vector<kernel::BodyResult>& previous,const std::filesystem::path& source, std::optional<double> mesh_deflection, bool allow_invalid_geometry,
        std::stop_token stop, const std::filesystem::path& original_source, HistoryRecovery* inferred_history, kernel::StepImportProgress* progress) {
    if (mesh_deflection && (!std::isfinite(*mesh_deflection) || *mesh_deflection<=0))
        throw std::invalid_argument("Import mesh deflection must be positive");
    const auto absolute=std::filesystem::absolute(source);
    const bool profile=std::getenv("ZIMA_CPP_IMPORT_PROFILE")!=nullptr;
    auto started=std::chrono::steady_clock::now();
    const auto phase=[&](const char* name){const auto now=std::chrono::steady_clock::now();if(profile)std::fprintf(stderr,"STEP Part %s: %.3f ms\n",name,std::chrono::duration<double,std::milli>(now-started).count());started=now;};
    auto prepared=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(absolute),"STEP produktovou strukturu nelze načíst",stop,progress);
    auto nodes=inspect_step_parts(*prepared);
    if(!original_source.empty() && QString::fromStdU16String(original_source.extension().u16string()).compare(".ifc",Qt::CaseInsensitive)==0)
        label_ifc_products(nodes,absolute);
    phase("source and product inspection");
    std::vector<document::HistoryContainer> containers;
    std::vector<kernel::StepRequest> requests;
    // Every request here is unplaced and uses the same source and import
    // options. Only the occurrence's container, placement and face owner vary.
    std::map<std::string,std::size_t> definitions;
    std::vector<std::size_t> occurrence_definitions;
    for(const auto& node:nodes)if(!node.assembly) {
        auto container=document::PartDocument::create_imported_step_container(
            original_source.empty()?absolute:std::filesystem::absolute(original_source),node.definition_id,node.name);
        container.imported_step.mesh_deflection=mesh_deflection;
        container.imported_step.allow_invalid_geometry=allow_invalid_geometry;
        const auto [it,first]=definitions.try_emplace(node.definition_id,requests.size());
        occurrence_definitions.push_back(it->second);
        if(first) {
            requests.push_back({document::path_to_utf8(absolute),node.definition_id,{},{},container.id});
            requests.back().allow_invalid_geometry=allow_invalid_geometry;
        }
        containers.push_back(std::move(container));
    }
    if(requests.empty())throw std::runtime_error("STEP neobsahuje žádné díly");
    kernel::OcctKernel kernel;
    auto frozen=kernel.freeze_step_components(requests,prepared.get());
    phase("topology capture and native archive");
    prepared.reset();
    if(progress)progress->publish(kernel::StepImportProgress::Phase::Bodies,0,containers.size());
    if(inferred_history)*inferred_history={};
    if(inferred_history && nodes.size()==1 && frozen.size()==1) {
        const auto& node=nodes.front();
        if(node.global_x==0 && node.global_y==0 && node.global_z==0 &&
           node.global_rotation_x==0 && node.global_rotation_y==0 && node.global_rotation_z==0) {
            if(auto native=recovery::infer_prism(doc,previous,original_source.empty()?absolute:original_source,frozen.front(),stop,*inferred_history))
                return std::move(*native);
        }
    }
    // Commit the complete graph once. set_body_history copies and validates
    // the whole Part, including every previously inserted feature.
    auto graph=doc.body_history;
    doc.history.reserve(doc.history.size()+containers.size());
    std::size_t index=0;
    for(const auto& node:nodes)if(!node.assembly) {
        kernel::check_step_cancelled(stop);
        auto container=std::move(containers.at(index));
        const auto def=occurrence_definitions.at(index);
        const auto& component=frozen.at(def);
        container.imported_step.frozen_brep=component.brep;
        container.imported_step.topology=component.topology;
        auto appearance=component.appearance;
        const auto& owner=requests[def].reference_owner_id;
        if(owner!=container.id) {
            const auto prefix=owner+"::";
            for(auto& group:appearance.groups)for(auto& face:group.faces)
                if(face.starts_with(prefix))face.replace(0,owner.size(),container.id);
        }
        const auto body_id=insert_body(doc,graph,std::move(container),node,true,index);
        apply_imported_appearance(doc,body_id,std::move(appearance));
        ++index;
        if(progress)progress->publish(kernel::StepImportProgress::Phase::Bodies,index,containers.size());
    }
    if(progress)progress->publish(kernel::StepImportProgress::Phase::Evaluating);
    doc.set_body_history(std::move(graph));
    phase("source disposal and history ownership");
    kernel::check_step_cancelled(stop);
    auto calculated=kernel.evaluate_history_incremental(doc.kernel_operations(),previous);
    phase("history calculation and publication packet");
    return {std::move(doc),std::move(calculated),{}};
}
StepAssemblyImport import_step_assembly(const std::filesystem::path& source,
        const std::filesystem::path& directory,const std::map<std::string,std::string>& precision, std::optional<double> mesh_deflection, bool allow_invalid_geometry,
        std::stop_token stop, const std::filesystem::path& original_source, kernel::StepImportProgress* progress) {
    if (mesh_deflection && (!std::isfinite(*mesh_deflection) || *mesh_deflection<=0))
        throw std::invalid_argument("Import mesh deflection must be positive");
    const auto absolute=std::filesystem::absolute(source);
    auto prepared=std::make_unique<kernel::StepSourceDocument>(document::path_to_utf8(absolute),"STEP produktovou strukturu nelze načíst",stop,progress);
    const auto nodes=inspect_step_parts(*prepared);
    if(nodes.empty())throw std::runtime_error("STEP neobsahuje produktovou strukturu");
    StepAssemblyImport result;
    std::map<std::string,std::size_t> parts,assemblies;
    std::set<std::string> definitions;
    std::vector<const StepPart*> unique_parts;
    std::vector<document::HistoryContainer> containers;
    std::vector<kernel::StepRequest> requests;
    for(const auto& node:nodes)if(!node.assembly&&definitions.insert(node.definition_id).second) {
        unique_parts.push_back(&node);
        auto container=document::PartDocument::create_imported_step_container(
            original_source.empty()?absolute:std::filesystem::absolute(original_source),node.definition_id,node.name);
        container.imported_step.mesh_deflection=mesh_deflection;
        container.imported_step.allow_invalid_geometry=allow_invalid_geometry;
        requests.push_back({document::path_to_utf8(absolute),node.definition_id,{},{},container.id});
        requests.back().allow_invalid_geometry=allow_invalid_geometry;containers.push_back(std::move(container));
    }
    kernel::OcctKernel kernel;
    auto frozen=kernel.freeze_step_components(requests,prepared.get(),true);
    prepared.reset();
    for(std::size_t i=0;i<unique_parts.size();++i) {
        if(progress)progress->publish(kernel::StepImportProgress::Phase::Parts,i,unique_parts.size());
        kernel::check_step_cancelled(stop);
        const auto skip=[&](std::string reason) {
            const auto occurrences=std::ranges::count(
                nodes,unique_parts[i]->definition_id,&StepPart::definition_id);
            result.skipped_parts.push_back({unique_parts[i]->definition_id,
                unique_parts[i]->definition_name.empty()?unique_parts[i]->name:
                    unique_parts[i]->definition_name,
                std::move(reason),
                static_cast<std::size_t>(occurrences)});
        };
        if(!frozen[i].error.empty()) {
            skip(std::move(frozen[i].error));
            continue;
        }
        auto doc=document::PartDocument::create_default();doc.name=unique_parts[i]->definition_name;doc.document_precision=precision;
        auto container=std::move(containers[i]);
        container.imported_step.frozen_brep=std::move(frozen[i].brep);
        container.imported_step.topology=std::move(frozen[i].topology);
        auto graph=doc.body_history;
        const auto body_id=insert_body(doc,graph,std::move(container),
            *unique_parts[i],false);
        doc.set_body_history(std::move(graph));
        apply_imported_appearance(doc,body_id,
            std::move(frozen[i].appearance));
        std::vector<kernel::BodyResult> calculated;
        try {
            calculated=kernel.evaluate_history(doc.kernel_operations());
        } catch(const kernel::InvalidStepShape& error) {
            skip(error.what());
            continue;
        }
        parts[unique_parts[i]->definition_id]=result.parts.size();
        result.parts.push_back({std::move(doc),std::move(calculated),directory/("part-"+std::to_string(i+1)+".prtz")});
    }
    if(progress)progress->publish(kernel::StepImportProgress::Phase::Hierarchy);
    std::map<std::string, kernel::BodySnapshot> source_snapshots;
    const auto assembled=[&](const StepImportedAssembly& generated,const std::string& name) {
        if (const auto found=source_snapshots.find(generated.document.document_id);
            found!=source_snapshots.end()) {
            auto value=assembly::AssemblyDocument::create_part_occurrence(name,
                generated.document.document_id,generated.path,found->second);
            value.source_kind=assembly::ComponentSourceKind::Assembly;
            value.nested_snapshot=generated.document.occurrence_snapshot();
            if(!original_source.empty())assembly::capture_nested_mass(value,generated.document);
            return value;
        }
        auto value=assembly::AssemblyDocument::create_assembly_occurrence(name,
            generated.document.document_id,generated.path,generated.document);
        if(!original_source.empty())assembly::capture_nested_mass(value,generated.document);
        source_snapshots.emplace(generated.document.document_id,value.calculated_source);
        return value;
    };
    std::set<std::string> visiting;
    std::set<std::string> empty_assemblies;
    std::function<std::optional<assembly::PartOccurrence>(const StepPart&)> occurrence;
    occurrence=[&](const StepPart& node) {
        kernel::check_step_cancelled(stop);
        assembly::PartOccurrence child;
        if(node.assembly) {
            if(empty_assemblies.contains(node.definition_id))
                return std::optional<assembly::PartOccurrence>{};
            if(visiting.contains(node.definition_id))throw std::runtime_error("Cyklická STEP sestava");
            if(!assemblies.contains(node.definition_id)) {
                visiting.insert(node.definition_id);
                auto doc=assembly::AssemblyDocument::create_default();doc.name=node.definition_name;doc.document_precision=precision;
                for(const auto& nested:nodes)if(nested.parent_path==node.component_path)
                    if(auto value=occurrence(nested))
                        doc.components.push_back(std::move(*value));
                visiting.erase(node.definition_id);
                if(doc.components.empty()) {
                    empty_assemblies.insert(node.definition_id);
                    return std::optional<assembly::PartOccurrence>{};
                }
                const auto index=result.assemblies.size();assemblies[node.definition_id]=index;
                result.assemblies.push_back({std::move(doc),directory/("assembly-"+std::to_string(index+1)+".asmz")});
            }
            const auto& generated=result.assemblies.at(assemblies.at(node.definition_id));
            child=assembled(generated,node.name);
        } else {
            const auto part=parts.find(node.definition_id);
            if(part==parts.end())return std::optional<assembly::PartOccurrence>{};
            const auto& generated=result.parts.at(part->second);
            auto found=source_snapshots.find(generated.document.document_id);
            if(found==source_snapshots.end()) {
                auto snapshot=generated.calculated.back();
                snapshot.body_boundaries.clear();
                snapshot.body_inputs.clear();
                found=source_snapshots.emplace(generated.document.document_id,std::move(snapshot)).first;
            }
            child=assembly::AssemblyDocument::create_part_occurrence(node.name,generated.document.document_id,generated.path,found->second);
            if(!original_source.empty())assembly::capture_part_mass(child,generated.document);
        }
        child.placement={node.x,node.y,node.z,node.rotation_x,node.rotation_y,node.rotation_z};
        return std::optional<assembly::PartOccurrence>{std::move(child)};
    };
    std::vector<assembly::PartOccurrence> roots;
    for(const auto& node:nodes)if(node.parent_path.empty())
        if(auto value=occurrence(node))roots.push_back(std::move(*value));
    // A single assembly at identity already is the STEP document root.
    if(roots.size()==1&&roots.front().source_kind==assembly::ComponentSourceKind::Assembly&&
            roots.front().placement==assembly::ComponentPlacement{}) {
        const auto root_id=roots.front().source_document_id;
        result.root_index=std::ranges::find_if(result.assemblies,[&](const auto& a){return a.document.document_id==root_id;})-result.assemblies.begin();
    } else {
        auto root=assembly::AssemblyDocument::create_default();root.name=document::path_to_utf8((original_source.empty()?source:original_source).stem());root.document_precision=precision;
        root.components=std::move(roots);result.root_index=result.assemblies.size();
        result.assemblies.push_back({std::move(root),directory/"step-root.asmz"});
    }
    if(result.parts.empty())throw std::runtime_error("STEP neobsahuje žádné platné díly");
    const auto& root=result.assemblies.at(result.root_index);
    result.root_occurrence=assembled(root,root.document.name);
    return result;
}
kernel::StepProduct step_product(const document::PartDocument& doc,const std::vector<kernel::BodyResult>& calculated) {
    if(calculated.empty())throw std::runtime_error("Part nemá vypočtené těleso. Proveďte Regenerovat.");
    kernel::StepProduct root;root.name=doc.name;root.definition_id=doc.document_id;
    const auto& output=calculated.back();
    const auto captured_appearance=document::component_appearance(doc);
    if(doc.body_history.bodies().empty()) {
        root.body=output;root.appearance=captured_appearance;
    }
    else for(const auto& id:doc.body_history.available_before(doc.body_history.order().size())) {
        if(const auto* body=doc.body_history.find(id);body&&(!body->visible||body->suppressed))continue;
        if(const auto* boolean=doc.body_history.find_boolean(id);boolean&&(!boolean->visible||boolean->suppressed))continue;
        const auto found=output.body_outputs.find(id);if(found==output.body_outputs.end())continue;
        if(found->second->kernel_shape.empty())continue;
        kernel::StepProduct child;child.definition_id=id;child.body=found->second;
        child.appearance=captured_appearance;
        if(const auto style=captured_appearance.bodies.find(id);
                style!=captured_appearance.bodies.end())
            child.appearance.body=style->second;
        if(const auto* body=doc.body_history.find(id))child.name=body->name;
        else {const auto& booleans=doc.body_history.booleans();const auto b=std::ranges::find(booleans,id,&document::BodyBoolean::id);child.name=b==booleans.end()?doc.name:b->name;}
        root.children.push_back(std::move(child));
    }
    if(root.children.empty()&&root.body.kernel_shape.empty())throw std::runtime_error("Part nemá viditelné těleso pro STEP");
    return root;
}
kernel::StepProduct step_product(const assembly::AssemblyDocument& doc,bool include_skeletons) {
    kernel::StepProduct root;root.name=doc.name;root.definition_id=doc.document_id;
    for(const auto& node:doc.occurrence_snapshot()) {
        const auto* component=doc.find_occurrence(node.occurrence_id);
        auto appearance=component->appearance_override.value_or(
            component->appearance);
        if(component->body_color_override)
            appearance.body.color=*component->body_color_override;
        else if(!component->body_color.empty())
            appearance.body.color=component->body_color;
        if(auto product=snapshot_product(node,component->calculated_source,
                include_skeletons,appearance))
            root.children.push_back(std::move(*product));
    }
    if(root.children.empty())throw StepProductError(
        StepProductError::Code::EmptyGeometry,
        "Sestava nemá viditelné díly pro STEP");
    identify_assembly(root);return root;
}
}
