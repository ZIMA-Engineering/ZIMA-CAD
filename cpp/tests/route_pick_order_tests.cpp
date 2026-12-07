#include <zima/viewer/mesh_view.hpp>
#include <zima/kernel/placement_route.hpp>
#include <QApplication>
#include <QMouseEvent>
#include <iostream>
#include <set>
#include <tuple>
#include "visible_reference_view.inc"

static void verify_first_visible_offer() {
    using namespace zima;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    for(const std::string path:{std::string{},std::string{"assembly/part"}}) {
        kernel::ViewerMesh mesh;
        for(int layer=0;layer<3;++layer) {
            const auto first=static_cast<std::uint32_t>(mesh.vertices.size());
            const double z=-10.*layer;
            mesh.vertices.insert(mesh.vertices.end(),{{-30,-30,z},{30,-30,z},{0,30,z}});
            mesh.triangles.insert(mesh.triangles.end(),{first,first+1,first+2});
            mesh.triangle_references.push_back({"solid","face:"+std::to_string(layer),path});
        }
        mesh.points.push_back({{0,0,-10},{"solid","point:hidden",path}});
        viewer::MeshView view;view.resize(900,700);view.set_mesh(mesh);
        // The application installs its shared drag dispatcher even outside
        // Sketcher. Its presence must not force hidden reference validation.
        view.set_candidate_drag_callbacks([](const auto&,const auto&,const auto&){return false;},{},{});
        view.set_camera_frame({0,0,100},{0,0,-1},{0,1,0},viewer::ProjectionMode::Orthographic,100,45);
        view.set_selection_contract({viewer::CandidateKind::Face,viewer::CandidateKind::Vertex});
        view.set_candidate_priority([&](const auto& candidate) {
            return view.selection_filter()==viewer::SelectionFilter::All&&
                candidate.kind==viewer::CandidateKind::Face&&candidate.geometry==viewer::CandidateGeometry::Display?-1:0;
        });
        const QPointF pixel(view.rect().center());
        const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);
        };
        for(const bool reject_front:{false,true}) {
            int validations=0;
            view.set_selection_filter(viewer::SelectionFilter::All);
            view.set_candidate_filter([&](const auto& candidate) {
                ++validations;return !reject_front||candidate.semantic_key!="face:0";
            });
            const auto full=view.selection_candidates_at(pixel);validations=0;
            check(full.size()>=2&&full.front().semantic_key==(reject_front?"face:1":"face:0"),
                "Full reference order did not start with the nearest eligible face");
            send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
            check(view.hovered_candidate()==std::optional{full.front()},"First hover differs from complete reference order");
            check(validations==(reject_front?2:1),"First hover validated unnecessary hidden alternatives");
            for(std::size_t next=1;next<=full.size();++next) {
                send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);
                send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
                check(view.hovered_candidate()==std::optional{full[next%full.size()]},
                    "Deferred candidates changed or truncated the RMB cycle");
            }
            send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);
            send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
            check(view.confirmed_candidate()==std::optional{full.front()},"LMB did not reuse the visible offered face");
            for(const auto filter:{viewer::SelectionFilter::Faces,viewer::SelectionFilter::Points}) {
                view.set_selection_filter(filter);
                const auto expected=view.selection_candidates_at(pixel);
                send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
                check(view.hovered_candidate()==(expected.empty()?std::nullopt:std::optional{expected.front()}),
                    "Explicit category filter changed first-hover equivalence");
            }
        }
        // A replaced publication must not reuse the previously offered hit.
        mesh.triangle_references.front().semantic_key="face:replacement";view.set_mesh(mesh);
        view.set_selection_filter(viewer::SelectionFilter::All);view.set_candidate_filter({});
        send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        check(view.hovered_candidate()&&view.hovered_candidate()->semantic_key=="face:replacement",
            "Source replacement retained a stale first offer");
    }
}

int main(int argc,char** argv) {
    QApplication app(argc,argv);
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        zima::kernel::ViewerMesh mesh;
        for(const auto& [owner,path,key]:std::vector<std::tuple<std::string,std::string,std::string>>{
                {"curve-a","one","curve:segment:a:b"},{"curve-b","one","curve:segment:c:d"},
                {"curve-a","two","curve:segment:a:b"},{"curve-a","one","curve:segment:b:e"}})
            mesh.edges.push_back({{{-10,0,0},{10,0,0}},{owner,key,path}});
        zima::viewer::MeshView view;view.resize(900,700);view.set_mesh(mesh);
        view.set_selection_contract({zima::viewer::CandidateKind::Edge});view.set_placement_route_offers(true);
        const QPointF pixel(view.rect().center());
        const auto offered=view.selection_candidates_at(pixel);
        std::set<std::tuple<std::string,std::string,std::string>> routes;
        for(std::size_t i=0;i<offered.size();++i) {
            const auto& member=offered[i];
            if(!zima::kernel::is_placement_route_member(member.semantic_key))continue;
            const auto key=zima::kernel::placement_route_key(member.semantic_key);
            if(!routes.emplace(member.owner_id,member.instance_path,key).second)continue;
            check(i+1<offered.size()&&offered[i+1].semantic_key==key&&offered[i+1].owner_id==member.owner_id&&
                offered[i+1].instance_path==member.instance_path,"Whole route is not immediately after its first segment");
        }
        check(routes.size()==3&&offered.size()==7,"Route offers lost or duplicated an occurrence or segment");
        const auto send=[&](QEvent::Type type,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,pixel,QPointF(view.mapToGlobal(pixel.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(&view,&event);
        };
        send(QEvent::MouseMove,Qt::NoButton,Qt::NoButton);
        check(view.hovered_candidate()==std::optional{offered[0]},"Hover differs from the shared first segment");
        send(QEvent::MouseButtonPress,Qt::RightButton,Qt::RightButton);send(QEvent::MouseButtonRelease,Qt::RightButton,Qt::NoButton);
        check(view.hovered_candidate()==std::optional{offered[1]},"One RMB cycle did not offer the whole route");
        send(QEvent::MouseButtonPress,Qt::LeftButton,Qt::LeftButton);send(QEvent::MouseButtonRelease,Qt::LeftButton,Qt::NoButton);
        check(view.confirmed_candidate()==std::optional{offered[1]},"LMB did not confirm the offered whole route");
        view.set_placement_route_offers(false);
        const auto segments=view.selection_candidates_at(pixel);
        check(segments.size()==4,"Disabling route offers changed the underlying segments");
        view.set_placement_route_offers(true);
        view.set_candidate_filter([](const auto& candidate){return !candidate.semantic_key.starts_with(zima::kernel::placement_route_prefix);});
        check(view.selection_candidates_at(pixel)==segments,"Route rejection reordered or removed the segment offers");
        std::cout<<"Route order: overlapping segments, repeated occurrences, deduplication, hover/RMB/LMB and filtering passed\n";
        verify_first_visible_offer();
        verify_visible_reference_view();
        std::cout<<"Visible reference order: first-hover validation counts, full RMB cycle, LMB, filters and source replacement passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
