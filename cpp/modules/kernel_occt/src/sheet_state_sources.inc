// Source material is immutable. State changes rebuild from these authored
// contributions, never from a previously fitted state result. This cache is
// disposable: an explicit cold calculation reconstructs it from native history.
namespace sheet_state_sources {
struct Contribution {
    PrimitiveData material;
    std::vector<SheetMaterialDefinition> regions;
    BooleanOperation operation{BooleanOperation::Add};
    std::shared_ptr<const Contribution> previous;
    // Newly created sheet material belongs to that creator even where its
    // Boolean joining cap inherits a face from the preceding sheet region.
    std::string created_region;
    double boolean_tolerance{1e-7};
    double material_tolerance{std::numeric_limits<double>::max()};
    // FORM has separate spatial and flat definitions, both authored in its
    // copied native Part. A present empty flat operand means no precut.
    std::string form_owner;
    std::optional<PrimitiveData> flat_material;
    // A deformation snapshot can contain several material regions belonging
    // to one branch. Keep its branch without pretending all faces have one
    // region/frame, which would also deform the fixed side of a Line Bend.
    std::string branch_owner;
};
using Sources=std::shared_ptr<const Contribution>;
// Keep connectivity failure distinct from an invalid boundary or lost material.
// A coarse deformation may merge nearby, intentionally separate sheet pieces.
struct ConnectivityError : std::runtime_error {
    ConnectivityError():std::runtime_error("Reconstructed sheet state is not a valid solid."){}
};

bool identical_material(const TopoDS_Shape& a,const TopoDS_Shape& b) {
    if(a.IsEqual(b))return true;
    // Boolean results can wrap the same unchanged solids in new compounds.
    // Compare actual runtime solids including orientation and location. Do not
    // infer equality from volume, bounds, tolerances or persisted identifiers.
    struct Equal {bool operator()(const TopoDS_Shape& x,const TopoDS_Shape& y)const{return x.IsEqual(y);}};
    std::unordered_map<TopoDS_Shape,std::size_t,TopTools_ShapeMapHasher,Equal> solids;
    const auto collect=[&](auto&& self,const TopoDS_Shape& shape,bool remove)->bool {
        if(shape.ShapeType()==TopAbs_SOLID) {
            if(!remove){++solids[shape];return true;}
            const auto found=solids.find(shape);
            if(found==solids.end()||found->second==0)return false;
            --found->second;return true;
        }
        if(shape.ShapeType()!=TopAbs_COMPOUND&&shape.ShapeType()!=TopAbs_COMPSOLID)return false;
        for(TopoDS_Iterator it(shape);it.More();it.Next())if(!self(self,it.Value(),remove))return false;
        return true;
    };
    return collect(collect,a,false)&&collect(collect,b,true)&&
        std::ranges::all_of(solids,[](const auto& value){return value.second==0;});
}

PrimitiveData difference(const PrimitiveData& a,const PrimitiveData& b,
        const std::string& owner) {
    if(a.shape.IsNull()||b.shape.IsNull())return a;
    if(!std::getenv("ZIMA_CPP_FORCE_MATERIAL_DIFFERENCE")&&identical_material(a.shape,b.shape))return {};
    BRepAlgoAPI_Cut cut;set_boolean_inputs(cut,a.shape,b.shape);
    cut.SetToFillHistory(true);cut.SetFuzzyValue(1e-7);cut.Build();
    if(!cut.IsDone())throw std::runtime_error("Cannot retain the authored sheet material change.");
    PrimitiveData result;result.shape=cut.Shape();
    result.faces=propagate_topology(cut,a.faces,b.faces);
    result.edges=complete_boolean_edges(result.shape,result.faces,
        propagate_topology(cut,a.edges,b.edges),owner,"sheet-source");
    result.vertices=complete_boolean_vertices(result.shape,result.faces,result.edges,
        propagate_topology(cut,a.vertices,b.vertices),owner,"sheet-source");
    return result;
}
std::vector<sheet_material::Transition> transitions_to(const Contribution& source,
        const std::vector<SheetMaterialDefinition>& target) {
    std::vector<sheet_material::Transition> transitions;
    for(const auto& before:source.regions) {
        const auto after=std::ranges::find(target,before.owner_id,&SheetMaterialDefinition::owner_id);
        if(after!=target.end()) {
            auto authored=before;
            // FORM switches authored material variants. Its frame remains a
            // rigid attachment; a state flag must not fit/deform its surfaces.
            if(authored.kind==SheetMaterialDefinition::Kind::Form)authored.unfolded=after->unfolded;
            if(*after!=authored)transitions.push_back({authored,*after});
        }
    }
    return transitions;
}
Sources capture(Sources sources,const PrimitiveData& before,const PrimitiveData& after,
        const std::vector<SheetMaterialDefinition>& regions,const HistoryOperation& operation,double tolerance,
        double material_tolerance=std::numeric_limits<double>::max(),
        const PrimitiveData* authored_additive=nullptr) {
    if(operation.suppressed||std::holds_alternative<SheetStateRequest>(operation.primitive)||regions.empty())return sources;
    if(!sources&&!before.shape.IsNull())sources=std::make_shared<Contribution>(Contribution{before,{},BooleanOperation::Add,{}});
    const auto domains=sources;
    const auto retain=[&](PrimitiveData material,BooleanOperation mode,std::string region,std::string branch=std::string{}) {
        if(material.shape.IsNull()||!TopExp_Explorer(material.shape,TopAbs_SOLID).More())return;
        if(!BRepCheck_Analyzer(material.shape).IsValid())throw std::runtime_error("Authored sheet material change is invalid.");
        if(region.empty()) {
            std::set<std::string> owners;
            for(const auto& face:material.faces)if(!face.reference.sheet_owner.empty()&&
                (face.reference.sheet_role==SheetFaceRole::SideA||face.reference.sheet_role==SheetFaceRole::SideB))owners.insert(face.reference.sheet_owner);
            if(owners.size()==1)region=*owners.begin();
        }
        if(!region.empty())for(auto& face:material.faces) {
            if(!face.reference.sheet_owner.empty()&&face.reference.sheet_owner!=region)
                face.reference.sheet_role=SheetFaceRole::ThicknessFace;
            face.reference.sheet_owner=region;
        }
        Contribution contribution{std::move(material),regions,mode,sources,region,operation.boolean_tolerance,material_tolerance};
        contribution.branch_owner=std::move(branch);
        const auto domain=std::ranges::find(regions,region,&SheetMaterialDefinition::owner_id);
        if(domain!=regions.end()&&domain->kind==SheetMaterialDefinition::Kind::Form) {
            contribution.form_owner=region;contribution.flat_material.emplace();
        }
        if(domain!=regions.end()&&domain->kind==SheetMaterialDefinition::Kind::Plane&&
           domain->curved_source_id=="tab:inlet") {
            if(mode!=BooleanOperation::Add)
                throw std::invalid_argument("Cuts across a transition tab are not supported.");
            // Rebuild a straight blank using the exact terminal section, with
            // the same station, skin and side identities as the formed strip.
            using namespace sheet_material;
            const auto& loft=std::get<Sweep3DRequest>(operation.primitive);
            const auto& end=std::get<ExtrusionRequest::CurvedProfile>(loft.sections.back().profile.outer_profile);
            const auto edge=std::get<ExtrusionRequest::LineCurve>(end.curves.front());
            const auto parent=std::ranges::find(regions,domain->parent_owner_id,&SheetMaterialDefinition::owner_id);
            if(parent==regions.end())throw std::invalid_argument("Select an open cylindrical sheet.");
            const auto width=dot(sub(edge.end,edge.start),domain->along);
            const auto height=dot(sub(edge.start,domain->origin),domain->tangent);
            const auto mid=dot(sub(edge.start,domain->origin),domain->radial)-.5*domain->thickness;
            transition_tab::Strip strip{parent->neutral_radius,width,height,domain->thickness,
                domain->origin,domain->along,domain->tangent,domain->radial,mid};
            contribution.form_owner=parent->owner_id;
            contribution.flat_material=make_sweep3d_data(transition_tab::solid(strip,true),region);
            for(auto& face:contribution.flat_material->faces)face.reference.sheet_owner=region;
        }
        sources=std::make_shared<Contribution>(std::move(contribution));
    };
    const bool treatment=std::holds_alternative<FilletRequest>(operation.primitive)||
        std::holds_alternative<ChamferRequest>(operation.primitive)||std::holds_alternative<ShellRequest>(operation.primitive);
    if(operation.operation==BooleanOperation::Subtract||treatment) {
        sheet_branch_geometry::Branches branches;std::set<std::string> branch_ids;
        for(const auto& region:regions){branches[region.owner_id]=region.branch_owner_id;branch_ids.insert(region.branch_owner_id);}
        std::map<std::string,PrimitiveData> removed;
        if(branch_ids.size()>1) {
            const auto old=sheet_branch_geometry::partition(before,branches);
            const auto current=sheet_branch_geometry::partition(after,branches);
            for(const auto& [branch,piece]:old) {
                const auto found=current.find(branch);
                removed.emplace(branch,difference(piece,found==current.end()?PrimitiveData{}:found->second,operation.owner_id));
            }
        } else removed.emplace(std::string{},difference(before,after,operation.owner_id));
        for(auto& [branch,remaining]:removed) {
        // Removed material may be completely enclosed by the thickness and
        // have no original skin left on its boundary. Intersect with authored
        // positive material domains; face adjacency alone cannot identify it.
        for(auto domain=domains;domain&&TopExp_Explorer(remaining.shape,TopAbs_SOLID).More();domain=domain->previous) {
            if(domain->operation!=BooleanOperation::Add||
                    (domain->created_region.empty()&&domain->branch_owner.empty()))continue;
            if(branch_ids.size()>1) {
                const auto source_branch=branches.find(domain->created_region);
                if(!domain->branch_owner.empty()) {if(domain->branch_owner!=branch)continue;}
                else if(source_branch==branches.end()||source_branch->second!=branch)continue;
            }
            auto material=sheet_state_geometry::transform(domain->material,transitions_to(*domain,regions),
                tolerance,operation.owner_id,domain->created_region);
            Bnd_Box a,b;BRepBndLib::Add(remaining.shape,a);BRepBndLib::Add(material.shape,b);if(a.IsOut(b))continue;
            BRepAlgoAPI_Common common;set_boolean_inputs(common,remaining.shape,material.shape);
            common.SetToFillHistory(true);common.SetFuzzyValue(1e-7);common.Build();
            if(!common.IsDone())throw std::runtime_error("Cannot attribute the removed sheet material.");
            PrimitiveData piece;piece.shape=common.Shape();if(!TopExp_Explorer(piece.shape,TopAbs_SOLID).More())continue;
            piece.faces=propagate_topology(common,remaining.faces,material.faces);
            piece.edges=complete_boolean_edges(piece.shape,piece.faces,propagate_topology(common,remaining.edges,material.edges),operation.owner_id,"sheet-domain");
            piece.vertices=complete_boolean_vertices(piece.shape,piece.faces,piece.edges,propagate_topology(common,remaining.vertices,material.vertices),operation.owner_id,"sheet-domain");
            remaining=difference(remaining,piece,operation.owner_id);
            retain(std::move(piece),BooleanOperation::Subtract,domain->created_region,branch);
        }
        retain(std::move(remaining),BooleanOperation::Subtract,{},branch);
        }
    }
    if(operation.operation==BooleanOperation::Add||treatment)
        retain(authored_additive?*authored_additive:
                difference(after,before,operation.owner_id),BooleanOperation::Add,
            operation.sheet_material?operation.sheet_material->owner_id:std::string{});
    return sources;
}

Sources capture_form(Sources sources,const PrimitiveData& before,
        PrimitiveData cut,PrimitiveData flat,PrimitiveData formed,
        const std::vector<SheetMaterialDefinition>& regions,const HistoryOperation& operation) {
    if(!sources&&!before.shape.IsNull())
        sources=std::make_shared<Contribution>(Contribution{before,{},BooleanOperation::Add,{}});
    Contribution removed{std::move(cut),regions,BooleanOperation::Subtract,sources,
        operation.owner_id,operation.boolean_tolerance};
    removed.form_owner=operation.owner_id;removed.flat_material=std::move(flat);
    sources=std::make_shared<Contribution>(std::move(removed));
    Contribution added{std::move(formed),regions,BooleanOperation::Add,sources,
        operation.owner_id,operation.boolean_tolerance};
    added.form_owner=operation.owner_id;added.flat_material.emplace();
    return std::make_shared<Contribution>(std::move(added));
}

PrimitiveData calculate(Sources sources,const std::vector<SheetMaterialDefinition>& target,
        double tolerance,const std::string& owner,std::size_t expected_solids) {
    std::vector<Sources> ordered;for(auto source=sources;source;source=source->previous)ordered.push_back(source);
    sheet_branch_geometry::Branches branch_owners;
    std::set<std::string> branch_ids;
    for(const auto& region:target) {
        branch_owners[region.owner_id]=region.branch_owner_id;
        branch_ids.insert(region.branch_owner_id);
    }
    const bool restoring_authored=std::ranges::all_of(ordered,[&](const auto& source){return transitions_to(*source,target).empty();});
    const auto reconstruct=[&](bool refine,double requested_tolerance) {
        // A native sheet authored only from explicit additive regions has no
        // order-dependent material removal. Transform those immutable region
        // operands independently and join each authored branch in parallel. The
        // former left-to-right Fuse rebuilt an ever larger solid for every
        // Flat/Bend and made Unbend quadratic in the number of regions.
        const bool batch_additive=ordered.size()>1&&
            std::ranges::all_of(ordered,[](const auto& source) {
                return source->operation==BooleanOperation::Add&&
                    !source->created_region.empty()&&
                    source->form_owner.empty()&&
                    !source->material.shape.IsNull();
            });
        if(batch_additive)try {
            std::vector<PrimitiveData> materials(ordered.size());
            std::atomic_size_t next{};
            const auto workers=std::min<std::size_t>(8,
                std::min<std::size_t>(ordered.size(),
                    std::max(2u,std::thread::hardware_concurrency())));
            std::vector<std::future<void>> jobs;
            jobs.reserve(workers);
            for(std::size_t worker=0;worker<workers;++worker)
                jobs.push_back(std::async(std::launch::async,[&] {
                    while(true) {
                        const auto index=next.fetch_add(1);
                        if(index>=ordered.size())break;
                        const auto& source=*ordered[ordered.size()-1-index];
                        const auto transitions=transitions_to(source,target);
                        const double effective_tolerance=std::min(
                            requested_tolerance,source.material_tolerance);
                        materials[index]=sheet_state_geometry::transform(
                            source.material,transitions,
                            refine?effective_tolerance:requested_tolerance,
                            owner,source.created_region);
                    }
                }));
            for(auto& job:jobs)job.get();

            std::map<std::string,std::vector<std::size_t>> grouped;
            for(std::size_t index=0;index<materials.size();++index) {
                const auto& source=*ordered[ordered.size()-1-index];
                const auto region=std::ranges::find(target,source.created_region,&SheetMaterialDefinition::owner_id);
                grouped[region==target.end()?std::string{}:region->branch_owner_id].push_back(index);
            }
            std::vector<const std::vector<std::size_t>*> groups;
            for(const auto& [branch,indices]:grouped)groups.push_back(&indices);
            std::vector<PrimitiveData> ready(groups.size());
            std::atomic_size_t next_branch{};
            jobs.clear();
            for(std::size_t worker=0;worker<std::min(workers,groups.size());++worker)
                jobs.push_back(std::async(std::launch::async,[&] {
                    while(true) {
                        const auto group=next_branch.fetch_add(1);if(group>=groups.size())break;
                        parallel_sheet_branch_jobs.fetch_add(1,std::memory_order_relaxed);
                        const auto& indices=*groups[group];
                        if(indices.size()==1){ready[group]=materials[indices.front()];continue;}
                        NCollection_List<TopoDS_Shape> arguments,tools;
                        arguments.Append(materials[indices.front()].shape);
                        std::vector<OwnedFace> faces;std::vector<OwnedEdge> edges;std::vector<OwnedVertex> vertices;
                        for(const auto index:indices) {
                            if(index!=indices.front())tools.Append(materials[index].shape);
                            faces.insert(faces.end(),materials[index].faces.begin(),materials[index].faces.end());
                            edges.insert(edges.end(),materials[index].edges.begin(),materials[index].edges.end());
                            vertices.insert(vertices.end(),materials[index].vertices.begin(),materials[index].vertices.end());
                        }
                        BRepAlgoAPI_Fuse fuse;fuse.SetArguments(arguments);fuse.SetTools(tools);
                        if(groups.size()>1)fuse.SetNonDestructive(true);
                        fuse.SetRunParallel(true);fuse.SetToFillHistory(true);
                        fuse.SetFuzzyValue(restoring_authored?ordered.back()->boolean_tolerance:requested_tolerance/8);
                        fuse.Build();
                        if(!fuse.IsDone()||fuse.Shape().IsNull())
                            throw std::runtime_error("Cannot batch reconstruct additive sheet material.");
                        auto& value=ready[group];value.shape=fuse.Shape();
                        value.faces=propagate_topology(fuse,faces,std::vector<OwnedFace>{});
                        value.edges=propagate_topology(fuse,edges,std::vector<OwnedEdge>{});
                        value.vertices=propagate_topology(fuse,vertices,std::vector<OwnedVertex>{});
                    }
                }));
            for(auto& job:jobs)job.get();
            auto result=sheet_branch_geometry::compound(ready);
            if(!BRepCheck_Analyzer(result.shape).IsValid())
                throw std::runtime_error(
                    "Batch reconstructed sheet material is invalid.");
            std::size_t solids=0;
            for(TopExp_Explorer it(result.shape,TopAbs_SOLID);it.More();it.Next())
                ++solids;
            if(solids!=expected_solids)throw ConnectivityError();
            result.edges=complete_boolean_edges(result.shape,result.faces,
                result.edges,owner,"sheet-state");
            result.vertices=complete_boolean_vertices(result.shape,result.faces,
                result.edges,result.vertices,owner,"sheet-state");
            sheet_state_geometry::identify(result,owner);
            return result;
        } catch(const ConnectivityError&) {
            throw;
        } catch(const Standard_Failure&) {
            // Preserve the established sequential reconstruction for any
            // kernel case that cannot use the additive batch safely.
        } catch(const std::runtime_error&) {
            // Preserve the same fallback for validity or ancestry failures.
        }
        PrimitiveData result;
        for(auto it=ordered.rbegin();it!=ordered.rend();++it) {
            const auto& source=**it;const auto transitions=transitions_to(source,target);
            const double effective_tolerance=std::min(requested_tolerance,source.material_tolerance);
            const auto form=std::ranges::find(target,source.form_owner,&SheetMaterialDefinition::owner_id);
            const auto& authored=form!=target.end()&&form->unfolded&&source.flat_material?*source.flat_material:source.material;
            if(authored.shape.IsNull())continue;
            auto material=sheet_state_geometry::transform(authored,transitions,refine?effective_tolerance:requested_tolerance,owner,source.created_region);
            const auto combine=[&](auto& algorithm) {
                // A valid single solid can still be an incomplete Boolean
                // result at an approximated compound junction. Addition may
                // never discard the volume of either input solid.
                const auto volume=[](const TopoDS_Shape& shape) {
                    GProp_GProps properties;BRepGProp::VolumeProperties(shape,properties);
                    return std::abs(properties.Mass());
                };
                const bool check_addition=source.operation==BooleanOperation::Add&&source.material_tolerance<requested_tolerance;
                const double minimum_volume=check_addition?std::max(volume(result.shape),volume(material.shape)):0;
                set_boolean_inputs(algorithm,result.shape,material.shape);algorithm.SetToFillHistory(true);
                if(!source.form_owner.empty())algorithm.SetNonDestructive(true);
                algorithm.SetFuzzyValue(restoring_authored?source.boolean_tolerance:effective_tolerance/8);algorithm.Build();
                if(!algorithm.IsDone())throw std::runtime_error("Cannot reconstruct sheet material in the requested state.");
                if(check_addition&&volume(algorithm.Shape())<minimum_volume*(1-1e-5))
                    throw std::runtime_error("Cannot reconstruct sheet material in the requested state.");
                result.faces=propagate_topology(algorithm,result.faces,material.faces);
                result.edges=propagate_topology(algorithm,result.edges,material.edges);
                result.vertices=propagate_topology(algorithm,result.vertices,material.vertices);result.shape=algorithm.Shape();
            };
            const auto apply=[&] {
                if(result.shape.IsNull()) {
                    if(source.operation==BooleanOperation::Add)result=material;
                } else if(source.operation==BooleanOperation::Subtract){BRepAlgoAPI_Cut cut;combine(cut);}
                else {BRepAlgoAPI_Fuse fuse;combine(fuse);}
            };
            if(branch_ids.size()>1) {
                auto pieces=sheet_branch_geometry::partition(result,branch_owners);
                const auto region=branch_owners.find(source.created_region);
                if(region==branch_owners.end()&&source.branch_owner.empty()&&source.operation==BooleanOperation::Subtract) {
                    for(auto& [branch,piece]:pieces) {
                        result=std::move(piece);apply();piece=std::move(result);
                    }
                } else {
                    const auto branch=!source.branch_owner.empty()?source.branch_owner:
                        region==branch_owners.end()?std::string{}:region->second;
                    result=std::move(pieces[branch]);apply();pieces[branch]=std::move(result);
                }
                std::vector<PrimitiveData> combined;
                for(auto& [branch,piece]:pieces)combined.push_back(std::move(piece));
                result=sheet_branch_geometry::compound(combined);
            } else apply();
        }
        if(result.shape.IsNull()||!BRepCheck_Analyzer(result.shape).IsValid())throw std::runtime_error("Reconstructed sheet state is not a valid solid.");
        std::size_t solids=0;for(TopExp_Explorer it(result.shape,TopAbs_SOLID);it.More();it.Next())++solids;
        if(solids!=expected_solids)throw ConnectivityError();
        result.edges=complete_boolean_edges(result.shape,result.faces,result.edges,owner,"sheet-state");
        result.vertices=complete_boolean_vertices(result.shape,result.faces,result.edges,result.vertices,owner,"sheet-state");
        sheet_state_geometry::identify(result,owner);
        return result;
    };
    // Use the document's permitted approximation first. Only compound sheet
    // junctions which fail validity/connectivity or lose material on addition
    // need their finer source budget.
    // Both attempts rebuild immutable contributions; no partial result escapes.
    const auto attempt=[&](double requested_tolerance) {
        try {return reconstruct(false,requested_tolerance);}
        catch(const std::runtime_error&) {
            if(!std::ranges::any_of(ordered,[&](const auto& source){return source->material_tolerance<requested_tolerance;}))throw;
            return reconstruct(true,requested_tolerance);
        }
    };
    double requested_tolerance=tolerance;
    for(int refinement=0;;++refinement) {
        try {return attempt(requested_tolerance);}
        catch(const ConnectivityError&) {
            // Retry only a connectivity mismatch, never waive the original
            // validity/count checks. Rebuild immutable material at a finer
            // precision; do not alter the document's settings or cache input.
            if(refinement==3||requested_tolerance<=1e-7)throw;
            requested_tolerance=std::max(1e-7,requested_tolerance*.1);
        }
    }
}
} // namespace sheet_state_sources
