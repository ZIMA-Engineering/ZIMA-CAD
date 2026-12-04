#include "assembly_navigation_ui_verification.hpp"
#include "assembly_workspace_window.hpp"
#include "primitive_properties_dialog.hpp"
#include "sketch_properties_dialog.hpp"
#include <zima/kernel/calculation_diagnostics.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/document/placement_reference_geometry.hpp>
#include <zima/viewer/mesh_view.hpp>
#include <zima/viewer/shading.hpp>
#include "../tests/shading_reference.hpp"
#include "../tests/placement_index_reference.hpp"
#include <zima/document/viewer_packet_json.hpp>
#include <unordered_map>
#include <QApplication>
#include <QCursor>
#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QMessageBox>
#include <QMouseEvent>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuaternion>
#include <QTimer>
#include <QScopeGuard>
#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QRegularExpression>
#include <QPointer>
#include <QFileInfo>
#include <QFile>
#include <QKeyEvent>
#include <QMenu>
#include <QTabBar>
#include <QThreadPool>
#include <QTreeWidget>
#include <QTableWidget>
#include <QWindow>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <numeric>

namespace zima::app {
namespace {
#include "assembly_existing_properties_ui_verification.inc"
#include "standalone_part_properties_performance.inc"
#include "assembly_reference_entry_performance.inc"
#include "assembly_sketch_performance.inc"
#include "assembly_drag_history_performance.inc"
#include "assembly_part_hole_refresh_performance.inc"
class NavigationPaintCounter final : public QObject {
public:
    std::size_t paints{};
    bool eventFilter(QObject*,QEvent* event) override {
        if(event->type()==QEvent::Paint)++paints;
        return false;
    }
};
void verify_assembly_lifecycle(QApplication& application,AssemblyWorkspaceWindow& window,viewer::MeshView& view) {
    const auto copy=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_WRITE_COPY");
    if(copy.isEmpty())return;
    const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    const auto directory=QFileInfo(copy).canonicalFilePath();
    check(!directory.isEmpty()&&QDir::fromNativeSeparators(directory).contains("/build/verification/",Qt::CaseInsensitive)&&
        QFileInfo(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")).canonicalPath()==directory,
        "Lifecycle writes require an explicitly selected private verification copy");
    const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();view.repaint();view.makeCurrent();view.context()->functions()->glFinish();view.doneCurrent();};
    const auto measure=[&](const char* label,auto operation) {
        QThreadPool::globalInstance()->waitForDone();
        QElapsedTimer timer;timer.start();operation();flush();
        std::cout<<"Assembly lifecycle "<<label<<" ms="<<timer.nsecsElapsed()/1e6<<std::endl;
    };
    auto* tree=window.findChild<QTreeWidget*>("documentTree");
    auto* tabs=window.findChild<QTabBar*>("documentTabs");
    check(tree&&tabs,"Missing lifecycle Tree/tabs");
    const auto top_id=tabs->tabData(tabs->currentIndex());
    const auto camera=view.camera_state();const auto calculations=kernel::body_calculation_count.load();
    const auto triangles=view.mesh().triangles.size();
    std::set<std::string> paths;
    for(const auto& face:view.mesh().triangle_references)if(!face.instance_path.empty())paths.insert(face.instance_path);
    QString path;
    for(QTreeWidgetItemIterator it(tree);*it&&path.isEmpty();++it) {
        const auto candidate=(*it)->data(0,Qt::UserRole+1).toString();
        if(candidate.isEmpty())continue;
        const auto decoded=assembly::InstancePath::decode(candidate.toStdString());
        if(decoded.occurrence_ids.size()==1&&(*it)->data(0,Qt::UserRole).toString().toStdString()==decoded.occurrence_ids.back()&&
            std::ranges::any_of(paths,[&](const auto& visible){return visible.starts_with(candidate.toStdString());}))path=candidate;
    }
    check(!path.isEmpty(),"No displayed immediate component for visibility timing");
    for(bool hide:{true,false}) {
        QTreeWidgetItem* row=nullptr;
        for(QTreeWidgetItemIterator it(tree);*it;++it)
            if((*it)->data(0,Qt::UserRole+1).toString()==path&&(*it)->data(0,Qt::UserRole).toString().toStdString()==
                assembly::InstancePath::decode(path.toStdString()).occurrence_ids.back()){row=*it;break;}
        check(row,"Visibility timing row missing");
        for(auto* parent=row->parent();parent;parent=parent->parent())parent->setExpanded(true);
        tree->scrollToItem(row);flush();bool invoked=false;
        measure(hide?"hide-component":"show-component",[&] {
            QTimer::singleShot(0,&window,[&] {
                auto* menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());if(!menu)return;
                for(auto* action:menu->actions())if(action->text()==QObject::tr(hide?"Skrýt":"Zobrazit")) {
                    invoked=true;menu->setActiveAction(action);QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
                    QApplication::sendEvent(menu,&enter);return;
                }
                menu->close();
            });
            tree->customContextMenuRequested(tree->visualItemRect(row).center());
        });
        check(invoked,"Visibility timing did not invoke the real menu action");
        check(hide?view.mesh().triangles.size()<triangles:view.mesh().triangles.size()==triangles,
            "Visibility timing left unexpected geometry");
        check(view.camera_state()==camera,"Visibility timing moved the camera");
    }
    auto* save=window.findChild<QAction*>("saveDocumentAction");check(save&&save->isEnabled(),"Save action unavailable");
    for(const auto* label:{"save-after-visibility","save-unchanged"}) {
        measure(label,[&]{save->trigger();});
        check(!tabs->tabText(tabs->currentIndex()).contains('*'),"Assembly remained dirty after Save");
        check(view.camera_state()==camera&&view.mesh().triangles.size()==triangles,"Save changed camera or geometry");
    }
    auto peer=document::PartDocument::create_default();
    const auto peer_path=QDir(directory).filePath("navigation-peer.prtz");
    peer.save(std::filesystem::u8path(peer_path.toStdString()));
    measure("open-empty-peer",[&]{check(window.open_document_path(peer_path),"Cannot open tab timing peer");});
    const auto peer_id=tabs->tabData(tabs->currentIndex());
    const auto select=[&](const QVariant& id) {
        for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==id){tabs->setCurrentIndex(i);return;}
        throw std::runtime_error("Timing document tab missing");
    };
    for(int repeat=0;repeat<2;++repeat) {
        measure("tab-to-assembly",[&]{select(top_id);});
        std::cout<<"Assembly tab triangles="<<view.mesh().triangles.size()<<" expected="<<triangles<<std::endl;
        if(view.camera_state()!=camera)for(std::size_t i=0;i<camera.size();++i)
            if(view.camera_state()[i]!=camera[i])std::cerr<<"Assembly camera slot "<<i<<": "<<camera[i]<<" -> "<<view.camera_state()[i]<<std::endl;
        check(view.mesh().triangles.size()==triangles,"Tab restoration changed Assembly geometry");
        check(view.camera_state()==camera,"Tab restoration changed Assembly camera");
        measure("tab-to-empty-part",[&]{select(peer_id);});
    }
    select(top_id);flush();
    auto* close=window.findChild<QAction*>("closeDocumentAction");check(close&&close->isEnabled(),"Close action unavailable");
    measure("close-assembly",[&]{close->trigger();});
    for(int i=0;i<tabs->count();++i)check(tabs->tabData(i)!=top_id,"Assembly tab did not close");
    check(kernel::body_calculation_count.load()==calculations,"Lifecycle display/save invoked a body calculation");
    QElapsedTimer retirement;retirement.start();QThreadPool::globalInstance()->waitForDone();
    std::cout<<"Assembly lifecycle background-retirement ms="<<retirement.nsecsElapsed()/1e6<<std::endl;
}
}
int verify_assembly_navigation_ui(QApplication& application,AssemblyWorkspaceWindow& window,
        const std::filesystem::path&) {
    try {
        const auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
        const auto flush=[&]{application.processEvents();QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);application.processEvents();};
        QTimer modal_errors;
        QObject::connect(&modal_errors,&QTimer::timeout,[]{
            if(auto* box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                std::cerr<<"Assembly navigation dialog: "<<box->text().toStdString()<<std::endl;box->reject();
            }
        });modal_errors.start(100);
        window.resize(1300,900);window.show();window.showNormal();window.raise();flush();
        check(window.windowHandle()&&window.windowHandle()->isExposed(),
            "Navigation timing requires an exposed window; a hidden repaint is not a rendered frame");
        auto* view=dynamic_cast<viewer::MeshView*>(window.findChild<QOpenGLWidget*>());check(view,"Assembly navigation View is missing");
        const QSize requested_viewport(qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_WIDTH"),
            qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_HEIGHT"));
        if(requested_viewport.isValid()&&!requested_viewport.isEmpty()) {
            // Dock and translated toolbar widths may differ between runs.
            // Establish the requested View before the initial model fit.
            view->setFixedSize(requested_viewport);flush();
            check(view->size()==requested_viewport,"Cannot establish the requested navigation viewport");
        }
        QCursor::setPos(window.mapToGlobal(QPoint(5,5)));
        QElapsedTimer timer;timer.start();
        check(window.open_document_path(qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE")),"Cannot open Assembly navigation fixture");
        flush();
        if(requested_viewport.isValid()&&!requested_viewport.isEmpty())
            check(view->size()==requested_viewport,"Opening the Assembly changed the requested navigation viewport");
        NavigationPaintCounter paint_counter;view->installEventFilter(&paint_counter);
        const auto finish=[&]{view->makeCurrent();check(view->context(),"Missing GL context");view->context()->functions()->glFinish();view->doneCurrent();};
        const auto render_frame=[&] {
            // QWidget::repaint can be coalesced by the backing store. Wait for
            // both an actual View paint and presentation of that updated FBO.
            const auto paints=paint_counter.paints;
            bool presented=false;QEventLoop frame;
            const auto connection=QObject::connect(view,&QOpenGLWidget::frameSwapped,&frame,[&] {
                if(paint_counter.paints>paints){presented=true;frame.quit();}
            });
            QTimer::singleShot(5000,&frame,&QEventLoop::quit);
            view->update();frame.exec();QObject::disconnect(connection);
            check(presented,"Navigation timing did not paint and present the requested View frame");
            finish();
            return paint_counter.paints-paints;
        };
        render_frame();
        std::cout<<"Assembly open and first frame ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        view->makeCurrent();
        std::cout<<"Assembly GL renderer="<<reinterpret_cast<const char*>(view->context()->functions()->glGetString(GL_RENDERER))
            <<" version="<<reinterpret_cast<const char*>(view->context()->functions()->glGetString(GL_VERSION))<<std::endl;
        view->doneCurrent();
        QEventLoop settle;QTimer::singleShot(300,&settle,&QEventLoop::quit);settle.exec();
        const auto& mesh=view->mesh();
        std::cout<<"Assembly viewport="<<view->width()<<'x'<<view->height()<<" dpr="<<view->devicePixelRatioF()
            <<" vertices="<<mesh.vertices.size()<<" triangles="<<mesh.triangles.size()/3
            <<" display_edges="<<mesh.edges.size()<<" reference_edges="<<mesh.original_references.edges.size()
            <<" points="<<mesh.points.size()<<" axes="<<mesh.axes.size()<<std::endl;
        check(!mesh.triangles.empty(),"Assembly fixture has no displayed geometry");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_LOADING_ONLY"))return 0;
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_DRAG_HISTORY")) {
            verify_assembly_drag_history(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PART_HOLE_REFRESH")) {
            verify_assembly_part_hole_refresh(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SKETCH_LIFECYCLE")) {
            verify_assembly_sketch_lifecycle(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_STANDALONE_PART_PROPERTIES")) {
            verify_standalone_part_properties(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_ENTRY")) {
            verify_assembly_reference_entry(application,window,*view,render_frame);return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_PROPERTIES")) {
            verify_existing_assembly_properties(application,window,*view,render_frame);return 0;
        }
        const auto state=window.execute_console_command("documents").data;
        const auto revision=view->base_mesh_revision();
        const auto calculations=kernel::body_calculation_count.load();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_SHADING")) {
            for(int sample=0;sample<3;++sample) {
                std::vector<float> old,now;double old_ms{},now_ms{};
                const auto baseline=[&]{timer.restart();old=zima::test::reference_shaded_triangle_vertices(mesh);old_ms=timer.nsecsElapsed()/1e6;};
                const auto changed=[&]{timer.restart();now=viewer::shaded_triangle_vertices(mesh);now_ms=timer.nsecsElapsed()/1e6;};
                if(sample%2){changed();baseline();}else{baseline();changed();}
                check(old.size()==now.size()&&(old.empty()||std::memcmp(old.data(),now.data(),old.size()*sizeof(float))==0),
                    "Assembly shading index changed vertex or normal bytes");
                std::cout<<"Assembly shading sample="<<sample<<" baseline_ms="<<old_ms<<" indexed_ms="<<now_ms
                    <<" floats="<<now.size()<<" byte_exact=true"<<std::endl;
            }
            check(kernel::body_calculation_count.load()==calculations&&view->base_mesh_revision()==revision,
                "Shading comparison changed the model");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_IDENTIFIER_STORAGE")) {
            // Isolated representation experiment; the application packet stays
            // untouched. Timings are identity storage only, not a product speedup.
            const auto& source=view->mesh().original_references;
            const bool face_fields=qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_FACE_IDENTIFIER_STORAGE");
            const std::vector<std::string_view> fields=face_fields
                ?std::vector<std::string_view>{"face-owner","face-semantic"}
                :std::vector<std::string_view>{"occurrence"};
            for(const auto field:fields) {
            std::vector<std::string_view> paths;
            paths.reserve(source.triangle_references.size()+source.edges.size()+source.points.size()+source.axes.size());
            for(const auto& ref:source.triangle_references)paths.push_back(field=="face-owner"
                ?std::string_view(ref.owner_id):field=="face-semantic"?std::string_view(ref.semantic_key):std::string_view(ref.instance_path));
            if(!face_fields) {
                for(const auto& item:source.edges)paths.push_back(item.reference.instance_path);
                for(const auto& item:source.points)paths.push_back(item.reference.instance_path);
                for(const auto& item:source.axes)paths.push_back(item.reference.instance_path);
            }
            using SharedPath=std::shared_ptr<const std::string>;
            for(int pass=0;pass<3;++pass) {
                std::vector<std::string> plain;
                std::vector<SharedPath> shared;
                double plain_build{},shared_build{},plain_copy{},shared_copy{},plain_destroy{},shared_destroy{};
                std::size_t unique{};
                const auto build_plain=[&] {
                    timer.restart();plain.reserve(paths.size());
                    for(const auto path:paths)plain.emplace_back(path);
                    plain_build=timer.nsecsElapsed()/1e6;
                };
                const auto build_shared=[&] {
                    timer.restart();
                    std::unordered_map<std::string_view,SharedPath> pool;
                    shared.reserve(paths.size());SharedPath last;
                    for(const auto path:paths) {
                        if(!last||*last!=path) {
                            const auto found=pool.find(path);
                            if(found!=pool.end())last=found->second;
                            else {
                                last=std::make_shared<const std::string>(path);
                                // Pool keys borrow the immutable value owned by
                                // their entry, not reallocatable source geometry.
                                pool.emplace(*last,last);
                            }
                        }
                        shared.push_back(last);
                    }
                    unique=pool.size();pool.clear();last.reset();
                    shared_build=timer.nsecsElapsed()/1e6;
                };
                if(pass%2){build_shared();build_plain();}else{build_plain();build_shared();}
                std::vector<std::string> plain_clone;
                std::vector<SharedPath> shared_clone;
                const auto copy_plain=[&]{timer.restart();plain_clone=plain;plain_copy=timer.nsecsElapsed()/1e6;};
                const auto copy_shared=[&]{timer.restart();shared_clone=shared;shared_copy=timer.nsecsElapsed()/1e6;};
                if(pass%2){copy_shared();copy_plain();}else{copy_plain();copy_shared();}
                for(std::size_t i=0;i<paths.size();++i)
                    check(plain_clone[i]==paths[i]&&*shared_clone[i]==paths[i],"Path-storage experiment changed identity text");
                timer.restart();plain.clear();plain.shrink_to_fit();plain_destroy=timer.nsecsElapsed()/1e6;
                timer.restart();shared.clear();shared.shrink_to_fit();shared_destroy=timer.nsecsElapsed()/1e6;
                // Both copies remain independently valid after their source
                // containers and the temporary intern pool have been retired.
                for(std::size_t i=0;i<paths.size();++i)
                    check(plain_clone[i]==paths[i]&&*shared_clone[i]==paths[i],"Path-storage clone outlived its identity");
                std::cout<<"Assembly path-storage study field="<<field<<" sample="<<pass<<" entries="<<paths.size()<<" unique="<<unique
                    <<" plain_build_ms="<<plain_build<<" shared_build_ms="<<shared_build
                    <<" plain_copy_ms="<<plain_copy<<" shared_copy_ms="<<shared_copy
                    <<" plain_retire_ms="<<plain_destroy<<" shared_retire_ms="<<shared_destroy
                    <<" exact=true product_change=false"<<std::endl;
            }
            }
            return 0;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_REFERENCE_INDEX")) {
            // Read-only attribution of command preparation cost. This does not
            // change reference entry or defer its work to the first hover.
            const auto& source=view->mesh().original_references;
            {
                struct TextStatistics {
                    std::size_t count{},bytes{},longest{};
                    std::unordered_map<std::string_view,std::size_t> values;
                    void add(std::string_view value) {
                        ++count;bytes+=value.size();longest=std::max(longest,value.size());++values[value];
                    }
                };
                std::array<TextStatistics,3> stats;
                const auto add=[&](const auto& ref) {
                    stats[0].add(ref.instance_path);stats[1].add(ref.owner_id);stats[2].add(ref.semantic_key);
                };
                for(const auto& ref:source.triangle_references)add(ref);
                for(const auto& value:source.edges)add(value.reference);
                for(const auto& value:source.points)add(value.reference);
                for(const auto& value:source.axes)add(value.reference);
                const std::array names{"occurrence","owner","semantic"};
                for(std::size_t i=0;i<stats.size();++i) {
                    const auto& s=stats[i];std::size_t unique_bytes{};
                    for(const auto& [value,count]:s.values)unique_bytes+=value.size();
                    std::cout<<"Assembly reference identifier field="<<names[i]<<" entries="<<s.count
                        <<" mean_bytes="<<(s.count?double(s.bytes)/s.count:0.)<<" max_bytes="<<s.longest
                        <<" repeated_text_bytes="<<s.bytes<<" unique_texts="<<s.values.size()
                        <<" unique_text_bytes="<<unique_bytes<<std::endl;
                }
            }
            std::vector<document::ConstructionReference> queries;
            const auto sample=[&](const auto& values,auto reference) {
                for(std::size_t i=0;i<values.size();i+=std::max<std::size_t>(1,values.size()/32)) {
                    const auto& ref=reference(values[i]);
                    queries.push_back({ref.instance_path,ref.owner_id,ref.semantic_key});
                }
            };
            sample(source.triangle_references,[](const auto& ref)->const auto&{return ref;});
            sample(source.edges,[](const auto& value)->const auto&{return value.reference;});
            sample(source.points,[](const auto& value)->const auto&{return value.reference;});
            sample(source.axes,[](const auto& value)->const auto&{return value.reference;});
            queries.push_back({"missing occurrence","missing owner","missing reference"});
            for(int pass=0;pass<3;++pass) {
                std::unique_ptr<test::ReferencePlacementGeometryIndex> old;
                std::unique_ptr<document::PlacementReferenceGeometryIndex> now;
                double old_ms{},now_ms{};
                const auto baseline=[&]{timer.restart();old=std::make_unique<test::ReferencePlacementGeometryIndex>(source);check(old->contains(queries.front()),"Baseline first lookup failed");old_ms=timer.nsecsElapsed()/1e6;};
                const auto changed=[&]{timer.restart();now=std::make_unique<document::PlacementReferenceGeometryIndex>(source);check(now->contains(queries.front()),"Indexed first lookup failed");now_ms=timer.nsecsElapsed()/1e6;};
                if(pass%2){changed();baseline();}else{baseline();changed();}
                for(const auto& ref:queries)check(old->contains(ref)==now->contains(ref),"Compact index changed reference availability");
                check(document::serialize_viewer_reference_geometry(old->select(queries)).dump()==
                    document::serialize_viewer_reference_geometry(now->select(queries)).dump(),
                    "Compact index changed selected geometry, identity or traversal order");
                std::cout<<"Assembly reference index sample="<<pass<<" baseline_ms="<<old_ms<<" indexed_ms="<<now_ms
                    <<" queries="<<queries.size()<<" includes_first_lookup=true exact=true"<<std::endl;
            }
            timer.restart();
            auto index=std::make_unique<document::PlacementReferenceGeometryIndex>(view->mesh().original_references);
            std::cout<<"Assembly reference index construction ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();
            const auto empty=index->select({});
            check(empty.vertices.empty()&&empty.triangles.empty()&&empty.edges.empty()&&
                empty.points.empty()&&empty.axes.empty(),"Empty reference entry selected unrelated geometry");
            std::cout<<"Assembly reference index empty selection ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();check(index->contains(queries.front()),"Deferred first reference lookup failed");
            std::cout<<"Assembly reference index first lookup ms="<<timer.nsecsElapsed()/1e6<<std::endl;
            timer.restart();index.reset();
            std::cout<<"Assembly reference index destruction ms="<<timer.nsecsElapsed()/1e6<<std::endl;
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_COMMANDS")) {
            const auto before=window.execute_console_command("documents").data;
            const auto camera=view->camera_state();
            const auto triangles=view->mesh().triangles.size();
            bool preview_ok=true;
            const auto measure=[&](const char* name,auto operation) {
                QThreadPool::globalInstance()->waitForDone();
                const auto publications=view->base_mesh_revision();
                const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
                const auto adjacency=view->property("gpuAdjacencyBuildCount").toULongLong();
                const auto cached=view->property("gpuAdjacencyCachedRestoreCount").toULongLong();
                const auto surface_batches=view->property("surfaceBatchBuildCount").toULongLong();
                const auto source_refreshes=view->property("sourceRefreshCount").toULongLong();
                const auto appearance_builds=view->property("appearanceStyleBuildCount").toULongLong();
                const auto prepared_restores=view->property("preparedSceneRestoreCount").toULongLong();
                const auto reference_builds=view->reference_mesh_build_count();
                double first_presentation_ms=-1;
                const bool tab_return=std::string_view(name).find("return-to-assembly")!=std::string_view::npos;
                QTimer first_presentation;first_presentation.setInterval(0);
                QObject::connect(&first_presentation,&QTimer::timeout,[&] {
                    auto* retained=window.findChild<QWidget*>("documentViewTransition");
                    if(!retained||!retained->isVisible()||!retained->property("retainedFrame").toBool())return;
                    first_presentation_ms=timer.nsecsElapsed()/1e6;first_presentation.stop();
                });
                std::cout<<"Assembly command beginning "<<name<<std::endl;
                timer.restart();if(tab_return)first_presentation.start();
                operation();first_presentation.stop();flush();render_frame();
                if(tab_return) {
                    check(first_presentation_ms>=0,"Assembly tab did not present its retained model before refresh");
                    std::cout<<"Assembly tab first retained frame ms="<<first_presentation_ms<<std::endl;
                }
                std::cout<<"Assembly command "<<name<<" ms="<<timer.nsecsElapsed()/1e6
                    <<" scene_publications="<<view->base_mesh_revision()-publications
                    <<" gpu_uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                    <<" adjacency_builds="<<view->property("gpuAdjacencyBuildCount").toULongLong()-adjacency
                    <<" cached_adjacency_restores="<<view->property("gpuAdjacencyCachedRestoreCount").toULongLong()-cached
                    <<" surface_batch_builds="<<view->property("surfaceBatchBuildCount").toULongLong()-surface_batches
                    <<" source_refreshes="<<view->property("sourceRefreshCount").toULongLong()-source_refreshes
                    <<" appearance_builds="<<view->property("appearanceStyleBuildCount").toULongLong()-appearance_builds<<std::endl;
                std::cout<<"Assembly prepared scene restores="
                    <<view->property("preparedSceneRestoreCount").toULongLong()-prepared_restores
                    <<" reference_builds="<<view->reference_mesh_build_count()-reference_builds<<std::endl;
                check(kernel::body_calculation_count.load()==calculations,"Opening or cancelling a command calculated material");
            };
            for(const auto* command:{"constructionPointAction","featurePrototypeAction","featureShortcut0Action","patternAction"}) {
                if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_TABS_ONLY"))break;
                auto* action=window.findChild<QAction*>(command);check(action&&action->isEnabled(),"Assembly command unavailable");
                measure(command,[&]{action->trigger();});
                QDialog* dialog=nullptr;
                for(auto* candidate:window.findChildren<QDialog*>())
                    if(candidate->isVisible()&&candidate->findChild<QDialogButtonBox*>())dialog=candidate;
                check(dialog,"Assembly command did not show its properties");
                if(std::string_view(command)=="constructionPointAction") {
                    auto* coordinate=dialog->findChild<QDoubleSpinBox*>("constructionX");
                    check(coordinate&&coordinate->isEnabled(),"Point numeric coordinate unavailable");
                    for(double value:{11.,24.,-13.})measure("point-coordinate-edit",[&]{coordinate->setValue(value);});
                }
                if(const auto* error=dialog->findChild<QLabel*>("constructionPreviewError");error&&!error->text().isEmpty()) {
                    preview_ok=false;std::cerr<<"Assembly construction preview: "<<error->text().toStdString()<<std::endl;
                }
                auto* cancel=dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel);
                check(cancel&&cancel->isEnabled(),"Assembly command has no enabled Cancel");
                measure("cancel",[&]{cancel->click();});
                check(window.execute_console_command("documents").data==before,"Cancel changed native document state");
                check(view->camera_state()==camera&&view->mesh().triangles.size()==triangles,
                    "Cancel changed Assembly camera or material display");
            }
            std::map<std::string,std::size_t> occurrence_faces;
            for(const auto& face:view->mesh().triangle_references)
                if(!face.instance_path.empty())++occurrence_faces[face.instance_path];
            check(!occurrence_faces.empty(),"Assembly has no material occurrence to open");
            const auto source=std::ranges::max_element(occurrence_faces,{},[](const auto& item){return item.second;})->first;
            auto* tabs=window.findChild<QTabBar*>("documentTabs");check(tabs,"Document tabs unavailable");
            const auto top=tabs->tabData(tabs->currentIndex());
            for(int repeat=0;repeat<2;++repeat) {
                measure("open-component-source",[&]{check(window.open_component_source(source),"Cannot open component source");});
                check(tabs->tabData(tabs->currentIndex())!=top,"Source command did not switch document tab");
                measure("return-to-assembly",[&]{
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);return;}
                    throw std::runtime_error("Original Assembly tab disappeared");
                });
                check(view->mesh().triangles.size()==triangles,"Returning to Assembly changed material geometry");
                check(view->camera_state()==camera,"Returning to Assembly changed the camera");
            }
            measure("open-source-before-close",[&]{check(window.open_component_source(source),"Cannot open source before close");});
            measure("close-source-return-to-assembly",[&]{tabs->tabCloseRequested(tabs->currentIndex());});
            check(tabs->tabData(tabs->currentIndex())==top&&view->camera_state()==camera&&
                view->mesh().triangles.size()==triangles,"Closing unchanged source changed the Assembly display");
            if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_APPEARANCE")) {
                measure("appearance-source-tab",[&]{check(window.open_component_source(source),"Cannot open appearance source");});
                const auto initial=window.execute_console_command("appearance.get");
                check(initial.ok,"Source appearance cannot be inspected");
                const auto source_triangles=view->mesh().triangles.size();
                auto* action=window.findChild<QAction*>("customBodyColorAction");
                check(action&&action->isEnabled(),"Source appearance command unavailable");
                const auto open=[&] {
                    measure("appearance-open",[&]{action->trigger();});
                    auto* dialog=window.findChild<QDialog*>("bodyColorPropertiesDialog");
                    check(dialog&&dialog->isVisible(),"Source appearance dialog missing");return dialog;
                };
                const auto change=[&](QDialog* dialog) {
                    auto* color=dialog->findChild<QLineEdit*>("appearanceColor");
                    check(color,"Source appearance color editor missing");
                    const QString value=color->text()=="#358CA8"?"#C26432":"#358CA8";
                    measure("appearance-preview",[&] {
                        color->setText(value);
                        check(QMetaObject::invokeMethod(color,"textEdited",Qt::DirectConnection,Q_ARG(QString,value)),
                            "Source appearance editing event failed");
                    });
                };
                auto* dialog=open();change(dialog);
                measure("appearance-cancel",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();});
                check(window.execute_console_command("appearance.get").data==initial.data,
                    "Source appearance Cancel changed its native definition");
                dialog=open();change(dialog);
                measure("appearance-ok",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                const auto edited=window.execute_console_command("appearance.get");
                check(edited.ok&&edited.data.at("style")!=initial.data.at("style")&&view->mesh().triangles.size()==source_triangles,
                    "Source appearance commit failed or changed material geometry");
                dialog=open();
                measure("appearance-unchanged-ok",[&]{dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();});
                check(window.execute_console_command("appearance.get").data==edited.data,
                    "Unchanged source appearance OK created a revision");
                measure("appearance-return-to-assembly",[&] {
                    for(int i=0;i<tabs->count();++i)if(tabs->tabData(i)==top){tabs->setCurrentIndex(i);return;}
                    throw std::runtime_error("Appearance owning Assembly tab missing");
                });
                check(view->mesh().triangles.size()==triangles,"Source appearance update changed Assembly material");
                measure("appearance-reopen-source",[&]{check(window.open_component_source(source),"Cannot reopen appearance source");});
                measure("appearance-undo",[&]{check(window.execute_console_command("undo").ok,"Source appearance Undo failed");});
                check(window.execute_console_command("appearance.get").data.at("style")==initial.data.at("style"),
                    "Source appearance Undo did not restore its original style");
                std::cout<<"Source appearance lifecycle: preview, Cancel, OK, unchanged OK, Assembly display and Undo passed\n";
            }
            check(preview_ok,"Construction preview reported an error");
            std::cout<<"Assembly command lifecycle: Point, Feature, Point Feature, Pattern, Cancel and source tabs passed\n";
            return 0;
        }
        const auto capture=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_CAPTURE");
        const auto compare=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_COMPARE");
        const int frames=std::max(3,qEnvironmentVariableIntValue("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FRAMES"));
        const auto anchor_x=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_NAVIGATION_ANCHOR_X");
        if(!anchor_x.isEmpty()) {
            bool valid=false;const double shift=anchor_x.toDouble(&valid);
            check(valid&&std::isfinite(shift),"Invalid requested navigation viewport anchor");
            auto anchor=view->camera_viewport_anchor();anchor[0]=float(shift);
            view->set_camera_viewport_anchor(anchor);
        }
        const auto camera=view->camera_state();
        std::cout<<"Assembly navigation camera=";
        for(const auto value:camera)std::cout<<QString::number(value,'g',17).toStdString()<<',';
        std::cout<<" projection="<<int(view->projection_mode())<<std::endl;
        std::cout<<"Assembly navigation viewport anchor=";
        for(const auto value:view->camera_viewport_anchor())std::cout<<value<<',';
        std::cout<<std::endl;
        view->set_camera_state(camera);view->set_display_mode(viewer::DisplayMode::ShadedWithEdges);
        flush();render_frame();
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_ASSEMBLY_HOVER")) {
            QByteArray identities;
            double queries=0,handlers=0,presented=0;
            std::size_t count=0,hits=0;
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            const auto references=view->reference_mesh_build_count();
            for(int repeat=0;repeat<2;++repeat)for(int y=1;y<=3;++y)for(int x=1;x<=4;++x) {
                const QPointF position(view->width()*x/5.,view->height()*y/4.);
                timer.restart();
                const auto candidates=view->selection_candidates_at(position);
                queries+=timer.nsecsElapsed()/1e6;
                hits+=candidates.size();
                for(const auto& candidate:candidates) {
                    identities+=QByteArray::number(int(candidate.kind))+','+QByteArray::number(int(candidate.geometry))+','+
                        QByteArray::number(qulonglong(candidate.geometry_index))+','+QByteArray::number(candidate.distance,'g',17)+','+
                        QByteArray::fromStdString(candidate.owner_id)+','+QByteArray::fromStdString(candidate.semantic_key)+','+
                        QByteArray::fromStdString(candidate.instance_path)+'\n';
                }
                identities+="--\n";
                QMouseEvent event(QEvent::MouseMove,position,QPointF(view->mapToGlobal(position.toPoint())),
                    Qt::NoButton,Qt::NoButton,Qt::NoModifier);
                timer.restart();QApplication::sendEvent(view,&event);
                handlers+=timer.nsecsElapsed()/1e6;render_frame();presented+=timer.nsecsElapsed()/1e6;++count;
            }
            std::cout<<"Assembly hover samples="<<count<<" candidates="<<hits<<" query_mean_ms="<<queries/count
                <<" handler_mean_ms="<<handlers/count<<" presented_mean_ms="<<presented/count
                <<" identity_sha256="<<QCryptographicHash::hash(identities,QCryptographicHash::Sha256).toHex().toStdString()<<std::endl;
            const auto baseline=qEnvironmentVariable("ZIMA_VERIFY_ASSEMBLY_HOVER_BASELINE");
            if(!baseline.isEmpty()) {
                QFile file(baseline);
                if(file.exists()){
                    check(file.open(QIODevice::ReadOnly),"Cannot read hover baseline");
                    const auto expected=file.readAll();
                    if(expected!=identities) {
                        QFile actual(baseline+".actual");
                        check(actual.open(QIODevice::WriteOnly)&&actual.write(identities)==identities.size(),"Cannot save differing hover candidates");
                        check(view->grabFramebuffer().save(baseline+".actual.png"),"Cannot save differing hover frame");
                    }
                    check(expected==identities,"Hover candidate identities/order/distance changed");
                }
                else {check(file.open(QIODevice::WriteOnly),"Cannot write hover baseline");check(file.write(identities)==identities.size(),"Incomplete hover baseline");}
            }
            check(view->camera_state()==camera&&view->base_mesh_revision()==revision,"Hover changed camera/base scene");
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads&&view->reference_mesh_build_count()==references,
                "Hover rebuilt the base mesh or reference geometry");
            check(kernel::body_calculation_count.load()==calculations&&window.execute_console_command("documents").data==state,
                "Hover calculated geometry or modified documents");
            QEvent leave(QEvent::Leave);QApplication::sendEvent(view,&leave);flush();
        }
        for(const auto mode:{viewer::DisplayMode::ShadedWithEdges,viewer::DisplayMode::Shaded,viewer::DisplayMode::Wire}) {
            std::cerr<<"Assembly orbit mode="<<int(mode)<<std::endl;
            view->set_display_mode(mode);view->set_camera_state(camera);flush();finish();
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            std::vector<double> samples,actions;
            std::size_t paint_events=0,maximum_paints=0;
            for(int frame=-3;frame<frames;++frame) {
                timer.restart();
                view->navigate_camera({},QQuaternion::fromAxisAndAngle(0,1,0,2),0,{});
                const double action=timer.nsecsElapsed()/1e6;
                const auto painted=render_frame();
                const double elapsed=timer.nsecsElapsed()/1e6;
                if(frame>=0){samples.push_back(elapsed);actions.push_back(action);paint_events+=painted;maximum_paints=std::max(maximum_paints,painted);}
                if(frame==0||frame==frames-1) {
                    const auto name=QString("/mode-%1-frame-%2.png").arg(int(mode)).arg(frame);
                    if(!capture.isEmpty()||!compare.isEmpty()) {
                        const auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                        check(!image.isNull(),"Empty Assembly framebuffer");
                        if(!capture.isEmpty()){QDir().mkpath(capture);check(image.save(capture+name),"Cannot save navigation frame");}
                        if(!compare.isEmpty()) {
                            const auto expected=QImage(compare+name).convertToFormat(QImage::Format_RGBA8888);
                            check(expected.size()==image.size(),"Assembly framebuffer size changed");
                            int maximum=0;std::size_t changed=0;
                            for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x){const int d=std::abs(int(image.constScanLine(y)[x])-int(expected.constScanLine(y)[x]));maximum=std::max(maximum,d);changed+=d!=0;}
                            std::cout<<"Assembly framebuffer "<<name.toStdString()<<" changed_channels="<<changed<<" maximum="<<maximum<<std::endl;
                            check(maximum<=1,"Assembly rendering changed beyond GPU rounding");
                        }
                    }
                }
            }
            std::ranges::sort(samples);
            std::cout<<"Assembly orbit mode="<<int(mode)<<" frames="<<frames<<" mean_ms="<<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()
                <<" median_ms="<<samples[samples.size()/2]<<" max_ms="<<samples.back()
                <<" camera_action_mean_ms="<<std::accumulate(actions.begin(),actions.end(),0.)/actions.size()
                <<" uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                <<" paint_events="<<paint_events<<" maximum_paints_per_frame="<<maximum_paints
                <<" silhouette_tested="<<view->property("gpuSilhouetteTestedTriangleCount").toULongLong()
                <<" silhouette_total="<<view->property("gpuSilhouetteSourceTriangleCount").toULongLong()
                <<" display_helpers="<<view->property("gpuDisplayHelperLineCount").toULongLong()
                <<" faceted_candidates="<<view->property("gpuSilhouetteFacetedCandidateCount").toULongLong()
                <<" adjacency_candidates="<<view->property("gpuSilhouetteAdjacencyCandidateCount").toULongLong()<<std::endl;
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Orbit reuploaded the base mesh");
        }
        // Keep zoom separate from orbit: screen-constant datum pick geometry
        // changes with scale, whereas the authored model packet does not.
        view->set_display_mode(viewer::DisplayMode::ShadedWithEdges);
        view->set_camera_state(camera);flush();finish();
        for(const bool zoom:{false,true}) {
            std::vector<double> samples,actions;
            const auto uploads=view->property("gpuMeshUploadCount").toULongLong();
            const auto reference_builds=view->reference_mesh_build_count();
            for(int frame=0;frame<3;++frame) {
                timer.restart();
                view->navigate_camera(zoom?QPointF{}:QPointF{5.,-3.},QQuaternion{},
                    zoom?.05:0.,view->rect().center());
                actions.push_back(timer.nsecsElapsed()/1e6);
                render_frame();samples.push_back(timer.nsecsElapsed()/1e6);
            }
            std::cout<<"Assembly "<<(zoom?"zoom":"pan")<<" frames=3 mean_ms="
                <<std::accumulate(samples.begin(),samples.end(),0.)/samples.size()
                <<" camera_action_mean_ms="<<std::accumulate(actions.begin(),actions.end(),0.)/actions.size()
                <<" uploads="<<view->property("gpuMeshUploadCount").toULongLong()-uploads
                <<" reference_builds="<<view->reference_mesh_build_count()-reference_builds<<std::endl;
            check(view->property("gpuMeshUploadCount").toULongLong()==uploads,"Navigation reuploaded the base mesh");
            check(view->reference_mesh_build_count()==reference_builds,"Navigation rebuilt immutable reference geometry");
            if(zoom&&(!capture.isEmpty()||!compare.isEmpty())) {
                const auto image=view->grabFramebuffer().convertToFormat(QImage::Format_RGBA8888);
                const QString name="/zoom.png";
                if(!capture.isEmpty())check(image.save(capture+name),"Cannot save zoom frame");
                if(!compare.isEmpty()) {
                    const auto expected=QImage(compare+name).convertToFormat(QImage::Format_RGBA8888);
                    check(expected.size()==image.size(),"Zoom framebuffer size changed");
                    int maximum=0;std::size_t changed=0;
                    for(int y=0;y<image.height();++y)for(int x=0;x<image.width()*4;++x){const int d=std::abs(int(image.constScanLine(y)[x])-int(expected.constScanLine(y)[x]));maximum=std::max(maximum,d);changed+=d!=0;}
                    std::cout<<"Assembly zoom framebuffer changed_channels="<<changed<<" maximum="<<maximum<<std::endl;
                    check(maximum<=1,"Zoom rendering changed beyond GPU rounding");
                }
            }
        }
        // Exercise the real mouse-handler path as well as deterministic camera
        // requests. In particular, account for the initial orbit-pivot pick.
        view->set_camera_state(camera);flush();finish();
        const auto mouse_uploads=view->property("gpuMeshUploadCount").toULongLong();
        const auto mouse_references=view->reference_mesh_build_count();
        const QPointF pressed=view->rect().center();
        const auto mouse=[&](QEvent::Type type,QPointF position,Qt::MouseButton button,Qt::MouseButtons buttons) {
            QMouseEvent event(type,position,QPointF(view->mapToGlobal(position.toPoint())),button,buttons,Qt::NoModifier);
            QApplication::sendEvent(view,&event);
        };
        timer.restart();mouse(QEvent::MouseButtonPress,pressed,Qt::MiddleButton,Qt::MiddleButton);
        const auto press_ms=timer.nsecsElapsed()/1e6;
        double move_ms=0,handler_ms=0;
        for(int i=1;i<=3;++i) {
            timer.restart();mouse(QEvent::MouseMove,pressed+QPointF(9*i,2*i),Qt::NoButton,Qt::MiddleButton);
            handler_ms+=timer.nsecsElapsed()/1e6;render_frame();move_ms+=timer.nsecsElapsed()/1e6;
        }
        timer.restart();mouse(QEvent::MouseButtonRelease,pressed+QPointF(27,6),Qt::MiddleButton,Qt::NoButton);
        const auto release_ms=timer.nsecsElapsed()/1e6;flush();
        check(view->camera_state()!=camera,"Actual middle-button drag did not rotate the camera");
        check(view->property("gpuMeshUploadCount").toULongLong()==mouse_uploads&&view->reference_mesh_build_count()==mouse_references,
            "Actual mouse orbit rebuilt base geometry or references");
        std::cout<<"Assembly mouse orbit press_ms="<<press_ms<<" move_mean_ms="<<move_ms/3
            <<" handler_mean_ms="<<handler_ms/3<<" release_ms="<<release_ms<<std::endl;
        check(view->base_mesh_revision()==revision,"Orbit republished the base scene");
        check(kernel::body_calculation_count.load()==calculations,"Orbit calculated geometry");
        check(window.execute_console_command("documents").data==state,"Orbit changed the documents");
        std::cout<<"Assembly orbit preserved documents, base scene and kernel calculation count"<<std::endl;
        verify_assembly_lifecycle(application,window,*view);
        window.close();return 0;
    } catch(const std::exception& e){std::cerr<<"Assembly navigation verification failed: "<<e.what()<<std::endl;return 1;}
}
}
