#pragma once
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QIcon>
#include <QPalette>
#include <QPainter>
#include <QPixmapCache>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QGuiApplication>

namespace zima::app {
// Neutral directory symbols on transparency may include a white cut-out.
// Determine the main ink from the opaque interior rather than an antialiased edge.
inline void contrast_directory_glyph(QPixmap& pixmap, bool dark) {
    auto image=pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
    bool transparent=false;
    int histogram[256]{},ink=0,count=0;
    for(int y=0;y<image.height();++y){
        const auto* row=reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for(int x=0;x<image.width();++x){
            const auto pixel=row[x];
            if(qAlpha(pixel)==0){transparent=true;continue;}
            if(qAlpha(pixel)<100)continue;
            const int grey=qGray(pixel);
            if(qAbs(qRed(pixel)-grey)>6||qAbs(qGreen(pixel)-grey)>6||qAbs(qBlue(pixel)-grey)>6)return;
            if(++histogram[grey]>histogram[ink])ink=grey;
            ++count;
        }
    }
    if(!transparent||!count)return;
    // White in a two-colour symbol can occupy more space than the strokes.
    int stroke=0;
    for(int i=1;i<128;++i)if(histogram[i]>histogram[stroke])stroke=i;
    int strokePixels=0;
    for(int i=qMax(0,stroke-6);i<=stroke+6;++i)strokePixels+=histogram[i];
    if(ink>=249&&strokePixels>count/32)ink=stroke;
    if(dark==(ink>=128))return;
    int other=0;
    for(int i=0;i<249;++i)if(qAbs(i-ink)>6)other+=histogram[i];
    if(other>count/3)return; // Keep multi-tone illustrations intact.
    for(int y=0;y<image.height();++y){
        auto* row=reinterpret_cast<QRgb*>(image.scanLine(y));
        for(int x=0;x<image.width();++x){
            auto& pixel=row[x];
            if(!qAlpha(pixel))continue;
            // Keep the opposite ink distinct, including the transition at its edge.
            const int grey=qGray(pixel);
            const int value=dark?qMin(255,(255-grey)*255/(255-ink)):qMax(0,(ink-grey)*255/ink);
            pixel=qRgba(value,value,value,qAlpha(pixel));
        }
    }
    pixmap=QPixmap::fromImage(std::move(image));
}

// Adapt the existing ZIMA artwork, including previously imported copies.
// Keep its green field and white lettering unchanged. Other artwork retains
// its own authored colors; this is not an image-wide inversion filter.
inline QPixmap branding_pixmap(const QString& path,const QSize& size,const QPalette& palette,qreal ratio=0,bool withText=false) {
    if(ratio<=0)ratio=qGuiApp?qGuiApp->devicePixelRatio():1;
    const QFileInfo info(path);
    const bool dark=palette.color(QPalette::Window).lightness()<128;
    const QString key=QStringLiteral("zima-brand:%1:%2:%3:%4:%5:%6:%7:%8")
        .arg(info.absoluteFilePath()).arg(info.lastModified().toMSecsSinceEpoch()).arg(info.size())
        .arg(size.width()).arg(size.height()).arg(dark).arg(ratio).arg(withText);
    QPixmap pixmap;if(QPixmapCache::find(key,&pixmap))return pixmap;
    QByteArray bytes;
    if(info.suffix().compare("svg",Qt::CaseInsensitive)==0&&info.size()<4*1024*1024) {
        QFile file(path);if(file.open(QIODevice::ReadOnly))bytes=file.readAll();
    }
    if(bytes.contains("157.2 336.6 254.7 47.4")&&bytes.contains("#80AA1A")&&bytes.contains(".st1{fill:#1C1B17;}")) {
        QString svg=QString::fromUtf8(bytes);
        // Qt SVG has no application color-scheme context. Resolve the same
        // ink rule explicitly instead of relying on its CSS media support.
        svg.remove(QRegularExpression(QStringLiteral("@media\\s*(?:\\(prefers-color-scheme:\\s*dark\\)|print)\\s*\\{\\s*\\.st1\\s*\\{[^}]*\\}\\s*\\}")));
        if(dark)svg.replace(".st1{fill:#1C1B17;}",".st1{fill:#FEFEFE;}");
        QSvgRenderer renderer(svg.toUtf8());
        if(renderer.isValid()) {
            const QSize fitted=renderer.defaultSize().scaled(size,Qt::KeepAspectRatio);
            pixmap=QPixmap(fitted*ratio);pixmap.setDevicePixelRatio(ratio);pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);renderer.render(&painter,QRectF(QPointF(0,0),QSizeF(fitted)));painter.end();
        }
    }
    if(pixmap.isNull())pixmap=withText?QIcon(path).pixmap(size,ratio):QIcon(path).pixmap(size);
    if(withText&&!pixmap.isNull())contrast_directory_glyph(pixmap,dark);
    if(!pixmap.isNull())QPixmapCache::insert(key,pixmap);
    return pixmap;
}
}
