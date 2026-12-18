#include "trail.hpp"
#include "trail_archive.hpp"
#include "../file_dialog.hpp"
#include "../resource_icon.hpp"
#include "../tool_button_style.hpp"
#include <zima/viewer/mesh_view.hpp>
#include <QAbstractSpinBox>
#include <QActionGroup>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QActionEvent>
#include <QKeyEvent>
#include <QSlider>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <iostream>

namespace zima::app {
namespace {
using namespace trail;
using View = viewer::MeshView;

QString clock_text(qint64 ms) {
    return QStringLiteral("%1:%2").arg(ms/60000).arg(ms/1000%60,2,10,QLatin1Char('0'));
}

QIcon skip_icon(bool forward, const QColor& color) {
    QPixmap icon(48,48);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    if(!forward) {
        painter.translate(48,0);
        painter.scale(-1,1);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawPolygon(QPolygon{{9,8},{9,40},{32,24}});
    painter.drawRect(34,8,5,32);
    return QIcon(icon);
}

QIcon record_icon() {
    QPixmap icon(32,32);
    icon.fill(Qt::transparent);
    QPainter painter(&icon);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor("#f53e43"));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(4,4,24,24);
    return QIcon(icon);
}

class Pointer final : public QWidget {
public:
    bool clicked{};
    explicit Pointer(QWidget* parent): QWidget(parent) {
        resize(42,42);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if(clicked) {
            p.setPen(QPen(QColor("#00d1ff"),3));
            p.drawEllipse(3,3,36,36);
        }
        p.setBrush(Qt::white);
        p.setPen(QPen(Qt::black,1.3));
        p.drawPolygon(QPolygon{{21,21},{21,38},{26,33},{33,33}});
    }
};

class Trail final : public QWidget {
public:
    QMainWindow* window;
    QToolBar* toolbar;
    std::function<QString()> directory;
    std::function<View*()> current;
    QWidget *panel;
    QFrame* popover;
    QToolButton *expand,*record,*play,*stop,*start,*step,*open,*save,*settings;
    QLabel *time;
    QSlider *position;
    QMenu* menu;
    QAction *shorten,*camera,*cursor,*clicks;
    QTimer tick;
    QElapsedTimer clock;
    Archive archive;
    QPointer<QObject> subscriptions;
    QSet<QObject*> observed;
    QPointer<View> source;
    size_t publication{};
    QByteArray previous_scene;
    QJsonObject previous_camera,previous_selection;
    QPoint pointer{-1,-1};
    bool dirty{},playing{},narrow{};
    qreal speed{1};
    qint64 at{};
    QPointer<QWidget> stage;
    View* preview{};
    Pointer* marker{};
    QLabel* caption{};
    QListWidget* actions{};
    std::map<int,int> action_rows;
    int shown_scene{-1},shown_camera{-1},shown_selection{-1};

    Trail(QMainWindow* main, QToolBar* bar, std::function<QString()> dir, std::function<View*()> view)
        : QWidget(bar),window(main),toolbar(bar),directory(std::move(dir)),current(std::move(view)) {
        setObjectName("trailControls");
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0,0,8,0);
        panel = new QWidget(this);
        panel->setObjectName("trailPanel");
        layout->addWidget(panel);
        expand = new QToolButton(this);
        expand->setObjectName("trailExpand");
        expand->setIcon(resource_icon("media-play"));
        expand->setToolTip(tr("Work recording"));
        layout->addWidget(expand);
        expand->hide();
        popover = new QFrame(main);
        popover->setFrameShape(QFrame::StyledPanel);
        popover->setAutoFillBackground(true);
        popover->setStyleSheet(command_button_style());
        popover->hide();
        auto* popup_layout = new QHBoxLayout(popover);
        popup_layout->setContentsMargins(6,4,6,4);
        connect(expand,&QToolButton::clicked,this,[this]{
            popover->setVisible(!popover->isVisible());
            arrange();
        });
        auto* row = new QHBoxLayout(panel);
        row->setContentsMargins(0,0,0,0);
        row->setSpacing(3);
        auto button = [&](const char* id,const QIcon& icon,const QString& tip) {
            auto* b = new QToolButton(panel);
            b->setObjectName(id);
            b->setIcon(icon);
            b->setAutoRaise(true);
            b->setIconSize({19,19});
            b->setToolTip(tip);
            b->setAccessibleName(tip);
            row->addWidget(b);
            return b;
        };
        start = button("trailStart",skip_icon(false,palette().buttonText().color()),tr("Go to start"));
        play = button("trailPlay",{},tr("Play or pause"));
        step = button("trailStep",skip_icon(true,palette().buttonText().color()),tr("Next action"));
        stop = button("trailStop",resource_icon("media-stop"),tr("Stop"));
        record = button("trailRecord",record_icon(),tr("Record work"));
        record->setText(QStringLiteral("REC"));
        record->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        record->setCheckable(true);
        position = new QSlider(Qt::Horizontal,panel);
        position->setObjectName("trailPosition");
        position->setMinimumWidth(120);
        position->setToolTip(tr("Recording position"));
        row->addWidget(position,1);
        row->addSpacing(4);
        time = new QLabel(panel);
        time->setSizePolicy(QSizePolicy::Fixed,QSizePolicy::Preferred);
        time->setAlignment(Qt::AlignRight|Qt::AlignVCenter);
        row->addWidget(time);
        row->addSpacing(4);
        auto* separator = new QFrame(panel);
        separator->setObjectName("trailSeparator");
        separator->setFixedWidth(1);
        separator->setStyleSheet("QFrame#trailSeparator { background:#00D1FF; border:none; margin:4px 0; }");
        row->addWidget(separator);
        open = button("trailOpen",resource_icon("open"),tr("Open recording"));
        save = button("trailSave",resource_icon("save"),tr("Save recording"));
        settings = button("trailSettings",resource_icon("settings"),tr("Recording settings"));
        settings->setPopupMode(QToolButton::InstantPopup);
        menu = new QMenu(settings);
        settings->setMenu(menu);
        auto* speeds = new QActionGroup(menu);
        menu->addSection(tr("Playback speed"));
        for(double rate : {.5,1.,1.5,2.,4.}) {
            auto* item = menu->addAction(QLocale().toString(rate)+QStringLiteral("×"));
            item->setCheckable(true);
            item->setChecked(rate==1);
            speeds->addAction(item);
            connect(item,&QAction::triggered,this,[this,rate]{ speed=rate; clock.restart(); });
        }
        menu->addSeparator();
        const auto option = [&](const QString& name) {
            auto* item=menu->addAction(name);
            item->setCheckable(true);
            item->setChecked(true);
            connect(item,&QAction::triggered,this,[this]{ if(stage) seek(at,true); });
            return item;
        };
        shorten=option(tr("Shorten long pauses"));
        camera=option(tr("Replay camera movements"));
        cursor=option(tr("Show pointer"));
        clicks=option(tr("Show clicks"));
        connect(record,&QToolButton::clicked,this,[this]{ if(subscriptions) finish(); else begin(); });
        connect(play,&QToolButton::clicked,this,[this]{
            playing=!playing;
            if(playing) seek(at>=archive.duration()?0:at);
            synchronize();
        });
        connect(start,&QToolButton::clicked,this,[this]{ playing=false; seek(0); synchronize(); });
        connect(step,&QToolButton::clicked,this,[this]{
            playing=false;
            auto next=archive.duration();
            for(const auto& item : archive.events)
                if(item.time>at && (item.data.contains("text") || item.size)) { next=item.time; break; }
            seek(next);
            synchronize();
        });
        connect(stop,&QToolButton::clicked,this,[this]{ if(subscriptions) finish(); else dismiss(); });
        connect(position,&QSlider::valueChanged,this,[this](int value){
            playing=false;
            seek(value);
            synchronize();
        });
        connect(open,&QToolButton::clicked,this,[this]{
            const auto path=open_file(window,tr("Open recording"),directory(),tr("Work recordings (*.trailz *.trailz.part)"));
            if(!path.isEmpty()) load(path);
        });
        connect(save,&QToolButton::clicked,this,[this]{
            const auto path=save_file(window,tr("Save recording"),
                QDir(directory()).filePath(QDateTime::currentDateTime().toString("'ZIMA-'yyyyMMdd-HHmmss'.trailz'")),
                tr("Work recording (*.trailz)"),"trailz");
            if(!path.isEmpty()) store(path);
        });
        connect(&tick,&QTimer::timeout,this,[this]{ advance(); });
        toolbar->installEventFilter(this);
        window->installEventFilter(this);
        synchronize();
    }

    ~Trail() override {
        if(qApp)qApp->removeEventFilter(this);
        delete subscriptions.data();
    }

    void arrange() {
        const bool compact=toolbar->width()<1440;
        if(compact!=narrow) {
            narrow=compact;
            popover->hide();
            expand->setVisible(compact);
            if(compact) popover->layout()->addWidget(panel);
            else static_cast<QHBoxLayout*>(layout())->insertWidget(0,panel);
            panel->show();
            updateGeometry();
        }
        if(stage) {
            stage->setGeometry(window->centralWidget()->geometry());
            if(shown_camera>=0)show_camera(archive.events.at(shown_camera).data);
        }
        if(popover->isVisible()) {
            popover->adjustSize();
            const auto p=expand->mapTo(window,QPoint(expand->width(),expand->height()+4));
            popover->move(std::max(0,p.x()-popover->width()),p.y());
            popover->raise();
        }
    }

    void show_time(qint64 ms) {
        const QSignalBlocker block(position);
        const auto total=std::max(ms,archive.duration());
        position->setRange(0,int(total));
        position->setValue(int(ms));
        time->setText(clock_text(ms)+" / "+clock_text(total));
    }
    void synchronize() {
        const bool rec=!subscriptions.isNull();
        const bool ready=!rec && !archive.events.empty();
        record->setChecked(rec);
        record->setEnabled(!stage);
        expand->setIcon(rec?record_icon():resource_icon(playing?"media-pause":"media-play"));
        play->setIcon(resource_icon(playing?"media-pause":"media-play"));
        for(QWidget* control : std::initializer_list<QWidget*>{play,step,start,position,save}) control->setEnabled(ready);
        stop->setEnabled(rec||stage);
        save->setEnabled(ready&&!playing);
        open->setEnabled(!rec&&!playing);
        time->setToolTip(archive.path());
        show_time(at);
        if(rec||playing)tick.start(33);else tick.stop();
    }

    bool belongs(QObject* o) const {
        for(;o;o=o->parent()) {
            if(o==this || o==panel || o==popover) return false;
            if(o==window) return true;
        }
        return false;
    }

    void note(const QString& kind, QJsonObject data={}, const QByteArray& block={}) {
        if(!subscriptions)return;
        try {
            archive.append(clock.isValid()?clock.elapsed():0,kind,std::move(data),block);
        } catch(...) { fail_recording(); }
    }

    void fail_recording() {
        detach();
        QTimer::singleShot(0,this,[this]{
            QMessageBox::warning(window,tr("Work recording"),tr("Recording stopped. Check the working directory and free space."));
        });
    }

    void command(QObject* o, QString label, const QString& kind) {
        if(kind=="button" || kind=="command")label.remove('&');
        label=label.simplified().left(256);
        if(label.isEmpty())return;
        note(kind,{{"text",label},{"id",o->objectName().left(128)}});
        dirty=true;
    }

    void observe(QObject* o) {
        if(!subscriptions || observed.contains(o) || !belongs(o)) return;
        auto* ctx=subscriptions.data();
        if(auto* action=qobject_cast<QAction*>(o)) {
            if(action->isSeparator())return;
            connect(action,&QAction::triggered,ctx,[this,action]{
                command(action,action->text(),"command");
            });
        } else if(auto* button=qobject_cast<QAbstractButton*>(o)) {
            if(auto* tool=qobject_cast<QToolButton*>(o);tool && tool->defaultAction()) {
                observe(tool->defaultAction());
                return;
            }
            connect(button,&QAbstractButton::pressed,ctx,[this,button]{
                command(button,button->text().isEmpty()?button->toolTip():button->text(),"button");
            });
        } else if(auto* box=qobject_cast<QComboBox*>(o)) {
            connect(box,&QComboBox::activated,ctx,[this,box]{command(box,box->currentText(),"choice");});
        } else if(auto* spin=qobject_cast<QAbstractSpinBox*>(o)) {
            connect(spin,&QAbstractSpinBox::editingFinished,ctx,[this,spin]{command(spin,spin->text(),"value");});
        } else if(auto* text=qobject_cast<QLineEdit*>(o)) {
            if(qobject_cast<QAbstractSpinBox*>(text->parentWidget()))return;
            connect(text,&QLineEdit::editingFinished,ctx,[this,text]{
                // Only model parameters. Never record general text entry, paths,
                // assistant conversations, browser input or credentials.
                if(text->echoMode()!=QLineEdit::Normal)return;
                bool ok{};
                text->locale().toDouble(text->text(),&ok);
                if(ok)command(text,text->text(),"value");
            });
        } else if(auto* tree=qobject_cast<QTreeWidget*>(o)) {
            connect(tree,&QTreeWidget::itemClicked,ctx,[this,tree](QTreeWidgetItem* item,int col){
                if(item) command(tree,item->text(col),"tree");
            });
        } else return;
        observed.insert(o);
        connect(o,&QObject::destroyed,ctx,[this,o]{observed.remove(o);});
    }

    bool eventFilter(QObject* o,QEvent* event) override {
        const auto type=event->type();
        if((o==window || o==toolbar) && (type==QEvent::Resize || type==QEvent::Show))
            QTimer::singleShot(0,this,[this]{ arrange(); });
        if(stage && type==QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key()==Qt::Key_Escape && belongs(o)) {
            dismiss();
            return true;
        }
        if(!subscriptions)return false;
        if(type==QEvent::Show || type==QEvent::FocusIn) {
            observe(o);
            if(type==QEvent::Show && belongs(o))
                if(auto* dialog=qobject_cast<QDialog*>(o))command(dialog,dialog->windowTitle(),"dialog");
        } else if(type==QEvent::ActionAdded) {
            observe(static_cast<QActionEvent*>(event)->action());
        } else if(type==QEvent::MouseButtonPress || type==QEvent::MouseMove || type==QEvent::MouseButtonRelease) {
            auto* view=current();
            if(view && o==view && view->isVisible()) {
                const auto* mouse=static_cast<QMouseEvent*>(event);
                pointer=mouse->position().toPoint();
                if(type==QEvent::MouseButtonPress) note("click",{{"x",double(pointer.x())/view->width()},
                    {"y",double(pointer.y())/view->height()},{"button",int(mouse->button())}});
                if(type==QEvent::MouseButtonRelease)dirty=true;
            }
        }
        return false;
    }

    void begin() {
        try {
            archive.begin(directory());
            at=0;
            source=nullptr;
            previous_camera={};
            previous_selection={};
            previous_scene.clear();
            pointer={-1,-1};
            dirty=true;
            subscriptions=new QObject(this);
            window->setProperty("trailRecording",true);
            for(auto* obj:window->findChildren<QObject*>())observe(obj);
            qApp->installEventFilter(this);
            archive.append(0,"start");
            clock.invalidate();
            sample();
            clock.start();
            synchronize();
        } catch(...) { fail_recording(); }
    }

    void detach() {
        qApp->removeEventFilter(this);
        delete subscriptions.data();
        window->setProperty("trailRecording",false);
        observed.clear();
        source=nullptr;
        previous_scene.clear();
        at=0;
        synchronize();
    }
    void finish() {
        dirty=true;
        sample();
        note("end");
        detach();
    }
    void sample() {
        auto* view=current();
        if(!view || !view->isVisible()) {
            source=nullptr;
            return;
        }
        if(dirty || view!=source || publication!=view->base_mesh_revision() || view->deformation_active()) {
            dirty=false;
            source=view;
            publication=view->base_mesh_revision();
            try {
                auto bytes=encode(view->mesh());
                if(bytes!=previous_scene) {
                    note("scene",{},bytes);
                    previous_scene=std::move(bytes);
                }
            } catch(...) { fail_recording(); return; }
        }
        QJsonArray state;
        for(auto v:view->camera_state())state.append(double(v));
        int visibility=0;
        for(int i=0;i<=int(viewer::ReferenceVisibility::AxisPoints);++i)
            if(view->reference_visible(viewer::ReferenceVisibility(i)))visibility|=1<<i;
        const QJsonObject pose{{"pose",state},{"fov",view->camera_field_of_view()},
            {"projection",int(view->projection_mode())},{"display",int(view->display_mode())},
            {"visibility",visibility},{"width",view->width()},{"height",view->height()}};
        if(pose!=previous_camera) {
            note("camera",pose);
            previous_camera=pose;
        }
        QJsonObject selection;
        if(auto c=view->confirmed_candidate()) {
            selection={{"owner",QString::fromStdString(c->owner_id)},{"key",QString::fromStdString(c->semantic_key)},
                {"path",QString::fromStdString(c->instance_path)},{"type",int(c->kind)}};
        }
        if(selection!=previous_selection) {
            note("selection",selection);
            previous_selection=selection;
        }
        if(pointer.x()>=0 && pointer.y()>=0) {
            note("pointer",{{"x",double(pointer.x())/view->width()},{"y",double(pointer.y())/view->height()}});
            pointer={-1,-1};
        }
    }

    void load(const QString& path) {
        try {
            Archive next;
            next.load(path);
            dismiss();
            archive=std::move(next);
            synchronize();
        } catch(...) { invalid(); }
    }
    void store(const QString& path) {
        try {
            archive.save(path);
            synchronize();
        } catch(...) {
            QMessageBox::warning(window,tr("Save recording"),tr("Could not save the recording. The source file was kept."));
        }
    }
    void invalid() {
        dismiss();
        QMessageBox::warning(window,tr("Open recording"),tr("The recording is damaged or uses an unsupported version."));
    }
    void dismiss() {
        playing=false;
        at=0;
        if(stage) {
            qApp->removeEventFilter(this);
            stage->hide();
            stage->deleteLater();
            stage=nullptr;
        }
        synchronize();
    }

    void create_stage() {
        stage=new QWidget(window);
        stage->setObjectName("trailPlayback");
        stage->setAutoFillBackground(true);
        stage->setFocusPolicy(Qt::StrongFocus);
        auto* layout=new QVBoxLayout(stage);
        layout->setContentsMargins(0,0,0,0);
        caption=new QLabel(stage);
        caption->setTextFormat(Qt::PlainText);
        caption->setContentsMargins(12,5,12,5);
        caption->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        layout->addWidget(caption);
        auto* body=new QHBoxLayout;
        body->setContentsMargins(0,0,0,0);
        body->setSpacing(1);
        layout->addLayout(body,1);
        actions=new QListWidget(stage);
        actions->setObjectName("trailActionList");
        actions->setFixedWidth(260);
        actions->setTextElideMode(Qt::ElideRight);
        actions->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        actions->setUniformItemSizes(true);
        action_rows.clear();
        for(int i=0;i<int(archive.events.size());++i) {
            const auto& item=archive.events[i];
            if(item.caption!=i)continue;
            const auto text=item.data.value("text").toString().simplified().left(256);
            action_rows.emplace(i,actions->count());
            auto* row=new QListWidgetItem(clock_text(item.time)+"   "+text,actions);
            row->setData(Qt::UserRole,item.time);
        }
        actions->setVisible(actions->count()>0);
        connect(actions,&QListWidget::itemClicked,this,[this](QListWidgetItem* row){
            playing=false;
            seek(row->data(Qt::UserRole).toLongLong());
            synchronize();
        });
        body->addWidget(actions);
        preview=new View(stage);
        preview->setAttribute(Qt::WA_TransparentForMouseEvents);
        body->addWidget(preview,1);
        marker=new Pointer(preview);
        marker->hide();
        shown_scene=shown_camera=shown_selection=-1;
        arrange();
        stage->show();
        stage->raise();
        stage->setFocus();
        if(popover->isVisible())popover->raise();
        qApp->installEventFilter(this);
    }

    void show_camera(const QJsonObject& data) {
        const auto array=data.value("pose").toArray();
        std::array<float,11> pose{};
        require(array.size()==11);
        for(int i=0;i<11;++i) {
            require(array[i].isDouble() && std::abs(array[i].toDouble())<1e25);
            pose[i]=float(array[i].toDouble());
        }
        const int display=data.value("display").toInt(-1);
        const int projection=data.value("projection").toInt(-1);
        const int visible=data.value("visibility").toInt();
        require(display>=0 && display<=int(viewer::DisplayMode::Shaded) && projection>=0 && projection<=1);
        for(int i=0;i<=int(viewer::ReferenceVisibility::AxisPoints);++i)
            preview->set_reference_visibility(viewer::ReferenceVisibility(i),visible&(1<<i));
        preview->set_display_mode(viewer::DisplayMode(display));
        preview->set_projection_mode(viewer::ProjectionMode(projection));
        if(camera->isChecked()) {
            const double scale=double(preview->height())/std::max(1,data.value("height").toInt());
            pose[5]*=float(scale);
            pose[6]*=float(scale);
            preview->set_camera_state(pose,data.value("fov").toDouble(45));
        } else {
            preview->set_standard_view(viewer::StandardView::Isometric);
            preview->fit_all();
        }
    }

    void show_selection(const QJsonObject& selection) {
        std::set<std::size_t> indices;
        const auto owner=selection.value("owner").toString().toStdString();
        const auto key=selection.value("key").toString().toStdString();
        const auto path=selection.value("path").toString().toStdString();
        if(!owner.empty() && !key.empty()) {
            const auto& edges=preview->mesh().edges;
            for(std::size_t i=0;i<edges.size();++i) {
                const auto& ref=edges[i].reference;
                if(ref.owner_id==owner && ref.semantic_key==key && ref.instance_path.get()==path)
                    indices.insert(i);
            }
        }
        preview->set_feature_selected_edge_indices(std::move(indices));
    }


    void seek(qint64 target,bool force=false) {
        if(archive.events.empty() || subscriptions)return;
        try {
            if(!stage)create_stage();
            at=std::clamp<qint64>(target,0,archive.duration());
            const auto& rows=archive.events;
            const auto it=std::upper_bound(rows.begin(),rows.end(),at,
                [](qint64 ms,const Event& e){ return ms<e.time; });
            require(it!=rows.begin());
            const auto& item=*std::prev(it);
            if(item.scene!=shown_scene) {
                preview->set_mesh(item.scene<0 ? kernel::ViewerMesh{} : archive.scene(item.scene));
                shown_scene=item.scene;
                force=true;
            }
            if(item.camera>=0 && (force || (camera->isChecked() && shown_camera!=item.camera))) {
                show_camera(rows[item.camera].data);
                shown_camera=item.camera;
            }
            if(force || item.selection!=shown_selection) {
                show_selection(item.selection<0?QJsonObject{}:rows[item.selection].data);
                shown_selection=item.selection;
            }
            const int row=item.caption<0?-1:action_rows.at(item.caption);
            if(actions->currentRow()!=row)actions->setCurrentRow(row);
            caption->setText(item.caption>=0 ? rows[item.caption].data.value("text").toString().simplified().left(256)
                                             : tr("Work recording"));
            marker->hide();
            if(item.pointer>=0 && camera->isChecked()) {
                const auto& data=rows[item.pointer].data;
                marker->clicked=clicks->isChecked() && item.click>=0 && at-rows[item.click].time<350;
                if(cursor->isChecked() || marker->clicked) {
                    const auto x=std::clamp(data.value("x").toDouble(),0.,1.);
                    const auto y=std::clamp(data.value("y").toDouble(),0.,1.);
                    const auto pose=item.camera>=0?rows[item.camera].data:QJsonObject{};
                    const double width=pose.value("width").toDouble(preview->width());
                    const double height=pose.value("height").toDouble(preview->height());
                    const double xoffset=(x-.5)*std::min(20.,width/std::max(1.,height))*preview->height();
                    marker->move(preview->width()/2+int(xoffset)-21,int(y*preview->height())-21);
                    marker->show();
                    marker->raise();
                    marker->update();
                }
            }
            show_time(at);
            clock.restart();
        } catch(...) { invalid(); }
    }

    void advance() {
        if(subscriptions) {
            sample();
            if(subscriptions)show_time(clock.elapsed());
        } else if(playing) {
            qint64 next=at+qRound64(speed*clock.elapsed());
            if(shorten->isChecked()) {
                const auto& rows=archive.events;
                auto it=std::upper_bound(rows.begin(),rows.end(),at,
                    [](qint64 ms,const Event& e){return ms<e.time;});
                if(it!=rows.begin() && it!=rows.end() && it->time-next>1000 &&
                   next-std::prev(it)->time>=1000)next=it->time;
            }
            seek(next);
            if(at>=archive.duration()) {
                playing=false;
                synchronize();
            }
        }
    }
};
}

void install_trail(QMainWindow* window,QToolBar* toolbar,
                   std::function<QString()> directory,std::function<viewer::MeshView*()> view) {
    toolbar->addWidget(new Trail(window,toolbar,std::move(directory),std::move(view)));
}

void trail_console_command(QMainWindow* window, const QString& command) {
    if(!window->property("trailRecording").toBool())return;
    if(auto* control=dynamic_cast<Trail*>(window->findChild<QWidget*>("trailControls")))
        control->command(window,command,"console");
}

#include "trail_verification.inc"
}
