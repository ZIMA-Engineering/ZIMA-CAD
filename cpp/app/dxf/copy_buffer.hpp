#pragma once
#include "drawing.hpp"
#include <algorithm>

namespace zima::app::dxf {
// An in-process DXF clipboard. Own only the selected entities and the
// definitions they use. No document, widget, record handle or undo pointer
// crosses the tab boundary.
struct CopyBuffer {
    QPointF base;
    int units{};
    QList<Shape> entities;
    QMap<QString,Layer> layers;
    QMap<QString,Block> blocks;
    QMap<QString,Style> styles;

    bool collect(const Drawing& source,const Shape& s,int depth=0){
        if(depth>12)return false;
        layers.insert(s.layer,source.layers.value(s.layer));
        if(s.kind==Kind::Dimension)
            styles.insert(s.style.name,source.styles.value(s.style.name,s.style));
        if(s.kind!=Kind::Block||blocks.contains(s.name))return true;
        const auto block=source.blocks.constFind(s.name);
        if(block==source.blocks.cend()||!block->complete)return false;
        for(const auto& part:block->members)if(!collect(source,part,depth+1))return false;
        blocks.insert(s.name,*block);
        return true;
    }
    static std::optional<CopyBuffer> capture(const Drawing& source,const QSet<int>& ids,QPointF base){
        if(ids.empty())return {};
        CopyBuffer result;
        result.units=source.units;result.base=base;
        auto order=ids.values();std::sort(order.begin(),order.end());
        for(int id:order){
            const auto s=source.shapes.constFind(id);
            if(s==source.shapes.cend()||!result.collect(source,*s))return {};
            result.entities<<*s;
        }
        return result;
    }
};

// Resolve names once when starting Paste. Adding layers/blocks is deferred
// until OK, and conflicts never overwrite definitions in the receiving DXF.
struct PastePlan {
    QPointF base;
    QList<Shape> entities;
    QMap<QString,Layer> layers;
    QMap<QString,Block> blocks;
    QMap<QString,Style> styles;

    Drawing preview;

    static std::optional<PastePlan> prepare(const CopyBuffer& source,const Drawing& target){
        if(source.units&&target.units&&source.units!=target.units)return {};
        PastePlan plan;plan.base=source.base;
        QMap<QString,QString> layerNames,blockNames,styleNames;
        for(auto it=target.layers.cbegin();it!=target.layers.cend();++it)layerNames[it.key().toCaseFolded()]=it.key();
        for(auto it=source.layers.cbegin();it!=source.layers.cend();++it){
            const auto key=it.key().toCaseFolded();
            if(layerNames.contains(key))continue;
            if(!target.canAddLayer||!target.lineTypes.contains(it->lineType))return {};
            layerNames[key]=it.key();plan.layers.insert(it.key(),*it);
        }
        const auto unique=[](QString name,const auto& existing,const auto& pending){
            const auto base=name;
            for(int i=2;existing.contains(name,Qt::CaseInsensitive)||pending.contains(name,Qt::CaseInsensitive);++i)
                name=base+"-"+QString::number(i);
            return name;
        };
        for(auto it=source.styles.cbegin();it!=source.styles.cend();++it){
            if(target.styles.contains(it.key())){styleNames[it.key()]=it.key();continue;}
            if(!target.canAddStyle())return {};
            auto style=*it;
            style.name=unique(it.key(),target.styles.keys(),plan.styles.keys());
            styleNames[it.key()]=style.name;plan.styles.insert(style.name,style);
        }
        auto resolve=[&](auto&& self,Shape& s)->bool{
            s.layer=layerNames.value(s.layer.toCaseFolded());
            if(!target.modern&&(s.kind==Kind::Spline||s.kind==Kind::Dimension||s.kind==Kind::Hatch||s.kind==Kind::Ellipse))return false;
            if(s.kind==Kind::Dimension)s.style.name=styleNames.value(s.style.name);
            if(s.kind!=Kind::Block)return true;
            if(!blockNames.contains(s.name)){
                auto block=source.blocks.value(s.name);
                for(auto& child:block.members)if(!self(self,child))return false;
                const auto existing=target.blocks.constFind(s.name);
                if(existing!=target.blocks.cend()&&existing->complete&&existing->base==block.base&&existing->members==block.members)
                    blockNames[s.name]=s.name;
                else{
                    if(!target.canInsertBlock())return false;
                    const auto name=unique(s.name,target.blocks.keys(),plan.blocks.keys());
                    blockNames[s.name]=name;plan.blocks.insert(name,block);
                }
            }
            s.name=blockNames.value(s.name);
            return true;
        };
        plan.entities=source.entities;
        for(auto& s:plan.entities)if(!resolve(resolve,s))return {};
        plan.preview.blocks=target.blocks;
        plan.preview.layers=target.layers;
        if(!plan.blocks.empty())plan.preview.blocks.insert(plan.blocks);
        if(!plan.layers.empty())plan.preview.layers.insert(plan.layers);
        return plan;
    }
};
}
