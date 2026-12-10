// Source display refresh is also the source of reference-only rollback input.
void reference_input_source_refresh(const kernel::OcctKernel& kernel,const fs::path& directory) {
    for(const bool material_cut:{false,true})for(const auto type:{document::FeatureType::Point,
            document::FeatureType::Axis,document::FeatureType::Plane,document::FeatureType::Sketch}) {
        const auto name="reference-input-"+std::to_string(material_cut)+"-"+std::to_string(static_cast<int>(type));
        Fixture f(kernel,directory,name);
        if(material_cut) {
            const auto sketch=f.rectangle(1,2,3,2);
            f.seed_feature({{"sketch",sketch},{"parameters",test::feature_profile_parameters(4)},{"targets",{f.first}}});
        }
        auto sketch=sketcher::Sketch::create_default();sketch.plane_auto=false;
        auto feature=document::PartDocument::create_feature_container(sketch.id);
        feature.feature.type=type;feature.combine_mode=document::CombineMode::Subtract;
        workspace::commit_assembly_profile(f.live,kernel,f.owner,feature,{},workspace::ProfileEditMode::Create,sketch);
        f.run("save");
        const auto owner_file=directory/(name+".asmz");
        const auto original=f.doc();const auto revision=f.state().session.revision();
        const auto dirty=f.state().session.is_dirty();
        const auto check=[&](const assembly::AssemblyDocument& doc,double height,bool same_sharing) {
            const auto* datum=doc.find_cut(feature.id);require(datum,"Refreshed datum is missing");
            const auto order=doc.complete_history_order();
            const auto row=std::ranges::find(order,feature.id,&assembly::AssemblyDocument::HistoryEntry::id);
            const auto rollback=doc.history_view_document(static_cast<std::size_t>(row-order.begin()));
            for(const auto& occurrence:doc.components) {
                const bool owned=material_cut&&occurrence.occurrence_id==f.first;
                const auto& input=datum->input_component_bodies.at(occurrence.occurrence_id);
                if(same_sharing)require(input.shares_with(occurrence.calculated_source),
                    "Reference rollback does not share the current component source");
                const auto& mesh=rollback.find_occurrence(occurrence.occurrence_id)->calculated_source->mesh;
                double lo=1e100,hi=-1e100;
                for(const auto& p:mesh.vertices){lo=std::min(lo,p.z);hi=std::max(hi,p.z);}
                near(hi-lo,owned?10.:height);
                if(owned)for(std::size_t i=0;i<doc.cuts.size();++i)
                    require(doc.cuts[i].input_component_bodies.at(f.first).shares_with(
                        original.cuts[i].input_component_bodies.at(f.first)),
                        "Source display refresh replaced an Assembly-owned cut input");
            }
            require(datum->definition==original.find_cut(feature.id)->definition,
                "Source display refresh changed the authored datum or placement");
        };
        auto* part=f.live.open_part(f.source);auto source=part->session.document();
        test::profile_dimension(source,source.history.front(),2)=14.;
        const auto calculated=kernel.evaluate_history(source.kernel_operations());
        part->session.commit(source,calculated);
        {
            // Preparing a reference command must see the unsaved current Part
            // without cloning its immutable material or publishing a refresh
            // into either live authoring/Undo session.
            const auto part_revision=part->session.revision(),part_generation=part->session.data_generation();
            const auto owner_generation=f.state().session.data_generation();
            const auto* publication=part->session.calculated_boundaries().data();
            const auto part_dirty=part->session.is_dirty(),part_undo=part->session.can_undo(),part_redo=part->session.can_redo();
            const auto calls=kernel::body_calculation_count.load();
            auto prepared=f.live.prepare_assembly_reference_input(f.owner);check(prepared,14.,true);
            require(part->session.revision()==part_revision&&part->session.data_generation()==part_generation&&
                part->session.calculated_boundaries().data()==publication&&part->session.is_dirty()==part_dirty&&
                part->session.can_undo()==part_undo&&part->session.can_redo()==part_redo&&
                f.state().session.revision()==revision&&f.state().session.data_generation()==owner_generation&&
                f.state().session.is_dirty()==dirty&&kernel::body_calculation_count.load()==calls,
                "Private reference preparation mutated a live publication/session or calculated material");
            prepared.components.front().visible=false;
            for(std::size_t i=0;i<original.components.size();++i)
                require(f.doc().components[i].visible==original.components[i].visible&&
                    f.doc().components[i].calculated_source.shares_with(original.components[i].calculated_source),
                    "Private reference preparation published a live occurrence/source update");
        }
        source.save(part->path,calculated);
        const auto calls=kernel::body_calculation_count.load();
        f.live.refresh_source_geometry();check(f.doc(),14.,true);
        const auto generation=f.state().session.data_generation();
        for(int repeat=0;repeat<3;++repeat) {
            f.live.refresh_source_geometry();check(f.doc(),14.,true);
            require(f.state().session.data_generation()==generation,
                "Unchanged source refresh invalidated the current rollback inputs");
        }
        require(f.state().session.revision()==revision&&f.state().session.is_dirty()==dirty,
            "Source display refresh created an Assembly authoring transaction");
        require(part->session.undo(),"Source Undo failed");f.live.refresh_source_geometry();check(f.doc(),10.,true);
        require(part->session.redo(),"Source Redo failed");f.live.refresh_source_geometry();check(f.doc(),14.,true);
        require(f.state().session.revision()==revision&&kernel::body_calculation_count.load()==calls,
            "Source handoff/Undo/Redo regenerated Assembly geometry");
        // The native Assembly still has its older input snapshot while the
        // current saved Part is already taller. Hydration must not pin that input.
        workspace::Workspace reopened;
        auto loaded=assembly::AssemblyDocument::load(owner_file);
        reopened.add_assembly(std::move(loaded),owner_file);
        reopened.refresh_source_geometry();
        const auto& cold=reopened.open_assembly(f.owner)->session.document();
        const auto& input=cold.find_cut(feature.id)->input_component_bodies.at(f.second);
        require(input.shares_with(cold.find_occurrence(f.second)->calculated_source),
            "Native hydration left a historical datum input");
        double lo=1e100,hi=-1e100;
        for(const auto& p:input->mesh.vertices){lo=std::min(lo,p.z);hi=std::max(hi,p.z);}near(hi-lo,14.);
        require(kernel::body_calculation_count.load()==calls,"Native source handoff calculated material");
        const auto cold_generation=reopened.open_assembly(f.owner)->session.data_generation();
        reopened.refresh_source_geometry();
        require(reopened.open_assembly(f.owner)->session.data_generation()==cold_generation,
            "Unchanged cold source handoff changed generation");
        const auto private_cold=reopened.prepare_assembly_reference_input(f.owner);
        require(private_cold.find_occurrence(f.second)->calculated_source.shares_with(
                reopened.open_assembly(f.owner)->session.document().find_occurrence(f.second)->calculated_source)&&!reopened.open_part(f.source)&&
                reopened.open_assembly(f.owner)->session.data_generation()==cold_generation,
            "Private reference preparation reloaded an unchanged cached Part or opened a live tab");
        if(!material_cut&&type==document::FeatureType::Point) {
            // Repeat through a closed intermediate Assembly: recursive refresh
            // must update its private native cache before promotion to a tab.
            auto parent=assembly::AssemblyDocument::create_default();
            auto child=assembly::AssemblyDocument::create_assembly_occurrence(
                "Nested datum",f.owner,owner_file,original,"initial-source");
            const auto path=assembly::InstancePath{}.child(child.occurrence_id);
            parent.components.push_back(std::move(child));parent.synchronize_history();
            const auto parent_file=directory/(name+"-parent.asmz");parent.save(parent_file);
            workspace::Workspace nested;
            nested.add_assembly(assembly::AssemblyDocument::load(parent_file),parent_file);
            nested.refresh_source_geometry();
            static_cast<void>(workspace::open_component_source(nested,parent.document_id,path));
            const auto& promoted=nested.open_assembly(f.owner)->session.document();
            const auto& current=promoted.find_occurrence(f.second)->calculated_source;
            require(promoted.find_cut(feature.id)->input_component_bodies.at(f.second).shares_with(current),
                "Closed nested source retained an obsolete datum input");
            double nested_lo=1e100,nested_hi=-1e100;
            for(const auto& p:current->mesh.vertices){nested_lo=std::min(nested_lo,p.z);nested_hi=std::max(nested_hi,p.z);}
            near(nested_hi-nested_lo,14.);
            require(!nested.open_part(f.source)&&kernel::body_calculation_count.load()==calls,
                "Nested source handoff opened or recalculated its Part");
        }
    }
    std::cout<<"Reference rollback source handoff: four datum types, current Part, material-owned exclusion, native hydration, Undo/Redo passed\n";
}
