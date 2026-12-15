#include <zima/drawing/measurement_dimension.hpp>
#include "drawing_projection_fixture.hpp"
#include <zima/drawing/drawing_template.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <zima/symbols/definition.hpp>
#include "../modules/drawing/src/drawing_projection.hpp"
#include "../modules/drawing/src/drawing_json_output.hpp"

#include <algorithm>
#include <chrono>
#include <nlohmann/json.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
zima::drawing::DrawingDocument native_drawing_fixture() {
    auto document=zima::drawing::DrawingDocument::create_default();
    document.document_id="drawing-fixture-001";
    document.name="Fixture Drawing";
    document.add_data_source({"part-fixture-001","part.prtz","part-fixture-001"});
    auto view=zima::drawing::DrawingDocument::create_view("part-fixture-001","part.prtz",{},
        zima::drawing::ViewOrientation::Front);
    view.id="view-fixture-001";
    document.sheets.front().views.push_back(std::move(view));
    return document;
}
}

int main(int argc,char** argv) {
    try {
        {
            struct Output final : std::stringbuf {
                std::streamsize maximum{},limit{std::numeric_limits<std::streamsize>::max()};
                std::streamsize xsputn(const char* s,std::streamsize n) override {
                    maximum=std::max(maximum,n);
                    const auto accepted=std::min(n,limit);limit-=accepted;
                    return std::stringbuf::xsputn(s,accepted);
                }
            } buffer;
            const nlohmann::json payload{{"text",std::string(200000,'x')+"\n\"\\\tčЖ"},
                {"numbers",{-0.,1.23456789012345,1e-300,1e300}}, {"empty",nlohmann::json::array()}};
            std::ostream output(&buffer);zima::drawing::detail::write_drawing_json(output,payload);
            require(buffer.str()==payload.dump()&&buffer.maximum<=65536,"Buffered Drawing JSON changed bytes or exceeded write bound");
            Output failed;failed.limit=65537;std::ostream failure(&failed);bool rejected=false;
            try{zima::drawing::detail::write_drawing_json(failure,payload);}catch(const std::runtime_error&){rejected=true;}
            require(rejected&&!failure,"Short Drawing writes were not reported");
        }
        if((argc==4||argc==5)&&std::string(argv[1])=="--save-probe") {
            const auto source=std::filesystem::u8path(argv[2]),target=std::filesystem::u8path(argv[3]);
            require(!std::filesystem::exists(target)&&source!=target,"Save probe output must be a new private file");
            const auto start=std::chrono::steady_clock::now();
            auto value=zima::drawing::DrawingDocument::load(source);
            if(argc==5) {
                const auto count=std::stoul(argv[4]);auto& views=value.sheets.front().views;
                require(!views.empty()&&count>=views.size()&&count<=16,"Invalid save probe view count");
                while(views.size()<count) {
                    auto copy=views.front();copy.id+="-save-probe-"+std::to_string(views.size());
                    if(copy.output_source)copy.output_source=std::make_shared<const zima::kernel::ViewerMesh>(*copy.output_source);
                    views.push_back(std::move(copy));
                }
            }
            const auto loaded=std::chrono::steady_clock::now();
            std::cout<<"Drawing load "<<std::chrono::duration<double>(loaded-start).count()<<" seconds\n"<<std::flush;
            value.save(target);
            std::cout<<"Drawing save "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-loaded).count()
                <<" seconds; bytes "<<std::filesystem::file_size(target)<<'\n'<<std::flush;
            if(argc==5) {
                const auto reopened=zima::drawing::DrawingDocument::load(target);
                require(reopened.sheets.front().views.size()==value.sheets.front().views.size(),"Large save lost views");
                for(std::size_t i=0;i<value.sheets.front().views.size();++i) {
                    const auto& a=value.sheets.front().views[i];const auto& b=reopened.sheets.front().views[i];
                    require(a.projected_edges==b.projected_edges&&a.projected_triangles.size()==b.projected_triangles.size()&&
                        std::ranges::equal(a.projected_triangles,b.projected_triangles,[](const auto& x,const auto& y){return x.points==y.points&&x.source==y.source&&x.depth==y.depth&&x.vertex_depths==y.vertex_depths&&x.light==y.light;})&&
                        bool(a.measurement_geometry)==bool(b.measurement_geometry)&&(!a.measurement_geometry||*a.measurement_geometry==*b.measurement_geometry),
                        "Large Drawing reopen changed geometry or reference identities");
                }
                std::cout<<"Large Drawing reopen: geometry and references match\n"<<std::flush;
            }
            return 0;
        }
        {
            using namespace zima;
            unsigned certified{};
            for(int rotation:{0,1,2})for(bool reversed:{false,true})for(double scale:{.1,1.,100.}) {
                const auto rotate=[&](kernel::Vec3 p){for(int j=0;j<rotation;++j)p={p.z,p.x,p.y};return p;};
                auto s=std::make_shared<kernel::SurfaceGeometry>();s->kind=kernel::SurfaceGeometry::Kind::Torus;
                s->radius=40*scale;s->minor_radius=.2*scale;s->axis=rotate({0,0,1});s->radial=rotate({1,0,0});s->reversed=reversed;
                s->u_min=0;s->u_max=1.24;s->v_min=-.19;s->v_max=1.18;
                const auto point=[&](double u,double v){return rotate({(s->radius+s->minor_radius*std::cos(v))*std::cos(u),(s->radius+s->minor_radius*std::cos(v))*std::sin(u),s->minor_radius*std::sin(v)});};
                kernel::ViewerMesh mesh;
                for(auto uv:std::array{std::pair{.19,.267},std::pair{.19,.578},std::pair{.19,.918},std::pair{.19024,-.1887}})mesh.vertices.push_back(point(uv.first,uv.second));
                mesh.triangles={1,3,0,2,3,1};kernel::FaceReference face{"fillet","bounded-torus","occurrence"};face.contour_surface=s;
                mesh.triangle_references={face,face};
                for(int sign:{-1,1}) {
                    const drawing::ProjectionCamera camera{rotate({0,0,1}),rotate({0,1,0}),rotate({double(sign),0,0})};
                    require(drawing::detail::torus_patch_facing(*s,camera.depth)==sign*(reversed?-1:1),"Exact torus patch facing changed with scale, orientation or side");
                    const auto edges=drawing::detail::project_drawing_edges(mesh,camera,true,false,true);
                    require(edges.size()==4,"Folded torus facets invented an interior silhouette");
                    ++certified;
                }
                // This patch crosses the analytic horizon. It must not be
                // globally suppressed; local UV normals distinguish its sides.
                s->u_max=std::numbers::pi;s->v_min=0;s->v_max=.4;
                const auto depth=rotate({1,0,0});
                require(drawing::detail::torus_patch_facing(*s,depth)==0,"True torus horizon was suppressed");
                for(double u:{.2,2.7}) {
                    const auto facing=drawing::detail::torus_triangle_facing(*s,{point(u,.1),point(u+.1,.1),point(u,.3)},depth);
                    require(facing&&*facing==((u<1)!=reversed),"Local exact torus normal has wrong side");
                }
            }
            std::cout<<"Torus facing: "<<certified<<" folded-patch projections and horizon controls passed\n";
        }
        const zima::drawing::DrawingView defaults;
        require(defaults.display_style==zima::drawing::DisplayStyle::HiddenEdges&&
            defaults.tangent_edge_style==zima::drawing::TangentEdgeStyle::Hidden,
            "New drawing views must show hidden edges and hide tangent edges");
        {
            // Opposite contact faces belong to independent occurrences, even
            // when the same source Part supplies both meshes at exact contact.
            // Their tessellation diagonals must not become silhouettes.
            using namespace zima;
            const auto camera=drawing::standard_camera(drawing::ViewOrientation::Isometric);
            for(const bool nested:{false,true})for(const bool reverse:{false,true}) {
                kernel::ViewerMesh mesh;
                mesh.vertices={{0,0,12},{120,0,12},{120,60,12},{0,60,12}};
                const std::string parent=nested?"root/subassembly/":"";
                const std::array paths{parent+"plate-1",parent+"plate-2"};
                const std::array<unsigned,6> front{0,1,2,0,2,3},back{0,2,1,0,3,2};
                for(int i=0;i<2;++i) {
                    const int side=reverse?1-i:i;
                    const auto& indices=side?back:front;
                    mesh.triangles.insert(mesh.triangles.end(),indices.begin(),indices.end());
                    for(int t=0;t<2;++t)mesh.triangle_references.push_back({"same-source",side?"bottom":"top",paths[side]});
                }
                auto interactive=drawing::DrawingView{};
                interactive.camera=camera;
                drawing::prepare_interactive_view(interactive,std::make_shared<const kernel::ViewerMesh>(mesh));
                const auto project=[&](auto p){return drawing::Point2{
                    p.x*camera.horizontal.x+p.y*camera.horizontal.y+p.z*camera.horizontal.z,
                    p.x*camera.vertical.x+p.y*camera.vertical.y+p.z*camera.vertical.z};};
                const auto p=project(mesh.vertices[0]),q=project(mesh.vertices[2]);
                for(const auto& edges:{interactive.projected_edges.get(),drawing::project_edges(mesh,camera)}) {
                    require(edges.size()==8,"Contact faces invented an internal triangle silhouette");
                    for(const auto& edge:edges) {
                        require(edge.points.size()==2,"Contact face boundary is incomplete");
                        const auto a=edge.points.front(),b=edge.points.back();
                        const auto same=[](auto a,auto b){return std::hypot(a.x-b.x,a.y-b.y)<1e-8;};
                        require(!((same(a,p)&&same(b,q))||(same(a,q)&&same(b,p))),
                            "Opposite occurrence faces leaked their triangulation diagonal");
                    }
                }
            }
        }
        for(const double scale:{1e-4,1.,1000.})for(const double shift:{0.,1e6}) {
            zima::kernel::ViewerMesh mesh;
            mesh.vertices={{shift,0,0},{shift+scale,0,0},{shift+scale,scale,0},{shift,scale,0},{shift,0,0}};
            mesh.triangles={0,1,2,4,2,3};
            const zima::drawing::ProjectionCamera camera{{1,0,0},{0,1,0},{0,0,1}};
            const auto baseline=zima::drawing::project_edges(mesh,camera);
            require(baseline.size()==4,"Collapsed-triangle fixture must retain its four real boundaries");
            mesh.triangles.insert(mesh.triangles.end(),{0,4,2});
            const auto collapsed=zima::drawing::project_edges(mesh,camera);
            require(collapsed.size()==baseline.size(),"A duplicate pole triangle invented an internal silhouette");
            for(std::size_t i=0;i<baseline.size();++i)
                require(collapsed[i].points==baseline[i].points&&collapsed[i].hidden==baseline[i].hidden&&
                    collapsed[i].silhouette==baseline[i].silhouette&&collapsed[i].source==baseline[i].source,
                    "Ignoring a collapsed triangle changed real drawing boundaries");
        }
        {
            using namespace zima;
            kernel::ViewerMesh mesh;
            mesh.vertices={{0,0,1},{10,0,1},{10,10,1},{0,10,1}};
            mesh.triangles={0,1,2,0,2,3};
            kernel::ViewerEdge edge;edge.reference={"curve","grazing-rim",{}};
            for(int i=0;i<=100;++i)edge.points.push_back({i/10.,i%2?1e-14:-1e-14,0});
            mesh.edges={edge};
            const drawing::ProjectionCamera camera{{1,0,0},{0,1,0},{0,0,1}};
            const auto projected=drawing::project_edges(mesh,camera);
            require(std::ranges::none_of(projected,[&](const auto& e){return e.source==edge.reference&&!e.hidden;}),"Roundoff at a face boundary fragments a hidden edge");
            for(auto& p:mesh.edges.front().points)p.y=-1e-5;
            const auto outside=drawing::project_edges(mesh,camera);
            require(std::ranges::none_of(outside,[&](const auto& e){return e.source==edge.reference&&e.hidden;}),"Boundary roundoff tolerance hides genuinely outside geometry");
            mesh.vertices={{0,0,1},{10,0,1},{10,1e-10,2}};mesh.triangles={0,1,2};
            mesh.edges.front().points={{1,1e-11,0},{9,9e-11,0}};
            const auto grazing=drawing::project_edges(mesh,camera);
            require(std::ranges::none_of(grazing,[&](const auto& e){return e.source==edge.reference&&e.hidden;}),"Effectively edge-on facets hide a contour through unstable depth interpolation");
        }
        for(double outer_radius:{3.,12.}) {
            using namespace zima;
            kernel::ViewerMesh mesh;
            constexpr int count=16;
            for(int layer=0;layer<2;++layer)for(int i=0;i<=count;++i) {
                const double angle=i*std::acos(-1.)/(2*count),r=layer?outer_radius:9.;
                mesh.vertices.push_back({r*std::cos(angle),r*std::sin(angle),layer?25.:19.});
            }
            for(unsigned i=0;i<count;++i)for(auto index:{i,i+1,i+unsigned(count)+2,i,i+unsigned(count)+2,i+unsigned(count)+1})mesh.triangles.push_back(index);
            kernel::ViewerEdge edge;edge.reference={"fillet","rim",{}};
            edge.edge_treatment_side_references={{"fillet","chamfer",{}}};
            mesh.triangle_references.assign(mesh.triangles.size()/3,edge.edge_treatment_side_references.front());
            for(int i=0;i<=6;++i){const double angle=i*std::acos(-1.)/12;edge.points.push_back({9*std::cos(angle),9*std::sin(angle),19});}
            kernel::BSplineGeometry exact;exact.degree=2;exact.poles={{9,0,19},{9,9,19},{0,9,19}};exact.knots={0,0,0,1,1,1};exact.weights={1,std::sqrt(.5),1};edge.exact_spline=exact;
            mesh.edges={edge};
            const drawing::ProjectionCamera camera{{1,0,0},{0,1,0},{0,0,1}};
            auto projected=drawing::project_edges(mesh,camera);
            double hidden=0,visible=0;
            for(const auto& e:projected)if(e.source==edge.reference)for(std::size_t i=1;i<e.points.size();++i)
                (e.hidden?hidden:visible)+=std::hypot(e.points[i].x-e.points[i-1].x,e.points[i].y-e.points[i-1].y);
            if(hidden>=1e-4||std::abs(visible-9*std::acos(-1.)/2)>=1e-3)std::cerr<<"Rim outer radius "<<outer_radius<<", visible "<<visible<<", hidden "<<hidden<<'\n';
            require(hidden<1e-4&&std::abs(visible-9*std::acos(-1.)/2)<1e-3,"Coarse fillet rim is hidden by its own chamfer facets");
            const auto base=unsigned(mesh.vertices.size());mesh.vertices.insert(mesh.vertices.end(),{{-1,-1,30},{10,-1,30},{10,10,30},{-1,10,30}});
            mesh.triangles.insert(mesh.triangles.end(),{base,base+1,base+2,base,base+2,base+3});
            projected=drawing::project_edges(mesh,camera);
            require(std::ranges::none_of(projected,[&](const auto& e){return e.source==edge.reference&&!e.hidden;}),"Exact fillet refinement bypassed a real occluder");
        }
        const auto prepare=[](zima::sketcher::SketchText& t){t.contours={{{t.anchor_x,t.anchor_y},{t.anchor_x+1,t.anchor_y},{t.anchor_x+1,t.anchor_y+1},{t.anchor_x,t.anchor_y+1}}};};
        const auto folder=std::filesystem::current_path()/"Projects/test/template-contract";
        std::filesystem::create_directories(folder);
        {
            using namespace zima::drawing;
            auto document=DrawingDocument::create_default();
            document.add_data_source({"source-a",folder/"a.prtz","A"});
            document.add_data_source({"source-b",folder/"b.asmz","B"});
            bool duplicate=false;try{document.add_data_source({"source-a:family:x",folder/"a.prtz","A"});}catch(const std::invalid_argument&){duplicate=true;}
            require(duplicate&&document.data_sources().size()==2,"Duplicate family source was registered twice");
            auto second=document.sheets.front();second.id+="-second";document.sheets.push_back(second);
            DrawingView a;a.id="view-a";a.name="A";a.source_document_id="source-a:family:x";a.source_path=folder/"a.prtz";
            DrawingView b;b.id="view-b";b.name="B";b.source_document_id="source-b";b.source_path=folder/"b.asmz";
            auto child=a;child.id="child";child.parent_view_id=a.id;
            document.sheets.front().views={a,b};document.sheets.back().views={child};
            document.sheets.front().selected_source_document_id="source-a:family:x";
            document.sheets.back().bom_source_document_id="source-a:family:x";
            DrawingDimension dimension;dimension.id="dimension-a";dimension.view_id=a.id;document.sheets.front().dimensions.push_back(dimension);
            DrawingBalloon balloon;balloon.id="balloon-a";balloon.view_id=child.id;document.sheets.back().balloons.push_back(balloon);
            const auto removed=document.remove_data_source("source-a");
            require(removed.size()==2&&document.find_view("view-b")&&document.sheets.front().dimensions.empty()&&document.sheets.back().balloons.empty(),
                "Source cascade did not remove dependent views and annotations across sheets");
            require(document.source_document_id=="source-b"&&document.sheets.front().selected_source_document_id=="source-b"&&document.sheets.back().bom_source_document_id.empty(),
                "Source removal left stale navigation or rebound title");
            static_cast<void>(document.remove_data_source("source-b"));document.save(folder/"empty-sources.drwz");
            auto restored=DrawingDocument::load(folder/"empty-sources.drwz");
            require(restored.data_sources().empty()&&restored.source_path.empty(),"Empty source registry did not round-trip");
            restored.add_data_source({"source-c",folder/"c.prtz","C"});restored.save(folder/"unused-source.drwz");
            auto unused=DrawingDocument::load(folder/"unused-source.drwz");
            require(unused.data_sources().size()==1&&unused.sheets.front().views.empty()&&unused.sheets.back().bom_source_document_id.empty(),
                "Unused registered source was lost or restored an old title binding");
        }
        {
            auto fixture=native_drawing_fixture();auto& view=fixture.sheets.front().views.front();
            zima::drawing::ProjectedEdge edge;edge.source={fixture.document_id+":origin","edge",""};edge.points={{0,0},{1,2}};
            zima::drawing::ProjectedTriangle triangle;triangle.source={fixture.document_id,"face",""};triangle.points={zima::drawing::Point2{0,0},{1,0},{0,1}};
            view.projected_edges={edge};view.projected_triangles={triangle};
            const auto current=folder/"current-schema.drwz";fixture.save(current);
            const auto copy_path=folder/"drawing-copy.drwz";
            fixture.save(copy_path,{"drawing-copy",current,copy_path});
            const auto copy=zima::drawing::DrawingDocument::load(copy_path);
            require(copy.document_id=="drawing-copy"&&copy.sheets.front().views.front().projected_edges.front().source.owner_id=="drawing-copy:origin"&&
                copy.sheets.front().views.front().projected_triangles.front().source.get().owner_id=="drawing-copy",
                "Streamed Drawing geometry lost Save Copy identity remapping");
            const auto blocked=folder/"blocked.drwz";{std::ofstream existing(blocked);existing<<"retain original";}
            const auto occupied=folder/"blocked.drwz.tmp";std::filesystem::create_directory(occupied);
            {std::ofstream marker(occupied/"retain.txt");marker<<"retain temporary owner";}
            bool failed=false;try{fixture.save(blocked);}catch(const std::runtime_error&){failed=true;}
            std::ifstream existing(blocked);std::string original;std::getline(existing,original);
            require(failed&&original=="retain original"&&std::filesystem::is_regular_file(occupied/"retain.txt"),
                "Failed Drawing open damaged the destination or another temporary owner");
            std::ifstream input(current);std::string line;std::ofstream output(folder/"previous-schema.drwz");
            while(std::getline(input,line)) {
                if(line.starts_with("format_version="))line="format_version=18";
                if(line.starts_with("param.cpp_drawing=")) {
                    auto root=nlohmann::json::parse(line.substr(std::string("param.cpp_drawing=").size()));root["version"]=10;root.erase("sources");
                    for(auto& sheet:root["sheets"])sheet.erase("selected_source_document_id");
                    line="param.cpp_drawing="+root.dump();
                }
                output<<line<<'\n';
            }
            output.close();bool rejected=false;
            try {static_cast<void>(zima::drawing::DrawingDocument::load(folder/"previous-schema.drwz"));}
            catch(const std::runtime_error&) {rejected=true;}
            require(rejected,"Unsupported Drawing schema was accepted by the current reader");
        }
        if(argc>1&&std::string(argv[1])=="--verify-sources") {
            std::cout<<"Drawing sources: cross-sheet cascade, annotations, duplicate rejection, empty/unused persistence and old-schema rejection passed\n";return 0;
        }
        {
            using namespace zima::drawing;
            DrawingSheet pens;
            require(drawing_pen_width_mm(pens,DrawingPen::White)==0.5&&drawing_pen_width_mm(pens,DrawingPen::Red)==0.7&&
                drawing_pen_width_mm(pens,DrawingPen::Yellow)==0.25&&drawing_pen_width_mm(pens,DrawingPen::Green)==0.25,
                "Drawing pen widths must follow the agreed colour map");
            const auto path=folder/"red-pen.frmz";
            {std::ofstream out(path);out<<"[Format]\nName=Red pen\nSheetFormat=A4\n[FrameGeometry]\nLine1=0,0,20,0,RED\n";}
            load_frame_template(pens,path);
            require(!pens.frame_lines.empty()&&pens.frame_lines.front().pen==DrawingPen::Red,"Red template pen was lost on import");
            auto sketch=load_template_sketch(path,prepare);
            require(std::ranges::any_of(sketch.viewer_mesh().edges,[](const auto& edge){return edge.color=="#FF0000";}),"Sketcher did not display red template geometry");
        }
        {
            using namespace zima::drawing;
            zima::kernel::ViewerMesh mesh;
            zima::kernel::ViewerEdge edge;edge.points={{0,0,0},{10,0,0}};
            edge.edge_treatment_side_directions={{{0,1,0},{0,1,0}},{{0,-1,0},{0,-1,0}}};
            mesh.edges.push_back(edge);
            auto projected=project_edges(mesh,ProjectionCamera{{1,0,0},{0,1,0},{0,0,1}});
            require(projected.size()==1&&projected.front().tangent,"Smooth boundary was not classified from persisted side directions");
            mesh.edges.front().edge_treatment_side_directions[1][1]={0,0,1};
            require(!project_edges(mesh,ProjectionCamera{{1,0,0},{0,1,0},{0,0,1}}).front().tangent,"Sharp transition was classified as tangent");
            auto drawing=DrawingDocument::create_default();DrawingView view;view.id="tangent-test";view.source_document_id="tangent-source";
            view.projected_edges=projected;view.tangent_edge_style=TangentEdgeStyle::Thin;
            view.display_style=DisplayStyle::HiddenEdges;
            require(drawing_edge_visible(view,projected.front()),"Visible tangent boundary was hidden");
            auto hidden_tangent=projected.front();hidden_tangent.hidden=true;
            require(!drawing_edge_visible(view,hidden_tangent),"Occluded tangent boundary must stay hidden even in hidden-edge mode");
            require(drawing_placement_edge_visible(view,projected.front())&&
                !drawing_placement_edge_visible(view,hidden_tangent),
                "Lightweight placement did not keep only the visible tangent boundary");
            hidden_tangent.tangent=false;
            require(drawing_edge_visible(view,hidden_tangent),"Ordinary hidden edge disappeared with tangent filtering");
            auto thread=projected.front();thread.thread=true;
            auto hatch=projected.front();hatch.hatch=true;
            require(!drawing_placement_edge_visible(view,thread)&&
                !drawing_placement_edge_visible(view,hatch),
                "Lightweight placement retained thread or hatch graphics");
            view.tangent_edge_style=TangentEdgeStyle::Hidden;
            require(!drawing_edge_visible(view,projected.front()),"Tangent hide setting was ignored");
            view.tangent_edge_style=TangentEdgeStyle::Thin;
            drawing.sheets.front().views.push_back(view);drawing.sheets.front().red_line_mm=0.8;
            const auto path=folder/"tangent-pens.drwz";drawing.save(path);
            const auto reopened=DrawingDocument::load(path);
            require(reopened.sheets.front().red_line_mm==0.8&&reopened.sheets.front().views.front().tangent_edge_style==TangentEdgeStyle::Thin&&
                reopened.sheets.front().views.front().projected_edges.front().tangent,"Saved drawing lost tangent boundaries or red width");
        }
        {
            using namespace zima::drawing;
            zima::kernel::ViewerMesh mesh;
            zima::kernel::ViewerEdge edge;
            edge.reference={"shared-source","original-edge",{}};
            edge.points={{0,0,0},{10,0,0}};mesh.edges.push_back(edge);
            DrawingView front,side;front.id="shared-front";side.id="shared-side";
            front.source_document_id=side.source_document_id="shared-source";
            capture_measurement_geometry(front,mesh);capture_measurement_geometry(side,mesh);
            require(front.measurement_geometry==side.measurement_geometry,
                "Views duplicated identical measuring geometry");
            auto drawing=DrawingDocument::create_default();drawing.sheets.front().views={front,side};
            const auto path=folder/"shared-measuring.drwz";drawing.save(path);
            const auto loaded=DrawingDocument::load(path);
            const auto& views=loaded.sheets.front().views;
            require(views[0].measurement_geometry==views[1].measurement_geometry &&
                views[0].measurement_geometry->curves==front.measurement_geometry->curves,
                "Native DRWZ reload lost shared measuring data or original identities");
        }
        // Signed placement survives import; point-pair lengths normalize without moving either point.
        const auto signed_path=folder/"signed-dimensions.tblz";
        {std::ofstream out(signed_path);out<<R"([TitleBlock]
Name=Signed placement
[Sketch]
Data={"points":{"a":{"x":-10,"y":-5},"b":{"x":-20,"y":-5}},"geometry":{"line":{"type":"segment","points":["a","b"]}},"dimensions":{"coord":{"type":"coordinate_x","points":["a"],"value":-10},"length":{"type":"distance_x","points":["a","b"],"value":-10}}}
)";}
        auto signed_sketch=zima::drawing::load_template_sketch(signed_path,prepare);
        require(signed_sketch.dimensions[0].value==-10 && signed_sketch.dimensions[0].geometry_id=="sketch_axis:y" && signed_sketch.dimensions[1].value==10 && signed_sketch.dimensions[1].first_point_id=="b" && signed_sketch.find_point("a")->x==-10 && signed_sketch.find_point("b")->x==-20,"Signed coordinate/length import changed placement");
        auto anchored=zima::drawing::create_template_sketch(true,"Text anchor");
        zima::sketcher::SketchText text;text.id="text";text.value="Label";text.anchor_x=10;text.anchor_y=20;prepare(text);anchored.add_text(text);
        const auto point_id=anchored.texts.front().anchor_point_id;
        require(anchored.move_point(point_id,15,28),"Template text anchor cannot move");
        require(anchored.texts.front().anchor_x==15 && anchored.texts.front().anchor_y==28 && anchored.texts.front().contours.front().front()==std::array<double,2>{15,28},"Moving a text point detached its glyph contours");
        zima::sketcher::TemplateImage logo;
        logo.id="logo";logo.name="logo.png";logo.data_base64="iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAADklEQVR4nGP4z8AAQg0AD3oDfnfpf5cAAAAASUVORK5CYII=";
        logo.value_locks={"width"};logo.pixel_width=2;logo.pixel_height=1;logo.width=40;logo.height=20;logo.x=100;logo.y=50;
        for(const auto horizontal:{"left","center","right"})for(const auto vertical:{"bottom","middle","top"}) {
            logo.horizontal=horizontal;logo.vertical=vertical;const auto corners=logo.corners();
            const double anchor_x=std::string(horizontal)=="left"?corners[0][0]:std::string(horizontal)=="right"?corners[1][0]:(corners[0][0]+corners[1][0])/2;
            const double anchor_y=std::string(vertical)=="top"?corners[0][1]:std::string(vertical)=="bottom"?corners[2][1]:(corners[0][1]+corners[2][1])/2;
            require(anchor_x==logo.x&&anchor_y==logo.y,"Image alignment moved the placement anchor");
        }
        for(const auto& entry:std::filesystem::directory_iterator("tests/fixtures/drawing-library")) {
            if(entry.path().extension()!=".frmz"&&entry.path().extension()!=".tblz")continue;
            std::cerr<<"Template import: "<<entry.path().filename()<<'\n';
            auto sketch=zima::drawing::load_template_sketch(entry.path(),prepare);
            require(sketch.drawing_template.has_value()&&!sketch.segments.empty()&&!sketch.texts.empty(),"Template did not open as an editable sketch");
            if(entry.path().extension()==".tblz") {
                require(std::ranges::count_if(sketch.dimensions,[](const auto& d){return !d.id.starts_with("projection:");})==14,"Title block should retain only unique driving dimensions");
                auto solved=sketch;const auto result=solved.solve();
                require(result.maximum_residual<1e-6,"Simplified title-block constraints do not solve");
                double movement=0;
                for(const auto& point:sketch.points){const auto* after=solved.find_point(point.id);movement=std::max(movement,std::hypot(after->x-point.x,after->y-point.y));}
                std::cerr<<"Title-block solver: residual="<<result.maximum_residual<<", maximum point movement="<<movement<<" mm\n";
                require(movement<1e-6,"Simplifying repeated dimensions moved title-block geometry");
                auto resized=sketch;
                require(resized.set_dimension_value("d1",12),"Shared 10mm master dimension cannot drive its equal lengths");
                require(std::abs(resized.find_point("p192")->x-12)<1e-5&&std::abs(resized.find_point("p192")->y-12)<1e-5,"Master offset did not drive both coordinates");
                const std::array<std::string,7> row_points{"p192","p318","p324","p302","p286","p272","p258"};
                for(std::size_t i=1;i<row_points.size();++i)require(std::abs(resized.find_point(row_points[i])->y-resized.find_point(row_points[i-1])->y-12)<1e-5,"A repeated row did not follow its master height");
                require(resized.circles==sketch.circles,"Master edit changed title-block symbol radii or ownership");
                const auto resized_path=folder/"resized-title.tblz";
                zima::drawing::save_template_sketch(resized,resized_path);
                auto reopened_resized=zima::drawing::load_template_sketch(resized_path,prepare);
                require(reopened_resized.points==resized.points&&reopened_resized.constraints==resized.constraints&&reopened_resized.dimensions==resized.dimensions&&reopened_resized.circles==resized.circles,"Resized master or symbol did not round-trip");
                resized=std::move(reopened_resized);
                require(resized.set_dimension_value("d1",8),"Shared master cannot shrink again");
                for(std::size_t i=1;i<row_points.size();++i)require(std::abs(resized.find_point(row_points[i])->y-resized.find_point(row_points[i-1])->y-8)<1e-5,"A repeated row did not shrink with its master");
                auto fixed=sketch;fixed.find_point("p192")->fixed=true;const auto before=fixed;
                require(!fixed.set_dimension_value("d1",12)&&fixed.points==before.points&&fixed.dimensions==before.dimensions&&fixed.texts==before.texts,"Conflicting master edit changed fixed geometry or text");
            }
            for(const auto& dimension:sketch.dimensions)
                require(dimension.second_point_id.empty()||dimension.value>=0,"Template retained a negative point-pair length");
            const auto target=folder/entry.path().filename();
            sketch.texts.front().value="Edited &Název";
            sketch.texts.front().color=zima::sketcher::SketchTextColor::Red;
            if(entry.path().extension()==".tblz")sketch.drawing_template->images.push_back(logo);
            zima::drawing::save_template_sketch(sketch,target);
            auto reopened=zima::drawing::load_template_sketch(target,prepare);
            require(reopened.texts.front().value=="Edited &Název"&&reopened.constraints==sketch.constraints&&reopened.dimensions==sketch.dimensions&&reopened.drawing_template->repeat_regions==sketch.drawing_template->repeat_regions,"Template roundtrip lost geometry, constraints or BOM settings");
            require(reopened.texts.front().color==zima::sketcher::SketchTextColor::Red,"Editable template text lost its red pen");
            require(reopened.drawing_template->images==sketch.drawing_template->images,"Template lost embedded image content or placement");
            if(entry.path().extension()==".tblz") {
                auto sheet=zima::drawing::DrawingDocument::create_default().sheets.front();
                zima::drawing::load_title_block_template(sheet,target);
                require(sheet.title_block_images==sketch.drawing_template->images,"Drawing insertion lost embedded logo");
                auto drawing=zima::drawing::DrawingDocument::create_default();drawing.sheets.front()=sheet;
                const auto drawing_path=folder/"embedded-logo.drwz";drawing.save(drawing_path);
                require(zima::drawing::DrawingDocument::load(drawing_path).sheets.front().title_block_images==sheet.title_block_images,"Saved Drawing lost its embedded image");
                require(sheet.repeat_regions.size()==1&&sheet.title_block_symbols.size()==3,"Inserted template lost BOM region or factory symbols");
                require(sheet.title_block_circles.empty(),"Projection symbol was duplicated as static circles");
                const auto layout=zima::drawing::title_block_layout(sheet,{});
                require(std::ranges::count_if(layout.lines,[](const auto& line){return line.centerline;})==5,"Split symbol axes were lost when inserted");
                const auto date=std::ranges::find(sheet.title_block_fields,std::string("DATE"),&zima::drawing::TitleBlockField::id);
                require(date!=sheet.title_block_fields.end()&&date->action_settings.at("kind")=="today","Template date action was not imported");
                const auto projection_symbol=std::ranges::find(sheet.title_block_symbols,std::string("ze:title-block:projection"),&zima::sketcher::SymbolInstance::id);
                require(projection_symbol!=sheet.title_block_symbols.end(),"Projection symbol is missing");
                const auto definition=zima::symbols::Definition::from_serialized(projection_symbol->definition);
                for(const auto& [variant,row]:definition.variants) {
                    const auto evaluated=definition.evaluate(variant);
                    require(evaluated.size()==1&&evaluated.front().circles.size()==2,"Projection variant lost its circles");
                    const auto& circles=evaluated.front().circles;
                    require(circles[0].center_point_id==circles[1].center_point_id,"Projection circles do not share a constrained center");
                }
            }
        }
        {
            auto templ=zima::drawing::create_template_sketch(true,"Field actions");auto text=zima::sketcher::Sketch::create_text();text.value="A";text.modeling_geometry=false;text.flipped=true;prepare(text);templ.add_text(text);
            const std::map<std::string,std::string> action{{"kind","list"},{"choices","[\"A\",\"B\"]"},{"allow_custom","no"}};
            templ.drawing_template->sections["TextAction."+text.id]=action;
            const auto path=folder/"field-actions.tblz";zima::drawing::save_template_sketch(templ,path);
            const auto reopened=zima::drawing::load_template_sketch(path,prepare);require(reopened.drawing_template->sections.at("TextAction."+text.id)==action,"Template list action changed on reopen");
            zima::drawing::DrawingSheet sheet;zima::drawing::load_title_block_template(sheet,path);
            require(sheet.title_block_fields.size()==1&&sheet.title_block_fields.front().action_settings==action&&sheet.title_block_fields.front().expression.empty()&&sheet.title_block_fields.front().value=="A","Plain text action was not inserted as an editable field");
        }
        {
            zima::drawing::DrawingSheet sheet;sheet.repeat_regions={{"BOM",10,20,80,10,"up",12}};
            logo.x=40;logo.y=23;logo.width=4;logo.height=2;logo.horizontal="left";logo.vertical="bottom";sheet.title_block_images={logo};
            sheet.title_block_lines={{{10,20},{90,20}}};
            sheet.title_block_texts={{"&bom.item_number",{80,25}},{"&bom.quantity",{15,25}},{"&Název",{60,25}},{"&Název",{60,5}}};
            sheet.bom_rows={{1,2,"A","A",{}},{2,4,"B","B",{}}};
            sheet.bom_rows[0].parameters["Název"]="First part";sheet.bom_rows[1].parameters["Název"]="Second part";
            zima::drawing::TitleBlockContext context;context.parameters["Název"]="Assembly";
            for(const auto direction:{"up","down","left","right"}) {
                sheet.repeat_regions.front().direction=direction;
                const auto layout=zima::drawing::title_block_layout(sheet,context);
                require(layout.images.size()==2&&layout.images[0].data_base64==logo.data_base64,"BOM lost contained image copies");
                require(layout.lines.size()==2&&layout.texts.size()==7,"BOM did not repeat exactly its contained geometry");
                require(layout.texts[0].text=="1"&&layout.texts[1].text=="2"&&layout.texts[2].text=="2"&&layout.texts[3].text=="4"&&layout.texts[4].text=="First part"&&layout.texts[5].text=="Second part"&&layout.texts[6].text=="Assembly","BOM tokens did not use each source Part's parameters");
                const double dx=layout.lines[1].first.x-layout.lines[0].first.x,dy=layout.lines[1].first.y-layout.lines[0].first.y;
                require(std::abs(dx-(std::string(direction)=="left"?12:std::string(direction)=="right"?-12:0))<1e-9&&std::abs(dy-(std::string(direction)=="up"?12:std::string(direction)=="down"?-12:0))<1e-9,"BOM ignored persisted direction or pitch");
            }
            sheet.repeat_regions.clear();require(zima::drawing::title_block_layout(sheet,context).lines.size()==1,"BOM rendered without a repeat region");
        }
        const auto fixture = native_drawing_fixture();
        require(fixture.document_id == "drawing-fixture-001" &&
                    fixture.sheets.size() == 1 &&
                    fixture.sheets.front().views.size() == 1 &&
                    fixture.sheets.front().views.front().source_document_id ==
                        "part-fixture-001",
                "Native Drawing fixture lost sheet or view identity");

        // Edit/regenerate/reopen: append a second View to the sole sheet of
        // the native Drawing fixture, save it, and reopen it to
        // prove the fixture also survives an explicit edit-regenerate-reopen
        // cycle, matching the Part/Assembly coverage in the other contract
        // tests.
        auto edited_fixture_drawing = fixture;
        zima::kernel::ViewerMesh fixture_edit_mesh;
        fixture_edit_mesh.edges.push_back(
            {{{0, 0, 0}, {5, 0, 0}}, {"box", "edge:fixture-edit", ""}});
        auto fixture_edit_view = zima::drawing::DrawingDocument::create_view(
            "part-fixture-001", "part.prtz", fixture_edit_mesh,
            zima::drawing::ViewOrientation::Top);
        const std::string fixture_edit_view_id = fixture_edit_view.id;
        edited_fixture_drawing.sheets.front().views.push_back(
            std::move(fixture_edit_view));
        const auto fixture_edit_drawing_path =
            std::filesystem::temp_directory_path() /
            "zima-cad-fixture-drawing-edit-regenerate-reopen-contract.drwz";
        edited_fixture_drawing.save(fixture_edit_drawing_path);
        const auto reopened_fixture_drawing =
            zima::drawing::DrawingDocument::load(fixture_edit_drawing_path);
        std::filesystem::remove(fixture_edit_drawing_path);
        require(reopened_fixture_drawing.document_id == "drawing-fixture-001" &&
                    reopened_fixture_drawing.sheets.size() == 1 &&
                    reopened_fixture_drawing.sheets.front().views.size() == 2 &&
                    reopened_fixture_drawing.sheets.front().views.back().id ==
                        fixture_edit_view_id &&
                    reopened_fixture_drawing.sheets.front().views.back()
                        .source_document_id == "part-fixture-001" &&
                    reopened_fixture_drawing.sheets.front().views.back()
                        .projected_edges.size() == 1,
                "Edited Python Drawing fixture did not survive "
                "regenerate/save/reopen");

        zima::kernel::ViewerMesh mesh;
        mesh.edges.push_back({{{0, 0, 0}, {10, 0, 0}}, {"box", "edge:x", ""}});
        mesh.edges.push_back({{{0, 0, 10}, {10, 0, 10}}, {"box", "edge:x-top", ""}});
        auto drawing = zima::drawing::DrawingDocument::create_default();
        auto view = zima::drawing::DrawingDocument::create_view(
            "part-1", "part.prtz", mesh, zima::drawing::ViewOrientation::Front);
        require(view.projected_edges.size() == 2 &&
                    std::abs(view.projected_edges.front().points.back().x + 10.0) < 1e-9,
                "Front Drawing projection does not follow viewer convention");
        zima::kernel::ViewerMesh occluded;
        occluded.edges.push_back({{{0, 0, 0}, {10, 0, 0}}, {"box", "edge:hidden", ""}});
        occluded.vertices = {{-1, 1, -1}, {11, 1, -1}, {5, 1, 1}};
        occluded.triangles = {0, 1, 2};
        const auto hidden = zima::drawing::project_edges(
            occluded, zima::drawing::ViewOrientation::Front);
        double hidden_length=0,visible_length=0;
        for(const auto& edge:hidden)if(!edge.silhouette)for(std::size_t i=1;i<edge.points.size();++i)
            (edge.hidden?hidden_length:visible_length)+=std::hypot(edge.points[i].x-edge.points[i-1].x,edge.points[i].y-edge.points[i-1].y);
        require(std::abs(hidden_length-6)<1e-6 && std::abs(visible_length-4)<1e-6,
                "Partial occlusion must split an edge at the actual face boundary");
        // Force multiple spatial-index levels, including disjoint and coplanar
        // triangles. Broad-phase pruning must preserve exact clipping lengths.
        for(unsigned i=0;i<64;++i){const auto offset=static_cast<unsigned>(occluded.vertices.size());const double x=100+i*20;
            occluded.vertices.insert(occluded.vertices.end(),{{x,1,-1},{x+10,1,-1},{x+5,1,1}});
            occluded.triangles.insert(occluded.triangles.end(),{offset,offset+1,offset+2});}
        for(int pass=0;pass<2;++pass) {
            double hidden_sum=0,visible_sum=0;
            for(const auto& edge:zima::drawing::project_edges(occluded,zima::drawing::ViewOrientation::Front))if(!edge.silhouette)
                for(std::size_t i=1;i<edge.points.size();++i)(edge.hidden?hidden_sum:visible_sum)+=std::hypot(edge.points[i].x-edge.points[i-1].x,edge.points[i].y-edge.points[i-1].y);
            require(std::abs(hidden_sum-hidden_length)<1e-6&&std::abs(visible_sum-visible_length)<1e-6,"Spatial triangle pruning changed occlusion");
            std::reverse(occluded.triangles.begin(),occluded.triangles.end());
        }
        const auto cylinder=drawing_cylinder_fixture();
        const auto front=zima::drawing::project_edges(cylinder,zima::drawing::ViewOrientation::Front);
        int sides=0;
        for(const auto& edge:front) {
            require(edge.source.semantic_key!="seam","Periodic surface seam leaked into drawing");
            if(edge.silhouette&&!edge.hidden && std::abs(edge.points.back().y-edge.points.front().y)>19.99) {
                require(std::abs(std::abs(edge.points.front().x)-10)<1e-6,"Cylinder outline has wrong radius");++sides;
            }
        }
        require(sides==2,"Cylinder front view needs two visible silhouette generators");
        for(const auto orientation:{zima::drawing::ViewOrientation::Front,zima::drawing::ViewOrientation::Back,
            zima::drawing::ViewOrientation::Left,zima::drawing::ViewOrientation::Right,zima::drawing::ViewOrientation::Top,
            zima::drawing::ViewOrientation::Bottom,zima::drawing::ViewOrientation::Isometric})
            require(!zima::drawing::project_edges(cylinder,orientation).empty(),"A basic cylinder view lost all curves");
        const auto parent_camera = zima::drawing::standard_camera(
            zima::drawing::ViewOrientation::Front);
        const auto first_angle = zima::drawing::projected_camera(parent_camera,
            zima::drawing::ProjectionDirection::Right,
            zima::drawing::ProjectionMethod::FirstAngle);
        const auto third_angle = zima::drawing::projected_camera(parent_camera,
            zima::drawing::ProjectionDirection::Right,
            zima::drawing::ProjectionMethod::ThirdAngle);
        require(std::abs(first_angle.depth.x - 1.0) < 1e-9 &&
                    std::abs(third_angle.depth.x + 1.0) < 1e-9,
                "First-/third-angle projected cameras did not reverse the view direction");
        const auto dot=[](auto a,auto b){return a.x*b.x+a.y*b.y+a.z*b.z;};
        const auto close=[](auto a,auto b){return std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.z-b.z)<1e-9;};
        for(const auto orientation:{zima::drawing::ViewOrientation::Front,zima::drawing::ViewOrientation::Top,zima::drawing::ViewOrientation::Isometric}){
            const auto base=zima::drawing::standard_camera(orientation);
            for(const auto direction:{zima::drawing::ProjectionDirection::Right,zima::drawing::ProjectionDirection::Left,zima::drawing::ProjectionDirection::Top,zima::drawing::ProjectionDirection::Bottom}){
                auto camera=zima::drawing::projected_camera(base,direction,zima::drawing::ProjectionMethod::ThirdAngle);
                require(std::abs(dot(base.depth,camera.depth))<1e-9&&std::abs(dot(base.horizontal,camera.horizontal)+dot(base.vertical,camera.vertical)+dot(base.depth,camera.depth)-1)<1e-9,"Relative camera rotation is not a rigid quarter turn");
                for(int i=1;i<4;++i)camera=zima::drawing::projected_camera(camera,direction,zima::drawing::ProjectionMethod::ThirdAngle);
                require(close(camera.horizontal,base.horizontal)&&close(camera.vertical,base.vertical)&&close(camera.depth,base.depth),"Four quarter turns failed to restore the complete camera");
            }
        }
        view.value_locks={"x","scale"};
        const std::string view_id = view.id;
        drawing.sheets.front().views.push_back(std::move(view));
        auto dimension=zima::drawing::make_drawing_dimension(view_id);dimension.id="dimension-1";
        dimension.attachments={{zima::drawing::DimensionAttachmentKind::Line,{"box","edge:x",""}, {},.5},
                              {zima::drawing::DimensionAttachmentKind::Line,{"box","edge:x-top",""}, {},.5}};
        zima::drawing::refresh_drawing_dimension(*drawing.find_view(view_id),dimension);
        drawing.sheets.front().dimensions.push_back(dimension);
        drawing.sheets.front().bom_rows = {
            {1, 2, "Bracket", "BR-001", "S235JR"},
            {2, 4, "Washer", "WS-002", "A2"},
        };
        zima::drawing::load_frame_template(
            drawing.sheets.front(), "tests/fixtures/drawing-library/ZE-A4.frmz");
        zima::drawing::load_title_block_template(
            drawing.sheets.front(), "tests/fixtures/drawing-library/ZE-TITLE-BLOCK-EN.tblz");
        require(!drawing.sheets.front().frame_lines.empty() &&
                    !drawing.sheets.front().title_block_lines.empty() &&
                    !drawing.sheets.front().title_block_fields.empty() &&
                    drawing.sheets.front().bom_rows.size() == 2 &&
                    drawing.sheets.front().bom_rows.front().designation == "BR-001",
                "C++ Drawing did not embed frame/title-block template geometry");
        auto& title_fields = drawing.sheets.front().title_block_fields;
        const auto drawn_by = std::find_if(title_fields.begin(), title_fields.end(),
            [](const auto& field) { return field.id == "DRAWN_BY"; });
        require(drawn_by != title_fields.end() && drawn_by->editable &&
                    drawn_by->expression == "&kreslil" &&
                    drawn_by->alignment == "right" &&
                    drawn_by->vertical_alignment == "middle" &&
                    drawn_by->write_back,
                "Drawing title-block fields lost expression or editability");
        drawn_by->value = "Ada";
        auto changed_mesh = mesh;
        changed_mesh.edges[1].points = {{0, 0, 20}, {10, 0, 20}};
        drawing.refresh_view(view_id, changed_mesh);
        require(zima::drawing::evaluate_drawing_dimension(*drawing.find_view(view_id),drawing.sheets.front().dimensions.front()).state==zima::drawing::MeasurementState::Resolved &&
                    std::abs(drawing.sheets.front().dimensions.front().segments.front().last_presentation->value - 20.0) < 1e-9,
                "Drawing regeneration did not update an associative linear dimension");
        auto child = zima::drawing::DrawingDocument::create_view(
            "part-1", "part.prtz", mesh, zima::drawing::ViewOrientation::Right);
        child.parent_view_id = view_id;
        child.projection_direction = zima::drawing::ProjectionDirection::Right;
        child.display_style = zima::drawing::DisplayStyle::HiddenEdges;
        child.camera = zima::drawing::projected_camera(
            drawing.find_view(view_id)->camera, child.projection_direction,
            drawing.sheets.front().projection_method);
        child.x = drawing.find_view(view_id)->x + 70.0;
        child.y = drawing.find_view(view_id)->y;
        child.scale = 0.5;
        const std::string child_id = child.id;
        drawing.sheets.front().views.push_back(std::move(child));
        drawing.source_document_id = "part-1";
        drawing.source_path = "part.prtz";
        drawing.source_name = "Hnací hřídel";
        const auto path = std::filesystem::current_path() /
            "zima-cad-cpp-drawing-contract.drwz";
        drawing.save(path);
        std::ifstream persisted(path);
        require(static_cast<bool>(persisted), "Drawing contract file was not written");
        const std::string ini((std::istreambuf_iterator<char>(persisted)), {});
        require(ini.find("[Document]\n") != std::string::npos &&
                    ini.find("format_version=22\n") != std::string::npos &&
                    ini.find("type=drawing\n") != std::string::npos &&
                    ini.find("param.cpp_drawing={") != std::string::npos &&
                    ini.find("[Containers]\n") != std::string::npos &&
                    ini.find("items=\n") != std::string::npos,
                "Drawing persistence is not current native INI");
        const auto loaded = zima::drawing::DrawingDocument::load(path);
        persisted.close();
        std::filesystem::remove(path);
        require(loaded.document_id == drawing.document_id &&
                    loaded.source_document_id == "part-1" &&
                    loaded.source_path == std::filesystem::path("part.prtz") &&
                    loaded.source_name == "Hnací hřídel" &&
                    loaded.sheets.size() == 1 && loaded.find_view(view_id) != nullptr &&
                    loaded.find_view(child_id) != nullptr &&
                    loaded.find_view(child_id)->parent_view_id == view_id &&
                    loaded.find_view(child_id)->projection_direction ==
                        zima::drawing::ProjectionDirection::Right &&
                    loaded.find_view(child_id)->display_style ==
                        zima::drawing::DisplayStyle::HiddenEdges &&
                    std::abs(loaded.find_view(child_id)->scale - 0.5) < 1e-9 &&
                    !loaded.sheets.front().frame_lines.empty() &&
                    loaded.sheets.front().frame_trimming_marks &&
                    !loaded.sheets.front().title_block_fields.empty() &&
                    loaded.sheets.front().bom_rows.size() == 2 &&
                    loaded.sheets.front().repeat_regions.size()==1 &&
                    loaded.sheets.front().title_block_symbols==drawing.sheets.front().title_block_symbols &&
                    loaded.sheets.front().bom_rows[1].material == "A2" &&
                    std::ranges::any_of(loaded.sheets.front().title_block_fields,[](const auto& f){return f.id=="DRAWN_BY"&&f.value=="Ada"&&f.write_back;}) &&
                    std::abs(loaded.sheets.front().dimensions.front().segments.front().last_presentation->value - 20.0) < 1e-9 &&
                    loaded.find_view(view_id)->projected_edges.front().source.semantic_key == "edge:x",
                "Drawing save/load lost source identity or projected geometry");
        require(loaded.sheets.front().width_mm() == 210.0 &&
                    loaded.sheets.front().height_mm() == 297.0,
                "A4 Drawing orientation is not portrait");
        require(loaded.name == drawing.name &&
                    loaded.sheets.front().name == drawing.sheets.front().name &&
                    loaded.sheets.front().projection_method ==
                        drawing.sheets.front().projection_method &&
                    loaded.find_view(view_id)->value_locks == std::set<std::string>{"x","scale"} &&
                    loaded.find_view(view_id)->name == drawing.find_view(view_id)->name &&
                    loaded.find_view(view_id)->source_path ==
                        drawing.find_view(view_id)->source_path,
                "Drawing metadata, views, or sheets did not round-trip");

        {
            zima::drawing::TitleBlockContext context;context.parameters["name"]="flat";
            context.parameter_values["name"]={{"cs","Česky"},{"ru","Русский"}};
            context.parameter_aliases["Наименование"]="name";context.mass_unit="g";
            auto sheet=drawing.sheets.front();sheet.title_block_locale="ru";sheet.local_parameters["note"]="Local";
            zima::drawing::TitleBlockField field;field.expression="&Наименование [&document.mass_unit] &drawing.note";
            require(zima::drawing::resolve_title_block_text(field,context,sheet)=="Русский [g] Local","Localized title block or mass unit ignored document settings");
        }
        // Title-block token resolution: mirrors Python's title_block.py
        // resolve_title_block_text() unit tests (model/system/local token
        // scopes, Czech-labelled parameter aliases, and BOM row tokens).
        {
            using namespace zima::drawing;
            TitleBlockContext context;TitleBlockField field;field.id="SCALE";field.expression="&sheet.scale";field.value="fallback";
            auto scaled=DrawingDocument::create_default();auto& sheet=scaled.sheets.front();sheet.title_block_fields={field};
            for(const auto* language:{"cs","en","de","fr","ru"}) {
                sheet.title_block_locale=language;
                for(const auto& [scale,text]:std::vector<std::pair<double,std::string>>{
                    {.001,"1:1000"},{.25,"1:4"},{.4,"1:2.5"},{.5,"1:2"},{2./3,"1:1.5"},
                    {1.,"1:1"},{2.,"2:1"},{2.5,"2.5:1"},{4.,"4:1"},{1000.,"1000:1"}}) {
                    sheet.default_scale=scale;
                    require(resolve_title_block_text(field,context,sheet)==text,"Title scale was rounded or treated as reduction only");
                    auto composed=field;composed.expression="M &sheet.scale";
                    require(resolve_title_block_text(composed,context,sheet)=="M "+text,"Title scale lost its surrounding expression");
                }
            }
            sheet.default_scale=2.5;const auto scale_path=path.parent_path()/"zima-title-scale-contract.drwz";
            scaled.save(scale_path);const auto reopened=DrawingDocument::load(scale_path);std::filesystem::remove(scale_path);
            require(resolve_title_block_text(reopened.sheets.front().title_block_fields.front(),context,reopened.sheets.front())=="2.5:1",
                "Native Drawing save/reopen lost the title's actual sheet scale");
        }
        require(zima::drawing::title_block_tokens(
                    "Číslo &document.file_stem.&model.verze / &drawing.edice") ==
                std::vector<std::string>{
                    "document.file_stem", "model.verze", "drawing.edice"},
                "title_block_tokens did not extract tokens in written order");
        require(zima::drawing::title_block_token_scope("model.verze") == "model" &&
                    zima::drawing::title_block_token_scope("drawing.edice") == "drawing" &&
                    zima::drawing::title_block_token_scope("sheet.scale") == "system",
                "title_block_token_scope misclassified a token");
        {
            zima::drawing::TitleBlockField field;
            field.expression = "Číslo &document.file_stem.&model.verze / &drawing.edice";
            zima::drawing::TitleBlockContext context;
            context.file_stem = "ZE0019-0200-0001";
            context.parameters = {{"verze", "03"}};
            context.local_parameters = {{"edice", "A"}};
            zima::drawing::DrawingSheet sheet;
            require(zima::drawing::resolve_title_block_text(field, context, sheet) ==
                        "Číslo ZE0019-0200-0001.03 / A",
                    "resolve_title_block_text did not resolve model/system/local tokens");
        }
        {
            zima::drawing::TitleBlockField field;
            field.expression = "&Název / &Materiál";
            zima::drawing::TitleBlockContext context;
            context.parameters = {{"nazev", "OBJÍMKA"}, {"material", "S235JR"}};
            context.parameter_aliases = {{"Název", "nazev"}, {"Materiál", "material"}};
            zima::drawing::DrawingSheet sheet;
            require(zima::drawing::resolve_title_block_text(field, context, sheet) ==
                        "OBJÍMKA / S235JR",
                    "resolve_title_block_text did not resolve a localized parameter alias");
        }
        {
            zima::drawing::TitleBlockField field;
            field.expression = "&bom.item_number / &bom.quantity";
            zima::drawing::TitleBlockContext context;
            context.has_bom_row = true; context.bom_item_number = 3; context.bom_quantity = 7;
            zima::drawing::DrawingSheet sheet;
            require(zima::drawing::resolve_title_block_text(field, context, sheet) == "3 / 7",
                    "resolve_title_block_text did not resolve BOM row tokens");
        }
        std::cout << "C++ Drawing contracts passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
