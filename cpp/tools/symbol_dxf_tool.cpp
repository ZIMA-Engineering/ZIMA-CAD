// Generate standalone millimetre DXFs with one block per nonempty native variant.
#include "../app/dxf/drawing.hpp"
#include <zima/symbols/definition.hpp>
#include <QDirIterator>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QSaveFile>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace zima;
using namespace app::dxf;
Block convert(const symbols::Definition& definition,const std::string& variant){
    Block block;
    block.base={definition.insertion_point[0],definition.insertion_point[1]};
    for(const auto& sketch:definition.evaluate(variant)){
        if(!sketch.ellipses.empty()||!sketch.elliptical_arcs.empty()||!sketch.bsplines.empty()||
           !sketch.symbols.empty()||!sketch.curve_trims.empty()||!sketch.offsets.empty())
            throw std::runtime_error("Unsupported symbol geometry");
        const auto point=[&](const std::string& id){
            const auto* p=sketch.find_point(id);
            if(!p)throw std::runtime_error("Missing native symbol point");
            return QPointF(p->x,p->y);
        };
        const auto layer=[&](const auto& curve)->QString{
            if(curve.centerline||curve.construction)return "CENTER";
            const auto it=definition.pens.find(sketch.id);
            if(it!=definition.pens.end()&&it->second.contains(curve.id)){
                const auto& pen=it->second.at(curve.id);
                if(pen=="green")return "THIN";
                if(pen=="yellow")return "DIM";
                if(pen=="red")return "HEAVY";
            }
            if((definition.frame_layout&&curve.id.starts_with(sketch.id+":frame:"))||
               (definition.reference_line_layout&&sketch.id==definition.id+":reference-line"))return "DIM";
            return "0";
        };
        for(const auto& l:sketch.segments)
            block.members.append(Shape{Kind::Line,{point(l.first_point_id),point(l.second_point_id)},layer(l)});
        for(const auto& c:sketch.circles){
            Shape s{Kind::Circle,{point(c.center_point_id)},layer(c)};
            s.radius=c.radius;block.members.append(s);
        }
        for(const auto& a:sketch.arcs){
            Shape s{Kind::Arc,{point(a.center_point_id)},layer(a)};
            s.radius=a.radius;
            s.start=a.start_angle*180./std::numbers::pi;
            s.span=std::fmod((a.end_angle-a.start_angle)*180./std::numbers::pi,360.);
            if(s.span<=0.)s.span+=360.;
            if(length(s.at(0)-point(a.start_point_id))>1.e-7||length(s.at(1)-point(a.end_point_id))>1.e-7)
                throw std::runtime_error("Inconsistent arc endpoints");
            block.members.append(s);
        }
        for(const auto& t:sketch.texts){
            if(t.flipped)throw std::runtime_error("Unsupported mirrored text");
            Shape s{Kind::Text,{{t.anchor_x,t.anchor_y}},"TEXT"};
            s.name=QString::fromStdString(t.value);s.radius=t.height;s.start=t.angle_degrees;
            s.textX=t.horizontal==sketcher::TextHorizontalAlignment::Left?0:
                t.horizontal==sketcher::TextHorizontalAlignment::Center?1:2;
            s.textY=t.vertical==sketcher::TextVerticalAlignment::Bottom?1:
                t.vertical==sketcher::TextVerticalAlignment::Middle?2:3;
            block.members.append(s);
        }
    }
    return block;
}
}
int main(int argc,char** argv){
    QGuiApplication app(argc,argv);
    try{
        const auto args=app.arguments();
        const bool check=args.size()==2&&args[1]=="--check";
        if(!check&&args.size()!=1)throw std::runtime_error("Run from the repository root with optional --check");
        if(QFontDatabase::addApplicationFont("config/fonts/osifont-lgpl3fe.ttf")<0)
            throw std::runtime_error("Missing symbol font");
        QFile start("config/templates/START_2D_mm.dxf");
        if(!start.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot open start drawing");
        const auto bytes=start.readAll();
        QDirIterator sources("config/symbols",{"*.symz"},QDir::Files,QDirIterator::Subdirectories);
        QSet<QString> generated;
        int total=0;
        while(sources.hasNext()){
            QFileInfo source(sources.next());
            const auto stem=source.completeBaseName();
            if(generated.contains(stem.toUpper()))throw std::runtime_error("Duplicate symbol filename");
            generated.insert(stem.toUpper());
            const auto definition=zima::symbols::Definition::load(std::filesystem::path(source.absoluteFilePath().toStdU16String()));
            Drawing doc;
            if(!doc.read(bytes)||doc.units!=4||!doc.shapes.empty()||!doc.canInsertBlock())
                throw std::runtime_error("Expected an empty millimetre template");
            Shape instance{Kind::Block,{{0,0}}};
            instance.radius=instance.span=1.;
            int count=0;
            for(const auto& [id,row]:definition.variants){
                auto block=convert(definition,id);
                for(auto& member:block.members){
                    const auto layer=layerForRole(doc.layers,member.layer);
                    if(!layer.isEmpty())member.layer=layer;
                }
                if(block.members.empty())continue;
                const auto name=stem+"-"+QString::fromStdString(id).toUpper().replace('/','-');
                if(doc.blocks.contains(name))throw std::runtime_error("Duplicate block name");
                doc.blocks.insert(name,block);
                if(id==definition.default_variant)instance.name=name;
                ++count;
            }
            if(instance.name.isEmpty())throw std::runtime_error("Missing default symbol variant");
            doc.shapes.insert(doc.next++,instance);
            auto data=doc.write();
            Drawing loaded;
            if(!loaded.read(data)||loaded.unhandled||loaded.shapes.size()!=1||
               loaded.shapes.first().name!=instance.name||loaded.blocks.size()!=doc.blocks.size())
                throw std::runtime_error("DXF round trip failed");
            for(auto it=doc.blocks.cbegin();it!=doc.blocks.cend();++it){
                const auto b=loaded.blocks.value(it.key());
                if(!b.complete||b.base!=it->base||b.members.size()!=it->members.size())
                    throw std::runtime_error("Variant changed on reopen");
                for(int i=0;i<b.members.size();++i){
                    const auto& before=it->members[i];const auto& after=b.members[i];
                    if(before.kind!=after.kind||before.layer!=after.layer||before.points!=after.points||
                       before.name!=after.name||before.radius!=after.radius||before.textX!=after.textX||
                       before.textY!=after.textY||std::abs(std::remainder(before.start-after.start,360.))>1.e-8||
                       std::abs(before.span-after.span)>1.e-8)throw std::runtime_error("Changed symbol geometry");
                }
            }
            const auto path=source.dir().filePath(stem+".dxf");
            if(check){
                QFile saved(path);
                if(!saved.open(QIODevice::ReadOnly)||saved.readAll().replace("\r\n","\n")!=data.replace("\r\n","\n"))
                    throw std::runtime_error("Stale symbol DXF: "+path.toStdString());
            }else{
                QSaveFile file(path);
                if(!file.open(QIODevice::WriteOnly)||file.write(data)!=data.size()||!file.commit())
                    throw std::runtime_error("Cannot write symbol DXF");
            }
            std::cout<<stem.toStdString()<<" "<<count<<'\n';total+=count;
        }
        if(!total)throw std::runtime_error("No symbol variants found");
        std::cout<<generated.size()<<" DXF files, "<<total<<" blocks\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
