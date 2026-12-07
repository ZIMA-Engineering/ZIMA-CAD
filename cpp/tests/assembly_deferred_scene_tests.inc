void verify_assembly_deferred_scene(const zima::kernel::BodyResult& material) {
    using namespace zima;
    auto source=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_part_occurrence("Source", "deferred-part", {}, material);
        item.placement={17.*i,-8.,11.,23.,31.,-19.};source.components.push_back(std::move(item));
    }
    auto group=assembly::AssemblyDocument::create_assembly_occurrence("Group",source.document_id,{},source,{},false);
    const auto eager=group.calculated_source;
    const auto expected=document::serialize_body_result(eager.get());
    {
        auto native=assembly::AssemblyDocument::create_assembly_occurrence("Native",source.document_id,{},source,{},true);
        require(native.calculated_source.scene_topology()==kernel::viewer_mesh_topology(eager->mesh),
            "Deferred native topology evidence differs from the exact complete scene");
        require(document::serialize_body_result(native.calculated_source)==expected,
            "Deferred native Assembly composition changed the complete native packet");
        int preparations=0;
        auto deferred_source=source;
        for(auto& child:deferred_source.components)
            child.calculated_source=kernel::BodySnapshot::deferred_scene(material,[material,&preparations] {
                ++preparations;return material.mesh;
            },kernel::viewer_mesh_topology(material.mesh));
        auto nested=assembly::AssemblyDocument::create_assembly_occurrence("Nested",source.document_id,{},deferred_source);
        require(preparations==0,"Deferred source validation flattened an already validated child");
        {
            auto hidden_root=assembly::AssemblyDocument::create_default();
            auto hidden=nested;hidden.visible=false;hidden_root.components.push_back(hidden);
            auto suppressed=nested;suppressed.occurrence_id="suppressed-deferred-group";
            suppressed.suppressed=true;hidden_root.components.push_back(suppressed);
            static_cast<void>(hidden_root.build_scene());
            static_cast<void>(hidden_root.serialized());
            require(preparations==0,
                "Hidden/suppressed occurrence publication or Save flattened source geometry");
            auto visible_root=hidden_root;
            visible_root.components.front().visible=true;
            static_cast<void>(visible_root.serialized());
            require(preparations==0,"Visible ordinary Assembly Save flattened source geometry");
            const auto& children=nested.calculated_source.scene_independent_data().body_outputs;
            for(const auto& child:deferred_source.components)
                require(children.at(child.occurrence_id).shares_with(child.calculated_source),
                    "Default Assembly composition copied its immutable source geometry");
        }
        require(document::serialize_body_result(nested.calculated_source)==expected&&preparations==2,
            "Deferred validated children changed the exact native Assembly result");
        for(bool original:{false,true}) {
            auto invalid=source;auto bad=material;
            if(original)bad.mesh.original_references.triangles.push_back(0xffffffffu);
            else bad.mesh.triangles.push_back(0xffffffffu);
            invalid.components.front().calculated_source=std::move(bad);
            bool rejected=false;
            try {static_cast<void>(assembly::AssemblyDocument::create_assembly_occurrence("Bad",source.document_id,{},invalid,{},true));}
            catch(const std::runtime_error&){rejected=true;}
            require(rejected,"Deferred source postponed invalid topology rejection");
        }
    }
    int calls=0;
    const auto prepare=[&] {
        return kernel::BodySnapshot::deferred_scene(eager.get(),[source,&calls] {++calls;return source.build_scene();});
    };
    group.calculated_source=prepare();
    require(calls==0&&group.calculated_source.scene_independent_data().body_outputs.size()==2,
        "Deferred Assembly dependency metadata required its full scene");
    require(document::serialize_body_result(group.calculated_source)==expected&&calls==1,
        "Native BodyResult serialization omitted deferred geometry or changed metadata");
    auto root=assembly::AssemblyDocument::create_default();
    group.placement={9.,8.,7.,-17.,12.,32.};root.components.push_back(group);
    auto repeated=group;repeated.occurrence_id="repeated-deferred-group";
    repeated.placement={-10.,20.,30.,33.,-21.,11.};root.components.push_back(repeated);
    auto oracle=root;
    for(auto& item:oracle.components)item.calculated_source=eager;
    const auto exact_scene=[](const auto& doc) {
        kernel::BodyResult result;result.mesh=doc.build_scene();return document::serialize_body_result(result);
    };
    require(exact_scene(root)==exact_scene(oracle)&&calls==1,
        "Nested/repeated deferred scenes changed per-level transforms or native reference data");
    // Saving a fresh deferred packet must force its complete ordinary native
    // representation, without persisting a callback, cache path or sidecar.
    for(auto& item:root.components)item.calculated_source=prepare();
    const auto file=std::filesystem::temp_directory_path()/("zima-deferred-scene-"+root.document_id+".asmz");
    root.save(file);
    const auto restored=assembly::AssemblyDocument::load(file,fixture_sources(root));
    std::filesystem::remove(file);
    require(exact_scene(restored)==exact_scene(oracle),"Native Assembly reopen changed deferred source geometry");
    assembly::AssemblySession history(root);
    auto moved=history.document();moved.components.front().placement.x+=5.;history.commit(moved);
    const auto moved_scene=exact_scene(moved);
    require(history.undo()&&exact_scene(history.document())==exact_scene(oracle),"Deferred source Undo changed the old occurrence");
    require(history.redo()&&exact_scene(history.document())==moved_scene,"Deferred source Redo changed current occurrence geometry");
    require(document::serialize_body_result(eager.get())==expected,"Deferred consumers changed the original immutable source");
}
