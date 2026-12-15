#pragma once
#include "properties.hpp"
#include "../resource_icon.hpp"
#include <QScreen>
#include <QTreeWidget>
#include <QStackedWidget>
#include <QPushButton>
#include <QPainter>

namespace zima::app::dxf {
class BelowCombo final:public QComboBox {
public:
    void showPopup() override {
        QComboBox::showPopup();
        auto* panel=view()->window();
        if(panel==window()||!panel->isVisible())return;
        const auto area=screen()->availableGeometry();
        const auto pos=mapToGlobal(QPoint(0,height()+2));
        const auto w=std::min(panel->width(),area.width());
        const auto h=std::min(panel->height(),area.bottom()-pos.y()+1);
        if(h<height()*2&&h<panel->height())return;
        panel->setGeometry(std::clamp(pos.x(),area.left(),area.right()-w+1),pos.y(),w,h);
    }
};
inline QIcon chip(QColor c){
    QPixmap p(16,16);p.fill(c);return QIcon(p);
}
inline QComboBox* layerColour(const Layer& layer){
    auto* box=new QComboBox;box->setMinimumWidth(70);
    for(int i=1;i<=9;++i)box->addItem(chip(ink(i,true)),QString::number(i),i);
    if(layer.color>9||layer.rgb>=0)
        box->addItem(chip(ink(layer.color,true,layer.rgb)),QString::number(layer.color),layer.color);
    box->setCurrentIndex(box->count()>9?9:layer.color-1);
    return box;
}
inline QComboBox* layerPen(int value,bool available){
    auto* box=new QComboBox;
    box->setEnabled(available);box->setToolTip(QObject::tr("Pen width"));
    box->addItem(QObject::tr("Default"),-3);
    auto add=[&](int w){box->addItem(box->locale().toString(w*.01,'f',2)+" mm",w);};
    for(int w:{0,5,9,13,15,18,20,25,30,35,40,50,53,60,70,80,90,100,106,120,140,158,200,211})add(w);
    if(box->findData(value)<0)add(value);
    box->setCurrentIndex(box->findData(value));
    return box;
}
inline bool validLayer(const QString& key,const QMap<QString,Layer>& layers){
    return !key.isEmpty()&&key.size()<=100&&!key.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))&&
        !layers.keys().contains(key,Qt::CaseInsensitive);
}
struct FileSettings {
    DrawingDefaults defaults;
    QMap<QString,Layer> layers;
    QString current;
    QMap<QString,Style> styles;
    bool operator==(const FileSettings&) const=default;
};
class SettingsDialog final:public ui::PropertiesSubWindow {
    const Drawing& source;
    FileSettings draft;
    std::function<void(const FileSettings&)> commit;
    QStackedWidget* pages=new QStackedWidget;
    QTreeWidget* tree=new QTreeWidget;
    QTableWidget *layers{},*styles{};
    QComboBox *ratio{},*paper{},*pattern{},*line{};
    TextFields textFields;
    QCheckBox *outline{},*cross{};
    QDoubleSpinBox* inclination{};
    QLineEdit* styleName{};
    QDoubleSpinBox *spacing{},*text{},*angle{},*lineScale{};
    QPushButton* modify{};
    QVBoxLayout* page(const QString& name,const QString& icon){
        auto* node=new QTreeWidgetItem(tree,{name});
        node->setIcon(0,resource_icon(icon));
        auto* pane=new QWidget;pages->addWidget(pane);
        auto* layout=new QVBoxLayout(pane);layout->setContentsMargins(6,0,0,0);
        auto* title=new QLabel(name);
        auto font=title->font();font.setBold(true);title->setFont(font);
        layout->addWidget(title);
        return layout;
    }
    static QTableWidget* list(const QStringList& headers){
        auto* grid=new QTableWidget(0,int(headers.size()));
        grid->setHorizontalHeaderLabels(headers);
        grid->verticalHeader()->hide();grid->verticalHeader()->setDefaultSectionSize(36);
        grid->setSelectionBehavior(QAbstractItemView::SelectRows);
        grid->setSelectionMode(QAbstractItemView::SingleSelection);
        grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
        grid->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
        grid->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
        return grid;
    }
    static QDoubleSpinBox* number(double value,double low=.000001,double high=1.e8){
        auto* box=new CommandNumber;
        box->setDecimals(8);box->setRange(low,high);box->setValue(value);
        return box;
    }
    void addLayer(const QString& key,const QString& caption){
        const auto layer=draft.layers.value(key);
        const int row=layers->rowCount();layers->insertRow(row);
        auto* label=new QTableWidgetItem(caption);
        label->setData(Qt::UserRole,key);label->setToolTip(key);
        layers->setItem(row,0,label);
        for(int col:{1,2}){
            auto* item=new QTableWidgetItem;
            item->setCheckState((col==1?layer.visible:layer.locked)?Qt::Checked:Qt::Unchecked);
            layers->setItem(row,col,item);
        }
        auto* aci=layerColour(layer);
        auto* weight=layerPen(layer.weight,source.canWeight);
        auto* types=new QComboBox;
        auto names=source.lineTypes.values();names.removeAll("BYLAYER");names.removeAll("BYBLOCK");
        if(!names.contains(layer.lineType))names<<layer.lineType;
        names.sort();types->addItems(names);types->setCurrentText(layer.lineType);
        layers->setCellWidget(row,3,aci);layers->setCellWidget(row,4,weight);layers->setCellWidget(row,5,types);
        if(key==draft.current)layers->setCurrentCell(row,0);
    }
    void populateStyles(){
        const auto current=draft.defaults.style;
        styles->setRowCount(0);
        for(const auto& key:dimensionStyleNames(draft.styles)){
            const auto& item=*draft.styles.constFind(key);
            const int row=styles->rowCount();styles->insertRow(row);
            styles->setItem(row,0,new QTableWidgetItem(item.name));
            int col=1;
            for(double value:{item.scale,item.valueScale,item.text,item.arrow})
                styles->setItem(row,col++,new QTableWidgetItem(locale().toString(value,'g',8)));
        }
        const auto matches=styles->findItems(current,Qt::MatchExactly);
        for(auto* item:matches)if(!item->column())styles->setCurrentItem(item);
    }
    void styleDialog(bool editing){
        const auto name=draft.defaults.style;
        if(!draft.styles.contains(name)||(editing&&!source.canEditStyle(name)))return;
        auto* dialog=new DimensionDialog(parentWidget(),draft.styles.value(name),draft.styles,true,0.,
            [this](Style s){
                draft.styles.insert(s.name,s);draft.defaults.style=s.name;
                populateStyles();return true;
            },editing);
        setEnabled(false);
        connect(this,&QDialog::finished,dialog,&QDialog::reject);
        connect(dialog,&QDialog::finished,this,[this]{setEnabled(true);raise();});
        dialog->show();
    }
public:
    SettingsDialog(QWidget* owner,const Drawing& doc,FileSettings current,const QComboBox* scales,
                   const QComboBox* patterns,const std::function<QString(QString)>& caption,
                   std::function<void(const FileSettings&)> save)
        :PropertiesSubWindow(tr("DXF settings"),owner),source(doc),draft(std::move(current)),commit(std::move(save)){
        setAttribute(Qt::WA_DeleteOnClose);setProperty("expandBottomTable",true);
        setObjectName("dxfSettingsDialog");
        tree->setObjectName("dxfSettingsTree");tree->setHeaderHidden(true);tree->setRootIsDecorated(false);
        tree->setFixedWidth(205);tree->setIconSize({21,21});
        auto* panel=new QHBoxLayout;content_layout()->addLayout(panel,1);
        panel->addWidget(tree);panel->addWidget(pages,1);
        connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem* item){
            if(item)pages->setCurrentIndex(tree->indexOfTopLevelItem(item));
        });
        auto& d=draft.defaults;
        auto* general=page(tr("Scale and format"),"drawing-format");
        auto* form=new QFormLayout;general->addLayout(form);
        ratio=new QComboBox;ratio->setEditable(true);ratio->setObjectName("dxfDefaultRatio");
        ratio->setInsertPolicy(QComboBox::NoInsert);ratio->lineEdit()->setMaxLength(40);
        for(int i=0;i<scales->count();++i)ratio->addItem(scales->itemText(i));
        ratio->setCurrentText(d.ratio);
        paper=new QComboBox;paper->addItems({"A4","A3","A2","A1","A0"});paper->setCurrentIndex(d.paper);
        outline=new QCheckBox(tr("Show format"));outline->setChecked(d.show);
        form->addRow(tr("Scale"),ratio);form->addRow(tr("Formát"),paper);form->addRow(outline);
        lineScale=number(d.lineScale);lineScale->setObjectName("dxfLineScale");
        form->addRow(tr("Line type scale"),lineScale);
        general->addStretch();
        auto* layerPage=page(tr("Layers"),"dxf-layers");
        layers=list({tr("Layer"),tr("Visible"),tr("Locked"),tr("Barva"),tr("Pen width"),tr("Line type")});
        layers->setObjectName("dxfLayerGrid");layerPage->addWidget(layers,1);
        for(const auto& key:draft.layers.keys())addLayer(key,caption(key));
        auto* addRow=new QHBoxLayout;layerPage->addLayout(addRow);
        auto* input=new QLineEdit;input->setPlaceholderText(tr("New layer"));input->setMaxLength(100);
        auto* add=new QPushButton(tr("Přidat"));addRow->addWidget(input);addRow->addWidget(add);
        input->setEnabled(doc.canAddLayer);add->setEnabled(false);
        connect(input,&QLineEdit::textChanged,this,[this,add](QString key){add->setEnabled(validLayer(key.trimmed(),draft.layers));});
        connect(add,&QPushButton::clicked,this,[this,input]{
            auto key=input->text().trimmed();if(!validLayer(key,draft.layers))return;
            draft.layers.insert(key,Layer{});addLayer(key,key);layers->setCurrentCell(layers->rowCount()-1,0);input->clear();
        });
        auto* stylePage=page(tr("Dimension styles"),"drawing-dimension");
        styles=list({tr("Dimension style"),tr("Display scale"),tr("Unit scale"),tr("Text height"),tr("Arrow size")});
        styles->setObjectName("dxfStyleGrid");stylePage->addWidget(styles,1);
        auto* buttons=new QHBoxLayout;stylePage->addLayout(buttons);
        auto* create=new QPushButton(tr("New dimension style"));create->setObjectName("dxfAddStyle");
        create->setEnabled(doc.canAddStyle());
        modify=new QPushButton(tr("Upravit"));modify->setObjectName("dxfEditStyle");
        buttons->addWidget(create);buttons->addWidget(modify);buttons->addStretch();
        connect(create,&QPushButton::clicked,this,[this]{styleDialog(false);});
        connect(modify,&QPushButton::clicked,this,[this]{styleDialog(true);});
        connect(styles,&QTableWidget::cellDoubleClicked,this,[this]{styleDialog(true);});
        connect(styles,&QTableWidget::currentCellChanged,this,[this](int row){
            if(row<0)return;
            draft.defaults.style=styles->item(row,0)->text();
            modify->setEnabled(source.canEditStyle(draft.defaults.style));
        });
        populateStyles();
        auto* hatch=page(tr("Hatch"),"dxf-hatch");
        auto* hatchForm=new QFormLayout;hatch->addLayout(hatchForm);
        pattern=new QComboBox;pattern->setObjectName("dxfDefaultHatch");
        for(int i=0;i<patterns->count();++i)pattern->addItem(patterns->itemText(i));
        pattern->setCurrentIndex(d.pattern);line=hatchLineControl(d.hatchLine);
        spacing=number(d.spacing);spacing->setObjectName("dxfDefaultSpacing");
        hatchForm->addRow(tr("Hatch style"),pattern);hatchForm->addRow(tr("Line type"),line);
        hatchForm->addRow(tr("Spacing"),spacing);
        const auto initial=hatchStyle(d.hatches,d.pattern);
        inclination=number(initial.angle,-360,360);inclination->setSuffix("°");
        inclination->setObjectName("dxfHatchAngle");
        cross=new QCheckBox(tr("Crosshatch"));cross->setObjectName("dxfHatchCross");
        cross->setChecked(initial.cross);
        hatchForm->addRow(tr("Úhel"),inclination);hatchForm->addRow({},cross);
        auto* preview=new QLabel;hatch->addWidget(preview);
        auto* row=new QHBoxLayout;hatch->addLayout(row);hatch->addStretch();
        styleName=new QLineEdit;styleName->setObjectName("dxfHatchName");styleName->setMaxLength(40);
        auto* store=new QPushButton(tr("Save"));store->setObjectName("dxfSaveHatch");
        auto* remove=new QPushButton(tr("Delete"));remove->setObjectName("dxfDeleteHatch");
        row->addWidget(new QLabel(tr("Name")));row->addWidget(styleName,1);
        row->addWidget(store);row->addWidget(remove);
        for(QWidget* control:QList<QWidget*>{styleName,inclination,cross})control->setEnabled(doc.canStoreDefaults());
        auto actions=[this,store,remove]{
            const auto key=styleName->text().trimmed();
            store->setEnabled(source.canStoreDefaults()&&!key.isEmpty()&&draft.defaults.hatches.size()<32&&
                              pattern->findText(key,Qt::MatchFixedString)<0);
            remove->setEnabled(pattern->currentIndex()>=builtInHatches);
        };
        auto draw=[this,preview]{
            QPixmap image(440,150);image.fill(Qt::black);QPainter p(&image);
            p.setRenderHint(QPainter::Antialiasing);
            const auto type=line->currentIndex();
            const auto style=type==2?Qt::DashLine:type==3?Qt::DashDotLine:Qt::SolidLine;
            p.setPen(QPen(Qt::white,1,style));
            const double step=std::clamp(spacing->value()*5.,3.,100.);
            p.translate(image.width()/2.,image.height()/2.);p.rotate(-inclination->value());
            for(int family=0;family<(cross->isChecked()?2:1);++family){
                for(int i=-int(240/step);i<=int(240/step);++i)
                    p.drawLine(QPointF(-240,i*step),QPointF(240,i*step));
                p.rotate(90);
            }
            p.end();preview->setPixmap(image);
        };
        connect(pattern,&QComboBox::currentIndexChanged,this,[this,actions,draw](int index){
            const auto h=hatchStyle(draft.defaults.hatches,index);
            inclination->setValue(h.angle);cross->setChecked(h.cross);
            if(index>=builtInHatches){line->setCurrentIndex(line->findData(h.line));spacing->setValue(h.spacing);}
            styleName->clear();actions();draw();
        });
        connect(styleName,&QLineEdit::textChanged,this,actions);
        connect(store,&QPushButton::clicked,this,[this]{
            const auto key=styleName->text().trimmed();
            draft.defaults.hatches.append({key,line->currentData().toString(),inclination->value(),
                                           spacing->value(),cross->isChecked()});
            pattern->addItem(key);pattern->setCurrentIndex(pattern->count()-1);
        });
        connect(remove,&QPushButton::clicked,this,[this]{
            const auto index=pattern->currentIndex();if(index<builtInHatches)return;
            draft.defaults.hatches.removeAt(index-builtInHatches);pattern->removeItem(index);
        });
        connect(inclination,&QDoubleSpinBox::valueChanged,this,draw);
        connect(cross,&QCheckBox::toggled,this,draw);
        connect(line,&QComboBox::currentIndexChanged,this,draw);
        connect(spacing,&QDoubleSpinBox::valueChanged,this,draw);actions();draw();
        auto* letters=page(tr("Text"),"sketch-text");
        auto* textForm=new QFormLayout;letters->addLayout(textForm);
        text=number(d.text,.001);angle=number(d.angle,-360,360);angle->setSuffix("°");
        text->setObjectName("dxfDefaultTextHeight");
        textForm->addRow(tr("Text height"),text);textForm->addRow(tr("Úhel"),angle);
        textFields.setup(textForm,doc,d.face,d.textX,d.textY,letters);
        int captionWidth=300;
        for(int i=0;i<layers->rowCount();++i)
            captionWidth=std::max(captionWidth,layers->fontMetrics().horizontalAdvance(layers->item(i,0)->text())+32);
        int width=tree->width()+captionWidth+76;
        for(int col=1;col<layers->columnCount();++col)width+=layers->columnWidth(col);
        const int height=210+layers->verticalHeader()->length();
        set_initial_size({std::min(owner->width()-20,std::max(width,1040)),
                          std::min(owner->height()-20,std::max(height,565))});
        tree->setCurrentItem(tree->topLevelItem(0));
        if(!doc.canStoreDefaults())content_layout()->addWidget(new QLabel(tr("This DXF cannot store custom defaults.")));
    }
    bool submit() override {
        auto& d=draft.defaults;
        const auto scale=ratio->currentText().trimmed().replace(',','.').remove(' ');
        if(!ratioFactor(scale)){show_submission_error(tr("Enter a scale such as 1:2."));return false;}
        if(std::abs(d.lineScale-lineScale->value())>5.e-9)d.lineScale=lineScale->value();
        d.ratio=scale;d.paper=paper->currentIndex();d.show=outline->isChecked();
        d.pattern=pattern->currentIndex();d.hatchLine=line->currentData().toString();
        d.spacing=spacing->value();d.text=text->value();d.angle=angle->value();
        d.face=textFields.face();d.textX=textFields.horizontal->currentIndex();d.textY=textFields.vertical->currentIndex();
        if(d.pattern>=builtInHatches){
            auto& style=d.hatches[d.pattern-builtInHatches];
            style.angle=inclination->value();style.cross=cross->isChecked();
            style.spacing=d.spacing;style.line=d.hatchLine;
        }else{
            const auto h=hatchStyle(d.hatches,d.pattern);
            if(h.angle!=inclination->value()||h.cross!=cross->isChecked()){
                show_submission_error(tr("Save the new hatch style under a name first."));styleName->setFocus();return false;
            }
        }
        for(int row=0;row<layers->rowCount();++row){
            const auto key=layers->item(row,0)->data(Qt::UserRole).toString();
            auto& item=draft.layers[key];
            item.visible=layers->item(row,1)->checkState()==Qt::Checked;
            item.locked=layers->item(row,2)->checkState()==Qt::Checked;
            const auto* color=static_cast<QComboBox*>(layers->cellWidget(row,3));
            if(color->currentIndex()<9){item.rgb=-1;item.color=color->currentData().toInt();}
            item.weight=static_cast<QComboBox*>(layers->cellWidget(row,4))->currentData().toInt();
            item.lineType=static_cast<QComboBox*>(layers->cellWidget(row,5))->currentText();
            if(row==layers->currentRow()&&item.visible&&!item.locked)draft.current=key;
        }
        if(!textFields.install()){show_submission_error(tr("Cannot save the selected font."));return false;}
        commit(draft);return true;
    }
};
}
