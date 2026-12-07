#include "assembly_workspace_window.hpp"
#include "workspace/workspace_internal.hpp"
#include "file_dialog.hpp"
#include "command_button_paint.hpp"
#include "tool_button_style.hpp"
#include "toolbar_style.hpp"
#include <zima/render/renderer.hpp>
#include <zima/workspace/render_operations.hpp>
#include <zima/drawing_render/image_export.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/stable_id.hpp>
#include <zima/kernel/surface_texture.hpp>
#include <QBuffer>
#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QListWidget>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QMenu>
#include <QToolBar>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QTimer>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace zima::app {
using namespace workspace_detail;
namespace {
std::shared_ptr<const int> render_runtime(const workspace::Workspace& live,const std::string& id) {
    if(const auto* part=live.open_part(id))return part->runtime_identity;
    if(const auto* assembly=live.open_assembly(id))return assembly->runtime_identity;
    return {};
}
std::string render_owner_name(const workspace::Workspace& live,const std::string& id) {
    if(const auto* part=live.open_part(id))return part->session.document().name;
    if(const auto* assembly=live.open_assembly(id))return assembly->session.document().name;
    return {};
}
std::filesystem::path render_owner_path(const workspace::Workspace& live,const std::string& id) {
    if(const auto* part=live.open_part(id))return part->path;
    if(const auto* assembly=live.open_assembly(id))return assembly->path;
    return {};
}
kernel::Appearance assembly_render_appearance(const workspace::Workspace& live,
        const std::string& owner,const std::string& encoded) {
        const auto path=assembly::InstancePath::decode(encoded);auto appearance=live.occurrence_appearance(owner,path);
        if(!appearance)throw std::invalid_argument("The Render source is missing or suppressed.");
        const auto local=[&](kernel::Vec3 p){return live.occurrence_point_from_scene(owner,path,p);};
        const auto o=local({}),x=local({1,0,0}),y=local({0,1,0}),z=local({0,0,1});
        const std::array<double,12> inverse{x.x-o.x,y.x-o.x,z.x-o.x,o.x,x.y-o.y,y.y-o.y,z.y-o.y,o.y,x.z-o.z,y.z-o.z,z.z-o.z,o.z};
        const auto map=[&](auto& style){style=kernel::surface_style_in_frame(style,inverse);};
        map(appearance->body);for(auto& [id,style]:appearance->bodies)map(style);for(auto& group:appearance->groups)map(group.style);
        return std::move(*appearance);
}
std::map<std::string,kernel::Appearance> assembly_render_appearances(const workspace::Workspace& live,
        const std::string& owner,const kernel::ViewerMesh& mesh) {
    std::set<std::string> paths;for(const auto& face:mesh.triangle_references)if(!face.instance_path.empty())paths.insert(face.instance_path);
    std::map<std::string,kernel::Appearance> result;
    for(const auto& encoded:paths)result.emplace(encoded,assembly_render_appearance(live,owner,encoded));
    return result;
}
bool same_assembly_render_sources(const assembly::AssemblyDocument& a,const assembly::AssemblyDocument& b) {
    if(a.components.size()!=b.components.size()||a.history_order!=b.history_order||a.history_cursor!=b.history_cursor)return false;
    if(a.effectively_suppressed_occurrences()!=b.effectively_suppressed_occurrences())return false;
    for(std::size_t i=0;i<a.components.size();++i) {
        const auto& x=a.components[i];const auto& y=b.components[i];
        if(x.occurrence_id!=y.occurrence_id||x.placement!=y.placement||x.visible!=y.visible||x.suppressed!=y.suppressed||
            x.source_missing!=y.source_missing||!x.calculated_source.shares_with(y.calculated_source)||
            x.source_document_id!=y.source_document_id||x.source_kind!=y.source_kind||x.nested_snapshot!=y.nested_snapshot||
            x.body_color!=y.body_color||x.body_color_override!=y.body_color_override||x.face_colors!=y.face_colors||
            x.appearance!=y.appearance||x.appearance_override!=y.appearance_override)return false;
    }
    return true;
}
QString tab_id(const std::string& document,const std::string& body) {return QString::fromStdString("render:"+document+":"+body);}
QImage decode_image(const std::string& encoded,QSize expected={}) {
    const auto decoded=QByteArray::fromBase64Encoding(QByteArray::fromStdString(encoded),QByteArray::AbortOnBase64DecodingErrors);
    if(!decoded)return {};
    QBuffer buffer;buffer.setData(decoded.decoded);buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer,"PNG");const auto size=reader.size();
    if(!size.isValid()||size.width()>8192||size.height()>8192||qint64(size.width())*size.height()>33554432||
        (expected.isValid()&&size!=expected))return {};
    return reader.read();
}
std::string encode_image(const QImage& image) {
    QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);
    if(!image.save(&buffer,"PNG"))throw std::runtime_error("Cannot encode the Render image.");
    return bytes.toBase64().toStdString();
}
class RenderCanvas final : public QWidget {
public:
    QImage image;
    explicit RenderCanvas(QWidget* parent):QWidget(parent) {
        setMinimumSize(240,135);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);setObjectName("renderImageCanvas");
    }
    void reset_view(){zoom_=1.;pan_={};update();}
protected:
    void paintEvent(QPaintEvent*)override {
        QPainter painter(this);painter.fillRect(rect(),palette().brush(QPalette::Base));if(image.isNull())return;
        const auto size=QSizeF(image.size())*scale();
        const QRectF target(origin(),size);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);painter.drawImage(target,image);
    }
    void wheelEvent(QWheelEvent* event)override {
        if(image.isNull()||event->angleDelta().y()==0){QWidget::wheelEvent(event);return;}
        const auto local=(event->position()-origin())/scale();
        // Same direction, step, pointer anchoring and bounds as DrawingCanvas.
        zoom_=std::clamp(zoom_*std::pow(1./1.15,event->angleDelta().y()/120.),.05,100.);
        pan_=event->position()-local*scale()-centered_origin();update();event->accept();
    }
    void mousePressEvent(QMouseEvent* event)override {
        if((event->buttons()&Qt::MiddleButton)&&(event->buttons()&Qt::RightButton)) {
            panning_=true;pointer_=event->position();start_pan_=pan_;setCursor(Qt::ClosedHandCursor);event->accept();return;
        }
        QWidget::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent* event)override {
        if(panning_&&(event->buttons()&Qt::MiddleButton)&&(event->buttons()&Qt::RightButton)) {
            pan_=start_pan_+event->position()-pointer_;update();event->accept();return;
        }
        QWidget::mouseMoveEvent(event);
    }
    void mouseReleaseEvent(QMouseEvent* event)override {
        if(panning_&&(!(event->buttons()&Qt::MiddleButton)||!(event->buttons()&Qt::RightButton))) {
            panning_=false;unsetCursor();event->accept();return;
        }
        QWidget::mouseReleaseEvent(event);
    }
private:
    double zoom_{1.};QPointF pan_,pointer_,start_pan_;bool panning_{};
    double scale()const{return image.isNull()?1.:zoom_*std::min(double(width())/image.width(),double(height())/image.height());}
    QPointF centered_origin()const{return {(width()-image.width()*scale())*.5,(height()-image.height()*scale())*.5};}
    QPointF origin()const{return centered_origin()+pan_;}
};
class RenderPage final : public QWidget {
public:
    bool assembly{};
    std::string document_id,body_id;
    RenderCanvas* canvas;QListWidget* gallery;QProgressBar* progress;QLabel* status;
    QToolBar* toolbar;QAction *keep,*remove,*rename,*stop,*export_button;
    QImage live_image;QString live_status;bool live_running{},live_complete{},live_exists{};
    std::string retained_id;
    std::vector<document::RenderImage> saved;
    std::function<void(std::vector<document::RenderImage>)> commit;
    RenderPage(std::string document,std::string body,QWidget* parent,bool is_assembly=false):QWidget(parent),assembly(is_assembly),document_id(std::move(document)),body_id(std::move(body)) {
        setObjectName("renderGalleryPage");auto* layout=new QVBoxLayout(this);layout->setContentsMargins(8,8,8,8);layout->setSpacing(6);
        auto* content=new QHBoxLayout;content->setSpacing(8);layout->addLayout(content,1);
        auto* split=new QSplitter(this);content->addWidget(split,1);
        gallery=new QListWidget(split);gallery->setObjectName("renderGalleryImages");gallery->setIconSize({128,80});gallery->setMinimumWidth(150);
        gallery->setMaximumWidth(300);gallery->setViewMode(QListView::IconMode);gallery->setFlow(QListView::TopToBottom);
        gallery->setMovement(QListView::Static);gallery->setWrapping(false);gallery->setResizeMode(QListView::Adjust);
        gallery->setGridSize({140,110});gallery->setTextElideMode(Qt::ElideRight);
        gallery->setSpacing(4);gallery->setEditTriggers(QAbstractItemView::NoEditTriggers);
        canvas=new RenderCanvas(split);split->setStretchFactor(0,0);split->setStretchFactor(1,1);split->setSizes({190,900});
        toolbar=new QToolBar(this);toolbar->setObjectName("renderImageTools");toolbar->setMovable(false);toolbar->setOrientation(Qt::Vertical);
        toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);toolbar->setIconSize({16,16});toolbar->setMinimumWidth(158);
        toolbar->setStyleSheet(toolbar_separator_style()+command_button_style());content->addWidget(toolbar);
        const auto action=[&](const char* name,const char* icon,bool command=true){auto* a=new QAction(resource_icon(icon),{},this);a->setObjectName(name);
            if(command){toolbar->addAction(a);auto* button=qobject_cast<QToolButton*>(toolbar->widgetForAction(a));new LeftAlignedCommandLabel(button);button->setObjectName("applicationCommandButton");}return a;};
        keep=action("renderKeepImage","save");stop=action("renderStop","cancel");export_button=action("renderExport","export");
        rename=action("renderRenameImage","properties",false);remove=action("renderDeleteImage","delete",false);
        auto* footer=new QHBoxLayout;layout->addLayout(footer);status=new QLabel(this);status->setObjectName("renderProgressStatus");
        status->setWordWrap(true);footer->addWidget(status,1);
        progress=new QProgressBar(this);progress->setObjectName("renderProgress");progress->setFixedWidth(160);footer->addWidget(progress);
        connect(gallery,&QListWidget::currentRowChanged,this,[this]{canvas->reset_view();show_selection();});
        gallery->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(gallery,&QListWidget::customContextMenuRequested,this,[this](const QPoint& position){
            auto* item=gallery->itemAt(position);if(!item||item->data(Qt::UserRole).toString().isEmpty())return;
            gallery->setCurrentItem(item);QMenu menu(this);menu.addAction(rename);menu.addAction(remove);menu.exec(gallery->viewport()->mapToGlobal(position));
        });
        connect(rename,&QAction::triggered,this,[this]{if(auto* item=gallery->currentItem();item&&!item->data(Qt::UserRole).toString().isEmpty())gallery->editItem(item);});
        connect(remove,&QAction::triggered,this,[this]{const auto id=selected_id();if(id.empty())return;auto next=saved;
            std::erase_if(next,[&](const auto& i){return i.id==id;});if(commit)commit(std::move(next));});
        connect(gallery,&QListWidget::itemChanged,this,[this](QListWidgetItem* item){
            const auto id=item->data(Qt::UserRole).toString().toStdString();if(id.empty())return;
            auto next=saved;const auto found=std::ranges::find(next,id,&document::RenderImage::id);if(found==next.end())return;
            const auto name=item->text().trimmed();if(name.isEmpty()){QSignalBlocker block(gallery);item->setText(QString::fromStdString(found->name));return;}
            found->name=name.toStdString();if(commit)commit(std::move(next));
        });
        retranslate();
    }
    std::string selected_id()const {const auto* item=gallery->currentItem();return item?item->data(Qt::UserRole).toString().toStdString():std::string{};}
    void retranslate() {
        keep->setText(assembly?tr("Save to Assembly"):tr("Save to Part"));rename->setText(tr("Rename"));
        remove->setText(tr("Delete image"));stop->setText(tr("Stop rendering"));export_button->setText(tr("Exportovat"));
        keep->setToolTip(assembly?tr("Keep this snapshot inside the Assembly file."):tr("Keep this snapshot inside the Part file."));rebuild_list();
        int width=146;
        for(auto* a:toolbar->actions())if(auto* button=qobject_cast<QToolButton*>(toolbar->widgetForAction(a)))
            width=std::max({width,button->sizeHint().width(),button->fontMetrics().horizontalAdvance(button->text())+button->iconSize().width()+26});
        for(auto* a:toolbar->actions())toolbar->widgetForAction(a)->setFixedWidth(width);
        toolbar->setMinimumWidth(width+8);
    }
    void rebuild_list() {
        const auto previous=selected_id();QSignalBlocker block(gallery);gallery->clear();
        if(live_exists){auto* item=new QListWidgetItem(tr("Current render"),gallery);if(!live_image.isNull())item->setIcon(QPixmap::fromImage(live_image.scaled(128,80,Qt::KeepAspectRatio,Qt::SmoothTransformation)));}
        for(const auto& image:saved) {
            auto* item=new QListWidgetItem(QPixmap::fromImage(decode_image(image.data->thumbnail_base64)),QString::fromStdString(image.name),gallery);
            item->setData(Qt::UserRole,QString::fromStdString(image.id));item->setFlags(item->flags()|Qt::ItemIsEditable);
            item->setToolTip(QString::fromStdString(image.created_utc)+QString(" · %1 × %2").arg(image.width).arg(image.height));
        }
        int selected=gallery->count()?0:-1;for(int n=0;n<gallery->count();++n)if(gallery->item(n)->data(Qt::UserRole).toString().toStdString()==previous){selected=n;break;}
        gallery->setCurrentRow(selected);show_selection();
    }
    void set_saved(const std::vector<document::RenderImage>& images) {if(saved==images)return;saved=images;rebuild_list();}
    void show_selection() {
        const auto id=selected_id();const auto found=std::ranges::find(saved,id,&document::RenderImage::id);
        if(found!=saved.end()) {
            canvas->image=decode_image(found->data->png_base64,{int(found->width),int(found->height)});
            status->setText(canvas->image.isNull()?tr("Cannot read the retained Render image."):
                tr("Retained snapshot · %1 × %2 · %3").arg(found->width).arg(found->height).arg(QString::fromStdString(found->created_utc)));
        }else {canvas->image=live_image;status->setText(live_exists?live_status:tr("No retained images."));}
        canvas->update();
        update_controls();
    }
    void update_controls() {
        const auto found=std::ranges::find(saved,selected_id(),&document::RenderImage::id);
        rename->setEnabled(found!=saved.end());remove->setEnabled(found!=saved.end());
        keep->setEnabled(found==saved.end()&&live_complete&&std::ranges::none_of(saved,[&](const auto& i){return i.id==retained_id;}));
        export_button->setEnabled(!canvas->image.isNull()&&(found!=saved.end()||live_complete));
        stop->setVisible(live_running);progress->setVisible(live_running);
    }
protected:
    void changeEvent(QEvent* e)override {QWidget::changeEvent(e);if(e->type()==QEvent::LanguageChange)retranslate();}
};
}
struct AssemblyWorkspaceWindow::RenderJob {
    std::string document_id,body_id,retained_id,captured_utc;
    std::weak_ptr<const int> runtime;
    render::SceneInput input;
    std::optional<assembly::AssemblyDocument> assembly_source;
    std::atomic<bool> done{false};
    bool accepted{};
    std::mutex mutex;
    QImage latest;
    unsigned completed{};
    bool cancelled{};
    std::string error;
    std::uint64_t rays{};
    double seconds{};
    // Last member: joining precedes destruction of everything used by the worker.
    std::jthread worker;
};
bool AssemblyWorkspaceWindow::render_inputs_current()const {
    if(!render_job_)return false;
    const auto& job=*render_job_;const auto* part=workspace_.open_part(job.document_id);
    if(job.assembly_source) {
        const auto* state=workspace_.open_assembly(job.document_id);
        const auto* definition=workspace::render_definition(workspace_,job.document_id,job.body_id);
        if(!state||state->runtime_identity!=job.runtime.lock()||!definition||
            !document::same_render_scene(*definition,job.input.definition)||
            !same_assembly_render_sources(state->session.document(),*job.assembly_source))return false;
        try {
            for(const auto& [path,appearance]:job.input.occurrence_appearances)
                if(assembly_render_appearance(workspace_,job.document_id,path)!=appearance)return false;
        }catch(const std::exception&){return false;}
        return true;
    }
    if(!part||job.runtime.lock()!=part->runtime_identity)return false;
    const auto& doc=part->session.document();const auto* body=doc.body_history.find(job.body_id);
    if(!body||body->suppressed||!body->render||!document::same_render_scene(*body->render,job.input.definition)||doc.appearance!=job.input.appearance)return false;
    try {
        const auto sources=workspace::read_render_sources(part->session,job.body_id);if(sources.size()!=job.input.sources.size())return false;
        for(std::size_t i=0;i<sources.size();++i)if(sources[i].first!=job.input.sources[i].body_id||!sources[i].second.shares_with(job.input.sources[i].body))return false;
    }catch(const std::exception&){return false;}
    return true;
}
bool AssemblyWorkspaceWindow::render_result_current()const {return render_job_&&render_job_->done.load()&&render_job_->accepted&&render_inputs_current();}
void AssemblyWorkspaceWindow::stop_render(){if(render_job_)render_job_->worker.request_stop();}
bool AssemblyWorkspaceWindow::render_running()const{return render_job_&&!render_job_->done.load();}
bool AssemblyWorkspaceWindow::render_gallery_available()const {
    const auto& owner=workspace_.active_document_id();const auto id=active_render_id();
    const auto* definition=workspace::render_definition(workspace_,owner,id);
    return definition&&(!definition->images.empty()||(render_job_&&render_job_->document_id==owner&&render_job_->body_id==id));
}
void AssemblyWorkspaceWindow::start_render() {
    if(properties_dialog_||!active_render_body())return;
    if(render_running()){state_->setText(tr("A render is already running."));return;}
    auto job=std::make_shared<RenderJob>();job->document_id=workspace_.active_document_id();job->body_id=active_render_id();job->runtime=render_runtime(workspace_,job->document_id);
    job->captured_utc=QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString();
    try {
        job->input.definition=*workspace::render_definition(workspace_,job->document_id,job->body_id);job->input.definition.images.clear();
        if(const auto* part=workspace_.open_part(job->document_id)) {
            job->input.appearance=part->session.document().appearance;
            for(auto& [id,body]:workspace::read_render_sources(part->session,job->body_id))job->input.sources.push_back({std::move(id),std::move(body)});
        }else {
            job->assembly_source=workspace_.open_assembly(job->document_id)->session.document();
            kernel::BodyResult source;source.mesh=workspace::assembly_render_mesh(workspace_,job->document_id,job->input.definition);
            job->input.occurrence_appearances=assembly_render_appearances(workspace_,job->document_id,source.mesh);
            job->input.sources.push_back({job->document_id,kernel::BodySnapshot(std::move(source))});
        }
    }catch(const std::exception& e){state_->setText(tr(e.what()));return;}
    render_job_=job;
    job->worker=std::jthread([target=job.get()](std::stop_token stop) {
        const auto started=std::chrono::steady_clock::now();auto last_publish=started-std::chrono::seconds(1);
        try {
            render::Scene scene(target->input,stop);
            const auto publish=[target,&last_publish](const render::Image& image) {
                const auto now=std::chrono::steady_clock::now();
                if(image.completed_samples!=target->input.definition.settings.samples&&now-last_publish<std::chrono::milliseconds(250))return;
                last_publish=now;QImage pixels(image.rgba.data(),int(image.width),int(image.height),QImage::Format_RGBA8888);
                auto private_image=pixels.copy();std::lock_guard guard(target->mutex);
                target->latest=std::move(private_image);target->completed=image.completed_samples;target->rays=image.rays;
            };
            // Leave CPU capacity for interaction; keep every configured sample and bounce.
            const unsigned workers=std::clamp(std::thread::hardware_concurrency()/2,1u,4u);
            const auto result=scene.render(stop,publish,workers);target->cancelled=result.cancelled||stop.stop_requested();
        }catch(const std::exception& e){if(stop.stop_requested())target->cancelled=true;else target->error=e.what();}
        target->seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();target->done.store(true);
    });
    if(const auto found=render_tabs_.find(tab_id(job->document_id,job->body_id));found!=render_tabs_.end())
        static_cast<RenderPage*>(found->second)->live_exists=false;
    show_render_result();
    if(auto* page=static_cast<RenderPage*>(active_render_page_.data()))page->gallery->setCurrentRow(0);
    auto* timer=new QTimer(this);timer->setInterval(250);
    connect(timer,&QTimer::timeout,this,[this,timer,job] {
        if(render_job_!=job){job->worker.request_stop();timer->stop();timer->deleteLater();return;}
        if(render_runtime(workspace_,job->document_id)!=job->runtime.lock()||!workspace::render_definition(workspace_,job->document_id,job->body_id))job->worker.request_stop();
        if(job->done.load()) {
            timer->stop();timer->deleteLater();job->accepted=!job->cancelled&&job->error.empty()&&job->completed==job->input.definition.settings.samples;
        }
        refresh_render_tabs();
        // Never rebuild the model scene or command toolbar during background progress.
        if(job->done.load()&&active_render_page_)update_document_area_visibility();
    });timer->start();
}
void AssemblyWorkspaceWindow::refresh_render_tabs() {
    for(auto it=render_tabs_.begin();it!=render_tabs_.end();) {
        auto* page=static_cast<RenderPage*>(it->second);
        const auto body=workspace::render_body_value(workspace_,page->document_id,page->body_id);
        if(!body||!body->render) {
            if(render_job_&&render_job_->document_id==page->document_id&&render_job_->body_id==page->body_id)stop_render();
            if(active_render_page_==page)active_render_page_=nullptr;
            render_stack_->removeWidget(page);page->deleteLater();it=render_tabs_.erase(it);continue;
        }
        page->setProperty("renderTitle",tr("Render — %1").arg(QString::fromStdString(render_owner_name(workspace_,page->document_id)+" / "+body->name)));
        if(page==active_render_page_) {
            page->set_saved(body->render->images);
            const auto job=render_job_;const bool has_job=job&&job->document_id==page->document_id&&job->body_id==page->body_id;
            const bool changed=page->live_exists!=has_job;const bool was_running=page->live_running;page->live_exists=has_job;
            if(has_job) {
                const bool done=job->done.load();page->live_running=!done;page->live_complete=done&&job->accepted;page->retained_id=job->retained_id;
                unsigned completed;{std::lock_guard guard(job->mutex);page->live_image=job->latest;completed=job->completed;}
                page->progress->setRange(0,int(job->input.definition.settings.samples));page->progress->setValue(int(completed));
                page->live_status=!done?tr("Rendering: %1 / %2 samples").arg(completed).arg(job->input.definition.settings.samples):
                    !job->error.empty()?tr(job->error.c_str()):job->cancelled?tr("Rendering cancelled."):
                    !render_inputs_current()?tr("Snapshot of an earlier model state. You can keep or export it."):
                    tr("Rendered %1 × %2 pixels in %3 s. Export with F7.").arg(job->input.definition.settings.width).arg(job->input.definition.settings.height).arg(job->seconds,0,'f',1);
            }else {page->live_image={};page->live_running=page->live_complete=false;}
            if(changed||(was_running&&!page->live_running))page->rebuild_list();
            else if(page->selected_id().empty())page->show_selection();else page->update_controls();
        }
        ++it;
    }
}
void AssemblyWorkspaceWindow::select_render_tab(const QString& id) {
    const auto found=render_tabs_.find(id);if(found==render_tabs_.end())return;
    if(properties_dialog_||!active_sketch_id_.empty()||section_dialog_){refresh_tabs();return;}
    auto* page=static_cast<RenderPage*>(found->second);
    // An active nested owner keeps its top-level Assembly and occurrence context
    // while showing a gallery, just as when opening its properties.
    if(workspace_.active_document_id()!=page->document_id) {
        remember_document_camera();
        workspace_.activate(page->document_id);workspace_.display_top_level(page->document_id);refresh_scene();
        restore_document_camera(page->document_id);
    }
    active_browser_=nullptr;active_file_manager_=nullptr;active_preview_=nullptr;active_render_page_=page;
    render_stack_->setCurrentWidget(page);refresh_render_tabs();update_document_area_visibility();rebuild_application_toolbar();
}
bool AssemblyWorkspaceWindow::close_render_tab(int index) {
    if(index<0||index>=tabs_->count())return false;const auto id=tabs_->tabData(index).toString();
    const auto found=render_tabs_.find(id);if(found==render_tabs_.end())return false;
    auto* page=found->second;const bool active=page==active_render_page_;if(active)active_render_page_=nullptr;
    render_stack_->removeWidget(page);page->deleteLater();render_tabs_.erase(found);refresh_tabs();if(active)rebuild_application_toolbar();return true;
}
void AssemblyWorkspaceWindow::show_render_result() {
    if(properties_dialog_||!active_sketch_id_.empty()||section_dialog_)return;
    auto document_id=workspace_.active_document_id(),body_id=active_render_id();
    const auto body=workspace::render_body_value(workspace_,document_id,body_id);
    if(!body||!body->render)return;
    const auto id=tab_id(document_id,body_id);
    if(!render_tabs_.contains(id)) {
        auto* page=new RenderPage(document_id,body_id,render_stack_,workspace_.open_assembly(document_id)!=nullptr);render_stack_->addWidget(page);render_tabs_[id]=page;
        page->commit=[this,page](std::vector<document::RenderImage> images){try {
            static_cast<void>(workspace::commit_render_images(workspace_,page->document_id,page->body_id,std::move(images)));refresh_tabs();
        }catch(const std::exception& e){state_->setText(tr(e.what()));refresh_render_tabs();}};
        connect(page->keep,&QAction::triggered,this,[this]{retain_render_image();});
        connect(page->stop,&QAction::triggered,this,[this]{stop_render();});
        connect(page->export_button,&QAction::triggered,this,[this]{export_render_image();});
    }
    select_render_tab(id);refresh_tabs();
}
void AssemblyWorkspaceWindow::retain_render_image() {
    auto* page=static_cast<RenderPage*>(active_render_page_.data());const auto job=render_job_;
    if(!page||!job||!job->done.load()||!job->accepted||page->document_id!=job->document_id||page->body_id!=job->body_id)return;
    try {
        const auto pixels=job->latest;
        auto data=run_background_task([pixels]{auto data=std::make_shared<document::RenderImageData>();data->png_base64=encode_image(pixels);
            data->thumbnail_base64=encode_image(pixels.scaled(160,100,Qt::KeepAspectRatio,Qt::SmoothTransformation));return data;});
        const auto body=workspace::render_body_value(workspace_,job->document_id,job->body_id);
        if(!body||!body->render||render_runtime(workspace_,job->document_id)!=job->runtime.lock())return;
        auto images=body->render->images;if(std::ranges::any_of(images,[&](const auto& i){return i.id==job->retained_id;}))return;
        document::RenderImage image;image.id=kernel::make_stable_id();image.name=tr("Image %1").arg(images.size()+1).toStdString();
        image.created_utc=job->captured_utc;image.width=pixels.width();image.height=pixels.height();image.data=std::move(data);
        const auto retained=image.id;images.push_back(std::move(image));
        static_cast<void>(workspace::commit_render_images(workspace_,job->document_id,job->body_id,std::move(images)));job->retained_id=retained;refresh_tabs();
    }catch(const std::exception& e){state_->setText(tr(e.what()));}
}
void AssemblyWorkspaceWindow::export_render_image() {
    QImage pixels;std::string owner;
    if(const auto* page=static_cast<RenderPage*>(active_render_page_.data())) {
        if(!page->export_button->isEnabled())return;pixels=page->canvas->image;owner=page->document_id;
    }else if(render_job_&&render_job_->done.load()&&render_job_->accepted&&render_job_->document_id==workspace_.active_document_id()) {
        pixels=render_job_->latest;owner=render_job_->document_id;
    }
    if(pixels.isNull()){state_->setText(tr("Render the image before exporting it."));return;}
    if(!render_runtime(workspace_,owner))return;
    const auto file=render_owner_path(workspace_,owner);
    auto suggested=file.empty()?working_directory_/"render.jpg":file;suggested.replace_extension(".jpg");
    const auto path=save_file(this,tr("Exportovat"),QString::fromStdString(document::path_to_utf8(suggested)),
        tr("JPEG (*.jpg *.jpeg);;PNG (*.png)"),"jpg",application_settings_.translations);
    if(path.isEmpty())return;
    try {
        const auto extension=QFileInfo(path).suffix().toLower();
        if(extension!="jpg"&&extension!="jpeg"&&extension!="png")throw std::invalid_argument("Choose JPEG or PNG for the rendered image.");
        run_background_task([pixels,target=std::filesystem::u8path(path.toStdString())]{return drawing_render::write_image(pixels,target,true);});
        state_->setText(tr("Export uložen: %1").arg(path));
    }catch(const std::exception& e){QMessageBox::warning(this,tr("Export obrázku selhal"),tr(e.what()));}
}
} // namespace zima::app
