void verify_assembly_scene_reuse(const zima::kernel::BodyResult& material) {
    using namespace zima;
    struct CopyThreads {
        CopyThreads() { set(true); }
        ~CopyThreads() { set(false); }
        static void set(bool enabled) {
#ifdef _WIN32
            _putenv_s("ZIMA_FORCE_ASSEMBLY_PACKET_COPY_THREADS",enabled?"1":"");
#else
            if(enabled)setenv("ZIMA_FORCE_ASSEMBLY_PACKET_COPY_THREADS","1",1);
            else unsetenv("ZIMA_FORCE_ASSEMBLY_PACKET_COPY_THREADS");
#endif
        }
    } copy_threads;
    struct OracleMode {
        OracleMode() { set(true); }
        ~OracleMode() { set(false); }
        static void set(bool enabled) {
#ifdef _WIN32
            _putenv_s("ZIMA_DISABLE_ASSEMBLY_SCENE_REUSE",enabled?"1":"");
#else
            if(enabled)setenv("ZIMA_DISABLE_ASSEMBLY_SCENE_REUSE","1",1);
            else unsetenv("ZIMA_DISABLE_ASSEMBLY_SCENE_REUSE");
#endif
        }
    };
    const auto packet=[](kernel::ViewerMesh mesh) {
        kernel::BodyResult result;result.mesh=std::move(mesh);
        return document::serialize_body_result(result);
    };
    auto child=assembly::AssemblyDocument::create_default();
    kernel::BodySnapshot source=material;
    for(int i=0;i<3;++i) {
        auto item=assembly::AssemblyDocument::create_part_occurrence("Leaf","reuse-source",{},source);
        item.placement={i*37.,-18.,9.,17.,-23.,41.};child.components.push_back(item);
    }
    auto root=assembly::AssemblyDocument::create_default();
    for(int i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_assembly_occurrence("Group",child.document_id,{},child);
        item.placement={-10.,i*67.,14.,-31.,12.,-19.};root.components.push_back(item);
    }
    const auto rebind=[&] {
        for(auto& item:root.components) {
            auto next=assembly::AssemblyDocument::create_assembly_occurrence("Group",child.document_id,{},child);
            item.calculated_source=next.calculated_source;
        }
    };
    std::size_t trials{};
    const auto compare=[&] {
        const auto child_scene=child.build_scene();
        const auto actual_child=packet(child_scene);
        const auto actual=root.build_scene();
        const auto serialized=packet(actual);
        std::size_t shared_sides{};
        for(bool original:{false,true}) {
            const auto& output=original?actual.original_references.edges:actual.edges;
            std::size_t offset{};
            for(const auto& leaf:actual.assembly_packets) {
                const auto& edges=original?leaf->original_references.edges:leaf->edges;
                for(const auto& edge:edges) {
                    require(offset<output.size(),"Prepared edge order exceeds the complete scene");
                    const auto& published=output[offset++];
                    if(!edge.edge_treatment_side_references.empty()) {
                        require(edge.edge_treatment_side_references.indexed()&&
                            edge.edge_treatment_side_references.storage_identity()==published.edge_treatment_side_references.storage_identity(),
                            "Complete scene recopied immutable adjacent surface records");
                        ++shared_sides;
                    }
                    if(!edge.edge_treatment_side_directions.empty())
                        require(edge.edge_treatment_side_directions.indexed()&&
                            edge.edge_treatment_side_directions.storage_identity()==published.edge_treatment_side_directions.storage_identity(),
                            "Complete scene recopied immutable inward direction samples");
                }
            }
            require(offset==output.size(),"Prepared edge order omitted complete scene edges");
        }
        require(shared_sides>0,"Assembly fixture did not exercise adjacent surface sharing");
        auto edited=actual;
        const auto editable=std::ranges::find_if(edited.edges,[](const auto& edge) {
            return !edge.edge_treatment_side_references.empty()&&!edge.edge_treatment_side_directions.empty();
        });
        require(editable!=edited.edges.end(),"Assembly fixture has no editable side data");
        editable->edge_treatment_side_references.front().surface_result=
            !std::as_const(*editable).edge_treatment_side_references.front().surface_result;
        editable->edge_treatment_side_directions.front().front().x+=7.;
        require(packet(actual)==serialized,"Editing detached edge metadata changed its published source");
        {
            OracleMode oracle;
            const auto leaf_oracle=child.build_scene();
            require(leaf_oracle.annotation_frames==child_scene.annotation_frames,
                "Reused occurrence bounds differ from a fresh leaf calculation");
            require(packet(leaf_oracle)==actual_child,"Incremental leaf scene differs from whole-source transform oracle");
            auto fresh=root;
            for(auto& item:fresh.components) {
                auto next=assembly::AssemblyDocument::create_assembly_occurrence("Group",child.document_id,{},child);
                item.calculated_source=next.calculated_source;
            }
            const auto oracle_scene=fresh.build_scene();
            require(oracle_scene.annotation_frames==actual.annotation_frames,
                "Reused occurrence bounds differ from a fresh nested calculation");
            require(packet(oracle_scene)==serialized,"Incremental nested scene differs from whole-source transform/reference oracle");
        }
        const auto reused=root.build_scene();
        require(reused.annotation_frames==actual.annotation_frames,"Warm scene changed occurrence bounds");
        require(reused.assembly_packets.size()==actual.assembly_packets.size(),"Unchanged scene lost immutable packets");
        // The root datum depends on aggregate bounds and is deliberately small.
        for(std::size_t i=1;i<actual.assembly_packets.size();++i)
            require(reused.assembly_packets[i]==actual.assembly_packets[i],"Unchanged occurrence was transformed again");
        ++trials;
    };
    compare();
    const auto original=child;
    auto changed=material;
    // A changed tessellation plus a new exact native point invalidates both
    // material and reference payloads, even when the document ID is unchanged.
    changed.mesh.points.push_back({{12.,-7.,3.},{"reuse-source","new-point"}});
    changed.mesh.original_references.points=changed.mesh.points;
    if(changed.mesh.triangles.size()>=3) {
        changed.mesh.triangles.resize(changed.mesh.triangles.size()-3);
        changed.mesh.triangle_references.resize(changed.mesh.triangle_references.size()-1);
    }
    child.components[0].calculated_source=changed;child.components[2].calculated_source=child.components[0].calculated_source;
    rebind();compare();
    child=original;rebind();compare(); // Undo source replacement
    child.components[1].placement.rotation_y+=13.;rebind();compare();
    std::swap(child.components[0],child.components[2]);rebind();compare();
    child.components[0].visible=false;rebind();compare();
    child.components[0].visible=true;child.components[1].suppressed=true;rebind();compare();
    child.components[1].suppressed=false;child.components[1].source_document_id="replacement-source";rebind();compare();
    kernel::ViewerEdge bits;
    bits.edge_treatment_side_directions={{{0.,1.,2.}},{{-0.,1.,2.}}};
    bits.edge_treatment_side_directions.compact();
    require(bits.edge_treatment_side_directions.record_count()==2,"Direction packing merged different floating-point bits");
    auto other=bits;
    other.edge_treatment_side_directions[0][0].x=4.;
    require(std::bit_cast<std::uint64_t>(std::as_const(bits).edge_treatment_side_directions[0][0].x)==
            std::bit_cast<std::uint64_t>(0.)&&
            std::bit_cast<std::uint64_t>(std::as_const(bits).edge_treatment_side_directions[1][0].x)==
            std::bit_cast<std::uint64_t>(-0.),"Mutable direction access changed an immutable source or its selected side");
    bits.edge_treatment_side_directions={
        {{std::bit_cast<double>(std::uint64_t{0x7ff8000000000001}),1.,2.}},
        {{std::bit_cast<double>(std::uint64_t{0x7ff8000000000002}),1.,2.}}};
    bits.edge_treatment_side_directions.compact();
    require(bits.edge_treatment_side_directions.record_count()==2,"Direction packing merged different NaN payloads");
    bits.edge_treatment_side_directions={{{1.,2.,3.}},{{1.,2.,3.}}};
    bits.edge_treatment_side_directions.compact();
    require(bits.edge_treatment_side_directions.record_count()==1,"Identical direction rows were not shared");
    auto& exposed=bits.edge_treatment_side_directions[0];
    const auto after_mutable_access=bits;
    exposed[0].x=17.;
    require(after_mutable_access.edge_treatment_side_directions[0][0].x==1.&&
        std::as_const(bits).edge_treatment_side_directions[1][0].x==1.,
        "Mutable access escaped into a later copy or changed another side");
    std::cout<<"Assembly occurrence reuse: "<<trials<<" exact complete packet/reference/frame oracle cases passed\n";
}
