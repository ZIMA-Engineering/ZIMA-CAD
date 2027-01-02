#include <zima/workspace/inserted_stock.hpp>
#include <zima/workspace/assembly_fem_welds.hpp>
#include <zima/assembly/weld_support.hpp>
#include <zima/workspace/assembly_weld.hpp>
#include <zima/workspace/body_link_operations.hpp>
#include <zima/workspace/document_dependencies.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/native_documents.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <zima/document/file_path.hpp>
#include <zima/document/physical_properties.hpp>
#include <zima/document/weldment_source.hpp>
#include <zima/kernel/calculated_body_shape.hpp>
#include <zima/kernel/calculated_topology.hpp>
#include <zima/kernel/imported_brep.hpp>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <zima/kernel/inertia.hpp>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <sstream>
#include <iomanip>
#include <numeric>

namespace zima::workspace {
namespace {
using namespace zima::document;
using Selection=assembly::FemSourceSelection;
[[noreturn]] void invalid() {throw std::invalid_argument("Invalid inserted stock definition.");}
constexpr auto missing="The selected source Body is unavailable.";
std::string field(const std::string& value){return std::to_string(value.size())+":"+value;}
std::string key(const Selection& s) {
    return field(s.instance_path)+field(s.source_document_id)+field(s.body_id);
}
struct Graph {
    std::map<std::string,std::string> roots;
    std::string root(std::string id) const {
        while(roots.contains(id))id=roots.at(id);
        return id;
    }
    void join(const std::string& a,const std::string& b) {
        const auto x=root(a),y=root(b);
        if(x!=y)roots[std::max(x,y)]=std::min(x,y);
    }
};
struct Joint {
    const assembly::Weld* weld;
    std::array<Selection,2> ends;
};
struct Groups {
    std::vector<Joint> joints;
    Graph connected;
    explicit Groups(const assembly::AssemblyDocument& doc) {
        // Resolve both occurrences and their exact resulting Bodies. Parts
        // repeated in a pattern or containing several Bodies are distinct.
        for(const auto& weld:doc.welds) {
            if(weld.suppressed||!doc.history_visible(weld.id))continue;
            Joint joint{&weld,{}};
            bool available=true;
            for(unsigned i=0;i<2;++i){
                const auto& face=weld.definition.faces[i];
                const auto* part=doc.find_occurrence(face.occurrence);
                if(!part||!doc.history_visible(face.occurrence)||part->suppressed||part->source_missing||
                   !assembly::weld_support_current(*part,face)){available=false;break;}
                const auto* seed=assembly::weld_source(doc,*part,face.pattern_path);
                if(!seed){available=false;break;}
                const auto& source=seed->calculated_source.get();
                for(const auto& id:source.kernel_compound_bodies){
                    const auto found=source.body_outputs.find(id);
                    if(found==source.body_outputs.end())continue;
                    Selection s{assembly::InstancePath{{face.occurrence}}.encoded()+face.pattern_path,face.document,id};
                    const auto owns=[&](const auto& f){return assembly_fem_owns_face(s,found->second.get(),f);};
                    if(!owns(face))continue;
                    if(!joint.ends[i].body_id.empty()||!std::ranges::all_of(weld.definition.continuation,
                            [&](const auto& pair){return owns(pair[i]);}))invalid();
                    joint.ends[i]=std::move(s);
                }
                if(joint.ends[i].body_id.empty()){available=false;break;}
            }
            if(!available)continue;
            connected.join(key(joint.ends[0]),key(joint.ends[1]));
            joints.push_back(std::move(joint));
        }
    }
    std::string group(const Joint& joint)const{return connected.root(key(joint.ends[0]));}
};
struct AssemblySource {
    std::optional<Workspace> loaded;
    const Workspace* workspace;
    const assembly::AssemblyDocument* document;
    AssemblySource(const Workspace& live,const std::filesystem::path& file,const std::string& expected)
        :workspace(&live) {
        auto id=expected.empty()?live.document_id_for_path(file).value_or(""):expected;
        if(!id.empty())if(const auto* opened=live.open_assembly(id)) {
            document=&opened->session.document();return;
        }
        auto doc=assembly::AssemblyDocument::load(file,native_source_resolver(live),true);
        if(!expected.empty()&&doc.document_id!=expected)invalid();
        id=doc.document_id;
        if(!live.open_assembly(id)){
            loaded.emplace(live.snapshot_assembly_save_sources());
            loaded->add_assembly(std::move(doc),file);
            workspace=&*loaded;
        }
        document=&workspace->open_assembly(id)->session.document();
    }
};
double volume(const TopoDS_Shape& s) {
    GProp_GProps p;BRepGProp::VolumeProperties(s,p,1.e-10);
    return std::abs(p.Mass());
}
struct Operand {
    TopoDS_Shape shape;
    std::map<std::string,TopoDS_Shape> bindings;
    void append(Operand other,bool unite) {
        if(shape.IsNull()){*this=std::move(other);return;}
        bindings.merge(other.bindings);
        if(!other.bindings.empty())invalid();
        if(!unite){
            // A spot is a local constraint, never permission to merge the
            // complete coincident sheet faces.
            BRep_Builder b;TopoDS_Compound c;b.MakeCompound(c);
            b.Add(c,shape);b.Add(c,other.shape);shape=c;return;
        }
        BRepAlgoAPI_Fuse fuse;
        NCollection_List<TopoDS_Shape> args,tools;
        args.Append(shape);tools.Append(other.shape);
        fuse.SetArguments(args);fuse.SetTools(tools);
        fuse.SetNonDestructive(true);fuse.Build();
        if(!fuse.IsDone()||fuse.HasErrors()||fuse.Shape().IsNull())invalid();
        shape=fuse.Shape();
        TopTools_IndexedMapOfShape present;TopExp::MapShapes(shape,present);
        for(auto it=bindings.begin();it!=bindings.end();){
            if(present.Contains(it->second)){++it;continue;}
            const auto& children=fuse.Modified(it->second);
            // Do not assign an old identity to an arbitrary split child.
            if(children.Extent()==1&&present.Contains(children.First())) {
                it->second=children.First();++it;
            }else it=bindings.erase(it);
        }
    }
};
Operand operand(const kernel::BodyResult& body,const std::string& id) {
    if(!body.solid_present||body.invalid_imported_geometry||!body.calculation_errors.empty())invalid();
    if(body.kernel_faces.empty()&&body.kernel_edges.empty())return {kernel::read_calculated_body_shape(body),{}};
    const auto native=kernel::calculated_topology(body);
    Operand result{native.shape,{}};
    auto bind=[&](const auto& rows,const char* kind){
        for(const auto& [shape,ref]:rows){
            const auto name="stock:"+field(id)+kind+field(ref.owner_id)+field(ref.semantic_key);
            const auto [it,inserted]=result.bindings.emplace(name,shape);
            if(!inserted&&!it->second.IsSame(shape))invalid();
        }
    };
    bind(native.faces,"face");bind(native.edges,"edge");bind(native.vertices,"vertex");
    return result;
}
struct Builder {
    WeldmentSource source;
    std::map<std::string,Operand> inputs;
    Graph fused;
    explicit Builder(std::string doc,std::string id,bool assembly):source{std::move(doc),std::move(id),assembly}{}
    void add(const std::string& id,const kernel::BodyResult& body,const MaterialData& material) {
        auto part=operand(body,id);
        std::ostringstream stream;
        BRepTools::Write(part.shape,stream,false,false,TopTools_FormatVersion_CURRENT);
        source.regions.push_back({id,stream.str(),material});
        if(!inputs.emplace(id,std::move(part)).second)invalid();
    }
    void join(const assembly::AssemblyDocument& doc,const Joint& joint) {
        const auto& w=*joint.weld;
        if(!w.calculated()||!w.route)invalid();
        if(w.removed())return;
        // The stock joint format only supports complete circular spots.
        if(w.trimmed_spots)invalid();
        StockJoint j{w.id,key(joint.ends[0]),key(joint.ends[1])};
        if(w.spots){
            for(const auto& spot:*w.spots) {
                const auto c=spot.centre,n=spot.normal;
                j.spots.push_back({c.x,c.y,c.z,n.x,n.y,n.z,spot.radius});
            }
        }else{
            fused.join(j.first,j.second);
            if(w.solid){
                j.deposit="weld:"+w.id;
                MaterialData material;
                material.properties["NAME"]=w.definition.material;
                std::ostringstream density;density<<std::setprecision(17)<<w.definition.density_kg_m3;
                material.properties["MASS_DENSITY"]=density.str();
                material.units["MASS_DENSITY"]="kg/m^3";
                for(const auto& region:source.regions) {
                    const auto& props=region.material.properties;
                    if(props.contains("NAME")&&props.at("NAME")==w.definition.material&&
                       props.contains("YOUNG_MODULUS")&&props.contains("POISSON_RATIO")) {
                        material=region.material;
                        break;
                    }
                }
                // A saved FEM study already carries its selected elastic constants.
                for(const auto& study:doc.fem_studies)for(const auto& entry:study.welds)
                    if(entry.weld_id==w.id&&entry.material==w.definition.material&&!entry.spot) {
                        std::ostringstream young,poisson;
                        young<<std::setprecision(17)<<entry.young_MPa;
                        poisson<<std::setprecision(17)<<entry.poisson;
                        material.properties["YOUNG_MODULUS"]=young.str();
                        material.units["YOUNG_MODULUS"]="MPa";
                        material.properties["POISSON_RATIO"]=poisson.str();
                    }
                material.properties["MASS_DENSITY"]=density.str();
                material.units["MASS_DENSITY"]="kg/m^3";
                add(j.deposit,w.solid->get(),material);
                fused.join(j.first,j.deposit);
            }
            for(const auto& patch:weld_contact_patches(doc,w))
                j.patches.emplace_back(patch.side,patch.brep);
        }
        source.joints.push_back(std::move(j));
    }
    void finish(ImportedStepParameters& target) {
        source.validate();
        std::map<std::string,Operand> groups;
        double total=0;
        for(auto& [id,data]:inputs) {
            total+=volume(data.shape);
            groups[fused.root(id)].append(std::move(data),true);
        }
        Operand stock;
        for(auto& [id,data]:groups)stock.append(std::move(data),false);
        if(stock.shape.IsNull()||total<=0||!BRepCheck_Analyzer(stock.shape).IsValid()||
           std::abs(volume(stock.shape)-total)>1.e-7*std::max(1.,total))invalid();
        auto frozen=kernel::freeze_imported_brep(stock.shape,stock.bindings);
        target.frozen_brep=std::move(frozen.brep);
        target.topology=std::move(frozen.topology);
        target.weldment=std::make_shared<const WeldmentSource>(std::move(source));
    }
};
void resolve(const Workspace& live,const std::string& owner,const std::filesystem::path& file,
             const std::string& doc_id,const std::string& selection,ImportedStepParameters& target) try {
    require_acyclic_document_dependency(live,owner,doc_id,file);
    const auto type=native_document_type(file);
    Builder builder(doc_id,selection,type==NativeDocumentType::Assembly);
    if(type==NativeDocumentType::Part) {
        const auto src=read_body_link_source(live,file,doc_id);
        const auto linked=body_link_from_source(src,selection,selection);
        builder.add(selection,*linked.calculated,body_material(src.document,selection));
    }else if(type==NativeDocumentType::Assembly){
        AssemblySource src(live,file,doc_id);
        const auto& doc=*src.document;
        const Groups groups(doc);
        const auto anchor=std::ranges::find_if(groups.joints,[&](const Joint& j){return j.weld->id==selection;});
        if(anchor==groups.joints.end())throw std::invalid_argument(missing);
        const auto group=groups.group(*anchor);
        assembly::FemStudy study;study.name=doc.name.empty()?doc_id:doc.name;
        std::vector<const Joint*> joints;
        for(const auto& j:groups.joints)if(groups.group(j)==group){
            joints.push_back(&j);
            for(const auto& side:j.ends)
                if(std::ranges::find(study.sources,side)==study.sources.end())study.sources.push_back(side);
        }
        auto bodies=read_assembly_fem_sources(*src.workspace,doc_id,study);
        for(const auto& body:bodies.bodies)builder.add(key(body.source),body.placed.get(),body.material);
        for(const auto* j:joints)builder.join(doc,*j);
    }else invalid();
    builder.finish(target);
}catch(const Standard_Failure&){invalid();}
gp_Trsf frame(const Placement& p) {
    const auto r=kernel::inertia_frame({p.rotation_x,p.rotation_y,p.rotation_z});
    gp_Trsf t;
    t.SetValues(r[0],r[1],r[2],p.x,r[3],r[4],r[5],p.y,r[6],r[7],r[8],p.z);
    return t;
}
TopoDS_Shape read_region(const std::string& data) {
    BRep_Builder builder;
    std::istringstream input(data);
    TopoDS_Shape shape;
    BRepTools::Read(shape,input,builder);
    if(shape.IsNull())invalid();
    return shape;
}
template<class Boolean>
TopoDS_Shape clipped(const TopoDS_Shape& part,const TopoDS_Shape& tool) {
    Boolean operation;
    NCollection_List<TopoDS_Shape> args,tools;
    args.Append(part);tools.Append(tool);
    operation.SetArguments(args);operation.SetTools(tools);
    operation.SetNonDestructive(true);operation.Build();
    if(!operation.IsDone()||operation.HasErrors()||operation.Shape().IsNull())invalid();
    return operation.Shape();
}
} // namespace

void calculate_stock_regions(PartDocument& doc,const kernel::BodyResult& result,
                             const std::vector<kernel::HistoryOperation>& ops) try {
    std::map<std::string,std::vector<const kernel::HistoryOperation*>> branches;
    for(const auto& op:ops)branches[op.body.id].push_back(&op);
    for(const auto& [id,branch]:branches) {
        const auto output=result.body_outputs.find(id);
        if(output==result.body_outputs.end())continue;
        const auto& fingerprint=output->second->source_fingerprint;
        for(std::size_t i=0;i<branch.size();++i) {
            if(branch[i]->suppressed)continue;
            auto* feature=doc.find_container(branch[i]->owner_id);
            if(!feature||!feature->imported_step.weldment||feature->combine_mode==CombineMode::Subtract)continue;
            const auto& original=feature->imported_step.weldment;
            if(!fingerprint.empty()&&original->result_key==fingerprint)continue;
            const auto& local=result.body_boundaries.at(id);
            if(local.size()!=branch.size())invalid();
            TopoDS_Shape before;
            for(std::size_t j=i;j>0;--j)if(!branch[j-1]->suppressed&&local[j-1].solid_present) {
                before=kernel::read_calculated_body_shape(local[j-1]);break;
            }
            std::vector<TopoDS_Shape> cuts;
            for(std::size_t j=i+1;j<branch.size();++j)if(!branch[j]->suppressed&&local[j].solid_present) {
                // Additive extrusions cannot remove material. A treatment such
                // as a fillet can, even when its combine mode is additive.
                const auto* later=doc.find_container(branch[j]->owner_id);
                if(later&&later->combine_mode==CombineMode::Add&&
                   (later->feature_kind==FeatureKind::Extrusion||later->feature_kind==FeatureKind::Revolution||
                    later->feature_kind==FeatureKind::ImportedStep))continue;
                cuts.push_back(kernel::read_calculated_body_shape(local[j]));
            }
            auto stock=std::make_shared<WeldmentSource>(*original);
            const auto position=frame(feature->placement);
            for(auto& region:stock->regions) {
                auto s=read_region(region.brep).Moved(TopLoc_Location(position));
                const auto start=volume(s);
                if(!before.IsNull())s=clipped<BRepAlgoAPI_Cut>(s,before);
                for(const auto& cut:cuts) {
                    if(!TopExp_Explorer(s,TopAbs_SOLID).More())break;
                    s=clipped<BRepAlgoAPI_Common>(s,cut);
                }
                region.volume=TopExp_Explorer(s,TopAbs_SOLID).More()?volume(s):0.;
                region.trimmed.clear();
                if(region.volume>0.&&region.volume<start-1.e-10*std::max(1.,start)) {
                    std::ostringstream stream;
                    BRepTools::Write(s.Moved(TopLoc_Location(position.Inverted())),stream,false,false,TopTools_FormatVersion_CURRENT);
                    region.trimmed=stream.str();
                }
            }
            stock->result_key=fingerprint;
            feature->imported_step.weldment=std::move(stock);
        }
    }
} catch(const Standard_Failure&){invalid();}

StockSelection stock_choices(const Workspace& live,const std::filesystem::path& path) {
    StockSelection result;
    result.file=std::filesystem::absolute(path).lexically_normal();
    const auto type=native_document_type(path);
    if(type==NativeDocumentType::Part) {
        const auto part=read_body_link_source(live,path);
        result.document_id=part.document.document_id;result.file=part.path;
        for(const auto& id:body_link_source_bodies(part)){
            const auto* body=part.document.body_history.find(id);
            const auto* op=part.document.body_history.find_boolean(id);
            result.choices.push_back({id,body?body->name:op?op->name:id,
                part.calculated.back().body_outputs.at(id)->mesh.edges});
        }
    }else if(type==NativeDocumentType::Assembly) {
        const AssemblySource source(live,result.file,{});
        const auto& doc=*source.document;
        result.document_id=doc.document_id;
        const Groups groups(doc);
        const auto published=assembly_fem_published_bodies(*source.workspace,doc.document_id);
        std::set<std::string> seen;
        for(const auto& joint:groups.joints) {
            const auto group=groups.group(joint);
            if(!seen.insert(group).second)continue;
            std::string label;
            std::set<std::string> members;
            for(const auto& j:groups.joints)if(groups.group(j)==group)
                for(unsigned side=0;side<2;++side)if(members.insert(key(j.ends[side])).second){
                    if(!label.empty())label+=" + ";
                    label+=doc.find_occurrence(j.weld->definition.faces[side].occurrence)->name;
                }
            auto& choice=result.choices.emplace_back(StockChoice{joint.weld->id,std::move(label),{}});
            const auto append=[&](const kernel::ViewerMesh& mesh) {
                choice.preview.insert(choice.preview.end(),mesh.edges.begin(),mesh.edges.end());
            };
            for(const auto& item:published)if(members.contains(key(item.source)))append(item.geometry->mesh);
            for(const auto& j:groups.joints)
                if(groups.group(j)==group&&j.weld->solid)append(j.weld->solid->get().mesh);
        }
    }else invalid();
    if(result.choices.empty())throw std::invalid_argument(missing);
    return result;
}
std::string insert_stock(Workspace& live,const kernel::OcctKernel& engine,const std::string& id,
                         const StockSelection& source,const std::string& selection,
                         std::optional<document::HistoryContainer> draft) {
    auto* state=live.open_part(id);
    if(!state||state->session.document().body_history.active_body_id().empty())
        throw std::invalid_argument("Select an active Body.");
    auto next=state->session.document();
    if(std::ranges::find(source.choices,selection,&StockChoice::id)==source.choices.end())invalid();
    auto feature=draft?std::move(*draft):PartDocument::create_imported_step_container(source.file,{},path_to_utf8(source.file.stem()));
    resolve(live,id,source.file,source.document_id,selection,feature.imported_step);
    const auto feature_id=feature.id;
    next.history.push_back(std::move(feature));
    next.insert_history_entry(PartHistoryKind::Feature,feature_id);
    PartCalculationPolicy policy;policy.reject_errors=true;
    auto calculated=calculate_part_with_resolved_references(engine,next,&state->session.calculated_boundaries(),policy);
    commit_part_document(live,id,std::move(next),std::move(calculated));
    return feature_id;
}
void refresh_inserted_stock(const Workspace& live,PartDocument& doc,const std::filesystem::path& owner) {
    for(auto& feature:doc.history)if(const auto stock=feature.imported_step.weldment;stock&&!feature.suppressed) {
        auto file=std::filesystem::u8path(feature.imported_step.source_path);
        if(file.is_relative())file=owner.parent_path()/file;
        auto pending=feature.imported_step;
        resolve(live,doc.document_id,file,stock->document_id,stock->selection,pending);
        if(stock->regions.size()==pending.weldment->regions.size()&&stock->joints==pending.weldment->joints&&
           std::ranges::equal(stock->regions,pending.weldment->regions,[](const auto& a,const auto& b) {
                return a.key==b.key&&a.material==b.material&&a.brep==b.brep;
           }))pending.weldment=stock;
        if(pending!=feature.imported_step)feature.imported_step=std::move(pending);
    }
}
} // namespace zima::workspace
