#include <zima/interchange/freecad.hpp>
#include <zima/document/file_path.hpp>
#include <zima/kernel/imported_brep.hpp>
#include <zima/kernel/step_source_document.hpp>
#include "frozen_import.hpp"
#include "freecad_history.hpp"
#include <QtCore/private/qzipreader_p.h>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <utility>
#include <QSet>
#include <QXmlStreamReader>
#include <zlib.h>

#include <BRepCheck_Analyzer.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepTools_ShapeSet.hxx>
#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <NCollection_IndexedMap.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Iterator.hxx>

#include <cmath>
#include <sstream>
#include <unordered_map>

namespace zima::interchange {
namespace {
[[noreturn]] void invalid() {
    throw std::runtime_error("Invalid or unsupported FreeCAD archive or saved shape.");
}
[[noreturn]] void unsupported() {
    throw std::runtime_error("FreeCAD import requires one visible solid without assemblies or external links.");
}

// Read just Document.xml and its selected shape. Never unpack filenames,
// instantiate proxy objects, evaluate expressions or follow links.
class Archive {
    QZipReader reader;
    QHash<QString,QZipReader::FileInfo> files;
public:
    explicit Archive(const QString& path) : reader(path) {
        if (QFileInfo(path).size() > 128*1024*1024) invalid();
        auto entries = reader.fileInfoList();
        if (reader.status()!=QZipReader::NoError || entries.size()>16384) invalid();
        QSet<QString> seen;
        for (const auto& entry : entries) {
            const auto key = entry.filePath.toCaseFolded();
            if (entry.isSymLink || seen.contains(key)) invalid();
            seen.insert(key);
            if (entry.isFile) files.insert(entry.filePath,entry);
        }
    }
    QByteArray data(const QString& name, qint64 limit) {
        const auto info = files.value(name);
        if (!info.isFile || info.size<=0 || info.size>limit || name.contains('/') ||
            name.contains('\\') || name.contains(':') || name.contains(QChar::Null)) invalid();
        auto bytes=reader.fileData(name);
        if (reader.status()!=QZipReader::NoError || bytes.size()!=info.size ||
            crc32(0,reinterpret_cast<const Bytef*>(bytes.constData()),uInt(bytes.size()))!=info.crc) invalid();
        return bytes;
    }
};

using recovery::fc::Object;
using recovery::fc::Objects;

void properties(QXmlStreamReader& xml, Object& object,bool history) {
    QSet<QString> seen;
    while(xml.readNextStartElement()) {
        if(xml.name()!=u"Property") { xml.skipCurrentElement(); continue; }
        const auto name=xml.attributes().value("name").toString();
        if (seen.contains(name)) invalid();
        seen.insert(name);
        const auto type=xml.attributes().value("type");
        if(type==u"App::PropertyXLink" || type==u"App::PropertyXLinkSub" ||
            type==u"App::PropertyXLinkList") unsupported();
        if(name=="Shape" && type==u"Part::PropertyPartShape") {
            if(!xml.readNextStartElement() || xml.name()!=u"Part") invalid();
            object.shape=xml.attributes().value("file").toString();
            xml.skipCurrentElement();
        } else if(name=="Visibility") {
            if(!xml.readNextStartElement() || xml.name()!=u"Bool") invalid();
            auto value=xml.attributes().value("value");
            if(value!=u"true" && value!=u"false") invalid();
            object.visible=value==u"true";
            xml.skipCurrentElement();
        } else if(name=="Group" && object.type=="PartDesign::Body") {
            if(!xml.readNextStartElement() || xml.name()!=u"LinkList") invalid();
            while(xml.readNextStartElement()) {
                if(xml.name()!=u"Link") invalid();
                object.group.push_back(xml.attributes().value("value").toString());
                xml.skipCurrentElement();
            }
        } else if(name=="Tip" && object.type=="PartDesign::Body") {
            if(!xml.readNextStartElement() || xml.name()!=u"Link") invalid();
            object.tip=xml.attributes().value("value").toString();
            xml.skipCurrentElement();
        } else if(history) {
            recovery::fc::readProperty(xml,object,name);
            if(xml.isEndElement() && xml.name()==u"Property") continue;
        }
        while(xml.readNextStartElement()) xml.skipCurrentElement();
    }
}

Object savedShape(const QByteArray& data,Objects& objects,bool history) {
    if(data.contains("<!DOCTYPE") || data.contains("<!ENTITY")) invalid();
    QXmlStreamReader xml(data);
    xml.setEntityExpansionLimit(0);
    if(!xml.readNextStartElement() || xml.name()!=u"Document" ||
       xml.attributes().value("SchemaVersion")!=u"4") invalid();
    bool listed=false, loaded=false;
    while(xml.readNextStartElement()) {
        if(xml.name()==u"Objects") {
            if(listed) invalid();
            listed=true;
            while(xml.readNextStartElement()) {
                if(xml.name()==u"Object") {
                    Object obj;
                    obj.name=xml.attributes().value("name").toString();
                    obj.type=xml.attributes().value("type").toString();
                    if(obj.name.isEmpty() || objects.contains(obj.name) || objects.size()>=16384) invalid();
                    if(obj.type.startsWith("App::Link") || obj.type=="App::Part" ||
                       obj.type.startsWith("Assembly::") || obj.type.contains("Group") ||
                       obj.type.contains("Python") || obj.type.startsWith("Mesh::")) unsupported();
                    objects.insert(obj.name,obj);
                }
                xml.skipCurrentElement();
            }
        } else if(xml.name()==u"ObjectData") {
            if(!listed || loaded) invalid();
            loaded=true;
            while(xml.readNextStartElement()) {
                if(xml.name()!=u"Object") invalid();
                auto it=objects.find(xml.attributes().value("name").toString());
                if(it==objects.end() || it->defined) invalid();
                while(xml.readNextStartElement()) {
                    if(xml.name()==u"Properties") {
                        if(it->defined) invalid();
                        it->defined=true;
                        properties(xml,it.value(),history);
                    } else xml.skipCurrentElement();
                }
            }
        } else xml.skipCurrentElement();
    }
    while(!xml.atEnd()) xml.readNext();
    if(xml.hasError() || !loaded) invalid();
    // PartDesign stores snapshots at every operation, often with both the
    // current Tip and its owner visible. Only the Body carries the final shape.
    QSet<QString> owned;
    for(const auto& obj:std::as_const(objects)) {
        if(!obj.defined) invalid();
        if(obj.type!="PartDesign::Body") continue;
        if(!obj.group.contains(obj.tip) || obj.shape.isEmpty()) unsupported();
        for(const auto& name:obj.group) {
            const auto child=objects.constFind(name);
            if(child==objects.cend() || owned.contains(name) || child->type=="PartDesign::Body") invalid();
            owned.insert(name);
        }
    }
    std::optional<Object> selected;
    for(const auto& obj:std::as_const(objects)) {
        if(owned.contains(obj.name) || obj.visible==false) continue;
        if(obj.type.startsWith("App::") && obj.shape.isEmpty()) continue;
        if(!obj.visible || selected || obj.shape.isEmpty() ||
           (obj.type!="PartDesign::Body" && !obj.type.startsWith("Part::"))) unsupported();
        selected=obj;
    }
    if(!selected || !selected->shape.endsWith(".brp",Qt::CaseInsensitive)) unsupported();
    return *selected;
}

TopoDS_Shape readShape(const QByteArray& data,BRepTools_ShapeSet& set) {
    std::istringstream input(data.toStdString());
    input.imbue(std::locale::classic());
    set.Read(input);
    if(!input || set.NbShapes()<=0) invalid();
    TopoDS_Shape shape;
    set.Read(shape,input);
    if(input.fail() || shape.IsNull()) invalid();
    input >> std::ws;
    if(!input.eof()) invalid();
    while(shape.ShapeType()==TopAbs_COMPOUND) {
        TopoDS_Iterator it(shape);
        if(!it.More()) invalid();
        shape=it.Value();
        it.Next();
        if(it.More()) unsupported();
    }
    if(shape.ShapeType()!=TopAbs_SOLID) unsupported();
    if(!BRepCheck_Analyzer(shape,true,false,true).IsValid()) invalid();
    BRepClass3d_SolidClassifier outside(shape);
    outside.PerformInfinitePoint(1e-7);
    if(outside.State()!=TopAbs_OUT) invalid();

    return shape;
}

kernel::FrozenStepComponent freezeShape(const Object& obj,const TopoDS_Shape& shape,BRepTools_ShapeSet& set) {
    // Bind to the actual numbered TShape records in this immutable .brp
    // stream. An instanced TShape at multiple locations is ambiguous here.
    std::unordered_map<const TopoDS_TShape*,int> numbers;
    for(int i=1;i<=set.NbShapes();++i)
        numbers.emplace(set.Shape(i).TShape().get(),set.NbShapes()+1-i);
    const auto prefix="fcstd:"+obj.name.toStdString()+":";
    std::map<std::string,TopoDS_Shape> refs;
    for(auto kind:{TopAbs_FACE,TopAbs_EDGE,TopAbs_VERTEX}) {
        NCollection_IndexedMap<TopoDS_Shape,TopTools_ShapeMapHasher> found;
        TopExp::MapShapes(shape,kind,found);
        if(!found.Extent()) invalid();
        for(int i=1;i<=found.Extent();++i) {
            const auto& item=found(i);
            if(kind==TopAbs_FACE && BRep_Tool::Surface(TopoDS::Face(item)).IsNull()) unsupported();
            auto id=numbers.find(item.TShape().get());
            if(id==numbers.end()) invalid();
            auto key=prefix+(kind==TopAbs_FACE?"face:":kind==TopAbs_EDGE?"edge:":"vertex:")+std::to_string(id->second);
            if(!refs.emplace(key,item).second) unsupported();
        }
    }
    return kernel::freeze_imported_brep(shape,refs);
}
} // namespace

StepImportedPart import_freecad_part(document::PartDocument doc,
        const std::vector<kernel::BodyResult>& previous, const std::filesystem::path& source,
        std::optional<double> mesh, std::stop_token stop, HistoryRecovery* recovery) {
    if(recovery) *recovery={};
    if(mesh && (!std::isfinite(*mesh) || *mesh<=0))
        throw std::invalid_argument("Import mesh deflection must be positive");
    kernel::check_step_cancelled(stop);
    kernel::FrozenStepComponent archive;
    try {
        Archive file(QString::fromStdString(document::path_to_utf8(source)));
        Objects objects;
        const auto obj=savedShape(file.data("Document.xml",16*1024*1024),objects,recovery!=nullptr);
        kernel::check_step_cancelled(stop);
        BRepTools_ShapeSet set(false);
        const auto saved=readShape(file.data(obj.shape,64*1024*1024),set);
        if(recovery && obj.type=="PartDesign::Body") {
            auto result=recovery::attempt(stop,[&] {
                recovery::Candidate next(doc,source,stop);
                qint64 remaining=64*1024*1024;
                recovery::fc::reconstruct(next,obj,objects,[&](const Object& feature) {
                    kernel::check_step_cancelled(stop);
                    auto data=file.data(feature.shape,remaining);
                    remaining-=data.size();
                    BRepTools_ShapeSet snapshot(false);
                    return readShape(data,snapshot);
                });
                return next.finish(doc,previous,saved,*recovery);
            });
            if(result) return std::move(*result);
        }
        archive=freezeShape(obj,saved,set);
    } catch (const Standard_Failure&) { invalid(); }
    return append_frozen_part(std::move(doc),previous,source,mesh,stop,std::move(archive));
}
} // namespace zima::interchange
