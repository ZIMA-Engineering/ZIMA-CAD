#include "assembly_annotation_scene.hpp"
#include "assembly_activation_scene.hpp"
#include <QApplication>
#include <iostream>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/document/viewer_packet_json.hpp>

using namespace zima;
namespace {
void require(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
#include "assembly_descendant_annotation_tests.inc"
#include "assembly_reference_publication_tests.inc"
}
int main(int argc,char** argv) {
    QApplication application(argc,argv);
    try {
        verify_descendant_annotations();
        verify_reference_publication_reuse();
        workspace::Workspace live;
        auto document=assembly::AssemblyDocument::create_default();
        kernel::BodyResult body;
        body.mesh.vertices={{0,0,0},{10,0,0},{0,10,0}};body.mesh.triangles={0,1,2};
        auto plane=std::make_shared<kernel::SurfaceGeometry>();
        body.mesh.triangle_references={{"part-feature","face",{},plane}};
        body.mesh.original_references.vertices=body.mesh.vertices;
        body.mesh.original_references.triangles=body.mesh.triangles;
        body.mesh.original_references.triangle_references=body.mesh.triangle_references;
        auto component=assembly::AssemblyDocument::create_part_occurrence("source","source-part","source.prtz",body);
        component.placement.x=25;component.placement.rotation_y=45;
        document.components.push_back(component);document.synchronize_history();
        const auto id=document.document_id;live.add_assembly(document);
        auto* state=live.open_assembly(id);
        viewer::MeshView view;
        view.set_mesh(document.build_scene());
        view.setProperty("assemblyReferenceSceneDocument",QString::fromStdString(id));
        view.setProperty("assemblyReferenceSceneGeneration",QVariant::fromValue<qulonglong>(state->session.data_generation()));
        view.setProperty("assemblyReferenceScenePublication",QVariant::fromValue<qulonglong>(view.base_mesh_revision()));
        static_cast<void>(app::prepared_assembly_reference_geometry(live,view,id));
        app::mark_assembly_annotation_material(live,view);
        require(app::current_assembly_annotation_material(live,view),"Fresh material stamp rejected");
        require(view.set_scene_annotation_mesh({})&&app::prepare_assembly_annotation_references(live,view),"Initial annotation layer rejected");
        require(view.property("assemblyAnnotationReferenceMoveCount").toULongLong()==1,"Exclusive reference packet was copied");
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_segment(0,0,10,0));
        auto owner=document::PartDocument::create_sketch_container();sketch.owner_container_id=owner.id;
        auto next=state->session.document();next.insert_sketch(sketch,owner);next.resolve_constructions();state->session.commit(next);
        require(app::current_assembly_annotation_material(live,view),"Local Sketch invalidated unchanged component material");
        require(view.set_scene_annotation_mesh(next.construction_viewer_mesh()),"Sketch Origin packet rejected");
        using Snapshot=std::shared_ptr<const app::AssemblyReferenceSnapshot>;
        auto reader=view.property("preparedAssemblyReferences").value<Snapshot>();
        const auto old_count=reader->prepared->geometry.points.size();
        require(app::prepare_assembly_annotation_references(live,view),"Shared-reader reference preparation failed");
        require(view.property("assemblyAnnotationReferenceCopyCount").toULongLong()==1,"Retained reader did not force a copy");
        require(reader->prepared->geometry.points.size()==old_count,"Retained reader was mutated");
        const auto current=view.property("preparedAssemblyReferences").value<Snapshot>();
        require(current->prepared!=reader->prepared&&current->prepared->nested==reader->prepared->nested,
            "Reference copy failed to isolate root geometry and share immutable nested data");
        const auto expected=assembly::scene_reference_geometry(next,view.mesh().original_references);
        require(current->prepared->geometry.vertices==expected.vertices&&current->prepared->geometry.triangles==expected.triangles&&
            current->prepared->geometry.triangle_references==expected.triangle_references,"Reference identity/coordinates changed");
        for(std::size_t i=0;i<expected.triangle_references.size();++i) {
            const auto& a=current->prepared->geometry.triangle_references[i].surface;
            const auto& b=expected.triangle_references[i].surface;
            require(bool(a)==bool(b)&&(!a||*a==*b),"Exact rotated native support changed");
        }
        for(const auto kind:{document::ConstructionKind::Point,document::ConstructionKind::Axis,document::ConstructionKind::Curve3D}) {
            auto changed=state->session.document();auto object=assembly::AssemblyDocument::create_construction(kind);
            if(kind==document::ConstructionKind::Curve3D) {
                object.curve_points={document::create_owned_point(object.id),document::create_owned_point(object.id)};
                object.curve_points[1].origin={17,23,31};
            }
            changed.constructions.push_back(object);changed.synchronize_history();changed.resolve_constructions();state->session.commit(changed);
            require(app::current_assembly_annotation_material(live,view),"Local construction invalidated unchanged component material");
            require(view.set_scene_annotation_mesh(changed.construction_viewer_mesh())&&app::prepare_assembly_annotation_references(live,view),
                "Local construction annotation/reference publication failed");
            const auto native=assembly::scene_reference_geometry(changed,view.mesh().original_references);
            const auto prepared=view.property("preparedAssemblyReferences").value<Snapshot>();
            require(prepared->prepared->geometry.points.size()==native.points.size()&&prepared->prepared->geometry.axes.size()==native.axes.size()&&
                prepared->prepared->geometry.edges.size()==native.edges.size(),"Construction reference suffix lost native geometry");
        }
        {
            auto profile=sketcher::Sketch::create_default();
            auto point=document::PartDocument::create_feature_container(profile.id);
            point.feature.type=document::FeatureType::Point;point.origin_point_visible=true;profile.owner_container_id=point.id;
            point.combine_mode=document::CombineMode::Subtract;
            auto changed=state->session.document();changed.cuts.push_back({point,{}});changed.sketches.push_back(profile);changed.synchronize_history();
            state->session.commit(changed);
            const auto check_point=[&] {
                const auto& current=state->session.document();
                require(app::current_assembly_annotation_material(live,view),"Point Feature invalidated unchanged Assembly material");
                require(view.set_scene_annotation_mesh(current.construction_viewer_mesh())&&app::prepare_assembly_annotation_references(live,view),
                    "Point Feature failed annotation/reference publication");
                const auto prepared=view.property("preparedAssemblyReferences").value<Snapshot>();
                const auto native=assembly::scene_reference_geometry(current,current.build_scene().original_references);
                auto actual=prepared->prepared->geometry;
                std::erase_if(actual.points,[](const auto& p){return p.reference.semantic_key.starts_with(kernel::edge_midpoint_prefix);});
                same_references(actual,native);
            };
            check_point();require(state->session.undo(),"Point Feature Undo failed");check_point();
            require(state->session.redo(),"Point Feature Redo failed");check_point();
        }
        const auto unchanged=state->session.document();
        const auto rejects=[&](auto change) {
            auto changed=unchanged;change(changed);state->session.commit(changed);
            require(!app::current_assembly_annotation_material(live,view),"Changed material input reused a stale scene");
            require(!app::prepare_assembly_annotation_references(live,view),"Changed material input reused stale exact references");
            state->session.commit(unchanged);
            require(app::current_assembly_annotation_material(live,view),"Restored identical inputs were rejected");
        };
        rejects([](auto& d){d.components.front().placement.x+=1;});
        rejects([](auto& d){d.components.front().placement.rotation_z+=30;});
        rejects([](auto& d){d.components.front().visible=false;});
        rejects([](auto& d){d.components.front().suppressed=true;});
        rejects([](auto& d){d.components.front().source_missing=true;});
        rejects([&](auto& d){d.components.front().calculated_source=body;});
        rejects([](auto& d){d.history_cursor=0;});
        rejects([](auto& d){d.cuts.back().definition.feature.type=document::FeatureType::Modeling;});
        rejects([](auto& d){d.constructions.push_back(assembly::AssemblyDocument::create_construction(document::ConstructionKind::Plane));d.synchronize_history();});
        const auto identity=state->runtime_identity;state->runtime_identity=std::make_shared<const int>(0);
        require(!app::current_assembly_annotation_material(live,view),"Reopened document identity reused a stale scene");
        state->runtime_identity=identity;
        view.set_mesh(state->session.document().build_scene());
        require(!app::current_assembly_annotation_material(live,view),"Replacement publication reused an old prefix");
        std::cout<<"Assembly annotation cache: exclusive transfer, retained reader, exact rotated surfaces and source/placement/visibility/history/publication invalidation passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
