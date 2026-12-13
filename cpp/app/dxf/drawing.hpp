#pragma once
#include <QColor>
#include <QMap>
#include <QSet>
#include <QTransform>
#include <QPainterPath>
#include <optional>

namespace zima::app::dxf {
struct Layer {
    int color=7;
    bool visible=true,locked=false;
    int rgb=-1;
    bool operator==(const Layer&) const = default;
};
struct Style {
    double text=2.5,arrow=2.5;
    int end{},precision=2;
    bool operator==(const Style&) const = default;
};
enum class Kind { Point,Line,Circle,Arc,Polyline,Spline,Block,Dimension,Text,Triangle };
struct Shape {
    Kind kind{};
    QList<QPointF> points;
    QString layer="0";
    int color=256,rgb=-1;
    double radius{},start{},span{};
    QList<double> bulges,knots,weights;
    int degree=3;
    bool closed{};
    QString name;
    Style style;
    bool operator==(const Shape&) const = default;
    QPointF at(double t) const;
    QList<QPointF> grips() const; // First is the translation handle
    Shape moved(const QTransform&) const;
    std::optional<Shape> stretch(int index,QPointF target) const;
    QPainterPath outline(double scale=1.) const;
};
struct Block { QPointF base; QList<Shape> members; };
struct Drawing {
    QMap<int,Shape> shapes;
    QMap<QString,Layer> layers;
    QMap<QString,Block> blocks;
    QString current="0";
    int next{},unhandled{},units{};
    bool modern{},canAddLayer{};
    bool read(const QByteArray&);
    QByteArray write() const;
    QList<Shape> expand(const Shape&) const;
private:
    QByteArray original;
    QMap<int,Shape> loaded;
    QMap<QString,Layer> loadedLayers;
    QMap<int,QString> layerRecords;
    QMap<QString,QByteArray> layerNames;
    QMap<QString,QByteArray> blockNames;
    QList<qsizetype> offsets;
    int entitiesEnd=-1,layerTable=-1,layerEnd=-1,header=-1,blockTable=-1,blockTableEnd=-1,blocksEnd=-1;
    quint64 seed=48;
    QByteArray owner,layerOwner,blockOwner;
    bool unicode{};
};
double length(QPointF p);
QColor ink(int index,bool dark,int rgb=-1);
QTransform reflected(QPointF a,QPointF b);
std::optional<Shape> through(QPointF a,QPointF b,QPointF c);
QList<Shape> dimensionParts(const Shape&);
QList<Shape> primitives(const Shape&);
QList<QPointF> intersections(const Shape&,const Shape&);
std::optional<QList<Shape>> trim(const Shape&,QPointF pick,const QList<Shape>& cutters);
}
