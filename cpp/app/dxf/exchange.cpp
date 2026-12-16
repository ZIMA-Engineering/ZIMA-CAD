#include "drawing.hpp"
#include <zima/document/dimension_layout_json.hpp>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <QtMath>
#include <numbers>
#include <stdexcept>

namespace zima::app::dxf {
namespace {
struct Tag {int code;QByteArray value;};
using Tags=QList<Tag>;
QByteArray str(double n){return QByteArray::number(n,'g',17);}
QByteArray hex(quint64 h){return QByteArray::number(h,16).toUpper();}
QByteArray tag(int id,const QByteArray& v){return QByteArray::number(id)+'\n'+v+'\n';}
QByteArray tag(int id,double v){return tag(id,str(v));}
QByteArray xy(int id,QPointF p){return tag(id,p.x())+tag(id+10,p.y())+tag(id+20,0.);}
QByteArray get(const Tags& t,int code,QByteArray fallback={}){
    for(const auto& item:t)if(item.code==code)return item.value;
    return fallback;
}
double number(const QByteArray& v){
    bool ok=false;const double d=v.toDouble(&ok);
    if(!ok||!std::isfinite(d)||std::abs(d)>1.e15)throw std::invalid_argument("Invalid coordinate");
    return d;
}
double num(const Tags& t,int code,double fallback=0){
    const auto v=get(t,code);return v.isEmpty()?fallback:number(v);
}
QPointF point(const Tags& t,int code){return {number(get(t,code)),number(get(t,code+10))};}
QString decode(const QByteArray& v,bool unicode){
    QString s=unicode?QString::fromUtf8(v):QString::fromLatin1(v);
    static const QRegularExpression esc(R"(\\U\+([0-9A-Fa-f]{4}))");
    int i=0;
    while(true){
        const auto m=esc.match(s,i);if(!m.hasMatch())break;
        s.replace(m.capturedStart(),7,QChar(m.captured(1).toUShort(nullptr,16)));i=int(m.capturedStart()+1);
    }
    return s;
}
QByteArray encode(const QString& text,bool unicode){
    if(unicode)return text.toUtf8();
    QByteArray bytes;
    for(const auto ch:text){
        if(ch.unicode()<128)bytes+=ch.toLatin1();
        else bytes+="\\U+"+hex(ch.unicode()).rightJustified(4,'0');
    }
    return bytes;
}
// Standard DIMSTYLE values are interoperable. Preserve the editable annotation
// strings (including literal overrides and symbols) separately from the picture.
constexpr auto appId="ZIMA_DXF_DIM";
constexpr auto setupId="ZIMA_DXF_SETUP";
QByteArray setupData(const DrawingDefaults& d){
    nlohmann::json j={{"ratio",d.ratio.toStdString()},{"paper",d.paper},{"show",d.show},
        {"style",d.style.toStdString()},{"pattern",d.pattern<builtInHatches?d.pattern:0},{"line",d.hatchLine.toStdString()},
        {"spacing",d.spacing},{"text",d.text},{"angle",d.angle}};
    if(!d.hatches.isEmpty()){
        for(const auto& h:d.hatches)
            j["hatches"].push_back({h.name.toStdString(),h.line.toStdString(),h.angle,h.spacing,h.cross});
        if(d.pattern>=builtInHatches)j["selectedHatch"]=d.pattern-builtInHatches;
    }
    if(!d.face.style.isEmpty())j["textStyle"]=d.face.style.toStdString();
    if(d.textX!=0||d.textY!=1)j["alignment"]={d.textX,d.textY};
    const auto bytes=QByteArray::fromStdString(j.dump()).toBase64();
    auto data=tag(1001,setupId);
    for(qsizetype i=0;i<bytes.size();i+=240)data+=tag(1000,bytes.mid(i,240));
    return data;
}
std::optional<DrawingDefaults> readSetup(const Tags& tags){
    bool ours=false;QByteArray bytes;
    for(const auto& t:tags){
        if(t.code==1001)ours=t.value==setupId;
        if(ours&&t.code==1000)bytes+=t.value;
    }
    if(bytes.isEmpty())return {};
    try{
        const auto j=nlohmann::json::parse(QByteArray::fromBase64(bytes).toStdString());
        DrawingDefaults d;
        d.ratio=QString::fromStdString(j.at("ratio").get<std::string>());
        d.style=QString::fromStdString(j.at("style").get<std::string>());
        d.hatchLine=QString::fromStdString(j.at("line").get<std::string>());
        d.paper=j.at("paper");d.show=j.at("show");d.pattern=j.at("pattern");
        d.spacing=j.at("spacing");d.text=j.at("text");d.angle=j.at("angle");
        if(j.contains("alignment")){
            d.textX=j.at("alignment").at(0);d.textY=j.at("alignment").at(1);
            if(d.textX<0||d.textX>2||d.textY<0||d.textY>3)return {};
        }
        d.face.style=QString::fromStdString(j.value("textStyle",std::string{}));
        if(!ratioFactor(d.ratio)||d.paper<0||d.paper>4||d.pattern<0||d.pattern>2||
           d.spacing<.000001||d.spacing>1.e8||d.text<.001||d.text>1.e8||std::abs(d.angle)>360||
           !QStringList{"BYLAYER","CONTINUOUS","DASHED","CENTER"}.contains(d.hatchLine))return {};
        if(j.contains("hatches")){
            QSet<QString> names;
            for(const auto& item:j.at("hatches")){
                HatchStyle h;
                h.name=QString::fromStdString(item.at(0).get<std::string>());
                h.line=QString::fromStdString(item.at(1).get<std::string>());
                h.angle=item.at(2);h.spacing=item.at(3);h.cross=item.at(4);
                if(h.name.trimmed().isEmpty()||h.name.size()>40||names.contains(h.name.toCaseFolded())||
                   d.hatches.size()>=32||std::abs(h.angle)>360||h.spacing<.000001||h.spacing>1.e8||
                   !QStringList{"BYLAYER","CONTINUOUS","DASHED","CENTER"}.contains(h.line))return {};
                names.insert(h.name.toCaseFolded());d.hatches.append(h);
            }
            const int index=j.value("selectedHatch",-1);
            if(index>=0&&index<d.hatches.size())d.pattern=index+builtInHatches;
        }
        return d;
    }catch(const std::exception&){return {};}
}
Style readStyle(const Tags& tags,bool table,Shape* dimension=nullptr){
    Style style;
    style.name=QString::fromUtf8(get(tags,table?2:3,"Standard"));
    if(table){
        style.scale=num(tags,40,1.);style.valueScale=num(tags,144,1.);
        style.text=num(tags,140,2.5);style.arrow=num(tags,41,2.5);
        style.precision=std::clamp(int(num(tags,271,2)),0,12);
        if(num(tags,142)>0)style.end=2;
    }
    bool ours=false;
    QByteArray bytes;
    for(const auto& t:tags){
        if(t.code==1001)ours=t.value==appId;
        if(ours&&t.code==1000)bytes+=t.value;
    }
    if(!bytes.isEmpty()){
        const auto json=nlohmann::json::parse(QByteArray::fromBase64(bytes).toStdString());
        if(dimension)dimension->arrowFlips=json.value("arrowFlips",0u)&3u;
        style.annotation=std::make_shared<kernel::DimensionTextStyle>(document::dimension_text_style_from_json(json));
        style.precision=style.annotation->decimals;
        style.end=std::clamp(json.at("end").get<int>(),0,2);
        style.text=json.at("text");style.arrow=json.at("arrow");
        style.scale=json.at("scale");style.valueScale=json.at("valueScale");
    }
    for(double n:{style.text,style.arrow,style.scale,style.valueScale})
        if(!(n>0.&&n<=1.e8))throw std::invalid_argument("Invalid dimension style");
    return style;
}
QByteArray styleData(const Style& style,unsigned flips){
    auto json=document::dimension_text_style_json(style.label());
    if(flips)json["arrowFlips"]=flips;
    json["text"]=style.text;json["arrow"]=style.arrow;json["end"]=style.end;
    json["scale"]=style.scale;json["valueScale"]=style.valueScale;
    const auto bytes=QByteArray::fromStdString(json.dump()).toBase64();
    if(bytes.size()>14000)throw std::invalid_argument("DXF annotation too large");
    auto data=tag(1001,appId);
    for(qsizetype i=0;i<bytes.size();i+=240)data+=tag(1000,bytes.mid(i,240));
    return data;
}
std::optional<Shape> parse(const Tags& t,bool unicode,bool dimensionPicture=false){
    Shape s;
    if(t.empty()||num(t,67)!=0||num(t,210)!=0||num(t,220)!=0||num(t,230,1)!=1||
        num(t,39)!=0||num(t,38)!=0||(num(t,66)!=0&&(t.front().value!="INSERT"||num(t,66)!=1))||num(t,60)!=0)return {};
    for(const auto& v:t)if(v.code>=30&&v.code<=33&&number(v.value)!=0)return {};
    const auto kind=t.front().value;
    s.layer=decode(get(t,8,"0"),unicode);
    s.color=int(num(t,62,256));s.rgb=int(num(t,420,-1));
    if(kind=="HATCH"&&(get(t,2)=="ZC_LINES"||get(t,2)=="ZC_CROSS")&&num(t,71)==0){
        auto data=std::make_shared<HatchData>();
        s.hatchLine=QString::fromLatin1(get(t,6,"BYLAYER")).toUpper();
        if(get(t,6).isEmpty()&&num(t,79)>0)s.hatchLine=num(t,79)==4?"CENTER":"DASHED";
        s.kind=Kind::Hatch;s.name=QString::fromLatin1(get(t,2));s.start=num(t,52);s.radius=num(t,41);
        const int paths=int(num(t,91));
        if(paths<1||paths>25000||s.radius<=1.e-8)return {};
        int k=0;
        while(k<t.size()&&t[k].code!=91)++k;
        auto consume=[&](int code){
            if(++k>=t.size()||t[k].code!=code)throw std::invalid_argument("Invalid hatch loop");
            return number(t[k].value);
        };
        for(int i=0;i<paths;++i){
            if(!(int(consume(92))&2)||consume(72)!=1||consume(73)!=1)return {};
            const int count=int(consume(93));
            if(count<2||count>100000)return {};
            Shape loop{Kind::Polyline};loop.closed=true;
            for(int j=0;j<count;++j){
                const double x=consume(10),y=consume(20);
                loop.points<<QPointF(x,y);loop.bulges<<consume(42);
            }
            if(consume(97)!=0)return {};
            data->loops<<loop;
        }
        s.points={QPointF(num(t,43),num(t,44))};s.hatch=data;
        if(s.outline().isEmpty())return {};
    }else if(kind=="SOLID"&&point(t,12)==point(t,13)){
        s.kind=Kind::Triangle;s.points={point(t,10),point(t,11),point(t,12)};
    }else if(kind=="LINE"){
        s.kind=Kind::Line;s.points={point(t,10),point(t,11)};
        if(length(s.points[0]-s.points[1])<1.e-10)return {};
    }else if(kind=="POINT")s.points={point(t,10)};
    else if(kind=="CIRCLE"||kind=="ARC"){
        s.kind=kind=="ARC"?Kind::Arc:Kind::Circle;
        s.points={point(t,10)};s.radius=num(t,40);
        if(s.radius<=0)return {};
        if(kind=="ARC"){
            s.start=num(t,50);s.span=std::fmod(num(t,51)-s.start,360.);
            if(s.span<=0)s.span+=360;
        }
    }else if(kind=="ELLIPSE"){
        const auto c=point(t,10),u=point(t,11);
        const auto ratio=num(t,40);
        if(!(ratio>0.&&ratio<=1.&&length(u)*ratio>1.e-8))return {};
        s.kind=Kind::Ellipse;s.points={c,c+u};s.radius=length(u)*ratio;
        s.start=num(t,41)*180./std::numbers::pi;
        s.span=(num(t,42,2*std::numbers::pi)-num(t,41))*180./std::numbers::pi;
        if(s.span<0.)s.span+=360.;
        if(s.span<1.e-10||s.span>360.+1.e-10)return {};
        if(s.span>360.-1.e-10)s.span=360.;
    }else if(kind=="LWPOLYLINE"||kind=="SPLINE"){
        const bool spline=kind=="SPLINE";
        s.kind=spline?Kind::Spline:Kind::Polyline;
        s.closed=int(num(t,70))&1;
        if(spline&&(s.closed||(int(num(t,70))&2)))return {};
        if(!spline&&num(t,43)!=0)return {};
        s.degree=int(num(t,71));
        bool pending=false,fitY=false;
        for(const auto& v:t){
            if(v.code==10){
                if(pending)return {};
                pending=true;s.points.append(QPointF(number(v.value),0));if(!spline)s.bulges<<0.;
            }else if(v.code==20){
                if(!pending)return {};
                s.points.back().setY(number(v.value));pending=false;
            }else if(spline&&v.code==11){
                if(fitY)return {};
                s.fitPoints.append(QPointF(number(v.value),0));fitY=true;
            }else if(spline&&v.code==21){
                if(!fitY)return {};
                s.fitPoints.last().setY(number(v.value));fitY=false;
            }else if(spline&&v.code==40)s.knots<<number(v.value);
            else if(spline&&v.code==41)s.weights<<number(v.value);
            else if(!spline&&(v.code==40||v.code==41)&&number(v.value)!=0)return {};
            else if(!spline&&v.code==42&&!s.bulges.isEmpty())s.bulges.back()=number(v.value);
        }
        if(pending||s.points.size()<2||num(t,spline?73:90)!=s.points.size())return {};
        if(spline&&num(t,72)!=s.knots.size())return {};
        if(spline){
            if(s.degree<1||s.degree>25||s.points.size()<=s.degree||s.knots.isEmpty())return {};
            if(fitY||s.fitPoints.size()!=num(t,74))return {};
            // Retain foreign fit conventions and tangent constraints verbatim.
            if(!s.fitPoints.empty()){
                Shape expected;
                if(s.degree!=3||!s.weights.empty()||s.fitPoints.size()>10000||
                   !get(t,12).isEmpty()||!get(t,13).isEmpty()||!expected.interpolate(s.fitPoints)||
                   expected.points.size()!=s.points.size()||expected.knots.size()!=s.knots.size())return {};
                for(int i=0;i<s.points.size();++i)if(length(expected.points[i]-s.points[i])>1.e-7)return {};
                for(int i=0;i<s.knots.size();++i)if(std::abs(expected.knots[i]-s.knots[i])>1.e-12)return {};
            }
            static_cast<void>(s.at(.5));
        }
    }else if(kind=="INSERT"){
        if(num(t,70,1)!=1||num(t,71,1)!=1)return {};
        s.kind=Kind::Block;s.name=decode(get(t,2),unicode);s.points={point(t,10)};
        s.radius=num(t,41,1);s.span=num(t,42,1);s.start=num(t,50);
        if(std::abs(s.radius)<1.e-12||std::abs(std::abs(s.radius)-std::abs(s.span))>1.e-10)return {};
    }else if(kind=="DIMENSION"&&get(t,2).startsWith("*DZC")){
        const int type=int(num(t,70))&7;
        s.kind=Kind::Dimension;s.name=decode(get(t,2),unicode);
        if(type<=1){
            s.points={point(t,13),point(t,14),point(t,10)};
            if(type==0)s.dimensionAngle=num(t,50);
        }else if(type==3||type==4){
            s.dimensionKind=type==3?DimKind::Diameter:DimKind::Radius;
            s.points={point(t,10),point(t,15)};
            if(get(t,15).isEmpty()||dimensionValue(s)<1.e-8)return {};
        }else if(type==5){
            s.dimensionKind=DimKind::Angular;
            s.points={point(t,13),point(t,14),point(t,10),point(t,15)};
            if(get(t,15).isEmpty()||dimensionParts(s).isEmpty())return {};
        }else return {};
        if((int(num(t,70))&128)&&!get(t,11).isEmpty()){
            const auto [a,b]=dimensionLine(s);
            if(length(b-a)>1.e-10)s.textShift=QPointF::dotProduct(point(t,11)-(a+b)*.5,(b-a)/length(b-a));
        }
        s.style=readStyle(t,false,&s);
        s.style.name=decode(get(t,3,"Standard"),unicode);
    }else if(kind=="MTEXT"&&dimensionPicture){
        // A single, unformatted label inside a dimension's anonymous block.
        // Leave wrapped text, fields, background masks and rich text opaque.
        const int attachment=int(num(t,71,1));
        s.name=decode(get(t,1),unicode);
        if(attachment<1||attachment>9||s.name.isEmpty()||!get(t,3).isEmpty()||
           s.name.contains('\\')||s.name.contains('{')||s.name.contains('}')||
           s.name.contains("%%")||s.name.contains("%<")||s.name.contains('\n')||
           num(t,41)!=0||num(t,90)!=0||num(t,72)==3||num(t,50)!=0)return {};
        s.kind=Kind::Text;s.face.style=decode(get(t,7),unicode);
        s.textX=(attachment-1)%3;s.textY=3-(attachment-1)/3;
        s.radius=num(t,40);s.points={point(t,10)};
        if(s.radius<=0)return {};
        if(!get(t,11).isEmpty()){
            const auto v=point(t,11);
            if(length(v)<1.e-12)return {};
            s.start=qRadiansToDegrees(std::atan2(v.y(),v.x()));
        }
    }else if(kind=="DIMENSION"&&get(t,2).startsWith("*D")&&num(t,12)==0&&num(t,22)==0&&num(t,51)==0){
        s.kind=Kind::Block;s.name=decode(get(t,2),unicode);
        s.points={QPointF{}};s.radius=s.span=1.;
    }else if(kind=="TEXT"||kind=="ATTDEF"||kind=="ATTRIB"){
        if(kind!="TEXT"){
            if(num(t,70)!=0||num(t,71)!=0||!get(t,101).isEmpty())return {};
            s.attributeTag=decode(get(t,2),unicode);
            if(s.attributeTag.isEmpty())return {};
        }
        s.kind=Kind::Text;s.face.style=decode(get(t,7),unicode);
        s.textX=int(num(t,72));s.textY=int(num(t,kind=="TEXT"?73:74));
        if(s.textX<0||s.textX>2||s.textY<0||s.textY>3)return {};
        s.points={(s.textX||s.textY)&&!get(t,11).isEmpty()?point(t,11):point(t,10)};
        s.name=decode(get(t,1),unicode);s.radius=num(t,40);s.start=num(t,50);
        if(s.radius<=0)return {};
    }else return {};
    return s;
}
}
bool Drawing::read(const QByteArray& data){
    *this=Drawing{};
    if(data.contains('\0')||data.isEmpty())return false;
    original=data;
    QByteArray section,table;
    QString block;
    bool eof=false;
    layers.insert("0",Layer{});
    Tags tags;
    // Keep an INSERT with a sequence private until all simple attributes match.
    // Unknown or incomplete sequences stay opaque, including their children.
    int sequence=-1;
    Shape instance;
    QMap<QString,Shape> expected;
    QMap<QString,int> children;
    auto accept=[&]{
        if(tags.isEmpty())return;
        const int id=int(offsets.size()-1);
        const auto type=tags.front().value;
        const auto name=get(tags,2);
        if(sequence>=0){
            if(type=="SEQEND"&&expected.isEmpty()){
                shapes.insert(sequence,instance);
                children.insert(QString{},id);
                attributeRecords.insert(sequence,children);
                sequence=-1;return;
            }
            if(type=="ATTRIB"){
                try{
                    const auto value=parse(tags,unicode);
                    if(value&&expected.contains(value->attributeTag)){
                        const auto& field=*expected.constFind(value->attributeTag);
                        if(field.layer==value->layer&&field.textX==value->textX&&field.textY==value->textY&&
                           length(field.points.first()-value->points.first())<1.e-6&&
                           std::abs(field.radius-value->radius)<1.e-6&&
                           std::abs(std::remainder(field.start-value->start,360.))<1.e-6){
                            instance.attributes.insert(value->attributeTag,value->name);
                            children.insert(value->attributeTag,id);
                            expected.remove(value->attributeTag);
                            return;
                        }
                    }
                }catch(const std::exception&){}
            }
            completeModel=false;unhandled+=id-sequence;sequence=-1;
        }
        if(type=="SECTION"){
            section=name;
            if(section=="HEADER"){
                header=id;
                for(int i=1;i+1<tags.size();++i)if(tags[i].code==9){
                    auto key=tags[i].value, v=tags[i+1].value;
                    if(key=="$ACADVER"){modern=v>="AC1012";canWeight=v>="AC1015";unicode=v>="AC1021";}
                    if(key=="$INSUNITS")units=v.toInt();
                    if(key=="$LTSCALE"&&v.toDouble()>0.&&std::isfinite(v.toDouble()))loadedLineScale=lineScale=v.toDouble();
                    if(key=="$INSBASE"){
                        for(int j=i+1;j<tags.size()&&tags[j].code!=9;++j){
                            if(tags[j].code==10)insertionBase.setX(number(tags[j].value));
                            if(tags[j].code==20)insertionBase.setY(number(tags[j].value));
                        }
                    }
                    if(key=="$CLAYER")current=decode(v,unicode);
                }
            }
        }else if(type=="ENDSEC"){
            if(section=="ENTITIES")entitiesEnd=id;
            if(section=="BLOCKS")blocksEnd=id;
            section.clear();
        }else if(type=="EOF")eof=true;
        else if(section=="TABLES"){
            if(type=="TABLE"){
                table=name;
                if(name=="STYLE"){fontTable=id;fontOwner=get(tags,5);}
                if(name=="DIMSTYLE"){styleTable=id;styleOwner=get(tags,5);}
                if(name=="APPID"){appTable=id;appOwner=get(tags,5);}
                if(name=="LAYER"){layerTable=id;layerOwner=get(tags,5);}
                if(name=="BLOCK_RECORD"){blockTable=id;blockOwner=get(tags,5);}
            }else if(type=="ENDTAB"){
                if(table=="STYLE")fontEnd=id;
                if(table=="DIMSTYLE")styleEnd=id;
                if(table=="APPID")appEnd=id;
                if(table=="LAYER")layerEnd=id;
                if(table=="BLOCK_RECORD")blockTableEnd=id;
                table.clear();
            }else if(type=="APPID"&&name==appId)registered=true;
            else if(type=="APPID"&&name==setupId)settingsRegistered=true;
            else if(type=="LTYPE"&&table=="LTYPE"){
                const auto key=decode(name,unicode).toUpper();lineTypes.insert(key);
                QList<double> pattern;
                for(const auto& tag:tags)if(tag.code==49)pattern<<std::abs(tag.value.toDouble());
                if(!pattern.empty()&&pattern.size()%2==0&&pattern.size()<=64&&
                   std::all_of(pattern.cbegin(),pattern.cend(),[](double n){return std::isfinite(n)&&n<=1.e8;}))
                    dashPatterns.insert(key,pattern);
            }
            else if(type=="STYLE"&&table=="STYLE"){
                if(fontId.isEmpty()||name.toUpper()=="STANDARD")fontId=get(tags,5);
                textFonts.insert(decode(name,unicode),decode(get(tags,3),unicode));
            }
            else if(type=="DIMSTYLE"&&table=="DIMSTYLE"){
                const auto key=decode(name,unicode);
                originalStyles.insert(key);
                try{
                    auto style=readStyle(tags,true);style.name=key;styles[key]=style;
                    loadedStyles[key]=style;styleRecords[id]=key;
                }catch(const std::exception&){/* Preserve unsupported records unchanged. */}
            }else if(type=="LAYER"&&table=="LAYER"){
                const QString key=decode(name,unicode);
                const int aci=get(tags,62,"7").toInt(),flags=get(tags,70).toInt();
                layers[key]={std::clamp(std::abs(aci),1,255),aci>=0&&!(flags&1),bool(flags&4),get(tags,420,"-1").toInt()};
                layers[key].weight=get(tags,370,"-3").toInt();
                layers[key].lineType=decode(get(tags,6,"CONTINUOUS"),unicode).toUpper();
                layerRecords[id]=key;layerNames[key]=name;
                if(key=="0"){settingsLayer=id;loadedDefaults=defaults=readSetup(tags);}
            }else if(type=="BLOCK_RECORD"&&name.toUpper()=="*MODEL_SPACE")owner=get(tags,5);
        }else if(section=="BLOCKS"||section=="ENTITIES"){
            if(type=="BLOCK"){
                block=decode(name,unicode);blockNames[block]=name;
                blocks[block].base=point(tags,10);
                if((get(tags,70).toInt()&~3)||get(tags,30,"0").toDouble()!=0.)blocks[block].complete=false;
            }else if(type=="ENDBLK")block.clear();
            else if(section=="ENTITIES"||!block.isEmpty()){
                if(section=="ENTITIES"&&get(tags,67)=="1")return;
                try {
                    auto shape=parse(tags,unicode,section=="BLOCKS"&&block.startsWith("*D"));
                    if(type=="DIMENSION"&&shape&&shape->kind==Kind::Block){
                        // Render only an intact, untransformed picture. Never
                        // infer a measurement or replace the author's label.
                        const auto def=blocks.constFind(shape->name);
                        if(section=="ENTITIES"&&def!=blocks.cend()&&def->complete&&def->base.isNull()&&
                           !def->members.empty()&&std::none_of(def->members.cbegin(),def->members.cend(),
                            [](const Shape& p){return p.kind==Kind::Block||!p.attributeTag.isEmpty();})){
                            completeModel=false;
                            if(!layers.contains(shape->layer))layers.insert(shape->layer,Layer{});
                            dimensionPictures.append(*shape);
                            return;
                        }
                        shape.reset();
                    }
                    if(type=="ATTRIB"||(type=="ATTDEF"&&section!="BLOCKS"))shape.reset();
                    if(shape&&type=="INSERT"&&num(tags,66)==1){
                        const auto def=blocks.constFind(shape->name);
                        if(section=="ENTITIES"&&def!=blocks.cend()&&def->complete){
                            expected.clear();children.clear();
                            const auto map=shape->blockTransform(def->base);
                            for(const auto& field:def->members)if(!field.attributeTag.isEmpty()){
                                if(expected.contains(field.attributeTag)){expected.clear();break;}
                                expected.insert(field.attributeTag,field.moved(map));
                            }
                            if(!expected.isEmpty()){instance=*shape;sequence=id;return;}
                        }
                        shape.reset();
                    }
                    if(!shape){if(section=="BLOCKS")blocks[block].complete=false;else completeModel=false;++unhandled;return;}
                    if(section=="BLOCKS"&&(get(tags,370,"-1").toInt()!=-1||
                        get(tags,6,"BYLAYER").toUpper()!="BYLAYER"||!get(tags,1001).isEmpty()))
                        blocks[block].complete=false;
                    if(!layers.contains(shape->layer))layers.insert(shape->layer,Layer{});
                    if(section=="ENTITIES")shapes.insert(id,*shape);
                    else blocks[block].members.append(*shape);
                }catch(const std::exception&){if(section=="BLOCKS")blocks[block].complete=false;else completeModel=false;++unhandled;}
            }
        }
    };
    try{
        for(qsizetype pos=0;pos<data.size();){
            const auto begin=pos;
            auto nextLine=[&]{
                auto end=data.indexOf('\n',pos);if(end<0)end=data.size();
                const auto v=data.mid(pos,end-pos).trimmed();pos=end+1;return v;
            };
            auto line=nextLine();
            if(begin==0&&line.startsWith("\xEF\xBB\xBF"))line.remove(0,3);
            if(line.isEmpty()&&data.mid(begin).trimmed().isEmpty())break;
            bool ok=false;const int key=line.toInt(&ok);
            if(!ok||pos>=data.size()||key<0||key>1071)return false;
            const auto v=nextLine();
            if(key==0){
                accept();tags.clear();offsets<<begin;
            }
            if(key==5||key==105){const auto h=v.toULongLong(&ok,16);if(ok&&h<UINT64_MAX-10000000)seed=std::max(seed,quint64(h+1));}
            if(!offsets.empty())tags.append(Tag{key,v});
        }
        accept();
    }catch(const std::exception&){return false;}
    if(!eof||entitiesEnd<0)return false;
    offsets<<data.size();next=int(offsets.size());canAddLayer=layerEnd>layerTable&&layerTable>=0;
    if(!layers.contains(current))current="0";
    // A legacy drawing without a DIMSTYLE table can still be edited. The
    // editor's fallback Standard entry must not synthesize a missing table.
    if(!canAddStyle())originalStyles.insert("Standard");
    // Recover the style from our dimension picture, including the
    // displayed precision. Foreign dimensions remain opaque and unmodified.
    for(auto& shape:shapes){
        if(shape.kind!=Kind::Dimension||shape.style.annotation)continue;
        const auto it=blocks.constFind(shape.name);
        if(it==blocks.cend())continue;
        const auto& parts=it->members;
        if(parts.size()<4||parts.last().kind!=Kind::Text)continue;
        const auto& text=parts.last();
        const auto& end=parts[parts.size()-2];
        if(end.points.size()<2)continue;
        auto& style=shape.style;
        style.text=text.radius;
        style.precision=std::clamp(int(text.name.size()-text.name.indexOf('.')-1),0,8);
        if(!text.name.contains('.'))style.precision=0;
        if(end.kind==Kind::Triangle){
            style.end=0;
            style.arrow=length((end.points[1]+end.points[2])*.5-end.points[0]);
        }else if(end.kind==Kind::Line){
            const auto& previous=parts[parts.size()-3];
            style.end=previous.kind==Kind::Line&&previous.points[0]==end.points[0]?1:2;
            style.arrow=length(end.points[1]-end.points[0])/(style.end==1?std::hypot(1.,.22):std::sqrt(2.));
        }
    }
    if(defaults){
        defaults->lineScale=lineScale/ratioFactor(defaults->ratio);
        loadedDefaults=defaults;
    }
    if(defaults){
        defaults->face.file=fontFile(defaults->face.style);
        loadedDefaults=defaults;
    }
    for(auto& shape:shapes)if(!shape.face.style.isEmpty())shape.face.file=fontFile(shape.face.style);
    for(auto& block:blocks)for(auto& shape:block.members)
        if(!shape.face.style.isEmpty())shape.face.file=fontFile(shape.face.style);
    loaded=shapes;loadedLayers=layers;
    return true;
}

namespace {
// Replace only the named tags in a control record. Unknown entries, handles,
// external application data and paper-space records retain their original bytes.
QByteArray rewrite(const QByteArray& original,QMap<int,QByteArray> fields,QMap<QByteArray,QByteArray> vars={},
                   QByteArray replaceApp={},QByteArray payload={}){
    QByteArray result,variable,extensions;
    bool extended=false,omit=false;
    for(qsizetype pos=0;pos<original.size();){
        auto start=pos;
        auto next=[&]{
            auto end=original.indexOf('\n',pos);if(end<0)end=original.size();
            auto s=original.mid(pos,end-pos).trimmed();pos=end+1;return s;
        };
        int code=next().toInt();auto val=next();
        if(code==1001){extended=true;omit=!replaceApp.isEmpty()&&val==replaceApp;}
        if(extended){if(!omit)extensions+=original.mid(start,pos-start);continue;}
        if(!variable.isEmpty()&&vars.contains(variable))result+=tag(code,vars.take(variable));
        else if(fields.contains(code))result+=tag(code,fields.take(code));
        else result+=original.mid(start,pos-start);
        variable=code==9?val:QByteArray{};
    }
    for(auto i=fields.cbegin();i!=fields.cend();++i)result+=tag(i.key(),i.value());
    if(vars.contains("$LTSCALE"))result+=tag(9,"$LTSCALE")+tag(40,vars.value("$LTSCALE"));
    if(vars.contains("$CLAYER"))result+=tag(9,"$CLAYER")+tag(8,vars.value("$CLAYER"));
    return result+extensions+payload;
}
}
QByteArray Drawing::write() const {
    quint64 cursor=seed;
    const auto fresh=[&]{return hex(cursor++);};
    auto layer=[&](const QString& name){return layerNames.value(name,encode(name,unicode));};
    auto source=[&](int i){return original.mid(offsets[i],offsets[i+1]-offsets[i]);};
    auto oldId=[&](int id){
        auto record=source(id).split('\n');
        for(int j=0;j+1<record.size();j+=2)if(record[j].trimmed()=="5")return record[j+1].trimmed();
        return QByteArray{};
    };
    // Keep source presentation tags and application data when an existing
    // curve is edited. Never copy a source handle to a newly created entity.
    const auto retainExtras=[&](int id,QByteArray output){
        QByteArray attributes,extended;
        const auto lines=source(id).split('\n');
        bool xdata=false,skipStyle=false;
        for(int i=0;i+1<lines.size();i+=2){
            const auto code=lines[i].trimmed().toInt();
            if(code==1001){
                xdata=true;
                skipStyle=loaded.value(id).kind==Kind::Dimension&&lines[i+1].trimmed()==appId;
            }
            if(skipStyle)continue;
            if(xdata)extended+=lines[i]+'\n'+lines[i+1]+'\n';
            else if((code==6&&loaded.value(id).kind!=Kind::Hatch)||code==48||code==370||code==440||code==390||code==347)
                attributes+=lines[i]+'\n'+lines[i+1]+'\n';
        }
        const auto index=output.indexOf("\n8\n");
        if(index>=0)output.insert(index+1,attributes);
        return output+extended;
    };
    auto subclass=[&](const char* v){return modern?tag(100,v):QByteArray{};};
    auto record=[&](const QByteArray& type,const QByteArray& parent,const QByteArray& handle=QByteArray{}){
        QByteArray b=tag(0,type);
        if(modern||!handle.isEmpty())b+=tag(5,handle.isEmpty()?fresh():handle);
        if(modern&&!parent.isEmpty())b+=tag(330,parent);
        return b;
    };
    // Keep imported STYLE records intact and emit only new styles actually in use.
    QMap<QString,QString> newFonts;
    auto useFace=[&](const TextFace& face){
        if(!face.style.isEmpty()&&!face.file.isEmpty()&&canAddFont()&&!textFonts.contains(face.style)
            &&fontFile(face.style).isEmpty())newFonts.insert(face.style,face.file);
    };
    auto fontTag=[&](const Shape& shape){
        useFace(shape.face);
        return shape.face.style.isEmpty()?QByteArray{}:tag(7,encode(shape.face.style,unicode));
    };
    if(defaults)useFace(defaults->face);
    bool writeApp=false;
    auto metadata=[&](const Style& style,unsigned flips=0){
        if(appEnd<0&&!registered)return QByteArray{};
        writeApp=true;
        return styleData(style,flips);
    };
    // ACAD DSTYLE is understood by external CADs. An imported ACAD section
    // belongs to its source. Only rewrite the exact override we emitted.
    const auto overrides=[](const Style& style){
        return tag(1001,"ACAD")+tag(1000,"DSTYLE")+tag(1002,"{")+
            tag(1070,40.)+tag(1040,style.scale)+tag(1070,144.)+tag(1040,style.valueScale)+
            tag(1070,140.)+tag(1040,style.text)+tag(1070,41.)+tag(1040,style.arrow)+
            tag(1070,271.)+tag(1070,style.precision)+tag(1002,"}");
    };
    auto entity=[&](const Shape& s,const QByteArray& parent,const QByteArray& handle=QByteArray{}){
        auto prefix=[&](const char* type){
            auto b=record(type,parent,handle)+subclass("AcDbEntity")+tag(8,layer(s.layer));
            if(s.color!=256)b+=tag(62,s.color);
            if(s.rgb>=0)b+=tag(420,s.rgb);
            return b;
        };
        const auto p=s.points.front();
        if(s.kind==Kind::Hatch&&s.hatch){
            const auto type=s.hatchLine=="BYLAYER"?layers.value(s.layer).lineType:s.hatchLine;
            QList<double> dashes;
            if(type.startsWith("DASHED")||type.startsWith("HIDDEN"))dashes={2.,-1.};
            else if(type.startsWith("CENTER"))dashes={4.,-1.,.5,-1.};
            auto b=prefix("HATCH");
            if(s.hatchLine=="BYLAYER"||lineTypes.contains(s.hatchLine))b+=tag(6,s.hatchLine.toLatin1());
            b+=subclass("AcDbHatch")+xy(10,{})+tag(210,0)+tag(220,0)+tag(230,1)+
                tag(2,s.name.toLatin1())+tag(70,0)+tag(71,0)+tag(91,s.hatch->loops.size());
            bool outer=true;
            for(const auto& loop:s.hatch->loops){
                b+=tag(92,outer?3:2)+tag(72,1)+tag(73,1)+tag(93,loop.points.size());
                outer=false;
                for(int i=0;i<loop.points.size();++i)
                    b+=tag(10,loop.points[i].x())+tag(20,loop.points[i].y())+tag(42,loop.bulges.value(i));
                b+=tag(97,0);
            }
            const int count=s.name=="ZC_CROSS"?2:1;
            b+=tag(75,0)+tag(76,2)+tag(52,s.start)+tag(41,s.radius)+tag(77,0)+tag(78,count);
            for(int i=0;i<count;++i){
                const auto angle=s.start+90*i;
                const double radians=angle*std::acos(-1.)/180.;
                b+=tag(53,angle)+tag(43,p.x())+tag(44,p.y())+
                   tag(45,-s.radius*std::sin(radians))+tag(46,s.radius*std::cos(radians))+tag(79,dashes.size());
                for(double dash:dashes)b+=tag(49,dash*s.radius);
            }
            return b+tag(98,1)+tag(10,p.x())+tag(20,p.y());
        }
        if(s.kind==Kind::Triangle)return prefix("SOLID")+subclass("AcDbTrace")+
            xy(10,p)+xy(11,s.points[1])+xy(12,s.points[2])+xy(13,s.points[2]);
        if(s.kind==Kind::Point)return prefix("POINT")+subclass("AcDbPoint")+xy(10,p);
        if(s.kind==Kind::Line)return prefix("LINE")+subclass("AcDbLine")+xy(10,p)+xy(11,s.points[1]);
        if(s.kind==Kind::Ellipse){
            const auto u=s.points[1]-p;
            const auto first=s.span>=360.?0.:s.start;
            const auto last=first+s.span;
            return prefix("ELLIPSE")+subclass("AcDbEllipse")+xy(10,p)+xy(11,u)+
                tag(210,0.)+tag(220,0.)+tag(230,1.)+tag(40,s.radius/length(u))+
                tag(41,first*std::numbers::pi/180.)+tag(42,(last>360.?last-360.:last)*std::numbers::pi/180.);
        }
        if(s.kind==Kind::Circle||s.kind==Kind::Arc){
            auto b=prefix(s.kind==Kind::Circle?"CIRCLE":"ARC")+subclass("AcDbCircle")+xy(10,p)+tag(40,s.radius);
            auto degrees=[](double v){return std::fmod(std::fmod(v,360.)+360.,360.);};
            if(s.kind==Kind::Arc)b+=subclass("AcDbArc")+tag(50,degrees(s.start))+tag(51,degrees(s.start+s.span));
            return b;
        }
        if(s.kind==Kind::Polyline){
            auto b=prefix("LWPOLYLINE")+subclass("AcDbPolyline")+tag(90,s.points.size())+tag(70,s.closed?1:0);
            for(int j=0;j<s.points.size();++j){
                b+=tag(10,s.points[j].x())+tag(20,s.points[j].y());
                if(s.bulges.value(j)!=0)b+=tag(42,s.bulges[j]);
            }
            return b;
        }
        if(s.kind==Kind::Spline){
            auto knots=s.knots;
            if(knots.empty()){
                int n=int(s.points.size())-s.degree;
                for(int i=-s.degree;i<=int(s.points.size());++i)knots<<std::clamp(i,0,n)/double(n);
            }
            auto b=prefix("SPLINE")+subclass("AcDbSpline")+tag(210,0.)+tag(220,0.)+tag(230,1.)+tag(70,s.weights.empty()?8:12)
                +tag(71,s.degree)+tag(72,knots.size())+tag(73,s.points.size())+tag(74,s.fitPoints.size());

            for(auto k:knots)b+=tag(40,k);
            for(auto w:s.weights)b+=tag(41,w);
            for(auto q:s.points)b+=xy(10,q);
            for(auto q:s.fitPoints)b+=xy(11,q);
            return b;
        }
        if(s.kind==Kind::Block)return prefix("INSERT")+subclass("AcDbBlockReference")+
            (s.attributes.empty()?QByteArray{}:tag(66,1.))+tag(2,blockNames.value(s.name,encode(s.name,unicode)))+xy(10,p)+tag(41,s.radius)+tag(42,s.span)+tag(43,1.)+tag(50,s.start);
        if(s.kind==Kind::Text&&!s.attributeTag.isEmpty()){
            const auto key=encode(s.attributeTag,unicode);
            return prefix("ATTDEF")+subclass("AcDbText")+xy(10,p)+tag(40,s.radius)+tag(1,encode(s.name,unicode))+
                fontTag(s)+tag(50,s.start)+tag(72,s.textX)+xy(11,p)+subclass("AcDbAttributeDefinition")+
                tag(3,key)+tag(2,key)+tag(70,0.)+tag(74,s.textY);
        }
        if(s.kind==Kind::Text)return prefix("TEXT")+subclass("AcDbText")+xy(10,p)+tag(40,s.radius)+
            tag(1,encode(s.name,unicode))+fontTag(s)+tag(50,s.start)+tag(72,s.textX)+xy(11,p)+subclass("AcDbText")+tag(73,s.textY);
        const auto parts=dimensionParts(s);
        if(parts.isEmpty())throw std::runtime_error("Invalid dimension");
        const auto& text=parts.back();
        int type=s.dimensionAngle?0:1;
        QPointF definition=dimensionLine(s).second;
        QByteArray geometry;
        if(s.dimensionKind==DimKind::Angular){
            type=5;definition=s.points[2];
            geometry=subclass("AcDb3PointAngularDimension")+xy(13,p)+xy(14,s.points[1])+xy(15,s.points[3]);
        }else if(s.dimensionKind==DimKind::Radius||s.dimensionKind==DimKind::Diameter){
            type=s.dimensionKind==DimKind::Radius?4:3;definition=p;
            geometry=subclass(type==4?"AcDbRadialDimension":"AcDbDiametricDimension")+
                xy(15,s.points[1])+tag(40,std::max(0.,s.textShift-dimensionValue(s)*.5));
        }else{
            geometry=subclass("AcDbAlignedDimension")+xy(13,p)+xy(14,s.points[1]);
            if(s.dimensionAngle)geometry+=tag(50,*s.dimensionAngle)+subclass("AcDbRotatedDimension");
        }
        return prefix("DIMENSION")+subclass("AcDbDimension")+tag(2,encode(s.name,unicode))+
            xy(10,definition)+xy(11,text.points[0])+tag(70,32.+type+(s.textShift!=0.?128.:0.))+
            tag(1,encode(text.name,unicode))+tag(3,encode(s.style.name,unicode))+geometry+metadata(s.style,s.arrowFlips);
    };
    QByteArray styleEntries;
    int styleCount=0;
    for(const auto& style:styles){
        if(originalStyles.contains(style.name))continue;
        if(!canAddStyle())throw std::runtime_error("Missing dimension style table");
        styleEntries+=tag(0,"DIMSTYLE")+tag(105,fresh())+tag(330,styleOwner)+
            subclass("AcDbSymbolTableRecord")+subclass("AcDbDimStyleTableRecord")+tag(2,encode(style.name,unicode))+
            tag(70,0.)+tag(40,style.scale)+tag(41,style.arrow)+tag(140,style.text)+
            tag(142,style.end==2?style.arrow*.5:0.)+tag(144,style.valueScale)+tag(271,style.precision);
        if(!fontId.isEmpty())styleEntries+=tag(340,fontId);
        styleEntries+=metadata(style);++styleCount;
    }
    QByteArray blockEntries,definitions,newLayers,added;
    QMap<int,QByteArray> changed;
    int count=0;
    const auto define=[&](const QString& name,QPointF base,const QList<Shape>& members,bool anonymous){
        if(blockTable<0||blocksEnd<0||blockTableEnd<0)throw std::runtime_error("Missing block table");
        auto key=encode(name,unicode),id=fresh();
        blockEntries+=record("BLOCK_RECORD",blockOwner,id)+subclass("AcDbSymbolTableRecord")
            +subclass("AcDbBlockTableRecord")+tag(2,key);
        const bool fields=std::any_of(members.cbegin(),members.cend(),[](const auto& m){return !m.attributeTag.isEmpty();});
        definitions+=record("BLOCK",id)+subclass("AcDbEntity")+tag(8,"0")+subclass("AcDbBlockBegin")+
            tag(2,key)+tag(70,anonymous?1:fields?2:0)+xy(10,base)+tag(3,key)+tag(1,"");
        for(const auto& item:members)definitions+=entity(item,id);
        definitions+=record("ENDBLK",id)+subclass("AcDbEntity")+tag(8,"0")+subclass("AcDbBlockEnd");
        ++count;
    };
    for(auto it=blocks.cbegin();it!=blocks.cend();++it)if(!blockNames.contains(it.key()))
        define(it.key(),it->base,it->members,false);
    for(auto it=shapes.cbegin();it!=shapes.cend();++it){
        const int id=it.key();const bool existing=loaded.contains(id);
        if(existing&&*loaded.constFind(id)==*it)continue;
        Shape s=*it;
        if(s.kind==Kind::Dimension){
            do{s.name="*DZC"+QString::number(cursor++);}while(blocks.contains(s.name));
            define(s.name,{},dimensionParts(s),true);
        }
        auto handle=existing?oldId(id):QByteArray{};
        if(!s.attributes.empty()&&handle.isEmpty())handle=fresh();
        auto encoded=entity(s,owner,handle);
        if(existing)encoded=retainExtras(id,encoded);
        if(s.kind==Kind::Block&&!s.attributes.empty()){
            const auto block=blocks.constFind(s.name);
            if(block==blocks.cend())throw std::runtime_error("Missing attribute definition");
            const auto map=s.blockTransform(block->base);
            const auto children=attributeRecords.value(id);
            const bool samePlacement=existing&&loaded.value(id).name==s.name&&
                loaded.value(id).blockTransform(block->base)==map;
            auto remaining=s.attributes;
            for(const auto& member:block->members){
                if(member.attributeTag.isEmpty())continue;
                if(!remaining.contains(member.attributeTag))throw std::runtime_error("Missing attribute value");
                const auto a=member.moved(map);
                const auto p=a.points.first();
                const auto value=encode(remaining.take(a.attributeTag),unicode);
                const int child=children.value(a.attributeTag,-1);
                if(child>=0&&samePlacement){
                    // Editing a value must not reset a CAD's formatting or child handles.
                    encoded+=rewrite(source(child),{{1,value}});
                    continue;
                }
                auto attribute=record("ATTRIB",handle,child<0?QByteArray{}:oldId(child))+
                    subclass("AcDbEntity")+tag(8,layer(a.layer))+
                    subclass("AcDbText")+xy(10,p)+tag(40,a.radius)+tag(1,value)+
                    fontTag(a)+tag(50,a.start)+tag(72,a.textX)+xy(11,p)+subclass("AcDbAttribute")+
                    tag(2,encode(a.attributeTag,unicode))+tag(70,0.)+tag(74,a.textY);
                encoded+=child<0?attribute:retainExtras(child,attribute);
            }
            if(!remaining.empty())throw std::runtime_error("Unknown attribute");
            if(children.isEmpty())encoded+=record("SEQEND",handle)+subclass("AcDbEntity")+tag(8,layer(s.layer));
            else encoded+=rewrite(source(children.value(QString{})),{{8,layer(s.layer)}});
        }
        if(s.kind==Kind::Dimension){
            const auto prior=existing?overrides(loaded.value(id).style):QByteArray{};
            if(!prior.isEmpty()&&encoded.contains(prior))encoded.replace(prior,overrides(s.style));
            else if(!encoded.contains("\nACAD\n")&&!encoded.contains("\nACAD\r\n"))encoded+=overrides(s.style);
        }
        if(existing)changed[id]=encoded;
        else added+=encoded;
    }
    int layerCount=0;
    for(auto it=layers.cbegin();it!=layers.cend();++it)if(!loadedLayers.contains(it.key())){
        if(!canAddLayer)throw std::runtime_error("Missing layer table");
        newLayers+=record("LAYER",layerOwner)+subclass("AcDbSymbolTableRecord")+subclass("AcDbLayerTableRecord")+
            tag(2,layer(it.key()))+tag(70,it->locked?4:0)+tag(62,it->visible?it->color:-it->color)+tag(6,encode(it->lineType,unicode));
        if(canWeight)newLayers+=tag(370,it->weight);
        if(it->rgb>=0)newLayers+=tag(420,it->rgb);
        ++layerCount;
    }
    auto countOf=[](const QByteArray& src){
        auto lines=src.split('\n');
        for(int i=0;i+1<lines.size();i+=2)if(lines[i].trimmed()=="70")return lines[i+1].toInt();
        return 0;
    };
    for(auto it=styleRecords.cbegin();it!=styleRecords.cend();++it){
        const auto s=styles.value(*it);
        if(!styles.contains(*it)||s==loadedStyles.value(*it))continue;
        changed[it.key()]=rewrite(source(it.key()),{{40,str(s.scale)},{41,str(s.arrow)},{140,str(s.text)},
            {142,str(s.end==2?s.arrow*.5:0.)},{144,str(s.valueScale)},{271,str(s.precision)}},{},appId,metadata(s));
    }
    QByteArray fontEntries;
    for(auto it=newFonts.cbegin();it!=newFonts.cend();++it)
        fontEntries+=record("STYLE",fontOwner)+subclass("AcDbSymbolTableRecord")+subclass("AcDbTextStyleTableRecord")+
            tag(2,encode(it.key(),unicode))+tag(70,0)+tag(40,0)+tag(41,1)+tag(50,0)+tag(71,0)+tag(42,2.5)+
            tag(3,encode(it.value(),unicode))+tag(4,QByteArray{});
    const bool writeSetup=canStoreDefaults()&&defaults&&defaults!=loadedDefaults;
    QByteArray registration;
    if(writeApp&&!registered)
        registration=record("APPID",appOwner)+subclass("AcDbSymbolTableRecord")+
            subclass("AcDbRegAppTableRecord")+tag(2,appId)+tag(70,0.);
    if(writeSetup&&!settingsRegistered)
        registration+=record("APPID",appOwner)+subclass("AcDbSymbolTableRecord")+
            subclass("AcDbRegAppTableRecord")+tag(2,setupId)+tag(70,0.);
    const int registrations=int(writeApp&&!registered)+int(writeSetup&&!settingsRegistered);
    QByteArray out=original.left(offsets.front());
    for(int id=0;id<offsets.size()-1;++id){
        if(id==fontEnd)out+=fontEntries;
        if(id==styleEnd)out+=styleEntries;
        if(id==appEnd)out+=registration;
        if(id==entitiesEnd)out+=added;
        if(id==layerEnd)out+=newLayers;
        if(id==blocksEnd)out+=definitions;
        if(id==blockTableEnd)out+=blockEntries;
        if(changed.contains(id)||(loaded.contains(id)&&!shapes.contains(id))){
            out+=changed.value(id);
            if(auto records=attributeRecords.constFind(id);records!=attributeRecords.cend())id=records->value(QString{});
            continue;
        }
        auto raw=source(id);
        if(id==header){
            QMap<QByteArray,QByteArray> vars{{"$HANDSEED",hex(cursor)},{"$CLAYER",layer(current)}};
            if(lineScale!=loadedLineScale)vars["$LTSCALE"]=str(lineScale);
            raw=rewrite(raw,{},vars);
        }
        if(id==fontTable&&!newFonts.empty())raw=rewrite(raw,{{70,str(countOf(raw)+newFonts.size())}});
        if(id==styleTable&&styleCount)raw=rewrite(raw,{{70,str(countOf(raw)+styleCount)}});
        if(id==appTable&&!registration.isEmpty())raw=rewrite(raw,{{70,str(countOf(raw)+registrations)}});
        if(id==layerTable&&layerCount)raw=rewrite(raw,{{70,str(countOf(raw)+layerCount)}});
        if(id==blockTable&&count)raw=rewrite(raw,{{70,str(countOf(raw)+count)}});
        if(layerRecords.contains(id)){
            const auto key=layerRecords.value(id);const auto l=layers.value(key);
            if(l!=loadedLayers.value(key)){
                auto flags=countOf(raw);
                flags=l.locked?flags|4:flags&~4;
                if(l.visible)flags&=~1;
                const auto old=loadedLayers.value(key);
                QMap<int,QByteArray> fields;
                if(l.visible!=old.visible||l.locked!=old.locked)fields[70]=str(flags);
                if(l.visible!=old.visible||l.color!=old.color)fields[62]=str(l.visible?l.color:-l.color);
                if(old.lineType!=l.lineType)fields[6]=encode(l.lineType,unicode);
                if(canWeight&&old.weight!=l.weight)fields[370]=str(l.weight);
                if(loadedLayers.value(key).rgb>=0&&l.rgb<0)fields[420]=str(ink(l.color,true).rgb()&0xffffff);
                raw=rewrite(raw,fields);
            }
        }
        if(writeSetup&&id==settingsLayer)raw=rewrite(raw,{},{},setupId,setupData(*defaults));
        out+=raw;
    }
    return out;
}
}
