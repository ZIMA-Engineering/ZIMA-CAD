#pragma once
#include "history_recovery.hpp"
#include <QMap>
#include <QStringList>
#include <QXmlStreamReader>
#include <functional>

namespace zima::interchange::recovery::fc {
using Fields=QMap<QString,QString>;
struct Object {
    QString name,type,shape,tip;
    QStringList group;
    std::optional<bool> visible;
    bool defined=false, supported=true;
    QMap<QString,Fields> properties;
    QMap<QString,QStringList> links;
    QList<Fields> geometry,constraints,external;
    QString value(const QString& key) const {return properties.value(key).value("value");}
    std::string label() const {auto s=value("Label");return (s.isEmpty()?name:s).toStdString();}
};
using Objects=QMap<QString,Object>;
void readProperty(QXmlStreamReader&,Object&,const QString&);
void reconstruct(Candidate&,const Object&,const Objects&,const std::function<TopoDS_Shape(const Object&)>&);
}
