// Included by appearance_command_tests.cpp; real native Parts, shared packets
// and the same grouped transaction used by the Assembly appearance dialog.
void source_appearance_batch(const fs::path& dir) {
    std::vector<kernel::BodyResult> boundaries;
    auto first=document::PartDocument::load(dir/"paint-source.prtz",&boundaries);
    auto second=first;second.document_id=document::PartDocument::create_default().document_id;
    second.name="Second colour source";
    auto owner=assembly::AssemblyDocument::create_default();
    const auto packet=document::component_source(first,boundaries);
    for(unsigned i=0;i<3;++i) {
        const auto& part=i==2?second:first;
        owner.components.push_back(assembly::AssemblyDocument::create_part_occurrence(part.name,
            part.document_id,dir/(part.name+".prtz"),packet));
    }
    workspace::Workspace live;
    live.add_part(first,boundaries,dir/"batch-first.prtz");
    live.add_part(second,boundaries,dir/"batch-second.prtz");
    live.add_assembly(owner,dir/"batch.asmz");live.display_top_level(owner.document_id);live.activate(owner.document_id);live.refresh_source_geometry();
    std::vector<assembly::InstancePath> paths;
    for(const auto& part:owner.components)paths.push_back(assembly::InstancePath{}.child(part.occurrence_id));
    const auto revision=live.open_assembly(owner.document_id)->session.revision();
    const auto source_geometry=*live.open_part(first.document_id)->source_geometry;
    const auto geometry=live.open_part(first.document_id)->session.calculated_boundaries().data();
    const auto before=workspace::part_appearance(first);
    const auto calculations=kernel::body_calculation_count.load();
    const auto edit=workspace::prepare_source_appearance_edit(live,owner.document_id,paths);
    require(edit.sources.size()==2,"Repeated source was not deduplicated");
    require(live.active_document_id()==owner.document_id&&live.displayed_document_id()==owner.document_id,
        "Preparing source colours activated a source Part");
    const kernel::SurfaceStyle style{"#80000000",.17,0};
    require(workspace::commit_source_appearance(live,edit,style),"Source colour batch was ignored");
    const auto check=[&](bool painted) {
        for(const auto& id:{first.document_id,second.document_id}) {
            const auto& doc=live.open_part(id)->session.document();const auto value=workspace::part_appearance(doc);
            require(painted?(value.body==style&&value.bodies.empty()&&value.groups.empty()):value==before,
                "Grouped source colour or Undo did not preserve the complete appearance");
        }
        live.refresh_source_geometry();
        require(live.open_part(first.document_id)->source_geometry->shares_with(source_geometry)&&
            live.open_part(first.document_id)->session.calculated_boundaries().data()==geometry,
            "Source colours replaced calculated geometry");
        require(kernel::body_calculation_count.load()==calculations,"Source colours invoked OCCT");
        for(const auto& path:paths) {
            const auto value=live.occurrence_appearance(owner.document_id,path);
            require(value&&(!painted||value->body==style),"Repeated occurrence did not display current source colours");
        }
    };
    check(true);
    require(!workspace::commit_source_appearance(live,workspace::prepare_source_appearance_edit(live,owner.document_id,paths),style),
        "Unchanged source colours created another transaction");
    require(workspace::step_document_history(live,owner.document_id,workspace::HistoryDirection::Undo),"Assembly cannot undo its source batch");check(false);
    require(live.open_assembly(owner.document_id)->session.revision()==revision,"Assembly Undo did not restore its revision");
    require(workspace::step_document_history(live,first.document_id,workspace::HistoryDirection::Redo),"Source cannot redo its grouped edit");check(true);
    auto later=live.open_part(second.document_id)->session.document();later.name="Later independent metadata";
    live.open_part(second.document_id)->session.commit_metadata(later);
    require(!workspace::can_step_document_history(live,owner.document_id,workspace::HistoryDirection::Undo),
        "Grouped Undo would overwrite a later source edit");
    require(workspace::step_document_history(live,second.document_id,workspace::HistoryDirection::Undo),"Later source Undo failed");
    require(workspace::step_document_history(live,owner.document_id,workspace::HistoryDirection::Undo),"Batch Undo after later source Undo failed");check(false);
    require(workspace::step_document_history(live,owner.document_id,workspace::HistoryDirection::Redo),"Batch Redo failed");check(true);
    for(const auto& id:{first.document_id,second.document_id}) {
        const auto* part=live.open_part(id);part->session.document().save(part->path,part->session.calculated_boundaries());
        require(workspace::part_appearance(document::PartDocument::load(part->path)).body==style,"Native Part lost source colour");
    }
    auto stale=workspace::prepare_source_appearance_edit(live,owner.document_id,paths);
    auto changed=live.open_part(second.document_id)->session.document();changed.name="Changed during dialog";
    live.open_part(second.document_id)->session.commit_metadata(changed);
    const auto first_revision=live.open_part(first.document_id)->session.revision();bool rejected=false;
    try {workspace::commit_source_appearance(live,stale,{"#FFFFFF",.5,0});}catch(const workspace::AppearanceError&){rejected=true;}
    require(rejected&&live.open_part(first.document_id)->session.revision()==first_revision,"Stale batch partially changed sources");
    {
        workspace::Workspace family;const kernel::OcctKernel engine;
        family.add_part(first,boundaries,dir/"colour-family.prtz");
        document::FamilyTable table;table.instances={{"First",{}},{"Second",{}}};
        static_cast<void>(workspace::set_family_table(family,first.document_id,table));
        const auto a=workspace::open_family_instance(family,engine,first.document_id,"First",false);
        const auto b=workspace::open_family_instance(family,engine,first.document_id,"Second",false);
        auto assembly=assembly::AssemblyDocument::create_default();
        std::vector<assembly::InstancePath> selected;
        for(const auto& id:{a,b}) {
            const auto* part=family.open_part(id);auto occurrence=assembly::AssemblyDocument::create_part_occurrence("Family member",id,
                part->path,document::component_source(part->session.document(),part->session.calculated_boundaries()));
            selected.push_back(assembly::InstancePath{}.child(occurrence.occurrence_id));assembly.components.push_back(std::move(occurrence));
        }
        const auto id=assembly.document_id;family.add_assembly(assembly,dir/"colour-family.asmz");family.display_top_level(id);family.activate(id);
        const auto count=kernel::body_calculation_count.load();
        std::map<std::string,const void*> allocations;std::map<std::string,kernel::Appearance> originals;
        for(const auto& source:{first.document_id,a,b}) {
            allocations[source]=family.open_part(source)->session.calculated_boundaries().data();originals[source]=workspace::part_appearance(family.open_part(source)->session.document());
        }
        const auto verify=[&](bool painted) {
            for(const auto& source:{first.document_id,a,b}) {
                const auto* part=family.open_part(source);const auto value=workspace::part_appearance(part->session.document());
                require(painted?value.body==style:value==originals.at(source),"Family source colour did not propagate/restore");
                require(part->session.calculated_boundaries().data()==allocations.at(source),"Family colour replaced calculated geometry");
            }
            require(kernel::body_calculation_count.load()==count,"Family colour recalculated material");
        };
        require(workspace::commit_source_appearance(family,workspace::prepare_source_appearance_edit(family,id,selected),style),"Family colour batch was ignored");verify(true);
        require(workspace::step_document_history(family,id,workspace::HistoryDirection::Undo),"Family batch Undo failed");verify(false);
        require(workspace::step_document_history(family,a,workspace::HistoryDirection::Redo),"Family member batch Redo failed");verify(true);
        const auto* generic=family.open_part(first.document_id);generic->session.document().save(generic->path,generic->session.calculated_boundaries());
        std::vector<kernel::BodyResult> loaded;auto native=document::PartDocument::load(generic->path,&loaded);
        require(workspace::part_appearance(workspace::family_part_source(native,loaded,b)).body==style,"Saved Family member lost source colour");
    }
    std::cout<<"Assembly source colours: deduplication, all occurrences and Family members, no geometry calculation/copy, grouped Undo/Redo, stale rejection and persistence passed\n";
}
