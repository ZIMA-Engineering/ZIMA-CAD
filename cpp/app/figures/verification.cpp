#include "verification.hpp"
#include "figure_tab.hpp"
#include "part_figure.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <zima/workspace/drawing_operations.hpp>
#include <zima/drawing/drawing_document.hpp>
#include "../assembly_workspace_window.hpp"
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <zima/kernel/figure_display.hpp>
#include <QFileDialog>
#include <QLineEdit>
#include <QMenu>
#include <QTreeWidget>
#include <QtEndian>
#include <array>
#include <cstring>
#include <iostream>

namespace zima::app {
int verify_figures(QApplication& app, AssemblyWorkspaceWindow& window) {
    auto check = [](bool ok, const char* why) {
        if (!ok)
            throw std::runtime_error(why);
    };
    QTemporaryDir tmp;
    QTimer errors;
    QObject::connect(&errors, &QTimer::timeout, [] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            std::cerr << box->text().toStdString() << '\n';
            box->reject();
        }
    });
    errors.start(200);
    try {
        using Model = FigureTab::Model;
        const auto library = qEnvironmentVariable(
            "ZIMA_VERIFY_FIGURE_DIRECTORY", QDir::current().filePath("config/lib/02-NATIVE/01-FIGURES"));
        const auto captures = qEnvironmentVariable("ZIMA_VERIFY_FIGURE_CAPTURE");
        check(tmp.isValid(), "temporary folder");
        auto digest = [](QString path) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return QByteArray{};
            return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
        };
        auto invalid = tmp.filePath("truncated.glb");
        QFile f(invalid);
        check(f.open(QIODevice::WriteOnly) && f.write("glTF") == 4, "write malformed test");
        f.close();
        bool rejected = false;
        try {
            Model::read(invalid);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        check(rejected, "bad GLB accepted");
        window.resize(1360, 860);
        window.show();
        const auto partCheck=qEnvironmentVariable("ZIMA_VERIFY_PART_GLB");
        if(!partCheck.isEmpty()){
            const auto source=qEnvironmentVariable("ZIMA_VERIFY_RIG_SOURCE",QDir(library).absoluteFilePath("Man-1800.glb"));
            const auto base=QFileInfo(partCheck).completeBaseName();
            const auto cmd=[&](QString text){
                auto r=window.execute_console_command(text);
                if(!r.ok)throw std::runtime_error(text.toStdString()+" "+r.code+" "+r.message);
                app.processEvents();
                return r.data;
            };
            auto mesh=[&]()->viewer::MeshView*{
                for(auto* gl:window.findChildren<QOpenGLWidget*>())
                    if(gl->isVisible())if(auto* v=dynamic_cast<viewer::MeshView*>(gl))return v;
                return nullptr;
            };
            const auto capture=[&](const QString& name){
                app.processEvents();
                if(auto* gl=mesh()){
                    gl->repaint();app.processEvents();
                    if(!captures.isEmpty())check(gl->grabFramebuffer().save(QDir(captures).filePath(name+"-gl.png")),"frame");
                }
                if(!captures.isEmpty())check(window.grab().save(QDir(captures).filePath(name+".png")),"capture");
            };
            const auto pose=[&]{return previewFigure(&window);};
            auto accept=[&](bool ok){
                auto* d=window.findChild<QDialog*>("partFigurePose");
                check(d && d->isVisible(),"missing pose dialog");
                QElapsedTimer timer;timer.start();
                d->findChild<QDialogButtonBox*>()->button(ok?QDialogButtonBox::Ok:QDialogButtonBox::Cancel)->click();
                app.processEvents();
                std::cout<<"Figure commit "<<ok<<" "<<timer.elapsed()<<"ms"<<std::endl;
                if(pose())capture("failed");
                check(!pose(),"pose confirmation failed");
                QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            };
            auto* tree=window.findChild<QTreeWidget*>("documentTree");check(tree,"tree");
            auto row=[&](const QString& role){
                for(QTreeWidgetItemIterator it(tree);*it;++it)
                    if((*it)->data(0,Qt::UserRole+3).toString()==role) return *it;
                throw std::runtime_error("missing figure tree row");
            };
            auto menuAction=[&](const char* menuName,const char* actionName){
                QTimer::singleShot(0,&window,[&,menuName,actionName]{
                    auto* menu=window.findChild<QMenu*>(menuName);
                    if(!menu)return;
                    auto* action=menu->findChild<QAction*>(actionName);
                    if(!action||!action->isEnabled()||action->icon().isNull()){menu->close();return;}
                    menu->setActiveAction(action);
                    if(!captures.isEmpty())menu->grab().save(QDir(captures).filePath(QString(menuName)+".png"));
                    QKeyEvent key(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&key);
                });
            };
            auto treeAction=[&](const char* role,const char* action){
                auto* item=row(role);
                for(auto* p=item->parent();p;p=p->parent())tree->expandItem(p);
                tree->setCurrentItem(item);tree->scrollToItem(item);app.processEvents();
                const auto kind=QString(role);
                if(!action)tree->itemDoubleClicked(item,0);
                else {
                    menuAction(kind=="part-body"?"partActivationMenu":
                               kind=="part-container-entity"?"importGeometryMenu":"partHistoryMenu",action);
                    tree->customContextMenuRequested(tree->visualItemRect(item).center());
                }
                app.processEvents();
            };
            const auto edit=[&](const char* role="part-container",const char* action="editHistoryObject"){
                treeAction(role,action);
                check(pose(),"missing pose action");
                return pose();
            };
            auto move=[&](const Model* model){
                auto* view=mesh();
                check(view&&view->deformation_active(),"inactive View");
                const auto nodes=view->motion_node_positions();
                const auto& joints=model->joints();
                check(nodes.size()==joints.size(),"grip count");
                auto index=[&](QString name)->size_t{
                    for(size_t i=0;i<joints.size();++i)if(joints[i].name==name)return i;
                    throw std::runtime_error("joint absent");
                };
                const auto hand=index("Hand.L");
                const auto root=index("UpperArm.L");
                const auto fixed=model->location(joints[root].node);
                const auto old=model->location(joints[hand].node);
                check(nodes[hand].has_value(),"hand off screen");
                const auto pt=*nodes[hand];
                auto mouse=[&](QEvent::Type type,QPointF p){
                    QMouseEvent e(type,p,view->mapToGlobal(p),
                        type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                        type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
                    QApplication::sendEvent(view,&e);
                };
                QElapsedTimer timer;timer.start();
                mouse(QEvent::MouseButtonPress,pt);
                for(int i=1;i<=12;++i){
                    mouse(QEvent::MouseMove,pt+QPointF(-2*i,-5*i));
                    view->repaint();
                }
                mouse(QEvent::MouseButtonRelease,pt+QPointF(-24,-60));
                app.processEvents();
                const auto delta=(model->location(joints[hand].node)-old).length();
                std::cout<<"12 View moves "<<timer.elapsed()<<"ms, displacement "<<delta<<"m"<<std::endl;
                check(delta>.01f && (model->location(joints[root].node)-fixed).length()<1.e-5,"view drag");
            };
            auto pos=[&](const Model* model){
                for(auto& j:model->joints())if(j.name=="Hand.L")return model->location(j.node);
                throw std::runtime_error("joint");
            };
            std::optional<QVector3D> importedHand;
            if(!QFileInfo::exists(partCheck)){
                cmd("new part "+base);
                QTimer picker;
                QObject::connect(&picker,&QTimer::timeout,[&]{
                    if(auto* d=qobject_cast<QFileDialog*>(QApplication::activeModalWidget())){
                        d->setDirectory(QFileInfo(source).absolutePath());d->selectFile(source);
                        if(auto* e=d->findChild<QLineEdit*>("fileNameEdit"))e->setText(source);
                        QMetaObject::invokeMethod(d,"accept",Qt::DirectConnection);
                    }
                });
                picker.start(70);
                auto* openAction=window.findChild<QAction*>("importDocumentAction");
                check(openAction&&openAction->isEnabled(),"missing import");
                openAction->trigger();picker.stop();app.processEvents();
                if(source.endsWith(".blend")&&!pose()){
                    for(auto* d:window.findChildren<QDialog*>())if(d->isVisible()){
                        auto* box=d->findChild<QDialogButtonBox*>();
                        if(box&&box->button(QDialogButtonBox::Ok)){
                            box->button(QDialogButtonBox::Ok)->click();
                            break;
                        }
                    }
                    app.processEvents();
                }
                check(pose(),"import");
                importedHand=pos(pose());
                move(pose());capture("part-insert");accept(true);
                cmd("save");capture("part");cmd("close");
            }
            check(window.open_document_path(partCheck),"open saved Part");app.processEvents();
            check(mesh() && mesh()->motion_node_positions().empty(),"leaked joint controls");
            check(std::ranges::none_of(mesh()->mesh().edges,[](const auto& edge){
                return edge.reference.semantic_key.starts_with("stl:edge:");
            }),"visible facet edges");
            const auto front = [&]{
                check(mesh()!=nullptr,"missing Part view");
                setFigureFrontView(*mesh());
                if(!captures.isEmpty())mesh()->set_reference_visibility(viewer::ReferenceVisibility::Origins,false);
            };
            front();
            capture("part-open");
            auto revision=cmd("history.list").at("revision");
            for(const char* action : std::array<const char*,3>{"activateBodyAction",nullptr,"editBodyDimensionsAction"}){
                treeAction("part-body",action);
                check(!pose() && mesh()->motion_node_positions().empty() && !mesh()->deformation_active(),
                      "Body command opened pose editor");
            }
            check(cmd("history.list").at("revision")==revision,"Body inspection changed Part");
            const auto start=pos(edit("part-container",nullptr));
            const auto neutral=importedHand.value_or(start);
            const auto resetDraft=[&]{
                auto* dialog=window.findChild<QDialog*>("partFigurePose");
                auto* reset=dialog?dialog->findChild<QPushButton*>("partFigureReset"):nullptr;
                check(reset && reset->isVisible() && reset->isEnabled() && !reset->icon().isNull(),"missing default pose button");
                if(!captures.isEmpty())check(dialog->grab().save(QDir(captures).filePath("pose-strip.png")),"pose strip");
                const auto base=mesh()->base_mesh_revision();
                const auto* before=pose();
                QElapsedTimer timer;timer.start();
                reset->click();app.processEvents();
                std::cout<<"Default pose preview "<<timer.elapsed()<<"ms"<<std::endl;
                check(pose() && pose()==before && mesh()->base_mesh_revision()==base && mesh()->deformation_active() &&
                      mesh()->motion_node_positions().size()==pose()->joints().size() &&
                      (pos(pose())-neutral).length()<1.e-5,"default pose preview");
            };
            const auto& joints=pose()->joints();
            const auto chest=std::ranges::find(joints,QStringLiteral("Chest"),&interchange::figure::Joint::name);
            check(chest!=joints.end(),"missing torso");
            const auto pt=mesh()->motion_node_positions().at(chest-joints.begin());
            check(pt.has_value(),"torso off screen");
            move(pose());accept(false);
            check(cmd("history.list").at("revision")==revision,"cancel");
            const auto mouse=[&](QEvent::Type type,Qt::MouseButton button){
                auto* view=mesh();
                QMouseEvent event(type,*pt,view->mapToGlobal(*pt),button,
                    type==QEvent::MouseButtonRelease?Qt::NoButton:button,Qt::NoModifier);
                QApplication::sendEvent(view,&event);
                app.processEvents();
            };
            const auto select=[&]{
                auto* item=row("part-container");
                const auto owner=item->data(0,Qt::UserRole).toString().toStdString();
                mesh()->clear_selection();
                mouse(QEvent::MouseMove,Qt::NoButton);
                const auto hover=mesh()->hovered_candidate();
                check(hover && hover->kind==viewer::CandidateKind::Container && hover->owner_id==owner,"figure hover");
                const auto ray=mesh()->ray_at(*pt);
                check(ray.has_value(),"torso ray");
                for(bool facesOnly : {true,false}){
                    viewer::ReferencePickQuery query;
                    query.edges=query.points=query.axes=!facesOnly;
                    const auto refs=viewer::ordered_viewer_candidates(mesh()->mesh(),{},ray->first,ray->second,
                        .01,false,false,false,nullptr,nullptr,{},nullptr,nullptr,&query);
                    check(std::ranges::none_of(refs,[&](const auto& r){
                        return kernel::figure::display_only(r.semantic_key) ||
                            (r.owner_id==owner && r.kind==viewer::CandidateKind::Container);
                    }),"visual surface offered as a CAD reference");
                }
                capture("part-hover");
                mouse(QEvent::MouseButtonPress,Qt::LeftButton);
                mouse(QEvent::MouseButtonRelease,Qt::LeftButton);
                const auto selected=mesh()->confirmed_candidate();
                check(selected && selected->owner_id==owner && selected->kind==viewer::CandidateKind::Container &&
                      row("part-container")->isSelected() && !pose(),"single click selection");
            };
            select();
            mouse(QEvent::MouseButtonDblClick,Qt::LeftButton);
            check(pose() && (pos(pose())-start).length()<1.e-5,"view double click");
            move(pose());resetDraft();resetDraft();
            move(pose());resetDraft();accept(!importedHand.has_value());
            check(mesh()->motion_node_positions().empty() && cmd("history.list").at("revision")==revision,"reset to initial pose");
            check((pos(edit("part-container-entity",nullptr))-start).length()<1.e-5,"tree double click");accept(false);
            check((pos(edit("part-container-entity"))-start).length()<1.e-5,"child edit");accept(false);
            const auto placement=[&](bool change){
                treeAction(change?"part-container-entity":"part-container","historyObjectProperties");
                QDialog* properties=nullptr;
                for(auto* d:window.findChildren<QDialog*>())
                    if(d->isVisible() && d->findChild<QWidget*>("primitiveReferenceTable"))properties=d;
                check(properties && !properties->findChild<QPushButton*>("primitiveAddOperation") &&
                    !properties->findChild<QPushButton*>("primitiveSubtractOperation"),"figure properties");
                const auto& wire=mesh()->transient_edges();
                check(!wire.empty() && !wire.front().points.empty(),"missing placement wire");
                if(change){
                    const auto before=wire.front().points.front();
                    auto* coordinate=properties->findChild<QDoubleSpinBox*>("primitiveTranslation");
                    check(coordinate,"missing numeric placement");
                    coordinate->setValue(coordinate->value()+25.);
                    app.processEvents();
                    const auto& moved=mesh()->transient_edges();
                    check(!moved.empty() && !moved.front().points.empty() &&
                        std::abs(moved.front().points.front().x-before.x-25.)<1.e-6,"placement preview did not follow X");
                    properties->reject();
                } else {
                    capture("part-placement");
                    properties->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
                    check(!properties->isVisible(),"unchanged placement OK");
                }
                app.processEvents();QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
            };
            placement(true);
            front();
            check((pos(edit())-start).length()<1.e-5,"cancel reset");accept(true);
            check(cmd("history.list").at("revision")==revision,"unchanged");
            move(edit());const auto target=pos(pose());capture("part-pose");
            check((target-start).length()>.02f,"hand displacement");accept(true);
            cmd("undo");check((pos(edit())-start).length()<1.e-5,"undo");accept(false);
            cmd("redo");check((pos(edit())-target).length()<1.e-5,"redo");accept(false);
            cmd("save");cmd("close");
            check(window.open_document_path(partCheck),"reopen");
            app.processEvents();front();capture("part-posed");
            check((pos(edit())-target).length()<1.e-5,"pose lost");capture("part-saved-rig");accept(false);
            const auto savedRevision=cmd("history.list").at("revision");
            placement(false);
            check(cmd("history.list").at("revision")==savedRevision,"unchanged placement committed");
            front();
            select();
            menuAction("partHistoryMenu","resetPartFigure");
            mouse(QEvent::MouseButtonPress,Qt::RightButton);
            mouse(QEvent::MouseButtonRelease,Qt::RightButton);
            check(pose() && (pos(pose())-neutral).length()<1.e-5,"view reset after reopening");
            accept(false);
            check(cmd("history.list").at("revision")==savedRevision &&
                  (pos(edit())-target).length()<1.e-5,"reset cancellation");accept(false);
            check((pos(edit("part-container-entity","resetPartFigure"))-neutral).length()<1.e-5,"child reset");
            accept(false);
            edit();resetDraft();accept(false);
            check(cmd("history.list").at("revision")==savedRevision &&
                  (pos(edit())-target).length()<1.e-5,"default pose cancellation");
            resetDraft();accept(true);
            cmd("undo");check((pos(edit())-target).length()<1.e-5,"reset undo");accept(false);
            cmd("redo");check((pos(edit())-neutral).length()<1.e-5,"reset redo");accept(false);
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_FIGURE_DRAWING")){
                auto [id,packet]=workspace::read_drawing_source(nullptr,std::filesystem::path(partCheck.toStdU16String()));
                check(!packet.triangles.empty(),"empty drawing");
                const auto edges=drawing::project_edges(packet,drawing::ViewOrientation::Front);
                check(!edges.empty()&&std::ranges::all_of(edges,[](const auto& edge){return edge.silhouette;}),
                      "drawing contains internal wires");
                std::cout<<"Figure drawing: "<<edges.size()<<" silhouette strokes"<<std::endl;
            }
            std::cout<<"Figure Part edit, cancel, unchanged, undo, redo, reopen passed"<<std::endl;
            return 0;
        }
        int opened = 0;
        for (QString name : {"Man-1800", "Woman-1680", "Boy-1360", "Girl-1260"}) {
            const QString source = QDir(library).filePath(name + ".glb");
            const auto before = digest(source);
            check(!before.isEmpty() && window.open_document_path(source), "library GLB did not open");
            app.processEvents();
            check(window.open_document_path(source), "reselect figure");
            app.processEvents();
            auto tabs = window.findChildren<QWidget*>("figureTab");
            check(tabs.size() == ++opened, "wrong number of tabs");
            FigureTab* tab = nullptr;
            for (auto* t : tabs)
                if (t->isVisible())
                    tab = dynamic_cast<FigureTab*>(t);
            check(tab, "active figure page");
            auto* view = tab->findChild<QOpenGLWidget*>("figureView");
            auto* picker = tab->findChild<QComboBox*>("figureJoint");
            auto* skeleton = tab->findChild<QPushButton*>("figureSkeleton");
            check(view && picker && skeleton && picker->count() == 17 && !tab->dirty(), "rig controls");
            auto& m = tab->model();
            auto joint = [&](QString label) {
                int k = picker->findText(label);
                check(k >= 0, "missing joint");
                return picker->itemData(k).toInt();
            };
            const auto hand = joint("Hand.L"), elbow = joint("Forearm.L"), shoulder = joint("UpperArm.L");
            const auto foot = joint("Foot.R");
            if(name=="Man-1800"){
                auto bounded=Model::fromGlb(m.glb());
                const auto head=joint("Head");
                const auto rest=bounded->pose()[head];
                const auto angle=[&]{
                    auto q=rest.conjugated()*bounded->pose()[head];
                    return 2.*std::atan2(q.x(),q.scalar())*180./3.141592653589793;
                };
                bounded->rotate(head,{1,0,0},85);
                check(std::abs(angle()-70)<.01,"head upper limit");
                bounded=Model::fromGlb(bounded->glb());
                bounded->rotate(head,{1,0,0},-155);
                check(std::abs(angle()+70)<.01,"reopened head lower limit");
            }
            const auto anchor = m.location(foot), start = m.location(hand), root = m.location(shoulder);
            const auto lenA = (m.location(elbow) - root).length(),
                       lenB = (start - m.location(elbow)).length();
            float lo = 1e6f, hi = -1e6f;
            for (const auto& v : m.vertices()) {
                lo = std::min(lo, v.position.y());
                hi = std::max(hi, v.position.y());
            }
            check(std::abs((hi - lo) * 1000 - name.section('-', 1).toFloat()) < 5, "height mismatch");
            const auto mouse = [&](QEvent::Type type, QPoint pt) {
                QMouseEvent e(type, pt, view->mapToGlobal(pt),
                              type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
                              Qt::NoModifier);
                QApplication::sendEvent(view, &e);
            };
            const auto capture = [&](QString suffix) {
                app.processEvents();
                const auto image = view->grabFramebuffer();
                check(!image.isNull(), "missing GL frame");
                int light = 0, colored = 0;
                for (int y = 0; y < image.height(); y += 4)
                    for (int x = 0; x < image.width(); x += 4) {
                        const auto pixel = image.pixelColor(x, y);
                        if (pixel.value() > 92) {
                            ++light;
                            if (pixel.saturation() > 55)
                                ++colored;
                        }
                    }
                check(light > 200 && colored > 100, "empty or uncolored GL frame");
                if (!captures.isEmpty())
                    check(image.save(QDir(captures).filePath(name + suffix + ".png")), "capture");
            };
            skeleton->click();
            capture("-rest");
            skeleton->click();
            const auto orig = m.vertices();
            const auto p = tab->jointPosition(hand);
            const auto dst = p + QPoint(view->height() / 16, -view->height() / 6);
            mouse(QEvent::MouseButtonPress, p);
            QElapsedTimer clock;
            clock.start();
            for (int step = 1; step <= 20; step++)
                mouse(QEvent::MouseMove, p + (dst - p) * step / 20.);
            mouse(QEvent::MouseButtonRelease, dst);
            auto elapsed = clock.elapsed();
            check(picker->currentData().toInt() == hand && tab->dirty() && tab->canUndo(), "mouse drag");
            auto moved = m.location(hand);
            check((moved - start).length() > .08f && (root - m.location(shoulder)).length() < 1e-5f &&
                      (anchor - m.location(foot)).length() < 1.e-5f,
                  "unexpected joint movement");
            check(std::abs((m.location(elbow) - root).length() - lenA) < 1.e-5f &&
                      std::abs((moved - m.location(elbow)).length() - lenB) < 1.e-5f,
                  "changed bone length");
            int movedVertices = 0;
            for (size_t k = 0; k < orig.size(); ++k)
                if ((orig[k].position - m.vertices()[k].position).length() > .01f)
                    ++movedVertices;
            check(movedVertices > 100, "skin is not moving");
            capture("-rig");
            if (!captures.isEmpty())
                check(window.grab().save(QDir(captures).filePath(name + "-window.png")), "window capture");
            skeleton->click();
            capture("-posed");
            auto* undo = window.findChild<QAction*>("undoAction");
            auto* redo = window.findChild<QAction*>("redoAction");
            check(undo && redo && undo->isEnabled() && !redo->isEnabled(), "workspace undo action");
            undo->trigger();
            check(!tab->dirty() && tab->canRedo() && (m.location(hand) - start).length() < 1.e-5f, "undo");
            check(redo->isEnabled() && !undo->isEnabled(), "workspace redo action");
            redo->trigger();
            check(tab->dirty() && (m.location(hand) - moved).length() < 1.e-5f, "redo");
            auto* plus = tab->findChild<QPushButton*>("figurePlus");
            auto* reset = tab->findChild<QPushButton*>("figureReset");
            check(plus && reset && reset->isEnabled(), "pose buttons");
            auto rotatedFrom = m.pose();
            plus->click();
            check(m.pose() != rotatedFrom, "rotation");
            tab->undo();
            check(m.pose() == rotatedFrom && tab->workingDirectory, "undo rotation");
            // Exercise the same source and working-directory checks as Save As.
            QDir work(tab->workingDirectory());
            check(work.mkpath("."), "working folder");
            QTemporaryDir output(work.filePath("figure-test-XXXXXX"));
            check(output.isValid(), "temporary output folder");
            const auto dstFile = output.filePath(name + QString::fromUtf8("-póza.glb"));
            auto stl = output.filePath(name + ".stl");
            check(tab->findChild<QPushButton*>("figureStl") && m.writeStl(stl) && !m.writeStl(stl) &&
                      tab->dirty(),
                  "static mesh export");
            QFile mesh(stl);
            check(mesh.open(QIODevice::ReadOnly), "read STL");
            const auto packet = mesh.readAll();
            check(packet.size() == 84 + 50 * qsizetype(m.indices().size() / 3) &&
                      qFromLittleEndian<quint32>(packet.constData() + 80) == m.indices().size() / 3,
                  "STL size");
            for (size_t j = 0; j < m.indices().size(); ++j) {
                const auto* v = packet.constData() + 84 + 50 * (j / 3) + 12 + 12 * (j % 3);
                const auto p = m.vertices()[m.indices()[j]].position;
                const auto expected = QVector3D(p.x(), -p.z(), p.y()) * 1000.f;
                for (int k = 0; k < 3; ++k) {
                    auto bits = qFromLittleEndian<quint32>(v + 4 * k);
                    float value;
                    std::memcpy(&value, &bits, sizeof(value));
                    check(value == expected[k], "STL did not preserve posed vertex in mm");
                }
            }
            check(tab->saveCopy(dstFile) && !tab->dirty(), "save new GLB");
            auto saved = digest(dstFile);
            if (!captures.isEmpty()) {
                const auto staticCopy = QDir(captures).filePath(name + "-demo.stl");
                if (!QFile::exists(staticCopy))
                    check(QFile::copy(stl, staticCopy), "demo STL");
                const auto copy = QDir(captures).filePath(name + "-demo.glb");
                if (!QFile::exists(copy))
                    check(QFile::copy(dstFile, copy), "demo GLB");
            }
            reset->click();
            check(tab->dirty() && (m.location(hand) - start).length() < 1.e-5f, "reset pose");
            check(!tab->saveCopy(dstFile) && digest(dstFile) == saved && digest(source) == before,
                  "file changed");
            auto reopened = Model::read(dstFile);
            check((reopened->location(hand) - moved).length() < 1e-5f &&
                      reopened->vertices().size() == orig.size(),
                  "restored pose");
            tab->undo();
            check(!tab->dirty(), "undo reset");
            for (size_t k = 0; k < orig.size(); ++k)
                check((reopened->vertices()[k].position - m.vertices()[k].position).length() < 1.e-5f,
                      "restored skin");
            const auto otherShoulder = joint("UpperArm.R");
            const auto opposite = reopened->location(otherShoulder);
            const auto arm = reopened->location(elbow);
            reopened->moveJoint(elbow, arm + QVector3D(.02f, .09f, .1f));
            check((reopened->location(otherShoulder) - opposite).length() < 1.e-5f &&
                      (reopened->location(elbow) - arm).length() > .01f,
                  "elbow rotated torso");
            const auto knee = joint("Shin.L"), ankle = joint("Foot.L"), hip = joint("Thigh.L");
            const auto hipFrom = m.location(hip), ankleFrom = m.location(ankle);
            const auto upper = (m.location(knee) - hipFrom).length(),
                       lower = (ankleFrom - m.location(knee)).length();
            reopened->moveJoint(ankle, ankleFrom + QVector3D(.08f, .1f, .12f));
            check((reopened->location(hip) - hipFrom).length() < 1.e-5f &&
                      (reopened->location(foot) - anchor).length() < 1.e-5f &&
                      (reopened->location(ankle) - ankleFrom).length() > .08f &&
                      std::abs((reopened->location(knee) - hipFrom).length() - upper) < 1.e-5f &&
                      std::abs((reopened->location(knee) - reopened->location(ankle)).length() - lower) <
                          1.e-5f,
                  "leg articulation");
            std::cout << name.toStdString() << " mouse drag 20 updates " << elapsed << " ms, moved vertices "
                      << movedVertices << ", button " << skeleton->text().toStdString() << std::endl;
        }
        std::cout << "Figure workspace verification passed" << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Figure verification failed: " << e.what() << std::endl;
        return 1;
    }
}
} // namespace zima::app
