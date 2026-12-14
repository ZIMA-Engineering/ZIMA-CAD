#pragma once
#include <QFileIconProvider>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QPainter>
#include <QRegularExpression>

namespace zima::app::cad_files {
// Numbered Pro/ENGINEER documents are current files in the browser. Native
// ZIMA backup versions are handled separately and must remain hidden.
inline QRegularExpressionMatch revision(const QString& name){
    static const QRegularExpression pattern(R"(^(.+)\.(prt|asm|drw|frm|neu)\.([0-9]+)$)",
        QRegularExpression::CaseInsensitiveOption);
    return pattern.match(name);
}
inline QString number(QString digits){
    qsizetype first=0;
    while(first+1<digits.size()&&digits[first]=='0')++first;
    return digits.remove(0,first);
}
inline bool later(const QString& a,const QString& b){
    return a.size()!=b.size()?a.size()>b.size():a>b;
}
inline void retainCurrent(QFileInfoList& entries){
    struct Version {QString number;int row;};
    QHash<QString,Version> latest;
    QSet<int> hidden;
    for(int row=0;row<entries.size();++row){
        const auto& file=entries.at(row);
        const auto name=file.fileName();
        if(name.isEmpty()||!name.back().isDigit())continue;
        const auto match=revision(name);
        if(!match.hasMatch()||file.isDir())continue;
        const auto key=file.completeBaseName().toCaseFolded();
        const auto digits=number(match.captured(3));
        auto it=latest.find(key);
        if(it==latest.end()){latest.insert(key,{digits,row});continue;}
        const bool newer=later(digits,it->number);
        hidden.insert(newer?it->row:row);
        if(newer)*it={digits,row};
    }
    if(!hidden.empty()){
        int kept=0;
        for(int i=0;i<entries.size();++i)if(!hidden.contains(i)){
            if(i!=kept)entries[kept]=std::move(entries[i]);
            ++kept;
        }
        entries.resize(kept);
    }
}
struct Family {QString id,label,extensions,badge;QRgb accent;};
inline const QList<Family>& families(){
    static const QList<Family> data{
        {"creo","Pro/E · Creo","drw frm neu","PE",0x80cc94},
        {"nx","NX · PRT","prt","NX",0x7ad9ed},
        {"sw","SOLIDWORKS","sldprt sldasm slddrw","SW",0xffa287},
        {"inventor","Inventor","ipt iam idw ipn","IV",0xffc356},
        {"dwg","DWG","dwg dwf dwfx dwt dws","DWG",0x93d4ff},
        {"catia","CATIA","catpart catproduct catdrawing cgr","CA",0xb5b0ff},
        {"edge","Solid Edge","par psm asm dft pwd","SE",0x80d4c2},
        {"freecad","FreeCAD","fcstd","FC",0xffb3bc},
        {"parasolid","Parasolid","x_t x_b xmt_txt xmt_bin","XT",0xc6de85},
        {"mitcad","MitCad","mitcad","MC",0xffcc88},
        {"gltf","Blender · glTF","glb blend","GL",0x79d6ef},
        {"solidcraft","SolidCraft","sc scprt scasm scdwg scdwgt solidcraft","SC",0x99ddf9},
        {"cad",{},"dgn sat sab jt brep obj 3mf ply 3dm f3d f3z ifc","CAD",0xb6d5f6}
    };
    return data;
}
inline const Family* family(const QString& ext,bool numbered=false){
    static const QHash<QString,const Family*> index=[]{
        QHash<QString,const Family*> items;
        for(const auto& item:families())for(const auto& s:item.extensions.split(' '))items.insert(s,&item);
        for(const auto& item:families())if(item.id=="creo")items.insert("prt.#",&item);
        return items;
    }();
    return index.value(numbered?QStringLiteral("prt.#"):ext,nullptr);
}
inline QString exclusion(const QFileInfo& file){
    const auto v=revision(file.fileName());
    if(v.hasMatch())return "*."+v.captured(2).toLower()+".*";
    return file.suffix().isEmpty()?QString{}:"*."+file.suffix().toLower();
}
// A neutral sheet and format label. All artwork is generated here.
inline QIcon badge(const QString& label,QRgb accent){
    static QHash<QString,QIcon> cache;
    if(const auto it=cache.constFind(label);it!=cache.cend())return *it;
    QIcon result;
    for(const int size:{16,20,24,32,48,64}){
        QPixmap pixmap(size,size);pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);p.setRenderHint(QPainter::Antialiasing);
        const auto r=size/24.;p.scale(r,r);
        p.setPen(QPen(QColor("#eaf3ff"),1.4));p.setBrush(QColor("#344557"));
        p.drawPolygon(QPolygonF{{4,22},{4,1},{15,1},{20,6},{20,22}});
        p.drawPolyline(QPolygonF{{15,1},{15,6},{20,6}});
        p.setPen(QPen(QColor::fromRgb(accent),1.6));p.drawLine(7,6,12,6);
        p.setPen(Qt::NoPen);p.setBrush(QColor::fromRgb(accent));p.drawRoundedRect(QRectF(.5,9,23,14),2,2);
        p.resetTransform();auto f=p.font();f.setBold(true);f.setPixelSize(qRound((label.size()>2?8.:10.)*r));
        p.setFont(f);p.setPen(QColor("#142331"));
        p.drawText(QRectF(0,9*r,size,13*r),Qt::AlignCenter,label);
        p.end();result.addPixmap(pixmap);
    }
    cache.insert(label,result);return result;
}
class Icons {
    QFileIconProvider provider;
    QHash<QString,QIcon> icons;
    QImage unknown;
public:
    QIcon forFile(const QFileInfo& file,const QString& type,bool numbered){
        const auto* group=family(type,numbered);
        const bool exchange=type=="step"||type=="stp"||type=="igs"||type=="iges"||type=="stl";
        if(!group&&!exchange)return {};
        const auto key=numbered?type+".#":type;
        if(auto it=icons.constFind(key);it!=icons.cend())return *it;
        QIcon icon;
        // A numeric suffix may be associated with an unrelated application.
        if(!numbered&&type!="dwg"){
            if(unknown.isNull())unknown=provider.icon(QFileInfo("sample.zc_unknown_format")).pixmap(32).toImage();
            icon=provider.icon(file);
            const auto bitmap=icon.pixmap(32).toImage();
            if(bitmap.isNull()||bitmap==unknown||bitmap==provider.icon(QFileIconProvider::File).pixmap(32).toImage())icon={};
        }
        if(icon.isNull())icon=group?badge(group->badge,group->accent):badge("CAD",0xb6d5f6);
        icons.insert(key,icon);return icon;
    }
};
}
