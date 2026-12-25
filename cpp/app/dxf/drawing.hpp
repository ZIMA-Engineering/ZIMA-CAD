#pragma once
#include <QColor>
#include <QMap>
#include <QSet>
#include <QTransform>
#include <QPainterPath>
#include <optional>
#include <zima/kernel/dimension_layout.hpp>

namespace zima::app::dxf {
struct Layer {
    int color=7;
    bool visible=true,locked=false;
    int rgb=-1;
    int weight=-3; // DXF group 370, hundredths of a millimetre or DEFAULT
    QString lineType="CONTINUOUS";
    bool operator==(const Layer&) const = default;
};
// Only the documented template pairs are aliases. Preserve all user layer names.
inline const QStringList templateLayers{
    "01-THICK","02-THIN","03-CENTER","04-HIDDEN","05-TEXT","06-DIM","07-HEAVY",
    "08-CONSTRUCTION","11-FRAME","12-TITLE","13-BOM","21-CUT","22-BEND","23-MARK"
};
inline QString layerForRole(const QMap<QString,Layer>& layers,const QString& role){
    for(const auto& key:templateLayers)
        if(key.mid(3)==role&&layers.contains(key))return key;
    if(layers.contains(role))return role;
    for(auto it=layers.cbegin();it!=layers.cend();++it)
        if(!it.key().compare(role,Qt::CaseInsensitive))return it.key();
    return {};
}
struct TextFace {
    QString style,file;
    bool operator==(const TextFace&)const=default;
};
struct Style {
    double text=2.5,arrow=2.5;
    int end{},precision=2;
    double scale=1.,valueScale=1.;
    QString name="Standard";
    std::shared_ptr<const kernel::DimensionTextStyle> annotation;
    kernel::DimensionTextStyle label() const {
        if(annotation)return *annotation;
        kernel::DimensionTextStyle result;
        result.suffix.clear();result.decimals=precision;result.keep_trailing_zeros=true;
        return result;
    }
    bool operator==(const Style& other) const {
        return name==other.name&&text==other.text&&arrow==other.arrow&&end==other.end&&
            scale==other.scale&&valueScale==other.valueScale&&
            (annotation==other.annotation?precision==other.precision:label()==other.label());
    }
};
enum class Kind { Point,Line,Circle,Arc,Polyline,Spline,Block,Dimension,Text,Triangle,Hatch,Ellipse };
using DimKind=kernel::ViewerDimensionKind;
struct HatchData;
struct Shape {
    Kind kind{};
    QList<QPointF> points;
    QString layer="0";
    int color=256,rgb=-1;
    // Ellipse stores the center, major-axis endpoint, minor radius and
    // counterclockwise parameter interval in degrees.
    double radius{},start{},span{};
    QList<double> bulges,knots,weights;
    int degree=3;
    bool closed{};
    QString name;
    Style style;
    // Null means aligned. Rotated dimensions retain an independent projection axis.
    std::optional<double> dimensionAngle;
    int textX=1,textY=2;
    double textShift{}; // distance from the centre along the measured axis
    unsigned arrowFlips{}; // one bit per witness, relative to automatic placement
    std::shared_ptr<const HatchData> hatch;
    QList<QPointF> fitPoints;
    bool interpolate(const QList<QPointF>& points);
    QString hatchLine="BYLAYER";
    // ATTDEF belongs to the block definition, ATTRIB values to each INSERT.
    QString attributeTag;
    QMap<QString,QString> attributes;
    TextFace face;
    // Angular: ray points, placement and vertex. Radial: opposite/centre, tip.
    DimKind dimensionKind=DimKind::Linear;
    QTransform blockTransform(QPointF base) const;
    bool operator==(const Shape&) const = default;
    QPointF at(double t) const;
    QList<QPointF> grips() const; // First is the translation handle
    Shape moved(const QTransform&) const;
    std::optional<Shape> stretch(int index,QPointF target) const;
    QPainterPath outline(double scale=1.) const;
};
struct HatchData {
    QList<Shape> loops; // closed lightweight polylines, with signed bulges
};
struct Block { QPointF base; QList<Shape> members; bool complete=true; };
struct HatchStyle {
    QString name,line="BYLAYER";
    double angle=45.,spacing=3.;
    bool cross=false;
    bool operator==(const HatchStyle&)const=default;
    void orient(Shape& shape)const{
        shape.start=angle;shape.name=cross?"ZC_CROSS":"ZC_LINES";
    }
};
constexpr int builtInHatches=3;
inline HatchStyle hatchStyle(const QList<HatchStyle>& styles,int index){
    if(index>=builtInHatches)return styles.value(index-builtInHatches);
    return {{},"BYLAYER",index==1?135.:45.,3.,index==2};
}
struct DrawingDefaults {
    QString ratio="1:1",style="Standard",hatchLine="BYLAYER";
    int paper=0,pattern=0;
    bool show=false;
    double spacing=3.,text=2.5,angle=0.,lineScale=1.;
    QList<HatchStyle> hatches;
    TextFace face;
    int textX=0,textY=1;
    bool operator==(const DrawingDefaults&)const=default;
};
inline double ratioFactor(QString text){
    const auto pair=text.replace(',','.').remove(' ').split(':');
    if(pair.size()!=2)return 0.;
    const double a=pair.first().toDouble(),b=pair.last().toDouble();
    if(!(a>0.&&b>0.))return 0.;
    const auto k=b/a;return k>=.00001&&k<=1.e6?k:0.;
}
struct Drawing {
    QMap<int,Shape> shapes;
    QMap<QString,Layer> layers;
    QMap<QString,Block> blocks;
    // Read-only model-space pictures of foreign dimensions. Keep original
    // DIMENSION records out of the editable shape and rewrite maps.
    QList<Shape> dimensionPictures;
    QMap<QString,Style> styles;
    std::optional<DrawingDefaults> defaults;
    QMap<QString,QString> textFonts;
    bool canAddFont()const{return fontTable>=0&&fontEnd>fontTable;}
    QString fontFile(const QString& style)const{
        for(auto it=textFonts.cbegin();it!=textFonts.cend();++it)
            if(!it.key().compare(style,Qt::CaseInsensitive))return it.value();
        return {};
    }
    QSet<QString> lineTypes{"CONTINUOUS"};
    QMap<QString,QList<double>> dashPatterns;
    double lineScale=1.; // model units, as stored in $LTSCALE
    bool canStoreDefaults()const{return settingsLayer>=0&&appEnd>appTable&&appTable>=0;}
    bool canEditStyle(const QString& name)const{return !originalStyles.contains(name)||loadedStyles.contains(name);}
    bool canAddStyle() const {return styleTable>=0&&styleEnd>styleTable;}
    bool canInsertBlock() const {return modern&&blockTable>=0&&blockTableEnd>blockTable&&blocksEnd>=0;}
    QString current="0";
    QPointF insertionBase;
    int next{},unhandled{},units{};
    bool completeModel=true;
    bool modern{},canAddLayer{},canWeight{};
    bool read(const QByteArray&);
    QByteArray write() const;
    QList<Shape> expand(const Shape&,bool* complete=nullptr) const;
private:
    QByteArray original;
    QMap<int,Shape> loaded;
    QMap<int,QMap<QString,int>> attributeRecords; // INSERT -> original ATTRIB records by tag, empty key for SEQEND
    QMap<QString,Layer> loadedLayers;
    QMap<int,QString> layerRecords;
    QMap<QString,QByteArray> layerNames;
    QMap<QString,QByteArray> blockNames;
    QList<qsizetype> offsets;
    int entitiesEnd=-1,layerTable=-1,layerEnd=-1,header=-1,blockTable=-1,blockTableEnd=-1,blocksEnd=-1;
    quint64 seed=48;
    QByteArray owner,layerOwner,blockOwner,styleOwner,fontId,appOwner;
    QSet<QString> originalStyles;
    QMap<QString,Style> loadedStyles;
    QMap<int,QString> styleRecords;
    int settingsLayer=-1;
    bool settingsRegistered=false;
    std::optional<DrawingDefaults> loadedDefaults;
    double loadedLineScale=1.;
    int fontTable=-1,fontEnd=-1;
    QByteArray fontOwner;
    int styleTable=-1,styleEnd=-1,appTable=-1,appEnd=-1;
    bool registered{};
    bool unicode{};
};
std::optional<Shape> hatchRegion(const Drawing&,QPointF pick);
double length(QPointF p);
QColor ink(int index,bool dark,int rgb=-1);
QTransform reflected(QPointF a,QPointF b);
std::optional<Shape> through(QPointF a,QPointF b,QPointF c);
std::optional<Shape> ellipseFromAxes(QPointF center,QPointF major,QPointF minor,
    std::optional<QPointF> start={},std::optional<QPointF> end={},bool clockwise=false);
std::optional<Shape> centeredArc(QPointF center,QPointF start,QPointF end,bool clockwise);
QList<QPointF> lineContacts(QPointF,const Shape&);
QList<std::pair<QPointF,QPointF>> commonContacts(const Shape&,const Shape&);
QList<QPointF> radiusContacts(QPointF,const Shape&,double radius=-1.);
QList<QPointF> chainContacts(const Shape&,const Shape&);
std::optional<double> tangentBulge(const Shape& chain,QPointF end);
struct Corner { Shape first,second,join; };
std::optional<Corner> makeCorner(Shape a,QPointF pickA,Shape b,QPointF pickB,double size,bool round);
std::optional<Shape> angularDimension(const Shape& a,const Shape& b,QPointF place);
std::optional<Shape> radialDimension(const Shape& curve,QPointF place);
double dimensionValue(const Shape&);
std::pair<QPointF,QPointF> dimensionLine(const Shape&);
QList<Shape> dimensionParts(const Shape&);
QList<Shape> arrowHead(const Style&,QPointF tip,QPointF direction);
QList<Shape> primitives(const Shape&);
bool canOffset(const Shape&);
int offsetSide(const Shape&,QPointF cursor);
std::optional<Shape> offsetShape(const Shape&,double signedDistance);
QList<QPointF> intersections(const Shape&,const Shape&);
Shape alignLine(const Shape&,bool vertical,int anchor);
std::optional<Shape> extendTo(const Shape&,QPointF pick,const QList<Shape>& boundary);
double trimParameter(const Shape&,QPointF);
QList<double> trimParameters(const Shape&,const QList<Shape>& cutters);
Shape trimInterval(const Shape&,double begin,double end);
struct SplitPick {
    QPointF point;
    double parameter{}; // segment index plus local fraction for a polyline
};
bool splitLoop(const Shape&);
std::optional<SplitPick> splitPick(const Shape&,QPointF,double tolerance);
std::optional<std::pair<Shape,Shape>> splitCurve(const Shape&,SplitPick first,SplitPick second);
}
