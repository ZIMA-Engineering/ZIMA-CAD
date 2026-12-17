#include "manufacturer_catalogue.hpp"
#include <QtCore/private/qzipreader_p.h>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <stdexcept>

namespace zima::app::manufacturers {
namespace {
void check(bool ok) {
    if(!ok)throw std::runtime_error(QObject::tr("Cannot download or verify the manufacturer parts package.").toStdString());
}

QByteArray archive(const QJsonObject& package) {
    const auto tag=package["tag"].toString(),asset=package["asset"].toString();
    const auto sha=package["sha256"].toString().toLatin1();
    const int size=package["size"].toInt();
    check(QRegularExpression("\\Acatalogue-[A-Za-z0-9_-]+\\z").match(tag).hasMatch() &&
          QRegularExpression("\\A[A-Za-z0-9_-]+[.]zip\\z").match(asset).hasMatch() &&
          QRegularExpression("\\A[a-f0-9]{64}\\z").match(QString::fromLatin1(sha)).hasMatch() &&
          size>0 && size<=256*1024*1024);
    const auto valid=[&](const QByteArray& data){
        return data.size()==size && QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex()==sha;
    };
    const auto cache=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const auto path=cache+"/manufacturer-packages/"+QString::fromLatin1(sha)+".zip";
    QFile saved(path);
    if(!cache.isEmpty() && saved.open(QIODevice::ReadOnly)) {
        auto data=saved.read(size+1);
        saved.close();
        if(valid(data))return data;
    }
    const QUrl url("https://github.com/ZIMA-Engineering/ZIMA-CAD/releases/download/"+tag+"/"+asset);
    QNetworkRequest request(url);
    request.setTransferTimeout(60000);
    request.setMaximumRedirectsAllowed(5);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkAccessManager network;
    QEventLoop loop;
    auto* reply=network.get(request);
    reply->setReadBufferSize(size+1);
    QObject::connect(reply,&QNetworkReply::readyRead,reply,[reply,size]{
        if(reply->bytesAvailable()>size)reply->abort();
    });
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    QTimer::singleShot(300000,reply,&QNetworkReply::abort);
    if(!reply->isFinished())loop.exec();
    check(reply->error()==QNetworkReply::NoError && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200);
    auto data=reply->readAll();
    check(valid(data));
    if(!cache.isEmpty() && QDir().mkpath(QFileInfo(path).absolutePath())) {
        QSaveFile out(path);
        if(out.open(QIODevice::WriteOnly) && out.write(data)==data.size())out.commit();
    }
    return data;
}
} // namespace

QMap<QString,QByteArray> packageFiles(const Entry& entry) {
    if(entry.package.isEmpty())return {};
    auto data=archive(entry.package);
    QBuffer buffer(&data);
    check(buffer.open(QIODevice::ReadOnly));
    QZipReader zip(&buffer);
    const auto files=zip.fileInfoList();
    check(zip.status()==QZipReader::NoError && files.size()<=30000);
    QMap<QString,QByteArray> result;
    QSet<QString> seen;
    const auto prefix=entry.packageRoot+"/"+entry.directory+"/";
    const QRegularExpression safe("\\A[A-Za-z0-9_-][A-Za-z0-9_.-]*\\z");
    const QRegularExpression reserved("\\A(con|prn|aux|nul|com[0-9]|lpt[0-9])([.]|$)",QRegularExpression::CaseInsensitiveOption);
    qint64 total=0;
    int parts=0;
    for(const auto& file:files) {
        check(file.isFile && !file.isSymLink && file.filePath.startsWith(prefix) &&
              file.size>=0 && file.size<=64*1024*1024 && (total+=file.size)<=512*1024*1024);
        const auto relative=file.filePath.mid(prefix.size());
        for(const auto& part:relative.split('/'))
            check(safe.match(part).hasMatch() && !part.endsWith('.') && !reserved.match(part).hasMatch());
        const auto key=relative.toCaseFolded();
        check(!seen.contains(key));
        seen.insert(key);
        const bool index=key.contains("/0000-index/") || key.startsWith("0000-index/");
        check(key.endsWith(".prtz") || key.endsWith(".png") ||
              (entry.fullPackage && key.endsWith("/0000-index/logo-text.svg")) ||
              (entry.fullPackage && key=="0000-index/logo-text.svg") ||
              (index && (key.endsWith("/metadata.ini") || key.endsWith(".html"))));
        if(key.endsWith(".prtz"))++parts;
        auto content=zip.fileData(file.filePath);
        check(zip.status()==QZipReader::NoError && file.size==content.size());
        result.insert(relative,std::move(content));
    }
    check(parts>0 && parts==entry.package["parts"].toInt());
    if(entry.fullPackage)check(!result.value("0000-index/metadata.ini").isEmpty());
    return result;
}
} // namespace zima::app::manufacturers
