#pragma once
#include "resource_icon.hpp"
#include <zima/document/groove_catalog.hpp>
#include <zima/ui/unit_spin_box.hpp>
#include <QComboBox>
#include <QCheckBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <functional>
#include <array>
#include <stdexcept>

namespace zima::app {
// Position references belong exclusively to the ordinary placement section.
// This panel edits only the groove's section and manufacturing dimensions.
class MechGrooveParameterPanel final:public QWidget {
public:
    std::function<void()> changed;
    std::function<void()> layout_changed;
    explicit MechGrooveParameterPanel(document::MechGrooveParameters value,QWidget* parent)
        :QWidget(parent),pending_(std::move(value)) {
        setObjectName("mechGrooveParameters");
        form_=new QFormLayout(this);form_->setContentsMargins(0,0,0,0);
        side_=new QLabel(this);add(QT_TR_NOOP("Support"),side_);
        profile_=new QComboBox(this);profile_->setObjectName("mechGrooveProfile");
        profile_->addItem(resource_foreground_icon("sketch-rectangle"),tr("Rectangular groove"));
        profile_->addItem(resource_foreground_icon("sketch-circle"),tr("Circular groove"));
        profile_->addItem(resource_foreground_icon("groove"),tr("Undercut D"));
        profile_->addItem(resource_foreground_icon("groove"),tr("Undercut F"));
        profile_->addItem(resource_foreground_icon("groove"),tr("Undercut G"));
        if(straight())profile_->addItem(tr("Straight undercut E"));
        profile_->setCurrentIndex(static_cast<int>(pending_.profile));add(QT_TR_NOOP("Groove profile"),profile_);
        form_->setRowVisible(profile_,!straight());
        sizes_=new QComboBox(this);sizes_->setObjectName("mechReliefSize");
        add(QT_TR_NOOP("Profile size"),sizes_);
        connect(sizes_,&QComboBox::currentIndexChanged,this,[this](int i){
            if(i<=0)return;
            pending_.set_relief(pending_.profile,document::relief_sizes(pending_.profile).at(i-1));
            refresh();notify();
        });
        catalogue_=new QComboBox(this);catalogue_->setObjectName("mechGrooveCatalogue");
        add(QT_TR_NOOP("Standard / series"),catalogue_);
        size_=new QLabel(this);size_->setObjectName("mechGrooveSize");add(QT_TR_NOOP("Nominal size"),size_);
        width_=number(QT_TR_NOOP("Width"),"mechGrooveWidth",pending_.width,[this](double n){
            pending_.width=n;
            if(straight())pending_.radius=n*.5;
            if(!pending_.catalogue.empty())try {
                const auto& r=document::groove_size(pending_.catalogue,pending_.support_diameter);
                pending_.width_position=r.width_max>r.width_min?(n-r.width_min)/(r.width_max-r.width_min):0.;
            }catch(const std::exception&){}
        });
        range_=new QLabel(this);add(QT_TR_NOOP("Width range"),range_);
        depth_=number(QT_TR_NOOP("Depth"),"mechGrooveDepth",pending_.depth,[this](double n){pending_.depth=n;});
        radius_=number(QT_TR_NOOP("Profile radius"),"mechGrooveRadius",pending_.radius,[this](double n){pending_.radius=n;});
        shoulder_=number(QT_TR_NOOP("Shoulder recess h₁"),"mechReliefShoulder",pending_.shoulder,[this](double n){pending_.shoulder=n;});
        length_=number(QT_TR_NOOP("Cut length"),"mechReliefLength",pending_.length,[this](double n){pending_.length=n;});
        reverse_=new QCheckBox(this);reverse_->setObjectName("mechReliefReverse");
        reverse_->setChecked(pending_.reverse);add(QT_TR_NOOP("Reverse direction"),reverse_);
        connect(reverse_,&QCheckBox::toggled,this,[this](bool on){pending_.reverse=on;notify();});
        side_->setWordWrap(true);
        error_=new QLabel(this);error_->setWordWrap(true);error_->setObjectName("mechGrooveDraftError");form_->addRow(error_);
        connect(profile_,&QComboBox::currentIndexChanged,this,[this](int n){
            if(straight()||n<0)return;
            pending_.profile=static_cast<document::GrooveProfile>(n);pending_.catalogue.clear();pending_.row.clear();
            pending_.reverse=false;
            {const QSignalBlocker guard(reverse_);reverse_->setChecked(false);}
            if(document::is_relief(pending_.profile))
                pending_.set_relief(pending_.profile,document::relief_sizes(pending_.profile).front());
            else {pending_.shoulder=.2;pending_.length=50;}
            refresh();notify();
        });
        connect(catalogue_,&QComboBox::currentIndexChanged,this,[this](int){
            pending_.catalogue=catalogue_->currentData().toString().toStdString();pending_.row.clear();pending_.width_position=0;
            refresh();notify();
        });
        refresh();ready_=true;
    }
    const document::MechGrooveParameters& parameters()const{return pending_;}
    void update_derived(const document::MechGrooveParameters& p){pending_=p;error_key_.clear();refresh();}
    void set_draft_error(const char* key){error_key_=key;refresh();}
protected:
    void changeEvent(QEvent* event)override {
        QWidget::changeEvent(event);if(event->type()!=QEvent::LanguageChange)return;
        for(const auto& [widget,key]:labels_)static_cast<QLabel*>(form_->labelForField(widget))->setText(tr(key));
        profile_->setItemText(0,tr("Rectangular groove"));profile_->setItemText(1,tr("Circular groove"));
        profile_->setItemText(2,tr("Undercut D"));profile_->setItemText(3,tr("Undercut F"));
        profile_->setItemText(4,tr("Undercut G"));if(straight())profile_->setItemText(5,tr("Straight undercut E"));refresh();
    }
private:
    void add(const char* key,QWidget* widget){form_->addRow(tr(key),widget);labels_.emplace_back(widget,key);}
    ui::UnitDoubleSpinBox* number(const char* key,const char* name,double value,std::function<void(double)> write) {
        auto* field=new ui::UnitDoubleSpinBox(ui::InputQuantity::Length,this);field->setObjectName(name);
        field->setRange(1e-5,1e6);field->set_display_decimals(ui::numeric_decimal_places(this));field->setValue(value);add(key,field);
        connect(field,&QDoubleSpinBox::valueChanged,this,[this,write=std::move(write)](double n){write(n);notify();});return field;
    }
    void notify(){if(ready_&&changed)changed();}
    bool straight()const{return pending_.profile==document::GrooveProfile::ReliefE;}
    void refresh() {
        const bool circular=pending_.profile==document::GrooveProfile::Circular,custom=pending_.catalogue.empty();
        const bool relief=document::is_relief(pending_.profile);
        form_->setRowVisible(sizes_,relief);form_->setRowVisible(catalogue_,!relief);
        form_->setRowVisible(shoulder_,pending_.profile==document::GrooveProfile::ReliefF);
        form_->setRowVisible(length_,straight());
        form_->setRowVisible(reverse_,relief&&pending_.profile!=document::GrooveProfile::ReliefD);
        static_cast<QLabel*>(form_->labelForField(width_))->setText(straight()?tr("Cutter width s"):tr("Width"));
        static_cast<QLabel*>(form_->labelForField(depth_))->setText(straight()?tr("Feed a"):tr("Depth"));
        if(relief) {
            const QSignalBlocker guard(sizes_);sizes_->clear();sizes_->addItem(tr("Custom"));
            int selected=0;
            for(const auto& row:document::relief_sizes(pending_.profile)) {
                sizes_->addItem(QString::fromStdString(document::relief_designation(pending_.profile,row)));
                if(row.width==pending_.width&&row.depth==pending_.depth&&row.radius==pending_.radius&&
                    (pending_.profile!=document::GrooveProfile::ReliefF||pending_.shoulder==row.shoulder))
                    selected=sizes_->count()-1;
            }
            sizes_->setCurrentIndex(selected);
        }
        side_->setText(straight()?tr("Select both 55° dovetail flanks, then a start plane"):pending_.support_diameter>0?
            tr("%1 · Ø %2 mm").arg(pending_.internal?tr("Internal groove"):tr("External groove"),
                locale().toString(pending_.support_diameter,'g',12)):tr("Select a cylindrical material face"));
        {
            const QSignalBlocker guard(catalogue_);catalogue_->clear();catalogue_->addItem(tr("Custom"),QString{});
            for(const auto& c:document::groove_catalogues())if(pending_.support_diameter>0&&
                    c.profile==pending_.profile&&c.internal==pending_.internal)
                catalogue_->addItem(QString::fromStdString(c.standard)+QStringLiteral(" · SEEGER"),QString::fromStdString(c.id));
            // An unresolved authored selection remains visible for repair, but
            // is never offered as a selectable option for the other material side.
            QString authored=QString::fromStdString(pending_.catalogue);
            for(const auto& c:document::groove_catalogues())if(c.id==pending_.catalogue)
                authored=QString::fromStdString(c.standard)+QStringLiteral(" · SEEGER");
            catalogue_->setPlaceholderText(authored);
            catalogue_->setCurrentIndex(catalogue_->findData(QString::fromStdString(pending_.catalogue)));
        }
        for(const auto& [field,value]:std::array<std::pair<ui::UnitDoubleSpinBox*,double>,5>{{{width_,pending_.width},{depth_,pending_.depth},{radius_,pending_.radius},
                {shoulder_,pending_.shoulder},{length_,pending_.length}}}) {
            const QSignalBlocker guard(field);field->setRange(1e-5,1e6);field->setValue(value);
        }
        width_->setEnabled(!circular);depth_->setEnabled(custom);radius_->setEnabled(custom&&!straight());
        form_->setRowVisible(radius_,circular||relief);form_->setRowVisible(range_,!custom&&!circular);
        size_->setText(pending_.row.empty()?QStringLiteral("—"):QString::fromStdString(pending_.row));
        form_->setRowVisible(size_,!custom);
        if(!custom&&!circular)try {
            const auto& r=document::groove_size(pending_.catalogue,pending_.support_diameter);
            const QSignalBlocker guard(width_);width_->setRange(r.width_min,r.width_max);width_->setValue(pending_.width);
            range_->setText(tr("%1–%2 mm (H13)").arg(locale().toString(r.width_min,'g',12),locale().toString(r.width_max,'g',12)));
        }catch(const std::exception&){range_->setText(QStringLiteral("—"));}
        error_->setText(error_key_.empty()?QString{}:tr(error_key_.c_str()));error_->setVisible(!error_key_.empty());
        if(layout_changed)layout_changed();
    }
    document::MechGrooveParameters pending_;
    QComboBox* sizes_{};
    QCheckBox* reverse_{};
    ui::UnitDoubleSpinBox *shoulder_{},*length_{};
    std::string error_key_;bool ready_{};
    QFormLayout* form_{};QComboBox *profile_{},*catalogue_{};QLabel *side_{},*size_{},*range_{},*error_{};
    ui::UnitDoubleSpinBox *width_{},*depth_{},*radius_{};
    std::vector<std::pair<QWidget*,const char*>> labels_;
};
}
