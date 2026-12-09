void verify_assembly_scene_reuse(const zima::kernel::BodyResult& material) {
    using namespace zima;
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
        const auto actual_child=packet(child.build_scene());
        const auto actual=root.build_scene();
        const auto serialized=packet(actual);
        {
            OracleMode oracle;
            require(packet(child.build_scene())==actual_child,"Incremental leaf scene differs from whole-source transform oracle");
            auto fresh=root;
            for(auto& item:fresh.components) {
                auto next=assembly::AssemblyDocument::create_assembly_occurrence("Group",child.document_id,{},child);
                item.calculated_source=next.calculated_source;
            }
            require(packet(fresh.build_scene())==serialized,"Incremental nested scene differs from whole-source transform/reference oracle");
        }
        const auto reused=root.build_scene();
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
    std::cout<<"Assembly occurrence reuse: "<<trials<<" exact complete packet/reference/frame oracle cases passed\n";
}
