#include <zima/ui/decimal_spin_box.hpp>
#include <zima/interchange/external_step.hpp>
#include "import_options_dialog.hpp"
#include <QDoubleSpinBox>
#include <QCheckBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace zima::app {
ImportOptionsDialog::ImportOptionsDialog(const QString& path,double default_deflection,QWidget* parent,bool assembly_context,bool offer_history)
    : PropertiesSubWindow(tr("Nastavení importu"),parent) {
    if (!std::isfinite(default_deflection) || default_deflection<=0)
        throw std::invalid_argument("Invalid default import mesh deflection");
    setAttribute(Qt::WA_DeleteOnClose,true);
    setMinimumWidth(460);
    const QFileInfo file(path);
    auto* form=new QFormLayout;
    const auto row=[&](const QString& title,const QString& value,const char* name) {
        auto* label=new QLabel(this);label->setTextFormat(Qt::PlainText);
        label->setText(value);label->setWordWrap(true);label->setObjectName(name);
        form->addRow(title,label);return label;
    };
    row(tr("Soubor"),file.fileName(),"importFileName")->setToolTip(file.absoluteFilePath());
    row(tr("Velikost"),QLocale().formattedDataSize(file.size())+tr(" (%1 B)").arg(QLocale().toString(file.size())),"importFileSize");
    const auto suffix=file.suffix().toLower();
    const auto via=interchange::external_step::application(suffix);
    const bool step=!via.isEmpty() || suffix=="stp" || suffix=="step";
    static const QRegularExpression neutral(QStringLiteral(R"(\.neu(?:\.\d+)?$)"),QRegularExpression::CaseInsensitiveOption);
    row(tr("Formát"),!via.isEmpty()?via+QStringLiteral(" → STEP"):step?QStringLiteral("STEP"):
        (suffix=="sldprt" || suffix=="sldasm")?QStringLiteral("SolidWorks → OpenSWX"):
        suffix=="fcstd"?QStringLiteral("FreeCAD"):
        neutral.match(file.fileName()).hasMatch()?QStringLiteral("Pro/E NEU"):QStringLiteral("IGES"),"importFormat");
    if(step&&via.isEmpty()) {
        QFile input(path);
        if(input.open(QIODevice::ReadOnly)) {
            // Header only: no geometry transfer or unbounded pre-import scan.
            const auto header=QString::fromLatin1(input.read(65536));
            const QRegularExpression schema(QStringLiteral("FILE_SCHEMA\\s*\\(\\s*\\((.*?)\\)"),
                QRegularExpression::CaseInsensitiveOption|QRegularExpression::DotMatchesEverythingOption);
            const auto match=schema.match(header);
            if(match.hasMatch()) {
                auto value=match.captured(1).simplified();value.remove(QChar(39));
                row(tr("Schéma STEP"),value,"importSchema");
            }
        }
    }
    deflection_=new ui::DecimalDoubleSpinBox(this);deflection_->setObjectName("importMeshDeflection");
    deflection_->setDecimals(9);deflection_->setRange(1e-9,std::max(1e6,default_deflection));
    deflection_->setValue(step?std::max(1.0,default_deflection):default_deflection);
    deflection_->setSingleStep(0.05);deflection_->setSuffix(tr(" mm"));
    form->addRow(tr("Jemnost zobrazení — odchylka"),deflection_);
    content_layout()->addLayout(form);
    if(step&&suffix!="ifc") {
        invalid_step_geometry_=new QCheckBox(tr("Allow invalid STEP geometry"),this);
        invalid_step_geometry_->setObjectName("importAllowInvalidStepGeometry");
        invalid_step_geometry_->setChecked(false);
        invalid_step_geometry_->setToolTip(tr("Import readable shapes even when geometry validation fails. Invalid parts remain marked; physical properties are unavailable and some faces may not be displayed."));
        content_layout()->addWidget(invalid_step_geometry_);
    }
    if(offer_history) {
        history_=new QCheckBox(tr("Recover editable features and sketches"),this);
        history_->setObjectName("importRecoverHistory");
        history_->setChecked(true);
        history_->setToolTip(tr("If the reconstructed shape differs from the original, import the saved solid without history. Native features use the Part display precision."));
        connect(history_,&QCheckBox::toggled,deflection_,&QWidget::setDisabled);
        deflection_->setDisabled(true);
        content_layout()->addWidget(history_);
    }
    if(assembly_context) {
        direct_components_=new QCheckBox(tr("Vložit komponenty přímo do sestavy"),this);
        direct_components_->setObjectName("importDirectComponents");
        direct_components_->setChecked(false);
        direct_components_->setToolTip(tr("Přeskočí nadřazenou importovanou sestavu. Vnitřní hierarchie podsestav zůstane zachovaná."));
        content_layout()->addWidget(direct_components_);
    }
    auto* help=new QLabel(tr("Menší odchylka vytváří jemnější síť a více dat. Přesná geometrie zůstává zachovaná. Volba platí pro tento import."),this);
    help->setWordWrap(true);content_layout()->addWidget(help);
}
double ImportOptionsDialog::mesh_deflection() const { return deflection_->value(); }
bool ImportOptionsDialog::insert_components_directly() const { return direct_components_&&direct_components_->isChecked(); }
bool ImportOptionsDialog::allow_invalid_step_geometry() const { return invalid_step_geometry_&&invalid_step_geometry_->isChecked(); }
bool ImportOptionsDialog::recover_history() const { return history_&&history_->isChecked(); }
bool ImportOptionsDialog::submit() { return std::isfinite(mesh_deflection()) && mesh_deflection()>0; }
}
