#pragma once
#include "drawing.hpp"
#include "../component_file_dialog.hpp"
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QPromise>
#include <QRegularExpression>
#include <QThreadPool>

namespace zima::app::dxf {

// The selected definition and its missing layers stay private until placement.
struct BlockChoice {
    QString name;
    Block definition;
    QMap<QString,Layer> additions;
    double factor=1.;
    bool local{};
};

inline QStringList availableBlocks(const Drawing& drawing){
    QStringList names;
    for(auto it=drawing.blocks.cbegin();it!=drawing.blocks.cend();++it)
        if(!it.key().startsWith('*')&&!it.key().startsWith('$')&&!it->members.empty())names<<it.key();
    return names;
}

inline double millimetresPerUnit(int units){
    switch(units){
    case 1:return 25.4;
    case 2:return 304.8;
    case 4:return 1.;
    case 5:return 10.;
    case 6:return 1000.;
    case 7:return 1.e6;
    case 10:return 914.4;
    case 13:return .001;
    case 14:return 100.;
    default:return 0.;
    }
}

inline BlockChoice importBlock(const Drawing& source,const Drawing& target,
                              const QString& fileName,const QString& name){
    BlockChoice result;
    result.name=name;
    if(name.isEmpty()){
        if(!source.completeModel)return {};
        result.name=QFileInfo(fileName).completeBaseName().trimmed();
        result.name.replace(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"),"_");
        result.name=result.name.left(240);
        result.definition.base=source.insertionBase;
    }
    const auto from=millimetresPerUnit(source.units),to=millimetresPerUnit(target.units);
    if(source.units&&target.units&&source.units!=target.units){
        if(!from||!to)return {};
        result.factor=from/to;
    }
    // Expand references with their exact transforms. Do not copy dependent
    // names into the host namespace or use a preview mesh as block geometry.
    const auto append=[&](const Shape& item){
        bool complete=false;
        auto members=source.expand(item,&complete);
        if(!complete||members.empty()||result.definition.members.size()+members.size()>50000)return false;
        result.definition.members.append(std::move(members));
        return true;
    };
    if(name.isEmpty()){
        for(const auto& item:source.shapes)if(!append(item))return {};
    }else{
        const auto it=source.blocks.constFind(name);
        if(it==source.blocks.cend()||!it->complete)return {};
        result.definition.base=it->base;
        for(const auto& member:it->members){
            if(member.kind==Kind::Block||member.kind==Kind::Dimension){
                if(!append(member))return {};
            }else result.definition.members<<member;
        }
    }
    QMap<QString,QString> names;
    for(auto it=target.layers.cbegin();it!=target.layers.cend();++it)names[it.key().toCaseFolded()]=it.key();
    for(auto& member:result.definition.members){
        const auto key=member.layer.toCaseFolded();
        if(!names.contains(key)){
            if(!target.canAddLayer)return {};
            result.additions[member.layer]=source.layers.value(member.layer);
            names[key]=member.layer;
        }
        member.layer=names.value(key);
    }
    return result;
}

class BlockDialog final : public ComponentFileDialog {
public:
    using Preview=std::function<QPixmap(const BlockChoice&)>;
    BlockDialog(const ApplicationSettings& settings,const QString& working,const Drawing& doc,
                Block selection,Preview preview,QWidget* owner)
        :ComponentFileDialog(settings,working,FileManagerTab::Purpose::DxfBlock,tr("Insert block"),owner),
         target_(doc),selection_(std::move(selection)),preview_(std::move(preview)){
        setObjectName("dxfBlockDialog");
        setAttribute(Qt::WA_DeleteOnClose);
        set_initial_size({1240,720});
        const QDir symbols(QDir(settings.resolved_paths.value("Symbols")).filePath("dxf"));
        if(symbols.exists()){
            auto* library=new QPushButton(tr("Symboly"));
            library->setObjectName("dxfSymbolLibrary");
            connect(library,&QPushButton::clicked,this,[this,symbols]{browser()->navigate(symbols.absolutePath());});
            side_->addWidget(library);
        }
        local_=selector("dxfBlocks",tr("Blocks in this drawing"));
        local_->addItems(availableBlocks(target_));
        local_->setCurrentIndex(-1);
        local_->setEnabled(local_->count()>0);
        connect(local_,&QComboBox::activated,this,[this](int index){
            if(index<0)return;
            external_->setCurrentIndex(-1);
            const auto key=local_->itemText(index);
            showChoice({key,target_.blocks.value(key),{},1.,true});
        });
        external_=selector("dxfSourceBlocks",tr("Selected DXF"));
        external_->setEnabled(false);
        connect(external_,&QComboBox::activated,this,[this](int){selectExternal();});
        image_=new QLabel;
        image_->setObjectName("dxfBlockPreview");image_->setFixedSize(230,210);
        image_->setAlignment(Qt::AlignCenter);
        side_->addWidget(image_);
        message_=new QLabel;
        message_->setFixedWidth(230);message_->setWordWrap(true);message_->setTextFormat(Qt::PlainText);
        side_->addWidget(message_);
        if(!selection_.members.empty()){
            auto* name=new QLineEdit;name->setObjectName("dxfBlockName");
            name->setMaxLength(240);name->setPlaceholderText(tr("Block name"));side_->addWidget(name);
            auto* create=new QPushButton(tr("Block from selection"));
            create->setObjectName("dxfMakeBlock");side_->addWidget(create);
            connect(create,&QPushButton::clicked,this,[this,name]{
                const auto key=name->text().trimmed();
                if(key.isEmpty()||key.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))||
                    target_.blocks.keys().contains(key,Qt::CaseInsensitive)){
                    showChoice({},tr("Select geometry and enter a new name."));return;
                }
                showChoice({key,selection_});
                buttons()->button(QDialogButtonBox::Ok)->click();
            });
        }
        side_->addStretch(1);
        browser()->component_selection_changed=[this](const QString& path){load(path);};
        browser()->component_file_activated=[this](const QString& path){
            if(path.isEmpty()||path!=selected_file())return;
            if(loading_)acceptLoaded_=true;
            else{
                if(external_->currentIndex()<0&&external_->count())external_->setCurrentIndex(0);
                selectExternal();buttons()->button(QDialogButtonBox::Ok)->click();
            }
        };
    }
    BlockChoice choice()const{return choice_;}
private:
    const Drawing& target_;
    Block selection_;
    Preview preview_;
    BlockChoice choice_;
    Drawing file_;
    QLabel *image_{},*message_{};
    QComboBox *local_{},*external_{};
    int generation_{};
    bool loading_{},acceptLoaded_{};
    bool submit()override{return !choice_.name.isEmpty()&&!choice_.definition.members.empty();}
    QComboBox* selector(const char* id,const QString& label){
        auto* title=new QLabel(label);title->setWordWrap(true);title->setFixedWidth(230);side_->addWidget(title);
        auto* combo=new QComboBox;combo->setObjectName(id);combo->setFixedWidth(230);
        side_->addWidget(combo);
        return combo;
    }
    void showChoice(BlockChoice result,const QString& text={}){
        choice_=std::move(result);
        image_->clear();
        message_->setText(text.isEmpty()?choice_.name:text);
        if(submit())image_->setPixmap(preview_(choice_));
        buttons()->button(QDialogButtonBox::Ok)->setEnabled(submit());
    }
    void selectExternal(){
        if(external_->currentIndex()<0)return;
        local_->setCurrentIndex(-1);
        auto result=importBlock(file_,target_,selected_file(),external_->currentData().toString());
        if(result.definition.members.empty())showChoice({},tr("This DXF selection is empty or contains unsupported geometry."));
        else showChoice(std::move(result));
    }
    void load(const QString& path){
        const auto generation=++generation_;
        acceptLoaded_=false;loading_=!path.isEmpty();
        local_->setCurrentIndex(-1);external_->clear();external_->setEnabled(false);
        file_={};showChoice({},loading_?tr("Loading DXF…"):QString{});
        if(!loading_)return;
        // Parse just the selected file. Discard stale responses after navigation
        // or Cancel. No QObject or host drawing is accessed on the worker.
        auto* watcher=new QFutureWatcher<Drawing>(this);
        connect(watcher,&QFutureWatcher<Drawing>::finished,this,[this,generation,watcher]{
            watcher->deleteLater();
            if(generation!=generation_||!isVisible())return;
            loading_=false;
            file_=watcher->result();
            if(!file_.shapes.isEmpty())external_->addItem(tr("Entire drawing"),QString{});
            const auto names=availableBlocks(file_);
            const auto prefix=QFileInfo(selected_file()).completeBaseName()+"-";
            for(const auto& key:names){
                external_->addItem(key.startsWith(prefix,Qt::CaseInsensitive)?key.mid(prefix.size()):key,key);
                external_->setItemData(external_->count()-1,key,Qt::ToolTipRole);
            }
            if(!external_->count()){
                if(local_->currentIndex()<0)showChoice({},tr("This DXF selection is empty or contains unsupported geometry."));
                return;
            }
            external_->setEnabled(true);
            if(local_->currentIndex()>=0&&!acceptLoaded_){external_->setCurrentIndex(-1);return;}
            if(file_.shapes.size()==1&&file_.shapes.first().kind==Kind::Block){
                const auto& item=file_.shapes.first();
                const int index=external_->findData(item.name);
                if(index>=0&&item.points.first()==file_.insertionBase&&item.radius==1.&&item.span==1.&&
                    item.start==0.&&item.layer=="0"&&item.color==256&&item.rgb<0)external_->setCurrentIndex(index);
            }
            selectExternal();
            if(acceptLoaded_)buttons()->button(QDialogButtonBox::Ok)->click();
        });
        QPromise<Drawing> task;
        watcher->setFuture(task.future());
        QThreadPool::globalInstance()->start([path,task=std::move(task)]()mutable{
            task.start();
            Drawing data;
            QFile input(path);
            if(input.open(QIODevice::ReadOnly)&&input.size()<=256*1024*1024){
                auto bytes=input.readAll();
                if(input.error()!=QFile::NoError||!data.read(bytes))data={};
            }
            task.addResult(std::move(data));task.finish();
        });
    }
};
}
