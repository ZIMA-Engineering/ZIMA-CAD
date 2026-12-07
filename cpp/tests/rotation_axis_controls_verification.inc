#include "feature_axis_input.hpp"
#include "profile_detach_dialog.hpp"

static void verify_rotation_axis_controls(QApplication& application,QWidget& parent) {
    using namespace zima;
    const auto check=[](bool ok,const char* text){if(!ok)throw std::runtime_error(text);};
    auto feature=document::PartDocument::create_feature_container("axis-control-profile");
    feature.feature.sides[0].operation=feature.feature.sides[1].operation=document::FeatureSideOperation::Revolution;
    feature.feature.sides[0].angle_degrees=feature.feature.sides[1].angle_degrees=90;
    app::PrimitivePropertiesDialog dialog(feature,true,true,[](auto){},&parent);dialog.show();application.processEvents();
    auto* first=dialog.rotation_axis_input(0);auto* second=dialog.rotation_axis_input(1);
    check(first&&second&&first->isVisible()&&second->isVisible(),"Revolution sides lack their shared Axis fields");
    unsigned picks{},inspections{};first->on_pick([&]{++picks;});dialog.set_reference_highlights_changed_callback([&]{++inspections;});
    document::FeatureRotationAxis axis{{"","support","axis"},{1,2,3},{0,0,1},true};
    first->assign(axis,QStringLiteral("Authored axis"));
    first->table()->cellWidget(0,3)->findChild<QToolButton*>()->click();
    second->begin_entry(false);const auto before=dialog.pending_value();
    check(first->inspected()&&!first->active()&&second->active(),"Axis inspection unexpectedly armed input");
    check(dialog.highlighted_reference_entries().size()==1&&dialog.highlighted_reference_entries().front()==axis.reference,"Axis inspection lost exact reference identity");
    const auto palette=application.palette();const auto root=std::filesystem::path(__FILE__).parent_path().parent_path().parent_path()/"config/localization";
    for(const auto* language:{"cs","en","de","fr","ru"}) {
        QFile file(QString::fromStdString((root/(std::string(language)+".qt.json")).generic_string()));
        check(file.open(QIODevice::ReadOnly),"Cannot read axis translation catalog");
        app::ApplicationSettings settings;settings.language=language;const auto messages=QJsonDocument::fromJson(file.readAll()).object();
        for(auto it=messages.begin();it!=messages.end();++it)settings.qt_translations[it.key()]=it.value().toString();
        app::apply_application_translations(application,settings);application.processEvents();
        for(const auto* theme:{"light","dark"}) {
            settings.theme=theme;app::apply_application_appearance(application,settings);application.processEvents();
            check(second->table()->item(0,2)->text()==QObject::tr("Osa ze skici"),"Empty axis text did not translate");
            check(first->table()->item(0,2)->text()==QStringLiteral("Authored axis"),"Language change translated a source label");
            check(first->table()->cellWidget(0,1)->findChild<QPushButton*>()->toolTip()==QObject::tr("Zrušit referenci a použít osu ze skici"),"Axis clear tooltip did not translate");
            check(second->active()&&first->inspected()&&dialog.pending_value().feature==before.feature,"Language/theme changed axis state or its native definition");
            const auto top=first->mapTo(&dialog,QPoint{}).y();dialog.resize(dialog.width()+20,dialog.height()+20);application.processEvents();
            check(first->mapTo(&dialog,QPoint{}).y()==top,"Resize stretched space above Axis");
            for(auto* input:{first,second}) {
                check(input->table()->columnWidth(0)==24&&input->table()->columnWidth(1)==28&&input->table()->columnWidth(3)==32,"Axis indicators stretched");
                check(input->table()->rowCount()==1,"Optional Axis grew structural rows");
            }
            auto* confirmation=new app::ProfileDetachDialog(&parent);confirmation->show();application.processEvents();
            bool translated=false;for(auto* label:confirmation->findChildren<QLabel*>())
                translated|=label->text()==QObject::tr("Take an independent copy of the source Sketch and edit it?");
            check(translated,"Independent-copy confirmation did not translate");
            check(confirmation->windowFlags().testFlag(Qt::SubWindow),"Independent-copy confirmation escaped the internal window contract");
            confirmation->buttons()->button(QDialogButtonBox::Cancel)->click();application.processEvents();
        }
    }
    auto missing=axis;missing.available=false;const auto inspected_before_loss=inspections;
    first->update_resolved(missing);application.processEvents();
    check(!first->inspected()&&dialog.highlighted_reference_entries().empty()&&inspections==inspected_before_loss+1,
        "Missing axis cleared its eye without removing the View inspection");
    check(first->value()->point==axis.point&&first->value()->direction==axis.direction,"Axis loss discarded its last valid frame");
    first->update_resolved(axis);application.processEvents();
    check(!first->inspected()&&dialog.highlighted_reference_entries().empty(),"Axis repair unexpectedly enabled inspection");
    first->table()->cellWidget(0,1)->findChild<QPushButton*>()->click();application.processEvents();
    check(picks==1&&!first->value()&&first->active()&&!first->inspected()&&dialog.highlighted_reference_entries().empty(),"Axis clear did not remove only its reference and rearm input");
    check(first->table()->rowCount()==1,"Axis clear deleted its structural row");
    first->assign(axis);const auto stored=dialog.pending_value().feature;
    auto* mode=dialog.findChild<QComboBox*>("featureSideMode0");mode->setCurrentIndex(1);application.processEvents();
    check(!first->isVisible()&&dialog.pending_value().feature.sides[0].rotation_axis==stored.sides[0].rotation_axis,"Type switch deleted the retained axis");
    mode->setCurrentIndex(2);application.processEvents();check(first->isVisible(),"Returning to Revolution lost the Axis row");
    dialog.buttons()->button(QDialogButtonBox::Cancel)->click();application.setPalette(palette);
    std::cout<<"Axis controls and independent-copy prompt: five languages, two themes, resizing, replacement/clear/inspection and mode retention passed\n";
}
