#include "assembly_annotation_scene.hpp"
#include "assembly_activation_scene.hpp"
#include <QApplication>
#include <QTemporaryDir>
#include <iostream>
#include <zima/workspace/sketch_operations.hpp>
#include <zima/kernel/edge_midpoint_reference.hpp>
#include <zima/document/viewer_packet_json.hpp>

using namespace zima;
namespace {
void require(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
void verify_activation_profile_visibility() {
    auto doc=document::PartDocument::create_default();
    auto sketch=sketcher::Sketch::create_default();
    auto owner=document::PartDocument::create_feature_container(sketch.id);
    owner.feature.type=document::FeatureType::Modeling;
    owner.feature.sides[0].operation=document::FeatureSideOperation::Extrusion;
    sketch.owner_container_id=owner.id;doc.history={owner};doc.sketches={sketch};
    require(!app::activation_has_idle_sketch(doc),"Material profile unnecessarily replaces the presented source");
    doc.history.front().feature.type=document::FeatureType::Sketch;
    require(app::activation_has_idle_sketch(doc),"Feature Sketch lost its active annotation initialization");
    doc.history.front().feature_kind=document::FeatureKind::Sketch;
    require(app::activation_has_idle_sketch(doc),"Native Sketch lost its active annotation initialization");
    doc.history.front().suppressed=true;
    require(!app::activation_has_idle_sketch(doc),"Suppressed Sketch incorrectly requires an annotation");
}
#include "part_annotation_extraction_contract.inc"
#include "assembly_descendant_annotation_tests.inc"
#include "assembly_reference_publication_tests.inc"
void verify_authored_annotation_frames() {
    QTemporaryDir directory;require(directory.isValid(),"Annotation frame fixture directory unavailable");
    viewer::MeshView view;
    std::size_t cases{};
    for(bool valid:{false,true})for(double angle:{0.,17.,90.,173.}) {
        auto doc=assembly::AssemblyDocument::create_default();
        auto point=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Point);
        point.origin={13,-7,4};point.rotation={angle,angle/2.,-angle};point.reference_valid=valid;
        auto axis=assembly::AssemblyDocument::create_construction(document::ConstructionKind::Axis);
        axis.origin={25,6,-3};axis.rotation=point.rotation;axis.direction={0,0,1};axis.reference_valid=valid;
        doc.constructions={point,axis};doc.synchronize_history();
        const auto file=std::filesystem::path(directory.path().toStdString())/"frames.asmz";
        doc.save(file);doc=assembly::AssemblyDocument::load(file);
        const auto check=[&] {
            auto base=doc;base.constructions.clear();base.synchronize_history();
            view.set_mesh(base.build_scene());
            const auto revision=view.base_mesh_revision(),references=view.reference_mesh_build_count();
            require(view.set_scene_annotation_mesh(doc.construction_viewer_mesh()),"Authored frame layer rejected");
            require(view.mesh().annotation_frames==doc.build_scene().annotation_frames,
                "Layered authored frames differ from native full scene after reopen/edit");
            require(view.base_mesh_revision()==revision&&view.reference_mesh_build_count()==references,
                "Authored frame layer rebuilt material or references");
        };
        check();doc.constructions.front().origin.x+=9;doc.constructions.back().rotation.z+=11;check();
        doc.constructions.erase(doc.constructions.begin());doc.synchronize_history();check();++cases;
    }
    std::cout<<"Authored annotation frames: "<<cases<<" valid/unresolved rotated save/reopen, edit and removal cases passed\n";
}
void verify_retained_feature_sketch_material() {
    kernel::BodyResult material;
    material.kernel_shape="immutable native solid fixture";
    material.mesh.vertices={{0,0,0},{10,0,0},{0,10,0}};
    material.mesh.triangles={0,1,2};material.mesh.triangle_references={{"import","face"}};
    material.kernel_faces={kernel::BodyResult::KernelBinding<kernel::FaceReference>{"native address",{"import","face"}}};
    const kernel::BodySnapshot source{material};
    auto annotation=material;annotation.source_fingerprint="appended Feature Sketch";
    annotation.mesh.edges.push_back({{{0,0,0},{3,4,0}},{"sketch","segment"}});
    require(app::retained_annotation_material(source,kernel::BodySnapshot{annotation}),
        "A reference-only boundary lost its immutable material proof");
    annotation.kernel_faces=std::vector(annotation.kernel_faces.begin(),annotation.kernel_faces.end());
    require(app::retained_annotation_material(source,kernel::BodySnapshot{annotation}),
        "Identical native bindings copied by history publication lost material proof");
    const auto rejects=[&](auto edit) {
        auto changed=annotation;edit(changed);
        require(!app::retained_annotation_material(source,kernel::BodySnapshot{changed}),
            "Changed calculated material reused an annotation layer");
    };
    rejects([](auto& b){b.kernel_shape="recalculated solid";});
    rejects([](auto& b){b.kernel_shape=kernel::KernelShapeArchive{b.kernel_shape.get()};});
    rejects([](auto& b){b.kernel_placements.push_back({{1,0,0},{}});});
    rejects([](auto& b){b.mesh.vertices[0].x+=.001;});
    rejects([](auto& b){std::swap(b.mesh.triangles[0],b.mesh.triangles[1]);});
    rejects([](auto& b){b.mesh.triangle_references[0].semantic_key="other";});
    rejects([](auto& b){b.calculation_errors["import"]="unresolved";});
    rejects([](auto& b){auto bindings=b.kernel_faces.get();bindings.front().locator="other native address";b.kernel_faces=std::move(bindings);});
    rejects([](auto& b){auto bindings=b.kernel_faces.get();bindings.front().reference.surface=std::make_shared<kernel::SurfaceGeometry>();b.kernel_faces=std::move(bindings);});
    auto sketch=document::PartDocument::create_feature_container("sketch");
    sketch.feature.type=document::FeatureType::Sketch;
    require(app::part_sketch_annotation(sketch),"Feature Sketch missing from Part annotation scope");
    sketch.feature.type=document::FeatureType::Modeling;
    require(!app::part_sketch_annotation(sketch),"Material Feature entered Part annotation scope");
}
}
int main(int argc,char** argv) {
    QApplication application(argc,argv);
    try {
        verify_authored_annotation_frames();
        verify_part_annotation_extraction_matrix();
        verify_activation_profile_visibility();
        verify_descendant_annotations();
        qputenv("ZIMA_SERIAL_ASSEMBLY_REFERENCE_PREPARATION","1");
        verify_reference_publication_reuse();
        qunsetenv("ZIMA_SERIAL_ASSEMBLY_REFERENCE_PREPARATION");
        qputenv("ZIMA_FORCE_ASSEMBLY_REFERENCE_THREADS","1");
        verify_reference_publication_reuse();
        qunsetenv("ZIMA_FORCE_ASSEMBLY_REFERENCE_THREADS");
        verify_retained_feature_sketch_material();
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
        for(const auto type:{document::FeatureType::Point,document::FeatureType::Sketch}) {
            auto profile=sketcher::Sketch::create_default();
            if(type==document::FeatureType::Sketch)static_cast<void>(profile.add_rectangle(-7,-3,11,5));
            auto point=document::PartDocument::create_feature_container(profile.id);
            point.feature.type=type;point.origin_point_visible=true;profile.owner_container_id=point.id;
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
