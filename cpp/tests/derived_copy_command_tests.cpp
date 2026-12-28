#include "profile_command_fixture.hpp"
#include "profile_solid_fixture.hpp"
#include <zima/command_host/host.hpp>
#include <zima/workspace/derived_copy_operations.hpp>
#include <zima/workspace/value_lock_operations.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <iostream>
#include <set>
#include <limits>
#include <string_view>
using namespace zima;using commands::Json;namespace fs=std::filesystem;
namespace {
void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
void near(double a,double b){if(std::abs(a-b)>1e-6)throw std::runtime_error("Expected "+std::to_string(b)+", got "+std::to_string(a));}
commands::Result run(command_host::Host& host,const char* command,Json args=Json::object()) {
    auto result=host.execute({{"command",command},{"arguments",std::move(args)}});
    if(!result.ok)throw std::runtime_error(std::string(command)+": "+result.code+": "+result.message);return result;
}
std::pair<double,double> extent(const kernel::BodyResult& body,unsigned axis) {
    double low=std::numeric_limits<double>::infinity(),high=-low;
    for(auto p:body.mesh.vertices){const double v=axis==0?p.x:axis==1?p.y:p.z;low=std::min(low,v);high=std::max(high,v);}return {low,high};
}
std::set<std::string> y_copy_faces(const kernel::BodyResult& body) {
    std::set<std::string> result;for(const auto& ref:body.mesh.original_references.triangle_references)
        if(ref.semantic_key.starts_with("pattern:copy-x0-y1-z0:"))result.insert(ref.semantic_key);return result;
}
kernel::EdgeReference vertical_edge_at(const kernel::BodyResult& body,
        double x,double y=0.) {
    const auto found=std::ranges::find_if(
        body.mesh.original_references.edges,[&](const auto& edge) {
            if(edge.points.size()<2)return false;
            double low=1e100,high=-1e100;
            for(const auto& point:edge.points) {
                if(std::abs(point.x-x)>1e-7||
                        std::abs(point.y-y)>1e-7)return false;
                low=std::min(low,point.z);high=std::max(high,point.z);
            }
            return high-low>9.999;
        });
    if(found==body.mesh.original_references.edges.end())
        throw std::runtime_error("Treatment-copy fixture edge is missing");
    return found->reference;
}
void verify_opening_axis_copy(const kernel::OcctKernel& kernel,fs::path dir,
        bool compare_existing_geometry=false) {
        auto opening_part=document::PartDocument::create_default();
        auto block=zima::test::rectangular_feature(opening_part,{40,40,40});
        auto opening=document::PartDocument::create_thread_container();opening.placement.z=-20;
        document::BodyHistoryGraph bodies;static_cast<void>(bodies.create_body("Opening source"));
        bodies.insert({document::PartHistoryKind::Feature,block.id});bodies.insert({document::PartHistoryKind::Feature,opening.id});
        opening_part.history={block,opening};opening_part.set_body_history(bodies);
        const auto calculated=kernel.evaluate_history(opening_part.kernel_operations());
        const double removed=64000-calculated.back().volume;
        require(removed>0,"Opening fixture did not subtract material");
        workspace::Workspace opening_live;const auto opening_id=opening_part.document_id;
        opening_live.add_part(opening_part,calculated);opening_live.activate(opening_id);
        command_host::Host opening_host(opening_live,kernel,dir);
        const auto choices=workspace::derived_copy_sources(opening_live,opening_id);
        require(std::ranges::any_of(choices.items,[&](const auto& source){return source.id==opening.id;}),"Opening is missing from Pattern sources");
        const auto copy=run(opening_host,"pattern.create",{{"source",opening.id},{"linear",Json::array({{{"axis","x"},{"count",2},{"spacing_mm",10}}})}}).data.at("object").get<std::string>();
        auto* state=opening_live.open_part(opening_id);
        const auto opening_axes=[&]() -> const std::vector<kernel::ViewerAxis>& {
            return state->session.calculated_boundaries().back().mesh.
                original_references.axes;
        };
        const auto source_axis=std::ranges::find_if(opening_axes(),[&](const auto& axis) {
            return axis.reference.owner_id==opening.id&&
                axis.reference.semantic_key=="axis:primary";
        });
        const auto copied_axis_key="pattern:copy-x1-y0-z0:"+
            kernel::mirror_source_key(opening.id,"axis:primary");
        const auto copy_axis=std::ranges::find_if(opening_axes(),[&](const auto& axis) {
            return axis.reference.owner_id==copy&&
                axis.reference.semantic_key==copied_axis_key;
        });
        require(source_axis!=opening_axes().end()&&copy_axis!=opening_axes().end(),
            "Opening Pattern did not copy its stable axis reference");
        near(copy_axis->point.x-source_axis->point.x,10.);
        near(copy_axis->point.y,source_axis->point.y);
        near(copy_axis->point.z,source_axis->point.z);
        if(compare_existing_geometry) {
            auto explicit_part=opening_part;
            auto second=document::PartDocument::create_thread_container();second.placement=opening.placement;second.placement.x=10;
            explicit_part.history.push_back(second);bodies.insert({document::PartHistoryKind::Feature,second.id});explicit_part.set_body_history(bodies);
            const auto explicit_result=kernel.evaluate_history(explicit_part.kernel_operations());
            near(state->session.calculated_boundaries().back().volume,explicit_result.back().volume);
        }
        const auto path=dir/"opening-pattern.prtz";state->session.document().save(path,state->session.calculated_boundaries());
        std::vector<kernel::BodyResult> reopened_packets;
        const auto reopened=document::PartDocument::load(path,&reopened_packets);
        require(reopened.find_container(copy)->derived_copy.source_ids==
                std::vector<std::string>{opening.id},
            "Opening Pattern lost its persisted source");
        require(!reopened_packets.empty()&&std::ranges::any_of(
            reopened_packets.back().mesh.original_references.axes,
            [&](const auto& axis) {
                return axis.reference.owner_id==copy&&
                    axis.reference.semantic_key==copied_axis_key;
            }),"Save/reopen lost the copied Opening axis");
        run(opening_host,"undo");
        require(std::ranges::none_of(opening_axes(),[&](const auto& axis) {
            return axis.reference.owner_id==copy;
        }),"Undo retained the copied Opening axis");
        run(opening_host,"redo");
        require(std::ranges::any_of(opening_axes(),[&](const auto& axis) {
            return axis.reference.owner_id==copy&&
                axis.reference.semantic_key==copied_axis_key;
        }),"Redo changed or lost the copied Opening axis identity");
    std::cout<<"Opening Pattern axis copy, save/reopen and Undo/Redo passed\n";
}
void verify_solid_sources(const kernel::OcctKernel& kernel,fs::path dir) {
    verify_opening_axis_copy(kernel,dir,true);
    auto document=document::PartDocument::create_default();document::BodyHistoryGraph graph;
    auto box=zima::test::rectangular_feature(document,{10,10,10});
    auto solid=zima::test::rectangular_feature(document,{2,4,6});solid.placement.x=3;
    auto foreign=zima::test::rectangular_feature(document,{2,2,2});foreign.placement.x=100;
    const auto owner=graph.create_body("Source");graph.insert({document::PartHistoryKind::Feature,box.id});graph.insert({document::PartHistoryKind::Feature,solid.id});
    auto placed=*graph.find(owner);placed.scope.placement.x=17;placed.scope.placement.rotation_z=90;placed.scope.placement.absolute_rotation_z=90;graph.update_body(placed);
    const auto other=graph.create_body("Other");graph.insert({document::PartHistoryKind::Feature,foreign.id});graph.activate(owner);
    document.history={box,solid,foreign};document.set_body_history(graph);document.resolve_constructions();
    const auto id=document.document_id;workspace::Workspace live;
    live.add_part(document,kernel.evaluate_history(document.kernel_operations()));live.activate(id);
    command_host::Host host(live,kernel,dir);auto* part=live.open_part(id);
    const auto sources=workspace::derived_copy_sources(live,id);
    require(sources.items.size()==2&&sources.items[0].id==box.id&&sources.items[1].id==solid.id&&sources.items[1].kind==workspace::CopySourceKind::Solid,
        "Active Body must offer its own two solids only");
    const auto* cache=part->session.calculated_boundaries().data();
    const auto preview=workspace::derived_copy_source_mesh(part->session,sources.items[1]);
    require(!preview.triangles.empty()&&part->session.calculated_boundaries().data()==cache,"Solid preview is missing or recalculated geometry");
    kernel::BodyResult preview_body;preview_body.mesh=preview;
    near(extent(preview_body,0).first,15);near(extent(preview_body,0).second,19);near(extent(preview_body,1).first,2);near(extent(preview_body,1).second,4);
    near(part->session.calculated_boundaries().back().body_outputs.at(owner)->volume,1000);
    for(const auto& invalid:{owner,other,foreign.id})require(!host.execute({{"command","pattern.create"},{"arguments",{{"source",invalid}}}}).ok,
        "Active Body accepted its whole Body or a foreign source");
    run(host,"body.activate",{{"body",""}});
    const auto linear=run(host,"pattern.create",{{"source",solid.id},{"linear",Json::array({{{"axis","x"},{"count",3},{"spacing_mm",20},{"twist_degrees",90}}})}}).data.at("object").get<std::string>();
    const auto result=[&]()->const kernel::BodyResult& {return part->session.calculated_boundaries().back().body_outputs.at(linear).get();};
    near(result().volume,96);near(extent(result(),0).first,35);near(extent(result(),0).second,59);
    require(part->session.document().body_history.find(linear)->derived_copy->source_ids==
        std::vector<std::string>{solid.id},"Copy stored the Body instead of its solid source");
    run(host,"pattern.set",{{"object",linear},{"mode","circular"},{"count",4},{"axial_step_mm",75}});
    near(result().volume,144);near(extent(result(),0).first,-19);near(extent(result(),0).second,4);
    const auto file=dir/"solid-pattern.prtz";part->session.document().save(file,part->session.calculated_boundaries());
    std::vector<kernel::BodyResult> saved;auto loaded=document::PartDocument::load(file,&saved);
    near(loaded.body_history.find(linear)->derived_copy->pattern->axial_step,75);
    near(loaded.body_history.find(linear)->derived_copy->pattern->linear[0].twist_degrees,90);
    require(loaded.body_history.find(linear)->derived_copy->source_ids==
        std::vector<std::string>{solid.id},"Reload lost the solid source identity");
    near(saved.back().body_outputs.at(linear)->volume,144);
    kernel::OcctKernel cold;near(cold.evaluate_history(loaded.kernel_operations()).back().body_outputs.at(linear)->volume,144);
    run(host,"undo");near(result().volume,96);run(host,"redo");near(result().volume,144);
    run(host,"pattern.set",{{"object",linear},{"source",box.id}});near(result().volume,3000);
    run(host,"pattern.set",{{"object",linear},{"source",solid.id}});near(result().volume,144);
    auto edited=part->session.document();zima::test::profile_dimension(edited,*edited.find_container(solid.id),0)=4;
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,edited,&part->session.calculated_boundaries());
    near(calculated.back().body_outputs.at(linear)->volume,288);
    auto moved=loaded.body_history;bool rejected=false;try{moved.move_step(linear,0);}catch(const std::exception&){rejected=true;}
    require(rejected,"Copy could precede the owner of its source solid");
    moved=loaded.body_history;rejected=false;try{moved.erase_step(owner);}catch(const std::exception&){rejected=true;}
    require(rejected,"Body deletion orphaned a copied solid");
    run(host,"body.activate",{{"body",owner}});auto cursor=part->session.document();cursor.body_history.set_history_cursor(owner,1);
    part->session.commit(cursor,part->session.calculated_boundaries());
    require(workspace::derived_copy_sources(live,id).items.size()==1,"Active Body offered a solid after its insertion cursor");
    run(host,"body.activate",{{"body",""}});
    auto root=part->session.document();root.body_history.set_insertion_cursor(root.body_history.order().size());
    part->session.commit(root,part->session.calculated_boundaries());
    const auto root_sources=workspace::derived_copy_sources(live,id);
    for(const auto& wanted:{owner,box.id,solid.id,other,foreign.id})require(std::ranges::any_of(root_sources.items,[&](const auto& item){return item.id==wanted;}),
        "Part source selection lost a Body or solid");
    // A subtractive solid repeats its cut. Its independent history result
    // replaces the input Body in the Part compound, without positive cutters.
    auto negative=document;negative.find_container(solid.id)->combine_mode=document::CombineMode::Subtract;
    auto frame=*negative.body_history.find(owner);frame.scope.placement={};negative.body_history.update_body(frame);negative.resolve_constructions();
    workspace::Workspace cut_live;cut_live.add_part(negative,kernel.evaluate_history(negative.kernel_operations()));cut_live.activate(id);
    command_host::Host cut_host(cut_live,kernel,dir);auto* cut_part=cut_live.open_part(id);
    near(cut_part->session.calculated_boundaries().back().body_outputs.at(owner)->volume,952);
    run(cut_host,"body.activate",{{"body",""}});
    const auto cut=run(cut_host,"pattern.create",{{"source",solid.id},{"linear",Json::array({{{"axis","x"},{"count",3},{"spacing_mm",3},{"distribution","reverse"}}})}}).data.at("object").get<std::string>();
    near(cut_part->session.calculated_boundaries().back().body_outputs.at(cut)->volume,856);
    near(cut_part->session.calculated_boundaries().back().volume,864);
    require(run(cut_host,"pattern.get",{{"object",cut}}).data.at("operation")=="subtract","Copy did not report its inherited subtractive operation");
    run(cut_host,"pattern.set",{{"object",cut},{"mode","circular"},{"count",4}});
    near(cut_part->session.calculated_boundaries().back().body_outputs.at(cut)->volume,808);
    near(cut_part->session.calculated_boundaries().back().volume,816);
    const auto cut_file=dir/"subtractive-pattern.prtz";cut_part->session.document().save(cut_file,cut_part->session.calculated_boundaries());
    const auto cut_saved=document::PartDocument::load(cut_file);
    near(cold.evaluate_history(cut_saved.kernel_operations()).back().volume,816);
    run(cut_host,"undo");near(cut_part->session.calculated_boundaries().back().volume,864);
    run(cut_host,"redo");near(cut_part->session.calculated_boundaries().back().volume,816);
    run(cut_host,"body.activate",{{"body",owner}});
    run(cut_host,"body.activate",{{"body",""}});
    auto before_cut=cut_part->session.document();
    before_cut.body_history.set_insertion_cursor(static_cast<std::size_t>(
        std::ranges::find(before_cut.body_history.order(),cut)-before_cut.body_history.order().begin()));
    cut_part->session.commit(std::move(before_cut),cut_part->session.calculated_boundaries());
    const auto preceding_cut=run(cut_host,"pattern.create",{{"source",solid.id},{"linear",Json::array({{{"axis","x"},{"count",3},{"spacing_mm",3},{"distribution","reverse"}}})}}).data.at("object").get<std::string>();
    near(cut_part->session.calculated_boundaries().back().volume,768);
    require(cut_part->session.document().body_history.copy_target_before(solid.id,cut_part->session.document().body_history.order().size())==cut,
        "A preceding cut Pattern broke the downstream target chain");
    run(cut_host,"undo");require(!cut_part->session.document().body_history.find(preceding_cut),"Subtractive Pattern did not undo atomically");
    near(cut_part->session.calculated_boundaries().back().volume,816);
    auto changed=cut_part->session.document();zima::test::profile_dimension(changed,*changed.find_container(solid.id),0)=1;
    near(workspace::calculate_part_with_resolved_references(kernel,changed,&cut_part->session.calculated_boundaries()).back().volume,912);
    changed.find_container(solid.id)->combine_mode=document::CombineMode::Add;
    const auto added=workspace::calculate_part_with_resolved_references(kernel,changed);
    require(!changed.body_history.find(cut)->derived_copy->subtract_source,"Changing the source operation did not propagate to Pattern");
    near(added.back().body_outputs.at(cut)->volume,72);
}

void verify_in_body_copies(const kernel::OcctKernel& kernel,fs::path dir) {
    for(bool pattern:{false,true})for(bool subtract:{false,true}) {
        auto doc=document::PartDocument::create_default();document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Editable body");
        auto source=zima::test::rectangular_feature(doc,{2,2,2});source.placement.x=3;
        if(subtract) {
            auto base=zima::test::rectangular_feature(doc,{20,10,10});
            doc.history={base};graph.insert({document::PartHistoryKind::Feature,base.id});
            source.combine_mode=document::CombineMode::Subtract;
        }
        doc.history.push_back(source);graph.insert({document::PartHistoryKind::Feature,source.id});doc.set_body_history(graph);doc.resolve_constructions();
        workspace::Workspace live;const auto id=doc.document_id;
        live.add_part(doc,kernel.evaluate_history(doc.kernel_operations()));live.activate(id);
        command_host::Host host(live,kernel,dir);auto* part=live.open_part(id);
        const auto command=pattern?"pattern.create":"mirror.create";
        Json args={{"source",source.id}};
        if(pattern)args["linear"]=Json::array({{{"axis","x"},{"count",3},{"spacing_mm",3},{"distribution","reverse"}}});
        else args["local_plane"]="yz";
        const auto copy=run(host,command,args).data.at("object").get<std::string>();
        const auto volume=[&]{return part->session.calculated_boundaries().back().body_outputs.at(body)->volume;};
        const auto expected=subtract?2000-(pattern?24:16):(pattern?24:16);
        near(volume(),expected);
        const auto& saved=part->session.document();
        require(saved.body_history.bodies().size()==1&&saved.body_history.active_body_id()==body,"In-Body copy created or activated another Body");
        require(saved.find_container(copy)&&saved.body_history.owner(copy)->scope.id==body,"Copy is not an owned history feature");
        require(saved.body_history.find(body)->entries.back().id==copy,"Copy missed the Body insertion cursor");
        require(!part->session.calculated_boundaries().back().body_outputs.contains(copy),"Copy incorrectly owns an independent Body result");
        auto deleting=saved;bool protected_source=false;
        try{deleting.erase_history_object(source.id);}catch(const std::exception&){protected_source=true;}
        require(protected_source&&deleting.find_container(source.id),"Deleting the source orphaned a copy or partially changed the document");
        const auto file=dir/(std::string(pattern?"inbody-pattern":"inbody-mirror")+(subtract?"-cut.prtz":"-add.prtz"));
        saved.save(file,part->session.calculated_boundaries());
        std::vector<kernel::BodyResult> packets;auto loaded=document::PartDocument::load(file,&packets);
        require(loaded.find_container(copy)->derived_copy.source_ids==
                std::vector<std::string>{source.id}&&
                loaded.body_history.owner(copy)->scope.id==body,
            "Native persistence lost copy ownership/source");
        kernel::OcctKernel cold;near(cold.evaluate_history(loaded.kernel_operations()).back().body_outputs.at(body)->volume,expected);
        run(host,"undo");require(!part->session.document().find_container(copy),"Undo left the copy in history");
        run(host,"redo");near(volume(),expected);
        if(pattern) {
            const auto one_disabled=Json::array({"copy-x-1-y0-z0"});
            run(host,"pattern.set",{{"object",copy},{"excluded_copies",one_disabled}});
            near(volume(),subtract?1984:16);
            const auto details=run(host,"pattern.get",{{"object",copy}}).data.at("pattern");
            require(details.at("excluded_copies")==one_disabled&&details.at("enabled_instance_count")==2,
                "Pattern query lost exclusions or counted disabled copies");
            const auto unchanged_revision=part->session.revision();
            const auto* unchanged_results=part->session.calculated_boundaries().data();
            run(host,"pattern.set",{{"object",copy},{"excluded_copies",one_disabled}});
            require(part->session.revision()==unchanged_revision&&part->session.calculated_boundaries().data()==unchanged_results,
                "Unchanged exclusion edit calculated or created an Undo transaction");
            const auto rejected=host.execute({{"command","pattern.set"},{"arguments",{{"object",copy},
                {"excluded_copies",Json::array({"copy-x0-y0-z0"})}}}});
            require(!rejected.ok&&part->session.revision()==unchanged_revision&&
                part->session.calculated_boundaries().data()==unchanged_results,
                "Excluding the source was accepted or changed the document");
            run(host,"pattern.set",{{"object",copy},{"excluded_copies",
                Json::array({"copy-x-1-y0-z0","copy-x-2-y0-z0"})}});
            near(volume(),subtract?1992:8);
            run(host,"undo");near(volume(),subtract?1984:16);
            run(host,"redo");near(volume(),subtract?1992:8);
            run(host,"pattern.set",{{"object",copy},{"excluded_copies",Json::array()}});
            near(volume(),expected);
            run(host,"pattern.set",{{"object",copy},{"linear",Json::array({{{"axis","x"},{"count",3},{"spacing_mm",1},{"distribution","reverse"}}})}});
            near(volume(),subtract?1984:16);
            run(host,"undo");near(volume(),expected);
        }
        auto edit=workspace::prepare_derived_copy_edit(live,id,copy,pattern);
        require(edit.sources.body_id==body&&std::ranges::none_of(edit.sources.items,[&](const auto& s){return s.id==copy;}),"Edit offers its own or downstream source");
        const auto input_references=std::move(edit.references);
        const auto unchanged_revision=part->session.revision();
        const auto unchanged_results=part->session.calculated_boundaries().data();
        require(!workspace::commit_derived_copy(live,kernel,edit,edit.initial,input_references)&&
            part->session.revision()==unchanged_revision&&part->session.calculated_boundaries().data()==unchanged_results,
            "Borrowed copy references changed unchanged-OK behavior");
        auto invalid=edit.initial;invalid.parameters.source_ids={copy};
        bool rejected=false;try{static_cast<void>(workspace::commit_derived_copy(live,kernel,edit,invalid,input_references));}catch(const workspace::DerivedCopyError&){rejected=true;}
        require(rejected,"Copy accepted a source cycle");
        auto changed=edit.initial;changed.name="Edited copy";static_cast<void>(workspace::commit_derived_copy(live,kernel,edit,changed,input_references));
        require(part->session.document().find_container(copy)->name=="Edited copy","Edit changed the wrong owner");
        near(volume(),expected);
        auto updated=part->session.document();zima::test::profile_dimension(updated,*updated.find_container(source.id),2)=3;
        auto recalculated=workspace::calculate_part_with_resolved_references(kernel,updated,&part->session.calculated_boundaries());
        near(recalculated.back().body_outputs.at(body)->volume,subtract?2000-(pattern?36:24):(pattern?36:24));
        // A later ordinary feature remains in the same editable Boolean chain.
        auto later=zima::test::rectangular_feature(updated,{1,1,1});later.placement.y=20;
        updated.insert_history_entry(document::PartHistoryKind::Feature,later.id);updated.history.push_back(later);
        updated.resolve_constructions();
        auto later_result=workspace::calculate_part_with_resolved_references(kernel,updated);
        for(const auto& [owner,message]:later_result.back().calculation_errors)std::cerr << "Later calculation: " << owner << " " << message << "\n";
        near(later_result.back().body_outputs.at(body)->volume,(subtract?2000-(pattern?36:24):(pattern?36:24))+1);
        auto placed=*updated.body_history.find(body);placed.scope.placement.x=40;placed.scope.placement.rotation_z=90;
        updated.body_history.update_body(placed);
        auto moved=workspace::calculate_part_with_resolved_references(kernel,updated);
        near(moved.back().body_outputs.at(body)->volume,later_result.back().body_outputs.at(body)->volume);
        std::cout<<"In-Body "<<(pattern?"Pattern":"Mirror")<<(subtract?" subtract":" add")<<" passed\n";
    }
}

void verify_edge_treatment_copies(const kernel::OcctKernel& kernel,
        fs::path dir) {
    for(const bool fillet:{true,false})for(const bool pattern:{false,true}) {
        auto doc=document::PartDocument::create_default();
        document::BodyHistoryGraph graph;
        const auto body=graph.create_body("Treatment copy body");
        auto first=zima::test::rectangular_feature(doc,{10,10,10});
        auto second=zima::test::rectangular_feature(doc,{10,10,10});
        second.placement.x=20;
        doc.history={first,second};
        graph.insert({document::PartHistoryKind::Feature,first.id});
        graph.insert({document::PartHistoryKind::Feature,second.id});
        doc.set_body_history(graph);doc.resolve_constructions();
        const auto stock=kernel.evaluate_history(doc.kernel_operations());
        auto treatment=fillet?
            document::PartDocument::create_fillet_container(
                {vertical_edge_at(stock.back(),-5,-5)}):
            document::PartDocument::create_chamfer_container(
                {vertical_edge_at(stock.back(),-5,-5)});
        treatment.edge_treatment.primary_size=1;
        doc.insert_history_entry(document::PartHistoryKind::Feature,
            treatment.id);
        doc.history.push_back(treatment);doc.resolve_constructions();
        const auto initial=kernel.evaluate_history(doc.kernel_operations());
        workspace::Workspace live;const auto id=doc.document_id;
        live.add_part(doc,initial);live.activate(id);
        command_host::Host host(live,kernel,dir);
        auto* part=live.open_part(id);
        const auto choices=workspace::derived_copy_sources(live,id);
        const auto source=std::ranges::find(
            choices.items,treatment.id,&workspace::CopySource::id);
        require(source!=choices.items.end(),
            "Active Body did not offer Fillet/Chamfer as a copy source");
        const auto* packets=part->session.calculated_boundaries().data();
        require(!workspace::derived_copy_source_mesh(part->session,*source).
                edges.empty()&&
                packets==part->session.calculated_boundaries().data(),
            "Treatment copy preview is missing or recalculated geometry");
        const auto before=initial.back().body_outputs.at(body)->volume;
        Json args={{"source",treatment.id}};
        if(pattern)args["linear"]=Json::array({{{"axis","x"},
            {"count",2},{"spacing_mm",20}}});
        else {
            args["local_plane"]="yz";
            args["placement"]={{"x",10}};
        }
        const auto copy=run(host,pattern?"pattern.create":"mirror.create",
            args).data.at("object").get<std::string>();
        const auto volume=[&] {
            return part->session.calculated_boundaries().back().
                body_outputs.at(body)->volume;
        };
        near(volume(),2000-2*(2000-before));
        require(part->session.document().find_container(copy)->
                derived_copy.source_ids==
                std::vector<std::string>{treatment.id},
            "Treatment copy stored the wrong source");
        const auto file=dir/(std::string(fillet?"fillet":"chamfer")+
            (pattern?"-pattern.prtz":"-mirror.prtz"));
        part->session.document().save(file,
            part->session.calculated_boundaries());
        std::vector<kernel::BodyResult> saved;
        const auto reopened=document::PartDocument::load(file,&saved);
        require(reopened.find_container(copy)->derived_copy.source_ids==
                std::vector<std::string>{treatment.id},
            "Save/reopen changed the treatment-copy source");
        near(saved.back().body_outputs.at(body)->volume,volume());
        run(host,"undo");near(volume(),before);
        run(host,"redo");near(volume(),2000-2*(2000-before));
        run(host,"body.activate",{{"body",""}});
        require(std::ranges::none_of(
            workspace::derived_copy_sources(live,id).items,
            [&](const auto& item){return item.id==treatment.id;}),
            "A treatment was offered as an ambiguous separate-Body source");
    }
    std::cout<<"Fillet/Chamfer Pattern/Mirror command, persistence and Undo/Redo passed\n";
}

void verify(const kernel::OcctKernel& kernel,fs::path dir) {
    verify_in_body_copies(kernel,dir);
    verify_edge_treatment_copies(kernel,dir);
    verify_solid_sources(kernel,dir);
    workspace::Workspace live;command_host::Options options;command_host::Interaction interaction;
    options.settings=[] {return command_host::Settings{{fs::absolute("config/templates"),"START_PART_mm.prtz","START_ASSEMBLY_mm.asmz","Body"},{}};};
    options.interaction=[&]{return interaction;};command_host::Host host(live,kernel,dir,options);
    run(host,"new",{{"type","part"},{"name","copy-commands"}});const auto id=live.active_document_id();
    const auto box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","6"},{"width_mm","4"},{"height_mm","2"}}).data.at("container").get<std::string>();
    run(host,"placement.set",{{"object",box},{"values",{{"x",20}}}});
    auto* part=live.open_part(id);const auto source=part->session.document().body_history.active_body_id();
    const auto body=[&](const std::string& object)->const kernel::BodyResult& {return part->session.calculated_boundaries().back().body_outputs.at(object).get();};
    const auto lock=[&](const std::string& object,const std::string& key,bool locked){return run(host,"value_lock.set",{{"object",object},{"key",key},{"locked",locked}});};
    run(host,"body.activate",{{"body",""}});
    const auto mirror=run(host,"mirror.create",{{"source",source},{"local_plane","yz"},{"placement",{{"x",-2}}}}).data.at("object").get<std::string>();
    near(body(mirror).volume,48);near(extent(body(mirror),0).first,-27);near(extent(body(mirror),0).second,-21);
    const auto initial=workspace::derived_copy_definition(live,id,mirror);
    run(host,"undo");require(!part->session.document().body_history.find(mirror),"Mirror create required more than one Undo");
    run(host,"redo");require(workspace::derived_copy_definition(live,id,mirror)==initial,"Mirror Redo changed identity or properties");
    auto revision=part->session.revision();const auto* cache=part->session.calculated_boundaries().data();
    require(run(host,"mirror.set",{{"object",mirror},{"name",initial.name}}).data.at("changed")==false&&
        part->session.revision()==revision&&part->session.calculated_boundaries().data()==cache,"No-op Mirror edit recalculated or committed");
    run(host,"mirror.set",{{"object",mirror},{"placement",{{"x",-5}}}});near(extent(body(mirror),0).first,-33);
    run(host,"undo");near(extent(body(mirror),0).first,-27);run(host,"redo");near(extent(body(mirror),0).first,-33);run(host,"undo");
    lock(mirror,"placement:x",true);
    require(host.execute({{"command","mirror.set"},{"arguments",{{"object",mirror},{"placement",{{"x",3}}}}}}).code=="parameter_not_editable","Mirror placement lock was bypassed");
    lock(mirror,"placement:x",false);
    const auto reject=[&](const char* command,Json args) {
        const auto rev=part->session.revision();const auto* data=part->session.calculated_boundaries().data();
        require(!host.execute({{"command",command},{"arguments",std::move(args)}}).ok,"Invalid copy command accepted");
        require(part->session.revision()==rev&&part->session.calculated_boundaries().data()==data,"Rejected copy changed document or calculated data");
    };
    const auto default_mirror=run(host,"mirror.create",{{"source",source}})
        .data.at("object").get<std::string>();
    const auto default_definition=workspace::derived_copy_definition(live,id,default_mirror);
    require(default_definition.parameters.reference.owner_id==default_mirror+":origin" &&
        default_definition.parameters.reference.semantic_key=="origin:plane:xy",
        "Mirror creation without an explicit plane lost its own XY default");
    run(host,"undo");
    require(!part->session.document().body_history.find(default_mirror),
        "Default-plane Mirror creation did not undo in one transaction");
    reject("mirror.create",{{"source","missing"}});
    reject("mirror.create",{{"source",source},{"local_plane","bad"}});
    reject("mirror.create",{{"source",source},{"local_plane","yz"},{"reference",{{"owner",box},{"key","x_min"}}}});
    reject("mirror.set",{{"object",mirror},{"source",mirror}});
    reject("mirror.set",{{"object",mirror},{"source","missing"}});
    reject("pattern.set",{{"object",mirror},{"mode","linear"}});
    reject("mirror.set",{{"object",mirror},{"reference",{{"owner",box},{"key","missing"}}}});
    reject("mirror.set",{{"object",mirror},{"reference",{{"owner",box},{"key","x_min"},{"instance_path","invalid"}}}});
    run(host,"body.create",{{"name","Later"}});const auto later=part->session.document().body_history.active_body_id();
    zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","2"},{"width_mm","2"},{"height_mm","2"}});
    reject("mirror.set",{{"object",mirror},{"source",later}});
    run(host,"body.activate",{{"body",source}});
    reject("mirror.create",{{"source",box},{"reference",{{"owner",box},{"key","x_min"}}}});
    run(host,"mirror.set",{{"object",mirror},{"reference",{{"owner",source+":origin"},{"key","origin:plane:yz"}}}});
    reject("mirror.set",{{"object",mirror},{"reference",{{"owner",mirror+":origin"},{"key","origin:plane:yz"},{"offset_mm",1}}}});
    run(host,"mirror.set",{{"object",mirror},{"reference",{{"owner",mirror+":origin"},{"key","origin:plane:yz"}}}});
    run(host,"body.activate",{{"body",""}});
    const auto original_plane=run(host,"mirror.create",{{"source",box},{"local_plane","yz"},{"placement",{{"x",17}}}}).data.at("object").get<std::string>();
    near(extent(body(original_plane),0).first,11);near(extent(body(original_plane),0).second,17);
    run(host,"body.activate",{{"body",""}});
    const auto directions=Json::array({Json{{"axis","x"},{"spacing_mm",30},{"count",3},{"distribution","symmetric"}},
        Json{{"axis","y"},{"spacing_mm",20},{"count",2},{"reverse_count",2},{"distribution","both"}}});
    const auto pattern=run(host,"pattern.create",{{"source",box},{"linear",directions}}).data.at("object").get<std::string>();
    require(workspace::derived_copy_definition(live,id,pattern).name=="Pole 01"&&
        workspace::next_derived_copy_name(live,id,"Pole")=="Pole 02","Part Pattern automatic names are not numbered");
    near(body(pattern).volume,11*48);near(extent(body(pattern),0).first,-13);near(extent(body(pattern),0).second,53);
    near(extent(body(pattern),1).first,-42);near(extent(body(pattern),1).second,22);
    const auto keys=y_copy_faces(body(pattern));require(!keys.empty(),"Grid has no source-derived Y copy faces");
    const auto saved_linear=workspace::derived_copy_definition(live,id,pattern).parameters.pattern->linear;
    lock(pattern,"pattern:spacing:1",true);auto spacing=directions;spacing[1]["spacing_mm"]=21;
    reject("pattern.set",{{"object",pattern},{"linear",spacing}});lock(pattern,"pattern:spacing:1",false);
    lock(pattern,"pattern:angle",true);
    reject("pattern.set",{{"object",pattern},{"mode","circular"},{"count",6}});
    run(host,"pattern.set",{{"object",pattern},{"mode","circular"},{"count",4}});near(body(pattern).volume,3*48);
    run(host,"pattern.set",{{"object",pattern},{"reference",{{"owner",source+":origin"},{"key","origin:axis:z"}}}});
    reject("pattern.set",{{"object",pattern},{"reference",{{"owner",box},{"key","edge:0"}}}});
    run(host,"pattern.set",{{"object",pattern},{"reference",{{"owner",pattern+":origin"},{"key","origin:axis:z"}}}});
    reject("pattern.set",{{"object",pattern},{"count",6}});lock(pattern,"pattern:angle",false);
    run(host,"pattern.set",{{"object",pattern},{"count",6}});near(body(pattern).volume,5*48);
    run(host,"pattern.set",{{"object",pattern},{"mode","linear"}});near(body(pattern).volume,11*48);
    require(workspace::derived_copy_definition(live,id,pattern).parameters.pattern->linear==saved_linear,"Mode change discarded inactive directions");
    auto larger=directions;larger[0]["count"]=5;
    run(host,"pattern.set",{{"object",pattern},{"linear",larger}});near(body(pattern).volume,19*48);
    require(y_copy_faces(body(pattern))==keys,"Changing X count renamed the existing Y copy");
    for(auto bad:{Json(-1),Json(1),Json(1001),Json(3.5),Json("4"),Json(std::uint64_t(-1))}) {
        auto invalid=directions;invalid[0]["count"]=bad;reject("pattern.set",{{"object",pattern},{"linear",invalid}});
    }
    auto invalid=directions;invalid[1]["axis"]="x";reject("pattern.set",{{"object",pattern},{"linear",invalid}});
    invalid=directions;invalid[0]["count"]=4;reject("pattern.set",{{"object",pattern},{"linear",invalid}});
    invalid=directions;invalid[0]["count"]=999;reject("pattern.set",{{"object",pattern},{"linear",invalid}});
    reject("pattern.set",{{"object",pattern},{"count",4}});reject("pattern.set",{{"object",pattern},{"linear",Json::array()}});
    interaction.editing=true;reject("pattern.set",{{"object",pattern},{"mode","circular"}});interaction={};
    const auto stale=workspace::prepare_derived_copy_edit(live,id,mirror);lock(mirror,"placement:y",true);
    bool rejected=false;try{static_cast<void>(workspace::commit_derived_copy(live,kernel,stale,stale.initial));}
    catch(const workspace::DerivedCopyError& error){rejected=std::string(error.code)=="document_changed";}require(rejected,"Stale property snapshot committed");
    run(host,"save");std::vector<kernel::BodyResult> native_cache;const auto native=document::PartDocument::load(dir/"copy-commands.prtz",&native_cache);
    const auto cold=kernel.evaluate_history(native.kernel_operations());near(cold.back().body_outputs.at(pattern)->volume,19*48);
    require(native.body_history.find(pattern)->derived_copy==part->session.document().body_history.find(pattern)->derived_copy&&
        y_copy_faces(cold.back().body_outputs.at(pattern))==keys,"Native calculation lost Pattern settings or stable parents");
    run(host,"new",{{"type","part"},{"name","simple-source"}});const auto simple_id=live.active_document_id();
    const auto simple_box=zima::test::rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"length_mm","10"},{"width_mm","10"},{"height_mm","10"}}).data.at("container").get<std::string>();run(host,"save");
    const auto simple_revision=live.open_part(simple_id)->session.revision();
    run(host,"new",{{"type","assembly"},{"name","copy-assembly"}});const auto assembly_id=live.active_document_id();
    const auto first=run(host,"component.insert",{{"source",simple_id}}).data.at("occurrence").get<std::string>();
    const auto second=run(host,"component.insert",{{"source",simple_id}}).data.at("occurrence").get<std::string>();
    auto* assembly=live.open_assembly(assembly_id);auto next=assembly->session.document();next.find_occurrence(first)->placement.x=20;assembly->session.commit(std::move(next));
    for(bool pattern_mode:{false,true}) {
        const auto expected=workspace::prepare_derived_copy_edit(live,assembly_id,{},pattern_mode);
        const auto published=assembly->session.document().build_scene().original_references;
        const auto generation=assembly->session.data_generation();
        const auto revision_before=assembly->session.revision();
        unsigned offers=0;
        const auto prepared=[&]() -> const kernel::ViewerReferenceGeometry* {
            ++offers;
            return assembly->session.data_generation()==generation?&published:nullptr;
        };
        const auto reused=workspace::prepare_derived_copy_edit(live,assembly_id,{},pattern_mode,prepared);
        require(offers==1&&document::serialize_viewer_reference_geometry(reused.references)==
            document::serialize_viewer_reference_geometry(expected.references)&&
            assembly->session.revision()==revision_before,
            "Prepared copy command references differ from the full scene or mutate history");
        auto moved_source=assembly->session.document();
        moved_source.find_occurrence(second)->placement.y+=7.;
        assembly->session.commit(std::move(moved_source));
        const auto refreshed=workspace::prepare_derived_copy_edit(live,assembly_id,{},pattern_mode,prepared);
        const auto rebuilt=workspace::prepare_derived_copy_edit(live,assembly_id,{},pattern_mode);
        require(offers==2&&document::serialize_viewer_reference_geometry(refreshed.references)==
            document::serialize_viewer_reference_geometry(rebuilt.references)&&
            document::serialize_viewer_reference_geometry(refreshed.references)!=
            document::serialize_viewer_reference_geometry(reused.references),
            "Copy command reused stale publication after a source placement changed");
        moved_source=assembly->session.document();
        moved_source.find_occurrence(second)->placement.y-=7.;
        assembly->session.commit(std::move(moved_source));
    }
    const auto copied=run(host,"mirror.create",{{"source",first},{"local_plane","yz"},{"placement",{{"x",-2}}}}).data.at("object").get<std::string>();
    near(assembly->session.document().find_occurrence(copied)->calculated_source->volume,1000);
    near(extent(assembly->session.document().find_occurrence(copied)->calculated_source,0).first,-29);
    next=assembly->session.document();next.find_occurrence(copied)->visible=false;next.find_occurrence(copied)->body_color_override="#123456";assembly->session.commit(std::move(next));
    lock(copied,"placement:z",true);
    require(assembly->session.document().find_occurrence(copied)->copy_placement.value_locks.contains("z")&&
        host.execute({{"command","mirror.set"},{"arguments",{{"object",copied},{"placement",{{"z",3}}}}}}).code=="parameter_not_editable","Assembly copy used ordinary component locks");
    run(host,"mirror.set",{{"object",copied},{"source",second},{"name","Jiné jméno"}});
    const auto* retained=assembly->session.document().find_occurrence(copied);
    require(!retained->visible&&retained->body_color_override=="#123456","Editing a copy replaced its own presentation with source properties");
    near(extent(retained->calculated_source,0).first,-9);
    const auto ring=run(host,"pattern.create",{{"source",first},{"mode","circular"},{"count",3}}).data.at("object").get<std::string>();
    require(workspace::derived_copy_definition(live,assembly_id,ring).name=="Pole 01"&&
        workspace::next_derived_copy_name(live,assembly_id,"Pole")=="Pole 02","Assembly Pattern automatic names are not numbered");
    near(assembly->session.document().find_occurrence(ring)->calculated_source->volume,2000);
    require(assembly->session.document().find_occurrence(ring)->nested_snapshot.size()==2&&live.open_part(simple_id)->session.revision()==simple_revision,
        "Assembly Pattern lost exact copies or edited its source Part");
    run(host,"undo");require(!assembly->session.document().find_occurrence(ring),"Assembly Pattern did not undo in one step");run(host,"redo");
    const auto editor_packet=[](kernel::ViewerReferenceGeometry geometry) {
        // The editor deliberately blanks downstream face identities. Encode
        // their exact slots separately: the native serializer rightly rejects
        // these transient non-reference rows. This packet is never persisted.
        Json unavailable=Json::array();
        for(std::size_t i=0;i<geometry.triangle_references.size();++i) {
            auto& reference=geometry.triangle_references[i];
            if(reference.valid())continue;
            unavailable.push_back(i);reference.owner_id="test-unavailable";
            reference.semantic_key="editor-mask";
        }
        return Json{{"unavailable",std::move(unavailable)},
            {"geometry",document::serialize_viewer_reference_geometry(geometry)}};
    };
    for(const auto& object:{copied,ring}) {
        const auto expected=workspace::prepare_derived_copy_edit(live,assembly_id,object);
        const auto published=assembly->session.document().build_scene().original_references;
        const auto generation=assembly->session.data_generation();
        const auto revision_before=assembly->session.revision();unsigned offers=0;
        const auto prepared=[&]() -> const kernel::ViewerReferenceGeometry* {
            ++offers;return assembly->session.data_generation()==generation?&published:nullptr;
        };
        const auto reused=workspace::prepare_derived_copy_edit(live,assembly_id,object,true,prepared);
        require(offers==1&&editor_packet(reused.references)==editor_packet(expected.references)&&
            assembly->session.revision()==revision_before,
            "Existing copy editor prepared references differ from the full filtered packet");
        auto moved_source=assembly->session.document();moved_source.find_occurrence(second)->placement.y+=7.;
        assembly->session.commit(std::move(moved_source));
        const auto refreshed=workspace::prepare_derived_copy_edit(live,assembly_id,object,true,prepared);
        const auto rebuilt=workspace::prepare_derived_copy_edit(live,assembly_id,object);
        require(offers==2&&editor_packet(refreshed.references)==editor_packet(rebuilt.references)&&
            editor_packet(refreshed.references)!=editor_packet(reused.references),
            "Existing copy editor reused stale source placement references");
        moved_source=assembly->session.document();moved_source.find_occurrence(second)->placement.y-=7.;
        assembly->session.commit(std::move(moved_source));
    }
    for(const bool patterned:{false,true}) {
        const auto& object=patterned?ring:copied;const auto key=patterned?"origin:axis:z":"origin:plane:yz";
        run(host,patterned?"pattern.set":"mirror.set",{{"object",object},{"reference",{{"owner",assembly_id+":origin"},{"key",key}}}});
        for(const auto& ref:{Json{{"owner",first+":origin"},{"key",key}},
            Json{{"owner",first+":origin"},{"key",key},{"instance_path",assembly::InstancePath{}.child(first).encoded()}},
            Json{{"owner",object+":origin"},{"key",key},{"instance_path",assembly::InstancePath{}.child(second).encoded()}}}) {
            const auto rev=assembly->session.revision();
            const auto result=host.execute({{"command",patterned?"pattern.set":"mirror.set"},{"arguments",{{"object",object},{"reference",ref}}}});
            require(!result.ok&&assembly->session.revision()==rev,
                "Assembly accepted an unresolved copy reference or committed a rejected edit");
        }
        run(host,patterned?"pattern.set":"mirror.set",
            patterned?Json{{"object",object},{"local_axis","z"}}:
                Json{{"object",object},{"local_plane","yz"}});
    }
    run(host,"save");const auto saved=assembly::AssemblyDocument::load(dir/"copy-assembly.asmz");
    require(saved.find_occurrence(ring)->derived_copy->source_ids==
            std::vector<std::string>{first}&&saved.find_occurrence(copied)->copy_placement.value_locks.contains("z")&&
        !saved.find_occurrence(copied)->visible&&saved.find_occurrence(copied)->body_color_override=="#123456","Native Assembly lost copy-specific data");
    // Pure CLI has no GUI scene refresh. Calculating a copy must nevertheless
    // use the current open source, without saving or regenerating that Part.
    run(host,"activate",{{"document",simple_id}});
    zima::test::resize_rectangular_commands([&](const char* n,commands::Json a){return run(host,n,std::move(a));},{{"container",simple_box},{"length_mm","20"}});
    const auto unsaved_revision=live.open_part(simple_id)->session.revision();
    run(host,"activate",{{"document",assembly_id}});
    const auto last_copy=assembly->session.document().find_occurrence(copied)->calculated_source;
    run(host,"mirror.get",{{"object",copied}});
    require(assembly->session.document().find_occurrence(copied)->calculated_source.shares_with(last_copy),"Copy query regenerated after a source edit");
    near(last_copy->volume,1000);
    run(host,"mirror.set",{{"object",copied},{"placement",{{"x",-3}}}});
    near(assembly->session.document().find_occurrence(copied)->calculated_source->volume,2000);
    near(extent(assembly->session.document().find_occurrence(copied)->calculated_source,0).first,-16);
    require(assembly->session.document().find_occurrence(first)->calculated_source.shares_with(
        assembly->session.document().find_occurrence(second)->calculated_source),"Repeated sources lost geometry sharing on explicit copy calculation");
    run(host,"undo");
    near(assembly->session.document().find_occurrence(copied)->calculated_source->volume,1000);
    near(assembly->session.document().find_occurrence(first)->calculated_source->volume,2000);
    run(host,"redo");
    near(assembly->session.document().find_occurrence(copied)->calculated_source->volume,2000);
    run(host,"pattern.set",{{"object",ring},{"count",4}});
    near(assembly->session.document().find_occurrence(ring)->calculated_source->volume,6000);
    const auto persisted_source=document::PartDocument::load(dir/"simple-source.prtz");
    const auto persisted_body=kernel.evaluate_history(persisted_source.kernel_operations()).back();
    const auto persisted_x=extent(persisted_body,0);
    require(live.open_part(simple_id)->session.revision()==unsaved_revision&&live.open_part(simple_id)->session.is_dirty()&&
        std::abs(persisted_x.second-persisted_x.first-10)<1e-7,
        "Copy calculation saved, regenerated or edited the authoritative source Part");
}
}
int main(int argc,char* argv[]){try{
#ifdef _WIN32
    _putenv_s("ZIMA_CPP_EAGER_ANALYSIS","1");
#else
    setenv("ZIMA_CPP_EAGER_ANALYSIS","1",1);
#endif
    const auto root=fs::canonical(fs::temp_directory_path());const auto dir=root/("zima-copy-command-"+document::PartDocument::create_default().document_id);
    require(fs::create_directory(dir),"Cannot create copy command directory");kernel::OcctKernel kernel;
    if(argc==2&&std::string_view(argv[1])=="--opening-axis-only")verify_opening_axis_copy(kernel,dir);else verify(kernel,dir);
    require(dir.parent_path()==root,"Unexpected copy command cleanup path");fs::remove_all(dir);
    std::cout<<"Derived copy commands: independent geometry, references, modes, locks, boundaries, atomic errors, native files and Undo passed\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
