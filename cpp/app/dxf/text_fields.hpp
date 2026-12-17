#pragma once
#include "drawing.hpp"
#include "../file_dialog.hpp"
#include "../../common/technical_font.hpp"
#include <QComboBox>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace zima::app::dxf {

// Only read fonts shipped with the application or explicitly added by the user.
// STYLE group 3 may contain an arbitrary path supplied by another application.
class FontLibrary {
public:
    struct Entry { QString file,family; };
    QList<Entry> entries;
    static QString directory(){
        return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/dxf-fonts";
    }
    static FontLibrary& instance(){
        static FontLibrary library;
        return library;
    }
    QString family(QString file)const{
        file=file.replace('\\','/').section('/',-1);
        for(const auto& entry:entries)
            if(!entry.file.compare(file,Qt::CaseInsensitive))return entry.family;
        return {};
    }
    static QFont positionFont(QFont font){
        font.setBold(true);
        font.setPixelSize(100);
        return font;
    }
    static bool positionText(const Shape& shape){
        // A live preview uses the raw ITEM definition. After insertion the
        // text has been expanded from the ZIMA position block.
        return (shape.kind==Kind::Block&&shape.name.startsWith("ZC-POS-"))||
               (shape.kind==Kind::Text&&shape.attributeTag=="ITEM");
    }
    static QFont font(const TextFace& face,QFont fallback){
        if(face.style.isEmpty()||(!face.style.compare("Standard",Qt::CaseInsensitive)&&face.file=="txt"))
            return fallback;
        auto family=instance().family(face.file);
        if(family.isEmpty())return technical_font();
        return QFont(family);
    }
private:
    FontLibrary(){
        const auto technical=technical_font_family();
        if(!technical.isEmpty())entries.append({"osifont-lgpl3fe.ttf",technical});
        const QDir app(QCoreApplication::applicationDirPath());
        const QStringList roots{app.filePath("config/fonts"),app.filePath("../config/fonts"),
            "config/fonts",app.filePath("../../config/fonts")};
        auto load=[this](const QString& path,const QString& name){
            if(!QFile::exists(path)||!family(name).isEmpty())return;
            const auto id=QFontDatabase::addApplicationFont(path);
            if(id<0)return;
            const auto families=QFontDatabase::applicationFontFamilies(id);
            if(!families.isEmpty())entries.append({name,families.front()});
        };
        for(const QString name:{"FreeSans.ttf","FreeSerif.ttf","FreeMono.ttf"})
            for(const auto& root:roots)load(QDir(root).filePath(name),name);
        const QDir local(directory());
        for(const auto& name:local.entryList({"*.ttf","*.otf"},QDir::Files|QDir::NoSymLinks))
            load(local.filePath(name),name);
    }
};

class TextFields {
    struct PendingFont { int id;FontLibrary::Entry entry;QByteArray data; };
    QList<PendingFont> pending;
    static QString tr(const char* key){return QObject::tr(key);}
    void addItem(QString caption,const TextFace& face,const QString& family={}){
        const int row=fonts->count();
        fonts->addItem(caption,face.style);
        fonts->setItemData(row,face.file,Qt::UserRole+1);
        fonts->setItemData(row,face.file,Qt::ToolTipRole);
        if(!family.isEmpty()){
            QFont f(family);f.setPixelSize(18);
            fonts->setItemData(row,f,Qt::FontRole);
        }
    }
    void addFont(const FontLibrary::Entry& entry){
        QString style="ZC_"+QFileInfo(entry.file).completeBaseName()
            .replace(QRegularExpression("[^a-zA-Z0-9_-]"),"_").left(48);
        const auto base=style;
        for(int i=2;fonts->findData(style,Qt::UserRole,Qt::MatchFixedString)>=0;++i)
            style=base+"_"+QString::number(i);
        addItem(entry.family,{style,entry.file},entry.family);
    }
public:
    QComboBox *horizontal{},*vertical{},*fonts{};
    ~TextFields(){
        for(const auto& font:pending)QFontDatabase::removeApplicationFont(font.id);
    }
    TextFace face()const{return {fonts->currentData().toString(),fonts->currentData(Qt::UserRole+1).toString()};}
    void setup(QFormLayout* form,const Drawing& doc,const TextFace& initial,int x,int y,QVBoxLayout* page=nullptr){
        horizontal=new QComboBox;horizontal->setObjectName("dxfTextHorizontal");
        horizontal->addItems({tr("Vlevo"),tr("Na střed"),tr("Vpravo")});
        horizontal->setCurrentIndex(x);
        vertical=new QComboBox;vertical->setObjectName("dxfTextVertical");
        vertical->addItems({tr("Baseline"),tr("Dole"),tr("Uprostřed"),tr("Nahoře")});
        vertical->setCurrentIndex(y);
        form->addRow(tr("Vodorovné zarovnání"),horizontal);
        form->addRow(tr("Svislé zarovnání"),vertical);
        fonts=new QComboBox(horizontal->parentWidget());fonts->setObjectName("dxfTextFont");
        fonts->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        fonts->setMinimumContentsLength(12);
        addItem(tr("Default"),{});
        auto& library=FontLibrary::instance();
        for(auto it=doc.textFonts.cbegin();it!=doc.textFonts.cend();++it){
            const auto family=library.family(it.value());
            auto caption=it.key();
            if(!family.isEmpty())caption+="  ·  "+family;
            else if(!it.value().isEmpty()&&it.value()!="txt")
                caption+="  ·  "+it.value()+" → "+technical_font_family();
            addItem(caption,{it.key(),it.value()},family);
        }
        if(doc.canAddFont())for(const auto& entry:library.entries)
            if(fonts->findData(entry.file,Qt::UserRole+1,Qt::MatchFixedString)<0)addFont(entry);
        int row=fonts->findData(initial.style);
        if(row<0){
            addItem(initial.style,initial,library.family(initial.file));row=fonts->count()-1;
        }
        fonts->setCurrentIndex(row);
        auto* load=new QPushButton(tr("Načíst písmo…"));
        load->setObjectName("dxfLoadFont");load->setEnabled(doc.canAddFont());
        auto* error=new QLabel;error->hide();error->setWordWrap(true);
        if(!page){
            auto* row=new QHBoxLayout;row->addWidget(fonts,1);row->addWidget(load);
            form->addRow(tr("Písmo"),row);form->addRow(error);
            QObject::connect(load,&QPushButton::clicked,load,[this,load,error]{loadFont(load,error);});
            return;
        }
        fonts->hide();
        auto* options=new QHBoxLayout;page->addLayout(options);
        options->addWidget(new QLabel(tr("Písmo")));options->addStretch();
        options->addWidget(load);
        auto* list=new QListView;list->setObjectName("dxfFontList");page->addWidget(list,1);
        list->setModel(fonts->model());list->setEditTriggers(QAbstractItemView::NoEditTriggers);
        list->setSpacing(3);list->setCurrentIndex(list->model()->index(row,0));
        auto* preview=new QLabel(QStringLiteral("Aa  0123456789   Ø  ±  °   ČŘŽ  ŁŃ  ÄÖÜ  ÉÈ  ЯБЮ"));
        preview->setObjectName("dxfFontPreview");preview->setAlignment(Qt::AlignCenter);
        preview->setMinimumHeight(72);preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
        page->addWidget(preview);
        auto select=[this,preview](const QModelIndex& idx){
            if(!idx.isValid())return;
            fonts->setCurrentIndex(idx.row());
            auto f=idx.data(Qt::FontRole).isValid()?idx.data(Qt::FontRole).value<QFont>():
                FontLibrary::font(face(),fonts->font());
            f.setPixelSize(24);preview->setFont(f);
        };
        QObject::connect(list->selectionModel(),&QItemSelectionModel::currentChanged,list,select);
        select(list->currentIndex());
        page->addWidget(error);
        QObject::connect(load,&QPushButton::clicked,list,[this,list,error]{
            if(loadFont(list,error))list->setCurrentIndex(list->model()->index(fonts->currentIndex(),0));
        });
    }
    bool loadFont(QWidget* owner,QLabel* error){
        const auto path=open_file(owner,tr("Načíst písmo…"),{},tr("Vektorová písma (*.ttf *.otf)"));
        if(path.isEmpty())return false;
        const auto message=stage(path);
        error->setText(message);error->setVisible(!message.isEmpty());
        return message.isEmpty();
    }
    QString stage(const QString& path){
        QFile file(path);
        const auto name=QFileInfo(path).fileName();
        if(!(name.endsWith(".ttf",Qt::CaseInsensitive)||name.endsWith(".otf",Qt::CaseInsensitive))||
           name.size()>200||name.contains('\n')||name.contains('\r')||!file.open(QIODevice::ReadOnly))
            return tr("Cannot read the selected font.");
        if(file.size()>18*1024*1024)return tr("The font is too large (maximum 18 MB).");
        const auto bytes=file.readAll();
        if(bytes.isEmpty()||file.error()!=QFile::NoError)return tr("Cannot read the selected font.");
        const int row=fonts->findData(name,Qt::UserRole+1,Qt::MatchFixedString);
        if(row>=0&&fonts->itemData(row,Qt::FontRole).isValid()){
            fonts->setCurrentIndex(row);return {};
        }
        const int id=QFontDatabase::addApplicationFontFromData(bytes);
        if(id<0)return tr("Cannot read the selected font.");
        const auto families=QFontDatabase::applicationFontFamilies(id);
        if(families.isEmpty()){
            QFontDatabase::removeApplicationFont(id);return tr("Cannot read the selected font.");
        }
        FontLibrary::Entry entry{name,families.front()};
        pending.append({id,entry,bytes});
        if(row<0)addFont(entry);
        else{
            fonts->setItemText(row,fonts->itemData(row).toString()+"  ·  "+entry.family);
            fonts->setItemData(row,QFont(entry.family),Qt::FontRole);
        }
        fonts->setCurrentIndex(row<0?fonts->count()-1:row);
        return {};
    }
    bool install(){
        if(pending.empty())return true;
        const QDir dir(FontLibrary::directory());
        if(!dir.mkpath("."))return false;
        QStringList created;
        for(const auto& item:pending){
            QFile out(dir.filePath(item.entry.file));
            if(out.open(QIODevice::WriteOnly|QIODevice::NewOnly)){
                created.append(out.fileName());
                if(out.write(item.data)==item.data.size()&&out.flush())continue;
                out.close();
            }
            for(const auto& path:created)QFile::remove(path);
            return false;
        }
        for(const auto& item:pending)FontLibrary::instance().entries.append(item.entry);
        pending.clear();return true;
    }
};
}
