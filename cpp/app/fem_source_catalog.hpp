#pragma once
#include <zima/workspace/assembly_fem_sources.hpp>
#include <QObject>
#include <algorithm>

namespace zima::app {
struct FemSourceCatalog {
    std::vector<workspace::AssemblyFemPublishedBody> bodies;
    QString label(const assembly::FemSourceSelection& value)const {
        unsigned number=0;
        for(const auto& item:bodies)if(item.source.instance_path==value.instance_path&&item.source.source_document_id==value.source_document_id) {
            ++number;if(!value.body_id.empty()&&item.source.body_id!=value.body_id)continue;
            const auto part=QString::fromStdString(item.occurrence_name);
            return value.body_id.empty()?part:part+QStringLiteral(" / ")+(item.body_name.empty()?QObject::tr("Těleso")+" "+QString::number(number):QString::fromStdString(item.body_name));
        }
        return QObject::tr("Unavailable source");
    }
    bool available(const assembly::FemSourceSelection& value)const {
        return std::ranges::any_of(bodies,[&](const auto& item){return includes(value,item.source);});
    }
    static bool includes(const assembly::FemSourceSelection& selection,const assembly::FemSourceSelection& body) {
        return selection.instance_path==body.instance_path&&selection.source_document_id==body.source_document_id&&(selection.body_id.empty()||selection.body_id==body.body_id);
    }
    kernel::BodySnapshot selected(const std::vector<assembly::FemSourceSelection>& values)const {
        std::vector<kernel::BodySnapshot> selected;
        for(const auto& body:bodies)if(std::ranges::any_of(values,[&](const auto& value){return includes(value,body.source);}))selected.push_back(body.geometry);
        return workspace::assembly_fem_aggregate(selected);
    }
};
}
