#include "profile_solid_fixture.hpp"
#include <zima/document/part_document.hpp>
#include <zima/document/document_session.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/kernel/shaft_thread_geometry.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
using namespace zima;
void require(bool value,const char* text) { if (!value) throw std::runtime_error(text); }
void verify_curved_hole_thread(const kernel::OcctKernel& kernel) {
    for(const double bevel:{0.,1.2}) {
        auto doc=document::PartDocument::create_default();
        auto body=zima::test::circular_feature(doc,20,40);doc.history.push_back(body);
        auto hole=document::PartDocument::create_thread_container();
        hole.placement.x=20;hole.placement.z=20;hole.placement.rotation_y=-90;
        hole.thread.bore_length=14;hole.thread.length_forward=10;hole.thread.chamfer_enabled=bevel>0;hole.thread.chamfer_depth=bevel;
        doc.history.push_back(hole);
        const auto boundaries=kernel.evaluate_history(doc.kernel_operations());
        require(boundaries.size()==2&&boundaries.back().calculation_errors.empty(),"Curved threaded opening failed");
        const auto& mesh=boundaries.back().mesh;std::size_t samples=0;
        for(std::size_t i=0;i<mesh.triangle_references.size();++i) {
            const auto& ref=mesh.triangle_references[i];
            if(ref.owner_id!=hole.id||!ref.semantic_key.starts_with("thread:surface:"))continue;
            for(int corner=0;corner<3;++corner) {
                const auto p=mesh.vertices.at(mesh.triangles.at(i*3+corner));++samples;
                require(p.x*p.x+p.y*p.y<=400+1e-5,"Thread sheet protrudes outside the actual cylindrical body");
                const double depth=20-p.x,radial=std::hypot(p.y,p.z-20);
                if(bevel>0&&depth<bevel)require(radial+depth>=hole.thread.profile_diameter/2+bevel-1e-5,"Thread sheet protrudes into the entry chamfer");
            }
        }
        require(samples>0,"Trimming removed the entire technical thread");
        auto bare_operations=doc.kernel_operations();std::get<kernel::ThreadSurfaceRequest>(bare_operations.back().primitive).enabled=false;const auto bare=kernel.evaluate_history(bare_operations);
        require(std::abs(bare.back().volume-boundaries.back().volume)<1e-6,"Trimming a technical sheet changed the solid volume");
    }
}
int main() {
    try {
        kernel::OcctKernel kernel;
        verify_curved_hole_thread(kernel);
        {
            auto sleeve=document::PartDocument::create_default();
            const auto stock=test::circular_feature(sleeve,12.,10.);
            auto bore=test::circular_feature(sleeve,4.25,10.);
            bore.combine_mode=document::CombineMode::Subtract;sleeve.history={stock,bore};
            const auto plain=kernel.evaluate_history(sleeve.kernel_operations());
            auto thread=document::PartDocument::create_shaft_thread_container();
            const auto start=test::profile_key(sleeve,stock,"z_min");
            for(const auto& ref:plain.back().mesh.original_references.triangle_references)if(ref.surface) {
                if(ref.owner_id==bore.id&&ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder)thread.shaft_thread.cylinder=ref;
                if(ref.owner_id==stock.id&&ref.semantic_key==start)thread.shaft_thread.start=ref;
            }
            thread.shaft_thread.modeled=true;thread.shaft_thread.length=4.;thread.shaft_thread.runout_enabled=false;
            const auto request=document::PartDocument::shaft_thread_request(thread);
            const auto resolved=kernel::resolve_shaft_thread(request);
            require(resolved.side==kernel::ThreadSurfaceRequest::Side::Internal&&
                std::abs(resolved.root_radius-4.25)<1.e-8&&resolved.nominal_radius==5.,"Wrong internal thread radii");
            bool rejected=false;
            try {auto invalid=request;invalid.nominal_radius=4.25;kernel::resolve_shaft_thread(invalid);}
            catch(const std::runtime_error&){rejected=true;}
            require(rejected,"Nominal diameter equal to the bore was accepted");
            sleeve.history.push_back(thread);
            const auto result=kernel.evaluate_history(sleeve.kernel_operations());
            require(result.back().calculation_errors.empty()&&result.back().volume<plain.back().volume-1.e-5&&
                result.back().volume>plain.back().volume-std::acos(-1.)*(25.-4.25*4.25)*10.,
                "Standalone modeled internal thread did not cut the bore");
        }
        for(double diameter:{8.,8.5}) {
            auto plain=document::PartDocument::create_default();plain.history.push_back(test::rectangular_feature(plain,{25,25,20}));
            auto hole=document::PartDocument::create_thread_container();hole.thread.enabled=false;hole.thread.nominal_diameter=diameter;
            hole.thread.profile_diameter=3.;hole.thread.bore_length=10;hole.thread.chamfer_enabled=false;hole.hole.drill_point_enabled=false;hole.placement.z=-10;
            plain.history.push_back(hole);const auto result=kernel.evaluate_history(plain.kernel_operations());
            require(result.back().calculation_errors.empty(),"Plain custom-diameter opening failed");
            require(std::abs(result.back().volume-(25*25*20-std::acos(-1.)*diameter*diameter/4*10))<1e-5,
                "Plain opening used thread predrill diameter instead of its authored diameter");
        }
        // A circular extrusion can have an indirect surface frame and a
        // reversed OCCT face while still being an external shaft.
        for (const bool reverse : {false,true}) {
            auto extruded=document::PartDocument::create_default();
            auto sketch=sketcher::Sketch::create_default();
            static_cast<void>(sketch.add_circle(0,0,5));
            auto cylinder=document::PartDocument::create_extrusion_container(sketch.id);
            cylinder.extrusion.length_forward=30;cylinder.extrusion.length_reverse=30;
            if (reverse) cylinder.extrusion.direction=document::ExtrusionDirection::Reverse;
            extruded.sketches.push_back(sketch);extruded.history.push_back(cylinder);
            const auto bodies=kernel.evaluate_history(extruded.kernel_operations());
            bool found=false;
            for (const auto& ref : bodies.back().mesh.original_references.triangle_references)
                if (ref.owner_id==cylinder.id && ref.surface &&
                    ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder) {
                    require(!ref.surface->reversed,"External circular extrusion was classified as an internal wall");
                    found=true;
                }
            require(found,"Circular extrusion did not persist its cylinder");
            // The same geometric cylinder used as a subtraction must stay
            // internal, independently of the extrusion direction.
            auto block=zima::test::rectangular_feature(extruded,{30,30,80});

            cylinder.combine_mode=document::CombineMode::Subtract;
            extruded.history={block,cylinder};
            const auto cut=kernel.evaluate_history(extruded.kernel_operations());
            bool inside=false;
            for (const auto& ref : cut.back().mesh.original_references.triangle_references)
                if (ref.owner_id==cylinder.id && ref.surface &&
                    ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder) {
                    require(ref.surface->reversed,"Circular cut was classified as an external shaft");
                    inside=true;
                }
            require(inside,"Circular cut did not persist its cylinder");

        }
        for (const bool threaded : {false,true}) {
            double forward_volume=0;
            for (const bool flipped : {false,true}) {
                auto opening_doc=document::PartDocument::create_default();
                auto base=zima::test::rectangular_feature(opening_doc,{40,40,40});
                auto opening=document::PartDocument::create_thread_container();
                opening.thread.enabled=threaded;
                opening.thread.bore_length=20;opening.thread.length_forward=15;
                opening.thread.chamfer_enabled=true;opening.hole.drill_point_enabled=true;
                opening.placement.z=flipped ? 20 : -20;
                opening.placement.rotation_x=flipped ? 180 : 0;
                opening_doc.history={base,opening};
                const auto bodies=kernel.evaluate_history(opening_doc.kernel_operations());
                const auto& body=bodies.back();
                require(body.volume>0 && body.volume<bodies.front().volume,
                    "Opening with drill point did not remove material");
                if (!flipped) forward_volume=body.volume;
                else require(std::abs(body.volume-forward_volume)<1e-5,
                    "Reversing the opening changed its bore/tip/chamfer volume");
                std::set<std::string> cones;
                bool bore=false;
                for (const auto& ref : body.mesh.original_references.triangle_references) {
                    if (ref.owner_id!=opening.id || !ref.surface) continue;
                    if (ref.surface->kind==kernel::SurfaceGeometry::Kind::Cone) cones.insert(ref.semantic_key);
                    if (ref.surface->kind==kernel::SurfaceGeometry::Kind::Cylinder &&
                        !ref.semantic_key.starts_with("thread:")) {
                        require(ref.surface->reversed,"Opening bore was offered as an external shaft");
                        bore=true;
                    }
                }
                require(bore && cones.size()>=2,"Opening lost its bore, drill point or entrance chamfer");
            }
        }
        auto doc=document::PartDocument::create_default();
        auto shaft=zima::test::circular_feature(doc,5,30);

        doc.history.push_back(shaft);doc.insert_history_entry(document::PartHistoryKind::Feature,shaft.id);
        const auto source=kernel.evaluate_history(doc.kernel_operations());
        const auto& references=source.back().mesh.original_references;
        const auto face=[&](const char* key) {
            for (const auto& ref : references.triangle_references)
                if (ref.owner_id==shaft.id && ref.semantic_key==test::profile_key(doc,shaft,key) && ref.surface) return ref;
            throw std::runtime_error("Cylinder did not persist its analytic face geometry");
        };
        auto feature=document::PartDocument::create_shaft_thread_container();
        feature.shaft_thread.cylinder=face("side");feature.shaft_thread.start=face("z_min");
        feature.shaft_thread.root_diameter=8.160;feature.shaft_thread.length=15;
        auto request=document::PartDocument::shaft_thread_request(feature,&references);
        const auto resolved=kernel::resolve_shaft_thread(request);
        require(std::abs(resolved.length-18)<1e-8 && resolved.runout_end==3 &&
            resolved.axis_direction.z>0.99,"Shaft extent/runout did not start at the selected plane");
        doc.history.push_back(feature);doc.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        auto result=kernel.evaluate_history(doc.kernel_operations());
        require(result.size()==2 && std::abs(result.back().volume-source.back().volume)<1e-6,
            "Cosmetic shaft thread changed solid material");
        const auto count=[&](const auto& mesh,const char* key) {
            return std::ranges::count_if(mesh.triangle_references,[&](const auto& ref) {
                return ref.owner_id==feature.id && ref.semantic_key==key;
            });
        };
        require(count(result.back().mesh,"thread:surface:root")>0 &&
            count(result.back().mesh,"thread:surface:runout:end")>0 &&
            count(result.back().mesh,"thread:surface:nominal")==0,
            "Shaft thread did not create the root sheet and runout or duplicated the outer cylinder");
        for(const auto& ref:result.back().mesh.original_references.triangle_references)if(ref.owner_id==feature.id) {
            require(!ref.surface&&ref.contour_surface,
                "Thread outlines lost analytic data or became placement supports");
            if(ref.semantic_key=="thread:surface:root")require(ref.contour_surface->kind==kernel::SurfaceGeometry::Kind::Cylinder,
                "Thread root outline is not an analytic cylinder");
        }
        for(const auto& [key,z]:std::vector<std::pair<std::string,double>>{
                {"thread:boundary:root:start",0},{"thread:boundary:root:end",15},
                {"thread:boundary:runout:end:end",18}}) {
            const auto& edges=result.back().mesh.original_references.edges;
            const auto rim=std::ranges::find_if(edges,[&](const auto& e){return e.reference.owner_id==feature.id&&e.reference.semantic_key==key;});
            require(rim!=edges.end()&&!rim->parameter_seam&&rim->points.size()>3,
                "Thread rim did not retain its distinct authored start/end identity");
            require(std::ranges::count_if(edges,[&](const auto& e){return e.reference==rim->reference;})==1,
                "A shared root/runout rim was offered twice");
            for(const auto& p:rim->points)require(std::abs(p.z-z)<1e-7,
                "Thread rim identity selected the opposite end or a seam");
        }
        require(std::ranges::none_of(result.back().mesh.original_references.edges,[&](const auto& e) {
            return e.reference.owner_id==feature.id&&e.parameter_seam;
        }),"A periodic thread seam was published as a reference edge");
        for (const auto& ref : result.back().mesh.triangle_references)
            if (ref.owner_id==feature.id)
                require(ref.is_thread_surface()==(ref.semantic_key=="thread:surface:root"),
                    "Runout was classified as the threaded cylinder");
        // Numeric edits are independent of the catalog designation.
        doc.history.back().shaft_thread.root_diameter=8.1;
        result=kernel.evaluate_history_incremental(doc.kernel_operations(),result);
        require(doc.history.back().shaft_thread.designation=="M10","Numeric diameter changed the catalog selection");
        const auto path=std::filesystem::temp_directory_path()/"zima-shaft-thread-contract.prtz";
        doc.save(path,result);
        std::vector<kernel::BodyResult> loaded_boundaries;
        auto loaded=document::PartDocument::load(path,&loaded_boundaries);
        std::filesystem::remove(path);
        require(loaded.history.back().shaft_thread==doc.history.back().shaft_thread &&
            !loaded_boundaries.empty(),"Shaft thread parameters did not round-trip");
        const auto loaded_request=document::PartDocument::shaft_thread_request(loaded.history.back(),
            &loaded_boundaries.back().mesh.original_references);
        require(kernel::resolve_shaft_thread(loaded_request).root_radius==4.05,
            "Reloaded preview requires missing analytic source data");
        loaded.history.back().shaft_thread.end_condition=document::EndCondition::ThroughAll;
        auto through=kernel.evaluate_history(loaded.kernel_operations());
        require(count(through.back().mesh,"thread:surface:runout:end")==0 &&
            count(through.back().mesh,"thread:surface:root")>0,"Through-all thread retained its exit runout");
        loaded.history.back().shaft_thread.end_condition=document::EndCondition::UpTo;
        loaded.history.back().shaft_thread.end=face("z_max");
        auto up_to=kernel.evaluate_history(loaded.kernel_operations());
        require(count(up_to.back().mesh,"thread:surface:runout:end")==0,"Up-to thread retained its exit runout");
        loaded.history.back().shaft_thread.end=face("side");
        const auto to_cylinder=kernel.evaluate_history(loaded.kernel_operations());
        require(count(to_cylinder.back().mesh,"thread:surface:runout:end")==0 &&
            count(to_cylinder.back().mesh,"thread:surface:root")>0,
            "Up-to cylinder did not reach its end without runout");
        loaded.history.back().shaft_thread.end_condition=document::EndCondition::Length;
        loaded.history.back().shaft_thread.start=face("z_max");
        const auto reverse=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(
            loaded.history.back(),&references));
        require(reverse.axis_direction.z<-0.99 && std::abs(reverse.origin.z-30)<1e-7,
            "Thread starting at the far shaft face did not reverse inward");
        {
            auto beveled=document::PartDocument::create_default();
            beveled.sketches=doc.sketches;beveled.history.push_back(shaft);
            auto chamfer=document::PartDocument::create_chamfer_container({{shaft.id,test::profile_key(doc,shaft,"circle:z_min"),{}}});
            chamfer.edge_treatment.primary_size=1;
            beveled.history.push_back(chamfer);
            const auto input=kernel.evaluate_history(beveled.kernel_operations());
            const auto& geometry=input.back().mesh.original_references;
            std::optional<kernel::FaceReference> cone;
            for (const auto& ref : geometry.triangle_references)
                if (ref.owner_id==chamfer.id && ref.surface && ref.surface->kind==kernel::SurfaceGeometry::Kind::Cone)
                    cone=ref;
            require(cone.has_value(),"Chamfer did not persist its analytic cone reference");
            auto cut_thread=feature;cut_thread.shaft_thread.chamfer=cone;
            const auto analytic=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(cut_thread,&geometry));
            require(analytic.start_offset>0.07 && analytic.start_offset<0.09 &&
                std::abs(analytic.start_offset+analytic.length-analytic.runout_end-15)<1e-7,
                "Chamfer shifted the length datum or left the root surface in air");
            beveled.history.push_back(cut_thread);
            const auto output=kernel.evaluate_history(beveled.kernel_operations());
            require(std::abs(output.back().volume-input.back().volume)<1e-6 &&
                count(output.back().mesh,"thread:surface:root")>0,"Chamfer-clipped thread changed the material or disappeared");
            document::DocumentSession remembered(beveled,output);
            auto missing_chamfer=remembered.document();
            missing_chamfer.history.erase(missing_chamfer.history.begin()+1);
            const auto retained=kernel.evaluate_history(missing_chamfer.kernel_operations());
            require(count(retained.back().mesh,"thread:surface:root")>0 &&
                missing_chamfer.history.back().shaft_thread.chamfer->surface,
                "Missing entrance chamfer erased the thread instead of retaining its reference data");
        }
        for (const bool reversed : {false,true}) {
            auto beveled=document::PartDocument::create_default();
            beveled.sketches=doc.sketches;beveled.history.push_back(shaft);
            auto chamfer=document::PartDocument::create_chamfer_container(
                {{shaft.id,test::profile_key(doc,shaft,reversed ? "circle:z_min" : "circle:z_max"),{}}});
            chamfer.edge_treatment.primary_size=1;
            beveled.history.push_back(chamfer);
            const auto input=kernel.evaluate_history(beveled.kernel_operations());
            auto ending=feature;
            ending.shaft_thread.start=face(reversed ? "z_max" : "z_min");
            ending.shaft_thread.end_condition=document::EndCondition::UpTo;
            for (const auto& ref : input.back().mesh.original_references.triangle_references)
                if (ref.owner_id==chamfer.id && ref.surface && ref.surface->kind==kernel::SurfaceGeometry::Kind::Cone)
                    ending.shaft_thread.end=ref;
            const auto resolved_end=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(
                ending,&input.back().mesh.original_references));
            require(std::abs(resolved_end.start_offset+resolved_end.length-29.92)<1e-6 &&
                resolved_end.runout_end==0,"Up-to end chamfer did not intersect the root cylinder");
            beveled.history.push_back(ending);
            const auto output=kernel.evaluate_history(beveled.kernel_operations());
            require(count(output.back().mesh,"thread:surface:runout:end")==0 &&
                count(output.back().mesh,"thread:surface:root")>0 &&
                std::abs(output.back().volume-input.back().volume)<1e-6,
                "Up-to chamfer changed material, retained runout or lost the thread");
            auto untrimmed=beveled;
            auto& untrimmed_parameters=untrimmed.history.back().shaft_thread;
            untrimmed_parameters.end_condition=document::EndCondition::Length;
            untrimmed_parameters.end.reset();untrimmed_parameters.chamfer.reset();
            auto entrance=document::PartDocument::create_chamfer_container(
                {{shaft.id,test::profile_key(doc,shaft,reversed ? "circle:z_max" : "circle:z_min"),{}}});
            entrance.edge_treatment.primary_size=1;
            untrimmed.history.insert(untrimmed.history.end()-1,std::move(entrance));
            const auto untrimmed_output=kernel.evaluate_history(untrimmed.kernel_operations());
            double first=1e30,last=-1e30;
            const auto& untrimmed_mesh=untrimmed_output.back().mesh;
            for(std::size_t i=0;i<untrimmed_mesh.triangle_references.size();++i) {
                const auto& ref=untrimmed_mesh.triangle_references[i];
                if(ref.owner_id!=feature.id||ref.semantic_key!="thread:surface:root")continue;
                for(std::size_t j=0;j<3;++j) {
                    const auto z=untrimmed_mesh.vertices.at(untrimmed_mesh.triangles.at(i*3+j)).z;
                    const double station=reversed?30-z:z;
                    first=std::min(first,station);last=std::max(last,station);
                }
            }
            require(std::abs(first)<1e-7&&std::abs(last-15)<1e-7,
                "Unselected chamfer shifted a thread starting at either end");
            beveled.history.back().shaft_thread.root_diameter=7;
            const auto shallow=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(
                beveled.history.back(),&input.back().mesh.original_references));
            require(std::abs(shallow.length-30)<1e-6 && shallow.runout_end==0,
                "Shallow end chamfer did not retain the root inside material up to the end face");
            const auto shallow_output=kernel.evaluate_history(beveled.kernel_operations());
            require(count(shallow_output.back().mesh,"thread:surface:root")>0 &&
                std::abs(shallow_output.back().volume-input.back().volume)<1e-6,
                "Shallow chamfer lost the thread or changed material");
            zima::test::circular_radius(beveled,beveled.history.front())=3;
            beveled.history.back().shaft_thread.root_diameter=8.16;
            const auto outside=kernel.evaluate_history(beveled.kernel_operations());
            require(count(outside.back().mesh,"thread:surface:root")>0 &&
                count(outside.back().mesh,"thread:surface:runout:end")==0 &&
                std::abs(outside.back().volume-outside[outside.size()-2].volume)<1e-6,
                "Shrinking shaft erased an Up-to chamfer thread outside material");
            document::DocumentSession remembered(beveled,outside);
            auto missing_end=remembered.document();
            missing_end.history.erase(missing_end.history.begin()+1);
            const auto retained_end=kernel.evaluate_history(missing_end.kernel_operations());
            require(count(retained_end.back().mesh,"thread:surface:root")>0 &&
                count(retained_end.back().mesh,"thread:surface:runout:end")==0,
                "Missing Up-to target erased the thread or restored its runout");
        }
        for (const double radius : {3.0,doc.history.back().shaft_thread.root_diameter*0.5}) {
            auto smaller=doc;
            zima::test::circular_radius(smaller,smaller.history.front())=radius;
            const auto output=kernel.evaluate_history(smaller.kernel_operations());
            require(count(output.back().mesh,"thread:surface:root")>0 &&
                count(output.back().mesh,"thread:surface:runout:end")>0 &&
                std::abs(output.back().volume-output.front().volume)<1e-6 &&
                smaller.history.back().shaft_thread.root_diameter==doc.history.back().shaft_thread.root_diameter,
                "Shrinking shaft erased, resized or invalidated the independent thread");
        }
        {
            auto moved=doc;
            moved.history.front().placement.rotation_y=35;
            moved.history.front().placement.absolute_rotation_y=35;
            moved.history.front().placement.x=12;
            moved.history.front().extrusion.length_forward=45;
            moved.history.back().shaft_thread.end_condition=document::EndCondition::ThroughAll;
            moved.resolve_constructions();
            const auto rebuilt=kernel.evaluate_history(moved.kernel_operations());
            const auto resolved_moved=kernel::resolve_shaft_thread(document::PartDocument::shaft_thread_request(
                moved.history.back(),&rebuilt.back().mesh.original_references));
            require(std::abs(resolved_moved.length-45)<1e-7 &&
                resolved_moved.axis_direction.x>0.5 && std::abs(resolved_moved.origin.x-12)<1e-7,
                "Regenerated shaft thread did not follow its source placement and length");
        }
        {
            document::DocumentSession session(doc,kernel.evaluate_history(doc.kernel_operations()));
            auto resized=session.document();
            zima::test::circular_radius(resized,resized.history.front())=4.5;
            resized.history.front().placement.x=12;
            resized.resolve_constructions();
            session.commit(resized,kernel.evaluate_history(resized.kernel_operations()));
            auto detached=session.document();
            require(detached.history.back().shaft_thread.cylinder.surface &&
                std::abs(detached.history.back().shaft_thread.cylinder.surface->radius-4.5)<1e-8 &&
                std::abs(detached.history.back().shaft_thread.cylinder.surface->origin.x-12)<1e-8,
                "Successful regeneration did not retain the latest reference geometry");
            detached.history.erase(detached.history.begin());
            std::erase_if(detached.history_order,[&](const auto& entry) { return entry.id==shaft.id; });
            detached.history_cursor=detached.history_order.size();
            auto orphan=kernel.evaluate_history(detached.kernel_operations());
            require(count(orphan.back().mesh,"thread:surface:root")>0 && orphan.back().volume==0,
                "Deleting the last source solid erased its retained thread");
            const auto retained_path=std::filesystem::temp_directory_path()/"zima-shaft-fallback.prtz";
            detached.save(retained_path,orphan);
            auto reopened=document::PartDocument::load(retained_path);
            std::filesystem::remove(retained_path);
            const auto restored=kernel.evaluate_history(reopened.kernel_operations());
            require(count(restored.back().mesh,"thread:surface:root")>0 &&
                reopened.history.back().shaft_thread.cylinder.surface &&
                std::abs(reopened.history.back().shaft_thread.cylinder.surface->radius-4.5)<1e-8,
                "Missing-reference fallback did not survive save, reopen and regeneration");
        }
        loaded.history.back().shaft_thread.length=40;
        bool rejected=false;
        try { static_cast<void>(kernel.evaluate_history(loaded.kernel_operations())); }
        catch (const std::exception&) { rejected=true; }
        require(rejected,"Overlong shaft thread was accepted");
        std::cout<<"Shaft thread contracts passed\n";
        return 0;
    } catch (const std::exception& error) { std::cerr<<error.what()<<'\n';return 1; }
}
