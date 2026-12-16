#include "part_figure.hpp"
#include "../resource_icon.hpp"
#include <zima/interchange/figure.hpp>
#include <zima/document/object_annotation_frames.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/ui/named_list_row.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QPointer>
#include <QQuaternion>
#include <QVariantAnimation>
#include <numbers>
#include <zima/document/figure_source.hpp>
#include <zima/document/body_origin_attachment.hpp>
#include <zima/kernel/figure_mesh.hpp>
#include <zima/kernel/figure_display.hpp>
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

// Pose choices, saved poses and weight stay private until OK.
class PoseStrip final : public ui::PropertiesSubWindow {
    using Point = kernel::Vec3;
    using View = viewer::MeshView;
    QPointer<View> view;
    std::unique_ptr<Model> model;
    kernel::ModelEnvelope frame;
    kernel::ViewerMesh original,region;
    std::vector<unsigned> skinVertices;
    std::array<float,11> camera;
    struct CameraView {
        std::array<float,11> state;
        std::array<float,4> anchor;
        viewer::ProjectionMode mode;
        double fov;
        QQuaternion rotation() const {return {state[0],state[1],state[2],state[3]};}
        double lens() const {return mode==viewer::ProjectionMode::Perspective?fov:0.;}
    };
    std::optional<CameraView> previousView;
    QVariantAnimation flight{this};
    QCheckBox* eyes=nullptr;
    QComboBox* cameraJoint=nullptr;
    bool cameraDrag=false;
    EyeCamera dragCamera{};
    QPointF press;
    QVector3D startJoint,rightAxis,upAxis;
    float scalePerPixel{};
    std::uint64_t publication{};
    int selected=-1;
    bool heightDrag=false;
    Pose dragStart;
    Point anchor,normal,offset;
    bool editing;
    std::function<void(const QByteArray&)> commit;
    FigureSettings initialSettings,draft;
    std::vector<std::pair<QString,Stance>> presets;
    QListWidget* poseList=nullptr;
    QCheckBox* includeMass=nullptr;
    QDoubleSpinBox* mass=nullptr;
    QLineEdit* nameEdit=nullptr;

    Point world(QVector3D p) const {
        return frame.world({1000.*p.x(),-1000.*p.z(),1000.*p.y()});
    }
    CameraView snapshot() const {
        return {view->camera_state(),view->camera_viewport_anchor(),
                view->projection_mode(),view->camera_field_of_view()};
    }
    void showCamera(const CameraView& camera) {
        view->set_projection_mode(camera.mode);
        view->set_camera_state(camera.state,camera.fov);
        view->set_camera_viewport_anchor(camera.anchor);
    }
    void fly(const CameraView& from,const CameraView& to) {
        flight.stop();
        flight.disconnect(this);
        // Interpolate the optical centre, not the orbit pivot (which can
        // be kilometres behind the subject in a large assembly).
        connect(&flight,&QVariantAnimation::valueChanged,this,[this,from,to](const QVariant& value){
            if(!current()){flight.stop();return;}
            const float t=value.toFloat();
            if(t<=0 || t>=1)return;
            const auto q=QQuaternion::slerp(from.rotation(),to.rotation(),t);
            const auto fov=std::max(1.,std::lerp(from.lens(),to.lens(),t));
            const auto distance=[](float scale,double degrees) {
                return scale/std::tan(float(degrees*std::numbers::pi/360.));
            };
            const auto offset=[&](const CameraView& c) {
                const auto& s=c.state;
                auto p=QVector3D(s[8],s[9],s[10]);
                // Orthographic projection is the zero-angle limit. Keep its
                // framing plane fixed as perspective gradually takes over.
                if(c.lens()>0)p+=c.rotation().conjugated().rotatedVector({0,0,distance(s[4],c.fov)})
                                -q.conjugated().rotatedVector({0,0,distance(s[4],fov)});
                return p;
            };
            const auto p=(1-t)*offset(from)+t*offset(to);
            CameraView frame{{q.scalar(),q.x(),q.y(),q.z(),0,0,0,0,p.x(),p.y(),p.z()},
                             view->camera_viewport_anchor(),viewer::ProjectionMode::Perspective,fov};
            for(int i=4;i<=7;++i)frame.state[i]=std::lerp(from.state[i],to.state[i],t);
            for(int i=0;i<2;++i)frame.anchor[i]=std::lerp(from.anchor[i],to.anchor[i],t);
            showCamera(frame);
        });
        connect(&flight,&QVariantAnimation::finished,this,[this,to]{
            if(!current())return;
            showCamera(to);
            if(!eyes->isChecked())finishReturn();
        });
        showCamera(from);
        flight.start();
    }
    void lookThroughEyes(bool animate=false) {
        const auto eye=model->eyeCamera();
        if(!eye || !current())return;
        flight.stop();
        const auto start=snapshot();
        if(!previousView)previousView=start;
        const auto origin=world(eye->position);
        const auto direction=[&](QVector3D axis) {
            const auto p=world(eye->position+axis);
            return Point{p.x-origin.x,p.y-origin.y,p.z-origin.z};
        };
        view->set_editing_origin_visible(false);
        view->set_camera_frame(origin,direction(eye->forward),direction(eye->up),
                               viewer::ProjectionMode::Perspective,1.,eye->verticalDegrees);
        if(animate)fly(start,snapshot());
    }
    void finishReturn() {
        previousView.reset();
        view->set_editing_origin_visible(true);
    }
    void restoreView(bool animate=false) {
        flight.stop();
        if(!previousView || !current())return;
        if(animate){fly(snapshot(),*previousView);return;}
        showCamera(*previousView);
        finishReturn();
    }
    void updateVertices() {
        if(!skinVertices.empty()) {
            for(size_t i=0;i<skinVertices.size();++i)
                region.vertices[i]=world(model->vertices()[skinVertices[i]].position);
            return;
        }
        region.vertices.clear();
        region.vertices.reserve(model->vertices().size());
        for(const auto& v:model->vertices())region.vertices.push_back(world(v.position));
    }
    // Frozen GLB faces keep the authored triangle order, but number their
    // vertices locally per material. Bind the skin to this one occurrence
    // only when its complete display range is contiguous and unshared.
    bool bindDisplayedSkin(const std::string& feature,const std::string& occurrence) {
        const auto& mesh=view->mesh();
        const auto& refs=mesh.triangle_references;
        const auto& indices=model->indices();
        if(indices.empty() || mesh.triangles.size()!=3*refs.size())return false;
        size_t first=refs.size(),count=0;
        for(size_t i=0;i<refs.size();++i) {
            const auto& ref=refs[i];
            if(ref.owner_id!=feature || ref.instance_path!=occurrence)continue;
            if(!kernel::figure::display_only(ref.semantic_key))return false;
            if(!count)first=i;
            if(i!=first+count)return false;
            ++count;
        }
        if(count*3!=indices.size())return false;
        kernel::ViewerMesh skin;
        size_t start=first,materialIndex=0;
        for(const auto& material:model->materials()) {
            const auto key=std::string(kernel::figure::materialPrefix)+std::to_string(materialIndex++);
            const auto end=start+material.count/3;
            if(end>first+count || end<=start)return false;
            for(auto i=start;i<end;++i)if(refs[i].semantic_key!=key)return false;
            skin.triangle_references.append_repeated(end-start,refs[start]);
            start=end;
        }
        if(start!=first+count)return false;
        const auto begin=mesh.triangles.begin()+3*first,end=begin+indices.size();
        const auto [low,high]=std::minmax_element(begin,end);
        const size_t offset=*low,limit=size_t(*high)+1;
        if(limit>mesh.vertices.size() || limit-offset>indices.size())return false;
        const auto shared=[&](auto index){return index>=offset && index<limit;};
        if(std::any_of(mesh.triangles.begin(),begin,shared)||std::any_of(end,mesh.triangles.end(),shared))return false;
        skin.vertices.assign(mesh.vertices.begin()+offset,mesh.vertices.begin()+limit);
        skin.triangles.reserve(indices.size());
        std::vector<unsigned> mapping(skin.vertices.size(),~0u);
        for(size_t i=0;i<indices.size();++i) {
            const auto local=begin[i]-*low;
            const auto vertex=indices[i];
            if(vertex>=model->vertices().size() || (mapping[local]!=~0u && mapping[local]!=vertex))return false;
            mapping[local]=vertex;
            skin.triangles.push_back(local);
        }
        if(std::ranges::find(mapping,~0u)!=mapping.end())return false;
        if(!view->begin_deformation({offset,first,0,0},skin))return false;
        skinVertices=std::move(mapping);
        region=std::move(skin);
        return true;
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
    void endCameraDrag(bool cancel) {
        if(!cameraDrag)return;
        cameraDrag=false;
        finishDrag(cancel);
        if(cancel&&eyes->isChecked())lookThroughEyes();
    }

    bool eventFilter(QObject* object,QEvent* event) override {
        if(object!=view||!eyes||!eyes->isChecked()||!current())
            return PropertiesSubWindow::eventFilter(object,event);
        if(event->type()==QEvent::Wheel) {
            event->accept();
            return true;
        }
        if(cameraDrag&&(event->type()==QEvent::WindowDeactivate||event->type()==QEvent::Hide||
                (event->type()==QEvent::KeyPress&&static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape))) {
            endCameraDrag(true);
            return event->type()==QEvent::KeyPress;
        }
        if(event->type()==QEvent::MouseButtonPress) {
            const auto* mouse=static_cast<QMouseEvent*>(event);
            if(mouse->button()==Qt::MiddleButton&&cameraJoint->currentIndex()>0&&buttons()->isEnabled()) {
                const auto eye=model->eyeCamera();
                if(!eye||flight.state()==QAbstractAnimation::Running)return true;
                dragCamera=*eye;
                selected=cameraJoint->currentData().toInt();
                startJoint=model->location(selected);
                rightAxis=QVector3D::crossProduct(eye->forward,eye->up).normalized();
                upAxis=QVector3D::crossProduct(rightAxis,eye->forward).normalized();
                // Freeze the eye-plane basis at press. Camera motion caused
                // by bending the chain must not feed back into this drag.
                const float depth=std::max(.15f,(startJoint-eye->position).length());
                scalePerPixel=float(2.*depth*std::tan(eye->verticalDegrees*std::numbers::pi/360.)/
                    std::max(1,view->height()));
                press=mouse->position();
                dragStart=model->pose();
                cameraDrag=true;
                return true;
            }
        }
        if(cameraDrag&&event->type()==QEvent::MouseMove) {
            const auto* mouse=static_cast<QMouseEvent*>(event);
            if(!(mouse->buttons()&Qt::MiddleButton)){endCameraDrag(true);return true;}
            const auto delta=mouse->position()-press;
            if(delta.manhattanLength()<QApplication::startDragDistance()&&model->pose()==dragStart)return true;
            if(selected==dragCamera.joint) {
                const auto degrees=dragCamera.verticalDegrees/std::max(1,view->height());
                model->aimCamera(dragCamera,dragStart,float(delta.x()*degrees),float(-delta.y()*degrees));
            } else {
                const auto target=startJoint+(rightAxis*float(delta.x())-upAxis*float(delta.y()))*scalePerPixel;
                model->moveJoint(selected,target,&dragStart);
            }
            updateVertices();
            if(view->set_deformed_region(region))lookThroughEyes();
            else endCameraDrag(true);
            return true;
        }
        if(cameraDrag&&event->type()==QEvent::MouseButtonRelease&&
                static_cast<QMouseEvent*>(event)->button()==Qt::MiddleButton) {
            endCameraDrag(false);return true;
        }
        return PropertiesSubWindow::eventFilter(object,event);
    }
    void controls() {
        view->set_motion_control_callbacks([this]()->std::optional<viewer::MotionControl>{
            if(!current() || previousView)return {};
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
            if(heightDrag) {
                auto pose=dragStart;
                pose.rootY+=float((v.z-frame.local(anchor).z)*.001);
                if(!std::isfinite(pose.rootY) || std::abs(pose.rootY)>=1.e8f)return;
                model->setPose(pose);
            } else model->moveJoint(selected,QVector3D(float(v.x),float(v.z),float(-v.y))*.001f,&dragStart);
            updateVertices();
            if(!view->set_deformed_region(region))finishDrag(true);
        },[this](bool cancel){finishDrag(cancel);},{},[this](size_t index,Point ray,Point dir){
            if(!current()||index>=model->joints().size()||!buttons()->isEnabled())return false;
            const auto& joint=model->joints()[index];
            heightDrag=joint.parent<0;
            if(heightDrag && (!model->hasLibraryRig() || index!=0))return false;
            anchor=world(model->location(joint.node));
            normal=dir;
            if(heightDrag) {
                // Use a plane containing the local up axis. In a plan view
                // the height is indeterminate, so leave the grip at rest.
                const auto up=frame.axes[2];
                const auto dot=up.x*dir.x+up.y*dir.y+up.z*dir.z;
                normal={dir.x-up.x*dot,dir.y-up.y*dot,dir.z-up.z*dot};
                if(normal.x*normal.x+normal.y*normal.y+normal.z*normal.z<1.e-6)return false;
            }
            auto p=intersect(ray,dir);
            if(!p)return false;
            offset={anchor.x-p->x,anchor.y-p->y,anchor.z-p->z};
            selected=joint.node;
            if(cameraJoint)cameraJoint->setCurrentIndex(std::max(0,cameraJoint->findData(selected)));
            dragStart=model->pose();
            return true;
        });
    }
    void preview(const Pose& next,int row,std::optional<Stance> support={}) {
        if(!current() || selected>=0)return;
        const auto previous=model->pose();
        poseList->setCurrentRow(row);
        try {
            if(next!=previous)model->setPose(next);
            if(support) {
                const auto aligned=model->onSupport(*support);
                if(aligned!=model->pose())model->setPose(aligned);
            }
            if(model->pose()==previous)return;
            updateVertices();
            if(view->set_deformed_region(region)) {
                if(eyes && eyes->isChecked())lookThroughEyes();
                return;
            }
        } catch(const std::exception& error) {
            qWarning("Figure pose: %s",error.what());
        }
        poseList->setCurrentRow(-1);
        model->setPose(previous);
        updateVertices();
        show_submission_error(tr("Cannot calculate this pose. The Part has not changed."));
    }
    void refreshPoses() {
        poseList->clear();
        for(const auto& [label,stance]:presets)ui::append_named_list_row(poseList,label);
        for(const auto& saved:draft.poses) {
            ui::append_named_list_row(poseList,saved.name,"partFigureDeletePose",tr("Delete pose"),
                [this](QListWidgetItem* item){
                    const int index=poseList->row(item)-int(presets.size());
                    if(index<0 || index>=int(draft.poses.size()))return;
                    draft.poses.erase(draft.poses.begin()+index);
                    refreshPoses();
                });
        }
        int currentRow=-1;
        for(int i=0;i<int(draft.poses.size());++i)
            if(draft.poses[i].pose==model->pose())currentRow=int(presets.size())+i;
        for(int i=0;currentRow<0 && i<int(presets.size());++i) {
            const auto stance=presets[i].second;
            if(model->stance(stance).rotations==model->pose().rotations && model->onSupport(stance)==model->pose())
                currentRow=i;
        }
        poseList->setCurrentRow(currentRow);
        if(currentRow>=0)poseList->scrollToItem(poseList->item(currentRow));
    }
    void savePose() {
        const auto name=nameEdit->text().trimmed();
        if(name.isEmpty() || !current() || selected>=0)return;
        for(int i=0;i<poseList->count();++i)
            if(poseList->item(i)->data(Qt::AccessibleTextRole).toString().compare(name,Qt::CaseInsensitive)==0){
                show_submission_error(tr("A pose with this name already exists."));
                nameEdit->selectAll();
                return;
            }
        draft.poses.push_back({name,model->pose()});
        nameEdit->clear();
        show_submission_error({});
        refreshPoses();
    }
    void buildEditor() {
        setProperty("expandBottomTable",true);
        draft=initialSettings=model->settings();
        auto* weightRow=new QHBoxLayout;
        includeMass=new QCheckBox(tr("Include in mass"),this);
        includeMass->setObjectName("partFigureIncludeMass");
        includeMass->setChecked(draft.includeMass);
        weightRow->addWidget(includeMass,1);
        mass=new QDoubleSpinBox(this);
        mass->setObjectName("partFigureMass");
        mass->setDecimals(3);
        mass->setRange(0.,1.e9);
        mass->setSuffix(QStringLiteral(" kg"));
        mass->setValue(draft.massKg);
        mass->setEnabled(draft.includeMass);
        connect(includeMass,&QCheckBox::toggled,mass,&QWidget::setEnabled);
        weightRow->addWidget(mass);
        const auto libraryMass=model->libraryMassKg();
        if(model->hasLibraryRig()){
            auto* restore=new QPushButton(resource_icon("restore"),{},this);
            restore->setAutoDefault(false);
            restore->setObjectName("partFigureDefaultMass");
            restore->setToolTip(tr("Default mass"));
            restore->setAccessibleName(restore->toolTip());
            restore->setFixedWidth(34);
            restore->setEnabled(draft.includeMass);
            connect(includeMass,&QCheckBox::toggled,restore,&QWidget::setEnabled);
            connect(restore,&QPushButton::clicked,this,[this,libraryMass]{mass->setValue(libraryMass);});
            weightRow->addWidget(restore);
            presets={{tr("Standing"),Stance::Standing},{tr("Sitting"),Stance::Sitting},
                {tr("Driving"),Stance::Driving},{tr("Kneeling"),Stance::Kneeling},
                {tr("Squatting"),Stance::Squatting},{tr("Bending forward"),Stance::Bending},
                {tr("Arms forward"),Stance::Reaching},{tr("Arms raised"),Stance::Raised},
                {tr("Lying on back"),Stance::Lying},{tr("On a ladder"),Stance::Climbing},
                {tr("Walking"),Stance::Walking}};
        }
        content_layout()->addLayout(weightRow);
        auto* heading=new QHBoxLayout;
        heading->addWidget(new QLabel(tr("Poses"),this),1);
        if(model->eyeCamera() && !view->fly_navigation_enabled()) {
            flight.setObjectName("partFigureFlight");
            flight.setStartValue(0.);
            flight.setEndValue(1.);
            flight.setDuration(220);
            flight.setEasingCurve(QEasingCurve::InOutQuad);
            eyes=new QCheckBox(tr("View from camera"),this);
            eyes->setObjectName("partFigureEyes");
            connect(eyes,&QCheckBox::toggled,this,[this](bool on){
                if(on)lookThroughEyes(true);
                else {endCameraDrag(true);restoreView(true);}
            });
            heading->addWidget(eyes);
            cameraJoint=new QComboBox(this);
            cameraJoint->setObjectName("figureCameraJoint");
            cameraJoint->addItem(tr("Select a joint for middle-button dragging"),-1);
            for(const auto& joint:model->joints())if(joint.parent>=0)
                cameraJoint->addItem(joint.name,joint.node);
            cameraJoint->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            cameraJoint->setToolTip(tr("Select a joint before switching to the camera, then drag with the middle mouse button."));
            content_layout()->addWidget(cameraJoint);
            view->installEventFilter(this);
        }
        if(model->hasLibraryRig()){
            auto* ground=new QPushButton(tr("Place on ground"),this);
            ground->setObjectName("partFigureGround");
            ground->setAutoDefault(false);
            ground->setToolTip(tr("Align the lowest point to the local XY plane. Drag the hips to adjust the height."));
            connect(ground,&QPushButton::clicked,this,[this]{
                const auto pose=model->onSupport();
                if(pose!=model->pose())preview(pose,-1);
            });
            heading->addWidget(ground);
        }
        content_layout()->addLayout(heading);
        poseList=new ui::NamedPresetList(int(presets.size()),this);
        poseList->setObjectName("partFigurePoses");
        content_layout()->addWidget(poseList,1);
        refreshPoses();
        const auto choose=[this](QListWidgetItem* item){
            const int row=poseList->row(item);
            if(row<0)return;
            if(row<int(presets.size()))preview(model->stance(presets[row].second),row,presets[row].second);
            else preview(draft.poses.at(row-presets.size()).pose,row);
        };
        connect(poseList,&QListWidget::itemClicked,this,choose);
        connect(poseList,&QListWidget::itemActivated,this,choose);
        auto* row=new QHBoxLayout;
        row->addWidget(new QLabel(tr("Name"),this));
        nameEdit=new QLineEdit(this);
        nameEdit->setObjectName("partFigurePoseName");
        nameEdit->setMaxLength(1024);
        row->addWidget(nameEdit,1);
        auto* save=new QPushButton(tr("Save"),this);
        save->setObjectName("partFigureSavePose");
        save->setAutoDefault(false);
        save->setEnabled(false);
        connect(nameEdit,&QLineEdit::textChanged,save,[save](const QString& name){save->setEnabled(!name.trimmed().isEmpty());});
        connect(save,&QPushButton::clicked,this,&PoseStrip::savePose);
        row->addWidget(save);
        content_layout()->addLayout(row);
    }
    void finishDrag(bool cancel) {
        if(selected<0)return;
        selected=-1;
        if(cancel && current()){
            model->setPose(dragStart);
            updateVertices();
            static_cast<void>(view->set_deformed_region(region));
        }
        if(!cancel && poseList && dragStart!=model->pose())poseList->setCurrentRow(-1);
        dragStart.clear();
    }
public:
    PoseStrip(QWidget* owner, View* target, std::unique_ptr<Model> input, kernel::ModelEnvelope transform,
              bool revise, std::function<void(const QByteArray&)> apply)
        : PropertiesSubWindow(tr("Figure pose"),owner),view(target),model(std::move(input)),frame(transform),
          editing(revise),commit(std::move(apply)) {
        setObjectName("partFigurePose");
        setAttribute(Qt::WA_DeleteOnClose);
        if(model->joints().empty()){
            findChild<QWidget*>("propertiesTitleBar")->hide();
            findChild<QWidget*>("propertiesContentScrollArea")->hide();
            set_initial_size({260,0});
        }else{
            buildEditor();
            auto* reset=buttons()->addButton(tr("Default pose"),QDialogButtonBox::ResetRole);
            reset->setObjectName("partFigureReset");
            reset->setIcon(resource_icon("restore"));
            reset->setToolTip(tr("Reset pose"));
            reset->setAutoDefault(false);
            connect(reset,&QPushButton::clicked,this,[this]{preview(model->defaultPose(),presets.empty()?-1:0);});
            set_initial_size({380,0});
        }
    }
    const Model& figure() const {return *model;}
    void begin(const std::string& feature,const std::string& occurrence) {
        if(view->deformation_active()||view->rigid_motion_active())throw std::runtime_error("busy");
        if(editing && bindDisplayedSkin(feature,occurrence)) {
            publication=view->base_mesh_revision();
            if(model->pose()!=model->initial()) {
                updateVertices();
                if(!view->set_deformed_region(region))throw std::runtime_error("preview");
            }
            if(poseList)view->set_editing_origin_visible(true);
            controls();
            return;
        }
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
        if(poseList)view->set_editing_origin_visible(true);
        controls();
    }
    void retire(bool accepted) {
        if(view)view->removeEventFilter(this);
        endCameraDrag(!accepted);
        restoreView();
        if(view && publication && poseList)view->set_editing_origin_visible(false);
        if(view&&publication&&view->base_mesh_revision()==publication){
            view->set_motion_control_callbacks({},{},{},{});
            if(!skinVertices.empty())view->end_deformation();
            else if(!accepted) {
                view->set_mesh(std::move(original),false);
                if(!editing)view->set_camera_state(camera);
            }
        }
        publication=0;
    }
    ~PoseStrip() override {retire(false);}
    bool submit() override {
        if(mass) {
            draft.massKg=mass->value();
            draft.includeMass=includeMass->isChecked();
            if(draft.includeMass && draft.massKg<=0) {
                show_submission_error(tr("Enter a positive mass."));
                return false;
            }
        }
        const bool samePose=editing && model->pose()==model->initial();
        const bool sameSettings=draft==initialSettings;
        if(samePose && sameSettings)return true;
        try {
            if(!current())throw std::runtime_error("expired");
            const auto data=model->glb(sameSettings?nullptr:&draft);
            if(data.isEmpty())throw std::runtime_error("GLB");
            commit(data);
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
        if ((!owner.empty() && tag.owner_id!=owner) || tag.instance_path!=occurrence || !kernel::figure::display_only(tag.semantic_key)) continue;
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
            // The imported source URI participates in the calculated fingerprint,
            // including changes to named poses or mass alone.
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
