#include "editor.hpp"
#include "drawing.hpp"
#include "properties.hpp"
#include "template_blocks.hpp"
#include <QPointer>
#include <QDateTime>
#include <zima/sketcher/sketch.hpp>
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
enum class Tool {Select,Line,Polyline,Rectangle,Circle,Arc,Spline,Dimension,Trim,Offset,Move,Copy,Mirror,Scale,Rotate,Array,Insert,Text,Frame,Title};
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
    bool unsaved{};
    QMap<int,Rendered> cache;
    QSet<int> selected;
    Tool tool=Tool::Select;
    QMap<Tool,QToolButton*> actions;
    QToolButton *layers{},*ortho{},*snap{};
    QComboBox *colors{},*blocks{};
    QLabel *status{},*coordinates{};
    QLineEdit *entry{},*blockName{};
    QSpinBox *columns{},*rows{};
    QDoubleSpinBox *factor{},*offsetDistance{};
    int offsetId=-1;
    double cachedDistance{};
    std::optional<Shape> offsetCopy;
    QWidget *arrayPanel{},*blockPanel{};
    QPointF center{},cursor{},panPoint{},press{},dragBase{};
    QList<QPointF> clicks;
    bool panning{},box{},snapped{},dragging{};
    int active=-1,grip=-1;
    double zoom=3.;
    QString warning;
    QComboBox *styles{},*format{},*language{};
    QWidget *paperPanel{},*titlePanel{},*textPanel{};
    QDoubleSpinBox *paperScale{},*letterSize{},*textAngle{};
    QLineEdit* word{};
    QMap<QString,QLineEdit*> fields;
    QMap<QString,TemplateBlock> templateCache;
    Drawing templateDrawing;
    Block prepared;
    Rendered preview;
    QPointer<QDialog> pending;
    double rotation{};
    enum class SnapMark {Point,Middle,Normal,Tangent};
    SnapMark mark=SnapMark::Point;
    explicit Impl(DxfEditor& parent,const ApplicationSettings& settings):QWidget(&parent),tab(parent),prefs(settings){
        setObjectName("dxfCanvas");setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(200,120);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        buildUi();
        stack.setUndoLimit(200);
        connect(&stack,&QUndoStack::indexChanged,this,[this]{offsetId=-1;notify();});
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
        return ink(s.color==256?l.color:s.color,true,s.rgb>=0?s.rgb:(s.color==256?l.rgb:-1));
    }
    Rendered render(const Shape& s,const Drawing* source=nullptr)const{
        Rendered item;
        for(const auto& part:(source?*source:doc).expand(s)){
            if(!doc.layers.value(part.layer).visible)continue;
            if(part.kind==Kind::Text)item.texts<<part;
            else if(part.kind==Kind::Triangle)item.filled.addPath(part.outline(zoom));
            else item.path.addPath(part.outline(zoom));
        }
        item.box=item.path.boundingRect();
        for(const auto& t:item.texts){
            const auto half=t.radius*std::max(1.5,t.name.size()*(t.textX==1?.6:1.2));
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
            const auto ink=QFontMetricsF(f).tightBoundingRect(text.name);
            const double x=text.textX==1?-ink.center().x():text.textX==2?-ink.right():-ink.left();
            const double y=text.textY==2?-ink.center().y():text.textY==3?-ink.top():text.textY==1?-ink.bottom():0.;
            painter.drawText(QPointF(x,y),text.name);
            painter.restore();
        }
    }
    void showDialog(QDialog* dialog){
        pending=dialog;
        connect(this,&QObject::destroyed,dialog,&QDialog::close);
        connect(dialog,&QDialog::finished,this,[this]{pending=nullptr;rotation=0;choose(Tool::Select);});
        dialog->show();
    }
    void selectStyle(const QString& name){
        styles->clear();styles->addItems(doc.styles.keys());styles->setCurrentText(name);
    }
    void dimensions(int id=-1){
        if(pending){pending->raise();return;}
        const bool create=id<0;
        if(create&&!doc.canAddStyle()){status->setText(tr("This command needs a modern DXF file."));return;}
        const auto shape=doc.shapes.value(id);
        const auto s=create?doc.styles.value(styles->currentText()):shape.style;
        double measured=0;
        if(!create){
            const auto [a,b]=dimensionLine(shape);measured=length(a-b);
        }
        auto accept=[this,create,id,shape](Style style){
            if(create){
                const auto old=styles->currentText();
                auto* edit=new Edit;
                edit->apply=[this,style,old](bool forward){
                    if(forward)doc.styles.insert(style.name,style);else doc.styles.remove(style.name);
                    selectStyle(forward?style.name:old);
                };
                stack.push(edit);
            }else if(doc.shapes.value(id)==shape&&enabled(shape)){
                Shape changed=shape;changed.style=style;
                commit({{id,changed}});
            }
            return true;
        };
        showDialog(new DimensionDialog(window(),s,doc.styles,create,measured,accept));
    }
    void rotate(QPointF pivot){
        clicks={pivot};
        const auto before=selected;
        const auto revision=stack.index();
        showDialog(new RotateDialog(window(),[this](double a){rotation=a;update();},
            [this,before,revision](double a){
                if(tool!=Tool::Rotate||before!=selected||revision!=stack.index()||std::fmod(a,360.)==0)return;
                rotation=a;commit(transformed(cursor,false));
            }));
    }
    Shape textAt(QPointF p)const{
        Shape s{Kind::Text,{p}};
        s.name=word->text().trimmed();s.radius=letterSize->value();s.start=textAngle->value();
        s.layer=doc.current;s.color=colors->currentData().toInt();s.textX=0;s.textY=1;
        return s;
    }
    void templatePreview(){
        if(tool!=Tool::Title&&tool!=Tool::Frame)return;
        const bool title=tool==Tool::Title;
        const auto dir=QDir(prefs.resolved_paths.value("Formats"));
        const auto path=dir.absoluteFilePath(title?"ZE-TITLE-BLOCK.tblz":"ZE-DRAWING-FRAME.frmz");
        const auto variant=title?"ze-title-block-variant-"+language->currentText().toUpper():
            "ze-frame-variant-"+format->currentText();
        const auto info=QFileInfo(path);
        const auto key=path+variant+QString::number(info.size())+"@"+QString::number(info.lastModified().toMSecsSinceEpoch());
        try{
            if(!templateCache.contains(key))
                templateCache.insert(key,convertTemplate(path,variant,title));
            QMap<QString,QString> values;
            for(auto it=fields.cbegin();it!=fields.cend();++it)values.insert(it.key(),it.value()->text());
            values["&sheet.format"]=format->currentText();
            prepared=templateCache.value(key).filled(values);
            templateDrawing.blocks["preview"]=prepared;
            Shape block{Kind::Block,{{0,0}}};
            block.name="preview";block.radius=block.span=blockScale();
            preview=render(block,&templateDrawing);
            hint();
        }catch(const std::exception& e){
            qWarning("DXF template conversion failed: %s",e.what());
            prepared={};preview={};status->setText(tr("Cannot convert template %1.").arg(info.fileName()));
        }
        update();
    }
    double blockScale()const{return paperScale->value()/(doc.units==1?25.4:doc.units==5?10.:doc.units==6?1000.:1.);}
    void placeTemplate(QPointF p){
        if(prepared.members.empty())return;
        if(!doc.canInsertBlock()||!doc.canAddLayer){status->setText(tr("This command needs a modern DXF file."));return;}
        const bool title=tool==Tool::Title;
        QString layer=title?"TITLE":"FRAME";
        for(auto it=doc.layers.cbegin();it!=doc.layers.cend();++it)
            if(!it.key().compare(layer,Qt::CaseInsensitive)){layer=it.key();break;}
        const bool addLayer=!doc.layers.contains(layer);
        Shape s{Kind::Block,{p}};s.layer=layer;s.radius=s.span=blockScale();
        if(!enabled(s)){status->setText(tr("Unlock and show the layer first."));return;}
        const auto base=title?"ZE-TITLE-"+language->currentText().toUpper():"ZE-FRAME-"+format->currentText();
        auto name=base;
        for(int i=2;doc.blocks.keys().contains(name,Qt::CaseInsensitive);++i){
            if(doc.blocks.contains(name)&&doc.blocks.value(name).base==prepared.base&&
               doc.blocks.value(name).members==prepared.members)break;
            name=base+"-"+QString::number(i);
        }
        s.name=name;
        const bool addBlock=!doc.blocks.contains(name);
        const int id=doc.next++;
        auto* e=new Edit;
        e->apply=[this,id,s,block=prepared,addLayer,addBlock](bool forward){
            if(forward){
                if(addLayer)doc.layers[s.layer]=Layer{7};
                if(addBlock)doc.blocks[s.name]=block;
                doc.shapes[id]=s;cache[id]=render(s);
            }else{
                doc.shapes.remove(id);cache.remove(id);
                if(addBlock)doc.blocks.remove(s.name);
                if(addLayer)doc.layers.remove(s.layer);
            }
            selected.clear();updateLayer();update();
        };
        stack.push(e);
        choose(Tool::Select);
    }
    void buildUi();
    void layerMenu();
    void updateLayer(){
        layers->setText(doc.current);
        const auto l=doc.layers.value(doc.current);
        layers->setIcon(chip(ink(l.color,true,l.rgb)));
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
        if(pending)pending->reject();
        cancel();
        tool=next;
        if(next>=Tool::Line&&next<=Tool::Trim)selected.clear();
        for(auto it=actions.cbegin();it!=actions.cend();++it)it.value()->setChecked(it.key()==tool);
        if(tool==Tool::Offset&&(selected.size()!=1||!canOffset(doc.shapes.value(*selected.cbegin()))))selected.clear();
        setCursor(Qt::ArrowCursor);
        offsetDistance->setVisible(tool==Tool::Offset);
        arrayPanel->setVisible(tool==Tool::Array);
        factor->setVisible(tool==Tool::Scale);
        blockPanel->setVisible(tool==Tool::Insert);
        textPanel->setVisible(tool==Tool::Text);
        paperPanel->setVisible(tool==Tool::Frame||tool==Tool::Title);
        titlePanel->setVisible(tool==Tool::Title);
        hint();setFocus();
        if(tool==Tool::Text){word->setFocus();word->selectAll();}
        if(tool==Tool::Frame||tool==Tool::Title)templatePreview();
    }
    void hint(){
        QString msg;
        switch(tool){
        case Tool::Text:msg=tr("Enter text and pick its insertion point.");break;
        case Tool::Frame:case Tool::Title:msg=tr("Pick the lower right paper corner.");break;
        case Tool::Rotate:msg=selected.empty()?tr("Select geometry first."):tr("Pick the rotation center.");break;
        case Tool::Select:msg=tr("Select geometry. Drag a grip to edit. Delete removes the selection.");break;
        case Tool::Circle:msg=clicks.empty()?tr("Pick the center."):tr("Pick the radius.");break;
        case Tool::Spline:case Tool::Polyline:msg=tr("Pick points. Enter or middle click finishes.");break;
        case Tool::Arc:msg=tr("Pick the start, a point on the arc and the end.");break;
        case Tool::Dimension:msg=tr("Pick two points, then place the dimension.");break;
        case Tool::Offset:
            msg=selected.isEmpty()?tr("Set the distance and pick a line, circle, arc or straight polyline."):
                tr("Click on the side for the offset copy.");
            break;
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
    void mouseDoubleClickEvent(QMouseEvent* e) override{
        if(tool==Tool::Select&&e->button()==Qt::LeftButton){
            const int id=pick(world(e->position()));
            if(id>=0&&doc.shapes.value(id).kind==Kind::Dimension){cancel();dimensions(id);return;}
        }
        QWidget::mouseDoubleClickEvent(e);
    }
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
    const std::optional<Shape>& offsetAt(QPointF side){
        const int id=*selected.cbegin();
        const auto& s=*doc.shapes.constFind(id);
        const double distance=offsetDistance->value()*offsetSide(s,side);
        if(id!=offsetId||distance!=cachedDistance){
            offsetId=id;cachedDistance=distance;
            offsetCopy=offsetShape(s,distance);
        }
        return offsetCopy;
    }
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
    for(int i=1;i<=9;++i)colors->addItem(chip(ink(i,true)),QString::number(i),i);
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
    auto* styleLabel=new QLabel(tr("Dimension style"));bar->addWidget(styleLabel);
    styles=new QComboBox;styles->setObjectName("dxfStyles");styles->setMinimumWidth(110);
    styles->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    bar->addWidget(styles);
    auto* addStyle=new QToolButton;addStyle->setText("+");addStyle->setObjectName("dxfAddStyle");
    addStyle->setToolTip(tr("New dimension style"));bar->addWidget(addStyle);
    connect(addStyle,&QToolButton::clicked,this,[this]{dimensions();});
    connect(styles,&QComboBox::currentIndexChanged,this,[this]{update();});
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
    add(Tool::Offset,"Offset","sketch-offset",tr("Odsazení"));
    offsetDistance=new QDoubleSpinBox;offsetDistance->setObjectName("dxfOffsetDistance");
    offsetDistance->setDecimals(6);offsetDistance->setRange(.000001,1.e8);
    offsetDistance->setValue(1.);offsetDistance->setSingleStep(.5);
    offsetDistance->setToolTip(tr("Vzdálenost"));offsetDistance->setAccessibleName(tr("Vzdálenost"));
    commands->addWidget(offsetDistance);
    connect(offsetDistance,&QDoubleSpinBox::valueChanged,this,[this]{hint();update();});
    add(Tool::Move,"Move","file-move",tr("Move"));
    add(Tool::Copy,"Copy","file-copy",tr("Copy"));
    add(Tool::Mirror,"Mirror","sketch-mirror",tr("Zrcadlit"));
    add(Tool::Rotate,"Rotate","rotation-counterclockwise",tr("Otočit"));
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
    add(Tool::Dimension,"Dimension","drawing-dimension",tr("Univerzální kóta"));
    add(Tool::Text,"Text","sketch-text",tr("Text"));
    textPanel=new QWidget;
    auto* textLayout=new QVBoxLayout(textPanel);textLayout->setContentsMargins(0,0,0,0);
    word=new QLineEdit;word->setPlaceholderText(tr("Text"));word->setMaxLength(240);
    word->setObjectName("dxfTextValue");textLayout->addWidget(word);
    letterSize=new QDoubleSpinBox;letterSize->setObjectName("dxfTextHeight");
    letterSize->setRange(.001,100000);letterSize->setDecimals(4);letterSize->setValue(prefs.dxf_text_size);
    letterSize->setPrefix(tr("Text height")+"  ");textLayout->addWidget(letterSize);
    textAngle=new QDoubleSpinBox;textAngle->setObjectName("dxfTextAngle");
    textAngle->setRange(-360.,360.);textAngle->setSuffix("°");textAngle->setPrefix(tr("Úhel")+"  ");
    textLayout->addWidget(textAngle);
    connect(word,&QLineEdit::textChanged,this,[this]{update();});
    for(auto* field:{letterSize,textAngle})connect(field,&QDoubleSpinBox::valueChanged,this,[this]{update();});
    commands->addWidget(textPanel);
    add(Tool::Frame,"Frame","drawing-format",tr("Drawing frame"));
    add(Tool::Title,"Title","title-block",tr("Title block"));
    paperPanel=new QWidget;
    auto* paper=new QVBoxLayout(paperPanel);paper->setContentsMargins(0,0,0,0);
    format=new QComboBox;format->setObjectName("dxfFormat");format->addItems({"A4","A3","A2","A1","A0"});
    paper->addWidget(format);
    paperScale=new QDoubleSpinBox;paperScale->setObjectName("dxfPaperScale");
    paperScale->setDecimals(5);paperScale->setRange(.00001,1.e6);paperScale->setValue(1.);
    paperScale->setPrefix(tr("Scale")+"  × ");paper->addWidget(paperScale);
    titlePanel=new QWidget;auto* inputs=new QVBoxLayout(titlePanel);inputs->setContentsMargins(0,0,0,0);
    language=new QComboBox;language->setObjectName("dxfTitleLanguage");
    language->addItems({"CS","EN","DE","FR","RU","PL","IT"});
    language->setCurrentText(prefs.language.toUpper());inputs->addWidget(language);
    const auto field=[&](QString token,QString title){
        auto* edit=new QLineEdit;edit->setPlaceholderText(title);edit->setToolTip(title);
        edit->setAccessibleName(title);edit->setMaxLength(240);edit->setObjectName("dxfField"+token.mid(1));
        inputs->addWidget(edit);fields.insert(token,edit);
        connect(edit,&QLineEdit::textChanged,this,[this]{templatePreview();});
    };
    field("&nazev",tr("Název"));field("&document.file_stem.&verze",tr("Drawing number"));
    field("&sheet.scale",tr("Scale"));field("&kreslil",tr("Drawn by"));field("&datum",tr("Date"));
    field("&schvalil",tr("Approved by"));field("&material",tr("Material"));field("&polotovar",tr("Stock"));
    field("&hmotnost",tr("Mass"));field("&mnozstvi",tr("Quantity"));
    fields["&sheet.scale"]->setText("1:1");
    for(auto* selector:{format,language})connect(selector,&QComboBox::currentIndexChanged,this,[this]{templatePreview();});
    connect(paperScale,&QDoubleSpinBox::valueChanged,this,[this]{templatePreview();});
    paper->addWidget(titlePanel);commands->addWidget(paperPanel);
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
        for(int i=1;i<=9;++i)aci->addItem(chip(ink(i,true)),QString::number(i),i);
        if(it->color>9||it->rgb>=0)aci->addItem(chip(ink(it->color,true,it->rgb)),QString::number(it->color),it->color);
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
    snapped=false;
    const auto anchor=dragging?dragBase:clicks.value(clicks.size()-1);
    // The rectangle's second pick is a diagonal, not an edge direction.
    const bool orthogonal=ortho->isChecked()&&(dragging||!clicks.empty())&&
        tool!=Tool::Dimension&&tool!=Tool::Rectangle&&tool!=Tool::Circle;
    const bool horizontal=std::abs(p.x()-anchor.x())>std::abs(p.y()-anchor.y());
    if(orthogonal){if(horizontal)p.setY(anchor.y());else p.setX(anchor.x());}
    mark=SnapMark::Point;
    if((tool==Tool::Dimension&&clicks.size()==2)||!snap->isChecked()||(tool==Tool::Select&&!dragging)||tool==Tool::Trim||tool==Tool::Offset)return p;
    const auto aim=p;
    const double r=10/zoom;double best=r;
    auto offer=[&](QPointF q,SnapMark kind=SnapMark::Point){
        if(orthogonal&&std::abs(horizontal?q.y()-anchor.y():q.x()-anchor.x())>1e-8)return;
        const double distance=length(aim-q);
        if(distance<best){best=distance;p=q;snapped=true;mark=kind;}
    };
    // Ortho can bring the cross-section of a sloping segment under the
    // constrained cursor. Prefer exact discrete targets over this fallback.
    double edgeDistance=r;
    QPointF edgePoint;
    const auto offerSegment=[&](QPointF a,QPointF b){
        const auto d=b-a;
        const double square=QPointF::dotProduct(d,d);
        if(square<1.e-16)return;
        if(!orthogonal&&!clicks.empty()&&(tool==Tool::Line||tool==Tool::Polyline||tool==Tool::Circle)){
            const double foot=QPointF::dotProduct(anchor-a,d)/square;
            const auto q=a+d*foot;
            if(foot>=0&&foot<=1&&length(q-anchor)>1.e-8)
                offer(q,tool==Tool::Circle?SnapMark::Tangent:SnapMark::Normal);
        }
        double t=QPointF::dotProduct(aim-a,d)/square;
        if(orthogonal){
            const double transverse=horizontal?d.y():d.x();
            const double delta=horizontal?aim.y()-a.y():aim.x()-a.x();
            if(std::abs(transverse)>1.e-12)t=delta/transverse;
            else if(std::abs(delta)>1.e-8)return;
        }
        if(t<0||t>1)return;
        const auto q=a+d*t;
        const auto distance=length(aim-q);
        if(distance<edgeDistance){edgeDistance=distance;edgePoint=q;}
    };
    offer({});
    if(snapped)return p;
    if(clicks.size()>2)offer(clicks.front());
    QList<Shape> curves;
    for(auto it=cache.cbegin();it!=cache.cend();++it){
        if(it.key()==active||!it->box.adjusted(-r,-r,r,r).contains(aim))continue;
        const auto& s=*doc.shapes.constFind(it.key());
        if(!doc.layers.value(s.layer).visible)continue;
        if(s.kind==Kind::Block)offer(s.points[0]);
        for(const auto& member:doc.expand(s))for(const auto& part:primitives(member)){
            if(!doc.layers.value(part.layer).visible)continue;
            if(part.kind==Kind::Line)offerSegment(part.points[0],part.points[1]);
            if(part.kind==Kind::Spline){
                const auto bounds=QPolygonF(part.points).boundingRect().adjusted(-r,-r,r,r);
                if(bounds.contains(aim)){offer(part.at(0));offer(part.at(1));offer(part.at(.5));}
                continue;
            }
            if(part.kind==Kind::Line){
                offer(part.points[0]);offer(part.points[1]);offer(part.at(.5),SnapMark::Middle);
            }else for(const auto q:part.grips())offer(q);
            if((part.kind==Kind::Line||part.kind==Kind::Circle||part.kind==Kind::Arc)&&curves.size()<64){
                for(const auto& prev:curves)for(auto hit:intersections(prev,part))offer(hit);
                curves<<part;
            }
        }
    }
    if(!snapped&&edgeDistance<r){p=edgePoint;snapped=true;}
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
        const auto axis=sketcher::classify_linear_dimension({a.x(),a.y()},{b.x(),b.y()},{pts[2].x(),pts[2].y()});
        if(axis==sketcher::DimensionKind::DistanceX)s.dimensionAngle=0.;
        if(axis==sketcher::DimensionKind::DistanceY)s.dimensionAngle=90.;
        s.style=doc.styles.value(styles->currentText());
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
    if(tool!=Tool::Rotate&&tool!=Tool::Scale&&length(d)<1.e-9)return {};
    const int nx=tool==Tool::Array?columns->value():1,ny=tool==Tool::Array?rows->value():1;
    if(qint64(nx)*ny*selected.size()>100000)return {};
    int next=doc.next;
    for(int y=0;y<ny;++y)for(int x=0;x<nx;++x){
        QTransform map;
        if(tool==Tool::Scale){map.translate(p.x(),p.y());map.scale(factor->value(),factor->value());map.translate(-p.x(),-p.y());}
        else if(tool==Tool::Rotate){map.translate(a.x(),a.y());map.rotate(rotation);map.translate(-a.x(),-a.y());}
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
            out.insert(tool==Tool::Rotate||tool==Tool::Scale||tool==Tool::Move?id:next++,s.moved(map));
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
    if(pending||tool==Tool::Select)return;
    if(tool==Tool::Trim){cut(p);return;}
    if(tool==Tool::Offset){
        if(selected.size()>1)selected.clear();
        if(selected.isEmpty()){
            const int id=pick(p);
            if(id>=0&&canOffset(*doc.shapes.constFind(id)))selected.insert(id);
            hint();update();return;
        }
        const auto& copy=offsetAt(p);
        if(!copy){status->setText(tr("No valid offset here. Change the distance or pick another side."));return;}
        commit({{doc.next++,*copy}},{},false);
        hint();return;
    }
    if(tool>=Tool::Move&&tool<=Tool::Array){
        if(selected.empty()){
            int id=pick(p);if(id>=0){selected.insert(id);hint();update();}return;
        }
        if(tool==Tool::Rotate){if(!pending)rotate(p);return;}
        if(tool!=Tool::Scale&&clicks.empty()){clicks<<p;hint();return;}
        auto out=transformed(p,false);
        if(out.isEmpty()){status->setText(tr("Check the selection, spacing and number of copies."));return;}
        doc.next=std::max(doc.next,out.lastKey()+1);
        commit(out);choose(Tool::Select);return;
    }
    if(tool==Tool::Title||tool==Tool::Frame){placeTemplate(p);return;}
    if(!doc.layers.value(doc.current).visible||doc.layers.value(doc.current).locked){
        status->setText(tr("Unlock and show the layer first."));return;
    }
    if(!doc.modern&&(tool==Tool::Spline||tool==Tool::Dimension)){
        status->setText(tr("This command needs a modern DXF file."));return;
    }
    if(tool==Tool::Text){
        auto s=textAt(p);
        if(!s.name.isEmpty())commit({{doc.next++,s}},{},false);
        else word->setFocus();
        return;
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
    if(pending)return;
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
    if(pending){pending->raise();return;}
    cursor=locate(world(e->position()));
    if(tool==Tool::Rotate&&(selected.empty()||(e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier)))){
        const auto id=pick(world(e->position()));
        if(id>=0){if(selected.contains(id))selected.remove(id);else selected.insert(id);}
        else {press=world(e->position());box=true;}
        hint();update();return;
    }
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
    painter.fillRect(rect(),Qt::black);
    const auto zero=screen({});
    if(rect().adjusted(-70,-70,70,70).contains(zero.toPoint())){
        painter.save();
        painter.translate(zero);
        QFont axisFont=font();axisFont.setBold(true);axisFont.setPixelSize(13);painter.setFont(axisFont);
        const auto axis=[&](QPointF u,QColor color,QString label){
            const auto v=QPointF(-u.y(),u.x());
            painter.setPen(QPen(color,1.8,Qt::SolidLine,Qt::RoundCap));
            painter.drawLine(5*u,40*u);
            painter.setBrush(color);painter.setPen(Qt::NoPen);
            painter.drawPolygon(QPolygonF{48*u,37*u+3.8*v,37*u-3.8*v});
            painter.setPen(color);
            painter.drawText(QRectF(59*u-QPointF(9,9),QSizeF(18,18)),Qt::AlignCenter,label);
        };
        axis({1,0},QColor("#ff6654"),"X");
        axis({0,-1},QColor("#68df88"),"Y");
        painter.setBrush(Qt::black);painter.setPen(QPen(QColor("#cddbe7"),1.5));
        painter.drawEllipse(QPointF{},5.,5.);
        painter.setPen(Qt::NoPen);painter.setBrush(Qt::white);painter.drawEllipse(QPointF{},1.7,1.7);
        painter.restore();
    }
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
    if(tool==Tool::Text&&!word->text().isEmpty())ghost(textAt(cursor));
    if(tool==Tool::Frame||tool==Tool::Title){
        painter.save();painter.translate(cursor);draw(painter,preview,QColor("#00bfe8"));painter.restore();
    }
    if(tool==Tool::Insert&&blocks->currentIndex()>=0){
        Shape block{Kind::Block,{cursor}};block.name=blocks->currentText();block.radius=block.span=1;ghost(block);
    }
    if(tool==Tool::Offset&&selected.size()==1)
        if(const auto& copy=offsetAt(cursor))ghost(*copy);
    for(const auto& item:transformed(cursor,true))ghost(item);
    painter.resetTransform();
    if(box){
        painter.setPen(QPen(QColor("#00cafa"),1,Qt::DashLine));painter.setBrush(QColor(0,200,243,25));
        painter.drawRect(QRectF(screen(press),screen(cursor)).normalized());painter.setBrush(Qt::NoBrush);
    }
    for(int id:selected){
        const auto& s=*doc.shapes.constFind(id);
        const auto points=s.grips();
        painter.setPen(QPen(Qt::white,1));
        for(int i=1;i<points.size();++i)
            painter.fillRect(QRectF(screen(points[i])-QPointF(4,4),QSizeF(8,8)),QColor("#53d745"));
        painter.setBrush(QColor("#53d745"));
        const auto mid=screen(points.front());
        if(s.kind==Kind::Line)painter.drawPolygon(QPolygonF{mid+QPointF(0,-6),mid+QPointF(-6,5),mid+QPointF(6,5)});
        else painter.drawEllipse(mid,5,5);
        painter.setBrush(Qt::NoBrush);
    }
    if(snapped){
        painter.save();painter.translate(screen(cursor));painter.setPen(QPen(QColor("#53d745"),2));
        if(mark==SnapMark::Middle)painter.drawPolygon(QPolygonF{{0,-7},{-7,6},{7,6}});
        else if(mark==SnapMark::Normal)painter.drawPolyline(QPolygonF{{-6,-7},{-6,6},{7,6}});
        else if(mark==SnapMark::Tangent){painter.drawEllipse(QPointF(),6,6);painter.drawLine(-8,-6,8,-6);}
        else painter.drawRect(QRectF(-6,-6,12,12));
        painter.restore();
    }
    if(!warning.isEmpty()){
        painter.setPen(QColor("#ffdb88"));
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
    d->offsetDistance->setSuffix(d->doc.units==4?" mm":d->doc.units==1?" in":"");
    if(!d->doc.styles.contains("Standard")||(create&&!d->doc.styles.value("Standard").annotation))
        d->doc.styles["Standard"]={d->prefs.dxf_text_size,d->prefs.dxf_arrow_size,d->prefs.dxf_arrow,d->prefs.dxf_precision};
    d->selectStyle("Standard");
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
