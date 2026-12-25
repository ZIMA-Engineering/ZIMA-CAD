#include "editor.hpp"
#include "../../common/interaction_colors.hpp"
#include "attribute_dialog.hpp"
#include "block_dialog.hpp"
#include "mechanical_dialog.hpp"
#include <QButtonGroup>
#include "command_line.hpp"
#include "drawing.hpp"
#include "copy_buffer.hpp"
#include "properties.hpp"
#include "settings_dialog.hpp"
#include "template_blocks.hpp"
#include <limits>
#include <utility>
#include <QPointer>
#include <QtMath>
#include <QDateTime>
#include <zima/sketcher/sketch.hpp>
#include "../application_settings.hpp"
#include "../application_mode_selector.hpp"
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
#include <QTableView>
#include <QStandardItemModel>
#include <QPdfWriter>
#include <QPageSize>
#include <QPageLayout>
#include <QToolButton>
#include <QUndoStack>
#include <QWidgetAction>
#include <algorithm>
#include <cmath>

#include "../equation_curve_dialog.hpp"

namespace zima::app {
using namespace dxf;
namespace {
enum class Tool {Select,Point,Arrow,Line,Polyline,Rectangle,Circle,Arc,ThreePointArc,Ellipse,EllipticalArc,Spline,Interpolation,Dimension,Split,Trim,Offset,Move,Copy,Mirror,Scale,Rotate,Array,Insert,Text,Frame,Title,Balloon,Hatch,Explode,Align,Extend,Fillet,Chamfer,Measure,Delete,Gear,Sprocket,Keyway,StraightSpline,Section,Equation};
using Items=QMap<int,Shape>;
struct Edit final:QUndoCommand{
    std::function<void(bool)> apply;
    void redo() override{apply(true);}
    void undo() override{apply(false);}
};
struct Rendered {
    struct Strokes {QString layer;int color,rgb;QPainterPath path,filled;};
    QList<Strokes> runs;
    QPainterPath path;
    QList<Shape> texts;
    bool positionText{};
    QPainterPath filled;
    QRectF box;
};
QByteArray digest(const QByteArray& data){return QCryptographicHash::hash(data,QCryptographicHash::Sha256);}
}

class DxfEditor::Impl final : public QWidget {
public:
    DxfEditor& tab;
    ApplicationSettings prefs;
    Drawing doc;
    QUndoStack stack;
    QString file;
    QString dwgSource;
    QByteArray saved;
    bool unsaved{};
    QMap<int,Rendered> cache;
    QList<Rendered> pictureCache;
    // The backing store contains only committed strokes and the sheet.
    // Contacts, selections, previews and exports always use the source shapes.
    struct Background {
        QPixmap pixels;
        QPointF origin;
        QSize viewport;
        QRectF sheet;
        QFont font;
        double zoom{};
        bool axes{};
    } background,panAlternate;
    QSet<int> selected;
    // Only an explicit right click collects hits. A preview never changes selection.
    QList<int> candidates;
    QPointF cycleAt;
    int candidateIndex{};
    void endCycle(){
        if(candidates.isEmpty())return;
        candidates.clear();updateLayerButton();hint();update();
    }
    void leaveEvent(QEvent* e)override{
        endCycle();
        if(action.hover>=0||snapped||dimHover){
            action.hover=-1;snapped=false;dimHover.reset();update();
        }
        QWidget::leaveEvent(e);
    }
    void resizeEvent(QResizeEvent* e)override{endCycle();QWidget::resizeEvent(e);}
    Tool tool=Tool::Select;
    QMap<Tool,QToolButton*> actions;
    QToolButton *layers{},*ortho{},*snap{};
    QComboBox *colors{};
    QLabel *status{},*coordinates{};
    CommandLine *entry{};
    QPointer<CommandDialog> options;
    int editingId=-1;
    QPointF selectionPoint;
    QString measuredEntity;
    struct DimensionPick {
        int owner,segment;
        Shape curve;
    };
    std::optional<DimensionPick> dimFirst,dimSecond,dimHover;
    QPointer<DimensionDialog> dimensionEntry;
    std::array<std::optional<QPointF>,3> dimensionPoints;
    std::array<bool,2> intersectionPick{};
    std::optional<QPointF> retainedSecond;
    std::optional<Shape> dragArc;
    // DXF radial dimensions store the centre and the arrow tip, but no source ID.
    // Resolve a unique arc once at press time. An ambiguous dimension stays free.
    std::optional<Shape> radiusGuide(const Shape& dim)const{
        const auto center=dim.points[0],tip=dim.points[1];
        const double r=length(tip-center),tolerance=std::max(1.e-8,1.e-10*r);
        std::optional<Shape> guide;
        for(const auto& item:std::as_const(doc.shapes)){
            if(item.kind!=Kind::Arc&&(item.kind!=Kind::Polyline||item.bulges.isEmpty()))continue;
            for(const auto& arc:primitives(item)){
                if(arc.kind!=Kind::Arc||std::abs(arc.radius-r)>tolerance||length(arc.points[0]-center)>tolerance)continue;
                const auto atTip=radialDimension(arc,tip);
                if(!atTip||length(atTip->points[1]-tip)>tolerance)continue;
                if(guide)return {};
                guide=arc;
            }
        }
        return guide;
    }
    std::optional<DimensionPick> dimensionSupport(QPointF p)const{
        if(!doc.modern||placingDimension()||(!clicks.empty()&&!dimFirst)||
           (snapped&&mark==SnapMark::Intersection&&!dimFirst))return {};
        const int id=pick(p);
        if(id<0)return {};
        const auto parts=primitives(*doc.shapes.constFind(id));
        double best=6./zoom;
        std::optional<DimensionPick> found;
        for(int i=0;i<parts.size();++i){
            const auto& s=parts[i];
            QPointF nearest;
            if(s.kind==Kind::Line){
                const auto a=s.points[0],b=s.points[1],d=b-a;
                if(length(d)<1.e-8)continue;
                // Keep endpoint dimensions accessible inside the small point target.
                if(std::min(length(p-a),length(p-b))*zoom<3.)return {};
                nearest=a+d*std::clamp(QPointF::dotProduct(p-a,d)/QPointF::dotProduct(d,d),0.,1.);
            }else if(clicks.empty()&&(s.kind==Kind::Circle||s.kind==Kind::Arc)){
                const auto radial=radialDimension(s,p);
                if(!radial)continue;
                nearest=radial->points[1];
            }else continue;
            const double distance=length(p-nearest);
            if(distance<best){best=distance;found=DimensionPick{id,i,s};}
        }
        return found;
    }
    struct StartContact { Shape curve; QPointF hint; };
    std::optional<StartContact> startContact;
    std::optional<QPointF> tangentStart;
    unsigned draftFlips{};
    bool rounding()const{return tool==Tool::Fillet||tool==Tool::Chamfer;}
    bool radial()const{
        return dimFirst&&(dimFirst->curve.kind==Kind::Circle||dimFirst->curve.kind==Kind::Arc);
    }
    bool placingDimension()const{
        return tool==Tool::Dimension&&(clicks.size()==2||(clicks.size()==1&&radial()));
    }
    void resetPicks(){
        clicks.clear();dimFirst.reset();dimSecond.reset();dimHover.reset();draftFlips=0;snapped=false;
        measuredEntity.clear();startContact.reset();tangentStart.reset();
        retainedSecond.reset();intersectionPick={};
        if(dimensionEntry&&!pending)syncDimension();
    }
    int offsetId=-1;
    double cachedDistance{};
    std::optional<Shape> offsetCopy;
    BlockChoice inserting;
    Rendered blockPreview;
    QPointF center{},cursor{},panPoint{},press{},dragBase{};
    QList<QPointF> clicks;
    bool panning{},box{},snapped{},dragging{};
    int active=-1,grip=-1;
    double zoom=3.;
    QString warning;
    QComboBox *styles{},*format{},*language{},*sheetScale{},*patterns{};
    QToolButton* showFormat{};
    double paperFactor=1.;
    QString paperRatio="1:1";
    QWidget *paperPanel{},*titlePanel{};
    QDoubleSpinBox* paperScale{};
    double defaultText=2.5,defaultAngle{},hatchSpacing=3.;
    QString hatchLine="BYLAYER",lastText;
    QList<HatchStyle> hatches;
    TextFace defaultFace;
    int defaultX=0,defaultY=1;
    QMap<QString,QLineEdit*> fields;
    QString preparedFormat;
    Drawing templateDrawing;
    TemplateBlock prepared;
    QMap<QString,QString> templateValues;
    Rendered preview;
    QPointer<QDialog> pending;
    enum class SnapMark {Point,Middle,Normal,Tangent,Intersection};
    SnapMark mark=SnapMark::Point;
    QList<Shape> snapCurves;
    QList<QPointF> snapCrossings;
    explicit Impl(DxfEditor& parent,const ApplicationSettings& settings):QWidget(&parent),tab(parent),prefs(settings){
        setAttribute(Qt::WA_OpaquePaintEvent);
        setObjectName("dxfCanvas");setMouseTracking(true);setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(200,120);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        buildUi();
        stack.setUndoLimit(200);
        connect(&stack,&QUndoStack::indexChanged,this,[this]{background={};panAlternate={};endCycle();offsetId=-1;notify();});
        connect(&stack,&QUndoStack::cleanChanged,this,[this]{notify();});
        const auto key=[&](QKeySequence k,auto fn){
            auto* s=new QShortcut(k,&tab);s->setContext(Qt::WidgetWithChildrenShortcut);
            connect(s,&QShortcut::activated,this,fn);
        };
        key(QKeySequence::Copy,[this]{copyOrPaste(false);});
        key(QKeySequence::Paste,[this]{copyOrPaste(true);});
        key(QKeySequence(Qt::Key_F8),[this]{ortho->toggle();});
        key(QKeySequence(Qt::Key_F9),[this]{snap->toggle();});
    }
    ~Impl() override {
        stack.disconnect(this);
        // Subwindows are owned by the main window. Finish them while their
        // drawing and selection still exist, without re-entering choose().
        if(auto* dialog=dimensionEntry.data();dialog&&!pending){
            dimensionEntry=nullptr;
            dialog->disconnect(this);
            dialog->reject();
        }
        if(auto* command=options.data()){
            options=nullptr;
            command->reject();
        }
        if(pending){
            pending->disconnect(this);
            pending->reject();
        }
    }
    void notify(){if(tab.changed)tab.changed();}
    QPointF screen(QPointF p)const{return QPointF(width()*.5,height()*.5)+QPointF(p.x()-center.x(),center.y()-p.y())*zoom;}
    QPointF world(QPointF p)const{auto d=(p-QPointF(width()*.5,height()*.5))/zoom;return center+QPointF(d.x(),-d.y());}
    QTransform transform()const{return {zoom,0,0,-zoom,screen({}).x(),screen({}).y()};}
    bool enabled(const Shape& s)const{
        auto layer=doc.layers.value(s.layer);return layer.visible&&!layer.locked;
    }
    QColor color(const auto& s)const{
        const auto l=doc.layers.value(s.layer);
        return ink(s.color==256?l.color:s.color,true,s.rgb>=0?s.rgb:(s.color==256?l.rgb:-1));
    }
    Rendered render(const Shape& s,const Drawing* source=nullptr,double outputZoom=0.)const{
        Rendered item;
        item.positionText=FontLibrary::positionText(s);
        for(const auto& part:(source?*source:doc).expand(s)){
            if(!(source?source->layers:doc.layers).value(part.layer).visible)continue;
            if(part.kind==Kind::Text)item.texts<<part;
            else {
                if(part.kind==Kind::Spline)item.box|=QPolygonF(part.points).boundingRect();
                const auto path=part.outline(outputZoom>0.?outputZoom:zoom);
                const bool fill=part.kind==Kind::Triangle||part.kind==Kind::Point;
                (fill?item.filled:item.path).addPath(path);
                if(s.kind==Kind::Block){
                    auto& runs=item.runs;
                    if(runs.empty()||runs.last().layer!=part.layer||runs.last().color!=part.color||runs.last().rgb!=part.rgb)
                        runs.append(Rendered::Strokes{part.layer,part.color,part.rgb});
                    (fill?runs.last().filled:runs.last().path).addPath(path);
                }
            }
        }
        item.box|=item.path.boundingRect()|item.filled.boundingRect();
        for(const auto& t:item.texts){
            const auto half=t.radius*std::max(1.5,t.name.size()*(t.textX==1?.6:1.2));
            item.box|=QRectF(t.points[0]-QPointF(half,half),QSizeF(2*half,2*half));
        }
        return item;
    }
    void refresh(){
        endCycle();
        background={};panAlternate={};cache.clear();
        pictureCache.clear();
        for(const auto& picture:std::as_const(doc.dimensionPictures))pictureCache.append(render(picture));
        for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)cache.insert(it.key(),render(it.value()));
        update();
    }
    double modelUnits(double mm)const{
        const double unit=millimetresPerUnit(doc.units);
        return unit>0.?mm/unit:mm;
    }
    double sheetScaleFactor()const{return modelUnits(paperFactor);}
    QRectF sheetRect()const{
        drawing::DrawingSheet sheet;
        sheet.format=static_cast<drawing::SheetFormat>(format->currentIndex());
        const double w=sheet.width_mm()*sheetScaleFactor(),h=sheet.height_mm()*sheetScaleFactor();
        return {-w,0,w,h};
    }
    void fit(){
        QRectF box;
        if(showFormat->isChecked())box=sheetRect();
        auto shape=doc.shapes.cbegin();
        for(auto it=cache.cbegin();it!=cache.cend();++it,++shape){
            Q_ASSERT(shape!=doc.shapes.cend()&&shape.key()==it.key());
            if(doc.layers.value(shape->layer).visible)box|=it->box.adjusted(-.01,-.01,.01,.01);
        }
        for(int i=0;i<pictureCache.size();++i)
            if(doc.layers.value(doc.dimensionPictures.at(i).layer).visible)
                box|=pictureCache.at(i).box.adjusted(-.01,-.01,.01,.01);
        const bool blank=box.isNull();
        if(blank)box=QRectF(-25,-20,300,200);
        center=box.center();
        zoom=std::clamp(.85*std::min(width()/box.width(),height()/box.height()),1.e-6,1.e5);
        resample();
    }
    void resample(){
        endCycle();
        for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)
            if(it->kind==Kind::Spline||it->kind==Kind::Block||it->kind==Kind::Point)cache[it.key()]=render(*it);
        update();
    }
    void draw(QPainter& painter,const Rendered& item,QColor c,bool previewStroke=false,const Shape* original=nullptr,double printScale=0.){
        // Keep cosmetic pens in the editor. Lineweight is a DXF output setting.
        const auto stroke=[&](const auto& geometry,QColor inkColor,const QString& layer){
            const auto type=original&&original->kind==Kind::Hatch&&original->hatchLine!="BYLAYER"?
                original->hatchLine:doc.layers.value(layer).lineType;
            const auto style=previewStroke?Qt::SolidLine:type.startsWith("DASHED")||type.startsWith("HIDDEN")?Qt::DashLine:
                type.startsWith("CENTER")?Qt::DashDotLine:Qt::SolidLine;
            double width=0.;
            if(printScale>0.){
                const int weight=doc.layers.value(layer).weight;
                width=(weight<0?.25:weight*.01)*printScale;
                inkColor=Qt::black;
            }
            QPen pen(inkColor,width,style);
            if(previewStroke){
                pen.setCosmetic(true);pen.setWidthF(interaction::curve_wire_width);
                pen.setCapStyle(Qt::RoundCap);pen.setJoinStyle(Qt::RoundJoin);
            }else if(original){
                const bool hatch=original->kind==Kind::Hatch;
                auto pattern=doc.dashPatterns.value(type);
                double factor=doc.lineScale;
                if(hatch){
                    factor=original->radius;
                    if(style==Qt::DashLine)pattern={2.,1.};
                    else if(style==Qt::DashDotLine)pattern={4.,1.,.5,1.};
                }
                if(!pattern.empty()){
                    // Qt dash lengths are multiples of pen width. The view uses
                    // cosmetic pens, PDF uses model units and a real lineweight.
                    const auto unit=width>0.?width:1./std::max(1.e-9,std::abs(painter.transform().m11()));
                    for(auto& dash:pattern)dash=std::clamp(dash*factor/unit,.05,1.e7);
                    pen.setDashPattern(pattern);
                }
            }
            painter.setPen(pen);
            painter.drawPath(geometry.path);
            if(!geometry.filled.isEmpty())painter.fillPath(geometry.filled,inkColor);
        };
        if(original&&!item.runs.empty()){
            for(const auto& run:item.runs)stroke(run,color(run),run.layer);
        }else stroke(item,c,original?original->layer:QString{});
        for(const auto& text:item.texts){
            painter.save();painter.setPen(printScale>0.?QColor(Qt::black):original?color(text):c);painter.translate(text.points[0]);painter.rotate(text.start);
            QFont f=FontLibrary::font(text.face,font());
            if(item.positionText)f=FontLibrary::positionFont(f);
            else f.setPixelSize(100);
            painter.setFont(f);
            const QFontMetricsF metrics(f);
            const auto em=text.face.style.isEmpty()?80.:std::max(1.,metrics.capHeight());
            painter.scale(text.radius/em,-text.radius/em);
            const auto ink=metrics.tightBoundingRect(text.name);
            const double x=text.textX==1?-ink.center().x():text.textX==2?-ink.right():-ink.left();
            const double y=text.textY==2?-ink.center().y():text.textY==3?-ink.top():text.textY==1?-ink.bottom():0.;
            painter.drawText(QPointF(x,y),text.name);
            painter.restore();
        }
    }
    void showDialog(QDialog* dialog){
        pending=dialog;
        connect(this,&QObject::destroyed,dialog,&QDialog::close);
        connect(dialog,&QDialog::finished,this,[this]{pending=nullptr;choose(Tool::Select);});
        dialog->show();
    }
    void selectStyle(const QString& name){
        auto* model=static_cast<QStandardItemModel*>(styles->model());
        model->clear();
        model->setHorizontalHeaderLabels({tr("Dimension style"),tr("Display scale"),tr("Unit scale")});
        const auto ratio=[](double n){return n>=1.?QString::number(n,'g',8)+":1":"1:"+QString::number(1./n,'g',8);};
        for(const auto& key:dimensionStyleNames(doc.styles)){
            const auto& item=*doc.styles.constFind(key);
            model->appendRow({new QStandardItem(key),new QStandardItem(ratio(item.scale*paperFactor)),new QStandardItem(ratio(item.valueScale))});
        }
        auto* view=static_cast<QTableView*>(styles->view());
        view->resizeColumnsToContents();
        view->setMinimumWidth(view->horizontalHeader()->length()+30);
        styles->setCurrentText(name);
    }
    static QString pointLabel(QPointF p){
        return QString("X %1   Y %2").arg(p.x(),0,'g',10).arg(p.y(),0,'g',10);
    }
    static QString dimensionType(DimKind kind){
        if(kind==DimKind::Angular)return tr("Úhlová");
        if(kind==DimKind::Radius)return tr("Poloměr");
        if(kind==DimKind::Diameter)return tr("Průměr");
        return tr("Lineární");
    }
    void syncDimension(){
        if(!dimensionEntry||pending)return;
        const bool round=radial(),angular=dimFirst&&dimSecond&&!round;
        const auto kind=round?(dimFirst->curve.kind==Kind::Circle?DimKind::Diameter:DimKind::Radius):
            angular?DimKind::Angular:DimKind::Linear;
        const int active=placingDimension()?2:int(clicks.size());
        dimensionPoints={};
        std::array<QString,3> labels;
        for(int i=0;i<2;++i){
            if(i<clicks.size())dimensionPoints[i]=clicks[i];
            else if(i==1&&retainedSecond)dimensionPoints[i]=retainedSecond;
            if(!dimensionPoints[i])continue;
            const auto& pick=i==0?dimFirst:dimSecond;
            if(pick&&(round||angular||(i==0&&clicks.size()==1)||retainedSecond)){
                const auto name=pick->curve.kind==Kind::Circle?tr("Kružnice"):pick->curve.kind==Kind::Arc?tr("Oblouk"):tr("Úsečka");
                labels[i]=name+"  #"+QString::number(pick->owner);
            }else labels[i]=(intersectionPick[i]?tr("Průsečík (I)")+"  ":QString{})+pointLabel(*dimensionPoints[i]);
        }
        dimensionEntry->inputs(placingDimension()?dimensionType(kind):tr("Automaticky"),labels,active,angular,round);
        if(placingDimension()){
            if(round)dimensionEntry->measuredValue(dimFirst->curve.radius*(kind==DimKind::Diameter?2.:1.),false);
            else if(!angular)dimensionEntry->measuredValue(length(clicks[1]-clicks[0]),false);
            else dimensionEntry->clearMeasurement();
        }else dimensionEntry->clearMeasurement();
    }
    void startDimension(){
        auto* d=new DimensionDialog(window(),doc.styles.value(styles->currentText()),doc.styles,
            false,0.,[](Style){return true;},false,false,true);
        dimensionEntry=d;
        d->arm=[this](int row){
            if(row==2&&placingDimension()){setFocus();return;}
            if(row>clicks.size()&&!(row==1&&retainedSecond))return;
            if(row==0){
                if(clicks.size()==2)retainedSecond=clicks[1];
                dimFirst.reset();intersectionPick[0]=false;clicks.clear();
            }else if(row==1){
                dimSecond.reset();retainedSecond.reset();intersectionPick[1]=false;
                if(clicks.size()==2)clicks.removeLast();
            }
            draftFlips=0;dimHover.reset();syncDimension();hint();setFocus();update();
        };
        d->inspect=[this]{update();};
        connect(d,&QDialog::finished,this,[this,d]{
            if(dimensionEntry!=d)return;
            dimensionEntry=nullptr;choose(Tool::Select);
        });
        connect(styles,&QComboBox::activated,d,[this,d]{d->selectStyle(styles->currentText());});
        syncDimension();d->show();
    }
    void dimensions(int id){
        const auto shape=doc.shapes.value(id);
        auto accept=[this,id,shape](Style style){
            if(doc.shapes.value(id)==shape&&enabled(shape)){
                Shape changed=shape;changed.style=style;
                commit({{id,changed}});
            }
            return true;
        };
        const bool angular=shape.dimensionKind==DimKind::Angular;
        auto* d=new DimensionDialog(window(),shape.style,doc.styles,false,dimensionValue(shape),accept,false,angular);
        dimensionEntry=d;
        // DXF stores witness coordinates, not persistent references to entities.
        dimensionPoints={shape.points[0],shape.points[1],shape.points.size()>2?shape.points[2]:shape.grips()[1]};
        d->inputs(dimensionType(shape.dimensionKind),
            {pointLabel(*dimensionPoints[0]),pointLabel(*dimensionPoints[1]),pointLabel(*dimensionPoints[2])},-1,angular,false);
        d->inspect=[this]{update();};
        connect(d,&QDialog::finished,this,[this]{dimensionEntry=nullptr;update();});
        showDialog(d);
    }
    FileSettings settings()const{
        DrawingDefaults d;
        d.lineScale=doc.lineScale/paperFactor;
        d.ratio=paperRatio;d.style=styles->currentText();d.paper=format->currentIndex();
        d.show=showFormat->isChecked();d.pattern=patterns->currentIndex();d.spacing=hatchSpacing;
        d.hatches=hatches;d.face=defaultFace;d.textX=defaultX;d.textY=defaultY;
        d.hatchLine=hatchLine;d.text=defaultText;d.angle=defaultAngle;
        return {d,doc.layers,doc.current,doc.styles};
    }
    void applyDefaults(const DrawingDefaults& d){
        const QSignalBlocker a(format),b(showFormat),c(paperScale),e(sheetScale);
        paperRatio=d.ratio;paperFactor=ratioFactor(d.ratio);doc.lineScale=d.lineScale*paperFactor;
        sheetScale->setEditText(paperRatio);paperScale->setValue(paperFactor);
        fields["&sheet.scale"]->setText(paperRatio);
        format->setCurrentIndex(d.paper);showFormat->setChecked(d.show);
        selectStyle(doc.styles.contains(d.style)?d.style:"Standard");
        defaultFace=d.face;defaultX=d.textX;defaultY=d.textY;
        const QSignalBlocker block(patterns);
        hatches=d.hatches;
        while(patterns->count()>builtInHatches)patterns->removeItem(builtInHatches);
        for(const auto& style:hatches)patterns->addItem(style.name);
        patterns->setCurrentIndex(d.pattern);hatchSpacing=d.spacing;hatchLine=d.hatchLine;
        defaultText=d.text;defaultAngle=d.angle;
    }
    void configure(){
        if(pending){pending->raise();return;}
        choose(Tool::Select);
        auto before=settings();
        auto save=[this,before](const FileSettings& after){
            if(before==after)return;
            const auto prior=doc.defaults;
            const auto savedDefaults=before.defaults!=after.defaults&&doc.canStoreDefaults()?std::optional(after.defaults):prior;
            auto* edit=new Edit;
            edit->apply=[this,before,after,prior,savedDefaults](bool forward){
                const auto& state=forward?after:before;
                const auto& d=state.defaults;
                const bool refit=d.show!=showFormat->isChecked()||
                    (d.show&&(paperRatio!=d.ratio||format->currentIndex()!=d.paper));
                bool redraw=false;
                for(auto it=state.layers.cbegin();it!=state.layers.cend();++it)
                    if(doc.layers.value(it.key()).visible!=it->visible){redraw=true;break;}
                doc.layers=state.layers;doc.current=state.current;doc.styles=state.styles;
                doc.defaults=forward?savedDefaults:prior;
                selected.clear();applyDefaults(d);updateLayerButton();
                if(redraw)refresh();
                if(refit)fit();else update();
            };
            stack.push(edit);
        };
        showDialog(new SettingsDialog(window(),doc,before,sheetScale,patterns,
            [this](const auto& key){return layerCaption(key);},save));
    }
    using Input=CommandDialog::Input;
    std::optional<Shape> hatchPreview;
    std::optional<QPointF> hatchPick;
    Block balloon(QPointF anchor,QPointF center,double scale,QString label)const{
        const drawing::DrawingBalloon defaults;
        if(label.isEmpty())label="-";
        const auto f=FontLibrary::positionFont(font());
        const auto width=QFontMetricsF(f).tightBoundingRect(label).width()*defaults.text_height/80.;
        const auto r=scale*.5*std::max(defaults.diameter,width+4.);
        const auto len=length(center-anchor);
        if(len<=r+1.e-8)return {};
        const auto u=(center-anchor)/len,v=QPointF(-u.y(),u.x());
        const auto arrow=std::min(len-r,2.5*scale);
        const auto tip=anchor-center;
        Shape circle{Kind::Circle,{{}}};circle.radius=r;
        Shape text{Kind::Text,{{}}};text.name=label;text.attributeTag="ITEM";text.radius=scale*defaults.text_height;
        Shape leader{Kind::Line,{tip,-r*u}};
        Shape head{Kind::Triangle,{tip,tip+arrow*(u+.22*v),tip+arrow*(u-.22*v)}};
        return Block{{},{circle,leader,head,text}};
    }
    Block arrow(QPointF tip,QPointF end)const{
        const auto v=end-tip;
        if(length(v)<1.e-8)return {};
        auto style=doc.styles.value(styles->currentText());style.scale*=paperFactor;
        Block result;result.members.append(Shape{Kind::Line,{{},v}});
        result.members.append(arrowHead(style,{},v/length(v)));
        return result;
    }
    std::optional<Shape> arrowLine(const Shape& s)const{
        if(s.kind!=Kind::Block||!s.name.startsWith("ZC-ARROW-"))return {};
        const auto it=doc.blocks.constFind(s.name);
        if(it==doc.blocks.cend()||!it->complete||!it->base.isNull())return {};
        const auto& m=it->members;
        if(m.size()<2||m.size()>3||m.first().kind!=Kind::Line||!m.first().points[0].isNull()||
           (m[1].kind!=Kind::Triangle&&m[1].kind!=Kind::Line)||
           (m.size()==3&&(m[1].kind!=Kind::Line||m[2].kind!=Kind::Line)))return {};
        return m.first().moved(s.blockTransform({}));
    }
    Block editedArrow(const Shape& original,QPointF tip,QPointF end)const{
        auto placed=original;placed.points[0]=tip;
        const auto map=placed.blockTransform({});
        if(!map.isInvertible()||length(end-tip)<1.e-8)return {};
        auto block=doc.blocks.value(original.name);
        auto& line=block.members.first();
        const auto before=line.points[1],after=map.inverted().map(end);
        if(length(before)<1.e-10||length(after)<1.e-10)return {};
        line.points[1]=after;
        // Rotate the stored head in block space, preserving size and style
        // even if the current dimension style differs from the original.
        QTransform rotation;
        rotation.rotateRadians(std::atan2(after.y(),after.x())-std::atan2(before.y(),before.x()));
        for(int i=1;i<block.members.size();++i)block.members[i]=block.members[i].moved(rotation);
        return block;
    }
    std::optional<Shape> positionTip(const Shape& s)const{
        if(s.kind!=Kind::Block||!s.name.startsWith("ZC-POS-"))return {};
        const auto it=doc.blocks.constFind(s.name);
        if(it==doc.blocks.cend()||!it->complete||it->members.size()!=4)return {};
        const auto& m=it->members;
        if(m[0].kind!=Kind::Circle||m[1].kind!=Kind::Line||m[2].kind!=Kind::Triangle||
           m[3].kind!=Kind::Text||(!m[3].attributeTag.isEmpty()&&m[3].attributeTag!="ITEM"))return {};
        return m[1].moved(s.blockTransform(it->base));
    }
    QString positionText(const Shape& s)const{
        return s.attributes.value("ITEM",doc.blocks.value(s.name).members.last().name);
    }
    double positionScale(const Shape& s)const{
        return doc.blocks.value(s.name).members.last().radius/drawing::DrawingBalloon{}.text_height;
    }
    QList<QPointF> entityGrips(const Shape& s)const{
        if(auto line=arrowLine(s))return line->points;
        if(auto leader=positionTip(s))return {s.points.first(),leader->points.first()};
        return s.grips();
    }
    Shape positionPlacement(int id)const{
        auto s=doc.shapes.value(id);
        if(id>=0&&tool==Tool::Balloon&&options&&options->entityLayer){
            s.layer=options->entityLayer->currentData().toString();
            s.start=options->angle->value();
        }
        return s;
    }
    void insertAnnotation(QPointF center,const Block& block,const QString& base,int edit=-1){
        const auto original=doc.shapes.value(edit);
        Shape s{Kind::Block,{center}};s.layer=targetLayer();s.color=colors->currentData().toInt();s.radius=s.span=1.;
        if(edit>=0){s=positionPlacement(edit);s.points[0]=center;}
        setAttributes(s,block);
        s.name=base;
        for(int i=2;doc.blocks.keys().contains(s.name,Qt::CaseInsensitive);++i)s.name=base+"-"+QString::number(i);
        auto* e=new Edit;
        e->apply=[this,s,block,edit,original,id=edit<0?doc.next++:edit](bool forward){
            if(forward){doc.blocks.insert(s.name,block);doc.shapes.insert(id,s);cache.insert(id,render(s));}
            else {
                doc.blocks.remove(s.name);
                if(edit<0){doc.shapes.remove(id);cache.remove(id);}
                else{doc.shapes[id]=original;cache[id]=render(original);}
            }
            selected.clear();updateLayerButton();update();
        };
        stack.push(e);
    }
    Block editedBalloon(const Shape& original,QPointF tip,QPointF center,double scale,QString label)const{
        auto placed=original;placed.points[0]=center;
        const auto map=placed.blockTransform({});
        if(!map.isInvertible())return {};
        return balloon(map.inverted().map(tip),{},scale,label);
    }
    QString saveBalloon(int id,QPointF tip,QPointF center,double scale,QString label){
        if(label.isEmpty())label="-";
        const auto original=doc.shapes.value(id);
        const auto placement=positionPlacement(id);
        const auto key=label.toInt()>0?QString::number(label.toInt()):QStringLiteral("N");
        if(id>=0){
            const auto line=positionTip(original);
            if(!line||!enabled(original))return tr("Select geometry first.");
            if(!enabled(placement))return tr("Unlock and show the layer first.");
            if(tip==line->points[0]&&center==original.points[0]&&label==positionText(original)&&
               std::abs(scale-positionScale(original))<5.e-9&&std::abs(placement.start-original.start)<5.e-9){
                auto changed=original;changed.layer=placement.layer;commit({{id,changed}});return {};
            }
            if(tip==line->points[0]&&center==original.points[0]&&placement.start==original.start&&original.attributes.contains("ITEM")&&
               std::abs(scale-positionScale(original))<5.e-9&&label.size()<=positionText(original).size()){
                auto changed=placement;changed.attributes["ITEM"]=label;commit({{id,changed}});return {};
            }
        }
        const auto block=id<0?balloon(tip,center,scale,label):editedBalloon(placement,tip,center,scale,label);
        if(block.members.empty())return tr("Choose a different point.");
        insertAnnotation(center,block,"ZC-POS-"+key,id);
        return {};
    }
    int nearestEnd()const{
        if(selected.size()!=1)return 0;
        const auto& s=*doc.shapes.constFind(*selected.cbegin());
        return length(selectionPoint-s.points[0])<=length(selectionPoint-s.points[1])?0:2;
    }
    Shape aligned()const{
        return alignLine(*doc.shapes.constFind(*selected.cbegin()),
            options->direction->currentIndex()==1,options->anchor->currentIndex());
    }
    bool ellipseCommand()const{return tool==Tool::Ellipse||tool==Tool::EllipticalArc;}
    bool arcCommand()const{return tool==Tool::Arc||tool==Tool::ThreePointArc||ellipseCommand();}
    std::optional<Shape> arcDraft(bool preview)const{
        const auto& d=*options;
        const auto a=d.first,b=d.last;
        if(!a||!b||(!d.third&&!preview))return {};
        const auto c=d.third.value_or(cursor);
        if(ellipseCommand()){
            if(tool==Tool::Ellipse||(!d.from&&preview))return ellipseFromAxes(*a,*b,c);
            if(!d.from||(!d.to&&!preview))return {};
            return ellipseFromAxes(*a,*b,c,d.from,d.to.value_or(cursor),d.clockwise);
        }
        return tool==Tool::Arc?centeredArc(*a,*b,c,d.clockwise):through(*a,c,*b);
    }
    void updateArcInput(){
        auto& d=*options;
        if(tool==Tool::Arc&&d.first&&d.last&&d.third){
            const auto v=*d.third-*d.first;
            if(length(v)>1.e-8)d.third=*d.first+v*(length(*d.last-*d.first)/length(v));
        }
        d.active=!d.first?Input::Base:!d.last?Input::End:!d.third?Input::Third:
            tool==Tool::EllipticalArc&&!d.from?Input::From:tool==Tool::EllipticalArc&&!d.to?Input::To:Input::None;
    }
    bool nextVertex(Shape& shape,QPointF p)const{
        if(shape.closed||shape.points.empty()||length(p-shape.points.last())<1.e-8)return false;
        const bool close=shape.points.size()>2&&length(p-shape.points.first())<1.e-8;
        if(close)p=shape.points.first();
        const auto b=options->tangent?tangentBulge(shape,p):std::optional<double>{0.};
        if(!b)return false;
        shape.bulges<<*b;
        if(close)shape.closed=true;
        else shape.points<<p;
        return true;
    }
    void polylinePoint(QPointF p){
        auto& d=*options;
        if(d.chain.closed)return;
        if(d.active==Input::Base||!d.first){
            if(!d.chain.points.empty())d.chain.points.last()=p;
            d.first=p;
        }else{
            if(d.chain.points.empty())d.chain.points<<*d.first;
            if(!nextVertex(d.chain,p)){status->setText(tr("Choose a different point."));return;}
            d.first=d.chain.points.last();
        }
        d.last.reset();d.active=d.chain.closed?Input::None:Input::End;
        cursor=p;syncCommand();
    }
    void undoVertex(){
        auto& d=*options;
        if(d.last)d.last.reset();
        else if(!d.chain.bulges.empty()){
            d.chain.bulges.removeLast();
            if(d.chain.closed)d.chain.closed=false;
            else d.chain.points.removeLast();
            d.first=d.chain.points.last();
        }else{d.first.reset();d.chain.points.clear();}
        if(d.chain.points.size()<2)d.tangent=false;
        d.active=d.first?Input::End:Input::Base;syncCommand();
    }
    QString submitPath(){
        auto& d=*options;
        Shape shape;
        if(tool==Tool::Polyline){
            shape=d.chain;
            if(shape.points.empty()&&d.first)shape.points<<*d.first;
            if(d.last&&!nextVertex(shape,*d.last))return tr("Choose a different point.");
            if(shape.points.size()<2)return tr("Pick the next point.");
        }else{
            const auto arc=arcDraft(false);
            if(!arc)return tool!=Tool::ThreePointArc?tr("Choose a different point."):tr("An arc needs three distinct, non-collinear points.");
            shape=*arc;
        }
        if(editingId>=0){
            auto s=doc.shapes.value(editingId);
            if(!enabled(s))return tr("Unlock and show the layer first.");
            const auto g=s.grips();
            if(shape.kind==Kind::Arc&&(*d.first!=s.points.first()||*d.last!=s.at(0)||*d.third!=s.at(1)||d.clockwise)){
                s.points=shape.points;s.radius=shape.radius;s.start=shape.start;s.span=shape.span;
            }
            if(shape.kind==Kind::Ellipse&&(*d.first!=g[0]||*d.last!=g[1]||*d.third!=g[2]||
               (s.span<360.&&(*d.from!=g[3]||*d.to!=g[4]||d.clockwise)))){
                s.points=shape.points;s.radius=shape.radius;s.start=shape.start;s.span=shape.span;
            }
            s.layer=d.entityLayer->currentData().toString();
            commit({{editingId,s}});return {};
        }
        shape.layer=targetLayer();shape.color=colors->currentData().toInt();
        if(!enabled(shape))return tr("Unlock and show the layer first.");
        commit({{doc.next++,shape}},{},false);
        return {};
    }
    bool drawingCommand()const{return arcCommand()||tool==Tool::Polyline||tool==Tool::Point||tool==Tool::Arrow||tool==Tool::Text||tool==Tool::Balloon||tool==Tool::Hatch||tool==Tool::Line||tool==Tool::Circle||tool==Tool::Rectangle;}
    bool usesPointInputs()const{return drawingCommand()||tool==Tool::Measure;}
    bool circularArray()const{return tool==Tool::Array&&options&&options->circular();}
    bool rectangularArray()const{return tool==Tool::Array&&!circularArray();}
    bool singlePoint()const{return (circularArray()&&options->rotateCopies->isChecked())||tool==Tool::Point||tool==Tool::Text||tool==Tool::Hatch||tool==Tool::Rotate||tool==Tool::Scale||tool==Tool::Offset;}
    void syncCommand(){
        auto& d=*options;
        const auto a=d.first.value_or(QPointF{}),b=d.last.value_or(a);
        clicks.clear();if(d.first)clicks<<a;
        if((tool==Tool::Measure||arcCommand())&&d.first&&d.last)clicks<<b;
        auto format=[](const std::optional<QPointF>& p){
            return p?QString("%1 ; %2").arg(p->x(),0,'g',9).arg(p->y(),0,'g',9):QString{};
        };
        d.reference(Input::Selection,selected.empty()?QString{}:QString::number(selected.size()));
        d.reference(Input::Base,format(d.first));d.reference(Input::End,format(d.last));
        d.display(d.x,a.x());d.display(d.y,a.y());
        if(arcCommand()){
            d.reference(Input::Third,format(d.third));
            if(ellipseCommand()){
                d.reference(Input::From,format(d.from));d.reference(Input::To,format(d.to));
                if(d.third)clicks<<*d.third;
                if(d.from)clicks<<*d.from;
            }
            d.display(d.thirdX,d.third.value_or(b).x());d.display(d.thirdY,d.third.value_or(b).y());
            if(tool==Tool::Arc){
                d.display(d.distance,length(b-a));
                if(length(b-a)>1.e-8)d.display(d.angle,qRadiansToDegrees(std::atan2(b.y()-a.y(),b.x()-a.x())));
                const auto arc=arcDraft(false);
                d.display(d.factor,arc?arc->span:0.);
            }
        }
        if(tool==Tool::Polyline){
            d.addVertex->setEnabled(!d.chain.closed&&d.last.has_value());
            d.removeVertex->setEnabled(d.first.has_value());
            for(auto* field:{d.x,d.y})field->setEnabled(d.chain.bulges.empty());
            for(auto* field:{d.endX,d.endY})field->setEnabled(!d.chain.closed);
        }
        d.display(d.endX,rectangularArray()?b.x()-a.x():b.x());
        d.display(d.endY,rectangularArray()?b.y()-a.y():b.y());
        if(tool==Tool::Line||tool==Tool::Circle){
            d.display(d.distance,length(b-a));d.display(d.diameter,2*length(b-a));
            if(length(b-a)>1.e-10)d.display(d.angle,qRadiansToDegrees(std::atan2(b.y()-a.y(),b.x()-a.x())));
        }
        if(tool==Tool::Hatch){
            if(hatchPick!=d.first){
                hatchPick=d.first;
                hatchPreview=d.first?hatchRegion(doc,*d.first):std::nullopt;
            }
            if(hatchPreview){
                hatchStyle(hatches,d.pattern->currentIndex()).orient(*hatchPreview);
                hatchPreview->radius=d.distance->value();
                hatchPreview->hatchLine=d.hatchLine->currentData().toString();
                hatchPreview->layer=targetLayer();hatchPreview->color=colors->currentData().toInt();
                preview=render(*hatchPreview);
            }
        }
        hint();update();
        if(tool==Tool::Hatch&&d.first&&!hatchPreview)status->setText(tr("No closed area found."));
    }
    void commandEdit(QDoubleSpinBox* box){
        auto& d=*options;
        QPointF a=d.first.value_or(QPointF{}),b=d.last.value_or(a);
        if(box&&(box==d.x||box==d.y)){
            const auto before=a;
            if(box==d.x)a.setX(box->value());else a.setY(box->value());
            if(d.last&&(tool==Tool::Circle||rectangularArray()||tool==Tool::Arc||ellipseCommand()))d.last=b+(a-before);
            if(d.third&&(tool==Tool::Arc||ellipseCommand()))*d.third+=a-before;
            if(d.from)*d.from+=a-before;
            if(d.to)*d.to+=a-before;
            if(tool==Tool::Polyline&&!d.chain.points.empty())d.chain.points.last()=a;
            d.first=a;
        }else if(box&&(box==d.endX||box==d.endY)){
            if(box==d.endX)b.setX(box->value()+(rectangularArray()?a.x():0.));
            else b.setY(box->value()+(rectangularArray()?a.y():0.));
            d.first=a;d.last=b;
        }else if(box&&tool==Tool::Balloon&&box==d.angle){
            if(d.first&&d.last){
                QTransform turn;turn.rotate(box->value()-d.previousAngle);
                d.first=b+turn.map(a-b);
            }
            d.previousAngle=box->value();
        }else if(box&&arcCommand()){
            if(box==d.thirdX||box==d.thirdY){
                auto c=d.third.value_or(b);
                if(box==d.thirdX)c.setX(box->value());else c.setY(box->value());
                d.third=c;
            }else if(box==d.angle&&d.first&&d.last){
                QTransform turn;turn.rotate(box->value()-qRadiansToDegrees(std::atan2(b.y()-a.y(),b.x()-a.x())));
                d.last=a+turn.map(b-a);
                if(d.third)d.third=a+turn.map(*d.third-a);
            }else if(box==d.distance){
                const auto v=b-a;
                d.first=a;d.last=a+(length(v)>1.e-8?v/length(v):QPointF(1,0))*box->value();
            }else if(box==d.factor&&d.first&&d.last){
                QTransform turn;turn.rotate((d.clockwise?-1.:1.)*box->value());
                d.third=a+turn.map(b-a);
            }
        }else if(tool==Tool::Line||tool==Tool::Circle){
            const auto r=box==d.diameter?box->value()*.5:box==d.distance?box->value():length(b-a);
            const auto angle=tool==Tool::Circle?0.:qDegreesToRadians(d.angle->value());
            d.first=a;d.last=a+QPointF(std::cos(angle),std::sin(angle))*r;
        }
        if(tool==Tool::Rotate&&box==d.angle)d.aiming=false;
        if(tool==Tool::Measure&&(box==d.x||box==d.y)){
            measuredEntity.clear();
            cursor=*d.first;
        }
        if(arcCommand()){updateArcInput();syncCommand();return;}
        if(tool==Tool::Align){syncCommand();return;}
        if(d.active!=Input::Selection)d.active=!d.first?Input::Base:singlePoint()||d.last?Input::None:Input::End;
        syncCommand();
    }
    QString submitCommand(){
        const auto& d=*options;
        if(arcCommand()||tool==Tool::Polyline)return submitPath();
        if(tool==Tool::Measure)return {};
        if(!drawingCommand()&&!paste&&selected.empty())return tr("Select geometry first.");
        if(tool==Tool::Copy&&!paste&&d.first&&!d.last){
            if(!rememberSelection(*d.first))return tr("Cannot copy an incomplete block.");
            return {};
        }
        if(tool==Tool::Align){
            if(selected.size()!=1||doc.shapes.value(*selected.cbegin()).kind!=Kind::Line)return tr("Select a line.");
            commit({{*selected.cbegin(),aligned()}});return {};
        }
        if(!d.first||(!singlePoint()&&!d.last))return status->text();
        if(tool==Tool::Point){
            auto s=editingId>=0?doc.shapes.value(editingId):Shape{Kind::Point,{*d.first}};
            if(editingId<0)s.color=colors->currentData().toInt();
            s.points[0]=*d.first;
            s.layer=d.entityLayer->currentData().toString();
            if(s.layer.isEmpty()||!enabled(s))return tr("Unlock and show the layer first.");
            commit({{editingId>=0?editingId:doc.next++,s}},{},editingId>=0);
            return {};
        }
        if(tool==Tool::Balloon){
            if(!enabled(Shape{Kind::Block,{},targetLayer()}))return tr("Unlock and show the layer first.");
            return saveBalloon(editingId,*d.first,*d.last,d.factor->value(),d.item->text().trimmed());
        }
        if(editingId>=0){
            auto s=doc.shapes.value(editingId);
            if(!enabled(s))return tr("Unlock and show the layer first.");
            const auto original=s.points[0];
            s.points[0]=*d.first;
            if(tool==Tool::Text){
                if(d.word->text().trimmed().isEmpty())return tr("Enter text and pick its insertion point.");
                if(!options->textFields.install())return tr("Cannot save the selected font.");
                s.name=d.word->text();s.face=d.textFields.face();
                s.textX=d.textFields.horizontal->currentIndex();s.textY=d.textFields.vertical->currentIndex();
                if(std::abs(s.radius-d.factor->value())>5.e-9)s.radius=d.factor->value();
                if(std::abs(s.start-d.angle->value())>5.e-9)s.start=d.angle->value();
            }else{
                const auto distance=length(*d.last-*d.first);
                if(distance<1.e-8)return tr("Choose a different point.");
                if(tool==Tool::Line)s.points[1]=*d.last;
                else if(*d.last!=original+QPointF(s.radius,0)||original!=*d.first)s.radius=distance;
            }
            commit({{editingId,s}});return {};
        }
        if(tool==Tool::Text){
            auto s=textAt(*d.first);
            if(s.name.isEmpty())return tr("Enter text and pick its insertion point.");
            if(!enabled(s))return tr("Unlock and show the layer first.");
            if(!options->textFields.install())return tr("Cannot save the selected font.");
            lastText=s.name;
            commit({{doc.next++,s}},{},false);
        }else if(tool==Tool::Arrow){
            if(!enabled(Shape{Kind::Line,{},targetLayer()}))return tr("Unlock and show the layer first.");
            const auto block=arrow(*d.first,*d.last);
            if(block.members.empty())return tr("Choose a different point.");
            insertAnnotation(*d.first,block,"ZC-ARROW-"+QString::number(doc.next));
        }else if(tool==Tool::Hatch){
            auto l=doc.layers.value(targetLayer());
            if(!l.visible||l.locked)return tr("Unlock and show the layer first.");
            if(!hatchPreview||preview.path.isEmpty())return tr("No closed area found.");
            patterns->setCurrentIndex(d.pattern->currentIndex());
            hatchLine=hatchPreview->hatchLine;hatchSpacing=hatchPreview->radius/paperFactor;
            commit({{doc.next++,*hatchPreview}},{},false);
        }else if(drawingCommand()){
            const auto parts=draft({*d.first,*d.last});
            if(parts.empty())return tr("Choose a different point.");
            Items out;
            for(const auto& part:parts){
                if(!enabled(part))return tr("Unlock and show the layer first.");
                out.insert(doc.next++,part);
            }
            commit(out,{},false);
        }else if(tool==Tool::Offset){
            const auto& copy=offsetAt(*d.first);
            if(!copy)return tr("No valid offset here. Change the distance or pick another side.");
            commit({{doc.next++,*copy}},{},false);
        }else{
            if((tool==Tool::Rotate&&std::fmod(d.angle->value(),360.)==0)||
               (tool==Tool::Scale&&d.factor->value()==1.))return {};
            auto out=transformed(d.last.value_or(*d.first),false);
            if(out.empty())return tr("Check the selection, spacing and number of copies.");
            doc.next=std::max(doc.next,out.lastKey()+1);
            if(paste)commitInserted(out,paste->blocks,paste->layers,paste->styles);
            else commit(out);
        }
        return {};
    }
    void bindHatchStyle(CommandDialog* d){
        connect(d->pattern,&QComboBox::currentIndexChanged,d,[this,d](int index){
            if(index<builtInHatches||index>=patterns->count())return;
            const auto h=hatchStyle(hatches,index);
            d->hatchLine->setCurrentIndex(d->hatchLine->findData(h.line));
            d->distance->setValue(h.spacing*paperFactor);
        });
    }
    void openCommand(){
        const auto* action=actions.value(tool);
        auto* d=new CommandDialog(window(),paste?tr("Paste"):editingId>=0?tr("Vlastnosti"):action->text(),
            tool==Tool::Rotate?"dxfRotationDialog":action->objectName()+"Dialog",tool==Tool::Delete?&doc:nullptr);
        options=d;
        d->inspect=[this]{update();};
        connect(this,&QObject::destroyed,d,&QDialog::close);
        connect(d,&QDialog::finished,this,[this,d]{
            d->confirm={};d->changed={};d->arm={};d->inspect={};
            if(options==d){options=nullptr;choose(Tool::Select);}
        });
        if(modifyCommand()){setupModify(d);d->show();return;}
        if(!usesPointInputs()&&!paste)d->addInput(Input::Selection,tr("Geometrie"));
        const auto base=(tool==Tool::Arc||ellipseCommand())?tr("Center point"):tool==Tool::ThreePointArc||tool==Tool::Polyline?tr("Start point"):tool==Tool::Measure?tr("First point"):tool==Tool::Balloon||tool==Tool::Arrow?tr("Arrow tip"):(tool==Tool::Point||tool==Tool::Hatch)?tr("Bod"):tool==Tool::Circle||tool==Tool::Rotate?tr("Center point"):
            tool==Tool::Offset?tr("Strana"):tool==Tool::Line||tool==Tool::Mirror?tr("Start point"):tr("Base point");
        if(tool!=Tool::Align)d->addInput(Input::Base,base);
        if(tool==Tool::Point)d->entityLayer=entityLayerChoice(d,targetLayer());
        if(tool==Tool::Rotate)d->addInput(Input::End,tr("Grab point"));
        if(tool==Tool::Align)d->addAlignment(nearestEnd());
        const auto end=ellipseCommand()?tr("Major semi-axis"):tool==Tool::Arc?tr("Start point"):tool==Tool::Measure?tr("Second point"):tool==Tool::Balloon?tr("Center point"):tr("End point");
        if(!singlePoint()&&tool!=Tool::Align)d->addInput(Input::End,end);
        const auto third=ellipseCommand()?tr("Minor semi-axis"):tool==Tool::Arc?tr("End point"):tr("Point on curve");
        if(arcCommand())d->addInput(Input::Third,third);
        if(tool==Tool::EllipticalArc){d->addInput(Input::From,tr("Start point"));d->addInput(Input::To,tr("End point"));}
        if((arcCommand()||tool==Tool::Balloon)&&editingId>=0)d->entityLayer=entityLayerChoice(d,targetLayer());
        if(tool==Tool::Text){
            const auto original=doc.shapes.value(editingId);
            d->addText(lastText,defaultText*paperFactor,defaultAngle,doc,
                editingId>=0?original.face:defaultFace,editingId>=0?original.textX:defaultX,
                editingId>=0?original.textY:defaultY);
        }
        if(tool==Tool::Hatch){
            d->addPattern(patterns,hatchLine);
            d->distance=d->number("dxfHatchSpacing",tr("Spacing"),.000001,hatchSpacing*paperFactor);
            bindHatchStyle(d);
        }
        if(tool==Tool::Balloon){
            int next=1;
            for(const auto& item:doc.shapes)if(item.kind==Kind::Block&&item.name.startsWith("ZC-POS-")){
                const auto n=item.attributes.value("ITEM",item.name.section('-',2,2)).toInt();
                if(n>0&&n<999999)next=std::max(next,n+1);
            }
            d->addItemNumber(editingId>=0?positionText(doc.shapes.value(editingId)):QString::number(next));
            d->factor=d->number("dxfBalloonScale",tr("Scale"),.000001,paperFactor*doc.styles.value(styles->currentText()).scale);
        }
        if(tool!=Tool::Offset&&tool!=Tool::Align){
            d->x=d->number("dxfX",base+" X");d->y=d->number("dxfY",base+" Y");
        }
        if(!singlePoint()&&tool!=Tool::Circle&&tool!=Tool::Align){
            d->endX=d->number("dxfEndX",tool==Tool::Array?tr("Column spacing"):end+" X");
            d->endY=d->number("dxfEndY",tool==Tool::Array?tr("Row spacing"):end+" Y");
        }
        if(arcCommand()){
            d->thirdX=d->number("dxfThirdX",third+" X");d->thirdY=d->number("dxfThirdY",third+" Y");
            if(tool==Tool::Arc){
                d->distance=d->number("dxfLength",tr("Radius"),0.);
                d->factor=d->number("dxfSweep",tr("Sweep angle"),0.);
                d->factor->setMaximum(359.99999999);d->factor->setSuffix("°");
            }
        }
        if(tool==Tool::Polyline){
            auto* row=new QHBoxLayout;
            d->addVertex=new QPushButton(tr("Přidat"));d->addVertex->setObjectName("dxfAddVertex");
            d->removeVertex=new QPushButton(tr("Zpět"));d->removeVertex->setObjectName("dxfUndoVertex");
            row->addWidget(d->addVertex);row->addWidget(d->removeVertex);d->content_layout()->addLayout(row);
            connect(d->addVertex,&QPushButton::clicked,d,[this,d]{if(d->last)polylinePoint(*d->last);});
            connect(d->removeVertex,&QPushButton::clicked,d,[this]{undoVertex();});
        }
        if(tool==Tool::Circle||tool==Tool::Line)d->distance=d->number("dxfLength",tool==Tool::Line?tr("Length"):tr("Radius"),0.);
        if(tool==Tool::Circle)d->diameter=d->number("dxfDiameter",tr("Diameter"),0.);
        if(tool==Tool::Line||tool==Tool::Rotate||tool==Tool::Arc||(tool==Tool::Balloon&&editingId>=0)){
            d->angle=d->number("dxfAngle",tr("Úhel"));d->angle->setSuffix("°");d->angle->setSingleStep(15);
        }
        if(tool==Tool::Offset)d->distance=d->number("dxfOffsetDistance",tr("Vzdálenost"),.000001,1.);
        if(tool==Tool::Scale)d->factor=d->number("dxfFactor",tr("Scale"),.000001,1.);
        if(tool==Tool::Array)d->arrayControls();
        if(tool==Tool::Rotate||tool==Tool::Scale||tool==Tool::Mirror)d->originals(tool==Tool::Mirror);
        if(tool==Tool::Measure)d->addMeasurement();
        d->active=!usesPointInputs()&&selected.empty()?Input::Selection:tool==Tool::Align?Input::None:Input::Base;
        if(paste){d->first=paste->base;d->active=Input::End;}
        for(auto* box:{d->x,d->y,d->endX,d->endY,d->thirdX,d->thirdY,d->distance,d->diameter})
            if(box)box->setSuffix(doc.units==4?" mm":doc.units==1?" in":"");
        if(editingId>=0){
            const auto& original=*doc.shapes.constFind(editingId);
            d->first=original.points[0];d->active=Input::None;
            if(ellipseCommand()){
                const auto g=original.grips();
                d->last=g[1];d->third=g[2];
                if(tool==Tool::EllipticalArc){d->from=g[3];d->to=g[4];}
            }
            if(tool==Tool::Balloon){
                d->last=original.points[0];d->first=positionTip(original)->points[0];
                d->display(d->factor,positionScale(original));
                d->display(d->angle,original.start);d->previousAngle=d->angle->value();
            }
            if(tool==Tool::Arc){d->last=original.at(0);d->third=original.at(1);}
            if(tool==Tool::Line)d->last=original.points[1];
            if(tool==Tool::Circle)d->last=original.at(0.);
            if(tool==Tool::Text){
                d->word->setMaxLength(std::max(240,int(original.name.size())));d->word->setText(original.name);
                d->angle->setRange(-1.e10,1.e10);
                d->factor->setMinimum(std::min(.001,original.radius));
                d->display(d->factor,original.radius);d->display(d->angle,original.start);
            }
        }
        d->arm=[this,d](Input slot,bool clear){
            if(tool==Tool::Polyline&&(d->chain.closed||(slot==Input::Base&&!d->chain.bulges.empty())))return;
            if(clear){
                if(slot==Input::From)d->from.reset();
                else if(slot==Input::To)d->to.reset();
                else if(slot==Input::Third)d->third.reset();
                else if(slot==Input::Selection)selected.clear();
                else if(slot==Input::Base){d->first.reset();measuredEntity.clear();}
                else d->last.reset();
            }
            this->action.hover=-1;snapped=false;
            d->aiming=false;d->active=slot;syncCommand();setFocus();
        };
        d->changed=[this](QDoubleSpinBox* box){commandEdit(box);};
        d->confirm=[this]{return submitCommand();};
        d->set_initial_size({458,195+int(d->findChildren<QAbstractSpinBox*>().size())*36+(tool==Tool::Text?214:tool==Tool::Measure?150:ellipseCommand()?190:arcCommand()||tool==Tool::Polyline?92:tool==Tool::Point?40:tool==Tool::Align||tool==Tool::Hatch?90:singlePoint()&&tool!=Tool::Rotate?0:40)});
        syncCommand();d->show();
    }
    void aimRotation(QPointF p){
        auto& d=*options;
        const auto u=*d.last-*d.first,v=p-*d.first;
        if(length(v)<1.e-9)return;
        d.display(d.angle,qRadiansToDegrees(std::atan2(u.x()*v.y()-u.y()*v.x(),QPointF::dotProduct(u,v))));
    }
    void commandPoint(QPointF p){
        auto& d=*options;
        if(tool==Tool::Polyline){polylinePoint(p);return;}
        if(arcCommand()){
            if(d.active==Input::Base||!d.first)d.first=p;
            else if(d.active==Input::End||!d.last){
                if(length(p-*d.first)<1.e-8){status->setText(tr("Choose a different point."));return;}
                d.last=p;
            }else if(ellipseCommand()){
                if(d.active==Input::Third||!d.third||tool==Tool::Ellipse){
                    if(!ellipseFromAxes(*d.first,*d.last,p)){status->setText(tr("Choose a different point."));return;}
                    const auto u=*d.last-*d.first;
                    const auto n=QPointF(-u.y(),u.x())/length(u);
                    d.third=*d.first+n*QPointF::dotProduct(p-*d.first,n);
                }else if(length(p-*d.first)<1.e-8){status->setText(tr("Bod eliptického oblouku nesmí ležet ve středu."));return;}
                else if(d.active==Input::From||!d.from)d.from=p;
                else{
                    const auto arc=ellipseFromAxes(*d.first,*d.last,*d.third,d.from,p,d.clockwise);
                    if(!arc){status->setText(tr("Choose a different point."));return;}
                    d.from=arc->at(d.clockwise?1.:0.);d.to=arc->at(d.clockwise?0.:1.);
                }
            }else{
                const auto arc=tool==Tool::Arc?centeredArc(*d.first,*d.last,p,d.clockwise):through(*d.first,p,*d.last);
                if(!arc){status->setText(tool==Tool::Arc?tr("Choose a different point."):tr("An arc needs three distinct, non-collinear points."));return;}
                d.third=p;
            }
            cursor=p;updateArcInput();syncCommand();return;
        }
        if(tool==Tool::Hatch){
            const auto found=doc.shapes.constFind(pick(p));
            if(found!=doc.shapes.cend()&&found->kind==Kind::Circle){
                const auto c=found->points[0],v=p-c;
                if(length(v)>=found->radius-1.e-8&&length(v)>1.e-9)
                    p=c+v*((found->radius-std::min(.01*found->radius,.5/zoom))/length(v));
            }
        }
        if(tool==Tool::Align){
            const auto id=pick(p);
            if(id<0||doc.shapes.constFind(id)->kind!=Kind::Line){status->setText(tr("Select a line."));return;}
            selected={id};selectionPoint=p;d.active=Input::None;
            d.anchor->setCurrentIndex(nearestEnd());syncCommand();return;
        }
        if(tool==Tool::Rotate&&d.first&&d.active!=Input::Selection&&d.active!=Input::Base){
            if(length(p-*d.first)<1.e-9){status->setText(tr("Choose a different point."));return;}
            if(d.aiming){aimRotation(p);d.aiming=false;}
            else{d.last=p;d.aiming=true;d.display(d.angle,0.);}
            d.active=Input::None;syncCommand();return;
        }
        if(d.active==Input::Selection){
            int id=pick(p);
            if(id<0||(tool==Tool::Offset&&!canOffset(*doc.shapes.constFind(id))))return;
            selected={id};d.active=Input::Base;
        }else if(d.active==Input::Base||singlePoint()||!d.first){
            if(d.last&&(tool==Tool::Circle||rectangularArray())&&d.first)d.last=*d.last+p-*d.first;
            if(tool==Tool::Rotate){d.last.reset();d.aiming=false;}
            d.first=p;d.active=singlePoint()&&tool!=Tool::Rotate?Input::None:Input::End;
        }else{
            d.last=p;d.active=Input::None;
        }
        syncCommand();
    }
    QString targetLayer()const{
        if(editingId>=0)return doc.shapes.value(editingId).layer;
        if(tool==Tool::Dimension||tool==Tool::Balloon){
            auto key=layerForRole(doc.layers,"DIM");if(!key.isEmpty())return key;
        }
        if(tool==Tool::Text){
            auto key=layerForRole(doc.layers,"TEXT");if(!key.isEmpty())return key;
            if(doc.canAddLayer)return "TEXT";
        }
        return doc.current;
    }
    Shape textAt(QPointF p)const{
        Shape s{Kind::Text,{p}};
        s.name=options->word->text().trimmed();s.radius=options->factor->value();s.start=options->angle->value();
        s.layer=targetLayer();s.color=colors->currentData().toInt();s.face=options->textFields.face();
        s.textX=options->textFields.horizontal->currentIndex();s.textY=options->textFields.vertical->currentIndex();
        return s;
    }
    void templatePreview(){
        if(tool!=Tool::Title&&tool!=Tool::Frame)return;
        const bool title=tool==Tool::Title;
        const auto dir=QDir(prefs.resolved_paths.value("Formats"));
        const auto lang=language->currentText().toUpper();
        const auto key=title?"ZE-TITLE-"+lang:"ZE-FRAME-"+format->currentText();
        QString source=key+".dxf";
        try{
            // Read once per selection. A subsequent command sees edits even
            // if file size and timestamp did not change.
            if(preparedFormat!=key){
                const auto path=dir.filePath("DXF/"+source);
                const auto rowName="ZE-BOM-"+lang+".dxf";
                const auto rowPath=dir.filePath("DXF/"+rowName);
                TemplateBlock draft;
                const bool hasLayout=QFileInfo::exists(path);
                const bool hasRow=title&&QFileInfo::exists(rowPath);
                if(!hasLayout||(title&&!hasRow)){
                    // Legacy installations can still supply native families.
                    source=title?"ZE-TITLE-BLOCK.tblz":"ZE-DRAWING-FRAME.frmz";
                    draft=convertTemplate(dir.filePath(source),title?"ze-title-block-variant-"+lang:
                        "ze-frame-variant-"+format->currentText(),title);
                }
                if(hasLayout){source=QFileInfo(path).fileName();draft.geometry=readFormat(path);}
                if(hasRow){source=rowName;draft.row=readFormat(rowPath);}
                prepared=std::move(draft);
                preparedFormat=key;
            }
            templateValues.clear();
            for(auto it=fields.cbegin();it!=fields.cend();++it)
                templateValues.insert(templateTags().value(it.key()),it.value()->text().trimmed());
            templateValues["FORMAT"]=format->currentText();
            templateDrawing.blocks["preview"]=prepared.geometry;
            if(!prepared.row.members.empty()){
                templateDrawing.blocks["row"]=prepared.row;
                templateDrawing.blocks["preview"].members.append(rowReference({},1.,"row"));
            }
            Shape block{Kind::Block,{{0,0}}};
            block.name="preview";block.radius=block.span=blockScale();
            setAttributes(block,prepared.geometry,templateValues);
            preview=render(block,&templateDrawing);
            hint();
        }catch(const std::exception& e){
            qWarning("DXF template conversion failed: %s",e.what());
            preparedFormat.clear();prepared={};preview={};status->setText(tr("Cannot convert template %1.").arg(source));
        }
        update();
    }
    static Block readFormat(const QString& path){
        QFile input(path);
        Drawing file;
        if(!input.open(QIODevice::ReadOnly)||!file.read(input.readAll())||input.error()!=QFile::NoError||
           (file.units&&file.units!=4)||!file.dimensionPictures.empty())
            throw std::runtime_error("Expected a complete millimetre DXF format");
        auto block=importBlock(file,file,path,{}).definition;
        if(block.members.empty())throw std::runtime_error("Empty or unsupported DXF format");
        QSet<QString> fields;
        for(auto& s:block.members){
            if(templateLayers.contains(s.layer))s.layer=s.layer.mid(3);
            if(s.kind!=Kind::Text||!s.name.startsWith('{')||!s.name.endsWith('}'))continue;
            const auto tag=s.name.mid(1,s.name.size()-2);
            if(!templateTags().values().contains(tag))continue;
            if(fields.contains(tag))throw std::runtime_error("Duplicate DXF format field");
            fields.insert(tag);
            s.attributeTag=tag;
            s.name.clear();
        }
        return block;
    }
    double blockScale()const{return modelUnits(paperScale->value());}
    Shape rowReference(QPointF p,double scale,const QString& name)const{
        Shape row{Kind::Block,{p+scale*prepared.row.base}};
        row.name=name;row.radius=row.span=scale;row.layer="BOM";
        setAttributes(row,prepared.row,{{"STOCK",templateValues.value("STOCK")},{"MATERIAL",templateValues.value("MATERIAL")}});
        return row;
    }
    void placeTemplate(QPointF p){
        if(prepared.geometry.members.empty())return;
        if(!doc.canInsertBlock()||!doc.canAddLayer){status->setText(tr("This command needs a modern DXF file."));return;}
        const bool title=tool==Tool::Title;
        QMap<QString,Layer> additions;
        auto resolve=[&](QString key){
            auto existing=layerForRole(doc.layers,key);
            if(!existing.isEmpty())return existing;
            const bool thick=key=="FRAME"||key=="THICK";
            Layer l;l.color=thick?7:key=="HEAVY"?1:key=="TEXT"||key=="CENTER"?2:3;
            if(doc.canWeight)l.weight=thick?50:key=="HEAVY"?70:25;
            additions[key]=l;return key;
        };
        const auto layer=resolve(title?"TITLE":"FRAME");
        auto block=prepared.geometry;
        for(auto& member:block.members)if(member.layer!="0")member.layer=resolve(member.layer);
        Shape s{Kind::Block,{p}};s.layer=layer;s.radius=s.span=blockScale();
        if(!enabled(s)){status->setText(tr("Unlock and show the layer first."));return;}
        const auto base=title?"ZE-TITLE-"+language->currentText().toUpper():"ZE-FRAME-"+format->currentText();
        s.name=base;setAttributes(s,block,templateValues);
        QList<std::pair<Shape,Block>> batch;
        if(!prepared.row.members.empty()){
            auto row=rowReference(p,s.radius,"ZE-BOM-"+language->currentText().toUpper());
            row.layer=resolve(row.layer);
            if(!enabled(row)){status->setText(tr("Unlock and show the layer first."));return;}
            auto def=prepared.row;
            for(auto& member:def.members)member.layer=row.layer;
            batch.append({row,def});
        }
        batch.append({s,block});
        commitBlocks(batch,additions);
        choose(Tool::Select);
    }
    void commitBlocks(QList<std::pair<Shape,Block>> batch,const QMap<QString,Layer>& additions){
        Items instances;
        QMap<QString,Block> definitions;
        for(auto& [s,block]:batch){
            const auto base=s.name;
            for(int i=2;doc.blocks.keys().contains(s.name,Qt::CaseInsensitive);++i){
                const auto existing=doc.blocks.constFind(s.name);
                if(existing!=doc.blocks.cend()&&existing->complete&&existing->base==block.base&&existing->members==block.members)break;
                s.name=base+"-"+QString::number(i);
            }
            if(!doc.blocks.contains(s.name))definitions.insert(s.name,block);
            instances.insert(doc.next++,s);
        }
        commitInserted(instances,definitions,additions,{});
    }
    void commitInserted(const Items& instances,const QMap<QString,Block>& definitions,
                        const QMap<QString,Layer>& additions,const QMap<QString,Style>& stylesAdded){
        auto* e=new Edit;
        e->apply=[this,instances,definitions,additions,stylesAdded](bool forward){
            if(forward){
                doc.layers.insert(additions);doc.blocks.insert(definitions);doc.styles.insert(stylesAdded);
                for(auto it=instances.cbegin();it!=instances.cend();++it){
                    doc.shapes[it.key()]=*it;cache[it.key()]=render(*it);
                }
            }else{
                for(auto id:instances.keys()){doc.shapes.remove(id);cache.remove(id);}
                for(const auto& key:definitions.keys())doc.blocks.remove(key);
                for(const auto& key:additions.keys())doc.layers.remove(key);
                for(const auto& key:stylesAdded.keys())doc.styles.remove(key);
            }
            if(!stylesAdded.empty()){
                const auto name=styles->currentText();
                const QSignalBlocker guard(styles);
                selectStyle(doc.styles.contains(name)?name:"Standard");
            }
            selected.clear();updateLayerButton();update();
        };
        stack.push(e);
    }
    Rendered previewBlock(const BlockChoice& choice)const{
        Shape s{Kind::Block,{{0,0}}};
        s.name=choice.name;s.layer=doc.current;s.radius=s.span=1.;
        if(choice.local)return render(s);
        Drawing source;
        source.blocks.insert(s.name,choice.definition);
        source.layers=doc.layers;source.layers.insert(choice.additions);
        return render(s,&source);
    }
    QPixmap blockThumbnail(const BlockChoice& choice){
        const auto item=previewBlock(choice);
        QPixmap pix(230,210);pix.fill(Qt::black);
        QPainter painter(&pix);painter.setRenderHint(QPainter::Antialiasing);
        const auto k=std::min(204./std::max(.01,item.box.width()),184./std::max(.01,item.box.height()));
        painter.translate(115,105);painter.scale(k,-k);painter.translate(-item.box.center());
        Shape ref{Kind::Block,{{0,0}}};ref.layer=doc.current;
        draw(painter,item,color(ref),false,&ref);
        painter.resetTransform();
        const auto anchor=QPointF(115,105)+QPointF(-item.box.center().x(),item.box.center().y())*k;
        painter.setPen(QPen(QColor("#de7aff"),1.5));
        painter.drawLine(anchor-QPointF(5,0),anchor+QPointF(5,0));
        painter.drawLine(anchor-QPointF(0,5),anchor+QPointF(0,5));
        return pix;
    }
    bool mechanicalBlock()const{return tool>=Tool::Gear&&tool<=Tool::Section;}
    double insertionScale()const{return mechanicalBlock()?modelUnits(1.):paperFactor*inserting.factor;}
    void generateBlock(){
        if(!doc.canInsertBlock()){
            choose(Tool::Select);status->setText(tr("This command needs a modern DXF file."));return;
        }
        QString tables;
        for(const auto& source:prefs.file_manager.sources)
            if(source.id=="engineering_tables"&&source.enabled){tables=source.resolved_path;break;}
        const auto kind=tool==Tool::Gear?MechanicalKind::Gear:tool==Tool::Sprocket?MechanicalKind::Sprocket:
            tool==Tool::Keyway?MechanicalKind::Keyway:tool==Tool::StraightSpline?MechanicalKind::StraightSpline:MechanicalKind::Section;
        auto* dialog=new MechanicalDialog(window(),doc,kind,tables,actions[tool]->text(),actions[tool]->objectName(),
            [this](const BlockChoice& choice){return blockThumbnail(choice);});
        pending=dialog;
        connect(this,&QObject::destroyed,dialog,&QDialog::close);
        connect(dialog,&QDialog::finished,this,[this,dialog](int result){
            pending=nullptr;
            if(result!=QDialog::Accepted){choose(Tool::Select);return;}
            inserting=dialog->choice();blockPreview=previewBlock(inserting);
            selected.clear();setFocus();hint();update();
        });
        dialog->show();
    }
    void pickBlock(){
        Block selection;
        QRectF bounds;
        if(doc.canInsertBlock())for(auto id:selected){
            const auto s=doc.shapes.value(id);
            if(s.kind==Kind::Dimension||s.kind==Kind::Block){selection={};break;}
            selection.members.append(s);bounds|=cache[id].box;
        }
        selection.base=bounds.topLeft();
        const auto working=tab.workingDirectory?tab.workingDirectory():QFileInfo(file).absolutePath();
        auto* picker=new BlockDialog(prefs,working,doc,std::move(selection),
            [this](const BlockChoice& choice){return blockThumbnail(choice);},window());
        pending=picker;
        connect(this,&QObject::destroyed,picker,&QDialog::close);
        connect(picker,&QDialog::finished,this,[this,picker](int result){
            pending=nullptr;
            if(result!=QDialog::Accepted){choose(Tool::Select);return;}
            inserting=picker->choice();
            if(!inserting.local&&!doc.canInsertBlock()){
                choose(Tool::Select);status->setText(tr("This command needs a modern DXF file."));return;
            }
            blockPreview=previewBlock(inserting);
            selected.clear();setFocus();hint();update();
        });
        picker->show();
    }
    double insertionAngle(QPointF p)const{
        const auto d=p-clicks.first();
        const double degrees=qRadiansToDegrees(std::atan2(d.y(),d.x()));
        const auto axis=90.*std::round(degrees/90.);
        if(ortho->isChecked()||(snap->isChecked()&&std::abs(axis-degrees)<=2.&&
           std::min(std::abs(d.x()),std::abs(d.y()))*zoom<=6.))return axis;
        return degrees;
    }
    void placeBlock(double angle){
        if(inserting.name.isEmpty()||clicks.isEmpty())return;
        Shape s{Kind::Block,{clicks.first()}};
        s.layer=doc.current;s.color=colors->currentData().toInt();s.start=std::remainder(angle,360.);
        s.radius=s.span=insertionScale();s.name=inserting.name;
        if(!enabled(s)){status->setText(tr("Unlock and show the layer first."));return;}
        setAttributes(s,inserting.local?doc.blocks.value(s.name):inserting.definition);
        if(inserting.local)commit({{doc.next++,s}},{},false);
        else commitBlocks({{s,inserting.definition}},inserting.additions);
        choose(Tool::Select);
    }
    void buildUi();
    void layerMenu();
    QString layerCaption(const QString& name)const{
        const auto key=templateLayers.contains(name)?name.mid(3):name;
        // Only the presentation is localized. Use the actual key for all edits and I/O.
        QString description;
        if(key=="CUT")description=tr("Cutting");
        else if(key=="BEND")description=tr("Bending");
        else if(key=="MARK")description=tr("Marking");
        else if(key=="DIM")description=tr("Dimensions");
        else if(key=="THICK")description=tr("Thick");
        else if(key=="THIN")description=tr("Thin line");
        else if(key=="HEAVY")description=tr("Extra thick");
        else if(key=="CENTER")description=tr("Centerlines");
        else if(key=="HIDDEN")description=tr("Hidden edges");
        else if(key=="CONSTRUCTION")description=tr("Construction lines");
        else if(key=="TEXT")description=tr("Text");
        else if(key=="FRAME")description=tr("Drawing frame");
        else if(key=="TITLE")description=tr("Title block");
        else if(key=="BOM")description=tr("Bill of materials");
        return description.isEmpty()?name:name+" – "+description;
    }
    QString displayedLayer()const{
        if(!candidates.isEmpty())return doc.shapes.value(candidates.at(candidateIndex)).layer;
        if(tool==Tool::Select&&!selected.isEmpty()){
            const auto layer=doc.shapes.value(*selected.cbegin()).layer;
            for(int id:selected)if(doc.shapes.constFind(id)->layer!=layer)return {};
            return layer;
        }
        return targetLayer();
    }
    void updateLayerButton(){
        const auto key=displayedLayer();
        if(key.isEmpty()){
            layers->setText(tr("Multiple layers"));layers->setToolTip(layers->text());layers->setIcon({});return;
        }
        layers->setText(key);
        layers->setToolTip(layerCaption(key));
        const auto l=doc.layers.value(key,Layer{2});
        layers->setIcon(chip(ink(l.color,true,l.rgb)));
    }
    void changeLayer(const QString& name,Layer l,bool makeCurrent){
        const auto previous=doc.layers;const auto activeLayer=doc.current;
        if(previous.contains(name)&&previous[name]==l&&(!makeCurrent||name==activeLayer))return;
        auto* e=new Edit;
        e->apply=[=,this](bool forward){
            doc.layers=previous;doc.current=activeLayer;
            if(forward){doc.layers[name]=l;if(makeCurrent)doc.current=name;}
            selected.clear();cancel();updateLayerButton();
            if(previous.value(name).visible!=l.visible)refresh();
        };
        stack.push(e);
    }
    void commit(Items after,QSet<int> removed={},bool keep=true){
        Items before;
        for(int id:removed)if(doc.shapes.contains(id))before.insert(id,doc.shapes.value(id));
        for(auto it=after.cbegin();it!=after.cend();++it)if(doc.shapes.contains(it.key()))before.insert(it.key(),doc.shapes.value(it.key()));
        if(after==before)return;
        auto* e=new Edit;
        const bool addText=tool==Tool::Text&&doc.canAddLayer&&!doc.layers.contains("TEXT")&&
            after.size()==1&&after.first().kind==Kind::Text&&after.first().layer=="TEXT";
        e->apply=[this,before,after,keep,addText](bool forward){
            if(addText){
                if(forward)doc.layers.insert("TEXT",Layer{2,true,false,-1,doc.canWeight?25:-3});
                else doc.layers.remove("TEXT");
            }
            const auto& from=forward?before:after;
            const auto& to=forward?after:before;
            selected.clear();
            for(auto it=from.cbegin();it!=from.cend();++it){doc.shapes.remove(it.key());cache.remove(it.key());}
            for(auto it=to.cbegin();it!=to.cend();++it){
                doc.shapes[it.key()]=*it;cache[it.key()]=render(*it);
                if(keep&&enabled(*it))selected.insert(it.key());
            }
            updateLayerButton();update();
        };
        stack.push(e);
    }
    static bool canExplode(Kind kind){
        return kind==Kind::Dimension||kind==Kind::Block||kind==Kind::Polyline;
    }
    bool hasExplodable()const{
        return std::any_of(selected.cbegin(),selected.cend(),[&](int key){
            return canExplode(doc.shapes.constFind(key)->kind);
        });
    }
    QString explode(){
        Items fragments;
        QSet<int> removed;
        auto next=doc.next;
        for(int id:selected){
            const auto& s=*doc.shapes.constFind(id);
            if(!canExplode(s.kind))continue;
            bool complete=true;
            const auto members=s.kind==Kind::Polyline?primitives(s):doc.expand(s,&complete);
            if(s.kind==Kind::Polyline){
                // Refuse to replace an unresolvable curved segment by a chord.
                int arcs=0;
                for(int i=0;i<s.points.size()-!s.closed;++i)if(s.bulges.value(i)!=0.)++arcs;
                complete=std::count_if(members.cbegin(),members.cend(),[](const auto& m){return m.kind==Kind::Arc;})==arcs;
            }
            if(!complete||members.empty()||fragments.size()+members.size()>100000){
                return tr("This block cannot be exploded without losing data.");
            }
            for(const auto& part:members){
                if(!enabled(part))return tr("Unlock and show the layer first.");
                fragments.insert(next++,part);
            }
            removed.insert(id);
        }
        if(!removed.empty()){doc.next=next;commit(fragments,removed);}
        return {};
    }
    QComboBox* entityLayerChoice(CommandDialog* d,const QString& initial){
        auto* layer=d->choice(tr("Layer"),"dxfEntityLayer");
        for(auto it=doc.layers.cbegin();it!=doc.layers.cend();++it)
            if(it->visible&&!it->locked)layer->addItem(layerCaption(it.key()),it.key());
        layer->setCurrentIndex(layer->findData(initial));
        return layer;
    }
    void geometryProperties(int id,const Shape& original){
        auto* d=new CommandDialog(window(),tr("Vlastnosti"),"dxfGeometryDialog");
        auto* layer=entityLayerChoice(d,original.layer);
        const auto kind=original.kind;
        const auto& vertices=original.fitPoints.isEmpty()?original.points:original.fitPoints;
        auto draft=std::make_shared<Shape>(original);
        auto* index=vertices.size()>1?d->choice(tr("Bod"),"dxfVertex"):nullptr;
        if(index)for(int i=1;i<=vertices.size();++i)index->addItem(QString::number(i));
        if(kind==Kind::Hatch){
            d->addPattern(patterns,original.hatchLine);
            int match=-1;
            for(int i=d->pattern->count()-1;i>=0;--i){
                const auto h=hatchStyle(hatches,i);
                if(h.angle!=original.start||h.cross!=(original.name=="ZC_CROSS"))continue;
                if(i>=builtInHatches&&(h.line!=original.hatchLine||std::abs(h.spacing*paperFactor-original.radius)>1.e-8))continue;
                match=i;break;
            }
            if(match<0){
                match=d->pattern->count();
                d->pattern->addItem(tr("Custom")+"  "+QString::number(original.start)+"°");
            }
            d->pattern->setCurrentIndex(match);
            d->distance=d->number("dxfHatchSpacing",tr("Spacing"),.000001,original.radius);
            bindHatchStyle(d);
        }else{
            d->x=d->number("dxfX","X",-1.e10,vertices.first().x());
            d->y=d->number("dxfY","Y",-1.e10,vertices.first().y());
            if(kind==Kind::Arc||kind==Kind::Block){
                d->distance=d->number("dxfLength",kind==Kind::Arc?tr("Radius"):tr("Scale"),1.e-8,original.radius);
                d->angle=d->number("dxfAngle",tr("Úhel"),-1.e10,original.start);d->angle->setSuffix("°");
                if(kind==Kind::Arc){
                    d->factor=d->number("dxfSweep",tr("Sweep angle"),1.e-8,original.span);
                    d->factor->setMaximum(359.99999999);d->factor->setSuffix("°");
                }
            }
        }
        if(index)connect(index,&QComboBox::currentIndexChanged,d,[d,draft](int i){
            const auto v=draft->fitPoints.isEmpty()?draft->points[i]:draft->fitPoints[i];
            d->display(d->x,v.x());d->display(d->y,v.y());
        });
        d->changed=[d,draft,index](QDoubleSpinBox* box){
            if(!box)return;
            auto& points=draft->fitPoints.isEmpty()?draft->points:draft->fitPoints;
            auto& p=points[index?index->currentIndex():0];
            if(box==d->x)p.setX(box->value());
            if(box==d->y)p.setY(box->value());
            if(box==d->angle)draft->start=box->value();
            if(box==d->factor)draft->span=box->value();
            if(box==d->distance){
                if(draft->kind==Kind::Block)draft->span*=box->value()/draft->radius;
                draft->radius=box->value();
            }
        };
        d->confirm=[this,id,d,original,draft,layer]()->QString{
            if(doc.shapes.value(id)!=original||!enabled(original))return tr("Select geometry first.");
            auto s=*draft;s.layer=layer->currentData().toString();
            if(s.kind==Kind::Hatch){
                s.hatchLine=d->hatchLine->currentData().toString();
                if(d->pattern->currentIndex()<patterns->count())
                    hatchStyle(hatches,d->pattern->currentIndex()).orient(s);
                if(s!=original&&s.outline().isEmpty())return tr("No closed area found.");
            }
            if(s.fitPoints!=original.fitPoints&&!s.interpolate(draft->fitPoints))return tr("Choose a different point.");
            if(s.kind==Kind::Polyline&&s.points!=original.points)
                for(int i=1;i<s.points.size()+s.closed;++i)
                    if(length(s.points[i-1]-s.points[i%s.points.size()])<1.e-8)return tr("Choose a different point.");
            commit({{id,s}});return {};
        };
        d->set_initial_size({430,160+int(d->findChildren<QAbstractSpinBox*>().size())*38+(d->pattern?70:0)});
        showDialog(d);
    }
    bool properties(int id){
        const auto it=doc.shapes.constFind(id);
        if(it==doc.shapes.cend()||!enabled(*it)||pending)return false;
        if(it->kind==Kind::Dimension){cancel();dimensions(id);return true;}
        if(positionTip(*it)){choose(Tool::Balloon,id);return true;}
        if(it->kind==Kind::Arc&&it->span<360.){choose(Tool::Arc,id);return true;}
        if(it->kind==Kind::Ellipse){choose(it->span>=360.?Tool::Ellipse:Tool::EllipticalArc,id);return true;}
        if(it->kind==Kind::Point||it->kind==Kind::Line||it->kind==Kind::Circle||it->kind==Kind::Text){
            choose(it->kind==Kind::Point?Tool::Point:it->kind==Kind::Line?Tool::Line:it->kind==Kind::Circle?Tool::Circle:Tool::Text,id);
            return true;
        }
        if(it->kind!=Kind::Block||it->attributes.empty()){
            cancel();geometryProperties(id,*it);return true;
        }
        cancel();
        const auto group=attributeGroup(doc,id);
        Items original;
        for(int key:group.ids)original.insert(key,doc.shapes.value(key));
        auto save=[this,group,original](const QList<QMap<QString,QString>>& rows){
            for(auto it=original.cbegin();it!=original.cend();++it)
                if(doc.shapes.value(it.key())!=*it||!enabled(*it))return false;
            const auto& base=*original.constFind(group.ids.first());
            Items edits;QSet<int> removed;
            for(int i=0;i<rows.size();++i){
                const bool existing=i<group.ids.size();
                const int key=existing?group.ids[i]:doc.next++;
                auto item=existing?original.value(key):base;
                if(!existing)item.points[0]+=group.step*i;
                item.attributes=rows[i];
                if(!existing||item!=original.value(key))edits.insert(key,item);
            }
            for(int i=int(rows.size());i<group.ids.size();++i)removed.insert(group.ids[i]);
            commit(edits,removed,false);
            return true;
        };
        showDialog(new AttributeDialog(window(),doc,group,id,save));
        return true;
    }
    // The clipboard survives closing the source tab. An open Paste command
    // owns its plan even if the clipboard is subsequently replaced.
    static inline std::optional<CopyBuffer> clipboard;
    std::optional<PastePlan> paste;
    bool rememberSelection(QPointF base){
        auto copy=CopyBuffer::capture(doc,selected,base);
        if(!copy)return false;
        clipboard=std::move(copy);
        selected.clear();updateLayerButton();update();
        return true;
    }
    void copyOrPaste(bool inserting){
        if(tool!=Tool::Select||pending||dragging||box)return;
        endCycle();
        if(inserting&&selected.empty())startPaste();
        else if(!selected.empty())choose(Tool::Copy);
    }
    void startPaste(){
        if(!clipboard||tool!=Tool::Select||pending||dragging)return;
        auto plan=PastePlan::prepare(*clipboard,doc);
        if(!plan){status->setText(tr("The selection is incompatible with the destination drawing or its units."));return;}
        for(const auto& item:std::as_const(plan->entities)){
            const auto layer=plan->layers.value(item.layer,doc.layers.value(item.layer));
            if(!layer.visible||layer.locked){status->setText(tr("Unlock and show the layer first."));return;}
        }
        selected.clear();choose(Tool::Copy,-1,std::move(plan));
    }
    void contextMenu(QPointF p,int id){
        const bool blank=id<0;
        if(id<0&&selected.size()==1)id=*selected.cbegin();
        if(id>=0)selectionPoint=p;
        const auto shape=doc.shapes.value(id);
        if(id>=0&&selected.size()<2&&!selected.contains(id)){selected={id};updateLayerButton();update();}
        auto* menu=new QMenu(this);
        menu->setObjectName("dxfEntityMenu");
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if(blank){
            auto* insert=menu->addAction(resource_icon("file-copy"),tr("Paste"));
            insert->setObjectName("dxfPasteContext");insert->setEnabled(clipboard.has_value());
            connect(insert,&QAction::triggered,this,[this]{startPaste();});
            if(selected.empty()){menu->popup(mapToGlobal(screen(p)).toPoint());return;}
            menu->addSeparator();
        }
        if(selected.size()==1&&id>=0){
            auto* action=menu->addAction(resource_icon("properties"),tr("Vlastnosti"));
            action->setObjectName("dxfProperties");
            connect(action,&QAction::triggered,this,[this,id]{properties(id);});
            menu->addSeparator();
        }
        if(selected.size()==1&&shape.kind==Kind::Dimension&&shape.style.end!=2){
            const auto [a,b]=dimensionLine(shape);
            auto addFlip=[&](QString label,unsigned mask){
                auto* action=menu->addAction(label);
                action->setObjectName(mask==3?"dxfFlipBoth":"dxfFlipOne");
                connect(action,&QAction::triggered,this,[this,id,mask]{
                    auto s=doc.shapes.value(id);
                    if(s.kind!=Kind::Dimension||!enabled(s))return;
                    s.arrowFlips^=mask;
                    commit({{id,s}});
                });
            };
            if(shape.dimensionKind==DimKind::Radius)addFlip(tr("Flip this arrow"),2u);
            else{
                if(std::min(length(p-a),length(p-b))*zoom<9)
                    addFlip(tr("Flip this arrow"),length(p-a)<length(p-b)?1u:2u);
                addFlip(tr("Flip both arrows"),3u);
            }
            menu->addSeparator();
        }
        for(auto operation:{Tool::Move,Tool::Copy,Tool::Mirror,Tool::Rotate,Tool::Scale,Tool::Array,Tool::Offset,Tool::Align}){
            if(operation==Tool::Align&&(selected.size()!=1||shape.kind!=Kind::Line))continue;
            if(operation==Tool::Offset&&(selected.size()!=1||!canOffset(doc.shapes.value(*selected.cbegin()))))continue;
            const auto* button=actions.value(operation);
            auto* command=menu->addAction(button->icon(),button->text());
            command->setObjectName(button->objectName()+"Context");
            connect(command,&QAction::triggered,this,[this,operation]{choose(operation);});
        }
        if(hasExplodable()){
            auto* action=menu->addAction(resource_icon("dxf-explode"),tr("Explode"));action->setObjectName("dxfExplode");
            connect(action,&QAction::triggered,this,[this]{choose(Tool::Explode);});
        }
        menu->addSeparator();
        auto* remove=menu->addAction(resource_icon("delete"),tr("Delete"));
        remove->setObjectName("dxfDeleteContext");
        connect(remove,&QAction::triggered,this,[this]{choose(Tool::Delete);});
        menu->popup(mapToGlobal(screen(p)).toPoint());
    }
    void cancel(){
        preparedFormat.clear();
        endCycle();
        resetPicks();box=false;dragging=false;dragArc.reset();active=grip=-1;update();
    }
    void choose(Tool next,int edit=-1,std::optional<PastePlan> transfer={}){
        if(dimensionEntry&&!pending){
            auto* dialog=dimensionEntry.data();dimensionEntry=nullptr;dialog->reject();
        }
        if(options)options->reject();
        hatchPick.reset();hatchPreview.reset();action={};
        if(pending)pending->reject();
        cancel();
        tool=next;editingId=edit;paste=std::move(transfer);
        std::optional<QPointF> seed;
        if(next==Tool::Hatch&&selected.size()==1){
            auto circle=doc.shapes.constFind(*selected.cbegin());
            if(circle!=doc.shapes.cend()&&circle->kind==Kind::Circle)
                seed=circle->points[0]+QPointF(circle->radius*.99,0);
        }
        if((next>=Tool::Point&&next<=Tool::Trim)||drawingCommand())selected.clear();
        if(((tool==Tool::Balloon||tool==Tool::Arrow)&&!doc.canInsertBlock())||((tool==Tool::Hatch||ellipseCommand())&&!doc.modern)){
            choose(Tool::Select);status->setText(tr("This command needs a modern DXF file."));return;
        }
        for(auto it=actions.cbegin();it!=actions.cend();++it)it.value()->setChecked(it.key()==tool);
        if(tool==Tool::Offset&&(selected.size()!=1||!canOffset(doc.shapes.value(*selected.cbegin()))))selected.clear();
        setCursor(Qt::ArrowCursor);
        if(tool==Tool::Extend||rounding()||tool==Tool::Measure)selected.clear();
        if(tool==Tool::Align&&(selected.size()!=1||doc.shapes.value(*selected.cbegin()).kind!=Kind::Line))selected.clear();
        if(modifyCommand()||tool==Tool::Align||usesPointInputs()||(tool>=Tool::Offset&&tool<=Tool::Array))openCommand();
        if(tool==Tool::Dimension&&doc.modern)startDimension();
        if(seed&&options)commandPoint(*seed);
        inserting={};blockPreview={};
        paperPanel->setVisible(tool==Tool::Frame||tool==Tool::Title);
        titlePanel->setVisible(tool==Tool::Title);
        updateLayerButton();hint();setFocus();
        if(tool==Tool::Text){options->word->setFocus();options->word->selectAll();}
        if(tool==Tool::Frame||tool==Tool::Title)templatePreview();
        if(tool==Tool::Insert)pickBlock();
        if(tool==Tool::Equation) {
            const auto layer=doc.layers.value(doc.current);
            if(!doc.modern||!layer.visible||layer.locked) {
                choose(Tool::Select);
                status->setText(doc.modern?tr("Unlock and show the layer first."):tr("This command needs a modern DXF file."));
                return;
            }
            showDialog(new EquationCurveDialog(window(),wankel_equation(),[this](const auto& equation) {
                const auto curve=sketcher::equation_geometry(equation);
                Shape s{Kind::Spline,{}};
                s.layer=doc.current;
                s.color=colors->currentData().toInt();
                s.degree=curve.degree;
                for(auto p:curve.poles)s.points<<QPointF(p.x,p.y);
                for(double k:curve.knots)s.knots<<k;
                commit({{doc.next++,s}},{},false);
            },true,prefs.translations,prefs.resolved_paths.value("SketchEquations")));
        }
        if(mechanicalBlock())generateBlock();
    }
    QString measuredLength(double value)const{
        return locale().toString(value,'f',3)+(doc.units==4?" mm":doc.units==1?" in":"");
    }
    QString inspectCurve(const Shape& curve)const{
        const bool circle=curve.kind==Kind::Circle;
        if(!circle&&curve.kind!=Kind::Line&&curve.kind!=Kind::Polyline&&curve.kind!=Kind::Arc)return {};
        double total=0;
        for(const auto& part:primitives(curve))
            total+=part.kind==Kind::Line?length(part.points[1]-part.points[0]):
                part.radius*qDegreesToRadians(circle?360.:part.span);
        auto result=tr("Délka")+" "+measuredLength(total);
        if(circle||curve.kind==Kind::Arc)
            result=tr("Poloměr")+" "+measuredLength(curve.radius)+"    "+tr("Průměr")+" "+
                measuredLength(2*curve.radius)+"    "+result;
        return result;
    }
    QString measurement(QPointF p)const{
        const auto d=p-clicks.first();
        if(clicks.size()==1&&length(d)<1.e-8)
            return measuredEntity.isEmpty()?tr("Pick the next point."):measuredEntity;
        return tr("Vzdálenost")+" "+measuredLength(length(d))+"    ΔX "+measuredLength(d.x())+
            "    ΔY "+measuredLength(d.y())+"    "+tr("Úhel")+" "+
            locale().toString(qRadiansToDegrees(std::atan2(d.y(),d.x())),'f',3)+"°";
    }
    bool geometryInput(Qt::KeyboardModifiers modifiers={})const{
        if(!options||paste||usesPointInputs()||modifyCommand())return false;
        return tool==Tool::Align||options->active==Input::Selection||box||
               (tool!=Tool::Offset&&(modifiers&(Qt::ControlModifier|Qt::ShiftModifier)));
    }
    int geometryHit(QPointF p)const{
        const int id=pick(p);
        if(id<0)return -1;
        const auto& shape=*doc.shapes.constFind(id);
        if(tool==Tool::Align&&shape.kind!=Kind::Line)return -1;
        if(tool==Tool::Offset&&!canOffset(shape))return -1;
        return id;
    }
    bool groupCommand()const{return tool==Tool::Delete||tool==Tool::Explode;}
    bool modifyCommand()const{return groupCommand()||tool==Tool::Extend||tool==Tool::Trim||tool==Tool::Split||rounding();}
    struct ModifyDraft {
        int first=-1,second=-1,hover=-1;
        QPointF a,b;
        QList<Shape> boundary;
        Items extensions;
        // Only picked source segments need parameters. Keep the pick within
        // each interval so changing the boundary can re-evaluate the selection.
        struct Cut {QList<double> stops;QMap<int,double> picks;};
        QMap<int,QMap<int,Cut>> cuts;
        std::optional<QPointF> stroke;
        SplitPick start;
        std::optional<std::pair<Shape,Shape>> split;
    } action;
    double lastCornerSize=5.;
    int modifyHit(QPointF p)const{
        if(tool==Tool::Split&&options->active!=Input::Base)return -1;
        QList<int> hits;pick(p,&hits);
        for(int id:hits){
            const auto kind=doc.shapes.constFind(id)->kind;
            if(tool==Tool::Explode&&!canExplode(kind))continue;
            if(tool==Tool::Split&&kind!=Kind::Line&&kind!=Kind::Circle&&kind!=Kind::Arc&&
               kind!=Kind::Spline&&kind!=Kind::Ellipse&&kind!=Kind::Polyline)continue;
            if(tool==Tool::Trim){
                if(options->active==Input::Base&&id==action.first)continue;
                if(kind!=Kind::Line&&kind!=Kind::Circle&&kind!=Kind::Arc&&kind!=Kind::Polyline&&kind!=Kind::Spline&&
                   !(options->active==Input::End&&kind==Kind::Block))continue;
            }
            if(rounding()&&(kind!=Kind::Line||id==(options->active==Input::Base?action.second:action.first)))continue;
            if(tool==Tool::Extend&&options->active!=Input::Base&&id==action.first)continue;
            return id;
        }
        return -1;
    }
    void syncModify(){
        auto& d=*options;
        const auto count=[](qsizetype n){return n?QString::number(n):QString{};};
        const auto label=[&](int id){return id<0?QString{}:doc.shapes.value(id).layer+"   #"+QString::number(id);};
        if(d.deletion)d.deletion->sync(selected);
        else if(groupCommand())d.reference(Input::Selection,count(selected.size()));
        else if(tool==Tool::Split){
            d.reference(Input::Base,label(action.first));
            d.reference(Input::End,d.last?QString("%1 ; %2").arg(d.last->x(),0,'g',9).arg(d.last->y(),0,'g',9):QString{});
        }
        else if(tool==Tool::Trim){
            qsizetype n=0;
            for(const auto& target:std::as_const(action.cuts))for(const auto& cut:target)n+=cut.picks.size();
            d.reference(Input::Base,count(n));
            d.reference(Input::End,label(action.first));
        }
        else{
            d.reference(Input::Base,label(action.first));
            d.reference(Input::End,rounding()?label(action.second):count(action.extensions.size()));
        }
        hint();update();
    }
    void armModify(Input slot,bool clear){
        if(clear){
            if(groupCommand())selected.clear();
            else if(tool==Tool::Split){
                if(slot==Input::Base)action.first=-1;
                action.split.reset();options->last.reset();
            }
            else if(tool==Tool::Trim){
                if(slot==Input::Base)action.cuts.clear();
                else{setTrimBoundary(-1,{});slot=Input::Base;}
            }
            else if(slot==Input::Base){
                action.first=-1;
                if(tool==Tool::Extend){action.boundary.clear();action.extensions.clear();}
            }else{action.second=-1;action.extensions.clear();}
        }
        if(tool==Tool::Split&&action.first<0)slot=Input::Base;
        action.hover=-1;action.stroke.reset();options->active=slot;syncModify();setFocus();
    }
    std::optional<Corner> pendingCorner(bool hover)const{
        const bool replaceFirst=hover&&options->active==Input::Base;
        const int a=replaceFirst?action.hover:action.first;
        const bool replaceSecond=hover&&options->active==Input::End;
        const int b=replaceSecond?action.hover:action.second;
        if(a<0||b<0||a==b)return {};
        return makeCorner(doc.shapes.value(a),replaceFirst?cursor:action.a,doc.shapes.value(b),replaceSecond?cursor:action.b,
                          options->distance->value(),tool==Tool::Fillet);
    }
    QString submitModify(){
        if(groupCommand()){
            if(selected.empty())return tr("Select geometry first.");
            if(tool==Tool::Explode)return explode();
            commit({},selected,false);selected.clear();
        }else if(tool==Tool::Split){
            if(action.first<0)return tr("Select geometry first.");
            if(!action.split)return tr("Pick a split point on the selected curve.");
            commit({{action.first,action.split->first},{doc.next++,action.split->second}},{},false);
        }else if(rounding()){
            const auto result=pendingCorner(false);
            if(!result)return tr("The corner does not fit. Change the size or select another line.");
            lastCornerSize=options->distance->value();
            commit({{action.first,result->first},{action.second,result->second},{doc.next++,result->join}},{},false);
        }else if(tool==Tool::Extend){
            if(action.extensions.empty())return tr("Pick the ends to extend to the boundary.");
            commit(action.extensions,{},false);
        }else{
            if(action.cuts.empty())return tr("Pick a line, arc, circle or spline with intersections.");
            saveTrim();
        }
        return {};
    }
    void modifyPoint(QPointF p){
        auto& d=*options;
        if(tool==Tool::Split){
            if(d.active==Input::None)return;
            const bool selecting=d.active==Input::Base;
            const int id=selecting?modifyHit(p):action.first;
            if(id<0)return;
            const auto& source=*doc.shapes.constFind(id);
            try{
                const auto pick=splitPick(source,p,7./zoom);
                if(!pick){status->setText(tr("Pick a split point on the selected curve."));return;}
                if(selecting){
                    action.first=id;action.start=*pick;d.last.reset();action.split.reset();
                    d.active=Input::End;
                }else{
                    auto pieces=splitCurve(source,action.start,*pick);
                    if(!pieces){status->setText(tr("Choose a different point. Both pieces must have length."));return;}
                    action.split=std::move(pieces);d.last=pick->point;d.active=Input::None;
                }
            }catch(const std::exception&){status->setText(tr("Choose a different point. Both pieces must have length."));return;}
            action.hover=-1;syncModify();return;
        }
        if(tool==Tool::Trim&&d.active!=Input::End){
            if(d.active!=Input::Base)return;
            const int id=modifyHit(p);
            if(id<0)return;
            const auto parts=primitives(*doc.shapes.constFind(id));
            int nearest=-1;double best=7./zoom,parameter=0.;
            for(int i=0;i<parts.size();++i){
                const double t=trimParameter(parts[i],p),dist=length(parts[i].at(t)-p);
                if(dist<best){best=dist;nearest=i;parameter=t;}
            }
            if(nearest<0||!selectCut(id,parts,nearest,parameter,true)){
                status->setText(tr("Pick a line, arc, circle or spline with intersections."));return;
            }
        }else{
            const int id=modifyHit(p);
            if(id<0)return;
            if(groupCommand()){
                if(!selected.remove(id))selected.insert(id);
            }else if(rounding()){
                if(action.first<0||d.active==Input::Base){action.first=id;action.a=p;}
                else{action.second=id;action.b=p;}
                d.active=action.second<0?Input::End:Input::None;
            }else if(tool==Tool::Trim||action.first<0||d.active==Input::Base){
                QList<Shape> edges;
                for(const auto& part:doc.expand(doc.shapes.value(id)))if(doc.layers.value(part.layer).visible)
                    for(const auto& edge:primitives(part))
                        if(edge.kind==Kind::Line||edge.kind==Kind::Arc||edge.kind==Kind::Circle||
                           (tool==Tool::Trim&&edge.kind==Kind::Spline))edges<<edge;
                if(edges.empty())return;
                if(tool==Tool::Trim){setTrimBoundary(id,std::move(edges));d.active=Input::Base;}
                else{
                    action.boundary=std::move(edges);action.extensions.clear();action.first=id;
                    d.active=Input::End;
                }
            }else{
                const auto source=action.extensions.value(id,doc.shapes.value(id));
                const auto extended=extendTo(source,p,action.boundary);
                if(!extended){status->setText(tr("No intersection in this direction."));return;}
                action.extensions[id]=*extended;
            }
        }
        action.hover=-1;syncModify();
        if(rounding()&&action.second>=0&&!pendingCorner(false))
            status->setText(tr("The corner does not fit. Change the size or select another line."));
    }
    void setupModify(CommandDialog* d){
        if(groupCommand()){
            d->active=Input::Selection;
            if(tool==Tool::Explode){
                selected.removeIf([this](int id){return !canExplode(doc.shapes.value(id).kind);});
                d->addInput(Input::Selection,tr("Geometrie"));
            }else{
                d->deletion->exclude=[this](int id){
                    selected.remove(id);armModify(Input::Selection,false);
                };
                d->deletion->inspect=d->inspect;
                connect(d,&QDialog::finished,d,[d]{d->deletion->exclude={};d->deletion->inspect={};});
            }
        }else{
            d->active=Input::Base;
            if(tool==Tool::Trim){
                d->addInput(Input::Base,tr("Ořezat"));
                d->addInput(Input::End,tr("Hranice"));
            }
            else if(tool==Tool::Split){d->addInput(Input::Base,tr("Geometrie"));d->addInput(Input::End,tr("Split point"));}
            else if(tool==Tool::Extend){d->addInput(Input::Base,tr("Hranice"));d->addInput(Input::End,tr("Geometrie"));}
            else{
                d->addInput(Input::Base,tr("Úsečka")+" 1");d->addInput(Input::End,tr("Úsečka")+" 2");
                d->distance=d->number("dxfCornerSize",tool==Tool::Fillet?tr("Radius"):tr("Vzdálenost"),.000001,lastCornerSize);
                d->distance->setSuffix(doc.units==4?" mm":doc.units==1?" in":"");
            }
        }
        d->arm=[this](Input input,bool clear){armModify(input,clear);};
        d->changed=[this](QDoubleSpinBox*){syncModify();};
        d->confirm=[this]{return submitModify();};
        d->set_initial_size({458,d->deletion?0:rounding()?270:groupCommand()?185:225});
        syncModify();
    }
    void hint(){
        QString msg;
        switch(tool){
        case Tool::Delete:msg=selected.empty()?tr("Select geometry first."):tr("Objects to delete: %1").arg(selected.size());break;
        case Tool::Explode:msg=tr("Select a polyline, dimension or block to explode.");break;
        case Tool::Hatch:msg=tr("Pick a point inside a closed contour.");break;
        case Tool::Arrow:msg=tr("Pick the arrow tip, then the end of the line.");break;
        case Tool::Balloon:msg=tr("Pick the arrow tip and the balloon center.");break;
        case Tool::Point:msg=tr("Pick a point.");break;
        case Tool::Text:msg=tr("Enter text and pick its insertion point.");break;
        case Tool::Frame:case Tool::Title:msg=tr("Pick the lower right paper corner.");break;
        case Tool::Align:msg=tr("Select a line.");break;
        case Tool::Extend:msg=action.boundary.empty()?tr("Select the boundary."):tr("Pick the ends to extend to the boundary.");break;
        case Tool::Rotate:msg=selected.empty()?tr("Select geometry first."):clicks.empty()?tr("Pick the rotation center."):
            options&&options->aiming?tr("Pick the target direction."):tr("Enter an angle or pick a grab point.");break;
        case Tool::Select:msg=tr("Select geometry. Drag a grip to edit. Delete removes the selection.");break;
        case Tool::Circle:msg=clicks.empty()?tr("Pick the center."):tr("Pick the radius.");break;
        case Tool::Spline:case Tool::Interpolation:msg=tr("Pick points. Enter or middle click finishes.");break;
        case Tool::Arc:msg=clicks.empty()?tr("Pick the center."):clicks.size()==1?
            tr("Oblouk skici: určete počáteční bod."):tr("Oblouk skici: určete koncový bod; RMB přepíná směr.");break;
        case Tool::Ellipse:case Tool::EllipticalArc:
            msg=clicks.empty()?tr("Pick the center."):clicks.size()==1?tr("Elipsa skici: určete konec hlavní poloosy."):
                clicks.size()==2?tr("Elipsa skici: určete délku vedlejší poloosy."):
                clicks.size()==3?tr("Eliptický oblouk: určete počáteční bod na elipse."):
                options&&options->clockwise?tr("Eliptický oblouk: určete koncový bod ve směru hodinových ručiček; RMB přepíná směr."):
                tr("Eliptický oblouk: určete koncový bod proti směru hodinových ručiček; RMB přepíná směr.");break;
        case Tool::ThreePointArc:msg=clicks.empty()?tr("Oblouk třemi body: určete začátek. Escape příkaz zruší."):
            clicks.size()==1?tr("Oblouk třemi body: určete konec."):tr("Oblouk třemi body: určete průchozí bod.");break;
        case Tool::Polyline:msg=clicks.empty()?tr("Pick the first point."):options&&options->tangent?
            tr("Lomená čára: následující část bude tečný oblouk. RMB přepíná úsečku."):
            tr("Lomená čára: následující část bude úsečka. RMB přepíná oblouk.");break;
        case Tool::Dimension:
            msg=placingDimension()?tr("Place the dimension. Right-click flips the arrows."):
                tr("Pick two points, two lines, a circle or an arc. Shift picks points only.");break;
        case Tool::Fillet:case Tool::Chamfer:
            msg=action.first<0?tr("Set the size and pick the first line on the side to keep."):
                tr("Pick the second line on the side to keep.");break;
        case Tool::Measure:
            msg=clicks.empty()?tr("Pick the first point."):measurement(clicks.size()==1?cursor:clicks.back());break;
        case Tool::Offset:
            msg=selected.isEmpty()?tr("Set the distance and pick a line, circle, arc or straight polyline."):
                tr("Click on the side for the offset copy.");
            break;
        case Tool::Trim:msg=options&&options->active==Input::End?tr("Select the boundary."):
            tr("Click the part to remove between intersections.");break;
        case Tool::Split:msg=options&&options->active==Input::Base?
            tr("Select a curve. On a closed curve this sets the first split point."):
            tr("Pick a split point on the selected curve.");break;
        case Tool::Gear:case Tool::Sprocket:case Tool::Keyway:case Tool::StraightSpline:case Tool::Section:msg=tr("Pick the block insertion point.");break;
        case Tool::Insert:msg=clicks.empty()?tr("Choose a block and pick its insertion point."):
            tr("Pick a second point or enter the rotation angle in degrees.");break;
        case Tool::Move:case Tool::Copy:case Tool::Mirror:case Tool::Array:case Tool::Scale:
            if(!paste&&selected.empty())msg=tr("Select geometry first.");
            else if(tool==Tool::Copy&&!paste&&options&&options->first&&!options->last)
                msg=tr("Pick the destination or press OK to copy with this base point.");
            else if(tool==Tool::Mirror)msg=tr("Pick two points on the mirror axis.");
            else if(tool==Tool::Scale)msg=tr("Set the scale factor and pick the base point.");
            else if(circularArray())msg=clicks.empty()?tr("Pick the center."):
                !singlePoint()&&!options->last?tr("Pick the base point."):tr("Total angle");
            else if(tool==Tool::Array)msg=tr("Pick two points to define column and row spacing.");
            else msg=clicks.empty()?tr("Pick the base point."):tr("Pick the destination.");
            break;
        default:msg=clicks.empty()?tr("Pick the first point."):tr("Pick the next point.");break;
        }
        if(tool==Tool::Measure&&options){
            QString report=measuredEntity;
            if(clicks.size()==2||(clicks.size()==1&&options->active==Input::End&&length(cursor-clicks.first())>1.e-8)){
                if(!report.isEmpty())report+="\n";
                report+=QString(msg).replace("    ","\n");
            }else if(clicks.size()==1&&options->active!=Input::End)msg=measuredEntity;
            options->measurement->setText(report.isEmpty()?msg:report);
        }else if(options&&options->active==Input::None&&!options->aiming)msg=tr("Confirm the preview or adjust the values.");
        status->setText(msg);
    }
    void paintDrawing(QPainter&,int margin);
    void paintEvent(QPaintEvent*) override;
    void hideEvent(QHideEvent* e)override{background={};panAlternate={};QWidget::hideEvent(e);}
    void mousePressEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override{
        if(tool==Tool::Select&&e->button()==Qt::LeftButton){
            const int id=pick(world(e->position()),nullptr,true);
            if(id>=0&&properties(id))return;
        }
        QWidget::mouseDoubleClickEvent(e);
    }
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    int pick(QPointF p,QList<int>* hits=nullptr,bool preferSelected=false) const;
    QPointF locate(QPointF p,Qt::KeyboardModifiers modifiers={});
    QList<Shape> draft(QList<QPointF> points) const;
    Items transformed(QPointF p,bool preview) const;
    void point(QPointF p);
    void finish();
    bool selectCut(int id,const QList<Shape>& parts,int index,double parameter,bool toggle);
    void setTrimBoundary(int id,QList<Shape> edges);
    void saveTrim();
    void sweepCut(QPointF p);
    const std::optional<Shape>& offsetAt(QPointF side){
        const int id=*selected.cbegin();
        const auto& s=*doc.shapes.constFind(id);
        const double distance=options->distance->value()*offsetSide(s,side);
        if(id!=offsetId||distance!=cachedDistance){
            offsetId=id;cachedDistance=distance;
            offsetCopy=offsetShape(s,distance);
        }
        return offsetCopy;
    }
};

// Keep mode buttons on the top right even on narrow screens. Wrap the
// drawing settings as two groups instead of widening the application.
class DxfToolRows final:public QWidget {
    QBoxLayout* rows=new QHBoxLayout(this);
public:
    QHBoxLayout* first=new QHBoxLayout;
    QHBoxLayout* second=new QHBoxLayout;
    DxfToolRows(){
        rows->setContentsMargins(0,0,0,0);rows->setSpacing(3);
        rows->setSizeConstraint(QLayout::SetNoConstraint);
        for(auto* row:{first,second}){row->setSpacing(3);rows->addLayout(row);}
        rows->setStretch(1,1);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    }
    QSize minimumSizeHint()const override{return first->minimumSize().expandedTo(second->minimumSize());}
    void resizeEvent(QResizeEvent* e)override{
        const int required=first->minimumSize().width()+second->minimumSize().width()+rows->spacing();
        const auto dir=width()<required?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight;
        if(dir!=rows->direction()){
            rows->setDirection(dir);
            first->setStretch(first->count()-1,dir==QBoxLayout::TopToBottom?1:0);
            rows->setStretch(1,dir==QBoxLayout::TopToBottom?0:1);
            updateGeometry();
        }
        QWidget::resizeEvent(e);
    }
};

void DxfEditor::Impl::buildUi(){
    auto* layout=new QVBoxLayout(&tab);layout->setSpacing(3);layout->setContentsMargins(2,2,2,2);
    auto* strip=new QHBoxLayout;layout->addLayout(strip);
    auto* toolRows=new DxfToolRows;
    strip->addWidget(toolRows,1);
    auto* bar=toolRows->first;
    const auto toggleStyle=QStringLiteral("QToolButton{padding:4px 10px}QToolButton:checked{background:#00cff5;color:#092332}");
    auto* gear=new QToolButton;gear->setObjectName("dxfSettings");
    gear->setIcon(resource_icon("settings"));gear->setToolTip(tr("DXF settings"));
    connect(gear,&QToolButton::clicked,this,[this]{configure();});bar->addWidget(gear);
    auto* fitButton=new QToolButton;fitButton->setObjectName("dxfFit");
    fitButton->setIcon(resource_icon("view-fit"));fitButton->setToolTip(tr("Přizpůsobit pohled"));
    connect(fitButton,&QToolButton::clicked,this,[this]{fit();});bar->addWidget(fitButton);
    bar->addWidget(new QLabel(tr("Scale")));
    sheetScale=new QComboBox;sheetScale->setObjectName("dxfSheetScale");sheetScale->setEditable(true);
    sheetScale->setInsertPolicy(QComboBox::NoInsert);sheetScale->setMinimumWidth(86);
    sheetScale->addItems({"1:1","2:1","5:1","10:1","20:1","1:2","1:5","1:10","1:20","1:25","1:50","1:100"});
    bar->addWidget(sheetScale);
    format=new QComboBox;format->setObjectName("dxfFormat");format->addItems({"A4","A3","A2","A1","A0"});
    bar->addWidget(format);
    showFormat=new QToolButton;showFormat->setObjectName("dxfShowFormat");showFormat->setCheckable(true);
    showFormat->setStyleSheet(toggleStyle);
    showFormat->setText(tr("Show format"));bar->addWidget(showFormat);
    connect(showFormat,&QToolButton::toggled,this,[this]{fit();});
    connect(format,&QComboBox::currentIndexChanged,this,[this]{if(showFormat->isChecked())fit();});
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
    bar->addStretch(0);
    bar=toolRows->second;
    const auto toggle=[&](QString text,QString id,bool on){
        auto* b=new QToolButton;b->setObjectName(id);b->setText(text);b->setCheckable(true);b->setChecked(on);
        b->setStyleSheet(toggleStyle);
        bar->addWidget(b);return b;
    };
    ortho=toggle(tr("Ortho")+"  F8","dxfOrtho",prefs.dxf_ortho);
    snap=toggle(tr("Object snaps")+"  F9","dxfSnap",prefs.dxf_snap);
    auto* styleLabel=new QLabel(tr("Dimension style"));bar->addWidget(styleLabel);
    styles=new BelowCombo;styles->setObjectName("dxfStyles");styles->setMinimumWidth(110);
    styles->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    auto* list=new QTableView(styles);list->verticalHeader()->hide();list->setShowGrid(false);
    list->setSelectionBehavior(QAbstractItemView::SelectRows);list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    styles->setModel(new QStandardItemModel(styles));styles->setView(list);
    bar->addWidget(styles);
    connect(styles,&QComboBox::currentIndexChanged,this,[this]{update();});
    bar->addWidget(new QLabel(tr("Hatch style")));
    patterns=new BelowCombo;patterns->setObjectName("dxfHatchStyles");
    patterns->addItems({"45°","135°",tr("Crosshatch")});bar->addWidget(patterns);
    patterns->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    patterns->setMinimumContentsLength(12);
    connect(patterns,&QComboBox::currentIndexChanged,this,[this](int index){
        if(index<builtInHatches)return;
        const auto h=hatchStyle(hatches,index);
        hatchLine=h.line;hatchSpacing=h.spacing;
    });
    bar->addStretch();
    auto* selector=new QWidget(&tab);
    auto* modes=application_mode_layout(selector);
    strip->addWidget(selector,0,Qt::AlignRight|Qt::AlignTop);
    auto* group=new QButtonGroup(selector);
    const auto mode=[&](QString id,QString title,QString icon){
        auto* b=new QToolButton(selector);b->setObjectName(id);b->setText(title);
        b->setIcon(resource_icon(icon));b->setCheckable(true);group->addButton(b);
        add_application_mode_button(modes,b);
        return b;
    };
    auto* drafting=mode("dxfDrafting",tr("Drafting"),"drawing");drafting->setChecked(true);
    auto* mechanics=mode("dxfMechanics",tr("MECH"),"mech");
    auto* body=new QHBoxLayout;layout->addLayout(body,1);body->addWidget(this,1);
    auto* right=new QVBoxLayout;body->addLayout(right);
    auto* rail=new QScrollArea;rail->setFrameShape(QFrame::NoFrame);rail->setWidgetResizable(true);
    rail->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* panel=new QWidget;panel->setObjectName("dxfCommands");auto* commands=new QVBoxLayout(panel);
    commands->setContentsMargins(4,0,4,0);commands->setSpacing(1);rail->setWidget(panel);right->addWidget(rail,1);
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
    auto* measure=new QToolButton;measure->setObjectName("dxfMeasure");measure->setCheckable(true);
    measure->setIcon(resource_icon("measure"));measure->setText(tr("Měření"));measure->setToolTip(measure->text());
    measure->setStyleSheet(toggleStyle);
    actions[Tool::Measure]=measure;toolRows->first->insertWidget(toolRows->first->indexOf(fitButton)+1,measure);
    connect(measure,&QToolButton::clicked,this,[this]{choose(Tool::Measure);});
    add(Tool::Point,"Point","sketch-point",tr("Bod"));
    add(Tool::Line,"Line","sketch-segment",tr("Úsečka"));
    add(Tool::Polyline,"Polyline","sketch-polyline",tr("Lomená čára"));
    add(Tool::Rectangle,"Rectangle","sketch-rectangle",tr("Obdélník"));
    add(Tool::Circle,"Circle","sketch-circle",tr("Kružnice"));
    add(Tool::Arc,"Arc","sketch-arc",tr("Oblouk"));
    add(Tool::ThreePointArc,"ThreePointArc","sketch-arc",tr("Oblouk třemi body"));
    add(Tool::Ellipse,"Ellipse","sketch-ellipse",tr("Elipsa"));
    add(Tool::EllipticalArc,"EllipticalArc","sketch-elliptical-arc",tr("Eliptický oblouk"));
    add(Tool::Spline,"Spline","sketch-spline",tr("B-spline"));
    add(Tool::Interpolation,"Interpolation","sketch-spline",tr("Interpolační spline"));
    add(Tool::Equation,"Equation","sketch-spline",tr("Curve by equation"));
    line();
    add(Tool::Trim,"Trim","sketch-trim",tr("Ořezat"));
    add(Tool::Split,"Split","dxf-split",tr("Split"));
    add(Tool::Extend,"Extend","dxf-extend",tr("Extend"));
    add(Tool::Fillet,"Fillet","fillet",tr("Zaoblení"));
    add(Tool::Chamfer,"Chamfer","chamfer",tr("Sražení"));
    add(Tool::Align,"Align","drawing-align",tr("Align line"));
    add(Tool::Offset,"Offset","sketch-offset",tr("Odsazení"));
    add(Tool::Move,"Move","file-move",tr("Move"));
    add(Tool::Copy,"Copy","file-copy",tr("Copy"));
    add(Tool::Mirror,"Mirror","sketch-mirror",tr("Zrcadlit"));
    add(Tool::Rotate,"Rotate","rotation-counterclockwise",tr("Otočit"));
    add(Tool::Scale,"Scale","scale",tr("Scale"));
    add(Tool::Array,"Array","pattern",tr("Pole"));
    add(Tool::Explode,"Explode","dxf-explode",tr("Explode"));
    add(Tool::Delete,"Delete","delete",tr("Delete"));line();
    add(Tool::Dimension,"Dimension","drawing-dimension",tr("Univerzální kóta"));
    add(Tool::Balloon,"Balloon","drawing-balloon",tr("Balloon"));
    add(Tool::Hatch,"Hatch","dxf-hatch",tr("Hatch"));
    add(Tool::Arrow,"Arrow","dxf-arrow",tr("Šipka"));
    add(Tool::Text,"Text","sketch-text",tr("Text"));
    defaultText=prefs.dxf_text_size;
    add(Tool::Frame,"Frame","drawing-format",tr("Drawing frame"));
    add(Tool::Title,"Title","title-block",tr("Title block"));
    for(auto key:{Tool::Frame,Tool::Title})
        actions[key]->setToolTip(actions[key]->text()+"\n"+tr("Edit templates in Drawing formats → DXF. Place both at the lower right paper corner."));
    paperPanel=new QWidget;
    auto* paper=new QVBoxLayout(paperPanel);paper->setContentsMargins(0,0,0,0);
    paperScale=new QDoubleSpinBox;paperScale->setObjectName("dxfPaperScale");
    paperScale->setDecimals(8);paperScale->setRange(.00001,1.e6);paperScale->setValue(1.);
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
    auto applyScale=[this]{
        const auto ratio=sheetScale->currentText().simplified().replace(',','.').remove(' ');
        const auto k=ratioFactor(ratio);
        if(!k){
            sheetScale->setEditText(paperRatio);return;
        }
        sheetScale->setEditText(ratio);
        if(paperRatio==ratio)return;
        const auto old=paperRatio;
        const auto previous=doc.defaults;
        auto next=previous.value_or(settings().defaults);
        next.ratio=ratio;
        const double originalScale=doc.lineScale;
        const double scaled=originalScale*(k/paperFactor);
        auto* edit=new Edit;
        edit->apply=[this,old,ratio,previous,next,originalScale,scaled](bool forward){
            paperRatio=forward?ratio:old;paperFactor=ratioFactor(paperRatio);
            doc.lineScale=forward?scaled:originalScale;
            if(doc.canStoreDefaults())doc.defaults=forward?std::optional(next):previous;
            sheetScale->setEditText(paperRatio);paperScale->setValue(paperFactor);
            fields["&sheet.scale"]->setText(paperRatio);
            selectStyle(styles->currentText());
            if(showFormat->isChecked())fit();
            update();
        };
        stack.push(edit);
    };
    connect(sheetScale,&QComboBox::activated,this,applyScale);
    connect(sheetScale->lineEdit(),&QLineEdit::editingFinished,this,applyScale);
    for(auto* selector:{format,language})connect(selector,&QComboBox::currentIndexChanged,this,[this]{templatePreview();});
    connect(paperScale,&QDoubleSpinBox::valueChanged,this,[this]{templatePreview();});
    paper->addWidget(titlePanel);commands->addWidget(paperPanel);
    add(Tool::Insert,"Insert","title-block",tr("Insert block"));
    line();
    connect(button("Pdf","export-pdf",tr("Export PDF")),&QToolButton::clicked,this,[this]{
        if(doc.unhandled&&QMessageBox::question(window(),tr("Export PDF"),
            tr("This drawing contains hidden unsupported records. Continue with visible geometry only?"))!=QMessageBox::Yes)return;
        const QFileInfo info(file);
        auto path=save_file(window(),tr("Export PDF"),info.dir().filePath(info.completeBaseName()+".pdf"),
                            tr("PDF (*.pdf)"),"pdf",prefs.translations);
        if(path.isEmpty())return;
        if(!path.endsWith(".pdf",Qt::CaseInsensitive))path+=".pdf";
        if(!tab.exportPdf(path))QMessageBox::warning(window(),tr("Export PDF"),tr("Could not write the PDF."));
    });
    commands->addStretch();
    auto* mechPanel=new QWidget;right->addWidget(mechPanel,1);
    commands=new QVBoxLayout(mechPanel);commands->setContentsMargins(4,0,4,0);
    add(Tool::Gear,"Gear","mech",tr("Spur gear"));
    add(Tool::Sprocket,"Sprocket","mech",tr("Roller chain sprocket"));
    add(Tool::Keyway,"Keyway","keyway",tr("Drážka pro pero"));
    add(Tool::StraightSpline,"StraightSpline","mech-spline",tr("Straight-sided spline"));
    add(Tool::Section,"Section","sketch",tr("Profile section"));
    commands->addStretch();
    const auto width=std::max(std::clamp(panel->sizeHint().width()+24,190,290),mechPanel->sizeHint().width());
    rail->setFixedWidth(width);mechPanel->setFixedWidth(width);mechPanel->hide();
    connect(mechanics,&QToolButton::toggled,this,[this,mechPanel,rail](bool active){
        choose(Tool::Select);rail->setVisible(!active);mechPanel->setVisible(active);
    });
    auto* bottom=new QHBoxLayout;layout->addLayout(bottom);

    status=new QLabel;status->setObjectName("dxfStatus");status->setTextFormat(Qt::PlainText);status->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);bottom->addWidget(status,1);
    coordinates=new QLabel;bottom->addWidget(coordinates);
    entry=new CommandLine;bottom->addWidget(entry);
    entry->escape=[this]{if(!pending){selected.clear();choose(Tool::Select);}};
    for(const auto& [id,aliases]:std::initializer_list<std::pair<QString,QString>>{
        {"Select","SEL SELECT"},{"Point","PO POINT"},{"Arrow","ARROW"},{"Line","L LINE"},{"Polyline","PL PLINE POLYLINE"},
        {"Rectangle","REC RECT RECTANGLE"},{"Circle","C CIRCLE"},{"Arc","A ARC"},{"ThreePointArc","ARC3 3PA"},{"Ellipse","EL ELLIPSE"},{"EllipticalArc","EA ELLIPTICALARC"},
        {"Spline","SPL SPLINE"},{"Interpolation","SPLFIT INTERPOLATE"},{"Trim","TR TRIM"},{"Split","SPLIT"},{"Extend","EX EXTEND"},{"Align","AL ALIGN"},{"Offset","O OFFSET"},
        {"Fillet","F FILLET"},{"Chamfer","CHA CHAMFER"},{"Measure","DI DIST MEASURE"},
        {"Move","M MOVE"},{"Copy","CO COPY"},{"Mirror","MI MIRROR"},{"Rotate","RO ROTATE"},
        {"Scale","SC SCALE"},{"Array","AR ARRAY"},{"Explode","X EXPLODE"},{"Delete","E ERASE DELETE"},
        {"Dimension","DIM DIMENSION"},{"Balloon","BAL BALLOON"},{"Hatch","H HATCH"},
        {"Text","T TEXT"},{"Frame","FRAME"},{"Title","TITLE"},{"Insert","I INSERT BLOCK"},
        {"Pdf","PDF"},{"Fit","Z FIT ZOOM"},{"Ortho","ORTHO"},{"Snap","OSNAP SNAP"}})
        entry->bind(tab.findChild<QToolButton*>("dxf"+id),aliases);
    connect(entry,&QLineEdit::returnPressed,this,[this]{
        if(pending){pending->raise();return;}
        const auto input=entry->text().trimmed();
        if(input.isEmpty()){
            if(options&&options->active==Input::None)options->buttons()->button(QDialogButtonBox::Ok)->click();
            else finish();
            return;
        }
        if(entry->invoke(input))return;
        auto str=input;
        const bool relative=str.startsWith('@');if(relative)str.remove(0,1);
        auto pair=str.split(';');
        if(pair.size()==1&&!relative&&clicks.size()==1&&(tool==Tool::Insert||tool==Tool::Circle)){
            if(tool==Tool::Insert&&str.endsWith("°"))str.chop(1);
            bool ok=false;const double value=str.replace(',','.').toDouble(&ok);
            if(ok&&std::isfinite(value)&&(tool==Tool::Insert||value>0)){
                entry->remember(input);
                if(tool==Tool::Insert)placeBlock(value);
                else point(clicks[0]+QPointF(value,0));
                return;
            }
        }
        if(pair.size()==2&&tool!=Tool::Select){
            bool a,b;const double x=pair[0].replace(',','.').toDouble(&a),y=pair[1].replace(',','.').toDouble(&b);
            if(a&&b&&std::isfinite(x)&&std::isfinite(y)){
                entry->remember(input);
                point(QPointF(x,y)+(relative&&!clicks.empty()?clicks.back():QPointF{}));return;
            }
        }
        entry->selectAll();status->setText(tr("Unknown command or invalid value."));
    });
    choose(Tool::Select);
}

void DxfEditor::Impl::layerMenu(){
    auto* menu=layers->menu();menu->clear();
    auto* widget=new QWidget(menu);auto* list=new QVBoxLayout(widget);list->setContentsMargins(6,5,6,5);
    const auto display=displayedLayer();
    for(auto it=doc.layers.cbegin();it!=doc.layers.cend();++it){
        const auto key=it.key();
        auto* row=new QHBoxLayout;list->addLayout(row);
        auto* visible=new QCheckBox;visible->setObjectName("dxfVisible_"+key);visible->setChecked(it->visible);visible->setToolTip(tr("Visible"));
        auto* locked=new QCheckBox(tr("Locked"));locked->setObjectName("dxfLocked_"+key);locked->setChecked(it->locked);
        auto* name=new QPushButton(layerCaption(key));name->setObjectName("dxfLayer_"+key);
        name->setCheckable(true);name->setChecked(key==display);
        auto* aci=layerColour(*it);
        auto* weight=layerPen(it->weight,doc.canWeight);weight->setObjectName("dxfWeight_"+key);
        connect(weight,&QComboBox::activated,this,[this,key,weight]{
            auto l=doc.layers.value(key);l.weight=weight->currentData().toInt();changeLayer(key,l,false);
        });
        row->addWidget(visible);row->addWidget(name,1);row->addWidget(aci);row->addWidget(weight);row->addWidget(locked);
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
        if(!validLayer(key,doc.layers))return;
        changeLayer(key,Layer{},true);menu->close();setFocus();
    });
    auto* panel=new QWidgetAction(menu);
    auto* scroll=new QScrollArea;scroll->setWidget(widget);scroll->setWidgetResizable(true);
    scroll->setFixedSize(std::clamp(widget->sizeHint().width()+30,320,720),std::min(400,widget->sizeHint().height()+8));
    panel->setDefaultWidget(scroll);menu->addAction(panel);
}
int DxfEditor::Impl::pick(QPointF p,QList<int>* hits,bool preferSelected)const{
    int first=-1,inside=-1;
    const double r=6/zoom;
    QPainterPathStroker pen;pen.setWidth(2*r);
    auto it=cache.cend();
    while(it!=cache.cbegin()){
        --it;
        if(!it->box.adjusted(-r,-r,r,r).contains(p)||!enabled(*doc.shapes.constFind(it.key())))continue;
        // A double click in a blank title/BOM cell can open its table as well.
        if(inside<0&&preferSelected&&it->box.contains(p)){
            const auto& s=*doc.shapes.constFind(it.key());
            if(!s.attributes.empty()&&(s.name.startsWith("ZE-BOM-")||s.name.startsWith("ZE-TITLE-"))){
                const auto local=s.blockTransform({}).inverted().map(p);
                const auto& def=*doc.blocks.constFind(s.name);
                QRectF frame;
                for(const auto& part:def.members)if(part.kind==Kind::Line)
                    for(auto point:part.points)frame|=QRectF(point,QSizeF(1.e-8,1.e-8));
                if(frame.contains(local+def.base))inside=it.key();
            }
        }
        if(doc.shapes.constFind(it.key())->kind==Kind::Point){
            if(length(p-doc.shapes.constFind(it.key())->points[0])>r)continue;
        }else if(!it->filled.contains(p)&&!pen.createStroke(it->path).contains(p)&&
            std::none_of(it->texts.cbegin(),it->texts.cend(),[&](const Shape& t){
                return length(p-t.points[0])<t.radius*std::max(1.,t.name.size()*.4);
            }))continue;
        if(preferSelected&&selected.contains(it.key()))return it.key();
        if(first<0)first=it.key();
        if(hits)hits->append(it.key());
        else if(!preferSelected||selected.isEmpty())break;
    }
    return first<0?inside:first;
}
QPointF DxfEditor::Impl::locate(QPointF p,Qt::KeyboardModifiers modifiers){
    snapped=false;tangentStart.reset();
    if(geometryInput(modifiers))return p;
    if((modifyCommand()&&!(tool==Tool::Split&&options->active==Input::End))||tool==Tool::Hatch||tool==Tool::Offset||tool==Tool::Align)return p;
    if(dragging&&grip>=2){
        const auto& s=*doc.shapes.constFind(active);
        if(s.kind==Kind::Dimension&&(grip>=3||s.dimensionKind!=DimKind::Linear))return p;
    }
    const auto anchor=dragging?dragBase:clicks.value(clicks.size()-1);
    // The rectangle's second pick is a diagonal, not an edge direction.
    const bool orthogonal=ortho->isChecked()&&(dragging||!clicks.empty())&&
        !arcCommand()&&!(tool==Tool::Polyline&&options&&options->tangent)&&
        tool!=Tool::Measure&&tool!=Tool::Dimension&&tool!=Tool::Rectangle&&tool!=Tool::Circle&&tool!=Tool::Rotate;
    const bool horizontal=std::abs(p.x()-anchor.x())>std::abs(p.y()-anchor.y());
    if(orthogonal){if(horizontal)p.setY(anchor.y());else p.setX(anchor.x());}
    mark=SnapMark::Point;
    if(placingDimension()||!snap->isChecked()||(tool==Tool::Select&&!dragging)||tool==Tool::Trim||tool==Tool::Offset)return p;
    const auto aim=p;
    const double r=10/zoom;double best=r;
    const bool endPick=options&&options->first&&options->active!=Input::Base&&!orthogonal;
    const bool straight=endPick&&(tool==Tool::Line||(tool==Tool::Polyline&&!options->tangent));
    const bool adjustStart=straight&&startContact&&startContact->hint==anchor&&
        (tool==Tool::Line||options->chain.points.empty());
    const bool sizePick=endPick&&(tool==Tool::Circle||tool==Tool::Arc);
    double pairScore=std::numeric_limits<double>::infinity();
    std::optional<std::pair<QPointF,QPointF>> contactPair;
    auto offer=[&](QPointF q,SnapMark kind=SnapMark::Point){
        if(orthogonal&&std::abs(horizontal?q.y()-anchor.y():q.x()-anchor.x())>1e-8)return;
        const double distance=length(aim-q);
        if(distance<best||(kind==SnapMark::Intersection&&snapped&&length(p-q)<1.e-8)){
            best=distance;p=q;snapped=true;mark=kind;
        }
    };
    // Ortho can bring the cross-section of a sloping segment under the
    // constrained cursor. Prefer exact discrete targets over this fallback.
    double edgeDistance=r;
    QPointF edgePoint;
    const auto offerSegment=[&](QPointF a,QPointF b){
        const auto d=b-a;
        const double square=QPointF::dotProduct(d,d);
        if(square<1.e-16)return;
        if(straight){
            const double foot=QPointF::dotProduct(anchor-a,d)/square;
            const auto q=a+d*foot;
            if(foot>=0&&foot<=1&&length(q-anchor)>1.e-8)
                offer(q,SnapMark::Normal);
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
    if(snapped&&tool!=Tool::Dimension)return p;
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
            if((tool==Tool::Measure||((tool==Tool::Line||tool==Tool::Polyline)&&options&&!options->first))&&
               (part.kind==Kind::Circle||part.kind==Kind::Arc)){
                if(auto radial=radialDimension(part,aim)){
                    const auto q=radial->points[1];
                    if(const double distance=length(aim-q);distance<edgeDistance){
                        edgeDistance=distance;edgePoint=q;
                    }
                }
            }
            if(straight){
                if(adjustStart)for(auto [a,b]:commonContacts(startContact->curve,part)){
                    const auto score=length(a-anchor)+length(b-aim);
                    if(length(a-anchor)<r&&length(b-aim)<r&&score<pairScore){
                        pairScore=score;contactPair=std::pair{a,b};
                    }
                }
                for(auto q:lineContacts(anchor,part))offer(q,SnapMark::Tangent);
            }else if(sizePick){
                const auto center=*options->first;
                const double radius=tool==Tool::Arc&&options->last&&options->active!=Input::End?
                    length(*options->last-center):-1.;
                for(auto q:radiusContacts(center,part,radius))offer(q,SnapMark::Tangent);
            }else if(endPick&&tool==Tool::Polyline&&options->tangent){
                for(auto q:chainContacts(options->chain,part))offer(q,SnapMark::Tangent);
            }
            if(part.kind==Kind::Spline){
                for(auto fit:part.fitPoints)offer(fit);
                const auto bounds=QPolygonF(part.points).boundingRect().adjusted(-r,-r,r,r);
                if(!bounds.contains(aim))continue;
                offer(part.at(0));offer(part.at(1));offer(part.at(.5));
            }else if(part.kind==Kind::Line){
                offer(part.points[0]);offer(part.points[1]);offer(part.at(.5),SnapMark::Middle);
            }else for(const auto q:part.grips())offer(q);
            if((part.kind==Kind::Line||part.kind==Kind::Circle||part.kind==Kind::Arc||part.kind==Kind::Spline)&&curves.size()<64){
                curves<<part;
            }
        }
    }
    // Cursor motion does not change the intersections. A drag, undo or
    // visibility change replaces the exact primitive list when needed.
    if(curves!=snapCurves){
        snapCurves=std::move(curves);snapCrossings.clear();
        for(int i=1;i<snapCurves.size();++i)for(int j=0;j<i;++j)
            snapCrossings.append(intersections(snapCurves.at(j),snapCurves.at(i)));
    }
    for(auto hit:std::as_const(snapCrossings))offer(hit,SnapMark::Intersection);
    if(!snapped&&edgeDistance<r){p=edgePoint;snapped=true;}
    if(contactPair){
        tangentStart=contactPair->first;p=contactPair->second;snapped=true;mark=SnapMark::Tangent;
    }else if(adjustStart&&mark!=SnapMark::Tangent){
        double nearest=r;
        for(auto q:lineContacts(p,startContact->curve)){
            const auto delta=length(q-anchor);
            if(delta<nearest){nearest=delta;tangentStart=q;snapped=true;mark=SnapMark::Tangent;}
        }
    }
    return p;
}
QList<Shape> DxfEditor::Impl::draft(QList<QPointF> pts)const{
    if(tool==Tool::Dimension&&dimFirst&&((radial()&&pts.size()==2)||(dimSecond&&pts.size()==3))){
        auto result=radial()?radialDimension(dimFirst->curve,pts.last()):
            angularDimension(dimFirst->curve,dimSecond->curve,pts.last());
        if(!result)return {};
        result->layer=targetLayer();result->color=colors->currentData().toInt();
        result->style=dimensionEntry?dimensionEntry->currentStyle():doc.styles.value(styles->currentText());
        result->style.scale*=paperFactor;
        result->arrowFlips=draftFlips;
        return {*result};
    }
    if(pts.size()<2||length(pts[0]-pts[1])<1.e-8)return {};
    const auto a=pts.front(),b=pts[1];
    Shape s{Kind::Line,{a,b}};
    switch(tool){
    case Tool::Rectangle:
        if(std::abs(a.x()-b.x())<1.e-8||std::abs(a.y()-b.y())<1.e-8)return {};
        s.kind=Kind::Polyline;s.closed=true;s.points={a,{b.x(),a.y()},b,{a.x(),b.y()}};break;
    case Tool::Circle:s.kind=Kind::Circle;s.points={a};s.radius=length(b-a);break;
    case Tool::Interpolation:if(!s.interpolate(pts))return {};break;
    case Tool::Spline:s.kind=Kind::Spline;s.degree=std::min(3,int(pts.size()-1));s.points=pts;break;
    case Tool::Dimension:if(pts.size()>2){
        s.kind=Kind::Dimension;s.points=pts;s.arrowFlips=draftFlips;
        const auto axis=sketcher::classify_linear_dimension({a.x(),a.y()},{b.x(),b.y()},{pts[2].x(),pts[2].y()});
        if(axis==sketcher::DimensionKind::DistanceX)s.dimensionAngle=0.;
        if(axis==sketcher::DimensionKind::DistanceY)s.dimensionAngle=90.;
        s.style=dimensionEntry?dimensionEntry->currentStyle():doc.styles.value(styles->currentText());
        s.style.scale*=paperFactor;
    }break;
    default:break;
    }
    s.layer=targetLayer();
    s.color=colors->currentData().toInt();
    if(s.kind==Kind::Polyline&&!doc.modern)return primitives(s);
    return {s};
}
Items DxfEditor::Impl::transformed(QPointF p,bool preview)const{
    Items out;
    if(dragging&&active>=0){
        if(positionTip(doc.shapes.value(active))||arrowLine(doc.shapes.value(active)))return {};
        if(dragArc){
            const auto bounded=radialDimension(*dragArc,p);
            if(!bounded)return {};
            p=bounded->points[1];
        }
        const auto& original=*doc.shapes.constFind(active);
        // A flip without displacement must preserve all witness coordinates.
        auto item=length(p-dragBase)<=1.e-9?std::optional<Shape>(original):original.stretch(grip,p);
        if(item){
            if(item->kind==Kind::Dimension)item->arrowFlips^=draftFlips;
            out.insert(active,*item);
        }
        return out;
    }
    if(tool<Tool::Move||tool>Tool::Array||(!paste&&selected.empty()))return out;
    if(!options||clicks.isEmpty())return out;
    if(singlePoint())p=options->first.value();
    else if(options->last)p=*options->last;
    const auto a=clicks.value(0),d=p-a;
    const bool polar=circularArray();
    if(paste){
        const auto map=QTransform::fromTranslate(d.x(),d.y());
        int id=doc.next;
        for(const auto& entity:paste->entities){
            if(preview&&out.size()>=1000)break;
            out.insert(id++,entity.moved(map));
        }
        return out;
    }
    if(!singlePoint()&&length(d)<1.e-9)return {};
    const int nx=polar?options->instances->value():rectangularArray()?options->columns->value():1;
    const int ny=rectangularArray()?options->rows->value():1;
    const double sweep=polar?options->angle->value():0.;
    if(polar&&sweep==0.)return {};
    // The full circle includes its start only once. A partial arc includes both ends.
    const double step=polar?sweep/(std::abs(sweep)==360.?nx:nx-1):0.;
    if(qint64(nx)*ny*selected.size()>100000)return {};
    int next=doc.next;
    for(int y=0;y<ny;++y)for(int x=0;x<nx;++x){
        QTransform map;
        if(tool==Tool::Scale){map.translate(p.x(),p.y());map.scale(options->factor->value(),options->factor->value());map.translate(-p.x(),-p.y());}
        else if(tool==Tool::Rotate){map.translate(a.x(),a.y());map.rotate(options->angle->value());map.translate(-a.x(),-a.y());}
        else if(tool==Tool::Mirror)map=reflected(a,p);
        else if(polar){
            if(!x)continue;
            map.translate(a.x(),a.y());map.rotate(step*x);map.translate(-a.x(),-a.y());
            if(!options->rotateCopies->isChecked()){
                const auto shift=map.map(p)-p;
                map=QTransform::fromTranslate(shift.x(),shift.y());
            }
        }else if(tool==Tool::Array){
            if(!x&&!y)continue;
            if((nx>1&&std::abs(d.x())<1.e-9)||(ny>1&&std::abs(d.y())<1.e-9))return {};
            map.translate(x*d.x(),y*d.y());
        }else map.translate(d.x(),d.y());
        for(int id:selected){
            if(preview&&out.size()>=1000)return out;
            const auto& s=*doc.shapes.constFind(id);
            if(tool==Tool::Mirror&&s.kind==Kind::Text)return {};
            const bool replace=tool==Tool::Move||(options->keep&&!options->keep->isChecked());
            out.insert(replace?id:next++,s.moved(map));
        }
    }
    return out;
}
bool DxfEditor::Impl::selectCut(int id,const QList<Shape>& parts,int index,double parameter,bool toggle){
    if(id==action.first)return false;
    auto& target=action.cuts[id];
    auto& cut=target[index];
    const auto& segment=parts.at(index);
    if(cut.stops.empty()){
        auto cutters=action.boundary;
        if(cutters.empty()){
            // Broad phase only. Intersections below always use analytic curves.
            const auto bounds=(segment.kind==Kind::Spline?QPolygonF(segment.points).boundingRect():
                               segment.outline(zoom).boundingRect()).adjusted(-1.e-6,-1.e-6,1.e-6,1.e-6);
            auto candidate=doc.shapes.cbegin();
            for(auto it=cache.cbegin();it!=cache.cend();++it,++candidate){
                Q_ASSERT(candidate!=doc.shapes.cend()&&candidate.key()==it.key());
                if(it.key()!=id&&bounds.intersects(it->box.adjusted(-1.e-7,-1.e-7,1.e-7,1.e-7))&&
                   candidate->kind!=Kind::Dimension&&doc.layers.value(candidate->layer).visible)
                    for(const auto& member:doc.expand(*candidate))
                        if(doc.layers.value(member.layer).visible)cutters.append(primitives(member));
            }
            for(int j=0;j<parts.size();++j)if(j!=index)cutters.append(parts[j]);
        }
        cut.stops=trimParameters(segment,cutters);
        // In the default mode a polyline vertex is also a trim boundary.
        if(cut.stops.empty()&&parts.size()>1&&action.boundary.empty())cut.stops={0.,1.};
    }
    const bool valid=!cut.stops.empty();
    if(valid){
        auto t=parameter;
        if(segment.kind==Kind::Circle&&t<cut.stops.front())t+=1.;
        const auto first=cut.stops.cbegin();
        const int interval=std::clamp(int(std::upper_bound(first,cut.stops.cend(),t)-first)-1,0,int(cut.stops.size())-2);
        if(!toggle||!cut.picks.remove(interval))cut.picks[interval]=parameter;
    }
    if(cut.picks.empty())target.remove(index);
    if(target.empty())action.cuts.remove(id);
    return valid;
}
void DxfEditor::Impl::setTrimBoundary(int id,QList<Shape> edges){
    if(id==action.first)return;
    action.first=id;action.boundary=std::move(edges);
    const auto previous=std::exchange(action.cuts,{});
    for(auto it=previous.cbegin();it!=previous.cend();++it){
        if(it.key()==id)continue;
        const auto parts=primitives(*doc.shapes.constFind(it.key()));
        for(auto segment=it->cbegin();segment!=it->cend();++segment)
            for(double t:segment->picks)selectCut(it.key(),parts,segment.key(),t,false);
    }
}
void DxfEditor::Impl::saveTrim(){
    Items out;QSet<int> changed;
    for(auto it=action.cuts.cbegin();it!=action.cuts.cend();++it){
        const int id=it.key();
        changed.insert(id);
        const auto keep=[&](const Shape& part){out.insert(out.contains(id)?doc.next++:id,part);};
        const auto parts=primitives(*doc.shapes.constFind(id));
        for(int i=0;i<parts.size();++i){
            const auto& part=parts.at(i);
            const auto cut=it->constFind(i);
            if(cut==it->cend()){keep(part);continue;}
            const auto& stops=cut->stops;
            const int n=int(stops.size())-1;
            // Start immediately after a deleted interval on a circle so that
            // the stored angular seam never breaks a retained arc in two.
            const int start=part.kind==Kind::Circle?cut->picks.firstKey()+1:0;
            const auto t=[&](int k){return k>n?stops[k-n]+1.:stops[k];};
            int begin=start;
            for(int k=start;k<start+n;++k){
                if(!cut->picks.contains(k%n))continue;
                if(k>begin)keep(trimInterval(part,t(begin),t(k)));
                begin=k+1;
            }
            if(begin<start+n)keep(trimInterval(part,t(begin),t(start+n)));
        }
    }
    commit(out,changed,false);
}
void DxfEditor::Impl::sweepCut(QPointF p){
    const auto a=*action.stroke;action.stroke=p;
    if(length(a-p)<1.e-8)return;
    const Shape stroke{Kind::Line,{a,p}};
    const auto bounds=QRectF(a,p).normalized().adjusted(-1.e-7,-1.e-7,1.e-7,1.e-7);
    bool changed=false;
    for(auto it=cache.cbegin();it!=cache.cend();++it){
        if(it.key()==action.first||!it->box.adjusted(-1.e-7,-1.e-7,1.e-7,1.e-7).intersects(bounds))continue;
        const auto& source=*doc.shapes.constFind(it.key());
        if(!enabled(source))continue;
        const auto parts=primitives(source);
        for(int i=0;i<parts.size();++i)
            for(const auto& hit:intersections(stroke,parts.at(i)))
                changed|=selectCut(it.key(),parts,i,trimParameter(parts.at(i),hit),false);
    }
    if(changed)syncModify();
}
void DxfEditor::Impl::point(QPointF p){
    if(pending||tool==Tool::Select)return;
    if(tool==Tool::Measure){
        auto& d=*options;
        if(d.active==Input::None&&d.first&&d.last){d.first.reset();d.last.reset();}
        if(d.active==Input::Base||(!d.first&&d.active!=Input::End)){
            const int id=pick(p);
            measuredEntity=id<0?QString{}:inspectCurve(*doc.shapes.constFind(id));
            d.first=p;
        }else d.last=p;
        d.active=!d.first?Input::Base:!d.last?Input::End:Input::None;
        cursor=p;syncCommand();return;
    }
    if(modifyCommand()){modifyPoint(p);return;}
    if(options){commandPoint(p);return;}
    if(tool==Tool::Title||tool==Tool::Frame){placeTemplate(p);return;}
    const auto target=doc.layers.value(targetLayer());
    if(!target.visible||target.locked){
        if(tool==Tool::Dimension)resetPicks();
        status->setText(tr("Unlock and show the layer first."));return;
    }
    if(!doc.modern&&(tool==Tool::Spline||tool==Tool::Interpolation||tool==Tool::Dimension)){
        status->setText(tr("This command needs a modern DXF file."));return;
    }
    if(tool==Tool::Insert||mechanicalBlock()){
        if(inserting.name.isEmpty())return;
        if(mechanicalBlock()){clicks={p};placeBlock(0.);return;}
        if(clicks.isEmpty()){clicks<<p;cursor=p;hint();update();return;}
        if(length(p-clicks.first())<1.e-8){status->setText(tr("Choose a different point."));return;}
        placeBlock(insertionAngle(p));return;
    }
    if(tool==Tool::Dimension&&placingDimension()){
        if(dimensionEntry&&!dimensionEntry->validText())return;
        clicks<<p;finish();return;
    }
    if(!clicks.isEmpty()&&length(p-clicks.back())<1.e-8)return;
    if(tool==Tool::Dimension){
        intersectionPick[clicks.size()]=snapped&&mark==SnapMark::Intersection&&p==cursor;
        clicks<<p;
        if(retainedSecond){
            if(!radial()&&length(*retainedSecond-p)>=1.e-8){
                if(!dimFirst)dimSecond.reset();
                if(!dimSecond||angularDimension(dimFirst->curve,dimSecond->curve,*retainedSecond))
                    clicks<<*retainedSecond;
                else dimSecond.reset();
            }else dimSecond.reset();
            retainedSecond.reset();
        }
        syncDimension();
    }else clicks<<p;
    hint();
    if(tool!=Tool::Spline&&tool!=Tool::Interpolation&&clicks.size()==(tool==Tool::Dimension?3:2))finish();
    update();
}
void DxfEditor::Impl::finish(){
    Items items;
    if(pending)return;
    if(options){options->active=Input::None;if(modifyCommand())syncModify();else syncCommand();return;}
    if(tool==Tool::Select||tool==Tool::Trim||tool>=Tool::Move||clicks.size()<2||
        (tool==Tool::Dimension&&clicks.size()!=(radial()?2:3))){choose(Tool::Select);return;}
    for(const auto& item:draft(clicks)){
        if(!enabled(item)){status->setText(tr("Unlock and show the layer first."));resetPicks();return;}
        items.insert(doc.next++,item);
    }
    if(items.empty()){clicks.removeLast();status->setText(tr("Choose a different point."));return;}
    commit(items,{},false);resetPicks();hint();update();
}
void DxfEditor::Impl::mousePressEvent(QMouseEvent* e){
    setFocus();
    if(!candidates.isEmpty()&&length(e->position()-cycleAt)>6.)endCycle();
    if(e->button()==Qt::MiddleButton){endCycle();panning=true;panPoint=press=e->position();return;}
    if(e->button()==Qt::RightButton){
        if(tool==Tool::EllipticalArc&&options&&options->from){
            options->clockwise=!options->clockwise;cursor=locate(world(e->position()));syncCommand();return;
        }
        if(tool==Tool::Arc&&options&&options->first&&options->last){
            options->clockwise=!options->clockwise;
            cursor=locate(world(e->position()));syncCommand();
            status->setText(options->clockwise?tr("Oblouk: směr po hodinových ručičkách. Určete koncový bod."):
                tr("Oblouk: směr proti hodinovým ručičkám. Určete koncový bod."));
            return;
        }
        if(tool==Tool::Polyline&&options&&options->first){
            if(options->chain.points.size()<2){status->setText(tr("Oblouk je dostupný až po první úsečce nebo oblouku řetězce."));return;}
            if(!options->chain.closed)options->tangent=!options->tangent;
            cursor=locate(world(e->position()));hint();update();return;
        }
        if(dragging&&active>=0){
            const auto item=doc.shapes.constFind(active);
            if(item!=doc.shapes.cend()&&item->kind==Kind::Dimension){
                if(item->style.end!=2)draftFlips^=item->dimensionKind==DimKind::Radius?2u:3u;
                update();return;
            }
        }
        if(placingDimension()){
            cursor=world(e->position());
            draftFlips^=radial()&&dimFirst->curve.kind==Kind::Arc?2u:3u;
            update();return;
        }
        if(tool==Tool::Select&&!dragging&&!pending){
            const auto p=world(e->position());
            if(selected.size()>1){endCycle();contextMenu(p,pick(p));return;}
            if(candidates.isEmpty()){
                const int id=pick(p,&candidates,true);
                if(candidates.size()<2||selected.contains(id)){
                    candidates.clear();
                    contextMenu(p,id);return;
                }else{cycleAt=e->position();candidateIndex=0;}
            }else candidateIndex=(candidateIndex+1)%int(candidates.size());
            if(!candidates.isEmpty()){
                updateLayerButton();
                const auto& item=*doc.shapes.constFind(candidates.at(candidateIndex));
                status->setText(tr("%1/%2 · %3 · Right-click for next, left-click to select").arg(candidateIndex+1).arg(candidates.size()).arg(item.layer));
                update();return;
            }
        }
        choose(Tool::Select);return;
    }
    if(e->button()!=Qt::LeftButton)return;
    if(pending){pending->raise();return;}
    cursor=locate(world(e->position()),e->modifiers());
    if(modifyCommand()){
        if(tool==Tool::Trim&&options->active==Input::Base)action.stroke=cursor;
        if(groupCommand()&&modifyHit(cursor)<0){press=cursor;box=true;return;}
        modifyPoint(cursor);return;
    }
    action.hover=-1;
    if(tool==Tool::Align){commandPoint(cursor);return;}
    if(geometryInput(e->modifiers())){
        const auto id=geometryHit(cursor);
        if(id>=0){
            if(!(e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier)))selected.clear();
            if(selected.contains(id))selected.remove(id);else selected.insert(id);
            options->active=selected.empty()?Input::Selection:Input::Base;
        }else {press=world(e->position());box=tool!=Tool::Offset;}
        syncCommand();return;
    }
    if(tool==Tool::Dimension&&doc.modern&&!placingDimension()&&!(e->modifiers()&Qt::ShiftModifier)){
        dimHover.reset();
        const auto raw=world(e->position());
        if(auto offered=dimensionSupport(raw)){
            if(clicks.empty())dimFirst=offered;
            else if(dimFirst&&(offered->owner!=dimFirst->owner||offered->segment!=dimFirst->segment)){
                if(!angularDimension(dimFirst->curve,offered->curve,raw)){
                    status->setText(tr("Pick a non-parallel line."));return;
                }
                // Two adjacent edges can snap to the very same vertex.
                if(length(cursor-clicks.first())<1.e-8)cursor=raw;
                if(length(cursor-clicks.first())<1.e-8)return;
                dimSecond=offered;
            }
        }
    }
    if((tool==Tool::Line||tool==Tool::Polyline)&&options){
        if(!options->first||options->active==Input::Base){
            startContact.reset();
            if(snap->isChecked()){
                const int id=pick(world(e->position()));
                if(id>=0){
                    const auto& shape=*doc.shapes.constFind(id);
                    double nearest=6./zoom;
                    for(const auto& part:primitives(shape)){
                        if(part.kind==Kind::Ellipse)startContact=StartContact{part,cursor};
                        else if(auto radial=radialDimension(part,cursor)){
                            const auto delta=length(cursor-radial->points[1]);
                            if(delta<nearest){nearest=delta;startContact=StartContact{part,cursor};}
                        }
                    }
                }
            }
        }else if(tangentStart){
            options->first=*tangentStart;startContact.reset();tangentStart.reset();
        }
    }
    if(tool!=Tool::Select){point(cursor);return;}
    const int offered=candidates.value(candidateIndex,-1);
    endCycle();
    double nearest=7.;
    if(offered<0)for(int id:selected){
        const auto handles=entityGrips(doc.shapes.value(id));
        for(int j=0;j<handles.size();++j){
            const double distance=length(screen(handles[j])-e->position());
            if(distance>=nearest)continue;
            nearest=distance;active=id;grip=j;dragging=true;dragBase=handles[j];
        }
    }
    if(dragging){
        const auto& item=*doc.shapes.constFind(active);
        if(item.kind==Kind::Dimension)press=e->position();
        if(grip==2&&item.kind==Kind::Dimension&&item.dimensionKind==DimKind::Radius)
            dragArc=radiusGuide(item);
        cursor=dragBase;return;
    }
    const int id=offered>=0?offered:pick(cursor,nullptr,true);
    const bool multi=e->modifiers()&(Qt::ControlModifier|Qt::ShiftModifier);
    if(!multi)selected.clear();
    if(id>=0){
        selectionPoint=cursor;
        if(multi&&selected.contains(id))selected.remove(id);else selected.insert(id);
    }else {press=cursor;box=true;}
    updateLayerButton();update();
}
void DxfEditor::Impl::mouseMoveEvent(QMouseEvent* e){
    if(!candidates.isEmpty()&&length(e->position()-cycleAt)>6.)endCycle();
    if(panning){center+=world(panPoint)-world(e->position());panPoint=e->position();update();return;}
    cursor=locate(world(e->position()),e->modifiers());
    if(!modifyCommand())action.hover=!box&&geometryInput(e->modifiers())?geometryHit(cursor):-1;
    if(tool==Tool::Rotate&&options&&options->aiming&&!geometryInput(e->modifiers()))aimRotation(cursor);
    if(tool==Tool::Measure&&clicks.size()==1)hint();
    if(tool==Tool::Dimension){
        dimHover.reset();
        if(!(e->modifiers()&Qt::ShiftModifier))dimHover=dimensionSupport(world(e->position()));
        if(dimensionEntry&&placingDimension()&&!radial()){
            auto points=clicks;points<<cursor;
            const auto preview=draft(points);
            if(!preview.empty())dimensionEntry->measuredValue(dimensionValue(preview.front()),bool(dimSecond));
            else dimensionEntry->clearMeasurement();
        }
    }
    if(action.stroke)sweepCut(cursor);
    if(modifyCommand())action.hover=tool==Tool::Trim&&options->active==Input::None?-1:modifyHit(cursor);
    coordinates->setText(QString("X %1    Y %2  %3").arg(cursor.x(),0,'f',3).arg(cursor.y(),0,'f',3)
        .arg(doc.units==4?"mm":doc.units==1?"in":""));
    if(tool!=Tool::Select||dragging||box)update();
}
void DxfEditor::Impl::mouseReleaseEvent(QMouseEvent* e){
    if(e->button()==Qt::MiddleButton){
        if(panning&&length(press-e->position())<3)finish();
        panning=false;panAlternate={};return;
    }
    if(e->button()!=Qt::LeftButton)return;
    cursor=locate(world(e->position()),e->modifiers());
    if(action.stroke){sweepCut(cursor);action.stroke.reset();update();return;}
    if(dragging){
        const auto s=doc.shapes.value(active);
        if(s.kind==Kind::Dimension&&length(e->position()-press)<1.e-6)cursor=dragBase;
        if(const auto shaft=arrowLine(s)){
            if(length(cursor-dragBase)>1.e-9&&enabled(s)){
                const auto tip=grip?shaft->points[0]:cursor;
                const auto block=editedArrow(s,tip,grip?cursor:shaft->points[1]);
                if(block.members.empty())status->setText(tr("Choose a different point."));
                else insertAnnotation(tip,block,"ZC-ARROW-"+QString::number(active),active);
            }
        }else if(const auto line=positionTip(s)){
            const auto error=saveBalloon(active,grip?cursor:line->points[0],grip?s.points[0]:cursor,positionScale(s),positionText(s));
            if(!error.isEmpty())status->setText(error);
        }else if(length(cursor-dragBase)>1.e-9||draftFlips)commit(transformed(cursor,false));
        cancel();
    }
    if(box){
        QRectF bounds=QRectF(press,cursor).normalized();
        if(std::max(bounds.width(),bounds.height())*zoom>3){
            for(auto it=cache.cbegin();it!=cache.cend();++it){
                if(!enabled(*doc.shapes.constFind(it.key())))continue;
                if(tool==Tool::Explode&&!canExplode(doc.shapes.constFind(it.key())->kind))continue;
                auto b=it->box.adjusted(-1.e-8,-1.e-8,1.e-8,1.e-8);
                if(press.x()<cursor.x()?bounds.contains(b):(bounds.contains(b)||it->path.intersects(bounds)))
                    selected.insert(it.key());
            }
        }
        box=false;updateLayerButton();
        if(groupCommand())syncModify();
        else if(options&&!selected.empty()){options->active=Input::Base;syncCommand();}
    }
    update();
}
void DxfEditor::Impl::wheelEvent(QWheelEvent* e){
    const auto before=world(e->position());
    zoom=std::clamp(zoom*std::pow(1.2,e->angleDelta().y()/120.),1.e-6,1.e5);
    center+=before-world(e->position());resample();e->accept();
}
void DxfEditor::Impl::keyPressEvent(QKeyEvent* e){
    if(!candidates.isEmpty()){
        endCycle();
        if(e->key()==Qt::Key_Escape||e->key()==Qt::Key_Delete)return;
    }
    if(e->matches(QKeySequence::Copy)||e->matches(QKeySequence::Paste)){
        if(!e->isAutoRepeat())copyOrPaste(e->matches(QKeySequence::Paste));
    }else if(e->matches(QKeySequence::Undo))tab.undo();
    else if(e->matches(QKeySequence::Redo))tab.redo();
    else if(e->matches(QKeySequence::SelectAll)){
        choose(Tool::Select);for(auto it=doc.shapes.cbegin();it!=doc.shapes.cend();++it)if(enabled(*it))selected.insert(it.key());
        updateLayerButton();update();
    }else if(e->key()==Qt::Key_Delete)choose(Tool::Delete);
    else if(e->key()==Qt::Key_Escape){selected.clear();choose(Tool::Select);}
    else if(e->key()==Qt::Key_Return||e->key()==Qt::Key_Enter)finish();
    else if(!pending&&!(e->modifiers()&(Qt::ControlModifier|Qt::AltModifier|Qt::MetaModifier))&&
            ((!e->text().isEmpty()&&e->text().front().isPrint())||e->key()==Qt::Key_Up||e->key()==Qt::Key_Down)){
        entry->setFocus();QCoreApplication::sendEvent(entry,e);
    }else QWidget::keyPressEvent(e);
}
void DxfEditor::Impl::paintDrawing(QPainter& painter,int margin){
    painter.save();
    painter.translate(margin,margin);
    painter.setFont(font());
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect().adjusted(-margin,-margin,margin,margin),Qt::black);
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
    painter.setTransform(transform(),true);
    if(showFormat->isChecked()){
        painter.save();painter.setBrush(Qt::NoBrush);painter.setPen(QPen(QColor("#748796"),0,Qt::DashLine));
        painter.drawRect(sheetRect());painter.restore();
    }
    const auto pad=double(margin+1);
    const auto bounds=QRectF(world({-pad,-pad}),world({width()+pad,height()+pad})).normalized();
    QList<const Rendered*> highlights;
    const Shape* previous=nullptr;
    auto shape=doc.shapes.cbegin();
    for(auto it=cache.cbegin();it!=cache.cend();++it,++shape){
        Q_ASSERT(shape!=doc.shapes.cend()&&shape.key()==it.key());
        if(it->box.right()<bounds.left()||it->box.left()>bounds.right()||
           it->box.top()>bounds.bottom()||it->box.bottom()<bounds.top())continue;
        const auto& s=*shape;
        if(!doc.layers.value(s.layer).visible)continue;
        if(options&&it.key()==editingId&&((tool==Tool::Balloon&&options->first&&options->last)||
           (arcCommand()&&arcDraft(false))))continue;
        const bool highlight=selected.contains(it.key())&&(!options||groupCommand()||
            options->active==Input::Selection||(!usesPointInputs()&&!options->first)||
            options->inspecting(Input::Selection))&&
            (!options||!options->deletion||options->deletion->inspected.empty()||
                options->deletion->inspected.contains(it.key()));
        if(highlight){highlights.append(&it.value());continue;}
        // Adjacent plain curves with identical layer and overrides share a
        // cosmetic pen. Keep separate paths and preserve their drawing order.
        const bool plain=it->runs.empty()&&it->texts.empty()&&it->filled.isEmpty()&&s.kind!=Kind::Hatch;
        if(plain&&previous&&previous->layer==s.layer&&previous->color==s.color&&previous->rgb==s.rgb)
            painter.drawPath(it->path);
        else draw(painter,*it,color(s),false,&s);
        previous=plain?&s:nullptr;
    }
    for(int i=0;i<pictureCache.size();++i){
        const auto& picture=doc.dimensionPictures.at(i);
        if(doc.layers.value(picture.layer).visible)draw(painter,pictureCache.at(i),color(picture),false,&picture);
    }
    // Both confirmed and offered geometry must remain visible behind coincident strokes.
    for(const auto* item:highlights)draw(painter,*item,interaction::selected,options!=nullptr);
    painter.restore();
}
void DxfEditor::Impl::paintEvent(QPaintEvent*){
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto ratio=devicePixelRatioF();
    // A small border lets an integral device-pixel pan reuse the original
    // antialiased pixels without resampling. Zoom always redraws the vectors.
    constexpr int margin=96;
    const auto bufferSize=(size()+QSize(2*margin,2*margin))*ratio;
    const bool reusable=selected.isEmpty()&&editingId<0&&cache.size()>=512&&
        qint64(bufferSize.width())*bufferSize.height()<=24000000;
    bool painted=false;
    if(reusable){
        const auto origin=screen({});
        const bool axes=rect().adjusted(-70,-70,70,70).contains(origin.toPoint());
        const auto sheet=showFormat->isChecked()?sheetRect():QRectF{};
        const auto matches=[&](const Background& frame){
            const auto shift=(origin-frame.origin)*ratio;
            const QPointF offset(std::round(shift.x()),std::round(shift.y()));
            return !frame.pixels.isNull()&&ratio==frame.pixels.devicePixelRatioF()&&
                frame.viewport==size()&&frame.zoom==zoom&&frame.font==font()&&
                frame.sheet==sheet&&frame.axes==axes&&length(shift-offset)<=1.e-6&&
                std::max(std::abs(shift.x()),std::abs(shift.y()))<=(margin-1)*ratio;
        };
        // At fractional DPI successive mouse positions can alternate between
        // two subpixel alignments. Keep both only for the duration of a pan.
        if(!matches(background)){
            if(panning&&matches(panAlternate))std::swap(background,panAlternate);
            else{
                if(panning&&qint64(bufferSize.width())*bufferSize.height()<=12000000)
                    panAlternate=std::move(background);
                background={QPixmap(bufferSize),origin,size(),sheet,font(),zoom,axes};
                if(!background.pixels.isNull()){
                    background.pixels.setDevicePixelRatio(ratio);
                    QPainter scene(&background.pixels);
                    paintDrawing(scene,margin);
                }
            }
        }
        if(!background.pixels.isNull()){
            painter.drawPixmap(origin-background.origin-QPointF(margin,margin),background.pixels);
            painted=true;
        }
    }
    if(!painted)paintDrawing(painter,0);
    painter.setTransform(transform());
    if(!candidates.isEmpty())draw(painter,*cache.constFind(candidates.at(candidateIndex)),QColor("#4DD811"));
    const auto ghost=[&](const Shape& s){draw(painter,render(s),interaction::selected,true);};
    if(modifyCommand()&&options){
        const auto highlight=[&](int id,QColor color){
            if(cache.contains(id))draw(painter,*cache.constFind(id),color,true);
        };
        if(rounding()){
            auto result=pendingCorner(action.hover>=0);
            if(result){ghost(result->first);ghost(result->second);ghost(result->join);}
            else{highlight(action.first,interaction::selected);highlight(action.second,interaction::selected);}
        }else if(tool==Tool::Split&&action.first>=0){
            highlight(action.first,interaction::selected);
            painter.save();painter.setPen(QPen(interaction::selected,0));
            const auto marker=[&](QPointF p){painter.drawEllipse(p,5./zoom,5./zoom);};
            if(splitLoop(*doc.shapes.constFind(action.first)))marker(action.start.point);
            if(options->last)marker(*options->last);
            if(options->inspecting(Input::Base))marker(action.start.point);
            painter.restore();
        }else if(tool==Tool::Extend){
            highlight(action.first,interaction::selected);
            for(const auto& item:action.extensions)ghost(item);
            if(action.hover>=0&&!action.boundary.empty()&&options->active==Input::End)
                if(auto s=extendTo(action.extensions.value(action.hover,doc.shapes.value(action.hover)),cursor,action.boundary))ghost(*s);
        }else if(tool==Tool::Trim){
            highlight(action.first,interaction::selected);
            for(auto it=action.cuts.cbegin();it!=action.cuts.cend();++it)
                highlight(it.key(),interaction::subtract);
        }
        if(!selected.contains(action.hover))highlight(action.hover,interaction::hover);
    }else if(action.hover>=0&&cache.contains(action.hover)){
        draw(painter,*cache.constFind(action.hover),interaction::hover,true);
    }
    if(tool==Tool::Measure&&!clicks.empty()&&(clicks.size()==2||options->active==Input::End)){
        const auto a=clicks.first(),b=clicks.size()==1?cursor:clicks.last();
        painter.save();painter.setPen(QPen(QColor("#00c9fa"),0));
        painter.drawLine(a,b);
        for(auto p:{a,b})painter.drawEllipse(p,3./zoom,3./zoom);
        painter.restore();
    }
    if(tool==Tool::Dimension){
        if(dimHover)ghost(dimHover->curve);
        if(dimFirst)ghost(dimFirst->curve);
        if(dimSecond)ghost(dimSecond->curve);
    }
    if(arcCommand()&&options&&options->first){
        if(!options->last)ghost(Shape{Kind::Line,{*options->first,cursor}});
        else if(auto arc=arcDraft(true))ghost(*arc);
        else ghost(Shape{Kind::Line,{*options->first,*options->last}});
    }else if(tool==Tool::Polyline&&options&&options->first){
        auto shape=options->chain;
        if(shape.points.empty())shape.points<<tangentStart.value_or(*options->first);
        if(options->last||options->active==Input::End)nextVertex(shape,options->last.value_or(cursor));
        if(shape.points.size()>1)ghost(shape);
    }else if(tool>=Tool::Line&&tool<=Tool::Dimension&&!clicks.isEmpty()){
        auto pts=clicks;
        if(tool==Tool::Line&&tangentStart)pts[0]=*tangentStart;
        if(options&&options->last)pts<<*options->last;
        else if(placingDimension()||length(cursor-pts.back())>1e-8)pts<<cursor;
        for(const auto& item:draft(pts))ghost(item);
    }
    if(tool==Tool::Hatch&&hatchPreview)draw(painter,preview,interaction::selected,false,&*hatchPreview);
    if(tool==Tool::Arrow&&options&&options->first){
        const auto start=*options->first;
        const auto block=arrow(start,options->last.value_or(cursor));
        painter.save();painter.translate(start);
        for(const auto& part:block.members)draw(painter,render(part),interaction::selected,true);
        painter.restore();
    }
    if(tool==Tool::Balloon&&options&&options->first){
        const auto center=options->last.value_or(cursor);
        const auto original=positionPlacement(editingId);
        const auto scale=options->factor->value();
        const auto label=options->item->text().trimmed();
        const auto block=editingId<0?balloon(*options->first,center,scale,label):editedBalloon(original,*options->first,center,scale,label);
        painter.save();painter.translate(center);
        if(editingId>=0){painter.rotate(original.start);painter.scale(original.radius,original.span);}
        for(const auto& part:block.members)draw(painter,render(part),interaction::selected,true);
        painter.restore();
    }
    if(tool==Tool::Point&&options)ghost(Shape{Kind::Point,{options->first.value_or(cursor)}});
    if(tool==Tool::Text&&options&&!options->word->text().isEmpty())ghost(textAt(options->first.value_or(cursor)));
    if(tool==Tool::Frame||tool==Tool::Title){
        painter.save();painter.translate(cursor);draw(painter,preview,interaction::selected,true);painter.restore();
    }
    if((tool==Tool::Insert||mechanicalBlock())&&!inserting.name.isEmpty()){
        const auto anchor=clicks.isEmpty()?cursor:clicks.first();
        painter.save();
        if(!clicks.isEmpty()){
            painter.setPen(QPen(QColor("#b578f8"),0,Qt::DashLine));painter.drawLine(anchor,cursor);
        }
        painter.translate(anchor);
        if(!clicks.isEmpty())painter.rotate(insertionAngle(cursor));
        const auto k=insertionScale();
        painter.scale(k,k);draw(painter,blockPreview,interaction::selected,true);painter.restore();
    }
    if(tool==Tool::Offset&&options&&selected.size()==1)
        if(const auto& copy=offsetAt(options->first.value_or(cursor)))ghost(*copy);
    if(tool==Tool::Align&&options&&selected.size()==1)ghost(aligned());
    if(tool==Tool::Rotate&&options&&options->aiming){
        painter.setPen(QPen(QColor("#b578f8"),0,Qt::DashLine));
        painter.drawLine(*options->first,*options->last);painter.drawLine(*options->first,cursor);
    }
    if(dragging&&active>=0){
        const auto s=doc.shapes.value(active);
        if(const auto shaft=arrowLine(s)){
            auto placed=s;
            if(!grip)placed.points[0]=cursor;
            const auto block=editedArrow(s,placed.points[0],grip?cursor:shaft->points[1]);
            for(const auto& member:block.members)ghost(member.moved(placed.blockTransform({})));
        }else if(const auto line=positionTip(s)){
            const auto c=grip?s.points[0]:cursor;
            auto preview=s;preview.points[0]=c;
            for(const auto& member:editedBalloon(s,grip?cursor:line->points[0],c,positionScale(s),positionText(s)).members)
                ghost(member.moved(preview.blockTransform({})));
        }
    }
    if(paste){
        for(const auto& item:transformed(cursor,true))draw(painter,render(item,&paste->preview),interaction::selected,true);
    }else for(const auto& item:transformed(cursor,true))ghost(item);
    painter.resetTransform();
    if(box){
        painter.setPen(QPen(QColor("#00cafa"),1,Qt::DashLine));painter.setBrush(QColor(0,200,243,25));
        painter.drawRect(QRectF(screen(press),screen(cursor)).normalized());painter.setBrush(Qt::NoBrush);
    }
    if(tool==Tool::Select)for(int id:selected){
        const auto& s=*doc.shapes.constFind(id);
        const auto points=entityGrips(s);
        painter.setPen(Qt::NoPen);painter.setBrush(QColor("#D05CFF"));
        for(const auto& point:points)painter.drawEllipse(screen(point),4.5,4.5);
        painter.setBrush(Qt::NoBrush);
    }
    if(options){
        painter.save();painter.setBrush(QColor("#00c9fa"));painter.setPen(Qt::white);
        if(options->inspecting(Input::Base)&&options->first)painter.drawEllipse(screen(*options->first),6,6);
        if(options->inspecting(Input::From)&&options->from)painter.drawEllipse(screen(*options->from),6,6);
        if(options->inspecting(Input::To)&&options->to)painter.drawEllipse(screen(*options->to),6,6);
        if(options->inspecting(Input::Third)&&options->third)painter.drawEllipse(screen(*options->third),6,6);
        if(options->inspecting(Input::End)&&options->last)painter.drawEllipse(screen(*options->last),6,6);
        painter.restore();
    }
    if(dimensionEntry){
        painter.save();painter.setPen(QPen(QColor("#00c9fa"),2));
        for(int i=0;i<3;++i)if(dimensionEntry->inspecting(i)&&dimensionPoints[i]){
            const auto at=screen(*dimensionPoints[i]);
            painter.drawEllipse(at,7,7);
            painter.drawLine(at-QPointF(9,0),at+QPointF(9,0));
            painter.drawLine(at-QPointF(0,9),at+QPointF(0,9));
        }
        painter.restore();
    }
    if(snapped&&!dimHover){
        painter.save();painter.translate(screen(cursor));painter.setPen(QPen(QColor("#53d745"),2));
        if(mark==SnapMark::Intersection){painter.drawLine(-6,-6,6,6);painter.drawLine(-6,6,6,-6);}
        else if(mark==SnapMark::Middle)painter.drawPolygon(QPolygonF{{0,-7},{-7,6},{7,6}});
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
    return input.error()==QFile::NoError&&loadData(target,data,create,{});
}
QString DxfEditor::dwgSource()const{return d->dwgSource;}
bool DxfEditor::loadConvertedDwg(const QString& source,const QString& target,const QByteArray& data){
    return !source.isEmpty()&&target.endsWith(".dxf",Qt::CaseInsensitive)&&loadData(target,data,false,source);
}
bool DxfEditor::loadData(const QString& target,const QByteArray& data,bool create,const QString& dwg){
    if(!d->doc.read(data))return false;
    d->file=QFileInfo(target).absoluteFilePath();d->dwgSource=dwg;d->unsaved=create||!dwg.isEmpty();
    if(!d->unsaved)d->saved=digest(data);
    if(d->doc.unhandled)d->warning=tr("%1 unsupported records are hidden and will be preserved.").arg(d->doc.unhandled);
    if(!dwg.isEmpty()){
        if(!d->warning.isEmpty())d->warning.prepend('\n');
        d->warning.prepend(tr("DWG conversion may omit objects. Check the DXF before use."));
    }
    if(!d->doc.styles.contains("Standard")||(create&&!d->doc.styles.value("Standard").annotation))
        d->doc.styles["Standard"]={d->prefs.dxf_text_size,d->prefs.dxf_arrow_size,d->prefs.dxf_arrow,d->prefs.dxf_precision};
    if(d->doc.defaults)d->applyDefaults(*d->doc.defaults);else d->selectStyle("Standard");
    d->refresh();d->updateLayerButton();QTimer::singleShot(0,d.get(),[this]{fit();});
    return true;
}
bool DxfEditor::exportPdf(const QString& target){
    const auto bounds=d->sheetRect();
    const double units=d->sheetScaleFactor();
    QSaveFile file(target);
    if(!file.open(QIODevice::WriteOnly))return false;
    {
        QPdfWriter pdf(&file);
        pdf.setResolution(1200);
        const auto size=QPageSize(bounds.size()/units,QPageSize::Millimeter,QString{},QPageSize::ExactMatch);
        if(!pdf.setPageLayout(QPageLayout(size,QPageLayout::Portrait,QMarginsF{},QPageLayout::Millimeter)))return false;
        pdf.setCreator("ZIMA-CAD");
        QPainter painter;
        if(!painter.begin(&pdf))return false;
        const double scale=pdf.resolution()/25.4/units;
        painter.scale(scale,-scale);
        painter.translate(-bounds.left(),-bounds.bottom());
        painter.setClipRect(bounds);
        for(const auto& item:d->doc.shapes){
            if(!d->doc.layers.value(item.layer).visible)continue;
            d->draw(painter,d->render(item,nullptr,scale),Qt::black,false,&item,units);
        }
        for(const auto& picture:std::as_const(d->doc.dimensionPictures)){
            if(!d->doc.layers.value(picture.layer).visible)continue;
            d->draw(painter,d->render(picture,nullptr,scale),Qt::black,false,&picture,units);
        }
        if(!painter.end())return false;
    }
    return file.commit();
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
        if(!verify.read(bytes)||verify.shapes.size()!=d->doc.shapes.size()||verify.unhandled>d->doc.unhandled||
           verify.dimensionPictures.size()!=d->doc.dimensionPictures.size())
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
