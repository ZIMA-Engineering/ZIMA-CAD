#pragma once
#include <zima/interchange/step.hpp>
#include <QFile>
#include <QFileInfo>
#include <QXmlStreamReader>
#include <QStringList>
#include <map>

namespace zima::interchange {
// IfcConvert emits a GUID plus representation number as the STEP product
// name. Join only unambiguous product GUIDs from the same private conversion.
// Names are presentation data. Never use them to rebind a face or edge.
inline void label_ifc_products(std::vector<StepPart>& nodes,const std::filesystem::path& transfer) {
    QFile file(QString::fromStdU16String((transfer.parent_path()/"ifc-products.xml").u16string()));
    if(QFileInfo(file).isSymLink() || file.size()>64LL*1024*1024 || !file.open(QIODevice::ReadOnly))return;
    QXmlStreamReader xml(&file);
    std::map<std::string,std::string> labels;
    QStringList spatial;
    std::vector<bool> levels;
    bool products=false;
    while(!xml.atEnd()) {
        xml.readNext();
        if(xml.isDTD()||xml.isEntityReference())return;
        if(xml.isStartElement()) {
            if(!products) {
                products=xml.name()==u"decomposition";
                continue;
            }
            if(levels.size()>=128 || labels.size()>maximum_step_product_nodes)return;
            const auto type=xml.name();
            const auto id=xml.attributes().value(u"id").toString();
            const auto name=xml.attributes().value(u"Name").left(128).toString().simplified();
            const bool level=!name.isEmpty() && (type==u"IfcBuilding"||type==u"IfcBuildingStorey"||type==u"IfcSite");
            levels.push_back(level);
            if(level)spatial.push_back(name);
            if(id.size()==22 && type.startsWith(u"Ifc")) {
                auto parts=spatial;
                parts.push_back(type.toString());
                if(!level&&!name.isEmpty())parts.push_back(name);
                auto [it,first]=labels.emplace(id.toStdString(),parts.join(QStringLiteral(" / ")).toStdString());
                if(!first)it->second.clear();
            }
        } else if(xml.isEndElement()&&products) {
            if(levels.empty()) {products=false;continue;}
            if(levels.back())spatial.removeLast();
            levels.pop_back();
        }
    }
    if(xml.hasError())return;
    for(auto& node:nodes) {
        if(node.name.size()<22 || (node.name.size()>22 && node.name[22]!=' '))continue;
        const auto it=labels.find(node.name.substr(0,22));
        if(it!=labels.end()&&!it->second.empty())node.name+=" / "+it->second;
    }
}
} // namespace zima::interchange
