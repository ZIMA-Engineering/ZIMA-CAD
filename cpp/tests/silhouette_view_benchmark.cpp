#include "profile_request_fixture.hpp"
#include <zima/assembly/assembly_document.hpp>
#include <zima/kernel/occt_kernel.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/shading.hpp>
#include <zima/viewer/silhouette.hpp>
#include <zima/document/part_document.hpp>
#include <QApplication>
#include <QCryptographicHash>
#include <QMouseEvent>
#include <QQuaternion>
#include <QVariantAnimation>
#include <QEventLoop>
#include <QTimer>
#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <random>
#include <numbers>
#include <tuple>
#include <zima/document/viewer_packet_json.hpp>
#include <nlohmann/json.hpp>

namespace {
void require(bool ok,const char* message) { if(!ok)throw std::runtime_error(message); }
#include "silhouette_bounds_tests.inc"
void end_plane_probe() {
    using namespace zima;
    const auto packet=[](const kernel::ViewerMesh& mesh) {
        kernel::BodyResult body;body.mesh=mesh;
        return document::serialize_body_result(body,false).dump();
    };
    for(const int count:{0,1,64,256}) {
        kernel::ViewerMesh mesh;
        for(int i=0;i<count;++i) {
            const auto path="assembly/occurrence-"+std::to_string(i);
            auto& refs=mesh.original_references;
            const auto base=static_cast<std::uint32_t>(refs.vertices.size());
            const double x=i*20.;
            refs.vertices.insert(refs.vertices.end(),{{x,0,0},{x+10,0,0},{x+10,10,0},{x,10,0}});
            refs.triangles.insert(refs.triangles.end(),{base,base+1,base+2,base,base+2,base+3});
            refs.triangle_references.insert(refs.triangle_references.end(),2,{"sweep","plane:end",path});
            for(int j=0;j<20;++j) {
                kernel::ViewerEdge edge;edge.reference={"sweep","edge-"+std::to_string(j),path};
                edge.points={{x,0,double(j)},{x+10,10,double(j)}};
                mesh.edges.push_back(std::move(edge));
            }
            if(i%2==0) {
                kernel::ViewerEdge edge;edge.reference={"sweep","plane:end",path};
                edge.points={{x,0,0},{x+10,0,0}};
                mesh.edges.push_back(std::move(edge));
            }
        }
        const auto original=packet(mesh);
        viewer::MeshView view;
        std::string expected;
        double total=0;
        for(int trial=0;trial<9;++trial) {
            auto input=mesh; // Copy cost excluded; measure the actual scene preparation.
            const auto begin=std::chrono::steady_clock::now();
            view.set_mesh(std::move(input),false);
            const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
            if(trial)total+=ms;
            const auto result=packet(view.mesh());
            if(!trial)expected=result;
            require(result==expected,"Repeated end-plane preparation changed the viewer packet");
            require(view.mesh().edges.size()==mesh.edges.size()+count/2,"End-plane border missing or duplicated");
            for(int i=0;i<count;++i) {
                const auto path="assembly/occurrence-"+std::to_string(i);
                const auto edge=std::ranges::find_if(view.mesh().edges,[&](const auto& e){return e.reference.owner_id=="sweep"&&e.reference.semantic_key=="plane:end"&&e.reference.instance_path==path;});
                require(edge!=view.mesh().edges.end(),"End plane lost occurrence identity");
                require(edge->points.size()==(i%2?5:2),"Existing end plane was replaced");
            }
            view.set_mesh({},false);
            require(view.mesh().edges.empty(),"Clearing scene retained end planes");
        }
        require(packet(mesh)==original,"End-plane preparation mutated its source");
        if(count>1) {
            auto changed=mesh;
            for(auto& p:changed.original_references.vertices)p.z+=3;
            view.set_mesh(std::move(changed),false);
            const auto edge=std::ranges::find_if(view.mesh().edges,[](const auto& e){
                return e.reference.semantic_key=="plane:end"&&e.reference.instance_path=="assembly/occurrence-1";
            });
            require(edge!=view.mesh().edges.end()&&std::ranges::all_of(edge->points,[](auto p){return p.z==3;}),
                "Changed source vertices retained a stale end-plane border");
            view.set_mesh(mesh,false);
            require(packet(view.mesh())==expected,"Restoring source did not restore the exact scene");
        }
        const auto hash=QCryptographicHash::hash(QByteArray::fromStdString(expected),QCryptographicHash::Sha256).toHex();
        std::cout<<"end_planes count="<<count<<" mean_ms="<<total/8<<" sha256="<<hash.constData()<<std::endl;
    }
}
QByteArray frame_hash(zima::viewer::MeshView& view) {
    const auto pixels=view.grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
    return QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char*>(pixels.constBits()),
        pixels.sizeInBytes()),QCryptographicHash::Sha256).toHex();
}
void connectivity_probe(QApplication& app) {
    using namespace zima;
    qputenv("ZIMA_CPP_VERIFY_GPU_UPLOAD","1");
    viewer::MeshView view;view.resize(800,600);view.show();app.processEvents();
    view.setProperty("forceFullSilhouetteAdjacency",true);
    viewer::MeshView rendered;rendered.resize(800,600);rendered.show();app.processEvents();
    // Wayland acknowledges the initial window size asynchronously. Let that
    // configure settle before comparing two otherwise identical framebuffers.
    QEventLoop exposed;QTimer::singleShot(200,&exposed,&QEventLoop::quit);exposed.exec();
    require(view.isValid(),"Connectivity verification requires desktop OpenGL");
    kernel::ViewerMesh base;
    base.vertices={{-5,-5,0},{5,-5,0},{5,5,0},{-5,5,1},{-5,-5,0}};
    base.triangles={0,1,2,4,2,3};
    base.triangle_references.insert(base.triangle_references.end(),2,{"body","face"});
    const auto upload=[&] {
        view.setProperty("forceMeshUpload",true);view.repaint();app.processEvents();
        return view.grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
    };
    const auto check=[&](const char* name,const kernel::ViewerMesh& mesh,int expected_reuse) {
        const auto reused=view.property("gpuAdjacencyReuseCount").toULongLong();
        const auto built=view.property("gpuAdjacencyBuildCount").toULongLong();
        const auto restored=view.property("gpuAdjacencyCachedRestoreCount").toULongLong();
        const auto prefix=view.property("gpuAdjacencyPrefixReuseCount").toULongLong();
        view.set_mesh(mesh,false);const auto cached=upload();
        if(expected_reuse==1||expected_reuse==2)require(view.property("gpuAdjacencyReuseCount").toULongLong()>reused,
            "Unchanged connectivity was not reused");
        if(expected_reuse==3)require(view.property("gpuAdjacencyPrefixReuseCount").toULongLong()>prefix,
            "Disconnected unchanged prefix adjacency was rebuilt");
        if(expected_reuse==0)require(view.property("gpuAdjacencyPrefixReuseCount").toULongLong()==prefix,
            "Changed prefix adjacency was incorrectly reused");
        if(expected_reuse==0)require(view.property("gpuAdjacencyBuildCount").toULongLong()>built,
            "Changed connectivity retained stale adjacency");
        if(expected_reuse==2)require(view.property("gpuAdjacencyCachedRestoreCount").toULongLong()>restored&&
                view.property("gpuAdjacencyBuildCount").toULongLong()==built,
            "Returning to exact previous connectivity rebuilt or restored the wrong scene");
        const auto digest=view.property("gpuMeshUploadDigest").toByteArray();
        require(!digest.isEmpty(),"Connectivity verification has no GPU digest");
        const auto camera=view.camera_state();
        view.setProperty("forceAdjacencyBuild",true);const auto fresh=upload();
        require(view.property("gpuMeshUploadDigest").toByteArray()==digest,
            "Cached adjacency differs from complete GPU calculation");
        require(cached.size()==fresh.size(),"Adjacency changed frame dimensions");
        int difference=0;
        for(qsizetype i=0;i<cached.sizeInBytes();++i)
            difference=std::max(difference,std::abs(int(cached.constBits()[i])-int(fresh.constBits()[i])));
        require(difference<=1,"Cached adjacency changed rendering");
        view.setProperty("forceAdjacencyBuild",false);
        const auto next=view.property("gpuAdjacencyReuseCount").toULongLong();upload();
        require(view.property("gpuAdjacencyReuseCount").toULongLong()>next,
            "Forced fresh upload could not subsequently reuse adjacency");
        require(view.property("gpuMeshUploadDigest").toByteArray()==digest&&view.camera_state()==camera,
            "Repeated adjacency changed GPU data or camera");
        // A separate View preserves the complete oracle's two-scene cache and
        // all its invalidation assertions above. Exercise the normal selective
        // path against that oracle for every geometry/identity/topology case.
        rendered.set_mesh(mesh,false);rendered.set_display_mode(view.display_mode());
        rendered.set_camera_state(camera);rendered.setProperty("forceMeshUpload",true);
        rendered.repaint();app.processEvents();
        const auto selective=rendered.grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
        require(rendered.property("gpuMeshUploadDigest").toByteArray()==digest,
            "Selective adjacency differs from the complete rendering inputs");
        require(rendered.property("gpuSilhouetteAdjacencyCandidateCount")==
                rendered.property("gpuSilhouetteFacetedCandidateCount"),
            "Selective adjacency retained unused smooth-face candidates");
        require(selective.size()==fresh.size(),"Selective adjacency changed frame dimensions");
        int selective_difference=0;
        for(qsizetype i=0;i<fresh.sizeInBytes();++i)
            selective_difference=std::max(selective_difference,
                std::abs(int(selective.constBits()[i])-int(fresh.constBits()[i])));
        if(selective_difference>1)std::cerr<<"Selective rendering case="<<name<<" difference="<<selective_difference<<std::endl;
        require(selective_difference<=1,"Selective adjacency changed rendering");
        const auto selective_reuses=rendered.property("gpuAdjacencyReuseCount").toULongLong();
        rendered.setProperty("forceMeshUpload",true);rendered.repaint();app.processEvents();
        require(rendered.property("gpuAdjacencyReuseCount").toULongLong()>selective_reuses&&
                rendered.property("gpuMeshUploadDigest").toByteArray()==digest,
            "Selective adjacency could not reuse identical actual inputs");
        std::cout<<"connectivity case="<<name<<" exact_gpu=1 maximum_channel_difference="<<difference
                 <<" selective_difference="<<selective_difference
                 <<" sha256="<<digest.constData()<<std::endl;
    };
    check("initial",base,0);
    auto changed=base;
    for(auto& p:changed.vertices){const auto x=p.x;p.x=-p.y+2;p.y=x+3;p.z+=4;}
    check("rigid-rotation-translation",changed,1);
    changed.vertices[3].z+=3;check("changed-normal",changed,1);
    for(auto& reference:changed.triangle_references)reference.instance_path="assembly/first";
    check("changed-occurrence",changed,1);
    changed.triangle_references[1].instance_path="assembly/second";
    check("distinct-occurrences",changed,1);
    changed.vertices[4].x+=.6e-7;check("rounded-class-split",changed,0);
    changed.vertices[4]=changed.vertices[0];check("rounded-class-merge",changed,2);
    kernel::ViewerEdge edge;edge.reference={"body","edge"};
    edge.points={changed.vertices[0],changed.vertices[2]};changed.edges.push_back(edge);
    check("topological-exclusion",changed,0);
    changed.edges.front().reference.owner_id="other";check("topological-owner",changed,0);
    changed.edges.front().overlay=true;check("topological-overlay",changed,0);
    changed.triangle_references[1].semantic_key="other-face";check("face-identity",changed,0);
    changed.triangle_references[1].owner_id.clear();check("invalid-face-reference",changed,0);
    changed.triangle_references=base.triangle_references;
    changed.triangles.insert(changed.triangles.end(),{0,1,2,0,1,2});
    changed.triangle_references.insert(changed.triangle_references.end(),2,base.triangle_references.front());
    check("nonmanifold",changed,0);
    changed.triangles.insert(changed.triangles.end(),{999,0,1,0,0,0});
    changed.triangle_references.insert(changed.triangle_references.end(),2,base.triangle_references.front());
    check("invalid-degenerate-triangles",changed,0);
    changed.triangle_references.resize(1);check("missing-face-references",changed,0);
    check("cleared",{},0);check("restored",base,0);
    const auto append_disconnected=[&](kernel::ViewerMesh mesh) {
        const auto offset=static_cast<std::uint32_t>(mesh.vertices.size());
        for(auto point:base.vertices){point.x+=20;mesh.vertices.push_back(point);}
        for(auto index:base.triangles)mesh.triangles.push_back(index+offset);
        // Sort before the existing face to exercise global candidate ordering.
        mesh.triangle_references.insert(mesh.triangle_references.end(),2,{"added","face"});
        return mesh;
    };
    for(const auto mode:{viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded,
            viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges}) {
        view.set_display_mode(mode);check("prefix-base",base,-1);
        auto appended=append_disconnected(base);check("prefix-disconnected",appended,3);
        check("prefix-base",base,-1);
        auto moved_prefix=base;for(auto& point:moved_prefix.vertices)point.z+=7;
        auto moved_append=append_disconnected(moved_prefix);
        moved_append.triangle_references[2].owner_id="moved-added";
        moved_append.triangle_references[3].owner_id="moved-added";
        check("prefix-new-coordinates",moved_append,3);
    }
    view.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
    check("prefix-base",base,-1);
    auto appended=append_disconnected(base);
    kernel::ViewerEdge exclusion;exclusion.reference={"body","new-topological-edge"};
    exclusion.points={base.vertices[0],base.vertices[2]};appended.edges.push_back(exclusion);
    check("prefix-new-topological-exclusion",appended,3);
    auto excluded_base=base;excluded_base.edges.push_back(exclusion);
    check("prefix-excluded-base",excluded_base,-1);
    check("prefix-removed-topological-exclusion",append_disconnected(base),3);
    check("prefix-base",base,-1);
    appended=append_disconnected(base);appended.triangle_references.back()=base.triangle_references.front();
    std::copy(base.triangles.begin()+3,base.triangles.end(),appended.triangles.end()-3);
    check("prefix-face-overlap",appended,0);
    check("prefix-base",base,-1);
    appended=append_disconnected(base);
    appended.triangle_references[2]=appended.triangle_references[3]=base.triangle_references.front();
    check("prefix-repeated-source",appended,3);
    auto rollback=base;rollback.edges.push_back(exclusion);
    check("prefix-remove-repeated-source",rollback,3);
    check("prefix-base",base,-1);
    appended=append_disconnected(base);
    appended.triangle_references[2]=appended.triangle_references[3]=base.triangle_references.front();
    // Sharing just one rounded vertex is conservatively rejected too; a
    // partially removed non-manifold group must never retain old incidence.
    appended.vertices[5]=base.vertices[0];appended.vertices[9]=base.vertices[0];
    check("prefix-repeated-shared-vertex",appended,0);
    rollback=base;rollback.edges.push_back(exclusion);
    check("prefix-remove-shared-vertex",rollback,0);
    check("prefix-base",base,-1);
    appended=append_disconnected(base);appended.vertices[4].x+=.6e-7;
    check("prefix-rounded-class-change",appended,0);
    check("prefix-base",base,-1);
    appended=append_disconnected(base);std::swap(appended.triangles[0],appended.triangles[1]);
    check("prefix-changed-triangle",appended,0);
    check("prefix-base",base,-1);
    require(view.retain_scene_on_replacement("prefix-insertion"),"Cannot retain prefix input");
    check("prefix-retained-input",append_disconnected(base),3);
    require(view.restore_retained_scene("prefix-insertion"),"Cannot restore prefix input");
    check("prefix-restored-input",base,1);
    // Interleaved repeated faces exercise exact key reuse beyond adjacent runs.
    // Long identities and delimiter/Unicode content retain ordinary equality.
    auto interleaved=base;
    for(auto point:base.vertices){point.x+=20;interleaved.vertices.push_back(point);}
    interleaved.triangles={0,1,2,5,6,7,4,2,3,9,7,8};
    const kernel::FaceReference first_face{std::string(1024,'a')+"/\xc4\x8d","face|first"};
    const kernel::FaceReference second_face{std::string(1024,'a')+"/\xd0\xb6","face|second"};
    interleaved.triangle_references={first_face,second_face,first_face,second_face};
    check("interleaved-long-face-keys",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==2,
        "Interleaved face identity lost or joined an adjacency pair");
    kernel::ViewerEdge long_owner_edge;
    long_owner_edge.reference={first_face.owner_id,"long-owner-edge"};
    long_owner_edge.points={interleaved.vertices[0],interleaved.vertices[2]};
    interleaved.edges={long_owner_edge};
    check("topology-long-owner-first",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==1,
        "Exact long owner did not exclude its own topological edge");
    interleaved.edges.front().reference.owner_id=second_face.owner_id;
    check("topology-long-owner-wrong-position",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==2,
        "Distinct long owner excluded another owner's candidate");
    interleaved.edges.front().points={interleaved.vertices[5],interleaved.vertices[7]};
    check("topology-long-owner-second",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==1,
        "Exact second long owner did not exclude its own candidate");
    auto reversed_edge=interleaved.edges.front();
    std::ranges::reverse(reversed_edge.points);interleaved.edges.push_back(std::move(reversed_edge));
    check("topology-long-owner-reversed-duplicate",interleaved,1);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==1,
        "Reversed duplicate changed exact topology exclusion");
    for(auto& topology:interleaved.edges)topology.reference.owner_id.clear();
    check("topology-empty-owner-distinction",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==2,
        "Empty topology owner matched an unrelated valid owner");
    interleaved.edges.clear();
    std::swap(interleaved.triangle_references[0],interleaved.triangle_references[1]);
    check("interleaved-changed-face-keys",interleaved,0);
    require(view.property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()==0,
        "Changed exact face identity reused an unrelated adjacency pair");
    // The two unreferenced facets meet at one ridge. From +Y exactly that
    // shared edge is a silhouette; a smooth native reference uses the other
    // path. Replacing only those references must rebuild classification.
    kernel::ViewerMesh folded;
    folded.vertices={{-1,0,0},{1,0,0},{0,1,1},{0,-1,1}};
    folded.triangles={0,1,2,1,0,3};folded.triangle_references.resize(2);
    view.set_mesh(folded);view.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
    // Fit establishes a model-space center in addition to camera_state().
    // Both independent Views must consume this same fixture transition.
    rendered.set_mesh(folded);
    auto ridge_camera=view.camera_state();const auto ridge_rotation=QQuaternion::fromAxisAndAngle(1,0,0,90);
    ridge_camera[0]=ridge_rotation.scalar();ridge_camera[1]=ridge_rotation.x();
    ridge_camera[2]=ridge_rotation.y();ridge_camera[3]=ridge_rotation.z();view.set_camera_state(ridge_camera);
    check("faceted-ridge",folded,0);
    require(view.property("gpuSilhouetteVertexCount").toULongLong()==2,"Faceted ridge lost its exact silhouette edge");
    for(auto& reference:folded.triangle_references)reference={"body","smooth-face"};
    check("faceted-to-native",folded,0);
    require(view.property("gpuSilhouetteFacetedCandidateCount").toULongLong()==0,"Native reference retained a faceted outline");
    folded.triangle_references.assign(2,{});check("native-to-faceted",folded,2);
    require(view.property("gpuSilhouetteVertexCount").toULongLong()==2,"Restored faceted ridge retained stale classification");
    auto mixed=folded;
    for(auto point:folded.vertices){point.x+=4;mixed.vertices.push_back(point);}
    for(auto index:folded.triangles)mixed.triangles.push_back(index+4);
    mixed.triangle_references.insert(mixed.triangle_references.end(),2,{"native","smooth-face","assembly/part"});
    for(const auto mode:{viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded,
            viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,viewer::DisplayMode::NoHiddenEdges}) {
        view.set_display_mode(mode);check("mixed-native-faceted",mixed,-1);
        auto excluded=mixed;
        kernel::ViewerEdge boundary;boundary.reference={"","boundary"};
        boundary.points={mixed.vertices[0],mixed.vertices[1]};excluded.edges.push_back(boundary);
        check("faceted-topological-exclusion",excluded,-1);
        excluded.edges.front().reference.owner_id="native";
        check("faceted-different-topology-owner",excluded,-1);
        excluded.edges.front().reference.owner_id.clear();excluded.edges.front().overlay=true;
        check("faceted-overlay-not-exclusion",excluded,-1);
    }
    qunsetenv("ZIMA_CPP_VERIFY_GPU_UPLOAD");
}
void exercise(QApplication& app,const std::string& name,const zima::kernel::ViewerMesh& mesh) {
    using namespace zima;
    QByteArray first_shading;
    for(int trial=0;trial<4;++trial) {
        const auto begin=std::chrono::steady_clock::now();
        const auto vertices=viewer::shaded_triangle_vertices(mesh);
        const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        const auto hash=QCryptographicHash::hash(QByteArrayView(reinterpret_cast<const char*>(vertices.data()),
            vertices.size()*sizeof(float)),QCryptographicHash::Sha256).toHex();
        if(trial==0)first_shading=hash;
        require(hash==first_shading,"Repeated shading changed the exact GPU vertex buffer");
        std::cout<<"shading case="<<name<<" trial="<<trial<<" ms="<<elapsed<<" sha256="<<hash.constData()<<std::endl;
    }
    viewer::MeshView view;view.resize(1200,800);view.show();app.processEvents();
    require(view.isValid(),"Benchmark requires desktop OpenGL");
    view.set_mesh(mesh);view.set_standard_view(viewer::StandardView::Isometric);
    for(auto* animation:view.findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
    view.repaint();app.processEvents();
    const auto original_camera=view.camera_state();
    const auto revision=view.base_mesh_revision();
    std::cout<<"case="<<name<<" triangles="<<mesh.triangles.size()/3<<" edges="<<mesh.edges.size()<<std::endl;
    const auto snapshot=[&](const std::string& state) {
        std::cout<<"frame case="<<name<<" state="<<state<<" sha256="<<frame_hash(view).constData()<<std::endl;
    };
    // Actual common-picker hover and confirmation, rather than a synthetic highlight flag.
    view.set_selection_contract({viewer::CandidateKind::Container});
    QPointF hit;std::optional<viewer::ViewerCandidate> candidate;
    for(int y=20;y<view.height()-20&&!candidate;y+=12)for(int x=20;x<view.width()-20;x+=12) {
        const auto offered=view.selection_candidates_at({double(x),double(y)});
        if(!offered.empty()){candidate=offered.front();hit={double(x),double(y)};break;}
    }
    require(candidate.has_value(),"Curved fixture has no selectable container");
    for(int state=0;state<3;++state) {
        if(state==1) {
            QMouseEvent move(QEvent::MouseMove,hit,view.mapToGlobal(hit),Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&move);
            require(view.hovered_candidate()==candidate,"Hover changed candidate identity");
        } else if(state==2) {
            QMouseEvent press(QEvent::MouseButtonPress,hit,view.mapToGlobal(hit),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&press);
            QMouseEvent release(QEvent::MouseButtonRelease,hit,view.mapToGlobal(hit),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(&view,&release);
            require(view.confirmed_candidate()==candidate,"Confirmation changed candidate identity");
        }
        for(const auto mode:{viewer::DisplayMode::Wire,viewer::DisplayMode::HiddenEdges,
                viewer::DisplayMode::NoHiddenEdges,viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded}) {
            view.set_display_mode(mode);
            for(int alpha:{255,120}) {
                view.set_body_surface_colors(QColor(185,194,204,alpha));
                const auto hash=frame_hash(view);
                std::vector<double> samples;
                for(int i=0;i<7;++i) {
                    const auto begin=std::chrono::steady_clock::now();view.grabFramebuffer();
                    samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
                }
                std::sort(samples.begin(),samples.end());
                require(frame_hash(view)==hash,"Unchanged frame is unstable");
                require(view.base_mesh_revision()==revision,"Highlight changed base geometry");
                std::cout<<"warm case="<<name<<" state="<<state<<" mode="<<int(mode)<<" alpha="<<alpha
                    <<" median_ms="<<samples[3]<<" max_ms="<<samples.back()<<" sha256="<<hash.constData()<<std::endl;
            }
        }
    }
    view.clear_selection();view.set_body_surface_colors(QColor(185,194,204));
    view.set_display_mode(viewer::DisplayMode::ShadedWithEdges);
    // A cached empty silhouette set must not prevent later nonempty views.
    for(const auto standard:{viewer::StandardView::Top,viewer::StandardView::Front,viewer::StandardView::Isometric}) {
        view.set_standard_view(standard);
        for(auto* animation:view.findChildren<QVariantAnimation*>())animation->setCurrentTime(animation->duration());
        snapshot("orientation-"+std::to_string(int(standard)));
    }
    view.set_camera_state(original_camera);
    auto camera=original_camera;camera[5]+=31;camera[6]-=23;view.set_camera_state(camera);snapshot("pan");
    camera[4]*=1.3F;view.set_camera_state(camera);snapshot("zoom");
    auto q=QQuaternion::fromAxisAndAngle(0,1,0,.00001F)*QQuaternion(camera[0],camera[1],camera[2],camera[3]);
    camera[0]=q.scalar();camera[1]=q.x();camera[2]=q.y();camera[3]=q.z();
    view.set_camera_state(camera);snapshot("tiny-rotation");
    view.set_projection_mode(viewer::ProjectionMode::Perspective);snapshot("perspective");
    view.set_projection_mode(viewer::ProjectionMode::Orthographic);view.set_camera_state(original_camera);
    // Same topology/array sizes, different vertex positions and normals.
    auto changed=mesh;
    for(auto& p:changed.vertices){p.x+=.13*p.z;p.z*=.83;}
    for(auto& edge:changed.edges)for(auto& p:edge.points){p.x+=.13*p.z;p.z*=.83;}
    view.set_mesh(changed,false);snapshot("changed-mesh");
    view.set_mesh({},false);snapshot("empty-mesh");
    view.set_mesh(mesh,false);snapshot("restored-mesh");
}
}
int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        std::cout<<std::fixed<<std::setprecision(3);
        if(argc==2&&std::string_view(argv[1])=="--normal-bounds") {silhouette_bounds_probe();return 0;}
        if(argc==2&&std::string_view(argv[1])=="--end-planes") {end_plane_probe();return 0;}
        connectivity_probe(app);
        if(argc==2&&std::string_view(argv[1])=="--connectivity")return 0;
        zima::kernel::OcctKernel kernel;
        for(bool sphere:{false,true}) {
            const auto body=kernel.evaluate_history({{"curved",sphere?
                zima::kernel::PrimitiveRequest(static_cast<zima::kernel::RevolutionRequest>(zima::test::SphericalRevolution{5})):
                zima::kernel::PrimitiveRequest(static_cast<zima::kernel::ExtrusionRequest>(zima::test::CircularExtrusion{5,12}))}}).back();
            for(int count:{64,256}) {
                auto assembly=zima::assembly::AssemblyDocument::create_default();assembly.document_id="silhouette-assembly";
                for(int i=0;i<count;++i) {
                    auto item=zima::assembly::AssemblyDocument::create_part_occurrence("Curved","source",{},body);
                    item.occurrence_id="occ-"+std::to_string(i);item.placement.x=(i%16)*14.;item.placement.y=(i/16)*14.;
                    assembly.components.push_back(std::move(item));
                }
                exercise(app,std::string(sphere?"sphere-":"cylinder-")+std::to_string(count),assembly.build_scene());
            }
        }
        {
            // Non-manifold adjacency must remain excluded, even with more
            // than three incidents. Invalid triangles must not create records.
            auto mesh=kernel.evaluate_history({{"nonmanifold",
                static_cast<zima::kernel::ExtrusionRequest>(zima::test::CircularExtrusion{5,12})}}).back().mesh;
            const std::array<std::uint32_t,3> first{mesh.triangles[0],mesh.triangles[1],mesh.triangles[2]};
            const auto face=mesh.triangle_references.front();
            for(int duplicate=0;duplicate<3;++duplicate) {
                mesh.triangles.insert(mesh.triangles.end(),first.begin(),first.end());
                mesh.triangle_references.push_back(face);
            }
            mesh.triangles.insert(mesh.triangles.end(),{0,0,0,static_cast<std::uint32_t>(mesh.vertices.size()),0,1});
            mesh.triangle_references.insert(mesh.triangle_references.end(),{face,face});
            exercise(app,"nonmanifold",mesh);
        }
        for(int i=1;i<argc;++i) {
            const auto path=std::filesystem::u8path(argv[i]);
            require(path.extension()==".prtz","Native benchmark inputs must be Parts");
            auto part=zima::document::PartDocument::load(path);
            const auto calculated=kernel.evaluate_history(part.kernel_operations());
            require(!calculated.empty(),"Native fixture has no calculated body");
            // Explicit one-time preparation, excluded from all repaint timings.
            // No source document is changed or saved.
            exercise(app,path.stem().string(),calculated.back().mesh);
        }
        return 0;
    } catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}
}
