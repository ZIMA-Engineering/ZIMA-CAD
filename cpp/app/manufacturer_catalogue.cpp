#include "manufacturer_catalogue.hpp"
#include "directory_metadata.hpp"
#include <QCryptographicHash>
#include <algorithm>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QUuid>
#include <openssl/evp.h>
#include <memory>
#include <stdexcept>

namespace zima::app::manufacturers {
namespace {
constexpr int limit = 2 * 1024 * 1024;
void require(bool valid) {
    if (!valid) throw std::runtime_error(QObject::tr("The catalogue or folder is invalid or has changed.").toStdString());
}
QByteArray bytes(const QString& path, int maximum=limit) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly) && f.size() <= maximum);
    const auto data = f.read(maximum + 1);
    require(f.error() == QFile::NoError && data.size() == f.size());
    return data;
}
QByteArray json(const QJsonObject& value) {
    return QJsonDocument(value).toJson(QJsonDocument::Compact);
}
QString digest(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}
void save(const QString& path, const QByteArray& data) {
    QSaveFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit());
}
bool plain(const QString& path) {
    const QFileInfo f(path);
    return !f.isSymLink() && !f.isJunction() && (!f.exists() || f.isFile());
}
bool inside(const QString& root, const QString& path) {
    const QDir base(root);
    QString dir = QDir::cleanPath(path);
    const auto rel = base.relativeFilePath(dir);
    if (!base.isAbsolute() || !QDir::isAbsolutePath(dir) || QDir::isAbsolutePath(rel) ||
        rel == ".." || rel.startsWith("../")) return false;
    for (;;) {
        const QFileInfo info(dir);
        if (!info.isDir() || info.isSymLink() || info.isJunction()) return false;
        if (dir == base.absolutePath()) return true;
        if (info.absolutePath() == dir) return false;
        dir = info.absolutePath();
    }
}
QString indexOfFolder(const QString& dir) { return QDir(dir).filePath("0000-index"); }
QJsonObject localRecord(const QString& root, const QString& dir) {
    const auto marker = QDir(dir).filePath(recordPath);
    require(inside(root,indexOfFolder(dir)) && plain(marker));
    const auto value = QJsonDocument::fromJson(bytes(marker)).object();
    require(value["schema"].toInt() == 1 && !QUuid(value["id"].toString()).isNull());
    return value;
}
QString cachePath(const QString& root) {
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    require(!dir.isEmpty());
    return QDir(dir).filePath("manufacturer-catalogue/" + digest(root.toUtf8()) + ".json");
}
void cacheFolders(const QString& root,const QStringList& paths) {
    const auto cache = cachePath(root);
    if (QDir().mkpath(QFileInfo(cache).absolutePath())) {
        QSaveFile out(cache);
        if (out.open(QIODevice::WriteOnly)) {
            const auto data = QJsonDocument(QJsonArray::fromStringList(paths)).toJson(QJsonDocument::Compact);
            if (out.write(data)==data.size()) out.commit();
        }
    }
}
constexpr int memberLimit=64*1024*1024;
struct Edit {QString path; bool existed; QByteArray before,after; bool remove=false;};

// Old imports generated their own supplier metadata and pinned website.
// Reproduce those exact bytes before replacing either file on upgrade.
void writeMetadata(const QString& index,const QJsonObject& labels,const QByteArray& icon,
                   const QString& id,const QString& url) {
    QSettings meta(index + "/metadata.ini", QSettings::IniFormat);
    meta.setValue("Directory/Version",3);
    meta.setValue("Directory/Kind","directory");
    meta.setValue("Directory/Id",id);
    meta.setValue("Directory/AutoIndex",true);
    meta.setValue("Directory/SubdirectoriesAsParts",true);
    for (const auto& lang : directory_label_languages)
        if (labels.contains(lang)) meta.setValue("Directory/Label/" + lang,labels[lang].toString());
    if (!icon.isEmpty()) {
        save(index + "/catalogue.png",icon);
        meta.setValue("Directory/LogoMode","logo-text");
        meta.setValue("Directory/Logo","catalogue.png");
    }
    meta.sync();
    require(meta.status() == QSettings::NoError);
    if (!url.isEmpty()) {
        QSettings link(index + "/overview.ini", QSettings::IniFormat);
        link.setValue("Overview/Url",url);
        link.sync();
        require(link.status() == QSettings::NoError);
    }
}

// The installed hash is the supplier's baseline, never a hash of local edits.
// A missing baseline means a pre-existing file belongs to the user.
void planPackage(const QString& root,const QString& path,const Entry& entry,
                 const QJsonObject& old,QJsonObject& next,QVector<Edit>& edits) {
    if(entry.package.isEmpty())return;
    auto previous=old["files"].toObject();
    if(old["package"]==next["package"] && !previous.isEmpty()) {
        next["files"]=previous;
        return;
    }
    const auto files=packageFiles(entry);
    if(entry.fullPackage && !old.isEmpty() && !old["fullPackage"].toBool() &&
       old["icon"].toString()==digest({})) {
        const auto index=indexOfFolder(path);
        const auto meta=index+"/metadata.ini",link=index+"/overview.ini";
        require(inside(root,index) && plain(meta) && plain(link));
        QTemporaryDir tmp;
        require(tmp.isValid());
        const auto id=QSettings(meta,QSettings::IniFormat).value("Directory/Id").toString();
        const auto url=old["url"].toString();
        writeMetadata(tmp.path(),old["labels"].toObject(),{},id,url);
        if(!QUuid(id).isNull())
            previous.insert("0000-index/metadata.ini",digest(bytes(tmp.filePath("metadata.ini"))));
        if(!url.isEmpty() && QFileInfo::exists(link)) {
            const auto generated=bytes(tmp.filePath("overview.ini"));
            if(bytes(link)==generated)edits.append({link,true,generated,{},true});
        }
    }
    QJsonObject hashes;
    qint64 backupSize=0;
    for(auto it=files.begin();it!=files.end();++it) {
        const auto relative=it.key();
        if(!entry.fullPackage && relative.compare("0000-index/metadata.ini",Qt::CaseInsensitive)==0)continue;
        const auto file=QDir(path).filePath(relative);
        auto parent=path;
        require(inside(root,parent));
        const auto components=relative.split('/');
        for(int i=0;i<components.size()-1;++i) {
            const auto child=QDir(parent).filePath(components[i]);
            if(!QFileInfo::exists(child))require(QDir(parent).mkdir(components[i]));
            require(inside(root,child));
            parent=child;
        }
        require(plain(file));
        const auto hash=digest(it.value());
        const bool present=QFileInfo::exists(file);
        const auto baseline=previous.value(relative).toString();
        // A name collision is not an import. Do not claim the user's file
        // on a later update by recording a hash we never installed.
        if(present && baseline.isEmpty())continue;
        hashes.insert(relative,hash);
        const bool revisedPart=relative.endsWith(".prtz",Qt::CaseInsensitive) && baseline!=hash;
        if(present && QFileInfo(file).size()>memberLimit) {
            require(!revisedPart);
            continue;
        }
        const auto before=present?bytes(file,memberLimit):QByteArray{};
        if(present && (before==it.value() || (!revisedPart && digest(before)!=baseline)))continue;
        backupSize+=before.size();
        require(backupSize<=512*1024*1024);
        edits.append({file,present,before,it.value()});
    }
    next["files"]=hashes;
    require(json(next).size()<=limit);
}

void createEntry(const QString& path, const Entry& entry) {
    const auto index = indexOfFolder(path);
    require(QDir().mkpath(index));
    if(!entry.fullPackage)
        writeMetadata(index,entry.labels,entry.icon,QUuid::createUuid().toString(QUuid::WithoutBraces),entry.url);
    auto state=entry.record();
    QVector<Edit> edits;
    planPackage(path,path,entry,{},state,edits);
    for(const auto& edit:edits)save(edit.path,edit.after);
    save(QDir(path).filePath(recordPath),json(state));
}
} // namespace

QJsonObject Entry::record() const {
    QJsonObject state{{"schema",1},{"id",id},{"labels",labels},{"url",url},{"icon",digest(icon)}};
    if(!package.isEmpty())state.insert("package",package);
    if(fullPackage)state.insert("fullPackage",true);
    state.insert("revision",digest(json(state)));
    return state;
}

Catalogue verifiedCatalogue(QByteArray data) {
    require(!data.isEmpty() && data.size() <= limit);
    data.replace("\r\n","\n");
    const QByteArray delimiter = ",\n\"entries\":";
    const auto start = data.indexOf(delimiter);
    require(start>0 && data.endsWith("}\n"));
    const auto header = QJsonDocument::fromJson(data.left(start) + '}').object();
    const auto body = data.mid(start + delimiter.size(),data.size()-start-delimiter.size()-2);
    const auto message = QByteArray("ZIMA-CAD manufacturer catalogue v1\n") + body;
    const auto trusted = QJsonDocument::fromJson(bytes(":/zima/catalogue-keys.json")).object();
    const auto key = QByteArray::fromHex(trusted[header["key"].toString()].toString().toLatin1());
    const auto signature = QByteArray::fromHex(header["signature"].toString().toLatin1());
    require(key.size()==32 && signature.size()==64);
    const auto raw = [](const QByteArray& b){return reinterpret_cast<const unsigned char*>(b.constData());};
    std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> pk(
        EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,raw(key),key.size()),EVP_PKEY_free);
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    require(pk && context && EVP_DigestVerifyInit(context.get(),nullptr,nullptr,nullptr,pk.get())==1 &&
            EVP_DigestVerify(context.get(),raw(signature),signature.size(),raw(message),message.size())==1);
    Catalogue result;
    QSet<QString> ids, categories, paths;
    const QRegularExpression legal("^[a-zA-Z0-9_-]{1,100}$");
    const QRegularExpression reserved("^(con|prn|aux|nul|com[0-9]|lpt[0-9]|0000-index)$",QRegularExpression::CaseInsensitiveOption);
    for (const auto& item : QJsonDocument::fromJson(body).array()) {
        const auto obj = item.toObject();
        Entry e{obj["id"].toString(),obj["parent"].toString(),obj["directory"].toString(),
                obj["url"].toString(),obj["labels"].toObject(),QByteArray::fromBase64(obj["png"].toString().toLatin1())};
        e.fullPackage=obj.contains("fullPackage");
        if(e.fullPackage || obj.contains("package")) {
            e.package=obj[e.fullPackage?"fullPackage":"package"].toObject();
            require(!e.parent.isEmpty() && !e.package.isEmpty() && categories.contains(e.parent));
            for(const auto& parent:result)if(parent.id==e.parent)e.packageRoot=parent.directory;
        }
        const auto path = e.parent+'/'+e.directory.toCaseFolded();
        require(!QUuid(e.id).isNull() && !ids.contains(e.id) && !paths.contains(path) &&
                legal.match(e.directory).hasMatch() && !reserved.match(e.directory).hasMatch() &&
                (e.parent.isEmpty() || categories.contains(e.parent)));
        // The signed v1 catalogue requires the languages in build-manufacturer-catalogue.py.
        // Adding a UI language must not invalidate previously published catalogues.
        for (const auto* lang : {"cs","en","de","fr","ru","pl","it"}) require(e.labels.contains(lang));
        for (const auto& lang : directory_label_languages)
            if (e.labels.contains(lang)) require(!e.labels[lang].toString().trimmed().isEmpty());
        if (!e.url.isEmpty()) {
            const QUrl url(e.url,QUrl::StrictMode);
            require(url.isValid() && url.scheme()=="https" && !url.host().isEmpty() && url.userInfo().isEmpty());
        }
        if (e.parent.isEmpty()) categories.insert(e.id);
        paths.insert(path); ids.insert(e.id);
        result.push_back(e);
    }
    require(!result.isEmpty());
    return result;
}

QStringList installedFolders(const QString& root,bool refresh) {
    require(inside(root,root));
    const auto cache = cachePath(root);
    QStringList paths;
    if (!refresh && QFileInfo::exists(cache) && QFileInfo(cache).size()<=limit) {
        const auto data = QJsonDocument::fromJson(bytes(cache));
        bool valid = data.isArray();
        for (const auto& p : data.array()) {
            const auto dir = p.toString();
            if (!inside(root,indexOfFolder(dir)) || !QFileInfo(QDir(dir).filePath(recordPath)).isFile()) {
                valid=false;
                break;
            }
            paths.append(dir);
        }
        if (valid) return paths;
        paths.clear();
    }
    QStringList pending{root};
    while (!pending.isEmpty()) {
        const auto dir = pending.takeLast();
        if (dir!=root && QFileInfo(QDir(dir).filePath(recordPath)).isFile() && inside(root,indexOfFolder(dir)))
            paths.append(dir);
        for (const auto& sub : QDir(dir).entryInfoList(QDir::Dirs|QDir::NoDotAndDotDot|QDir::NoSymLinks))
            if (!sub.isJunction() && sub.fileName().compare("0000-index",Qt::CaseInsensitive)!=0)
                pending.append(sub.absoluteFilePath());
    }
    cacheFolders(root,paths);
    return paths;
}

QStringList importFolder(const QString& root,const QString& destination,const Catalogue& catalogue,
                         const QString& id,const Writable& writable) {
    require(inside(root,destination) && writable(destination));
    const auto chosen = std::find_if(catalogue.begin(),catalogue.end(),[&](const auto& e){return e.id==id;});
    require(chosen!=catalogue.end());
    const auto target = QDir(destination).filePath(chosen->directory);
    if (QFileInfo::exists(target) || !plain(target))
        throw std::runtime_error(QObject::tr("The destination folder already exists.").toStdString());
    QTemporaryDir stage(QDir(destination).filePath(".catalogue-XXXXXX"));
    require(stage.isValid());
    createEntry(stage.path(),*chosen);
    QStringList created{target};
    for (const auto& child : catalogue) {
        if (child.parent!=id) continue;
        createEntry(QDir(stage.path()).filePath(child.directory),child);
        created.append(QDir(target).filePath(child.directory));
    }
    require(inside(root,destination) && writable(destination) && !QFileInfo::exists(target) &&
            QDir().rename(stage.path(),target));
    stage.setAutoRemove(false);
    // The local path index is disposable. A missed or moved path is rebuilt on demand.
    const auto cache = cachePath(root);
    if (QFileInfo::exists(cache)) QFile::remove(cache);
    return created;
}

bool updateFolder(const QString& root,const QString& path,const Entry& entry,const Writable& writable) {
    const auto index = indexOfFolder(path);
    const auto old = localRecord(root,path);
    require(old["id"].toString()==entry.id);
    auto next = entry.record();
    if (old["revision"]==next["revision"]) return false;
    require(writable(path));
    QTemporaryDir stage;
    require(stage.isValid());
    QVector<Edit> edits;
    planPackage(root,path,entry,old,next,edits);
    const auto edit = [&](const QString& name,auto update) {
        const auto dest = index + '/' + name;
        require(plain(dest));
        const bool present = QFileInfo::exists(dest);
        const auto input = present ? bytes(dest) : QByteArray{};
        const auto result = update(input);
        if (result!=input) edits.append({dest,present,input,result});
    };
    // Update only fields whose published value changed and whose local value
    // still matches the previous import. Preserve other metadata and overrides.
    const auto ini = [&](const QString& file,auto apply) {
        edit(file,[&](const QByteArray& input) {
            const auto temp = stage.filePath(file);
            save(temp,input);
            QSettings s(temp,QSettings::IniFormat);
            apply(s);
            s.sync();
            require(s.status()==QSettings::NoError);
            return bytes(temp);
        });
    };
    const auto previousLabels = old["labels"].toObject();
    const bool artwork = old["icon"]!=next["icon"] && !entry.icon.isEmpty();
    if (!entry.fullPackage && (previousLabels!=entry.labels || artwork)) {
        ini("metadata.ini",[&](QSettings& s){
            require(s.value("Directory/Version").toInt()==3);
            for (const auto& lang : directory_label_languages) {
                const auto key = "Directory/Label/" + lang;
                if (previousLabels[lang]!=entry.labels[lang] && s.value(key).toString()==previousLabels[lang].toString())
                    s.setValue(key,entry.labels[lang].toString());
            }
            if (artwork && (s.value("Directory/Logo").toString()=="catalogue.png" ||
                            (!s.contains("Directory/Logo") && old["icon"].toString()==digest({})))) {
                edit("catalogue.png",[&](const QByteArray& input) {
                    if (digest(input)!=old["icon"].toString()) return input;
                    if (!s.contains("Directory/Logo")) {
                        s.setValue("Directory/LogoMode","logo-text");
                        s.setValue("Directory/Logo","catalogue.png");
                    }
                    return entry.icon;
                });
            }
        });
    }
    if (!entry.fullPackage && old["url"]!=next["url"]) {
        ini("overview.ini",[&](QSettings& s){
            if (s.value("Overview/Url").toString()==old["url"].toString())
                s.setValue("Overview/Url",entry.url);
        });
    }
    edit("catalogue.json",[&](const QByteArray& input){
        require(QJsonDocument::fromJson(input).object()==old);
        return json(next);
    });
    require(inside(root,index) && writable(path));
    int completed=0;
    try {
        for (const auto& e : edits) {
            require(inside(root,QFileInfo(e.path).absolutePath()) && plain(e.path) && QFileInfo::exists(e.path)==e.existed &&
                    (!e.existed || bytes(e.path,memberLimit)==e.before));
            if(e.remove)require(QFile::remove(e.path));
            else save(e.path,e.after);
            ++completed;
        }
    } catch (...) {
        while (completed) {
            const auto& e = edits[--completed];
            if (inside(root,QFileInfo(e.path).absolutePath()) && plain(e.path) &&
                (e.remove ? !QFileInfo::exists(e.path) : bytes(e.path,memberLimit)==e.after)) {
                if (e.existed) save(e.path,e.before);
                else QFile::remove(e.path);
            }
        }
        throw;
    }
    return true;
}
} // namespace zima::app::manufacturers
