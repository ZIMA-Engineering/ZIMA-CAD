#include <zima/drawing/drawing_payload.hpp>
#include <zima/drawing/interactive_projection.hpp>
#include <zima/drawing/view_crop.hpp>
#include <zima/drawing/view_breaks.hpp>
#include <zima/drawing/measurement_dimension.hpp>
#include "drawing_projection.hpp"
#include "drawing_output_source.hpp"
#include "measurement_geometry_json.hpp"
#include "drawing_json_output.hpp"
#include "section_measurements.hpp"
#include <zima/drawing/model_annotations.hpp>
#include <zima/sketcher/template_image_json.hpp>
#include <zima/document/document_copy_json.hpp>
#include <zima/document/viewer_packet_json.hpp>
#include <zima/drawing/drawing_document.hpp>
#include <zima/drawing/drawing_template.hpp>
#include <zima/drawing/balloon.hpp>
#include <zima/drawing/symbol_contacts.hpp>
#include <zima/document/versioned_file.hpp>
#include <zima/document/legacy_library_path.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/surface_results.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <set>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <numbers>
#include <fstream>
#include <future>
#include <thread>
#include <functional>
#include <iomanip>
#include <locale>
#include <random>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <map>

namespace zima::drawing {
namespace {

std::string make_id() {
    return zima::kernel::make_stable_id();
}

const char* format_name(SheetFormat value) {
    return sheet_size(value).name;
}

SheetFormat parse_format(const std::string& value,int version) {
    // v14..16 store only ISO names. Their five existing values map 1:1
    // to the current table and retain the original orientation and size.
    if (auto format=sheet_format(value); format && (version>=17 || *format<=SheetFormat::A0)) return *format;
    throw std::runtime_error("Unsupported Drawing sheet format: " + value);
}

const char* orientation_name(ViewOrientation value) {
    switch (value) {
        case ViewOrientation::Front: return "front";
        case ViewOrientation::Back: return "back";
        case ViewOrientation::Left: return "left";
        case ViewOrientation::Right: return "right";
        case ViewOrientation::Top: return "top";
        case ViewOrientation::Bottom: return "bottom";
        case ViewOrientation::Isometric: return "isometric";
    }
    throw std::runtime_error("Invalid Drawing view orientation");
}

ViewOrientation parse_orientation(const std::string& value) {
    if (value == "front") return ViewOrientation::Front;
    if (value == "back") return ViewOrientation::Back;
    if (value == "left") return ViewOrientation::Left;
    if (value == "right") return ViewOrientation::Right;
    if (value == "top") return ViewOrientation::Top;
    if (value == "bottom") return ViewOrientation::Bottom;
    if (value == "isometric") return ViewOrientation::Isometric;
    throw std::runtime_error("Unsupported Drawing view orientation: " + value);
}

const char* display_name(DisplayStyle value) {
    switch (value) {
        case DisplayStyle::VisibleEdges: return "visible_edges";
        case DisplayStyle::HiddenEdges: return "hidden_edges";
        case DisplayStyle::ShadedWithEdges: return "shaded_with_edges";
        case DisplayStyle::Shaded: return "shaded";
    }
    throw std::runtime_error("Invalid Drawing display style");
}

const char* direction_name(ProjectionDirection value) {
    switch (value) {
        case ProjectionDirection::None: return "none";
        case ProjectionDirection::Right: return "right";
        case ProjectionDirection::TopRight: return "top_right";
        case ProjectionDirection::Top: return "top";
        case ProjectionDirection::TopLeft: return "top_left";
        case ProjectionDirection::Left: return "left";
        case ProjectionDirection::BottomLeft: return "bottom_left";
        case ProjectionDirection::Bottom: return "bottom";
        case ProjectionDirection::BottomRight: return "bottom_right";
    }
    throw std::runtime_error("Invalid projection direction");
}

ProjectionDirection parse_direction(const std::string& value) {
    if (value == "right") return ProjectionDirection::Right;
    if (value == "top_right") return ProjectionDirection::TopRight;
    if (value == "top") return ProjectionDirection::Top;
    if (value == "top_left") return ProjectionDirection::TopLeft;
    if (value == "left") return ProjectionDirection::Left;
    if (value == "bottom_left") return ProjectionDirection::BottomLeft;
    if (value == "bottom") return ProjectionDirection::Bottom;
    if (value == "bottom_right") return ProjectionDirection::BottomRight;
    return ProjectionDirection::None;
}

DisplayStyle parse_display(const std::string& value) {
    if (value == "visible_edges") return DisplayStyle::VisibleEdges;
    if (value == "hidden_edges") return DisplayStyle::HiddenEdges;
    if (value == "shaded") return DisplayStyle::Shaded;
    if (value == "shaded_with_edges") return DisplayStyle::ShadedWithEdges;
    throw std::runtime_error("Unsupported Drawing display style: " + value);
}

nlohmann::json edge_reference_json(const zima::kernel::EdgeReference& reference) {
    return {{"owner", reference.owner_id}, {"key", reference.semantic_key},
            {"instance_path", reference.instance_path}};
}

zima::kernel::EdgeReference parse_edge_reference(const nlohmann::json& value) {
    return {value.value("owner", ""), value.value("key", ""),
            value.value("instance_path", "")};
}

struct ProjectedPoint { Point2 paper; double depth{}; };

ProjectedPoint projected_with_depth(
    const zima::kernel::Vec3& point, const ProjectionCamera& camera) {
    const auto dot = [&](const zima::kernel::Vec3& axis) {
        return point.x*axis.x + point.y*axis.y + point.z*axis.z;
    };
    return {{dot(camera.horizontal), dot(camera.vertical)}, dot(camera.depth)};
}

Point2 projected(const zima::kernel::Vec3& point, ViewOrientation orientation) {
    return projected_with_depth(point, standard_camera(orientation)).paper;
}

void require_finite(double value, const char* field) {
    if (!std::isfinite(value)) throw std::runtime_error(std::string(field) + " must be finite");
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last-first+1);
}

std::vector<std::string> comma_values(const std::string& value) {
    std::vector<std::string> result; std::stringstream stream(value); std::string item;
    while (std::getline(stream, item, ',')) result.push_back(trim(item));
    return result;
}

using IniData = std::map<std::string, std::map<std::string, std::string>>;
// Check the native identity before dropping the embedded fallback. A same-name
// replacement must never become the source of a saved view. Skip large cache
// rows without building an INI tree or opening the model a second time.
std::string saved_model_id(const std::filesystem::path& path) {
    std::ifstream input(document::native_file_io_path(path),std::ios::binary);
    std::array<char,65536> buffer;
    bool in_document=false;
    std::string line;
    while(input) {
        input.read(buffer.data(),buffer.size());
        std::string_view remaining(buffer.data(),static_cast<std::size_t>(input.gcount()));
        while(!remaining.empty()) {
            const auto end=remaining.find('\n');
            const auto piece=remaining.substr(0,end);
            if(line.size()<1024)line.append(piece.substr(0,1024-line.size()));
            if(end==std::string_view::npos)break;
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.starts_with("["))in_document=line=="[Document]";
            else if(in_document&&line.starts_with("document_id="))return line.substr(12);
            line.clear();
            remaining.remove_prefix(end+1);
        }
    }
    return {};
}

IniData read_ini(const std::filesystem::path& path) {
    std::ifstream stream(zima::document::native_file_io_path(path));
    if (!stream) throw std::runtime_error("Cannot read Drawing INI document");
    IniData result; std::string section; std::string line;
    while (std::getline(stream, line)) {
        if(line.starts_with("\xEF\xBB\xBF"))line.erase(0,3);
        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') continue;
        if (line.front() == '[' && line.back() == ']') { section=line.substr(1,line.size()-2); continue; }
        const auto equals=line.find('='); if (equals == std::string::npos || section.empty()) continue;
        result[section][trim(line.substr(0,equals))]=trim(line.substr(equals+1));
    }
    return result;
}

DrawingPen parse_pen(const std::string& value) {
    if (value == "WHITE") return DrawingPen::White;
    if (value == "RED") return DrawingPen::Red;
    if (value == "YELLOW") return DrawingPen::Yellow;
    return DrawingPen::Green;
}

void parse_geometry(const std::map<std::string,std::string>& values,
                    std::vector<TemplateLine>& lines,
                    std::vector<TemplateText>& texts,
                    const std::function<Point2(double,double)>& transform) {
    for (const auto& [key,value] : values) {
        const auto parts=comma_values(value);
        try {
            if (key.starts_with("Line") && parts.size() >= 5) {
                lines.push_back({transform(std::stod(parts[0]),std::stod(parts[1])),
                    transform(std::stod(parts[2]),std::stod(parts[3])),parse_pen(parts[4]),parts.size()>5 && parts[5]=="CENTER"});
            } else if (key.starts_with("Text") && parts.size() >= 6) {
                texts.push_back({parts[0],transform(std::stod(parts[1]),std::stod(parts[2])),
                    std::stod(parts[3]),parse_pen(parts[4]),parts[5]});
            } else if(key.starts_with("Line") || key.starts_with("Text")) {
                throw std::runtime_error("Incomplete template geometry");
            }
        } catch (const std::exception&) {
            throw std::runtime_error("Invalid Drawing template geometry: " + key);
        }
    }
}

}  // namespace

double DrawingSheet::width_mm() const { return sheet_size(format).width_mm; }

double DrawingSheet::height_mm() const { return sheet_size(format).height_mm; }

ProjectionCamera standard_camera(ViewOrientation orientation) {
    switch (orientation) {
        case ViewOrientation::Front: return {{-1,0,0},{0,0,1},{0,1,0}};
        case ViewOrientation::Back: return {{1,0,0},{0,0,1},{0,-1,0}};
        case ViewOrientation::Left: return {{0,1,0},{0,0,1},{1,0,0}};
        case ViewOrientation::Right: return {{0,-1,0},{0,0,1},{-1,0,0}};
        case ViewOrientation::Top: return {{1,0,0},{0,1,0},{0,0,1}};
        case ViewOrientation::Bottom: return {{-1,0,0},{0,1,0},{0,0,-1}};
        case ViewOrientation::Isometric: {
            // Match the established MeshView standard camera, Rx(-45)*Rz(yaw).
            // The GUI regression compares against its actual rotation snapshot.
            const double yaw=double(215.264F)*std::acos(-1.)/180;
            const double c=std::cos(yaw),s=std::sin(yaw),q=std::sqrt(.5);
            return {{c,-s,0},{q*s,q*c,q},{-q*s,-q*c,q}};
        }
    }
    return {};
}

ProjectionCamera rotated_camera(const ProjectionCamera& base,double horizontal,double vertical,double roll) {
    if(!std::isfinite(horizontal)||!std::isfinite(vertical)||!std::isfinite(roll))throw std::invalid_argument("Camera rotation must be finite");
    const double h=horizontal*std::acos(-1.)/180,v=vertical*std::acos(-1.)/180;
    const auto combine=[](auto a,double x,auto b,double y){return kernel::Vec3{a.x*x+b.x*y,a.y*x+b.y*y,a.z*x+b.z*y};};
    const auto depth=combine(base.depth,std::cos(h),base.horizontal,std::sin(h));
    ProjectionCamera camera{combine(base.horizontal,std::cos(h),base.depth,-std::sin(h)),
        combine(base.vertical,std::cos(v),depth,-std::sin(v)),
        combine(depth,std::cos(v),base.vertical,std::sin(v))};
    const double r=roll*std::acos(-1.)/180;
    return {combine(camera.horizontal,std::cos(r),camera.vertical,-std::sin(r)),
            combine(camera.horizontal,std::sin(r),camera.vertical,std::cos(r)),camera.depth};
}

ProjectionCamera projected_camera(
    const ProjectionCamera& parent, ProjectionDirection direction,
    ProjectionMethod method) {
    constexpr double diagonal = 0.7071067811865475244;
    double right{}; double top{};
    switch (direction) {
        case ProjectionDirection::Right: right=1; break;
        case ProjectionDirection::TopRight: right=diagonal; top=diagonal; break;
        case ProjectionDirection::Top: top=1; break;
        case ProjectionDirection::TopLeft: right=-diagonal; top=diagonal; break;
        case ProjectionDirection::Left: right=-1; break;
        case ProjectionDirection::BottomLeft: right=-diagonal; top=-diagonal; break;
        case ProjectionDirection::Bottom: top=-1; break;
        case ProjectionDirection::BottomRight: right=diagonal; top=-diagonal; break;
        case ProjectionDirection::None: return parent;
    }
    if (method == ProjectionMethod::FirstAngle) { right=-right; top=-top; }
    const auto combine = [](const zima::kernel::Vec3& a, double av,
                            const zima::kernel::Vec3& b, double bv) {
        return zima::kernel::Vec3{a.x*av+b.x*bv,a.y*av+b.y*bv,a.z*av+b.z*bv};
    };
    const auto tangent = combine(parent.horizontal, -top, parent.vertical, right);
    ProjectionCamera camera;
    camera.horizontal = combine(parent.depth, -right, tangent, -top);
    camera.vertical = combine(parent.depth, -top, tangent, right);
    camera.depth = combine(parent.horizontal, right, parent.vertical, top);
    return camera;
}

std::vector<ProjectedEdge> project_edges(
    const zima::kernel::ViewerMesh& mesh, ViewOrientation orientation) {
    return project_edges(mesh, standard_camera(orientation));
}

std::vector<ProjectedEdge> project_edges(
    const zima::kernel::ViewerMesh& mesh, const ProjectionCamera& camera) {
    if(!zima::kernel::has_surface_results(mesh))return detail::project_drawing_edges(mesh,camera);
    auto visible=mesh;zima::kernel::hide_surface_results(visible);
    return detail::project_drawing_edges(visible,camera);
}

std::vector<ProjectedTriangle> project_triangles(
    const zima::kernel::ViewerMesh& mesh, ViewOrientation orientation) {
    return project_triangles(mesh, standard_camera(orientation));
}

std::vector<ProjectedTriangle> project_triangles(
    const zima::kernel::ViewerMesh& mesh, const ProjectionCamera& camera) {
    std::vector<ProjectedTriangle> result;
    result.reserve(mesh.triangles.size() / 3);
    // Already compacted packets share their complete, immutable record table.
    // Flat packets keep one full record per consecutive run. Never merge by
    // owner or semantic key alone: exact supports and presentation may differ.
    const auto& faces=mesh.triangle_references;
    const auto table=faces.indexed()?std::make_shared<const kernel::FaceReferenceArray>(faces):nullptr;
    ProjectedFace last;
    const auto view_direction = camera.depth;
    for (std::size_t triangle = 0; triangle + 2 < mesh.triangles.size(); triangle += 3) {
        if(triangle/3<mesh.triangle_references.size()&&mesh.triangle_references[triangle/3].surface_result)continue;
        const auto ia = mesh.triangles[triangle]; const auto ib = mesh.triangles[triangle + 1];
        const auto ic = mesh.triangles[triangle + 2];
        if (ia >= mesh.vertices.size() || ib >= mesh.vertices.size() || ic >= mesh.vertices.size()) continue;
        const auto& a3 = mesh.vertices[ia]; const auto& b3 = mesh.vertices[ib]; const auto& c3 = mesh.vertices[ic];
        const auto a = projected_with_depth(a3, camera);
        const auto b = projected_with_depth(b3, camera);
        const auto c = projected_with_depth(c3, camera);
        const zima::kernel::Vec3 ab{b3.x-a3.x, b3.y-a3.y, b3.z-a3.z};
        const zima::kernel::Vec3 ac{c3.x-a3.x, c3.y-a3.y, c3.z-a3.z};
        const zima::kernel::Vec3 normal{ab.y*ac.z-ab.z*ac.y,
            ab.z*ac.x-ab.x*ac.z, ab.x*ac.y-ab.y*ac.x};
        const double normal_length = std::sqrt(normal.x*normal.x + normal.y*normal.y + normal.z*normal.z);
        const double facing = normal_length <= 1e-12 ? 0.0 : std::abs(
            (normal.x*view_direction.x + normal.y*view_direction.y + normal.z*view_direction.z) /
            normal_length);
        ProjectedTriangle value;
        value.points = {a.paper, b.paper, c.paper};
        value.depth = (a.depth + b.depth + c.depth) / 3.0;
        value.vertex_depths={a.depth,b.depth,c.depth};
        value.light = 0.55 + 0.4 * facing;
        const std::size_t face_index = triangle / 3;
        if(face_index<faces.size()) {
            if(table) {
                value.source=ProjectedFace(std::shared_ptr<const kernel::FaceReference>(table,&(*table)[face_index]));
            } else {
                if(!kernel::SameFaceReferenceRecord{}(last.get(),faces[face_index]))last=faces[face_index];
                value.source=last;
            }
        }
        result.push_back(std::move(value));
    }
    std::sort(result.begin(), result.end(), [](const auto& left, const auto& right) {
        return left.depth < right.depth;
    });
    return result;
}

DrawingDocument DrawingDocument::create_default() {
    DrawingDocument document;
    document.document_id = make_id();
    DrawingSheet sheet;
    sheet.id = make_id();
    document.sheets.push_back(std::move(sheet));
    return document;
}

DrawingView DrawingDocument::create_view(
    std::string source_document_id, std::filesystem::path source_path,
    const zima::kernel::ViewerMesh& source_mesh, ViewOrientation orientation) {
    if (source_document_id.empty()) throw std::invalid_argument("Drawing source ID is empty");
    DrawingView view;
    view.id = make_id();
    view.source_document_id = std::move(source_document_id);
    view.source_path = std::move(source_path);
    view.orientation = orientation;
    view.camera = standard_camera(orientation);
    refresh_view_geometry(view,source_mesh);
    return view;
}

DrawingSheet* DrawingDocument::find_sheet(const std::string& id) {
    const auto found = std::find_if(sheets.begin(), sheets.end(),
        [&](const auto& sheet) { return sheet.id == id; });
    return found == sheets.end() ? nullptr : &*found;
}
const DrawingSheet* DrawingDocument::find_sheet(const std::string& id) const {
    return const_cast<DrawingDocument*>(this)->find_sheet(id);
}
DrawingView* DrawingDocument::find_view(const std::string& id) {
    for (auto& sheet : sheets) {
        const auto found = std::find_if(sheet.views.begin(), sheet.views.end(),
            [&](const auto& view) { return view.id == id; });
        if (found != sheet.views.end()) return &*found;
    }
    return nullptr;
}
const DrawingView* DrawingDocument::find_view(const std::string& id) const {
    return const_cast<DrawingDocument*>(this)->find_view(id);
}

static void prepare_interactive_projection(DrawingView& view,std::shared_ptr<const kernel::ViewerMesh> source,
        detail::ProjectionAdjacency* adjacency) {
    const auto started=std::chrono::steady_clock::now();
    const auto stamp=[&](const char* stage) {
        if(std::getenv("ZIMA_DRAWING_PROFILE_NATIVE"))
            std::fprintf(stderr,"drawing interactive %s %.3f ms\n",stage,
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    };
    if(!view.section_id.empty()){refresh_view_geometry(view,*source);return;}
    view.output_source=std::move(source);
    std::optional<kernel::ViewerMesh> filtered;
    if(kernel::has_surface_results(*view.output_source)){filtered=*view.output_source;kernel::hide_surface_results(*filtered);}
    const auto mesh=adjacency&&!filtered?
        detail::profile_mesh(*view.output_source,view.camera,adjacency->profiles):
        drawing_profile_mesh(filtered?*filtered:*view.output_source,view.camera);
    stamp("profiles");
    // The three consumers only read the completed profile and camera.
    // Keep small views synchronous and publish results on the calling thread.
    const bool large=mesh.triangles.size()>=300000&&std::thread::hardware_concurrency()>=4;
    const auto policy=large?std::launch::async|std::launch::deferred:std::launch::deferred;
    auto triangles=std::async(policy,[&]{
        auto result=project_triangles(mesh,view.camera);
        stamp("depth geometry ready");
        return result;
    });
    auto measures=std::async(policy,[&]{
        DrawingView pending;
        capture_measurement_geometry(pending,mesh);
        return pending.measurement_geometry;
    });
    view.projected_edges=detail::project_drawing_edges(mesh,view.camera,true,false,true,adjacency);
    stamp("display edges");
    view.measurement_geometry=measures.get();
    stamp("measurement references");
    view.projected_triangles=triangles.get();
    stamp("display triangles");
}
detail::InteractiveProjection::InteractiveProjection(std::shared_ptr<const kernel::ViewerMesh> source)
    :source_(std::move(source)) {
    if(source_->triangles.size()>=300000)adjacency_=std::make_shared<ProjectionAdjacency>();
}
void detail::InteractiveProjection::project(DrawingView& view) const {
    prepare_interactive_projection(view,source_,adjacency_.get());
}
void prepare_interactive_view(DrawingView& view,std::shared_ptr<const kernel::ViewerMesh> source) {
    prepare_interactive_projection(view,std::move(source),nullptr);
}
void prepare_output_view(DrawingView& view) {
    if(!view.output_source)return;
    const auto source=view.output_source;
    refresh_view_geometry(view,*source);
}
void refresh_view_geometry(DrawingView& view,const zima::kernel::ViewerMesh& source_mesh) {
    view.output_source.reset();
    std::optional<zima::kernel::ViewerMesh> filtered;
    if(zima::kernel::has_surface_results(source_mesh)) {
        filtered=source_mesh;zima::kernel::hide_surface_results(*filtered);
    }
    const auto& source=filtered?*filtered:source_mesh;
    if(view.section_id.empty()){
        const auto profiles=drawing_profile_mesh(source,view.camera);
        capture_measurement_geometry(view,profiles);
        view.projected_edges=project_edges(profiles,view.camera);view.projected_triangles=project_triangles(profiles,view.camera);return;
    }
    if(!view.section_snapshot || view.section_snapshot->id!=view.section_id)throw std::runtime_error("Zdrojový řez není dostupný. Vyberte platný řez.");
    auto section=*view.section_snapshot;
    // The view owns its camera and retained side. Start from a canonical side
    // so repeated refreshes and edits to the Part's display cannot toggle it.
    section.reversed=false;
    auto cut=zima::document::calculate_section(source,section);
    const auto dot=[](auto a,auto b){return a.x*b.x+a.y*b.y+a.z*b.z;};
    double facing=0,area=0,dominant=0;
    for(const auto& patch:cut.patches){
        double patch_area=0;
        for(const auto& t:patch.triangles){
            const zima::kernel::Vec3 a{t[1].x-t[0].x,t[1].y-t[0].y,t[1].z-t[0].z};
            const zima::kernel::Vec3 b{t[2].x-t[0].x,t[2].y-t[0].y,t[2].z-t[0].z};
            patch_area+=std::hypot(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x)/2;
        }
        const double projected=patch_area*dot(patch.frame.normal,view.camera.depth);
        facing+=projected;area+=patch_area;
        if(std::abs(projected)>std::abs(dominant))dominant=projected;
    }
    // At a balanced bend use the dominant patch. If no material intersects
    // the cut, use its plane direction; no artificial hatch face is created.
    if(area==0){
        for(const auto& frame:zima::document::section_frames(section)){
            const double projected=dot(frame.normal,view.camera.depth);
            if(std::abs(projected)>std::abs(dominant))dominant=projected;
        }
        area=1;
    }
    const double epsilon=area*1e-9;
    if(std::abs(facing)<=epsilon)facing=dominant;
    section.reversed=facing < -epsilon;
    if(section.reversed)cut=zima::document::calculate_section(source,section);
    view.section_display_reversed=section.reversed;
    // Keep full original curves for associative measurement. The displayed
    // cut fragments decide visibility/picking, never redefine a source curve.
    capture_measurement_geometry(view,source);
    detail::capture_section_measurements(view,source,cut,section);
    auto edges=detail::project_drawing_edges(cut.mesh,view.camera,true,true);view.projected_triangles=project_triangles(cut.mesh,view.camera);
    for(const auto& patch:cut.patches){
        const auto& frame=patch.frame;
        // A cut cap is an outward material face. Occlusion alone can leave
        // numerical fragments on a back-facing cap in oblique projections.
        if(dot(frame.normal,view.camera.depth)<=1e-9)continue;
        if(view.hidden_hatch_components.contains(patch.component))continue;
        auto style=zima::document::section_component_hatch(section,patch.component);
        // Angles and spacing are measured on paper, including an oblique view.
        // Plane-axis hatching is used only when the section is edge-on.
        const auto h=view.camera.horizontal,v=view.camera.vertical;
        const double a=dot(frame.horizontal,h),b=dot(frame.vertical,h),c=dot(frame.horizontal,v),d=dot(frame.vertical,v),det=a*d-b*c;
        if(std::abs(det)<1e-9)continue;
        // Generate each cross-hatch family separately under affine projection.
        for(int pass=0;pass<(style.pattern==1?2:1);++pass){
            auto family=style;family.pattern=0;family.angle=style.angle+pass*90;
            const double t=family.angle*std::numbers::pi/180;
            const double x=(d*std::cos(t)-b*std::sin(t))/det,y=(-c*std::cos(t)+a*std::sin(t))/det;
            family.angle=std::atan2(y,x)*180/std::numbers::pi;
            const double factor=1/(std::hypot(x,y)*std::abs(det));
            // section_hatch_lines validates paper settings; apply the affine
            // spacing by changing the effective projection scale instead.
            auto lines=zima::document::section_hatch_lines(patch,frame,family,view.scale/factor);
            auto hatch_mesh=cut.mesh;hatch_mesh.edges=std::move(lines);
            for(auto& edge:detail::project_drawing_edges(hatch_mesh,view.camera,false))if(!edge.hidden){edge.hatch=true;edge.hatch_pattern=style.pattern;edges.push_back(std::move(edge));}
        }
    }
    view.projected_edges=std::move(edges);
}

void DrawingDocument::refresh_view(
    const std::string& view_id, const zima::kernel::ViewerMesh& source_mesh) {
    auto* view = find_view(view_id);
    if (view == nullptr) throw std::invalid_argument("Drawing view does not exist");
    refresh_view_geometry(*view,source_mesh);
    for(auto& sheet:sheets)for(auto& dimension:sheet.dimensions)
        if(dimension.view_id==view_id)refresh_drawing_dimension(*view,dimension);
}

std::vector<zima::document::DimensionParameter> DrawingDocument::dimension_parameters() const {
    std::vector<zima::document::DimensionParameter> result;
    for (const auto& sheet : sheets)
        for (const auto& dimension : sheet.dimensions)
            result.push_back({document_id, "dimension:" + dimension.id, sheet.name});
    return result;
}
void DrawingDocument::synchronize_dimension_identifiers() {
    dimension_identifiers.synchronize(dimension_parameters());
}

std::vector<DrawingSource> DrawingDocument::data_sources() const {
    std::vector<DrawingSource> result;
    const auto append=[&](DrawingSource source) {
        source.document_id=source.document_id.substr(0,source.document_id.find(":family:"));
        if(source.document_id.empty())return;
        const auto found=std::ranges::find(result,source.document_id,&DrawingSource::document_id);
        if(found==result.end())result.push_back(std::move(source));
        else if(found->source_path.empty())found->source_path=source.source_path;
    };
    for(const auto& source:sources)append(source);
    append({source_document_id,source_path,source_name});
    for(const auto& sheet:sheets)for(const auto& view:sheet.views)
        append({view.source_document_id,view.source_path,zima::document::path_to_utf8(view.source_path.stem())});
    return result;
}
std::filesystem::path DrawingDocument::data_source_path(const std::string& id) const {
    const auto root=id.substr(0,id.find(":family:"));
    for(const auto& source:data_sources())if(source.document_id==root)return source.source_path;
    return {};
}
void DrawingDocument::add_data_source(DrawingSource source) {
    source.document_id=source.document_id.substr(0,source.document_id.find(":family:"));
    if(source.document_id.empty()||source.source_path.empty())throw std::invalid_argument("Drawing source identity and path are required.");
    sources=data_sources();
    const auto found=std::ranges::find(sources,source.document_id,&DrawingSource::document_id);
    if(found!=sources.end())throw std::invalid_argument("Tento zdroj je již ve výkresu přidaný.");
    sources.push_back(source);
    if(source_document_id.empty()) {
        source_document_id=source.document_id;source_path=source.source_path;source_name=source.name;
    }
}
std::vector<std::string> DrawingDocument::remove_data_source(const std::string& id) {
    const auto root=id.substr(0,id.find(":family:"));
    const auto matches=[&](const std::string& value){return !root.empty()&&(value==root||value.starts_with(root+":family:"));};
    sources=data_sources();
    if(std::ranges::none_of(sources,[&](const auto& source){return matches(source.document_id);}))
        throw std::invalid_argument("Drawing source no longer exists.");
    std::erase_if(sources,[&](const auto& source){return matches(source.document_id);});
    std::set<std::string> removed;
    std::vector<std::string> order;
    for(const auto& sheet:sheets)for(const auto& view:sheet.views)if(matches(view.source_document_id))
        if(removed.insert(view.id).second)order.push_back(view.id);
    for(std::size_t i=0;i<order.size();++i)for(const auto& sheet:sheets)for(const auto& view:sheet.views)
        if(view.parent_view_id==order[i]&&removed.insert(view.id).second)order.push_back(view.id);
    if(matches(source_document_id)) {
        source_document_id=sources.empty()?std::string{}:sources.front().document_id;
        source_path=sources.empty()?std::filesystem::path{}:sources.front().source_path;
        source_name=sources.empty()?std::string{}:sources.front().name;
    }
    for(auto& sheet:sheets) {
        std::erase_if(sheet.views,[&](const auto& view){return removed.contains(view.id);});
        std::erase_if(sheet.dimensions,[&](const auto& dimension){return removed.contains(dimension.view_id);});
        std::erase_if(sheet.balloons,[&](const auto& balloon){return removed.contains(balloon.view_id);});
        for(auto& view:sheet.views)if(removed.contains(view.section_parent_id))view.section_parent_id.clear();
        if(matches(sheet.bom_source_document_id)) {
            sheet.bom_source_document_id.clear();sheet.bom_rows.clear();
        }
        if(matches(sheet.selected_source_document_id))sheet.selected_source_document_id=source_document_id;
        refresh_balloons(sheet);
        refresh_symbol_contacts(sheet);
    }
    synchronize_dimension_identifiers();
    return order;
}

void DrawingDocument::save(const std::filesystem::path& path,
    const zima::document::DocumentCopyIdentity& copy) const {
    const auto started=std::chrono::steady_clock::now();
    const auto profile=[&](const char* phase) {
        if(std::getenv("ZIMA_DRAWING_PROFILE_NATIVE"))std::fprintf(stderr,"drawing save %s %.3f ms\n",phase,
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-started).count());
    };
    if (document_id.empty() || name.empty() || sheets.empty()) {
        throw std::runtime_error("Drawing identity, name and sheets are required");
    }
    nlohmann::json root{{"format", "zima-cad-drawing"}, {"version", 15},
                        {"document_id", document_id}, {"name", name},
                        {"source_document_id", source_document_id},
                        {"source_path", zima::document::path_to_utf8(source_path)},
                        {"source_name", source_name}};
    root["sources"]=nlohmann::json::array();
    for(const auto& source:data_sources())root["sources"].push_back({{"document_id",source.document_id},
        {"source_path",zima::document::path_to_utf8(source.source_path)},{"name",source.name}});
    root["measurement_sources"]=nlohmann::json::object();
    root["output_sources"]=nlohmann::json::object();
    // A detail is an enlarged copy of the exact published parent. Opening
    // its parent from a newer file would mix revisions of the same view.
    // Keep that pair on one embedded source, including nested details.
    std::set<std::string> detail_parents;
    for(const auto& sheet:sheets)for(const auto& view:sheet.views)
        if(view.detail_view)detail_parents.insert(view.parent_view_id);
    std::map<std::filesystem::path,std::string> available;
    const auto linkable=[&](const DrawingView& view) {
        if(!view.output_source||view.source_path.empty()||!view.section_id.empty()||view.detail_view||
                detail_parents.contains(view.id)||
                (view.output_source->edges.empty()&&view.output_source->triangles.empty()))return false;
        auto source=view.source_path;
        if(source.is_relative())source=path.parent_path()/source;
        auto [it,inserted]=available.try_emplace(source);
        if(inserted) {
            auto extension=source.extension().string();
            std::ranges::transform(extension,extension.begin(),[](unsigned char c){return char(std::tolower(c));});
            std::error_code ec;
            if((extension==".asmz"||extension==".prtz")&&
                    std::filesystem::is_regular_file(document::native_file_io_path(source),ec)&&!ec)
                it->second=saved_model_id(source);
        }
        return it->second==view.source_document_id;
    };
    std::map<const kernel::ViewerMesh*,std::string> output_ids;
    std::map<const MeasurementGeometry*,std::string> measurement_ids;
    std::map<std::string,const MeasurementGeometry*> measurements;
    std::map<std::string,const kernel::ViewerMesh*> outputs;
    auto identifiers = dimension_identifiers;
    identifiers.synchronize(dimension_parameters());
    root["dimension_identifiers"] = nlohmann::json::parse(identifiers.serialized());
    bool has_explosions=false;
    root["sheets"] = nlohmann::json::array();
    std::unordered_set<std::string> ids;
    for (const auto& sheet : sheets) {
        if (sheet.id.empty() || !ids.insert(sheet.id).second || sheet.name.empty())
            throw std::runtime_error("Drawing sheet IDs and names must be unique and non-empty");
        require_finite(sheet.default_scale, "sheet scale");
        if(!std::isfinite(sheet.thick_line_mm)||!std::isfinite(sheet.thin_line_mm)||sheet.thin_line_mm<=0||sheet.thick_line_mm<=0||!std::isfinite(sheet.red_line_mm)||sheet.red_line_mm<=0)
            throw std::runtime_error("Drawing line widths must be positive and finite");
        if (sheet.default_scale <= 0.0) throw std::runtime_error("Drawing sheet scale must be positive");
        nlohmann::json serialized{{"id", sheet.id}, {"name", sheet.name},
            {"format", format_name(sheet.format)},
            {"projection_method", sheet.projection_method == ProjectionMethod::FirstAngle ? "first_angle" : "third_angle"},
            {"default_scale", sheet.default_scale},
            {"thick_line_mm",sheet.thick_line_mm},{"thin_line_mm",sheet.thin_line_mm},{"red_line_mm",sheet.red_line_mm},
            {"title_block_locale", sheet.title_block_locale}, {"local_parameters", sheet.local_parameters}};
        const auto line_json=[](const auto& lines) {
            nlohmann::json result=nlohmann::json::array();
            for (const auto& line:lines) result.push_back({{"first",{line.first.x,line.first.y}},
                {"second",{line.second.x,line.second.y}},{"pen",static_cast<int>(line.pen)},{"centerline",line.centerline}});
            return result;
        };
        const auto text_json=[](const auto& texts) {
            nlohmann::json result=nlohmann::json::array();
            for (const auto& text:texts) result.push_back({{"text",text.text},
                {"position",{text.position.x,text.position.y}},{"height",text.height},
                {"pen",static_cast<int>(text.pen)},{"alignment",text.alignment},
                {"vertical_alignment",text.vertical_alignment},{"angle",text.angle},{"flipped",text.flipped},{"font",text.font}});
            return result;
        };
        serialized["texts"]=nlohmann::json::array();
        for(const auto& text:sheet.texts) {
            if(text.id.empty()||!ids.insert(text.id).second||!std::isfinite(text.presentation.height)||text.presentation.height<=0)throw std::runtime_error("Invalid Drawing text");
            auto item=text_json(std::vector{text.presentation}).front();item["id"]=text.id;serialized["texts"].push_back(std::move(item));
        }
        serialized["frame_lines"]=line_json(sheet.frame_lines);
        serialized["frame_trimming_marks"]=sheet.frame_trimming_marks;
        serialized["frame_texts"]=text_json(sheet.frame_texts);
        serialized["title_block_lines"]=line_json(sheet.title_block_lines);
        serialized["title_block_texts"]=text_json(sheet.title_block_texts);
        serialized["title_block_definition"]=sheet.title_block_definition;
        serialized["frame_definition"]=sheet.frame_definition;
        serialized["frame_variant"]=sheet.frame_variant;
        serialized["title_block_variant"]=sheet.title_block_variant;
        serialized["title_block_repeat_bindings"]=sheet.title_block_repeat_bindings;
        serialized["title_block_fields"]=nlohmann::json::array();
        for(const auto& field:sheet.title_block_fields) serialized["title_block_fields"].push_back({
            {"id",field.id},{"expression",field.expression},{"value",field.value},
            {"position",{field.position.x,field.position.y}},{"height",field.height},
            {"editable",field.editable},{"pen",static_cast<int>(field.pen)},
            {"alignment",field.alignment},{"vertical_alignment",field.vertical_alignment},
            {"box_width",field.box_width},{"box_height",field.box_height},
            {"format",field.format},{"write_back",field.write_back},{"anchor_position",field.anchor_position},
            {"angle",field.angle},{"flipped",field.flipped},{"font",field.font},{"action_settings",field.action_settings}});
        serialized["bom_source_document_id"]=sheet.bom_source_document_id;
        serialized["selected_source_document_id"]=sheet.selected_source_document_id;
        for(const auto& b:sheet.balloons)if(!ids.insert(b.id).second||std::ranges::none_of(sheet.views,[&](const auto& v){return v.id==b.view_id;}))
            throw std::runtime_error("Invalid balloon identity or view");
        serialized["balloons"]=nlohmann::json::parse(serialize_balloons(sheet.balloons));
        serialized["bom_rows"]=nlohmann::json::array();
        for(const auto& row:sheet.bom_rows) {
            auto source=row.source_path;
            auto designation=row.designation;
            // Keep the generated Part row as portable as the sibling source.
            // Family grouping keys and authored designations have other meanings.
            if(copy.document_id.empty() && source.is_absolute() && !row.source_document_id.empty() &&
                      source.parent_path().lexically_normal()==std::filesystem::absolute(path).parent_path().lexically_normal() &&
                      designation==row.source_document_id+"|"+zima::document::path_to_utf8(source.lexically_normal()) &&
                      data_source_path(row.source_document_id)==source.filename()) {
                source=source.filename();
                designation=row.source_document_id+"|"+zima::document::path_to_utf8(source);
            }
            serialized["bom_rows"].push_back({
            {"occurrence_paths",row.occurrence_paths},{"item_number",row.item_number},{"quantity",row.quantity},{"name",row.name},
            {"designation",designation},{"material",row.material},{"file_stem",row.file_stem},
            {"parameters",row.parameters},{"parameter_values",row.parameter_values},{"parameter_aliases",row.parameter_aliases},{"mass_unit",row.mass_unit},{"source_document_id",row.source_document_id},{"source_path",zima::document::path_to_utf8(source)}});
        }
        const auto circles_json=[](const auto& circles){nlohmann::json values=nlohmann::json::array();for(const auto& c:circles)values.push_back({{"center",{c.center.x,c.center.y}},{"radius",c.radius},{"pen",static_cast<int>(c.pen)}});return values;};
        serialized["title_block_symbols"]=sheet.title_block_symbols;
        serialized["symbol_annotations"]=symbols::placements_json(sheet.symbol_annotations);
        validate_symbol_contacts(sheet);
        serialized["symbol_contacts"]=nlohmann::json::object();
        for(const auto& [id,contact]:sheet.symbol_contacts)
            serialized["symbol_contacts"][id]={{"view_id",contact.view_id},{"parameter",contact.parameter}};
        serialized["frame_circles"]=circles_json(sheet.frame_circles);serialized["title_block_circles"]=circles_json(sheet.title_block_circles);
        serialized["title_block_images"]=sheet.title_block_images;
        serialized["repeat_regions"]=nlohmann::json::array();for(const auto& r:sheet.repeat_regions)serialized["repeat_regions"].push_back({{"id",r.id},{"x",r.x},{"y",r.y},{"width",r.width},{"height",r.height},{"direction",r.direction},{"step",r.step},{"value_locks",r.value_locks}});
        serialized["views"] = nlohmann::json::array();
        for (const auto& view : sheet.views) {
            if (view.id.empty() || !ids.insert(view.id).second || view.source_document_id.empty())
                throw std::runtime_error("Drawing view identity and source are required");
            if (!std::isfinite(view.x) || !std::isfinite(view.y) ||
                !std::isfinite(view.scale) || view.scale <= 0.0)
                throw std::runtime_error("Invalid Drawing view placement or scale");
            if (!view.parent_view_id.empty() &&
                (view.parent_view_id == view.id ||
                 std::none_of(sheet.views.begin(), sheet.views.end(), [&](const auto& candidate) {
                     return candidate.id == view.parent_view_id;
                 })))
                throw std::runtime_error("Drawing projected view has an invalid parent");
            nlohmann::json item{{"id", view.id}, {"name", view.name},
                {"source_document_id", view.source_document_id},
                {"source_path", zima::document::path_to_utf8(view.source_path)},
                {"parent_view_id", view.parent_view_id},
                {"orientation", orientation_name(view.orientation)},
                {"projection_direction", direction_name(view.projection_direction)},
                {"camera", {{"horizontal", {view.camera.horizontal.x, view.camera.horizontal.y, view.camera.horizontal.z}},
                            {"vertical", {view.camera.vertical.x, view.camera.vertical.y, view.camera.vertical.z}},
                            {"depth", {view.camera.depth.x, view.camera.depth.y, view.camera.depth.z}}}},
                {"display_style", display_name(view.display_style)},
                {"hidden_edge_style",view.hidden_edge_style==HiddenEdgeStyle::Gray?"gray":"dashed"},
                {"tangent_edge_style",static_cast<int>(view.tangent_edge_style)},
                {"use_sheet_scale", view.use_sheet_scale}, {"show_caption", view.show_caption},
                {"x", view.x}, {"y", view.y}, {"scale", view.scale}, {"value_locks",view.value_locks}};
            item["description_rows"]=nlohmann::json::array();
            for(const auto& row:view.description_rows)item["description_rows"].push_back({
                {"kind",int(row.kind)},{"visible",row.visible},{"text",row.text},{"height",row.height},{"color",row.color}});
            for(const auto& [id,offsets]:view.section_marker_offsets)for(double offset:offsets)if(!std::isfinite(offset))throw std::runtime_error("Invalid section marker offset");
            if(!view.explosion_id.empty()) {
                item["explosion"]={{"id",view.explosion_id},{"step",view.explosion_step_id},{"before",view.before_explosion_step}};
                has_explosions=true;
            }
            validate_view_crop(view);item["crop"]=nullptr;item["show_thread_leadins"]=view.show_thread_leadins;
            if(view.crop){auto& crop=item["crop"];crop={{"shape",int(view.crop->shape)},{"anchor",{view.crop->anchor.x,view.crop->anchor.y}},{"points",nlohmann::json::array()}};for(auto p:view.crop->points)crop["points"].push_back({p.x,p.y});}
            item["detail_view"]=view.detail_view;
            item["show_detail_boundary"]=view.show_detail_boundary;item["show_detail_label"]=view.show_detail_label;
            if(view.detail_label_position&&(!std::isfinite(view.detail_label_position->x)||!std::isfinite(view.detail_label_position->y)))throw std::runtime_error("Invalid view label position");
            item["detail_label_position"]=view.detail_label_position?nlohmann::json::array({view.detail_label_position->x,view.detail_label_position->y}):nlohmann::json(nullptr);
            item["inherited_crops"]=nlohmann::json::array();
            for(const auto& crop:view.inherited_crops) {
                auto check=view;check.crop=crop;validate_view_crop(check);
                nlohmann::json saved{{"shape",int(crop.shape)},{"anchor",{crop.anchor.x,crop.anchor.y}},{"points",nlohmann::json::array()}};
                for(auto p:crop.points)saved["points"].push_back({p.x,p.y});
                item["inherited_crops"].push_back(std::move(saved));
            }
            item["section_hatch_crops"]=nlohmann::json::object();
            for(const auto& [id,crop]:view.section_hatch_crops){
                auto check=view;check.crop=crop;validate_view_crop(check);
                auto& saved=item["section_hatch_crops"][id];saved={{"shape",int(crop.shape)},{"anchor",{crop.anchor.x,crop.anchor.y}},{"points",nlohmann::json::array()}};
                for(auto p:crop.points)saved["points"].push_back({p.x,p.y});
            }
            item["section_marker_offsets"]=view.section_marker_offsets;
            item["section_markers"]=nlohmann::json::parse(zima::document::serialize_sections(view.section_markers));
            item["show_section_label"]=view.show_section_label;
            item["caption_position"]=view.caption_position?nlohmann::json::array({view.caption_position->x,view.caption_position->y}):nlohmann::json(nullptr);
            item["section_label_position"]=view.section_label_position?nlohmann::json::array({view.section_label_position->x,view.section_label_position->y}):nlohmann::json(nullptr);
            item["section_id"]=view.section_id;item["section_parent_id"]=view.section_parent_id;
            item["section_display_reversed"]=view.section_display_reversed;
            item["hidden_hatch_components"]=view.hidden_hatch_components;
            auto stored_section=view.section_snapshot;
            if(stored_section){item["section_body_owners"]=stored_section->body_owners;item["section_component_names"]=stored_section->component_names;item["section_snapshot"]=nlohmann::json::parse(zima::document::serialize_sections({*stored_section}));}
            else item["section_snapshot"]=nlohmann::json::array();

            validate_view_breaks(view);item["breaks"]=nlohmann::json::array();
            if(view.inherit_parent_breaks)item["inherit_parent_breaks"]=true;
            for(const auto& b:view.breaks)item["breaks"].push_back({{"id",b.id},{"vertical",b.vertical},{"start",b.start},{"length",b.length},{"gap",b.gap},{"mark",int(b.mark)}});
            item["dimension_guides"]={{"visible",view.show_dimension_guides},{"offset",view.dimension_guide_offset},{"spacing",view.dimension_guide_spacing},{"count",view.dimension_guide_count}};
            item["model_annotations"] = nlohmann::json::parse(serialize_model_annotations(view.model_annotations));
            if(linkable(view)) {
                root["version"]=16;
                item["linked_geometry"]=true;
                detail::PaperLayout layout(view);
                for(const auto& dimension:sheet.dimensions)if(dimension.view_id==view.id)
                    if(const auto c=layout.capture(dimension))
                        item["paper_clearances"][dimension.id]={c->segment,c->outward.x,c->outward.y,c->gap};
            } else {
                auto [measurement,inserted]=measurement_ids.try_emplace(view.measurement_geometry.get(),
                    std::to_string(measurement_ids.size()));
                if(inserted) {
                    root["measurement_sources"][measurement->second]=nullptr;
                    measurements.emplace(measurement->second,view.measurement_geometry.get());
                }
                item["measurement_source"]=measurement->second;
                if(view.output_source) {
                    const auto [source,added]=output_ids.try_emplace(view.output_source.get(),std::to_string(output_ids.size()));
                    if(added) {
                        root["output_sources"][source->second]=nullptr;
                        outputs.emplace(source->second,view.output_source.get());
                    }
                    item["output_source"]=source->second;
                }
            }
            item["projected_edges"] = nlohmann::json::array();
            item["projected_triangles"] = nlohmann::json::array();
            // Emit these large arrays directly below. Keeping another JSON DOM
            // for every projected point/reference duplicates the calculated
            // packet and makes both preparation and destruction expensive.
            serialized["views"].push_back(std::move(item));
        }
        for(const auto& dimension:sheet.dimensions)if(!ids.insert(dimension.id).second || find_view(dimension.view_id)==nullptr)
            throw std::runtime_error("Invalid Drawing dimension identity or view");
        serialized["dimensions"]=nlohmann::json::parse(serialize_drawing_dimensions(sheet.dimensions));
        root["sheets"].push_back(std::move(serialized));
    }
    // Only opt into v17 when the sheet requires ANSI paper or dynamic length units.
    if(std::ranges::any_of(sheets,[](const auto& sheet){
        return sheet.format>SheetFormat::A0 || std::ranges::any_of(sheet.title_block_fields,[](const auto& field){
            return field.expression.find("&document.length_unit")!=std::string::npos;
        });
    }))root["version"]=17;
    zima::document::apply_document_copy_identity(root, copy);
    profile("prepared");
    auto temporary=path;temporary+=".tmp";
    bool output_opened=false;
    try {
        std::ofstream stream(zima::document::native_file_io_path(temporary),std::ios::binary|std::ios::trunc);
        if (!stream) throw std::runtime_error("Cannot write Drawing document");
        output_opened=true;
        // Keep the document envelope compatible with zima_cad/storage.py.  The
        // C++ drawing model has no Python entity fields, so its complete payload
        // lives in the ordinary param.* namespace.
        stream << "[Document]\n"
               << (has_explosions?"format_version=23\n":"format_version=22\n")
               << "type=drawing\n"
               << "document_id=" << root.at("document_id").get<std::string>() << "\n"
               << "name=" << root.at("name").get<std::string>() << "\n"
               << "param.cpp_drawing=";
        detail::DrawingJsonWriter writer(stream);
        const auto geometry_row=[&](nlohmann::json value) {
            if(!copy.document_id.empty())document::remap_document_identity(value,document_id,copy.document_id,{},
                copy.source_path.parent_path(),copy.target_path);
            return value;
        };
        const auto write_view=[&](const nlohmann::json& item,const DrawingView& view) {
            writer.object(item,[&](const std::string& key,const nlohmann::json& value) {
                // Rebuild these display arrays from the embedded source and
                // camera on open. Keep the required keys and all independently
                // authored measurement references.
                if((key=="projected_edges"||key=="projected_triangles")&&view.output_source&&
                    view.section_id.empty()&&!view.detail_view&&
                    (!view.output_source->triangles.empty()||!view.output_source->edges.empty())) {
                    writer.value(value);
                } else if(key=="projected_edges")writer.array(view.projected_edges,[&](const auto& edge) {
                    nlohmann::json saved{{"source",edge_reference_json(edge.source)},
                        {"hidden",edge.hidden},{"silhouette",edge.silhouette},{"tangent",edge.tangent},{"hatch",edge.hatch},
                        {"hatch_pattern",edge.hatch_pattern},{"thread",edge.thread},{"thread_leadin",edge.thread_leadin}};
                    saved["points"]=nlohmann::json::array();
                    if(!edge.vertex_depths.empty())saved["vertex_depths"]=edge.vertex_depths;
                    for(const auto& point:edge.points)saved["points"].push_back({point.x,point.y});
                    writer.value(geometry_row(std::move(saved)));
                });
                else if(key=="projected_triangles")writer.array(view.projected_triangles,[&](const auto& triangle) {
                    nlohmann::json saved{{"source",{{"owner",triangle.source.get().owner_id},{"key",triangle.source.get().semantic_key},{"instance_path",triangle.source.get().instance_path}}},
                        {"depth",triangle.depth},{"light",triangle.light},{"vertex_depths",triangle.vertex_depths}};
                    saved["points"]=nlohmann::json::array();
                    for(const auto& point:triangle.points)saved["points"].push_back({point.x,point.y});
                    writer.value(geometry_row(std::move(saved)));
                });
                else writer.value(value);
            });
        };
        std::size_t sheet_index{};
        writer.object(root,[&](const std::string& key,const nlohmann::json& value) {
            // Emit the large variable-length tables row by row. Keep only the
            // packet's packed binary columns and shared topology in memory.
            if(key=="measurement_sources") {
                writer.object(value,[&](const auto& id,const auto&) {
                    writer.source([&] {
                        const auto& geometry=*measurements.at(id);
                        const nlohmann::json fields{{"curves",nullptr},{"points",nullptr}};
                        const auto row=[&](const auto& ref){return geometry_row(detail::measurement_json(ref));};
                        writer.object(fields,[&](const auto& field,const auto&) {
                            if(field=="curves")writer.rows(geometry.curves,row);
                            else writer.rows(geometry.points,row);
                        });
                    });
                });
                profile("measurements");
                return;
            }
            if(key=="output_sources") {
                writer.object(value,[&](const auto& id,const auto&) {
                    writer.source([&] {
                        const auto& mesh=*outputs.at(id);
                        const auto& edges=mesh.edges.empty()?mesh.original_references.edges:mesh.edges;
                        auto packet=document::streamed_viewer_packet(mesh);
                        // The v14 packet stores face_references with a run table.
                        // Preserve the legacy null slot read by load_output_source.
                        packet["triangle_references"]=nullptr;
                        if(!copy.document_id.empty())document::remap_document_identity(packet,document_id,copy.document_id,{},
                            copy.source_path.parent_path(),copy.target_path);
                        profile("packet");
                        writer.object(packet,[&](const auto& field,const auto& data) {
                            if(field=="edges")writer.rows(edges,[&](const auto& edge){return geometry_row(detail::output_edge_json(edge));});
                            else if(field=="edge_references")writer.rows(edges,[&](const auto& edge){return geometry_row(document::viewer_edge_reference_json(edge));});
                            else writer.value(data);
                        });
                        profile("output source");
                    });
                });
                profile("output released");
                return;
            }
            if(key!="sheets"){writer.value(value);return;}
            writer.array(value,[&](const auto& serialized) {
                const auto& sheet=sheets.at(sheet_index++);std::size_t view_index{};
                writer.object(serialized,[&](const std::string& field,const nlohmann::json& data) {
                    if(field!="views"){writer.value(data);return;}
                    writer.array(data,[&](const auto& item){write_view(item,sheet.views.at(view_index++));});
                });
            });
        });
        writer.finish();
        stream << "\n\n" << "[Containers]\n"
               << "items=\n";
        stream.flush();
        if(!stream)throw std::runtime_error("Cannot write Drawing document");
        stream.close();
        if(!stream)throw std::runtime_error("Cannot write Drawing document");
        zima::document::publish_temporary_file(temporary,path);
        profile("published");
    } catch(...) {
        std::error_code error;if(output_opened)std::filesystem::remove(zima::document::native_file_io_path(temporary),error);throw;
    }
}

DrawingDocument detail::read_drawing_payload(const std::filesystem::path& path,detail::LinkedViews& linked_views) {
    const auto ini = read_ini(path);
    const auto document_section = ini.find("Document");
    if (document_section == ini.end() ||
        document_section->second.find("format_version") == document_section->second.end() ||
        (document_section->second.at("format_version") != "22" && document_section->second.at("format_version") != "23") ||
        document_section->second.find("type") == document_section->second.end() ||
        document_section->second.at("type") != "drawing")
        throw std::runtime_error("Unsupported Drawing document format");
    const auto payload = document_section->second.find("param.cpp_drawing");
    if (payload == document_section->second.end())
        throw std::runtime_error("Drawing document has no C++ payload");
    nlohmann::json root;
    try {
        root = nlohmann::json::parse(payload->second);
    } catch (const nlohmann::json::exception& error) {
        throw std::runtime_error(
            std::string("Invalid C++ Drawing payload: ") + error.what());
    }
    const int version=root.value("version",0);
    if (root.value("format", "") != "zima-cad-drawing" || (version!=14&&version!=15&&version!=16&&version!=17))
        throw std::runtime_error("Unsupported C++ Drawing payload");
    std::map<std::string,std::shared_ptr<const MeasurementGeometry>> measurement_sources;
    std::map<std::string,std::shared_ptr<const kernel::ViewerMesh>> output_sources;
    if(root.contains("output_sources"))for(auto& [id,packet]:root.at("output_sources").items()) {
        if(version>=15)packet=detail::read_drawing_blocks(packet);
        output_sources.emplace(id,std::make_shared<const kernel::ViewerMesh>(detail::load_output_source(packet)));
        packet=nullptr;
    }
    for(auto& [id,geometry]:root.at("measurement_sources").items()) {
        if(version>=15)geometry=detail::read_drawing_blocks(geometry);
        DrawingView source;
        detail::read_measurement_json(source,geometry);
        geometry=nullptr;
        measurement_sources.emplace(id,source.measurement_geometry);
    }
    DrawingDocument document;
    document.document_id = root.at("document_id").get<std::string>();
    document.name = root.at("name").get<std::string>();
    document.dimension_identifiers = zima::document::DimensionIdentifiers::from_serialized(root.at("dimension_identifiers").dump());
    document.source_document_id = root.value("source_document_id", "");
    const auto source_path=[&](const std::string& value) {
        auto source=std::filesystem::u8path(value);
        zima::document::resolve_legacy_library_path(source,path);
        return source;
    };
    document.source_path = source_path(root.value("source_path", ""));
    document.source_name = root.value("source_name", "");
    for(const auto& source:root.at("sources"))document.sources.push_back({
        source.at("document_id").get<std::string>(),source_path(source.at("source_path").get<std::string>()),
        source.at("name").get<std::string>()});
    for (const auto& serialized : root.at("sheets")) {
        DrawingSheet sheet;
        sheet.id = serialized.at("id").get<std::string>();
        sheet.name = serialized.at("name").get<std::string>();
        sheet.format = parse_format(serialized.at("format").get<std::string>(),version);
        sheet.projection_method = serialized.value("projection_method", "first_angle") == "third_angle"
            ? ProjectionMethod::ThirdAngle : ProjectionMethod::FirstAngle;
        sheet.default_scale = serialized.value("default_scale", 1.0);
        sheet.thick_line_mm=serialized.value("thick_line_mm",0.5);sheet.thin_line_mm=serialized.value("thin_line_mm",0.25);sheet.red_line_mm=serialized.value("red_line_mm",0.7);
        if(!std::isfinite(sheet.thick_line_mm)||!std::isfinite(sheet.thin_line_mm)||sheet.thin_line_mm<=0||sheet.thick_line_mm<=0||!std::isfinite(sheet.red_line_mm)||sheet.red_line_mm<=0)
            throw std::runtime_error("Drawing line widths must be positive and finite");
        sheet.title_block_locale = serialized.value("title_block_locale", "cs");
        sheet.local_parameters = serialized.value("local_parameters", decltype(sheet.local_parameters){});
        const auto parse_lines=[](const nlohmann::json& source) {
            std::vector<TemplateLine> result; for(const auto& item:source) result.push_back({
                {item.at("first").at(0),item.at("first").at(1)},
                {item.at("second").at(0),item.at("second").at(1)},
                static_cast<DrawingPen>(item.at("pen").get<int>()),item.value("centerline",false)}); return result;
        };
        const auto parse_texts=[](const nlohmann::json& source) {
            std::vector<TemplateText> result; for(const auto& item:source) result.push_back({
                item.at("text"),{item.at("position").at(0),item.at("position").at(1)},
                item.at("height"),static_cast<DrawingPen>(item.at("pen").get<int>()),
                item.at("alignment"),item.value("vertical_alignment","bottom"),item.value("angle",0.0),item.value("flipped",true),item.value("font","osifont")}); return result;
        };
        for(const auto& item:serialized.at("texts"))sheet.texts.push_back({item.at("id").get<std::string>(),parse_texts(nlohmann::json::array({item})).front()});
        sheet.frame_lines=parse_lines(serialized.at("frame_lines"));
        sheet.frame_trimming_marks=serialized.value("frame_trimming_marks",false);
        sheet.frame_texts=parse_texts(serialized.at("frame_texts"));
        sheet.title_block_lines=parse_lines(serialized.at("title_block_lines"));
        sheet.title_block_texts=parse_texts(serialized.at("title_block_texts"));
        sheet.title_block_definition=serialized.value("title_block_definition",std::string{});
        sheet.frame_definition=serialized.value("frame_definition",std::string{});
        sheet.frame_variant=serialized.value("frame_variant",std::string{});
        sheet.title_block_variant=serialized.value("title_block_variant",std::string{});
        sheet.title_block_repeat_bindings=serialized.value("title_block_repeat_bindings",decltype(sheet.title_block_repeat_bindings){});
        for(const auto& item:serialized.at("title_block_fields")) sheet.title_block_fields.push_back({
            item.at("id"),item.at("expression"),item.at("value"),
            {item.at("position").at(0),item.at("position").at(1)},item.at("height"),item.at("editable"),
            static_cast<DrawingPen>(item.value("pen", static_cast<int>(DrawingPen::Green))),
            item.value("alignment", "left"), item.value("vertical_alignment", "middle"),
            item.value("box_width", 0.0), item.value("box_height", 0.0),
            item.value("format", ""), item.value("write_back", false),item.value("anchor_position",false),
            item.value("angle",0.0),item.value("flipped",true),item.value("font","osifont"),item.value("action_settings",std::map<std::string,std::string>{})});
        sheet.bom_source_document_id=serialized.at("bom_source_document_id").get<std::string>();
        sheet.selected_source_document_id=serialized.at("selected_source_document_id").get<std::string>();
        sheet.balloons=deserialize_balloons(serialized.at("balloons").dump());
        for(const auto& item:serialized.at("bom_rows")) sheet.bom_rows.push_back({
            item.at("item_number"),item.at("quantity"),item.at("name"),item.at("designation"),item.at("material"),
            item.value("file_stem",std::string{}),item.value("parameters",std::map<std::string,std::string>{}),
            item.value("parameter_values",std::map<std::string,std::map<std::string,std::string>>{}),item.value("parameter_aliases",std::map<std::string,std::string>{}),item.value("mass_unit","kg"),item.value("source_document_id",std::string{}),std::filesystem::u8path(item.value("source_path",std::string{})),item.at("occurrence_paths").get<std::vector<std::string>>()});
        // BOM edits compare the live key generated from the resolved Part path.
        for(auto& row:sheet.bom_rows) {
            if(row.source_path.empty())continue;
            const bool path_key=!row.source_document_id.empty() &&
                row.designation==row.source_document_id+"|"+zima::document::path_to_utf8(row.source_path);
            zima::document::resolve_legacy_library_path(row.source_path,path);
            if(!path_key)continue;
            if(row.source_path.is_relative())
                row.source_path=(std::filesystem::absolute(path).parent_path()/row.source_path).lexically_normal();
            row.designation=row.source_document_id+"|"+zima::document::path_to_utf8(row.source_path);
        }
        const auto parse_circles=[](const auto& values){std::vector<TemplateCircle> result;for(const auto& c:values)result.push_back({{c.at("center").at(0),c.at("center").at(1)},c.at("radius"),static_cast<DrawingPen>(c.at("pen").template get<int>())});return result;};
        sheet.title_block_symbols=serialized.value("title_block_symbols",std::vector<zima::sketcher::SymbolInstance>{});
        sheet.symbol_annotations=symbols::placements_from_json(serialized.value("symbol_annotations",nlohmann::json::array()));
        const auto symbol_contacts=serialized.value("symbol_contacts",nlohmann::json::object());
        for(const auto& [id,contact]:symbol_contacts.items())
            sheet.symbol_contacts[id]={contact.at("view_id").get<std::string>(),contact.at("parameter").get<double>()};
        validate_symbol_contacts(sheet);
        sheet.frame_circles=parse_circles(serialized.value("frame_circles",nlohmann::json::array()));sheet.title_block_circles=parse_circles(serialized.value("title_block_circles",nlohmann::json::array()));
        sheet.title_block_images=serialized.value("title_block_images",std::vector<zima::sketcher::TemplateImage>{});
        for(const auto& r:serialized.value("repeat_regions",nlohmann::json::array()))sheet.repeat_regions.push_back({r.at("id"),r.at("x"),r.at("y"),r.at("width"),r.at("height"),r.at("direction"),r.at("step"),r.value("value_locks",std::set<std::string>{})});
        for (const auto& item : serialized.at("views")) {
            DrawingView view;
            view.id = item.at("id").get<std::string>();
            view.name = item.value("name", "Pohled");
            for(const auto& b:item.value("breaks",nlohmann::json::array()))view.breaks.push_back({b.at("id"),b.at("vertical"),b.at("start"),b.at("length"),b.at("gap"),static_cast<BreakMark>(b.at("mark").get<int>())});
            validate_view_breaks(view);
            const auto guides=item.value("dimension_guides",nlohmann::json::object());
            view.show_dimension_guides=guides.value("visible",false);view.dimension_guide_offset=guides.value("offset",8.0);view.dimension_guide_spacing=guides.value("spacing",8.0);view.dimension_guide_count=guides.value("count",4);
            if(view.dimension_guide_count<0||view.dimension_guide_count>100||!std::isfinite(view.dimension_guide_offset)||!std::isfinite(view.dimension_guide_spacing)||view.dimension_guide_offset<0||view.dimension_guide_spacing<=0)throw std::runtime_error("Invalid dimension guides");
            view.model_annotations = deserialize_model_annotations(item.value("model_annotations",nlohmann::json::array()).dump());
            view.source_document_id = item.at("source_document_id").get<std::string>();
            view.source_path = source_path(item.value("source_path", ""));
            view.parent_view_id = item.value("parent_view_id", "");
            view.orientation = parse_orientation(item.at("orientation").get<std::string>());
            view.projection_direction = parse_direction(item.value("projection_direction", "none"));
            const auto& camera = item.at("camera");
            const auto vector = [](const nlohmann::json& value) {
                return zima::kernel::Vec3{value.at(0).get<double>(), value.at(1).get<double>(),
                                          value.at(2).get<double>()};
            };
            view.camera.horizontal = vector(camera.at("horizontal"));
            view.camera.vertical = vector(camera.at("vertical"));
            view.camera.depth = vector(camera.at("depth"));
            view.display_style = parse_display(item.value("display_style", "visible_edges"));
            const int tangent_style=item.value("tangent_edge_style",0);
            if(tangent_style<0||tangent_style>2)throw std::runtime_error("Invalid tangent edge style");
            view.tangent_edge_style=static_cast<TangentEdgeStyle>(tangent_style);
            view.hidden_edge_style=item.value("hidden_edge_style","dashed")=="gray"?HiddenEdgeStyle::Gray:HiddenEdgeStyle::Dashed;
            view.use_sheet_scale = item.value("use_sheet_scale", true);
            view.show_caption = item.value("show_caption", false);
            if(item.contains("description_rows")) {
                view.description_rows.clear();
                for(const auto& row:item.at("description_rows"))view.description_rows.push_back({
                    static_cast<ViewDescriptionKind>(row.at("kind").get<int>()),row.at("visible").get<bool>(),
                    row.at("text").get<std::string>(),row.at("height").get<double>(),row.at("color").get<std::string>()});
            }
            if(item.contains("explosion")) {
                const auto& e=item.at("explosion");
                view.explosion_id=e.at("id").get<std::string>();
                view.explosion_step_id=e.at("step").get<std::string>();
                view.before_explosion_step=e.at("before").get<bool>();
                if(document_section->second.at("format_version")!="23"||view.explosion_id.empty()||
                   (view.explosion_step_id.empty()&&view.before_explosion_step))
                    throw std::runtime_error("Invalid exploded view.");
            }
            view.show_thread_leadins=item.value("show_thread_leadins",false);
            if(item.contains("crop")&&!item.at("crop").is_null()){
                const auto& saved=item.at("crop");ViewCrop crop;crop.shape=static_cast<ViewCropShape>(saved.at("shape").get<int>());crop.anchor={saved.at("anchor").at(0),saved.at("anchor").at(1)};
                for(const auto& p:saved.at("points"))crop.points.push_back({p.at(0),p.at(1)});view.crop=std::move(crop);validate_view_crop(view);
            }
            view.detail_view=item.value("detail_view",false);
            view.inherit_parent_breaks=item.value("inherit_parent_breaks",false);
            if(view.inherit_parent_breaks&&(view.parent_view_id.empty()||view.detail_view||view.projection_direction==ProjectionDirection::None))
                throw std::runtime_error("Invalid drawing view parameters.");
            view.show_detail_boundary=item.value("show_detail_boundary",true);view.show_detail_label=item.value("show_detail_label",true);
            if(view.detail_view&&(!view.crop||view.parent_view_id.empty()))throw std::runtime_error("Invalid detail view parent or boundary.");
            for(const auto& saved:item.value("inherited_crops",nlohmann::json::array())) {
                ViewCrop crop;crop.shape=static_cast<ViewCropShape>(saved.at("shape").get<int>());
                crop.anchor={saved.at("anchor").at(0),saved.at("anchor").at(1)};
                for(const auto& p:saved.at("points"))crop.points.push_back({p.at(0),p.at(1)});
                auto check=view;check.crop=crop;validate_view_crop(check);view.inherited_crops.push_back(std::move(crop));
            }
            const auto hatch_crops=item.value("section_hatch_crops",nlohmann::json::object());
            for(const auto& [id,saved]:hatch_crops.items()){
                ViewCrop crop;crop.shape=static_cast<ViewCropShape>(saved.at("shape").get<int>());crop.anchor={saved.at("anchor").at(0),saved.at("anchor").at(1)};
                for(const auto& p:saved.at("points"))crop.points.push_back({p.at(0),p.at(1)});
                auto check=view;check.crop=crop;validate_view_crop(check);view.section_hatch_crops[id]=std::move(crop);
            }
            view.section_marker_offsets=item.value("section_marker_offsets",std::map<std::string,std::array<double,2>>{});
            for(const auto& [id,offsets]:view.section_marker_offsets)for(double offset:offsets)if(!std::isfinite(offset))throw std::runtime_error("Invalid section marker offset");
            view.section_markers=zima::document::parse_sections(item.value("section_markers",nlohmann::json::array()).dump());
            view.show_section_label=item.value("show_section_label",true);
            const auto label_position=[&](const char* key)->std::optional<Point2>{
                const auto it=item.find(key);if(it==item.end()||it->is_null())return {};
                const Point2 p{it->at(0).get<double>(),it->at(1).get<double>()};
                if(!std::isfinite(p.x)||!std::isfinite(p.y))throw std::runtime_error("Invalid view label position");return p;
            };
            view.caption_position=label_position("caption_position");view.section_label_position=label_position("section_label_position");
            view.detail_label_position=label_position("detail_label_position");
            view.x = item.at("x").get<double>(); view.y = item.at("y").get<double>();
            view.scale = item.at("scale").get<double>();
            view.value_locks=item.value("value_locks",std::set<std::string>{});
            view.section_id=item.value("section_id","");view.section_parent_id=item.value("section_parent_id","");
            view.hidden_hatch_components=item.value("hidden_hatch_components",std::set<std::string>{});
            const auto saved_sections=zima::document::parse_sections(item.value("section_snapshot",nlohmann::json::array()).dump());
            if(!saved_sections.empty()){view.section_snapshot=saved_sections.front();view.section_snapshot->body_owners=item.value("section_body_owners",std::map<std::string,std::string>{});view.section_snapshot->component_names=item.value("section_component_names",std::map<std::string,std::string>{});}
            view.section_display_reversed=item.value("section_display_reversed",view.section_snapshot?view.section_snapshot->reversed:false);


            if(version>=16&&item.value("linked_geometry",false)) {
                if(view.source_path.empty()||view.detail_view||!view.section_id.empty()||
                        item.contains("measurement_source")||item.contains("output_source")||
                        !item.at("projected_edges").empty()||!item.at("projected_triangles").empty())
                    throw std::runtime_error("Invalid compressed document data.");
                auto& clearances=linked_views[view.id];
                if(item.contains("paper_clearances")) {
                    const auto& saved=item.at("paper_clearances");
                    if(!saved.is_object())throw std::runtime_error("Invalid compressed document data.");
                    for(const auto& [id,data]:saved.items()) {
                        if(!data.is_array()||data.size()!=4||!data.at(0).is_number_unsigned())
                            throw std::runtime_error("Invalid compressed document data.");
                        const Point2 direction{data.at(1).get<double>(),data.at(2).get<double>()};
                        const double gap=data.at(3).get<double>();
                        if(std::abs(std::hypot(direction.x,direction.y)-1)>1e-8||!std::isfinite(gap))
                            throw std::runtime_error("Invalid compressed document data.");
                        clearances.emplace(id,detail::PaperClearance{data.at(0).get<std::size_t>(),direction,gap});
                    }
                }
            } else view.measurement_geometry=measurement_sources.at(item.at("measurement_source").get<std::string>());
            if(item.contains("output_source"))view.output_source=output_sources.at(item.at("output_source").get<std::string>());
            std::vector<ProjectedEdge> edges;
            for (const auto& edge_json : item.at("projected_edges")) {
                ProjectedEdge edge;
                edge.source = parse_edge_reference(edge_json.at("source"));
                edge.hidden = edge_json.value("hidden", false);
                edge.vertex_depths=edge_json.value("vertex_depths",std::vector<double>{});
                edge.silhouette=edge_json.value("silhouette",false);
                edge.tangent=edge_json.value("tangent",false);
                edge.thread=edge_json.value("thread",false);edge.thread_leadin=edge_json.value("thread_leadin",false);
                edge.hatch=edge_json.value("hatch",false);edge.hatch_pattern=edge_json.value("hatch_pattern",0);
                for (const auto& point : edge_json.at("points"))
                    edge.points.push_back({point.at(0).get<double>(), point.at(1).get<double>()});
                if(!edge.vertex_depths.empty()&&edge.vertex_depths.size()!=edge.points.size())throw std::runtime_error("Invalid drawing edge depths");
                edges.push_back(std::move(edge));
            }
            view.projected_edges=std::move(edges);
            std::vector<ProjectedTriangle> triangles;
            for (const auto& triangle_json : item.value("projected_triangles", nlohmann::json::array())) {
                ProjectedTriangle triangle;
                triangle.source = {triangle_json.at("source").value("owner", ""),
                    triangle_json.at("source").value("key", ""),
                    triangle_json.at("source").value("instance_path", "")};
                triangle.depth = triangle_json.value("depth", 0.0);
                triangle.vertex_depths=triangle_json.value("vertex_depths",std::array{triangle.depth,triangle.depth,triangle.depth});
                triangle.light = triangle_json.value("light", 0.8);
                for (std::size_t index = 0; index < 3; ++index)
                    triangle.points[index] = {triangle_json.at("points").at(index).at(0).get<double>(),
                                              triangle_json.at("points").at(index).at(1).get<double>()};
                triangles.push_back(std::move(triangle));
            }
            view.projected_triangles=std::move(triangles);
            sheet.views.push_back(std::move(view));
        }
        sheet.dimensions=deserialize_drawing_dimensions(serialized.value("dimensions",nlohmann::json::array()).dump());
        for(const auto& b:sheet.balloons)if(std::ranges::none_of(sheet.views,[&](const auto& v){return v.id==b.view_id;}))throw std::runtime_error("Invalid balloon view");
        document.sheets.push_back(std::move(sheet));
    }
    if (document.sheets.empty()) throw std::runtime_error("Drawing has no sheets");
    document.sources=document.data_sources();
    document.synchronize_dimension_identifiers();
    return document;
}

void detail::rebuild_open_views(DrawingDocument& document,const LinkedViews& linked) {
    // Scale, sheet position, display style and detail crops are applied after
    // projection. Reuse exactly the same mesh and camera, never just a file ID.
    struct Job {
        DrawingView projection;
        std::vector<DrawingView*> views;
        const detail::InteractiveProjection* input{};
    };
    std::map<const kernel::ViewerMesh*,std::map<std::array<double,9>,std::size_t>> cameras;
    std::vector<Job> jobs;
    std::size_t largest=0,views=0;
    for(auto& sheet:document.sheets)for(auto& view:sheet.views) {
        if(!view.output_source||!view.section_id.empty())continue;
        const auto& c=view.camera;
        const std::array key{c.horizontal.x,c.horizontal.y,c.horizontal.z,c.vertical.x,c.vertical.y,c.vertical.z,
                             c.depth.x,c.depth.y,c.depth.z};
        auto [it,added]=cameras[view.output_source.get()].try_emplace(key,jobs.size());
        if(added) {
            auto& projection=jobs.emplace_back().projection;
            projection.camera=c;
            projection.output_source=view.output_source;
            largest=std::max(largest,view.output_source->triangles.size()/3+view.output_source->edges.size());
        }
        jobs[it->second].views.push_back(&view);
        ++views;
    }
    if(jobs.empty())return;
    // Each large camera can already use three threads for measurements,
    // edges and triangles. Bound both CPU use and simultaneous profile copies.
    const std::size_t workers=std::min({jobs.size(),std::size_t{3},
        std::max<std::size_t>(1,std::thread::hardware_concurrency()/3),
        std::max<std::size_t>(1,6500000/std::max<std::size_t>(1,largest))});
    if(std::getenv("ZIMA_DRAWING_PROFILE_NATIVE"))
        std::fprintf(stderr,"drawing reopen views=%zu cameras=%zu workers=%zu largest=%zu\n",views,jobs.size(),workers,largest);
    // Never share across different sources. The same packet is filtered
    // identically before camera-specific profiles are added.
    std::map<const kernel::ViewerMesh*,detail::InteractiveProjection> inputs;
    for(auto& job:jobs) {
        const auto& source=job.projection.output_source;
        job.input=&inputs.try_emplace(source.get(),source).first->second;
    }
    const auto project=[](Job& job) {job.input->project(job.projection);};
    for(std::size_t first=0;first<jobs.size();first+=workers) {
        const auto end=std::min(first+workers,jobs.size());
        std::vector<std::future<void>> tasks;
        for(auto i=first+1;i<end;++i)
            tasks.emplace_back(std::async(std::launch::async|std::launch::deferred,project,std::ref(jobs[i])));
        project(jobs[first]);
        for(auto& task:tasks)task.get();
    }
    // Publish only after all calculations succeed. Embedded measurements
    // include authored references and Thread designations. Refresh just
    // their camera-derived analytic contours, as in the original loader.
    for(const auto& job:jobs)for(auto* view:job.views) {
        const auto& result=job.projection;
        view->projected_edges=result.projected_edges;
        view->projected_triangles=result.projected_triangles;
        if(linked.contains(view->id)) {
            view->measurement_geometry=result.measurement_geometry;
        } else {
            auto measurements=*view->measurement_geometry;
            const auto contour=[](const auto& curve){
                return curve.source.semantic_key.starts_with("drawing-contour:")||
                       curve.source.semantic_key.starts_with(detail::cylinder_diameter_prefix);
            };
            std::erase_if(measurements.curves,contour);
            for(const auto& curve:result.measurement_geometry->curves)
                if(contour(curve))measurements.curves.push_back(curve);
            view->measurement_geometry=share_measurement_geometry(std::move(measurements));
        }
    }
}

void load_frame_template(DrawingSheet& sheet, const std::filesystem::path& path) {
    load_template_data(sheet,read_ini(path),false);
}
void load_title_block_template(DrawingSheet& sheet, const std::filesystem::path& path) {
    load_template_data(sheet,read_ini(path),true);
}
void load_template_data(DrawingSheet& sheet,const TemplateData& ini,bool title) {
    if(!title) {
    const auto format=ini.find("Format");
    if (format == ini.end() || !format->second.contains("SheetFormat") ||
        format->second.at("SheetFormat") != format_name(sheet.format))
        throw std::runtime_error("Drawing frame does not match the active sheet format");
    const auto geometry=ini.find("FrameGeometry");
    if (geometry == ini.end()) throw std::runtime_error("Drawing frame has no geometry");
    sheet.frame_lines.clear(); sheet.frame_texts.clear();
    sheet.frame_trimming_marks=ini.contains("Frame")&&ini.at("Frame").contains("TrimmingMarks")&&ini.at("Frame").at("TrimmingMarks")=="true";
    parse_geometry(geometry->second,sheet.frame_lines,sheet.frame_texts,
        [](double x,double y){ return Point2{x,y}; });
    load_template_details(sheet,ini,false);return;
    }
    if (!ini.contains("TitleBlock")) throw std::runtime_error("Invalid title-block template");
    const auto locale = ini.at("TitleBlock").find("Locale");
    sheet.title_block_locale = locale == ini.at("TitleBlock").end() ? "cs" : locale->second;
    const auto geometry=ini.find("Geometry");
    sheet.title_block_lines.clear(); sheet.title_block_texts.clear();
    sheet.title_block_fields.clear();
    // Current title-block templates (SchemaVersion 3) already use the same
    // engineering paper coordinates as DrawingSheet: origin at the lower
    // right, positive X to the left and positive Y upwards.  Mirroring them
    // through the sheet dimensions here, and then applying the paper-to-screen
    // transform in DrawingCanvas, reflected the block a second time and put it
    // at the upper left of the sheet.
    const auto transform=[](double x,double y) { return Point2{x,y}; };
    if (geometry != ini.end())
        parse_geometry(geometry->second,sheet.title_block_lines,sheet.title_block_texts,transform);
    for (const auto& [section,values] : ini) if (section.starts_with("Field.")) {
        const auto get=[&](const char* key,const std::string& fallback={}) {
            const auto found=values.find(key); return found == values.end() ? fallback : found->second;
        };
        TitleBlockField field; field.id=section.substr(6);
        field.expression=get("Text",get("Default","-")); field.value=get("Default","-");
        field.position=transform(std::stod(get("X","0")),std::stod(get("Y","0")));
        field.height=std::stod(get("Height","2.5"));
        field.editable=get("Editable","no")=="yes";
        field.pen=parse_pen(get("Pen","GREEN"));
        field.alignment=get("Align","left");
        field.vertical_alignment=get("VerticalAlign","middle");
        field.box_width=std::stod(get("BoxWidth","0"));
        field.box_height=std::stod(get("BoxHeight","0"));
        field.format=get("Format");
        field.write_back=get("WriteBack","no")=="yes";
        sheet.title_block_fields.push_back(std::move(field));
    }
    load_template_details(sheet,ini,true);
}

namespace {
// Mirrors title_block.py's TITLE_BLOCK_TOKEN_PATTERN: an "&" followed by a
// dotted identifier chain, e.g. "&model.verze" or "&Číslo_položky". Unicode
// letters are treated as identifier characters (matching Python's \w with
// the re.UNICODE default), since Czech title-block templates commonly use
// accented parameter labels as tokens.
bool is_identifier_char(unsigned char byte) { return std::isalnum(byte) || byte == '_' || byte >= 0x80; }

std::string field_template_text(const TitleBlockField& field) {
    if (!field.expression.empty()) return field.expression;
    return field.value;
}
}  // namespace

std::vector<std::string> title_block_tokens(const std::string& text) {
    std::vector<std::string> tokens;
    for (std::size_t index = 0; index < text.size();) {
        if (text[index] != '&') { ++index; continue; }
        std::size_t start = index + 1;
        std::size_t end = start;
        while (end < text.size() && is_identifier_char(static_cast<unsigned char>(text[end])))
            ++end;
        // A "." only continues the dotted chain when followed by another
        // identifier segment (matching Python's (?:\.(?:[^\W\d]|_)\w*)*);
        // a trailing "." before something else (e.g. another "&token") is
        // not part of this token.
        while (end < text.size() && text[end] == '.' && end + 1 < text.size() &&
               is_identifier_char(static_cast<unsigned char>(text[end + 1]))) {
            const std::size_t segment_start = end + 1;
            std::size_t segment_end = segment_start;
            while (segment_end < text.size() &&
                   is_identifier_char(static_cast<unsigned char>(text[segment_end])))
                ++segment_end;
            end = segment_end;
        }
        if (end > start) {
            std::string token = text.substr(start, end - start);
            if (std::find(tokens.begin(), tokens.end(), token) == tokens.end())
                tokens.push_back(token);
        }
        index = end > start ? end : index + 1;
    }
    return tokens;
}

std::string title_block_token_scope(const std::string& token) {
    const auto starts_with = [&](const char* prefix) { return token.starts_with(prefix); };
    if (starts_with("drawing.") || starts_with("local.")) return "drawing";
    if (starts_with("document.") || starts_with("sheet.") || starts_with("bom.")) return "system";
    return "model";
}

std::string title_block_parameter_key(
    const std::string& token, const TitleBlockContext& context) {
    std::string key = token;
    if (key.starts_with("model.")) key = key.substr(6);
    else if (key.starts_with("user_parameter.")) key = key.substr(15);
    const auto found = context.parameter_aliases.find(key);
    return found == context.parameter_aliases.end() ? key : found->second;
}

std::string resolve_title_block_text(
    const TitleBlockField& field, const TitleBlockContext& context,
    const DrawingSheet& sheet) {
    const std::string tokens_source = field_template_text(field);
    std::ostringstream resolved;
    for (std::size_t index = 0; index < tokens_source.size();) {
        if (tokens_source[index] != '&') { resolved << tokens_source[index]; ++index; continue; }
        std::size_t start = index + 1;
        std::size_t end = start;
        while (end < tokens_source.size() &&
               is_identifier_char(static_cast<unsigned char>(tokens_source[end])))
            ++end;
        while (end < tokens_source.size() && tokens_source[end] == '.' && end + 1 < tokens_source.size() &&
               is_identifier_char(static_cast<unsigned char>(tokens_source[end + 1]))) {
            const std::size_t segment_start = end + 1;
            std::size_t segment_end = segment_start;
            while (segment_end < tokens_source.size() &&
                   is_identifier_char(static_cast<unsigned char>(tokens_source[segment_end])))
                ++segment_end;
            end = segment_end;
        }
        if (end == start) { resolved << tokens_source[index]; ++index; continue; }
        const std::string token = tokens_source.substr(start, end - start);
        index = end;
        if (token == "bom.item_number") {
            if (context.has_bom_row) resolved << context.bom_item_number;
            continue;
        }
        if (token == "bom.quantity") {
            if (context.has_bom_row) resolved << context.bom_quantity;
            continue;
        }
        if (token == "document.file_stem") { resolved << context.file_stem; continue; }
        // The empty starter has no source document. Once placed, each model
        // (including individual BOM rows) supplies its own units.
        const bool blank_inch=context.length_unit.empty()&&!context.has_bom_row&&
            context.file_stem.empty()&&sheet.title_block_variant.starts_with("ze-title-block-in-variant-");
        if (token == "document.manufacturing_tolerance") { resolved << context.manufacturing_tolerance; continue; }
        if (token == "document.length_unit") { resolved << (blank_inch?"in":context.length_unit); continue; }
        if (token == "document.mass_unit") { resolved << (blank_inch?"lb":context.mass_unit); continue; }
        if (token == "sheet.format") {
            resolved << format_name(sheet.format);
            continue;
        }
        if (token == "sheet.position") {
            resolved << (context.sheet_index + 1) << "/" << std::max(1, context.sheet_count);
            continue;
        }
        if (token == "sheet.scale") {
            // Match the existing view-description convention, including
            // enlargement and fractional ratios without integer rounding.
            std::ostringstream ratio;ratio.imbue(std::locale::classic());
            ratio<<std::setprecision(6);
            if(sheet.default_scale>=1)ratio<<sheet.default_scale<<":1";
            else ratio<<"1:"<<1/sheet.default_scale;
            resolved<<ratio.str();
            continue;
        }
        if (token.starts_with("drawing.") || token.starts_with("local.")) {
            const std::string key = token.substr(token.find('.') + 1);
            const auto local = sheet.local_parameters.find(key);
            const auto found = context.local_parameters.find(key);
            if (local != sheet.local_parameters.end()) resolved << local->second;
            else if (found != context.local_parameters.end()) resolved << found->second;
            continue;
        }
        const std::string key = title_block_parameter_key(token, context);
        const auto localized = context.parameter_values.find(key);
        bool wrote = false;
        if (localized != context.parameter_values.end()) {
            const auto plain = localized->second.find("");
            if (plain != localized->second.end()) { resolved << plain->second; wrote = true; }
            else {
                const auto locale_value = localized->second.find(sheet.title_block_locale);
                if (locale_value != localized->second.end()) {
                    resolved << locale_value->second; wrote = true;
                }
            }
        }
        if (!wrote) {
            const auto found = context.parameters.find(key);
            if (found != context.parameters.end()) resolved << found->second;
        }
    }
    std::string text = resolved.str();
    const bool blank = std::all_of(text.begin(), text.end(),
        [](unsigned char character) { return std::isspace(character); });
    return blank ? field.value : text;
}

}  // namespace zima::drawing
