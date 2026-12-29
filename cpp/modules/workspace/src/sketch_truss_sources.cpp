#include <zima/workspace/sketch_truss.hpp>
#include <zima/workspace/frame_layout.hpp>
#include <zima/workspace/workspace.hpp>
#include <zima/workspace/family_operations.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/physical_properties.hpp>
#include <algorithm>
#include <cmath>
#include <charconv>
#include <zima/document/engineering_metadata.hpp>
#include <zima/kernel/dimension_layout.hpp>
#include <map>
#include <set>

namespace zima::workspace::truss {
namespace {
[[noreturn]] void unavailable(){throw std::invalid_argument("Unavailable truss sketch");}

template<class Owner,class Accept>
std::vector<SketchInput> extract(const std::vector<sketcher::Sketch>& sketches,
    Owner resolve_owner, const Occurrence& source,
    const std::vector<kernel::KernelRigidPlacement>& frames, double mm, bool frame_normals, Accept accept) {
    std::vector<SketchInput> result;
    std::vector<kernel::ModelEnvelope> transforms;
    for(auto it=frames.rbegin();it!=frames.rend();++it)
        transforms.push_back(kernel::annotation_frame(it->translation,it->rotation_degrees));
    for(const auto& sketch:sketches) {
        if(sketch.suppressed || (sketch.segments.empty()&&sketch.arcs.empty()) ||
           std::ranges::any_of(sketch.external_references,[](const auto& r){return r.broken;}))continue;
        const auto* owner=sketch.owner_container_id.empty()?nullptr:resolve_owner(sketch);
        if(!sketch.owner_container_id.empty()&&(!owner||owner->suppressed||!owner->placement.reference_valid))continue;
        auto body=kernel::annotation_frame({},{});
        SketchInput input{sketch.name,sketch.id,{},sketch.owner_container_id,{},{},{}};
        if(!accept(sketch,body,input))continue;
        if(frame_normals&&owner&&!owner->name.empty())input.name=owner->name;
        // Transform directions without subtracting large world coordinates.
        const auto rotate=[](const auto& frame,Point p){
            using namespace kernel;
            return dimension_add(dimension_add(dimension_scale(frame.axes[0],p.x),
                dimension_scale(frame.axes[1],p.y)),dimension_scale(frame.axes[2],p.z));
        };
        Point section_normal{};
        if(frame_normals){
            section_normal=rotate(body,sketch.normal());
            for(const auto& frame:transforms)section_normal=rotate(frame,section_normal);
        }
        std::map<std::string,Point> points;
        for(const auto& p:sketch.points){
            auto placed=body.world(sketch.world_point(p.x,p.y));
            for(const auto& frame:transforms)placed=frame.world(placed);
            points.emplace(p.id,Point{mm*placed.x,mm*placed.y,mm*placed.z});
        }
        for(const auto& edge:sketch.segments)if(!edge.construction&&!edge.centerline) {
            input.lines.push_back({{source.path,source.document,sketch.id,edge.id},
                points.at(edge.first_point_id),points.at(edge.second_point_id),edge.first_point_id,edge.second_point_id,{},section_normal});
        }
        for(const auto& arc:sketch.arcs)if(!arc.construction&&!arc.centerline){
            using namespace kernel;
            const auto placed=[&](double x,double y){
                auto p=body.world(sketch.world_point(x,y));
                for(const auto& frame:transforms)p=frame.world(p);
                return p;
            };
            const auto origin=placed(0,0);
            const auto normal=dimension_unit(dimension_cross(dimension_sub(placed(1,0),origin),dimension_sub(placed(0,1),origin)));
            const auto center=points.at(arc.center_point_id);
            const auto a=points.at(arc.start_point_id);
            const auto r=dimension_sub(a,center);
            if(std::abs(std::hypot(r.x,r.y,r.z)-mm*arc.radius)>tolerance_mm||arc.end_angle==arc.start_angle)unavailable();
            input.lines.push_back({{source.path,source.document,sketch.id,arc.id},
                a,points.at(arc.end_point_id),arc.start_point_id,arc.end_point_id,
                {center,normal,arc.end_angle-arc.start_angle},section_normal});
        }
        if(!input.lines.empty())result.push_back(std::move(input));
    }
    return result;
}
}
enum class SourceScope { Truss, Frame };
static std::vector<Occurrence> collect_occurrences(const Workspace& live,const std::string& root,SourceScope scope){
    if(const auto* opened=live.open_part(root))return {{opened->session.document().name,{},root}};
    const auto* top=live.open_assembly(root);
    if(!top)unavailable();
    const auto& assembly=top->session.document();
    std::vector<Occurrence> result;
    if(!assembly.sketches.empty())result.push_back({assembly.name,{},root});
    const auto visit=[&](auto&& self,const assembly::OccurrenceSnapshot& node,
                         const assembly::InstancePath& parent,const std::string& label)->void {
        if(node.manually_suppressed||node.dependency_suppressed||node.source_missing||
           !node.placement_valid||node.invalid_imported_geometry)return;
        const auto instance=parent.child(node.occurrence_id);
        const auto title=label.empty()?node.name:label+" / "+node.name;
        if(node.source_kind==assembly::ComponentSourceKind::Part) {
            if(scope==SourceScope::Frame&&!assembly::is_skeleton(node))return;
            result.push_back({title,instance.encoded(),node.source_document_id});
        }else for(const auto& child:node.children)self(self,child,instance,title);
    };
    for(const auto& node:assembly.occurrence_snapshot())visit(visit,node,{},{});
    return result;
}
std::vector<Occurrence> occurrences(const Workspace& live,const std::string& root){
    return collect_occurrences(live,root,SourceScope::Truss);
}

void MaterialInput::assign(document::TrussSection& s)const{
    s.material=material;
    s.young_MPa=young_MPa;
    if(s.bending.shear_MPa>0.)s.bending.shear_MPa=material.shear_MPa;
    // An active thermal load is independently authored. Never overwrite its
    // coefficient on an unchanged material confirmation.
    if(s.temperature.delta_K==0.)s.temperature.expansion_per_K=expansion_per_K.value_or(0.);
}
std::optional<MaterialInput> member_material(const document::MaterialData& data,bool from_part,unsigned axis){
    if(axis<1||axis>3)return {};
    const auto name=data.properties.find("MATERIAL_NAME");
    if(name==data.properties.end()||name->second.find_first_not_of(" \t\n\r")==std::string::npos)return {};
    struct DensityInput {
        const std::map<std::string,std::string>& physical_parameters;
        const std::map<std::string,std::string>& physical_parameter_units;
    };
    const auto rho=document::material_density_kg_mm3(DensityInput{data.properties,data.units});
    if(!rho||!std::isfinite(*rho*1.e9)||*rho<=0.)return {};
    const auto number=[&](const char* key)->std::optional<double>{
        const auto it=data.properties.find(key);
        if(it==data.properties.end())return {};
        const auto& text=it->second;
        double v{};
        const auto parsed=std::from_chars(text.data(),text.data()+text.size(),v);
        if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||!std::isfinite(v))return {};
        return v;
    };
    const auto modulus=[&](const char* key){
        const auto value=number(key);
        const auto u=data.units.find(key);
        if(!value||u==data.units.end())return 0.;
        static const std::map<std::string,double> factors{{"MPa",1.},{"GPa",1000.},{"Pa",1.e-6},{"kPa",.001},{"psi",.006894757293168}};
        const auto scale=factors.find(u->second);
        return scale==factors.end()?0.:*value*scale->second;
    };
    // Directional reference values for members never imply an isotropic
    // continuum or a strength grade for the solid FEM solver.
    const bool directional=data.properties.contains("YOUNG_MODULUS_1")||
        data.properties.contains("YOUNG_MODULUS_2")||data.properties.contains("YOUNG_MODULUS_3");
    static constexpr const char* young[]{"YOUNG_MODULUS","YOUNG_MODULUS_1","YOUNG_MODULUS_2","YOUNG_MODULUS_3"};
    static constexpr const char* shear[]{"SHEAR_MODULUS","SHEAR_MODULUS_12","SHEAR_MODULUS_12","SHEAR_MODULUS_13"};
    if(!directional)axis=0;
    const double e=modulus(young[axis]);
    const auto* key=shear[axis];
    double g=modulus(key);
    if(!directional&&!data.properties.contains(key)){
        const auto nu=number("POISSON_RATIO");
        if(nu&&*nu>-1.&&*nu<.5)g=e/(2.*(1.+*nu));
    }
    if(!std::isfinite(e)||!std::isfinite(g)||e<=0.||g<=0.)return {};
    auto alpha=number("THERMAL_EXPANSION_COEFFICIENT");
    if(alpha){
        const auto unit=data.units.find("THERMAL_EXPANSION_COEFFICIENT");
        if(unit==data.units.end())alpha.reset();
        else if(unit->second=="1/F")*alpha*=1.8;
        else if(unit->second!="1/C"&&unit->second!="1/K")alpha.reset();
        if(alpha&&!std::isfinite(*alpha))return {};
    }
    return MaterialInput{{name->second,*rho*1.e9,g,from_part,axis},e,alpha};
}

static std::vector<SketchInput> collect_sketches(const Workspace& live,const std::string& root,
        const Occurrence& source,SourceScope scope,const assembly::AssemblyDocument* refreshed=nullptr){
    std::vector<kernel::KernelRigidPlacement> frames;
    const auto* assembly=live.open_assembly(root);
    if(source.path.empty()){
        if(source.document!=root)unavailable();
        if(assembly){
            const auto& top=refreshed?*refreshed:assembly->session.document();
            // A standalone Sketch can also occupy a feature row in Assembly
            // history. A material operation's private profile is never a frame input.
            const auto resolve=[&](const auto& sk)->const document::HistoryContainer*{
                if(const auto* owner=top.find_sketch_container(sk.owner_container_id))return owner;
                if(scope!=SourceScope::Frame)return nullptr;
                const auto* cut=top.find_cut(sk.owner_container_id);
                if(!cut||cut->definition.feature_kind!=document::FeatureKind::Feature||
                   cut->definition.feature.type!=document::FeatureType::Sketch||
                   cut->definition.feature.sketch_id!=sk.id||!cut->target_occurrence_ids.empty()||
                   cut->reference_result->calculation_errors.contains(cut->definition.id))return nullptr;
                return &cut->definition;
            };
            return extract(top.sketches,resolve,source,frames,
                document::length_unit_mm(top.document_units.at("Length")),scope==SourceScope::Frame,[&](const auto& sketch,auto&,SketchInput&){
                    return top.history_visible(sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id);
                });
        }
    }else{
        const auto path=assembly::InstancePath::decode(source.path);
        const auto address=live.resolve_occurrence(root,path);
        if(!assembly||!address||address->source_document_id!=source.document||
            address->source_kind!=assembly::ComponentSourceKind::Part)unavailable();
        frames=live.occurrence_placements(root,path);
    }
    const document::PartDocument* part=nullptr;
    std::optional<document::PartDocument> owned;
    if(const auto* state=live.open_part(source.document))part=&state->session.document();
    else if(!source.path.empty()){
        const auto file=live.occurrence_source_file(root,assembly::InstancePath::decode(source.path));
        if(!file)unavailable();
        part=live.cached_part_source_document(*file,source.document);
        if(!part){
            std::vector<kernel::BodyResult> boundaries;
            owned=read_family_part(&live,*file,source.document,boundaries);
            part=&*owned;
        }
    }
    if(!part||part->document_id!=source.document)unavailable();
    const auto mm=document::length_unit_mm(part->document_units.at("Length"));
    if(assembly&&document::length_unit_mm(assembly->session.document().document_units.at("Length"))!=mm)unavailable();
    auto choices=extract(part->sketches,[&](const auto& sk){return part->find_container(sk.owner_container_id);},source,frames,mm,scope==SourceScope::Frame,[&](const auto& sketch,auto& frame,SketchInput& input){
        const auto& owner=sketch.owner_container_id.empty()?sketch.id:sketch.owner_container_id;
        if(part->reference_errors.contains(owner)||part->reference_errors.contains(sketch.id))return false;
        if(scope==SourceScope::Frame&&!sketch.owner_container_id.empty()){
            // Exclude the private profiles of material features in a Skeleton.
            const auto* container=part->find_container(owner);
            if(!container||(container->feature_kind!=document::FeatureKind::Sketch&&
                    !(container->feature_kind==document::FeatureKind::Feature&&
                      container->feature.type==document::FeatureType::Sketch)))return false;
        }
        if(const auto* body=part->body_owner_for_object(owner)){
            if(body->suppressed||!body->scope.placement.reference_valid)return false;
            const auto row=std::ranges::find(body->entries,owner,&document::PartHistoryEntry::id);
            if(row==body->entries.end()||std::size_t(row-body->entries.begin())>=body->cursor)return false;
            input.body=body->scope.id;
            input.body_name=body->name;
            frame=kernel::annotation_frame(body->scope.translation(),body->scope.rotation_degrees());
        }else {
            const auto row=std::ranges::find(part->history_order,owner,&document::PartHistoryEntry::id);
            if(row!=part->history_order.end()&&std::size_t(row-part->history_order.begin())>=part->effective_history_cursor())return false;
        }
        return true;
    });
    if(scope==SourceScope::Frame){
        // A Skeleton point extrusion authors one straight rail per native
        // point. Use the exact linear reference and its two logical ends.
        std::vector<kernel::ModelEnvelope> transforms;
        for(auto it=frames.rbegin();it!=frames.rend();++it)
            transforms.push_back(kernel::annotation_frame(it->translation,it->rotation_degrees));
        for(const auto& feature:part->history){
            if(feature.feature_kind!=document::FeatureKind::Feature||feature.suppressed||
               !feature.feature.point_curves()||part->reference_errors.contains(feature.id)||
               part->reference_errors.contains(feature.feature.sketch_id))continue;
            auto body=kernel::annotation_frame({},{});
            if(const auto* owner=part->body_owner_for_object(feature.id)){
                const auto row=std::ranges::find(owner->entries,feature.id,&document::PartHistoryEntry::id);
                if(owner->suppressed||!owner->scope.placement.reference_valid||
                    row==owner->entries.end()||std::size_t(row-owner->entries.begin())>=owner->cursor)continue;
                body=kernel::annotation_frame(owner->scope.translation(),owner->scope.rotation_degrees());
            }else{
                const auto row=std::ranges::find(part->history_order,feature.id,&document::PartHistoryEntry::id);
                if(row!=part->history_order.end()&&std::size_t(row-part->history_order.begin())>=part->effective_history_cursor())continue;
            }
            const auto place=[&](Point p){
                p=body.world(p);
                for(const auto& frame:transforms)p=frame.world(p);
                return kernel::dimension_scale(p,mm);
            };
            SketchInput rails{feature.name,feature.id,{},feature.id};
            const auto mesh=part->feature_result_mesh(feature);
            for(const auto& edge:mesh.original_references.edges){
                const auto& exact=edge.exact_spline;
                if(!exact||exact->degree!=1||exact->poles.size()!=2||
                        !edge.reference.semantic_key.starts_with("curve:from:"))continue;
                const auto& ends=edge.edge_treatment_endpoint_references;
                rails.lines.push_back({{source.path,source.document,feature.id,edge.reference.semantic_key},
                    place(exact->poles.front()),place(exact->poles.back()),ends.at(0).semantic_key,ends.at(1).semantic_key});
            }
            if(!rails.lines.empty())choices.push_back(std::move(rails));
        }
        return choices;
    }
    const document::MaterialData data{part->physical_parameters,part->physical_parameter_units,{}};
    for(unsigned axis=1;axis<=3;++axis)if(auto material=member_material(data,true,axis)){
        for(auto& sk:choices)sk.materials[axis-1]=material;
        if(!material->material.axis)break;
    }
    std::set<std::string> indexed;
    for(auto& sk:choices)if(!sk.body.empty()&&indexed.insert(sk.body).second){
        if(const auto* body=part->body_history.find(sk.body))
            for(const auto& entry:body->entries)sk.body_features.push_back(entry.id);
    }
    return choices;
}
std::vector<SketchInput> sketches(const Workspace& live,const std::string& root,const Occurrence& source){
    return collect_sketches(live,root,source,SourceScope::Truss);
}
Edit prepare(const Workspace& live,const std::string& root,unsigned study_id) {
    const auto capture=[&](const auto& state){
        const auto& studies=state.session.document().sketch_trusses;
        if(!study_id)study_id=studies.empty()?1:studies.rbegin()->first+1;
        if(!study_id)unavailable();
        Edit edit{root,state.runtime_identity,state.session.data_generation(),std::nullopt,study_id};
        if(const auto found=studies.find(study_id);found!=studies.end())edit.initial=found->second;
        return edit;
    };
    if(const auto* part=live.open_part(root))return capture(*part);
    if(const auto* assembly=live.open_assembly(root))return capture(*assembly);
    unavailable();
}
bool commit(Workspace& live,const Edit& edit,const std::optional<Definition>& value) {
    if(!edit.study_id)unavailable();
    const auto current=prepare(live,edit.root,edit.study_id);
    if(current.identity!=edit.identity || current.generation!=edit.generation || edit.initial!=current.initial)
        unavailable();
    if(value==edit.initial)return false;
    auto* assembly=live.open_assembly(edit.root);
    if(value)document::validate_truss(*value,assembly!=nullptr);
    const auto update=[&](auto& next){
        if(value)next.sketch_trusses.insert_or_assign(edit.study_id,*value);
        else next.sketch_trusses.erase(edit.study_id);
    };
    if(assembly){
        auto next=assembly->session.document();update(next);
        assembly->session.commit(std::move(next));
    }else{
        auto next=live.open_part(edit.root)->session.document();update(next);
        commit_part_document_metadata(live,edit.root,std::move(next));
    }
    return true;
}
} // namespace zima::workspace::truss

namespace zima::workspace::frame {
std::vector<SketchSource> sketch_sources(const Workspace& live,const std::string& root,const assembly::AssemblyDocument* refreshed){
    const auto* assembly=live.open_assembly(root);
    if(!assembly)throw std::invalid_argument("Invalid planar frame layout");
    std::vector<SketchSource> result;
    for(const auto& source:truss::collect_occurrences(live,root,truss::SourceScope::Frame)){
        auto inputs=truss::collect_sketches(live,root,source,truss::SourceScope::Frame,refreshed);
        for(auto& input:inputs){
            const auto label=source.path.empty()&&!assembly->path.empty()
                ? document::path_to_utf8(assembly->path.filename()):source.name;
            auto& sk=result.emplace_back(SketchSource{input.id,
                (input.name.empty()?input.id:input.name)+"  ·  "+label,
                input.id,source.path,std::move(input.lines)});
            if(!source.path.empty()){
                // Frame positions use one opaque sketch key. Keep local IDs unchanged
                // and scope external IDs to the exact occurrence and source document.
                sk.id="skeleton:"+source.path+":"+source.document+":"+input.id;
                for(auto& line:sk.lines)line.source.sketch=sk.id;
            }
        }
    }
    return result;
}
} // namespace zima::workspace::frame
