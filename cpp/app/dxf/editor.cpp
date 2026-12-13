#include "editor.hpp"
#include "drawing.hpp"
#include "../application_settings.hpp"
#include "../file_dialog.hpp"
#include "../resource_icon.hpp"
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollArea>
#include <QShortcut>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>
#include <QWidgetAction>
#include <algorithm>
#include <cmath>

namespace zima::app {
using namespace dxf;
namespace {
enum class Tool {Select,Line,Polyline,Rectangle,Circle,Arc,Spline,Dimension,Trim,Move,Copy,Mirror,Scale,Array,Insert};
using Items=QMap<int,Shape>;
struct Edit final:QUndoCommand{
    std::function<void(bool)> apply;
    void redo() override{apply(true);}
    void undo() override{apply(false);}
};
struct Rendered {
    QPainterPath path;
    QList<Shape> texts;
    QPainterPath filled;
    QRectF box;
};
QIcon chip(QColor c){
    QPixmap p(16,16);p.fill(c);return QIcon(p);
}
QByteArray digest(const QByteArray& data){return QCryptographicHash::hash(data,QCryptographicHash::Sha256);}
}

class DxfEditor::Impl final : public QWidget {
public:
    DxfEditor& tab;
    ApplicationSettings prefs;
    Drawing doc;
    QUndoStack stack;
    QString file;
    QByteArray saved;
    bool unsaved{},dark{};
    QMap<int,Rendered> cache;
    QSet<int> selected;
    Tool tool=Tool::Select;
    QMap<Tool,QToolButton*> actions;
    QToolButton *layers{},*ortho{},*snap{},*grid{};
    QComboBox *colors{},*blocks{};
    QLabel *status{},*coordinates{};
    QLineEdit *entry{},*blockName{};
    QSpinBox *columns{},*rows{};
    QDoubleSpinBox *factor{};
    QWidget *arrayPanel{},*blockPanel{};
    QPointF center{},cursor{},panPoint{},press{},dragBase{};
    QList<QPointF> clicks;
    bool panning{},box{},snapped{},dragging{};
    int active=-1,grip=-1;
    double zoom=3.;
    QString warning;
    explicit Impl(DxfEditor& parent,const ApplicationSettings& settings):QWidget(&parent),tab(parent),prefs(settings){
        dark=settings.theme=="dark";
        setObjectName("dxfCanvas");setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(200,120);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        buildUi();
        stack.setUndoLimit(200);
        connect(&stack,&QUndoStack::indexChanged,this,[this]{notify();});
        connect(&stack,&QUndoStack::cleanChanged,this,[this]{notify();});
        const auto key=[&](QKeySequence k,auto fn){
            auto* s=new QShortcut(k,&tab);s->setContext(Qt::WidgetWithChildrenShortcut);
            connect(s,&QShortcut::activated,this,fn);
        };
        key(QKeySequence(Qt::Key_F8),[this]{ortho->toggle();});
        key(QKeySequence(Qt::Key_F9),[this]{snap->toggle();});
    }
    ~Impl() override {stack.disconnect(this);}
    void notify(){if(tab.changed)tab.changed();}
    QPointF screen(QPointF p)const{return QPointF(width()*.5,height()*.5)+QPointF(p.x()-center.x(),center.y()-p.y())*zoom;}
    QPointF world(QPointF p)const{auto d=(p-QPointF(width()*.5,height()*.5))/zoom;return center+QPointF(d.x(),-d.y());}
    QTransform transform()const{return {zoom,0,0,-zoom,screen({}).x(),screen({}).y()};}
    bool enabled(const Shape& s)const{
        auto layer=doc.layers.value(s.layer);return layer.visible&&!layer.locked;
    }
    QColor color(const Shape& s)const{
        const auto l=doc.layers.value(s.layer);
        return ink(s.color==256?l.color:s.color,dark,s.rgb>=0?s.rgb:(s.color==256?l.rgb:-1));
    }
    Rendered render(const Shape& s)const{
        Rendered item;
        for(const auto& part:doc.expand(s)){
            if(!doc.layers.value(part.layer).visible)continue;
            if(part.kind==Kind::Text)item.texts<<part;
            else if(part.kind==Kind::Triangle)item.filled.addPath(part.outline(zoom));
            else item.path.addPath(part.outline(zoom));
        }
        item.box=item.path.boundingRect();
        for(const auto& t:item.texts){
            const auto half=t.radius*std::max(1.,t.name.size()*.4);
            item.box|=QRectF(t.points[0]-QPointF(half,half),QSizeF(2*half,2*half));
        }
        return item;
    }
    void refresh(){
        cache.clear();
        for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)cache.insert(it.key(),render(it.value()));
        update();
    }
    void fit(){
        QRectF box;
        for(auto it=cache.cbegin();it!=cache.cend();++it)if(doc.layers.value(doc.shapes[it.key()].layer).visible)
            box|=it->box.adjusted(-.01,-.01,.01,.01);
        const bool blank=box.isNull();
        if(blank)box=QRectF(-25,-20,300,200);
        center=box.center();
        zoom=std::clamp(.85*std::min(width()/box.width(),height()/box.height()),1.e-6,1.e5);
        resample();
    }
    void resample(){
        for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)
            if(it->kind==Kind::Spline||it->kind==Kind::Block||it->kind==Kind::Point)cache[it.key()]=render(*it);
        update();
    }
    void draw(QPainter& painter,const Rendered& item,QColor c,bool dashed=false){
        painter.setPen(QPen(c,0,dashed?Qt::DashLine:Qt::SolidLine));
        painter.drawPath(item.path);
        if(!item.filled.isEmpty())painter.fillPath(item.filled,c);
        for(const auto& text:item.texts){
            painter.save();painter.translate(text.points[0]);painter.rotate(text.start);
            painter.scale(text.radius/80.,-text.radius/80.);
            QFont f=font();f.setPixelSize(100);painter.setFont(f);
            painter.drawText(QRectF(-5000,-150,10000,300),Qt::AlignCenter,text.name);
            painter.restore();
        }
    }
    void buildUi();
    void layerMenu();
    void updateLayer(){
        layers->setText(doc.current);
        const auto l=doc.layers.value(doc.current);
        layers->setIcon(chip(ink(l.color,dark,l.rgb)));
        blocks->clear();
        for(auto it=doc.blocks.cbegin();it!=doc.blocks.cend();++it)
            if(!it.key().startsWith('*')&&!it.key().startsWith('$')&&!it->members.empty())blocks->addItem(it.key());
    }
    void changeLayer(const QString& name,Layer l,bool makeCurrent){
        const auto previous=doc.layers;const auto activeLayer=doc.current;
        if(previous.contains(name)&&previous[name]==l&&(!makeCurrent||name==activeLayer))return;
        auto* e=new Edit;
        e->apply=[=,this](bool forward){
            doc.layers=previous;doc.current=activeLayer;
            if(forward){doc.layers[name]=l;if(makeCurrent)doc.current=name;}
            selected.clear();cancel();updateLayer();refresh();
        };
        stack.push(e);
    }
    void commit(Items after,QSet<int> removed={},bool keep=true){
        Items before;
        for(int id:removed)if(doc.shapes.contains(id))before.insert(id,doc.shapes.value(id));
        for(auto it=after.cbegin();it!=after.cend();++it)if(doc.shapes.contains(it.key()))before.insert(it.key(),doc.shapes.value(it.key()));
        if(after==before)return;
        auto* e=new Edit;
        e->apply=[this,before,after,keep](bool forward){
            const auto& from=forward?before:after;
            const auto& to=forward?after:before;
            selected.clear();
            for(auto it=from.cbegin();it!=from.cend();++it){doc.shapes.remove(it.key());cache.remove(it.key());}
            for(auto it=to.cbegin();it!=to.cend();++it){
                doc.shapes[it.key()]=*it;cache[it.key()]=render(*it);
                if(keep&&enabled(*it))selected.insert(it.key());
            }
            update();
        };
        stack.push(e);
    }
    void erase(){
        if(!selected.isEmpty()){commit({},selected);choose(Tool::Select);}
    }
    void cancel(){
        clicks.clear();box=false;dragging=false;snapped=false;active=grip=-1;update();
    }
    void choose(Tool next){
        cancel();
        tool=next;
        if(next>=Tool::Line&&next<=Tool::Trim)selected.clear();
        for(auto it=actions.cbegin();it!=actions.cend();++it)it.value()->setChecked(it.key()==tool);
        setCursor(tool==Tool::Select?Qt::ArrowCursor:Qt::CrossCursor);
        arrayPanel->setVisible(tool==Tool::Array);
        factor->setVisible(tool==Tool::Scale);
        blockPanel->setVisible(tool==Tool::Insert);
        hint();setFocus();
    }
    void hint(){
        QString msg;
        switch(tool){
        case Tool::Select:msg=tr("Select geometry. Drag a grip to edit. Delete removes the selection.");break;
        case Tool::Circle:msg=clicks.empty()?tr("Pick the center."):tr("Pick the radius.");break;
        case Tool::Spline:case Tool::Polyline:msg=tr("Pick points. Enter or middle click finishes.");break;
        case Tool::Arc:msg=tr("Pick the start, a point on the arc and the end.");break;
        case Tool::Dimension:msg=tr("Pick two points, then place the dimension.");break;
        case Tool::Trim:msg=tr("Click the part to remove between intersections.");break;
        case Tool::Insert:msg=tr("Choose a block and pick its insertion point.");break;
        case Tool::Move:case Tool::Copy:case Tool::Mirror:case Tool::Array:case Tool::Scale:
            if(selected.empty())msg=tr("Select geometry first.");
            else if(tool==Tool::Mirror)msg=tr("Pick two points on the mirror axis.");
            else if(tool==Tool::Scale)msg=tr("Set the scale factor and pick the base point.");
            else if(tool==Tool::Array)msg=tr("Pick two points to define column and row spacing.");
            else msg=clicks.empty()?tr("Pick the base point."):tr("Pick the destination.");
            break;
        default:msg=clicks.empty()?tr("Pick the first point."):tr("Pick the next point.");break;
        }
        status->setText(msg);
    }
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    int pick(QPointF p) const;
    QPointF locate(QPointF p);
    QList<Shape> draft(QList<QPointF> points) const;
    Items transformed(QPointF p,bool preview) const;
    void point(QPointF p);
    void finish();
    void cut(QPointF p);
};

void DxfEditor::Impl::buildUi(){
    auto* layout=new QVBoxLayout(&tab);layout->setSpacing(3);layout->setContentsMargins(2,2,2,2);
    auto* bar=new QHBoxLayout;layout->addLayout(bar);
    bar->addWidget(new QLabel(tr("Layer")));
    layers=new QToolButton;layers->setObjectName("dxfLayers");layers->setMinimumWidth(146);
    layers->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    layers->setPopupMode(QToolButton::InstantPopup);bar->addWidget(layers);
    layers->setMenu(new QMenu(layers));connect(layers->menu(),&QMenu::aboutToShow,this,[this]{layerMenu();});
    colors=new QComboBox;colors->setObjectName("dxfColor");colors->addItem(tr("By layer"),256);
    for(int i=1;i<=9;++i)colors->addItem(chip(ink(i,dark)),QString::number(i),i);
    colors->setMinimumWidth(100);bar->addWidget(colors);
    connect(colors,&QComboBox::activated,this,[this]{
        Items changed;
        for(auto id:selected){auto s=doc.shapes.value(id);s.color=colors->currentData().toInt();s.rgb=-1;changed[id]=s;}
        commit(changed);
    });
    const auto toggle=[&](QString text,QString id,bool on){
        auto* b=new QToolButton;b->setObjectName(id);b->setText(text);b->setCheckable(true);b->setChecked(on);
        b->setStyleSheet("QToolButton{padding:4px 10px}QToolButton:checked{background:#00cff5;color:#092332}");
        bar->addWidget(b);return b;
    };
    ortho=toggle(tr("Ortho")+"  F8","dxfOrtho",prefs.dxf_ortho);
    snap=toggle(tr("Object snaps")+"  F9","dxfSnap",prefs.dxf_snap);
    grid=toggle(tr("Grid"),"dxfGrid",false);connect(grid,&QToolButton::toggled,this,[this]{update();});
    bar->addStretch();
    auto* fitButton=new QToolButton;fitButton->setIcon(resource_icon("zoom-out"));fitButton->setToolTip(tr("Přizpůsobit pohled"));
    connect(fitButton,&QToolButton::clicked,this,[this]{fit();});bar->addWidget(fitButton);
    auto* body=new QHBoxLayout;layout->addLayout(body,1);body->addWidget(this,1);
    auto* rail=new QScrollArea;rail->setFrameShape(QFrame::NoFrame);rail->setWidgetResizable(true);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* panel=new QWidget;panel->setObjectName("dxfCommands");auto* commands=new QVBoxLayout(panel);
    commands->setContentsMargins(4,0,4,0);commands->setSpacing(1);rail->setWidget(panel);body->addWidget(rail);
    const auto button=[&](QString id,QString icon,QString text){
        auto* b=new QToolButton;b->setObjectName("dxf"+id);b->setText(text);b->setToolTip(text);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);b->setIcon(resource_icon(icon));b->setIconSize({18,18});
        b->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);b->setAutoRaise(true);
        b->setStyleSheet("QToolButton{text-align:left;padding:4px;border:0} QToolButton:hover{background:rgba(60,172,212,65)} QToolButton:checked{background:#00cff5;color:#092332}");
        commands->addWidget(b);return b;
    };
    const auto add=[&](Tool t,QString id,QString icon,QString text){
        auto* b=button(id,icon,text);actions[t]=b;b->setCheckable(true);
        connect(b,&QToolButton::clicked,this,[this,t]{choose(t);});
    };
    auto line=[&]{
        auto* divider=new QFrame;divider->setFixedHeight(1);divider->setStyleSheet("background:#009ebc");
        commands->addSpacing(4);commands->addWidget(divider);commands->addSpacing(4);
    };
    add(Tool::Select,"Select","select",tr("Výběr"));line();
    add(Tool::Line,"Line","sketch-segment",tr("Úsečka"));
    add(Tool::Polyline,"Polyline","sketch-polyline",tr("Lomená čára"));
    add(Tool::Rectangle,"Rectangle","sketch-rectangle",tr("Obdélník"));
    add(Tool::Circle,"Circle","sketch-circle",tr("Kružnice"));
    add(Tool::Arc,"Arc","sketch-arc",tr("Oblouk"));
    add(Tool::Spline,"Spline","sketch-spline",tr("B-spline"));
    line();
    add(Tool::Trim,"Trim","sketch-trim",tr("Ořezat"));
    add(Tool::Move,"Move","file-move",tr("Move"));
    add(Tool::Copy,"Copy","file-copy",tr("Copy"));
    add(Tool::Mirror,"Mirror","sketch-mirror",tr("Zrcadlit"));
    add(Tool::Scale,"Scale","scale",tr("Scale"));
    factor=new QDoubleSpinBox;factor->setObjectName("dxfFactor");factor->setDecimals(6);
    factor->setRange(.000001,1.e6);factor->setValue(1.);factor->setSingleStep(.1);factor->setPrefix("× ");commands->addWidget(factor);
    add(Tool::Array,"Array","pattern",tr("Pole"));
    arrayPanel=new QWidget;auto* counts=new QHBoxLayout(arrayPanel);counts->setContentsMargins(0,0,0,0);
    for(bool horizontal:{true,false}){
        auto* count=new QSpinBox;count->setRange(1,100);count->setValue(horizontal?2:1);
        count->setPrefix(horizontal?"X  ":"Y  ");count->setObjectName(horizontal?"dxfColumns":"dxfRows");
        counts->addWidget(count);(horizontal?columns:rows)=count;
    }
    commands->addWidget(arrayPanel);
    connect(button("Delete","delete",tr("Delete")),&QToolButton::clicked,this,[this]{erase();});line();
    add(Tool::Dimension,"Dimension","drawing-dimension",tr("Aligned dimension"));
    add(Tool::Insert,"Insert","title-block",tr("Insert block"));
    blockPanel=new QWidget;auto* bl=new QVBoxLayout(blockPanel);bl->setContentsMargins(0,0,0,0);
    blocks=new QComboBox;blocks->setObjectName("dxfBlocks");blocks->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);bl->addWidget(blocks);
    blockName=new QLineEdit;blockName->setObjectName("dxfBlockName");blockName->setPlaceholderText(tr("Block name"));bl->addWidget(blockName);
    auto* create=new QPushButton(tr("Block from selection"));create->setObjectName("dxfMakeBlock");bl->addWidget(create);
    connect(create,&QPushButton::clicked,this,[this]{
        const auto name=blockName->text().trimmed();
        if(selected.isEmpty()||!doc.modern||name.isEmpty()||name.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))||
            doc.blocks.keys().contains(name,Qt::CaseInsensitive)){status->setText(tr("Select geometry and enter a new name."));return;}
        Block b;QRectF bounds;
        for(auto id:selected){
            const auto s=doc.shapes.value(id);
            if(s.kind==Kind::Dimension||s.kind==Kind::Block){status->setText(tr("Select plain curves for this operation."));return;}
            b.members.append(s);bounds|=cache[id].box;
        }
        b.base=bounds.topLeft();
        auto* e=new Edit;
        e->apply=[this,name,b](bool forward){
            if(forward)doc.blocks[name]=b;else doc.blocks.remove(name);
            updateLayer();blocks->setCurrentText(name);
        };
        stack.push(e);blockName->clear();selected.clear();update();setFocus();
    });
    commands->addWidget(blockPanel);commands->addStretch();
    rail->setFixedWidth(std::clamp(panel->sizeHint().width()+24,190,290));
    auto* bottom=new QHBoxLayout;layout->addLayout(bottom);
    status=new QLabel;status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);bottom->addWidget(status,1);
    coordinates=new QLabel;bottom->addWidget(coordinates);
    entry=new QLineEdit;entry->setObjectName("dxfCoordinates");entry->setPlaceholderText("X ; Y    /    @ΔX ; ΔY");
    entry->setMaximumWidth(195);bottom->addWidget(entry);
    connect(entry,&QLineEdit::returnPressed,this,[this]{
        auto str=entry->text().trimmed();const bool relative=str.startsWith('@');if(relative)str.remove(0,1);
        auto pair=str.split(';');
        if(pair.size()==1&&tool==Tool::Circle&&clicks.size()==1){
            bool ok=false;double r=str.replace(',','.').toDouble(&ok);
            if(ok&&r>0&&std::isfinite(r)){point(clicks[0]+QPointF(r,0));entry->clear();}return;
        }
        if(pair.size()!=2)return;
        bool a,b;const double x=pair[0].replace(',','.').toDouble(&a),y=pair[1].replace(',','.').toDouble(&b);
        if(a&&b&&std::isfinite(x)&&std::isfinite(y)){
            point(QPointF(x,y)+(relative&&!clicks.empty()?clicks.back():QPointF{}));entry->clear();
        }
    });
    choose(Tool::Select);
}

void DxfEditor::Impl::layerMenu(){
    auto* menu=layers->menu();menu->clear();
    auto* widget=new QWidget(menu);auto* list=new QVBoxLayout(widget);list->setContentsMargins(6,5,6,5);
    for(auto it=doc.layers.cbegin();it!=doc.layers.cend();++it){
        const auto key=it.key();
        auto* row=new QHBoxLayout;list->addLayout(row);
        auto* visible=new QCheckBox;visible->setChecked(it->visible);visible->setToolTip(tr("Visible"));
        auto* locked=new QCheckBox(tr("Locked"));locked->setChecked(it->locked);
        auto* name=new QPushButton(key);name->setCheckable(true);name->setChecked(key==doc.current);
        auto* aci=new QComboBox;aci->setMinimumWidth(70);
        for(int i=1;i<=9;++i)aci->addItem(chip(ink(i,dark)),QString::number(i),i);
        if(it->color>9||it->rgb>=0)aci->addItem(chip(ink(it->color,dark,it->rgb)),QString::number(it->color),it->color);
        aci->setCurrentIndex(aci->count()>9?9:it->color-1);
        row->addWidget(visible);row->addWidget(name,1);row->addWidget(aci);row->addWidget(locked);
        connect(name,&QPushButton::clicked,this,[this,key,menu]{
            menu->close();
            const auto l=doc.layers.value(key);
            if(!l.visible||l.locked){status->setText(tr("Unlock and show the layer first."));return;}
            if(!selected.isEmpty()){
                Items after;for(int id:selected){auto s=doc.shapes.value(id);s.layer=key;after[id]=s;}
                commit(after);
            }else changeLayer(key,l,true);
            setFocus();
        });
        connect(visible,&QCheckBox::toggled,this,[this,key](bool on){auto l=doc.layers.value(key);l.visible=on;changeLayer(key,l,false);});
        connect(locked,&QCheckBox::toggled,this,[this,key](bool lock){auto l=doc.layers.value(key);l.locked=lock;changeLayer(key,l,false);});
        connect(aci,&QComboBox::activated,this,[this,key,aci]{auto l=doc.layers.value(key);l.color=aci->currentData().toInt();l.rgb=-1;changeLayer(key,l,false);});
    }
    auto* row=new QHBoxLayout;list->addLayout(row);
    auto* name=new QLineEdit;name->setPlaceholderText(tr("New layer"));name->setObjectName("dxfLayerName");
    auto* add=new QPushButton("+");add->setObjectName("dxfAddLayer");row->addWidget(name);row->addWidget(add);
    add->setEnabled(doc.canAddLayer);
    connect(name,&QLineEdit::returnPressed,add,&QPushButton::click);
    connect(add,&QPushButton::clicked,this,[this,menu,name]{
        const auto key=name->text().trimmed();
        if(key.isEmpty()||key.size()>100||key.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))||
            doc.layers.keys().contains(key,Qt::CaseInsensitive))return;
        changeLayer(key,Layer{},true);menu->close();setFocus();
    });
    auto* panel=new QWidgetAction(menu);
    auto* scroll=new QScrollArea;scroll->setWidget(widget);scroll->setWidgetResizable(true);
    scroll->setFixedSize(std::clamp(widget->sizeHint().width()+30,320,520),std::min(400,widget->sizeHint().height()+8));
    panel->setDefaultWidget(scroll);menu->addAction(panel);
}
int DxfEditor::Impl::pick(QPointF p)const{
    const double r=6/zoom;
    QPainterPathStroker pen;pen.setWidth(2*r);
    auto it=cache.cend();
    while(it!=cache.cbegin()){
        --it;
        if(!it->box.adjusted(-r,-r,r,r).contains(p)||!enabled(*doc.shapes.constFind(it.key())))continue;
        if(it->filled.contains(p)||pen.createStroke(it->path).contains(p))return it.key();
        for(const auto& t:it->texts)if(length(p-t.points[0])<t.radius*std::max(1.,t.name.size()*.4))return it.key();
    }
    return -1;
}
QPointF DxfEditor::Impl::locate(QPointF p){
    const auto raw=p;snapped=false;
    const auto anchor=dragging?dragBase:clicks.value(clicks.size()-1);
    const bool orthogonal=ortho->isChecked()&&(dragging||!clicks.empty())&&tool!=Tool::Dimension;
    const bool horizontal=std::abs(p.x()-anchor.x())>std::abs(p.y()-anchor.y());
    if(orthogonal){if(horizontal)p.setY(anchor.y());else p.setX(anchor.x());}
    if(!snap->isChecked()||(tool==Tool::Select&&!dragging)||tool==Tool::Trim)return p;
    const double r=10/zoom;double best=r;
    auto offer=[&](QPointF q){
        if(orthogonal&&std::abs(horizontal?q.y()-anchor.y():q.x()-anchor.x())>1e-8)return;
        const double distance=length(raw-q);
        if(distance<best){best=distance;p=q;snapped=true;}
    };
    offer({});
    if(clicks.size()>2)offer(clicks.front());
    QList<Shape> curves;
    for(auto it=cache.cbegin();it!=cache.cend();++it){
        if(it.key()==active||!it->box.adjusted(-r,-r,r,r).contains(raw))continue;
        const auto& s=*doc.shapes.constFind(it.key());
        if(!doc.layers.value(s.layer).visible)continue;
        for(const auto& member:doc.expand(s))for(const auto& part:primitives(member)){
            if(part.kind==Kind::Spline){offer(part.at(0));offer(part.at(1));offer(part.at(.5));continue;}
            for(const auto q:part.grips())offer(q);
            if(curves.size()<64){
                for(const auto& prev:curves)for(auto hit:intersections(prev,part))offer(hit);
                curves<<part;
            }
        }
    }
    return p;
}
QList<Shape> DxfEditor::Impl::draft(QList<QPointF> pts)const{
    if(pts.size()<2||length(pts[0]-pts[1])<1.e-8)return {};
    const auto a=pts.front(),b=pts[1];
    Shape s{Kind::Line,{a,b}};
    switch(tool){
    case Tool::Rectangle:
        if(std::abs(a.x()-b.x())<1.e-8||std::abs(a.y()-b.y())<1.e-8)return {};
        s.kind=Kind::Polyline;s.closed=true;s.points={a,{b.x(),a.y()},b,{a.x(),b.y()}};break;
    case Tool::Circle:s.kind=Kind::Circle;s.points={a};s.radius=length(b-a);break;
    case Tool::Arc:if(pts.size()>2){auto arc=through(a,b,pts[2]);if(!arc)return {};s=*arc;}break;
    case Tool::Spline:s.kind=Kind::Spline;s.degree=std::min(3,int(pts.size()-1));s.points=pts;break;
    case Tool::Polyline:s.kind=Kind::Polyline;s.closed=pts.size()>3&&length(a-pts.back())<1.e-8;
        if(s.closed)pts.removeLast();s.points=pts;break;
    case Tool::Dimension:if(pts.size()>2){
        s.kind=Kind::Dimension;s.points=pts;
        s.style={prefs.dxf_text_size,prefs.dxf_arrow_size,prefs.dxf_arrow,prefs.dxf_precision};
    }break;
    default:break;
    }
    s.layer=tool==Tool::Dimension&&doc.layers.contains("DIM")?"DIM":doc.current;
    s.color=colors->currentData().toInt();
    if(s.kind==Kind::Polyline&&!doc.modern)return primitives(s);
    return {s};
}
Items DxfEditor::Impl::transformed(QPointF p,bool preview)const{
    Items out;
    if(dragging&&active>=0){
        if(auto item=doc.shapes.value(active).stretch(grip,p))out.insert(active,*item);
        return out;
    }
    if(tool<Tool::Move||tool>Tool::Array||selected.empty())return out;
    if(clicks.isEmpty()&&tool!=Tool::Scale)return out;
    const auto a=clicks.value(0),d=p-a;
    if(tool!=Tool::Scale&&length(d)<1.e-9)return {};
    const int nx=tool==Tool::Array?columns->value():1,ny=tool==Tool::Array?rows->value():1;
    if(qint64(nx)*ny*selected.size()>100000)return {};
    int next=doc.next;
    for(int y=0;y<ny;++y)for(int x=0;x<nx;++x){
        QTransform map;
        if(tool==Tool::Scale){map.translate(p.x(),p.y());map.scale(factor->value(),factor->value());map.translate(-p.x(),-p.y());}
        else if(tool==Tool::Mirror)map=reflected(a,p);
        else if(tool==Tool::Array){
            if(!x&&!y)continue;
            if((nx>1&&std::abs(d.x())<1.e-9)||(ny>1&&std::abs(d.y())<1.e-9))return {};
            map.translate(x*d.x(),y*d.y());
        }else map.translate(d.x(),d.y());
        for(int id:selected){
            if(preview&&out.size()>=1000)return out;
            const auto& s=*doc.shapes.constFind(id);
            if(tool==Tool::Mirror&&s.kind==Kind::Text)return {};
            out.insert(tool==Tool::Scale||tool==Tool::Move?id:next++,s.moved(map));
        }
    }
    return out;
}
void DxfEditor::Impl::cut(QPointF p){
    const int id=pick(p);if(id<0)return;
    const auto s=doc.shapes.value(id);
    const auto parts=primitives(s);
    QList<Shape> edges;
    auto bounds=cache[id].box.adjusted(-1.e-6,-1.e-6,1.e-6,1.e-6);
    for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)
        if(it.key()!=id&&it->kind!=Kind::Dimension&&doc.layers.value(it->layer).visible&&
           bounds.intersects(cache[it.key()].box.adjusted(-1.e-7,-1.e-7,1.e-7,1.e-7)))
            for(const auto& member:doc.expand(*it))edges.append(primitives(member));
    for(int i=0;i<parts.size();++i){
        QPainterPathStroker stroke;stroke.setWidth(12/zoom);
        if(!stroke.createStroke(parts[i].outline(zoom)).contains(p))continue;
        for(int j=0;j<parts.size();++j)if(i!=j)edges.append(parts[j]);
        const auto result=trim(parts[i],p,edges);
        if(!result){status->setText(tr("Pick a line, arc or circle with intersections."));return;}
        Items out;
        for(int j=0;j<parts.size();++j)if(i!=j)out.insert(doc.next++,parts[j]);
        for(const auto& part:*result)out.insert(out.contains(id)?doc.next++:id,part);
        commit(out,{id},false);return;
    }
}
void DxfEditor::Impl::point(QPointF p){
    if(tool==Tool::Select)return;
    if(tool==Tool::Trim){cut(p);return;}
    if(tool>=Tool::Move&&tool<=Tool::Array){
        if(selected.empty()){
            int id=pick(p);if(id>=0){selected.insert(id);hint();update();}return;
        }
        if(tool!=Tool::Scale&&clicks.empty()){clicks<<p;hint();return;}
        auto out=transformed(p,false);
        if(out.isEmpty()){status->setText(tr("Check the selection, spacing and number of copies."));return;}
        doc.next=std::max(doc.next,out.lastKey()+1);
        commit(out);choose(Tool::Select);return;
    }
    if(!doc.layers.value(doc.current).visible||doc.layers.value(doc.current).locked){
        status->setText(tr("Unlock and show the layer first."));return;
    }
    if(!doc.modern&&(tool==Tool::Spline||tool==Tool::Dimension)){
        status->setText(tr("This command needs a modern DXF file."));return;
    }
    if(tool==Tool::Insert){
        if(blocks->currentText().isEmpty())return;
        Shape s{Kind::Block,{p}};s.name=blocks->currentText();s.radius=s.span=1;s.layer=doc.current;
        commit({{doc.next++,s}},{},false);return;
    }
    if(!clicks.isEmpty()&&length(p-clicks.back())<1.e-8)return;
    clicks<<p;hint();
    if(tool==Tool::Polyline||tool==Tool::Spline){
        if(tool==Tool::Polyline&&clicks.size()>3&&length(p-clicks.front())<1.e-8)finish();
    }else if(clicks.size()==((tool==Tool::Arc||tool==Tool::Dimension)?3:2))finish();
    update();
}
void DxfEditor::Impl::finish(){
    Items items;
    if(tool==Tool::Select||tool==Tool::Trim||tool>=Tool::Move||clicks.size()<2||
        ((tool==Tool::Arc||tool==Tool::Dimension)&&clicks.size()!=3)){choose(Tool::Select);return;}
    for(const auto& item:draft(clicks)){
        if(!enabled(item)){status->setText(tr("Unlock and show the layer first."));clicks.clear();return;}
        items.insert(doc.next++,item);
    }
    if(items.empty()){clicks.removeLast();status->setText(tr("Choose a different point."));return;}
    commit(items,{},false);clicks.clear();snapped=false;hint();update();
}
void DxfEditor::Impl::mousePressEvent(QMouseEvent* e){
    setFocus();
    if(e->button()==Qt::MiddleButton){panning=true;panPoint=press=e->position();return;}
    if(e->button()==Qt::RightButton){choose(Tool::Select);return;}
    if(e->button()!=Qt::LeftButton)return;
    cursor=locate(world(e->position()));
    if(tool!=Tool::Select){point(cursor);return;}
    for(int id:selected){
        auto handles=doc.shapes.value(id).grips();
        for(int j=0;j<handles.size();++j)if(length(screen(handles[j])-e->position())<7){
            active=id;grip=j;dragging=true;dragBase=cursor=handles[j];return;
        }
    }
    int id=pick(cursor);
    const bool multi=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier);
    if(!multi)selected.clear();
    if(id>=0){
        if(multi&&selected.contains(id))selected.remove(id);else selected.insert(id);
    }else {press=cursor;box=true;}
    update();
}
void DxfEditor::Impl::mouseMoveEvent(QMouseEvent* e){
    if(panning){center+=world(panPoint)-world(e->position());panPoint=e->position();update();return;}
    cursor=locate(world(e->position()));
    coordinates->setText(QString("X %1    Y %2  %3").arg(cursor.x(),0,'f',3).arg(cursor.y(),0,'f',3)
        .arg(doc.units==4?"mm":doc.units==1?"in":""));
    update();
}
void DxfEditor::Impl::mouseReleaseEvent(QMouseEvent* e){
    if(e->button()==Qt::MiddleButton){
        if(panning&&length(press-e->position())<3)finish();
        panning=false;return;
    }
    if(e->button()!=Qt::LeftButton)return;
    cursor=locate(world(e->position()));
    if(dragging){
        if(length(cursor-dragBase)>1.e-9)commit(transformed(cursor,false));
        cancel();
    }
    if(box){
        QRectF bounds=QRectF(press,cursor).normalized();
        if(std::max(bounds.width(),bounds.height())*zoom>3){
            for(auto it=cache.cbegin();it!=cache.cend();++it){
                if(!enabled(*doc.shapes.constFind(it.key())))continue;
                auto b=it->box.adjusted(-1.e-8,-1.e-8,1.e-8,1.e-8);
                if(press.x()<cursor.x()?bounds.contains(b):(bounds.contains(b)||it->path.intersects(bounds)))
                    selected.insert(it.key());
            }
        }
        box=false;
    }
    update();
}
void DxfEditor::Impl::wheelEvent(QWheelEvent* e){
    const auto before=world(e->position());
    zoom=std::clamp(zoom*std::pow(1.2,e->angleDelta().y()/120.),1.e-6,1.e5);
    center+=before-world(e->position());resample();e->accept();
}
void DxfEditor::Impl::keyPressEvent(QKeyEvent* e){
    if(e->matches(QKeySequence::Undo))tab.undo();
    else if(e->matches(QKeySequence::Redo))tab.redo();
    else if(e->matches(QKeySequence::SelectAll)){
        choose(Tool::Select);for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)if(enabled(*it))selected.insert(it.key());
        update();
    }else if(e->key()==Qt::Key_Delete)erase();
    else if(e->key()==Qt::Key_Escape){selected.clear();choose(Tool::Select);}
    else if(e->key()==Qt::Key_Return||e->key()==Qt::Key_Enter)finish();
    else QWidget::keyPressEvent(e);
}
void DxfEditor::Impl::paintEvent(QPaintEvent*){
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if(dark){
        QLinearGradient bg(0,0,0,height());bg.setColorAt(0,QColor("#394656"));bg.setColorAt(1,QColor("#191f26"));
        painter.fillRect(rect(),bg);
    }else painter.fillRect(rect(),QColor("#f8fafc"));
    if(grid->isChecked()){
        const double step=std::pow(10.,std::ceil(std::log10(12/zoom)))*zoom;
        auto origin=screen({});
        painter.setPen(dark?QColor("#485562"):QColor("#dde4eb"));
        for(double x=std::fmod(origin.x(),step);x<width();x+=step)painter.drawLine(QPointF(x,0),QPointF(x,height()));
        for(double y=std::fmod(origin.y(),step);y<height();y+=step)painter.drawLine(QPointF(0,y),QPointF(width(),y));
    }
    const auto zero=screen({});
    painter.setPen(QPen(QColor("#de7651"),1.5));painter.drawLine(zero,zero+QPointF(24,0));
    painter.setPen(QPen(QColor("#67ce70"),1.5));painter.drawLine(zero,zero-QPointF(0,24));
    painter.setTransform(transform());
    const auto bounds=QRectF(world({0.,0.}),world({double(width()),double(height())})).normalized();
    for(auto it=cache.cbegin();it!=cache.cend();++it){
        if(!it->box.adjusted(-1/zoom,-1/zoom,1/zoom,1/zoom).intersects(bounds))continue;
        const auto& s=*doc.shapes.constFind(it.key());
        if(!doc.layers.value(s.layer).visible)continue;
        draw(painter,*it,selected.contains(it.key())?QColor("#00c9fa"):color(s));
    }
    const auto ghost=[&](const Shape& s){draw(painter,render(s),QColor("#00bfe8"),true);};
    if(tool>=Tool::Line&&tool<=Tool::Dimension&&!clicks.isEmpty()){
        auto pts=clicks;if(length(cursor-pts.back())>1e-8)pts<<cursor;
        for(const auto& item:draft(pts))ghost(item);
    }
    if(tool==Tool::Insert&&blocks->currentIndex()>=0){
        Shape block{Kind::Block,{cursor}};block.name=blocks->currentText();block.radius=block.span=1;ghost(block);
    }
    for(const auto& item:transformed(cursor,true))ghost(item);
    painter.resetTransform();
    if(box){
        painter.setPen(QPen(QColor("#00cafa"),1,Qt::DashLine));painter.setBrush(QColor(0,200,243,25));
        painter.drawRect(QRectF(screen(press),screen(cursor)).normalized());painter.setBrush(Qt::NoBrush);
    }
    for(int id:selected){
        const auto& s=*doc.shapes.constFind(id);
        const auto points=s.grips();
        painter.setPen(QPen(dark?Qt::white:Qt::black,1));
        for(auto p:points)painter.fillRect(QRectF(screen(p)-QPointF(4,4),QSizeF(8,8)),QColor("#00c8ff"));
        painter.setBrush(QColor("#f5b940"));painter.drawEllipse(screen(points.front()),5,5);painter.setBrush(Qt::NoBrush);
    }
    if(snapped){painter.setPen(QPen(QColor("#53d745"),2));painter.drawRect(QRectF(screen(cursor)-QPointF(6,6),QSizeF(12,12)));}
    if(!warning.isEmpty()){
        painter.setPen(dark?QColor("#ffdb88"):QColor("#984100"));
        painter.drawText(rect().adjusted(12,8,-12,-8),Qt::AlignTop|Qt::TextWordWrap,warning);
    }
}
DxfEditor::DxfEditor(const ApplicationSettings& settings,QWidget* parent)
    : QWidget(parent),d(std::make_unique<Impl>(*this,settings)){
    setObjectName("dxfEditor");setFocusProxy(d.get());
}
DxfEditor::~DxfEditor(){changed={};}
bool DxfEditor::load(const QString& target,bool create){
    auto src=create?QDir(d->prefs.resolved_paths.value("Templates")).absoluteFilePath(d->prefs.dxf_template):target;
    QFile input(src);
    if(!input.open(QIODevice::ReadOnly)||input.size()>256*1024*1024)return false;
    const auto data=input.readAll();
    if(input.error()!=QFile::NoError||!d->doc.read(data))return false;
    d->file=QFileInfo(target).absoluteFilePath();d->unsaved=create;
    if(!create)d->saved=digest(data);
    if(d->doc.unhandled)d->warning=tr("%1 unsupported records are hidden and will be preserved.").arg(d->doc.unhandled);
    d->refresh();d->updateLayer();QTimer::singleShot(0,d.get(),[this]{fit();});
    return true;
}
bool DxfEditor::save(bool as){
    QString path=d->file;
    if(as){
        path=save_file(window(),tr("Save DXF as"),path,tr("DXF (*.dxf)"),"dxf",d->prefs.translations);
        if(path.isEmpty())return false;
        if(!path.endsWith(".dxf",Qt::CaseInsensitive))path+=".dxf";
    }
    const auto fail=[&](const QString& msg){QMessageBox::warning(window(),tr("Save DXF as"),msg);return false;};
    if(allowed&&!allowed(path))return fail(tr("The target is read-only or open in another tab."));
    if(QFileInfo(path)==QFileInfo(d->file)){
        if(!dirty()&&!as)return true;
        QFile previous(path);
        if(previous.exists()&&(d->unsaved||!previous.open(QIODevice::ReadOnly)||digest(previous.readAll())!=d->saved))
            return fail(tr("The DXF on disk has changed. Save it under a different name."));
    }
    try{
        const auto bytes=d->doc.write();
        Drawing verify;
        if(!verify.read(bytes)||verify.shapes.size()!=d->doc.shapes.size()||verify.unhandled>d->doc.unhandled)
            return fail(tr("DXF validation failed. The original file is unchanged."));
        QSaveFile out(path);
        if(!out.open(QIODevice::WriteOnly)||out.write(bytes)!=bytes.size()||!out.commit())return fail(out.errorString());
        d->file=QFileInfo(path).absoluteFilePath();d->saved=digest(bytes);d->unsaved=false;
        d->stack.setClean();d->notify();
        return true;
    }catch(const std::exception&){return fail(tr("DXF validation failed. The original file is unchanged."));}
}
bool DxfEditor::confirmClose(){
    if(!dirty())return true;
    auto answer=QMessageBox::question(window(),tr("Neuložené změny"),tr("Save changes to %1?").arg(QFileInfo(file()).fileName()),
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel);
    return answer==QMessageBox::Discard||(answer==QMessageBox::Save&&save());
}
QString DxfEditor::file()const{return d->file;}
bool DxfEditor::dirty()const{return d->unsaved||!d->stack.isClean();}
void DxfEditor::undo(){d->choose(Tool::Select);d->stack.undo();}
void DxfEditor::redo(){d->choose(Tool::Select);d->stack.redo();}
bool DxfEditor::canUndo()const{return d->stack.canUndo();}
bool DxfEditor::canRedo()const{return d->stack.canRedo();}
void DxfEditor::fit(){d->fit();}
}
