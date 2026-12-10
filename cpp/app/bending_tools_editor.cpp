#include "bending_tools_editor.hpp"
#include <zima/ui/unit_spin_box.hpp>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QEvent>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <tuple>

namespace zima::app {
BendingToolPicker::BendingToolPicker(document::BendingCatalogue catalogue,QString language,
        std::optional<document::BendingToolRecord> selected,Changed changed,QWidget* parent)
    :QWidget(parent),catalogue_(std::move(catalogue)),language_(std::move(language)),
      selected_(std::move(selected)),changed_(std::move(changed)) {
    setObjectName("bendingToolPicker");auto* form=new QFormLayout(this);form->setContentsMargins(0,0,0,0);
    groups_=new QComboBox(this);groups_->setObjectName("bendingToolGroup");
    groups_->addItem(tr("All bending material groups"),QString{});
    for(const auto& g:catalogue_.groups)groups_->addItem(bending_group_name(g,language_),QString::fromStdString(g.id));
    if(selected_)groups_->setCurrentIndex(std::max(0,groups_->findData(QString::fromStdString(selected_->group_id))));
    tools_=new QComboBox(this);tools_->setObjectName("bendingToolSelection");
    description_=new QLabel(this);description_->setObjectName("bendingToolDescription");description_->setWordWrap(true);
    form->addRow(tr("Bending material group"),groups_);form->addRow(tr("Bending tool"),tools_);form->addRow(description_);
    connect(groups_,&QComboBox::activated,this,[this]{refresh();});
    connect(tools_,&QComboBox::activated,this,[this](int index){
        if(index==0)selected_.reset();
        else {const auto row=tools_->itemData(index).toInt();if(row<0)return;selected_=choices_.at(row);}
        changed_(selected_);refresh();
    });
    refresh();
}
void BendingToolPicker::set_context(double t,double r,double k,double a,bool preserve) {
    if(thickness_==t&&radius_==r&&k_factor_==k&&angle_==a&&preserve_radius_==preserve)return;
    thickness_=t;radius_=r;k_factor_=k;angle_=a;preserve_radius_=preserve;refresh();
}
void BendingToolPicker::set_selection(std::optional<document::BendingToolRecord> value) {
    if(selected_==value)return;selected_=std::move(value);refresh();
}
void BendingToolPicker::refresh() {
    const QSignalBlocker block(tools_);tools_->clear();choices_.clear();
    tools_->addItem(tr("Manual values"),-1);
    const auto group=groups_->currentData().toString().toStdString();
    if(selected_)tools_->addItem(tr("%1 (stored in part)").arg(QString::fromStdString(selected_->name)),-1);
    for(const auto& t:catalogue_.tools)
        if((group.empty()||t.group_id==group)&&document::bending_tool_matches(t,thickness_,radius_,angle_,preserve_radius_))choices_.push_back(t);
    std::ranges::sort(choices_,[](const auto& a,const auto& b){return std::tie(a.opening_mm,a.name)<std::tie(b.opening_mm,b.name);});
    for(std::size_t i=0;i<choices_.size();++i) {
        const auto& t=choices_[i];
        const auto text=t.allowance_method==document::BendAllowanceMethod::Deduction90
            ? tr("%1 · V%2 · 90° deduction %3 mm").arg(QString::fromStdString(t.name)).arg(t.opening_mm,0,'g',9).arg(t.deduction90_mm,0,'g',9)
            : QStringLiteral("%1 · V%2 · Ri %3 · K %4").arg(QString::fromStdString(t.name))
                .arg(t.opening_mm,0,'g',9).arg(t.inside_radius_mm,0,'g',9).arg(t.k_factor,0,'g',9);
        tools_->addItem(text,static_cast<int>(i));
    }
    tools_->setCurrentIndex(selected_?1:0);
    QString text;
    if(selected_) {
        text=selected_->allowance_method==document::BendAllowanceMethod::Deduction90
            ? tr("90° deduction: %1 mm. Subtract this value from the sum of outside leg dimensions. The modeled radius may change; other angles are not calibrated.").arg(selected_->deduction90_mm,0,'g',9)
            : tr("V: %1 mm; Ri: %2 mm; outer radius: %3 mm; K: %4")
            .arg(selected_->opening_mm,0,'g',9).arg(selected_->inside_radius_mm,0,'g',9)
            .arg(selected_->inside_radius_mm+thickness_,0,'g',9).arg(selected_->k_factor,0,'g',9);
        try {document::validate_bending_assignment(selected_,thickness_,radius_,k_factor_,angle_);}
        catch(const std::exception& error){text+=QStringLiteral("\n")+tr(error.what());}
        if(!selected_->note.empty())text+=QStringLiteral("\n")+QString::fromStdString(selected_->note);
    } else if(choices_.empty())text=tr("No compatible tools. Manual values remain available.");
    if(preserve_radius_)text+=QStringLiteral("\n")+tr("Sheet from Body keeps the source radius. Tool selection changes the development rule and manufacturing note only.");
    description_->setText(text.trimmed());
}
document::BendingCatalogue read_bending_catalogue(const QString& directory) {
    QFile file(QDir(directory).filePath("bending-tools.json"));
    if(!file.exists())return {};
    if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot read the bending catalogue.");
    return document::parse_bending_catalogue(file.readAll().toStdString());
}
void write_bending_catalogue(const QString& directory,const document::BendingCatalogue& catalogue) {
    const auto bytes=QByteArray::fromStdString(document::serialize_bending_catalogue(catalogue));
    if(!QDir().mkpath(directory))throw std::runtime_error("Cannot create the bending catalogue directory.");
    QSaveFile file(QDir(directory).filePath("bending-tools.json"));
    if(!file.open(QIODevice::WriteOnly)||file.write(bytes)!=bytes.size()||!file.commit())
        throw std::runtime_error("Cannot save the bending catalogue.");
}
QString bending_group_name(const document::BendingMaterialGroup& group,const QString& language) {
    const auto found=group.labels.find(language.toStdString());
    return QString::fromStdString(found==group.labels.end()?group.name:found->second);
}
BendingToolsEditor::BendingToolsEditor(document::BendingCatalogue initial,QString language,
        std::function<void(const document::BendingCatalogue&)> commit,QWidget* parent)
    :PropertiesSubWindow(tr("Bending tables"),parent),pending_(std::move(initial)),
      language_(std::move(language)),commit_(std::move(commit)) {
    setObjectName("bendingToolsEditor");setProperty("expandBottomTable",true);set_initial_size({1100,650});
    auto* form=new QFormLayout;
    groups_=new QComboBox(this);groups_->setObjectName("bendingMaterialGroups");
    auto* group_row=new QHBoxLayout;group_row->addWidget(groups_,1);
    auto* remove_group=new QPushButton(tr("Remove group"),this);group_row->addWidget(remove_group);
    form->addRow(tr("Bending material group"),group_row);
    auto* new_group_row=new QHBoxLayout;group_name_=new QLineEdit(this);group_name_->setObjectName("bendingNewGroup");
    new_group_row->addWidget(group_name_,1);auto* add_group=new QPushButton(tr("Add group"),this);
    add_group->setObjectName("bendingAddGroup");new_group_row->addWidget(add_group);form->addRow(tr("New group"),new_group_row);
    auto* thickness_row=new QHBoxLayout;thicknesses_=new QComboBox(this);thicknesses_->setObjectName("bendingThicknesses");
    thickness_row->addWidget(thicknesses_,1);auto* remove_thickness=new QPushButton(tr("Remove thickness"),this);
    thickness_row->addWidget(remove_thickness);form->addRow(tr("Sheet thickness"),thickness_row);
    auto* new_thickness_row=new QHBoxLayout;
    new_thickness_=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);
    new_thickness_->setRange(.001,1000000);new_thickness_->setValue(1.5);new_thickness_->setObjectName("bendingNewThickness");
    new_thickness_row->addWidget(new_thickness_,1);auto* add_thickness=new QPushButton(tr("Add thickness"),this);
    add_thickness->setObjectName("bendingAddThickness");new_thickness_row->addWidget(add_thickness);
    form->addRow(tr("New thickness"),new_thickness_row);content_layout()->addLayout(form);
    auto* note=new QLabel(tr("Each row describes a material/thickness/tool combination. Starter presets are estimates to calibrate in your workshop. Ri is the inner radius; the outer radius is Ri + thickness. K is not a universal die property."),this);
    note->setWordWrap(true);content_layout()->addWidget(note);
    table_=new QTableWidget(0,13,this);table_->setObjectName("bendingToolsTable");
    table_->setHorizontalHeaderLabels({tr("Default"),tr("Die / tool"),tr("Manufacturer"),tr("V opening"),
        tr("Inner radius Ri"),tr("K factor"),tr("Minimum bend angle"),tr("Maximum bend angle"),tr("Punch"),tr("Note"),tr("ID"),
        tr("Development rule"),tr("90° deduction")});
    table_->setColumnHidden(10,true);table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table_->setColumnWidth(0,65);for(int i:{3,4,5,6,7})table_->setColumnWidth(i,110);
    for(int i=0;i<9;++i)table_->setColumnWidth(i,std::max(table_->columnWidth(i),
        table_->fontMetrics().horizontalAdvance(table_->horizontalHeaderItem(i)->text())+20));
    table_->horizontalHeader()->setSectionResizeMode(9,QHeaderView::Stretch);
    table_->setColumnWidth(11,165);table_->setColumnWidth(12,135);
    table_->horizontalHeader()->moveSection(table_->horizontalHeader()->visualIndex(11),5);
    table_->horizontalHeader()->moveSection(table_->horizontalHeader()->visualIndex(12),6);
    table_->setMinimumHeight(180);content_layout()->addWidget(table_,1);
    auto* actions=new QHBoxLayout;
    auto* add=new QPushButton(tr("Add tool"),this);add->setObjectName("bendingAddTool");actions->addWidget(add);
    auto* copy=new QPushButton(tr("Duplicate tool"),this);copy->setObjectName("bendingDuplicateTool");actions->addWidget(copy);
    auto* remove=new QPushButton(tr("Remove tool"),this);remove->setObjectName("bendingRemoveTool");actions->addWidget(remove);
    auto* presets=new QPushButton(tr("Add starter presets"),this);presets->setObjectName("bendingAddPresets");actions->addWidget(presets);
    presets->setToolTip(tr("Add estimated steel, stainless steel and aluminum tools. Existing records stay unchanged. Save with OK."));
    actions->addStretch(1);content_layout()->addLayout(actions);
    connect(groups_,&QComboBox::currentIndexChanged,this,[this]{refresh_thicknesses();});
    connect(thicknesses_,&QComboBox::currentIndexChanged,this,[this]{refresh_tools();});
    connect(add_group,&QPushButton::clicked,this,[this]{
        const auto name=group_name_->text().trimmed();if(name.isEmpty())return;
        document::BendingMaterialGroup g;g.id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();g.name=name.toStdString();
        const auto id=g.id;pending_.groups.push_back(std::move(g));group_name_->clear();refresh_groups(id);
    });
    connect(remove_group,&QPushButton::clicked,this,[this]{if(auto* g=group()){
        const auto id=g->id;std::erase_if(pending_.tools,[&](const auto& t){return t.group_id==id;});
        std::erase_if(pending_.groups,[&](const auto& value){return value.id==id;});refresh_groups();}});
    connect(add_thickness,&QPushButton::clicked,this,[this]{if(auto* g=group()){
        const double value=new_thickness_->value();if(std::ranges::find(g->thicknesses,value)==g->thicknesses.end())g->thicknesses.push_back(value);
        refresh_thicknesses(value);}});
    connect(remove_thickness,&QPushButton::clicked,this,[this]{if(auto* g=group();g&&thicknesses_->currentIndex()>=0){
        const double value=thicknesses_->currentData().toDouble();const auto id=g->id;
        std::erase(g->thicknesses,value);std::erase_if(pending_.tools,[&](const auto& t){return t.group_id==id&&t.thickness_mm==value;});refresh_thicknesses();}});
    connect(add,&QPushButton::clicked,this,[this]{add_tool(false);});
    connect(copy,&QPushButton::clicked,this,[this]{add_tool(true);});
    connect(remove,&QPushButton::clicked,this,[this]{if(table_->currentRow()<0)return;
        const auto id=table_->item(table_->currentRow(),10)->text().toStdString();
        std::erase_if(pending_.tools,[&](const auto& t){return t.id==id;});refresh_tools();});
    connect(presets,&QPushButton::clicked,this,[this]{
        try {
            QFile file(":/zima/bending-starter-presets.json");
            if(!file.open(QIODevice::ReadOnly))throw std::runtime_error("Cannot read the bending starter presets.");
            auto source=document::parse_bending_catalogue(file.readAll().toStdString());
            const auto note=tr("Starter estimate: V follows the Wilson Tool opening guideline. Ri = thickness and K are editable workshop defaults, not manufacturer calibration. Verify alloy, tooling and a test bend.");
            for(auto& tool:source.tools)tool.note=note.toStdString()+"\nhttps://wilsontool.com/en-us/resources/air-bending-force-chart";
            const auto selected=groups_->currentData().toString().toStdString();
            document::add_missing_bending_tools(pending_,source);refresh_groups(selected);
        }catch(const std::exception& error){show_submission_error(tr(error.what()));}
    });
    refresh_groups();
}
document::BendingMaterialGroup* BendingToolsEditor::group() {
    const auto id=groups_->currentData().toString().toStdString();
    const auto found=std::ranges::find(pending_.groups,id,&document::BendingMaterialGroup::id);
    return found==pending_.groups.end()?nullptr:&*found;
}
void BendingToolsEditor::refresh_groups(const std::string& selected) {
    const QSignalBlocker blocker(groups_);groups_->clear();
    for(const auto& g:pending_.groups)groups_->addItem(bending_group_name(g,language_),QString::fromStdString(g.id));
    if(!selected.empty())groups_->setCurrentIndex(groups_->findData(QString::fromStdString(selected)));
    refresh_thicknesses();
}
void BendingToolsEditor::refresh_thicknesses(double selected) {
    const QSignalBlocker blocker(thicknesses_);thicknesses_->clear();
    if(auto* g=group()) {std::ranges::sort(g->thicknesses);
        for(double t:g->thicknesses)thicknesses_->addItem(locale().toString(t,'g',8)+" mm",t);
        if(selected>0)thicknesses_->setCurrentIndex(thicknesses_->findData(selected));}
    refresh_tools();
}
void BendingToolsEditor::refresh_tools() {
    table_->setRowCount(0);const auto* g=group();if(!g||thicknesses_->currentIndex()<0)return;
    std::vector<std::string> ids;for(const auto& t:pending_.tools)
        if(t.group_id==g->id&&t.thickness_mm==thicknesses_->currentData().toDouble())ids.push_back(t.id);
    const auto get=[this](const auto& id)->document::BendingToolRecord&{
        return *std::ranges::find(pending_.tools,id,&document::BendingToolRecord::id);};
    std::ranges::sort(ids,[&](const auto& a,const auto& b){return std::tie(get(a).opening_mm,get(a).name)<std::tie(get(b).opening_mm,get(b).name);});
    for(const auto& id:ids) {
        const int row=table_->rowCount();table_->insertRow(row);table_->setRowHeight(row,34);
        auto& t=get(id);table_->setItem(row,10,new QTableWidgetItem(QString::fromStdString(id)));
        const auto select_on_focus=[&](QWidget* field){field->setProperty("bendingToolRowId",QString::fromStdString(id));field->installEventFilter(this);};
        auto* preferred=new QCheckBox(table_);preferred->setChecked(t.preferred);table_->setCellWidget(row,0,preferred);
        select_on_focus(preferred);
        connect(preferred,&QCheckBox::toggled,this,[this,id,get](bool checked){
            auto& current=get(id);current.preferred=checked;
            if(checked)for(auto& other:pending_.tools)if(other.id!=id&&other.group_id==current.group_id&&other.thickness_mm==current.thickness_mm)other.preferred=false;
            for(int r=0;r<table_->rowCount();++r){auto* box=qobject_cast<QCheckBox*>(table_->cellWidget(r,0));const QSignalBlocker b(box);box->setChecked(get(table_->item(r,10)->text().toStdString()).preferred);}
        });
        const auto text=[&](int column,std::string document::BendingToolRecord::*member){
            auto* edit=new QLineEdit(QString::fromStdString(t.*member),table_);table_->setCellWidget(row,column,edit);
            edit->setCursorPosition(0);edit->setToolTip(edit->text());
            select_on_focus(edit);
            connect(edit,&QLineEdit::textChanged,edit,&QLineEdit::setToolTip);
            connect(edit,&QLineEdit::textChanged,this,[id,get,member](const QString& value){get(id).*member=value.trimmed().toStdString();});};
        text(1,&document::BendingToolRecord::name);text(2,&document::BendingToolRecord::manufacturer);
        text(8,&document::BendingToolRecord::punch);text(9,&document::BendingToolRecord::note);
        const auto number=[&](int column,double document::BendingToolRecord::*member,double min,double max,ui::InputQuantity quantity){
            auto* spin=new ui::UnitDoubleSpinBox(quantity,table_);spin->set_display_decimals(column==5?6:3);
            spin->setRange(min,max);spin->setValue(t.*member);table_->setCellWidget(row,column,spin);
            select_on_focus(spin);
            connect(spin,&QDoubleSpinBox::valueChanged,this,[id,get,member](double value){get(id).*member=value;});};
        number(3,&document::BendingToolRecord::opening_mm,0,1000000,ui::InputQuantity::Length);
        number(4,&document::BendingToolRecord::inside_radius_mm,0,1000000,ui::InputQuantity::Length);
        number(5,&document::BendingToolRecord::k_factor,0,1,ui::InputQuantity::Scalar);
        number(6,&document::BendingToolRecord::minimum_angle,0,180,ui::InputQuantity::Angle);
        number(7,&document::BendingToolRecord::maximum_angle,0,180,ui::InputQuantity::Angle);
        number(12,&document::BendingToolRecord::deduction90_mm,0,1000000,ui::InputQuantity::Length);
        auto* method=new QComboBox(table_);method->addItem(tr("K factor"));method->addItem(tr("90° deduction"));
        method->setCurrentIndex(t.allowance_method==document::BendAllowanceMethod::Deduction90?1:0);
        table_->setCellWidget(row,11,method);select_on_focus(method);
        const auto refresh=[this,row,get,id] {
            const bool direct=get(id).allowance_method==document::BendAllowanceMethod::Deduction90;
            table_->cellWidget(row,5)->setEnabled(!direct);table_->cellWidget(row,12)->setEnabled(direct);
            for(int column:{6,7})table_->cellWidget(row,column)->setEnabled(!direct);
        };
        connect(method,&QComboBox::currentIndexChanged,this,[this,row,get,id,refresh](int index){
            auto& current=get(id);current.allowance_method=index?document::BendAllowanceMethod::Deduction90:document::BendAllowanceMethod::KFactor;
            if(index) {
                current.minimum_angle=current.maximum_angle=90;
                for(int column:{6,7})qobject_cast<QDoubleSpinBox*>(table_->cellWidget(row,column))->setValue(90);
            }
            refresh();
        });refresh();
    }
}
void BendingToolsEditor::add_tool(bool copy) {
    const auto* g=group();if(!g||thicknesses_->currentIndex()<0)return;
    document::BendingToolRecord t;
    if(copy) {
        if(table_->currentRow()<0)return;
        const auto id=table_->item(table_->currentRow(),10)->text().toStdString();
        t=*std::ranges::find(pending_.tools,id,&document::BendingToolRecord::id);t.preferred=false;
    } else {
        t.group_id=g->id;t.group_name=g->name;t.thickness_mm=thicknesses_->currentData().toDouble();
        // Do not manufacture calibrated die data from a thickness ratio.
        // A new row remains invalid until the shop supplies its name and V.
        t.opening_mm=0;t.inside_radius_mm=t.thickness_mm;
        t.name.clear();t.minimum_angle=t.maximum_angle=90;
    }
    t.id=QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();const auto id=t.id;
    pending_.tools.push_back(std::move(t));refresh_tools();
    for(int row=0;row<table_->rowCount();++row)if(table_->item(row,10)->text().toStdString()==id){table_->selectRow(row);break;}
}
bool BendingToolsEditor::eventFilter(QObject* object,QEvent* event) {
    if(event->type()==QEvent::FocusIn) {
        const auto id=object->property("bendingToolRowId").toString();
        for(int row=0;table_&&!id.isEmpty()&&row<table_->rowCount();++row)
            if(const auto* item=table_->item(row,10);item&&item->text()==id){
                if(table_->currentRow()!=row)table_->selectRow(row);
                break;
            }
    }
    return PropertiesSubWindow::eventFilter(object,event);
}
bool BendingToolsEditor::submit(){document::validate_bending_catalogue(pending_);commit_(pending_);return true;}
}
