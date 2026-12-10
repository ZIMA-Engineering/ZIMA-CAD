#include <zima/kernel/pattern_geometry.hpp>
// Included by appearance_command_tests.cpp. Exercise real calculated copies,
// source overrides and native reopen, including the multi-source wrapper level.
void pattern_appearance_matrix(fs::path dir, const kernel::OcctKernel& kernel) {
    std::vector<kernel::BodyResult> boundaries;
    const auto part_file=dir/"paint-source.prtz";
    const auto part=document::PartDocument::load(part_file,&boundaries);
    const auto nested_file=dir/"paint-assembly.asmz";
    const auto nested=assembly::AssemblyDocument::load(nested_file);
    const auto body=part.body_history.active_body_id();
    auto base=assembly::AssemblyDocument::create_default();
    for(unsigned i=0;i<2;++i) {
        auto item=assembly::AssemblyDocument::create_part_occurrence(
            "Board",part.document_id,part_file,boundaries.back());
        item.occurrence_id="board-"+std::to_string(i);
        item.placement.y=50.*i;item.placement.rotation_z=90.*i;
        item.appearance=workspace::part_appearance(part);
        if(i) {
            item.appearance_override=item.appearance;
            auto& style=item.appearance_override->bodies.at(body);
            style.color="#117733";style.texture->rotation_degrees=27;
            style.texture->size_mm={17,23};
        }
        base.components.push_back(std::move(item));
        auto assembly=assembly::AssemblyDocument::create_assembly_occurrence(
            "Panel",nested.document_id,nested_file,nested);
        assembly.occurrence_id="panel-"+std::to_string(i);
        assembly.placement.y=150.+100.*i;assembly.placement.rotation_z=90.*i;
        base.components.push_back(std::move(assembly));
    }
    using Paths=std::map<std::string,std::string>;
    // Values are independently authored original occurrence paths.
    std::map<std::string,Paths> leaves;
    for(unsigned i=0;i<2;++i) {
        const auto board="board-"+std::to_string(i),panel="panel-"+std::to_string(i);
        leaves[board][""]=assembly::InstancePath{}.child(board).encoded();
        for(const auto& child:nested.components) {
            const auto suffix=assembly::InstancePath{}.child(child.occurrence_id).encoded();
            leaves[panel][suffix]=assembly::InstancePath{}.child(panel).child(child.occurrence_id).encoded();
        }
    }
    const std::vector<std::vector<std::string>> sources{
        {"board-0"},{"board-0","board-1"},{"panel-0"},
        {"panel-0","panel-1"},{"board-1","panel-0"}};
    unsigned checked{};
    for(const bool circular:{false,true})for(const auto& selected:sources) {
        workspace::Workspace live;
        const auto file=dir/("pattern-appearance-"+std::to_string(checked)+".asmz");
        live.add_assembly(base,file);live.refresh_source_geometry();live.activate(base.document_id);
        command_host::Host host(live,kernel,dir);
        Json arguments={{"sources",selected},{"mode",circular?"circular":"linear"}};
        if(circular) {arguments["count"]=4;arguments["local_axis"]="z";}
        else arguments["linear"]=Json::array({{{"axis","x"},{"count",4},{"spacing_mm",80}}});
        const auto id=run(host,"pattern.create",arguments).data.at("object").get<std::string>();
        std::vector<std::string> copy_ids{id};
        if(!circular&&selected==sources[1]) {
            for(const auto& input:std::vector<std::vector<std::string>>{{id},{id,"board-1"}})
                copy_ids.push_back(run(host,"pattern.create",{{"sources",input},
                    {"linear",Json::array({{{"axis","y"},{"count",2},{"spacing_mm",700}}})}}).data.at("object").get<std::string>());
            copy_ids.push_back(run(host,"mirror.create",{{"sources",Json::array({id,"board-1"})},
                {"local_plane","yz"}}).data.at("object").get<std::string>());
            copy_ids.push_back(run(host,"pattern.create",{{"source",copy_ids.back()},
                {"linear",Json::array({{{"axis","y"},{"count",2},{"spacing_mm",900}}})}}).data.at("object").get<std::string>());
        }
        const auto expected_for=[&](const assembly::AssemblyDocument& doc) {
            Paths result;
            auto expanded=leaves;
            for(const auto& copy_id:copy_ids) {
                const auto& parameters=*doc.find_occurrence(copy_id)->derived_copy;
                const auto& pattern=parameters.pattern;
                for(unsigned index=1;index<(pattern?kernel::pattern_instance_count(*pattern):2);++index) {
                    if(pattern&&!kernel::pattern_copy_enabled(*pattern,index))continue;
                    const auto suffix_prefix=pattern?assembly::InstancePath{}.child(kernel::pattern_copy_id(*pattern,index)):assembly::InstancePath{};
                    for(const auto& source:parameters.source_ids)for(const auto& [suffix,original]:expanded.at(source)) {
                        auto leaf=parameters.source_ids.size()>1?suffix_prefix.child(source):suffix_prefix;
                        for(const auto& child:assembly::InstancePath::decode(suffix).occurrence_ids)leaf=leaf.child(child);
                        expanded[copy_id][leaf.encoded()]=original;
                        auto full=assembly::InstancePath{}.child(copy_id);
                        for(const auto& child:leaf.occurrence_ids)full=full.child(child);
                        result[full.encoded()]=original;
                    }
                }
            }
            return result;
        };
        const auto verify_paths=[&](workspace::Workspace& target,const std::string& top,const Paths& expected) {
            const auto* state=target.open_assembly(top);
            const auto revision=state->session.revision(),generation=state->session.data_generation();
            const auto calculations=kernel::body_calculation_count.load();
            const auto scene=state->session.document().build_scene();
            std::set<std::string> displayed;
            std::map<std::string,kernel::Vec3> witnesses;
            for(std::size_t triangle=0;triangle<scene.triangle_references.size();++triangle) {
                const auto& ref=scene.triangle_references[triangle];displayed.insert(ref.instance_path);
                if(witnesses.contains(ref.instance_path)||triangle*3+2>=scene.triangles.size())continue;
                kernel::Vec3 p{};
                for(unsigned corner=0;corner<3;++corner) {const auto v=scene.vertices.at(scene.triangles[triangle*3+corner]);p.x+=v.x/3;p.y+=v.y/3;p.z+=v.z/3;}
                witnesses[ref.instance_path]=p;
            }
            for(const auto& [copy,original]:expected) {
                require(displayed.contains(copy),"Pattern texture fixture did not display an expected leaf");
                const auto actual=target.occurrence_appearance(top,assembly::InstancePath::decode(copy));
                const auto authored=target.occurrence_appearance(top,assembly::InstancePath::decode(original));
                if(!actual||!authored||*actual!=*authored)
                    throw std::runtime_error("Pattern appearance mismatch: "+copy+" -> "+original);
                require(actual->bodies.at(body).texture.has_value()&&!actual->groups.empty(),
                    "Pattern texture or face-group fixture is empty");
                require(target.derived_source_path(top,assembly::InstancePath::decode(copy))==assembly::InstancePath::decode(original),
                    "Pattern resolved the wrong source identity");
                require(target.occurrence_source_file(top,assembly::InstancePath::decode(copy))==part_file,
                    "Pattern resolved the wrong source file");
                const auto copy_frame=target.occurrence_appearance_frame(top,assembly::InstancePath::decode(copy));
                const auto source_frame=target.occurrence_appearance_frame(top,assembly::InstancePath::decode(original));
                require(copy_frame&&source_frame,"Pattern has no exact appearance frame");
                // Independent witness from the calculated mesh (test only):
                // the same copied triangle must map to the same source point.
                const auto a=copy_frame->local(witnesses.at(copy)),b=source_frame->local(witnesses.at(original));
                require(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<1e-7,
                    "Pattern appearance coordinates disagree with calculated copy geometry");
                ++checked;
            }
            require(state->session.revision()==revision&&state->session.data_generation()==generation&&
                kernel::body_calculation_count.load()==calculations,"Pattern appearance queries changed or recalculated the model");
        };
        auto expected=expected_for(live.open_assembly(base.document_id)->session.document());
        verify_paths(live,base.document_id,expected);
        // Change count and exclusions through the shared command transaction.
        Json changes={{"object",id},{"excluded_copies",Json::array({circular?"copy-2":"copy-x2-y0-z0"})}};
        if(circular)changes["count"]=5;
        else changes["linear"]=Json::array({{{"axis","x"},{"count",5},{"spacing_mm",95}}});
        run(host,"pattern.set",changes);
        verify_paths(live,base.document_id,expected_for(live.open_assembly(base.document_id)->session.document()));
        run(host,"undo");verify_paths(live,base.document_id,expected);
        run(host,"redo");expected=expected_for(live.open_assembly(base.document_id)->session.document());
        verify_paths(live,base.document_id,expected);
        run(host,"save");
        workspace::Workspace reopened;
        reopened.add_assembly(assembly::AssemblyDocument::load(file),file);reopened.refresh_source_geometry();
        verify_paths(reopened,base.document_id,expected);
        // Closed source cache and repeated nested Assembly snapshots take a
        // separate resolution path from a directly open Pattern owner.
        auto parent=assembly::AssemblyDocument::create_default();Paths nested_expected;
        for(unsigned repeat=0;repeat<2;++repeat) {
            auto item=assembly::AssemblyDocument::create_assembly_occurrence(
                "Repeated panel",base.document_id,file,reopened.open_assembly(base.document_id)->session.document());
            item.placement.x=500.*repeat;
            const auto prefix=assembly::InstancePath{}.child(item.occurrence_id);
            const auto prepend=[&](const std::string& path){auto p=prefix;for(const auto& id:assembly::InstancePath::decode(path).occurrence_ids)p=p.child(id);return p.encoded();};
            for(const auto& [copy,original]:expected)nested_expected[prepend(copy)]=prepend(original);
            parent.components.push_back(std::move(item));
        }
        const auto parent_file=dir/("parent-"+std::to_string(checked)+".asmz");parent.save(parent_file);
        workspace::Workspace closed;
        closed.add_assembly(assembly::AssemblyDocument::load(parent_file),parent_file);closed.refresh_source_geometry();
        verify_paths(closed,parent.document_id,nested_expected);
        // An unsaved source appearance edit must also reach derived copies.
        closed.add_part(part,boundaries,part_file);
        auto edited=part;edited.appearance.bodies.at(body).texture->rotation_degrees=63;
        closed.open_part(part.document_id)->session.commit_metadata(std::move(edited));
        verify_paths(closed,parent.document_id,nested_expected);
        const auto& [copy_path,original_path]=*nested_expected.begin();
        const auto activated=closed.activate_occurrence(parent.document_id,assembly::InstancePath::decode(copy_path));
        require(activated&&activated->instance_path==assembly::InstancePath::decode(original_path)&&
            closed.active_document_id()==part.document_id&&closed.displayed_document_id()==parent.document_id,
            "Pattern activation lost source ownership or the displayed top-level Assembly");
        auto invalid=assembly::InstancePath::decode(copy_path).child("missing-source");
        require(!closed.occurrence_appearance(parent.document_id,invalid),
            "Invalid Pattern path fabricated an appearance");
    }
    std::cout<<"Pattern texture matrix: "<<checked<<" leaf checks, linear/circular, single/multiple Parts/subassemblies, Pattern of Pattern/Mirror, edits, Undo/Redo and reopen passed\n";
}
