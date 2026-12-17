#pragma once
#include "drawing.hpp"
#include "delete_selection.hpp"
#include "text_fields.hpp"
#include "../dimension_properties_fields.hpp"
#include <QRegularExpression>
#include <QCollator>
#include <algorithm>
#include <QCheckBox>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QHeaderView>
#include <QToolButton>
#include <zima/ui/reference_cell.hpp>

namespace zima::app::dxf {
inline QStringList dimensionStyleNames(const QMap<QString,Style>& options) {
    auto names=options.keys();
    QCollator collator{QLocale(QLocale::English)};
    collator.setNumericMode(true);
    std::stable_sort(names.begin(),names.end(),[&](const QString& a,const QString& b) {
        const bool first=a.startsWith("Standard"),second=b.startsWith("Standard");
        return first!=second?first:collator.compare(a,b)<0;
    });
    return names;
}

inline QTableWidget* referenceTable(const QString& name){
    auto* references=new QTableWidget(0,5);references->setObjectName(name);
    references->horizontalHeader()->hide();references->verticalHeader()->hide();
    references->setSelectionMode(QAbstractItemView::NoSelection);
    references->setEditTriggers(QAbstractItemView::NoEditTriggers);
    references->horizontalHeader()->setMinimumSectionSize(22);
    references->setColumnWidth(0,26);references->setColumnWidth(1,38);references->setColumnWidth(4,38);
    references->horizontalHeader()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    references->horizontalHeader()->setSectionResizeMode(3,QHeaderView::Stretch);
    ui::install_reference_cell_delegate(references);
    return references;
}

class DimensionDialog final : public ui::PropertiesSubWindow {
    DimensionTextFields* fields{};
    QComboBox *ends{},*style{};
    QDoubleSpinBox *height{},*arrow{},*scale{},*factor{};
    Style initial;
    QMap<QString,Style> choices;
    std::function<bool(Style)> commit;
    QVBoxLayout* column{};
    bool create,editing;
    QLabel *type{},*measurement{};
    QTableWidget* references{};
    std::array<QToolButton*,3> eyes{};
    void addReferences(QTabWidget* tabs,bool picking){
        auto* page=new QWidget;
        auto* layout=new QVBoxLayout(page);
        auto* form=new QFormLayout;
        type=new QLabel;
        type->setObjectName("dxfDimensionType");
        form->addRow(tr("Typ kóty"),type);
        layout->addLayout(form);
        references=referenceTable("dxfDimensionReferences");
        const QStringList names{tr("Reference"),tr("Druhá reference"),tr("Umístění")};
        for(int row=0;row<3;++row){
            references->insertRow(row);references->setRowHeight(row,34);
            references->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
            if(picking)references->setCellWidget(row,1,ui::build_reference_row_indicator([this,row]{if(arm)arm(row);}));
            references->setItem(row,2,new QTableWidgetItem(names[row]));
            auto* item=new ui::ReferenceCellItem;
            references->setItem(row,3,item);
            eyes[row]=ui::build_reference_inspection_button(false,false,[this,row,item](bool on){
                item->set_inspected(on);if(inspect)inspect();
            });
            references->setCellWidget(row,4,ui::centered_cell_widget(eyes[row]));
        }
        if(picking)connect(references,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(arm&&(column==2||column==3))arm(row);
        });
        layout->addWidget(references);
        layout->addStretch();
        tabs->addTab(page,tr("Typ a vazby"));
    }
    void applyStyle(const Style& s){
        initial=s;
        height->setValue(s.text);arrow->setValue(s.arrow);ends->setCurrentIndex(s.end);
        scale->setValue(s.scale);factor->setValue(s.valueScale);
        delete fields;
        fields=new DimensionTextFields(s.label(),this,true,false,false,true);
        column->insertWidget(0,fields);
        if(create){
            fields->findChild<QLineEdit*>("sketchDimensionDisplayText")->clear();
            fields->findChild<QLineEdit*>("sketchDimensionDisplayText")->setEnabled(false);
        }
    }
public:
    std::function<void(int)> arm;
    std::function<void()> inspect;
    bool inspecting(int row)const{return eyes[row]->isChecked();}
    void measuredValue(double value,bool angular){
        measurement->setText(tr("Měřená hodnota: %1%2").arg(value,0,'g',12).arg(angular?"°":""));
    }
    void inputs(const QString& kind,const std::array<QString,3>& values,int active,bool angular,bool round){
        type->setText(kind);
        factor->setEnabled(!angular);
        references->setRowHidden(1,round);
        references->setFixedHeight(references->verticalHeader()->length()+4);
        for(int row=0;row<3;++row){
            auto* item=static_cast<ui::ReferenceCellItem*>(references->item(row,3));
            const auto& text=values[row];
            if(text.isEmpty()){
                item->clear_reference();eyes[row]->setChecked(false);
            }else item->set_reference(text);
            item->setText(text.isEmpty()?tr("Vybrat referenci"):text);
            item->set_active_input(row==active);
            if(auto* indicator=references->cellWidget(row,1))ui::set_reference_row_populated(indicator,!text.isEmpty());
            eyes[row]->setEnabled(!text.isEmpty());
        }
    }
    void clearMeasurement(){measurement->setText(QStringLiteral("—"));}
    void selectStyle(const QString& name){
        if(style->findText(name)>=0){style->setCurrentText(name);applyStyle(choices.value(name,initial));}
    }
    DimensionDialog(QWidget* owner,const Style& s,const QMap<QString,Style>& options,
                    bool createStyle,double measured,std::function<bool(Style)> accept,bool editStyle=false,bool angular=false,bool picking=false)
        :PropertiesSubWindow(createStyle?tr("Dimension style"):tr("Vlastnosti kóty"),owner),
         choices(options),commit(std::move(accept)),create(createStyle),editing(editStyle){
        setObjectName("dxfDimensionDialog");
        set_initial_size({580,590});
        setAttribute(Qt::WA_DeleteOnClose);
        auto* form=new QFormLayout;
        content_layout()->addLayout(form);
        style=new QComboBox;
        style->setObjectName("dxfStyleName");style->addItems(dimensionStyleNames(choices));style->setEditable(create);
        style->setCurrentText(s.name);
        form->addRow(create&&!editing?tr("New style name"):tr("Dimension style"),style);
        if(editing)style->setEnabled(false);
        else if(create){style->setEditText({});style->lineEdit()->setMaxLength(80);}
        else {
            measurement=new QLabel;
            measurement->setObjectName("dxfDimensionMeasured");
            form->addRow(measurement);
            measuredValue(measured,angular);
        }
        auto* tabs=new QTabWidget;
        content_layout()->addWidget(tabs);
        if(!create)addReferences(tabs,picking);
        auto* value=new QWidget;column=new QVBoxLayout(value);column->addStretch();
        tabs->addTab(value,tr("Hodnota a tolerance"));
        auto* appearance=new QWidget;
        auto* layout=new QFormLayout(appearance);
        tabs->addTab(appearance,tr("Dimension style"));
        const auto size=[&](QString id,QString title){
            auto* box=new QDoubleSpinBox;box->setObjectName(id);
            box->setDecimals(8);box->setRange(.00000001,1.e8);box->setSingleStep(.5);
            layout->addRow(title,box);return box;
        };
        scale=size("dxfStyleScale",tr("Style scale"));
        factor=size("dxfValueScale",tr("Value scale"));factor->setEnabled(!angular);
        height=size("dxfDimHeight",tr("Text height"));
        arrow=size("dxfDimArrow",tr("Arrow size"));
        ends=new QComboBox;ends->addItems({tr("Filled arrow"),tr("Open arrow"),tr("Tick")});
        layout->addRow(tr("Dimension ends"),ends);
        applyStyle(s);
        if(create)tabs->setCurrentIndex(1);
        connect(style,&QComboBox::activated,this,[this]{applyStyle(choices.value(style->currentText(),initial));});
    }
    bool validText(){
        const auto label=fields->value();
        if(QString::fromStdString(label.text_override+label.prefix+label.suffix+label.symmetric_tolerance+
            label.single_tolerance+label.upper_tolerance+label.lower_tolerance).size()<=210)return true;
        show_submission_error(tr("Dimension text is too long."));return false;
    }
    bool submit() override {
        auto result=currentStyle();
        if(create&&!editing){
            result.name=style->currentText().trimmed();
            if(result.name.isEmpty()||choices.keys().contains(result.name,Qt::CaseInsensitive)||
               result.name.contains(QRegularExpression(R"([<>/\\":;?*|=,\x00-\x1f])"))){
                show_submission_error(tr("Enter a unique style name."));return false;
            }
        }
        return validText()&&commit(result);
    }
    Style currentStyle()const{
        auto result=initial;
        auto label=fields->value();
        if(label!=initial.label()){
            result.precision=label.decimals;
            result.annotation=std::make_shared<kernel::DimensionTextStyle>(label);
        }
        const auto exact=[](QDoubleSpinBox* box,double original){
            return std::abs(original-box->value())<=5.e-9?original:box->value();
        };
        result.text=exact(height,initial.text);result.arrow=exact(arrow,initial.arrow);
        result.end=ends->currentIndex();result.scale=exact(scale,initial.scale);
        result.valueScale=exact(factor,initial.valueScale);
        return result;
    }
};

class CommandNumber final : public QDoubleSpinBox {
    QString textFromValue(double value) const override {
        auto text=QDoubleSpinBox::textFromValue(value);
        if(text.contains(locale().decimalPoint())){
            while(text.endsWith('0'))text.chop(1);
            if(text.endsWith(locale().decimalPoint()))text.chop(locale().decimalPoint().size());
        }
        return text;
    }
};
inline QComboBox* hatchLineControl(const QString& initial){
    auto* line=new QComboBox;line->setObjectName("dxfHatchLine");
    line->addItem(QObject::tr("By layer"),"BYLAYER");
    line->addItem(QObject::tr("Continuous"),"CONTINUOUS");
    line->addItem(QObject::tr("Dashed"),"DASHED");
    line->addItem(QObject::tr("Dash-dot"),"CENTER");
    line->setCurrentIndex(std::max(0,line->findData(initial)));
    return line;
}
class CommandDialog final : public ui::PropertiesSubWindow {
    QFormLayout* form{};
    QTableWidget* references{};
    QMap<int,int> indices;
    QMap<int,QToolButton*> eyes;
public:
    enum Input { None=-1,Selection,Base,End,Third,From,To };
    Input active=None;
    std::function<void(Input,bool)> arm;
    std::function<void()> inspect;
    std::optional<QPointF> first,last,third,from,to;
    QDoubleSpinBox *thirdX{},*thirdY{};
    bool clockwise=false,tangent=false;
    double previousAngle{};
    Shape chain{Kind::Polyline,{}};
    QPushButton *addVertex{},*removeVertex{};
    bool inspecting(Input key)const{return eyes.contains(key)&&eyes[key]->isChecked();}
    void addInput(Input key,const QString& name){
        const int row=references->rowCount();indices[key]=row;
        references->insertRow(row);references->setRowHeight(row,34);
        references->setItem(row,0,new QTableWidgetItem(QString::number(row+1)));
        auto* indicator=ui::build_reference_row_indicator([this,key]{if(arm)arm(key,true);});
        references->setCellWidget(row,1,indicator);
        references->setItem(row,2,new QTableWidgetItem(name));
        references->setItem(row,3,new ui::ReferenceCellItem);
        auto* eye=ui::build_reference_inspection_button(false,false,[this,key](bool on){
            static_cast<ui::ReferenceCellItem*>(references->item(indices[key],3))->set_inspected(on);
            if(inspect)inspect();
        });
        eyes[key]=eye;references->setCellWidget(row,4,ui::centered_cell_widget(eye));
        references->setFixedHeight(references->verticalHeader()->length()+4);
    }
    void reference(Input key,const QString& value){
        if(!indices.contains(key))return;
        const int row=indices[key];
        auto* item=static_cast<ui::ReferenceCellItem*>(references->item(row,3));
        if(value.isEmpty()){item->clear_reference();eyes[key]->setChecked(false);}
        else item->set_reference(value);
        item->setText(value.isEmpty()?tr("Vybrat referenci"):value);
        item->set_active_input(key==active);
        ui::set_reference_row_populated(references->cellWidget(row,1),!value.isEmpty());
        eyes[key]->setEnabled(!value.isEmpty());
    }
    std::function<QString()> confirm;
    std::function<void(QDoubleSpinBox*)> changed;
    QDoubleSpinBox *x{},*y{},*endX{},*endY{},*angle{},*distance{},*diameter{},*factor{};
    DeleteSelection* deletion{};
    QSpinBox *columns{},*rows{},*instances{};
    QComboBox* arrayType{};
    QCheckBox* rotateCopies{};
    bool circular()const{return arrayType&&arrayType->currentIndex()==1;}
    void arrayControls(){
        arrayType=new QComboBox;arrayType->setObjectName("dxfArrayType");
        arrayType->addItems({tr("Rectangular array"),tr("Kruhové")});
        form->insertRow(0,tr("Typ"),arrayType);
        columns=count("dxfColumns",tr("Columns"),2);
        rows=count("dxfRows",tr("Rows"),1);
        instances=count("dxfInstances",tr("Count including original"),6);
        instances->setRange(2,1000);instances->setKeyboardTracking(false);
        angle=number("dxfAngle",tr("Total angle"),-360.,360.);
        angle->setMaximum(360.);angle->setSuffix("°");angle->setSingleStep(15);
        rotateCopies=new QCheckBox(tr("Rotate copies"));
        rotateCopies->setObjectName("dxfRotateCopies");rotateCopies->setChecked(true);
        form->addRow(rotateCopies);
        const auto refresh=[this]{
            const bool polar=circular(),anchor=polar&&!rotateCopies->isChecked();
            const auto base=polar?tr("Center point"):tr("Base point");
            const auto end=polar?tr("Base point"):tr("End point");
            references->item(indices[Base],2)->setText(base);
            references->item(indices[End],2)->setText(end);
            references->setRowHidden(indices[End],polar&&!anchor);
            references->setFixedHeight(references->verticalHeader()->length()+4);
            const auto label=[this](QWidget* field,const QString& text){
                static_cast<QLabel*>(form->labelForField(field))->setText(text);
            };
            label(x,base+" X");label(y,base+" Y");
            label(endX,polar?end+" X":tr("Column spacing"));
            label(endY,polar?end+" Y":tr("Row spacing"));
            for(auto* field:{endX,endY})form->setRowVisible(field,!polar||anchor);
            for(auto* field:{columns,rows})form->setRowVisible(field,!polar);
            form->setRowVisible(instances,polar);form->setRowVisible(angle,polar);
            form->setRowVisible(rotateCopies,polar);
            last.reset();
            if(changed)changed(nullptr);
        };
        connect(arrayType,&QComboBox::currentIndexChanged,this,refresh);
        connect(rotateCopies,&QCheckBox::toggled,this,refresh);
        refresh();
    }
    QLineEdit* item{};
    void addItemNumber(QString value){
        item=new QLineEdit(value);item->setObjectName("dxfItemNumber");item->setMaxLength(32);
        form->addRow(tr("Item number"),item);
        connect(item,&QLineEdit::textChanged,this,[this]{if(changed)changed(nullptr);});
    }
    QComboBox *pattern{},*hatchLine{};
    QLineEdit* word{};
    TextFields textFields;
    bool aiming=false;
    QComboBox *direction{},*anchor{},*entityLayer{};
    QLabel* measurement{};
    void addMeasurement(){
        measurement=new QLabel;
        measurement->setObjectName("dxfMeasurementResult");
        measurement->setTextFormat(Qt::PlainText);
        measurement->setWordWrap(true);
        measurement->setTextInteractionFlags(Qt::TextSelectableByMouse);
        content_layout()->addWidget(measurement);
    }
    void addAlignment(int index){
        direction=new QComboBox;direction->setObjectName("dxfAlignDirection");
        direction->addItems({tr("Vodorovně"),tr("Svisle")});
        anchor=new QComboBox;anchor->setObjectName("dxfAlignAnchor");
        anchor->addItems({tr("Start point"),tr("Střed"),tr("End point")});anchor->setCurrentIndex(index);
        form->addRow(tr("Směr"),direction);form->addRow(tr("Fixed point"),anchor);
        for(auto* box:{anchor,direction})connect(box,&QComboBox::currentIndexChanged,this,[this]{if(changed)changed(nullptr);});
    }
    void addText(const QString& initial,double height,double rotation,const Drawing& doc,
                 const TextFace& face,int xAlign,int yAlign){
        word=new QLineEdit(initial);word->setObjectName("dxfTextValue");word->setMaxLength(240);
        form->addRow(tr("Text"),word);
        factor=number("dxfTextHeight",tr("Text height"),.001,height);
        angle=number("dxfTextAngle",tr("Úhel"),-360.,rotation);
        angle->setMaximum(360.);angle->setSuffix("°");
        textFields.setup(form,doc,face,xAlign,yAlign);
        for(auto* box:{textFields.horizontal,textFields.vertical,textFields.fonts})
            connect(box,&QComboBox::currentIndexChanged,this,[this]{if(changed)changed(nullptr);});
        connect(word,&QLineEdit::textChanged,this,[this]{if(changed)changed(nullptr);});
    }
    void addPattern(const QComboBox* source,const QString& line){
        pattern=new QComboBox;pattern->setObjectName("dxfHatchPattern");
        for(int i=0;i<source->count();++i)pattern->addItem(source->itemText(i));
        pattern->setCurrentIndex(source->currentIndex());
        form->addRow(tr("Hatch style"),pattern);
        hatchLine=hatchLineControl(line);form->addRow(tr("Line type"),hatchLine);
        connect(hatchLine,&QComboBox::currentIndexChanged,this,[this]{if(changed)changed(nullptr);});
        connect(pattern,&QComboBox::currentIndexChanged,this,[this]{if(changed)changed(nullptr);});
    }
    QCheckBox* keep{};
    CommandDialog(QWidget* owner,const QString& title,const QString& id,const Drawing* deleteSource=nullptr)
        :PropertiesSubWindow(title,owner){
        setAttribute(Qt::WA_DeleteOnClose);setObjectName(id);set_initial_size({406,160});
        if(deleteSource){
            // Delete picks directly in the drawing. Its pending entities are the only inputs.
            setProperty("expandBottomTable",true);
            deletion=new DeleteSelection(*deleteSource);
            content_layout()->addWidget(deletion,1);
            connect(deletion,&QTableWidget::cellClicked,this,[this](int,int column){
                if(arm&&(column==2||column==3))arm(Selection,false);
            });
            return;
        }
        references=referenceTable("dxfCommandReferences");
        connect(references,&QTableWidget::cellClicked,this,[this](int row,int column){
            if(arm&&(column==2||column==3))arm(Input(indices.key(row)),false);
        });
        content_layout()->addWidget(references);
        form=new QFormLayout;
        content_layout()->addLayout(form);
    }
    QDoubleSpinBox* number(QString id,QString title,double low=-1.e10,double initial=0.){
        auto* box=new CommandNumber;box->setObjectName(id);box->setDecimals(8);
        box->setRange(low,1.e10);box->setValue(initial);box->setKeyboardTracking(false);
        form->addRow(title,box);
        connect(box,&QDoubleSpinBox::valueChanged,this,[this,box]{if(changed)changed(box);});
        return box;
    }
    QSpinBox* count(QString id,QString title,int initial){
        auto* box=new QSpinBox;box->setObjectName(id);box->setRange(1,100);box->setValue(initial);
        form->addRow(title,box);
        connect(box,&QSpinBox::valueChanged,this,[this]{if(changed)changed(nullptr);});
        return box;
    }
    QComboBox* choice(const QString& title,const QString& id){
        auto* box=new QComboBox;box->setObjectName(id);form->addRow(title,box);return box;
    }
    void originals(bool checked){
        keep=new QCheckBox(tr("Keep originals"));keep->setChecked(checked);keep->setObjectName("dxfKeep");
        form->addRow(keep);
        connect(keep,&QCheckBox::toggled,this,[this]{if(changed)changed(nullptr);});
    }
    static void display(QDoubleSpinBox* box,double value){
        if(!box)return;
        const QSignalBlocker guard(box);box->setValue(value);
    }
    bool submit() override {
        if(!confirm)return false;
        const auto error=confirm();
        if(!error.isEmpty()){show_submission_error(error);return false;}
        return true;
    }
};
}
