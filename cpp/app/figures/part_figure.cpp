#include "part_figure.hpp"
#include "../resource_icon.hpp"
#include <zima/interchange/figure.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <QDialogButtonBox>
#include <QPointer>
#include <QQuaternion>
#include <zima/document/figure_source.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/kernel/figure_mesh.hpp>
#include <zima/interchange/model_import.hpp>
#include <zima/document/precision.hpp>
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/model_calculation.hpp>
#include <zima/workspace/part_transactions.hpp>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <unordered_map>

namespace zima::app {
namespace {
using namespace interchange::figure;
using document::figure::embedded;
using document::figure::glbPrefix;
using Result = interchange::StepImportedPart;

std::unique_ptr<Model> readEmbedded(const std::string& uri) {
    if (!embedded(uri) || uri.size() > 180 * 1024 * 1024)
        throw std::invalid_argument("source");
    auto data = QByteArray::fromRawData(uri.data()+glbPrefix.size(), uri.size()-glbPrefix.size());
    return Model::fromGlb(QByteArray::fromBase64(data,QByteArray::AbortOnBase64DecodingErrors));
}

Result prepare(Result input, const QByteArray& glb, const QString& name, const std::string& feature) {
    auto model = Model::fromGlb(glb);
    auto& doc = input.document;
    auto* entry = feature.empty() ? nullptr : doc.find_container(feature);
    if (!feature.empty() && (!entry || !embedded(entry->imported_step.source_path)))
        throw std::invalid_argument("source");
    const auto uri = std::string(glbPrefix) + glb.toBase64().toStdString();

    // A skinned figure is visual context. Legacy faceted imports retain
    // their real CAD references and unrigged meshes keep their STL route.
    if (!model->joints().empty() && (!entry || entry->imported_step.topology.empty())) {
        std::vector<kernel::Vec3> points;
        points.reserve(model->vertices().size());
        for (const auto& v : model->vertices()) {
            const auto& p = v.position;
            points.push_back({1000.*p.x(), -1000.*p.z(), 1000.*p.y()});
        }
        std::vector<std::size_t> counts;
        for (const auto& material : model->materials()) counts.push_back(material.count);
        auto mesh = kernel::figure::freeze(points, model->indices(), counts);
        if (!entry) {
            auto item = document::PartDocument::create_imported_step_container(
                std::filesystem::path(name.toStdU16String()), {}, name.toStdString());
            item.imported_step.source_path = uri;
            item.imported_step.frozen_brep = std::move(mesh);
            auto graph = doc.body_history;
            const auto body = document::create_origin_bound_body(graph, doc.document_id, item.name);
            graph.insert({document::PartHistoryKind::Feature,item.id});
            graph.move_body(body,0);
            std::size_t index = 0;
            for (const auto& material : model->materials()) {
                const auto key = std::string(kernel::figure::materialPrefix) + std::to_string(index++);
                kernel::SurfaceGroup group;
                group.id = item.id + "::" + key;
                group.name = material.color.name().toStdString();
                group.body_id = body;
                group.style.color = group.name;
                group.faces.push_back(group.id);
                doc.appearance.groups.push_back(std::move(group));
            }
            doc.history.push_back(std::move(item));
            doc.set_body_history(std::move(graph));
            entry = &doc.history.back();
        } else {
            entry->imported_step.source_path = uri;
            entry->imported_step.frozen_brep = std::move(mesh);
        }
        kernel::OcctKernel kernel;
        auto calculated = workspace::calculate_part_with_resolved_references(kernel,doc,&input.calculated);
        if (calculated.empty() || calculated.back().calculation_errors.contains(entry->id))
            throw std::runtime_error("geometry");
        return {std::move(doc),std::move(calculated),{}};
    }
    QTemporaryDir tmp;
    const auto path = tmp.filePath((feature.empty() ? name : QStringLiteral("model")) + ".stl");
    if (!tmp.isValid() || !model->writeStl(path))
        throw std::runtime_error("mesh");
    if (feature.empty()) {
        return interchange::import_stl_part(std::move(input.document), input.calculated,
                                            std::filesystem::path(path.toStdU16String()), {}, uri);
    }

    kernel::OcctKernel kernel;
    auto& source = entry->imported_step;
    auto posed = kernel.import_stl_model(path.toStdString(),feature,
        source.mesh_deflection.value_or(document::precision_value(doc.document_precision,"mesh_deflection",0.1)));
    // A pose may change coordinates, never the number or identity of the
    // imported references. Refuse a collapsed or modified mesh.
    const auto& topology = posed.body.imported_step_topology;
    if (topology.size()!=source.topology.size())
        throw std::runtime_error("topology");
    for(size_t i=0;i<topology.size();++i)
        if(topology[i].kind!=source.topology[i].kind ||
           topology[i].semantic_key!=source.topology[i].semantic_key)
            throw std::runtime_error("topology");
    source.frozen_brep=std::make_shared<const std::string>(std::move(posed.body.kernel_shape));
    source.topology=std::move(posed.body.imported_step_topology);
    source.source_path=uri;
    auto calculated=workspace::calculate_part_with_resolved_references(kernel,doc,&input.calculated);
    if(calculated.empty() || calculated.back().calculation_errors.contains(feature))
        throw std::runtime_error("geometry");
    for(const auto& [id,error]:calculated.back().calculation_errors)
        if(input.calculated.empty() || !input.calculated.back().calculation_errors.contains(id) ||
           input.calculated.back().calculation_errors.at(id)!=error)
            throw std::runtime_error("dependency");
    return {std::move(doc),std::move(calculated),{}};
}

// The standard confirmation row is the only UI outside the document View.
// All deformation packets are transient. Only OK evaluates native geometry.
class PoseStrip final : public ui::PropertiesSubWindow {
    using Point = kernel::Vec3;
    using View = viewer::MeshView;
    QPointer<View> view;
    std::unique_ptr<Model> model;
    kernel::ModelEnvelope frame;
    kernel::ViewerMesh original,region;
    std::array<float,11> camera;
    std::uint64_t publication{};
    int selected=-1;
    Pose dragStart;
    Point anchor,normal,offset;
    bool editing;
    std::function<void(const QByteArray&)> commit;

    Point world(QVector3D p) const {
        return frame.world({1000.*p.x(),-1000.*p.z(),1000.*p.y()});
    }
    void updateVertices() {
        region.vertices.clear();
        region.vertices.reserve(model->vertices().size());
        for(const auto& v:model->vertices())region.vertices.push_back(world(v.position));
    }
    bool current() const {
        return view && publication && view->base_mesh_revision()==publication && view->deformation_active();
    }
    std::optional<Point> intersect(Point ray,Point dir) const {
        const double den=normal.x*dir.x+normal.y*dir.y+normal.z*dir.z;
        if(std::abs(den)<1e-10)return {};
        const auto t=(normal.x*(anchor.x-ray.x)+normal.y*(anchor.y-ray.y)+normal.z*(anchor.z-ray.z))/den;
        return Point{ray.x+t*dir.x,ray.y+t*dir.y,ray.z+t*dir.z};
    }
    void controls() {
        view->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl>{
            if(!current())return {};
            viewer::MotionControl c;
            c.show_lever=false;
            c.purple_guides=true;
            for(const auto& j:model->joints()){
                const auto p=world(model->location(j.node));
                if(j.parent>=0)c.joint_guides.emplace_back(world(model->location(j.parent)),p);
                c.nodes.push_back({p,false,{},j.node!=selected});
            }
            return c;
        },{},[this](Point ray,Point dir){
            if(!current()||selected<0)return;
            auto p=intersect(ray,dir);
            if(!p)return;
            const auto v=frame.local({p->x+offset.x,p->y+offset.y,p->z+offset.z});
            model->moveJoint(selected,QVector3D(float(v.x),float(v.z),float(-v.y))*.001f,&dragStart);
            updateVertices();
            if(!view->set_deformed_region(region))finishDrag(true);
        },[this](bool cancel){finishDrag(cancel);},{},[this](size_t index,Point ray,Point dir){
            if(!current()||index>=model->joints().size()||!buttons()->isEnabled())return false;
            const auto& joint=model->joints()[index];
            if(joint.parent<0)return false;
            anchor=world(model->location(joint.node));
            normal=dir;
            auto p=intersect(ray,dir);
            if(!p)return false;
            offset={anchor.x-p->x,anchor.y-p->y,anchor.z-p->z};
            selected=joint.node;
            dragStart=model->pose();
            return true;
        });
    }
    void resetDraft() {
        if(!current() || selected>=0)return;
        const auto previous=model->pose();
        try {
            model->resetPose();
            if(model->pose()==previous)return;
            updateVertices();
            if(view->set_deformed_region(region))return;
        } catch(const std::exception& error) {
            qWarning("Figure reset: %s",error.what());
        }
        model->setPose(previous);
        updateVertices();
        show_submission_error(tr("Cannot calculate this pose. The Part has not changed."));
    }
    void finishDrag(bool cancel) {
        if(selected<0)return;
        selected=-1;
        if(cancel && current()){
            model->setPose(dragStart);
            updateVertices();
            static_cast<void>(view->set_deformed_region(region));
        }
        dragStart.clear();
    }
public:
    PoseStrip(QWidget* owner, View* target, std::unique_ptr<Model> input, kernel::ModelEnvelope transform,
              bool revise, std::function<void(const QByteArray&)> apply)
        : PropertiesSubWindow(tr("Figure pose"),owner),view(target),model(std::move(input)),frame(transform),
          editing(revise),commit(std::move(apply)) {
        setObjectName("partFigurePose");
        setAttribute(Qt::WA_DeleteOnClose);
        findChild<QWidget*>("propertiesTitleBar")->hide();
        findChild<QWidget*>("propertiesContentScrollArea")->hide();
        if(!model->joints().empty()){
            auto* reset=buttons()->addButton(tr("Default pose"),QDialogButtonBox::ResetRole);
            reset->setObjectName("partFigureReset");
            reset->setIcon(resource_icon("restore"));
            reset->setToolTip(tr("Reset pose"));
            reset->setAutoDefault(false);
            connect(reset,&QPushButton::clicked,this,&PoseStrip::resetDraft);
        }
        set_initial_size({260,0});
    }
    const Model& figure() const {return *model;}
    void begin(const std::string& feature,const std::string& occurrence) {
        if(view->deformation_active()||view->rigid_motion_active())throw std::runtime_error("busy");
        original=view->mesh();
        camera=view->camera_state();
        auto scene=original;
        auto belongs=[&](const auto& ref){return ref.owner_id==feature && ref.instance_path==occurrence;};
        if(editing){
            scene.triangles.clear();scene.triangle_references.clear();
            for(size_t i=0;i<original.triangle_references.size();++i){
                const auto& ref=original.triangle_references[i];
                if(belongs(ref))continue;
                scene.triangle_references.push_back(ref);
                const auto first=original.triangles.begin()+3*i;
                scene.triangles.insert(scene.triangles.end(),first,first+3);
            }
            if(scene.triangles.size()==original.triangles.size())throw std::runtime_error("invisible");
            std::erase_if(scene.edges,[&](const auto& e){return belongs(e.reference);});
            std::erase_if(scene.points,[&](const auto& p){return belongs(p.reference);});
        }
        updateVertices();
        region.triangles=model->indices();
        for(const auto& material:model->materials()) {
            const kernel::FaceReference ref{"figure-preview",material.color.name().toStdString(),occurrence};
            for(int i=0;i<material.count;i+=3)region.triangle_references.push_back(ref);
        }
        View::DeformationRange range{scene.vertices.size(),scene.triangle_references.size(),scene.edges.size(),scene.points.size()};
        scene.vertices.insert(scene.vertices.end(),region.vertices.begin(),region.vertices.end());
        for(auto index:region.triangles)scene.triangles.push_back(std::uint32_t(range.vertex)+index);
        scene.triangle_references.insert(scene.triangle_references.end(),region.triangle_references.begin(),region.triangle_references.end());
        scene.original_references={};scene.dimensions.clear();scene.constraint_markers.clear();
        view->set_mesh(std::move(scene),!editing);
        if(!editing && original.triangles.empty())setFigureFrontView(*view);
        publication=view->base_mesh_revision();
        if(!view->begin_deformation(range,region))throw std::runtime_error("preview");
        controls();
    }
    void retire(bool accepted) {
        if(view&&publication&&view->base_mesh_revision()==publication){
            view->set_motion_control_callbacks({},{},{},{});
            if(!accepted) {
                view->set_mesh(std::move(original),false);
                if(!editing)view->set_camera_state(camera);
            }
        }
        publication=0;
    }
    ~PoseStrip() override {retire(false);}
    bool submit() override {
        if(editing && model->pose()==model->initial())return true;
        try {
            if(!current())throw std::runtime_error("expired");
            commit(model->glb());
            return true;
        } catch(const std::exception& error) {
            qWarning("Figure calculation: %s",error.what());
            show_submission_error(tr("Cannot calculate this pose. The Part has not changed."));
            return false;
        }
    }
};
} // namespace

// A rig has no original CAD edges. Trace material rims, sharp folds and
// principal outlines on the already posed display mesh. These transient
// strokes never enter the document, picking index or reference geometry.
std::vector<kernel::ViewerEdge> figurePreviewWire(const kernel::ViewerMesh& mesh, const std::string& owner,
                                                  const std::string& occurrence) {
    struct Side { QVector3D normal; bool rim = true; };
    std::unordered_map<std::uint64_t,Side> sides;
    const auto offset = [](kernel::Vec3 a,kernel::Vec3 b) {
        return QVector3D(float(a.x-b.x),float(a.y-b.y),float(a.z-b.z));
    };
    for (size_t t=0; t<mesh.triangle_references.size() && 3*t+2<mesh.triangles.size(); ++t) {
        const auto& tag=mesh.triangle_references[t];
        if (tag.owner_id!=owner || tag.instance_path!=occurrence || !kernel::figure::display_only(tag.semantic_key)) continue;
        const auto* v=mesh.triangles.data()+3*t;
        if (std::max({v[0],v[1],v[2]})>=mesh.vertices.size()) continue;
        const auto& p=mesh.vertices[v[0]];
        const auto normal=QVector3D::normal(offset(mesh.vertices[v[1]],p),offset(mesh.vertices[v[2]],p));
        if (normal.isNull()) continue;
        for (int i=0;i<3;++i) {
            const auto [a,b]=std::minmax(v[i],v[(i+1)%3]);
            auto [it,first]=sides.try_emplace((std::uint64_t(a)<<32)|b,Side{normal});
            if (first) continue;
            const auto& other=it->second.normal;
            it->second.rim=QVector3D::dotProduct(normal,other)<.8660254f;
            for (int axis=0;axis<3;++axis)
                if ((normal[axis]<-1.e-5f)!=(other[axis]<-1.e-5f)) it->second.rim=true;
        }
    }
    std::vector<kernel::ViewerEdge> wire;
    for (const auto& [key,side]:sides) if (side.rim) {
        kernel::ViewerEdge edge;
        edge.points={mesh.vertices[key>>32],mesh.vertices[std::uint32_t(key)]};
        wire.push_back(std::move(edge));
    }
    return wire;
}

void setFigureFrontView(viewer::MeshView& view) {
    // The library figures face -Y in Part coordinates. Keep the fitted scale
    // and publish the controls in their final screen positions on frame one.
    const auto q = QQuaternion::fromAxisAndAngle(1,0,0,-85.f)
                 * QQuaternion::fromAxisAndAngle(0,0,1,-16.f);
    auto state = view.camera_state();
    state[0]=q.scalar(); state[1]=q.x(); state[2]=q.y(); state[3]=q.z();
    view.set_camera_state(state);
}

const interchange::figure::Model* previewFigure(QWidget* owner) {
    auto* strip=dynamic_cast<PoseStrip*>(owner->findChild<QDialog*>("partFigurePose"));
    return strip && strip->isVisible()?&strip->figure():nullptr;
}

void editPartFigure(QWidget* owner, viewer::MeshView* view, QDialog*& active, workspace::Workspace& live, const QString& file,
                    const std::string& feature, std::function<void()> publish, bool reset) {
    if(active){active->raise();return;}
    const auto id=live.active_document_id();
    auto* part=live.open_part(id);
    if(!part)return;
    const auto& doc=part->session.document();
    const auto generation=part->session.data_generation();
    const auto revision=part->session.revision();
    const auto identity=part->runtime_identity;
    const auto body=doc.body_history.active_body_id();
    const auto occurrence=live.active_occurrence_path();
    kernel::ModelEnvelope frame;
    try {
        std::unique_ptr<Model> model;
        QString name;
        if(feature.empty()) {
            model=Model::read(file);
            name=QFileInfo(file).completeBaseName();
            if(!occurrence.empty())frame=view->mesh().annotation_frames.at({doc.document_id,occurrence});
        } else {
            const auto* entry=doc.find_container(feature);
            const auto* source=doc.body_owner_for_object(feature);
            if(!entry||!source||source->scope.id!=body||source->derived_copy||
               !entry->placement.reference_valid||entry->combine_mode==document::CombineMode::Subtract)
                throw std::runtime_error("owner");
            frame=occurrence.empty()?document::part_annotation_frames(doc).at({feature,{}})
                                    :view->mesh().annotation_frames.at({feature,occurrence});
            model=readEmbedded(entry->imported_step.source_path);
            if(reset)model->resetPose();
            name=QString::fromStdString(entry->name);
        }
        auto submit=[=,&live](const QByteArray& data){
            auto target=[&]{
                auto* current=live.open_part(id);
                if(!current||current->runtime_identity!=identity||live.active_document_id()!=id||
                   live.active_occurrence_path()!=occurrence||current->session.data_generation()!=generation||current->session.revision()!=revision||
                   current->session.document().body_history.active_body_id()!=body)
                    throw std::runtime_error("target");
                return current;
            };
            auto& session=target()->session;
            Result input{session.document(),session.calculated_boundaries(),{}};
            auto result=ui::run_background_task([input=std::move(input),data,name,feature]() mutable {
                return prepare(std::move(input),data,name,feature);
            });
            target();
            workspace::commit_part_document(live,id,std::move(result.document),std::move(result.calculated));
        };
        auto preview=std::make_unique<PoseStrip>(owner,view,std::move(model),frame,!feature.empty(),std::move(submit));
        preview->begin(feature,occurrence);
        auto* dialog=preview.release();
        active=dialog;
        QObject::connect(dialog,&QDialog::finished,owner,[&active,dialog,publish=std::move(publish),&live,id,revision](int result){
            if(active==dialog)active=nullptr;
            const auto* current=live.open_part(id);
            const bool changed=result==QDialog::Accepted&&current&&current->session.revision()!=revision;
            dialog->retire(changed);
            if(changed)publish();
        });
        dialog->show();
        dialog->move(view->mapTo(owner,QPoint(std::max(0,view->width()-dialog->width()-8),8)));
    } catch(const std::exception& e) {
        qWarning("Figure preview: %s",e.what());
        QMessageBox::warning(owner,QObject::tr("Figure pose"),QObject::tr("Invalid or unsupported GLB model."));
    }
}
} // namespace zima::app
