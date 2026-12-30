#include <zima/ui/operation_activity.hpp>
#include <zima/ui/operation_elapsed.hpp>
#include <zima/ui/background_task.hpp>
#include <zima/ui/properties_subwindow.hpp>
#include <zima/workspace/model_calculation.hpp>
#include "../app/feature_exact_preview.hpp"
#include "../app/cad_rain.hpp"
#include <QApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEventLoop>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QImage>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <chrono>
#include <cmath>
#include <future>
#include <iostream>
#include <thread>

using namespace zima;
namespace {
void check(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void wait(int milliseconds) { QEventLoop loop; QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit); loop.exec(); }
class PaintCounter final : public QObject {
public:
    unsigned paints{};
    bool eventFilter(QObject*,QEvent* event) override {if(event->type()==QEvent::Paint)++paints;return false;}
};
class TestProperties final : public ui::PropertiesSubWindow {
public:
    explicit TestProperties(QWidget* parent) : PropertiesSubWindow("Activity test", parent) {
        set_initial_size({620,600});
        content_layout()->addWidget(new QLabel("Private calculation candidate",this));
        numeric=new QDoubleSpinBox(this);numeric->setValue(12.5);content_layout()->addWidget(numeric);
    }
    std::function<bool()> work;
    QDoubleSpinBox* numeric{};
private:
    bool submit() override { return work(); }
};
class NavigationView final : public QWidget {
public:
    using QWidget::QWidget;
    int left_presses{}, right_presses{}, middle_presses{}, middle_moves{},
        middle_releases{}, middle_double_clicks{}, wheel_events{};
protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) ++left_presses;
        if (event->button() == Qt::RightButton) ++right_presses;
        if (event->button() == Qt::MiddleButton) ++middle_presses;
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (event->buttons().testFlag(Qt::MiddleButton)) ++middle_moves;
    }
    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton) ++middle_releases;
    }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton) ++middle_double_clicks;
    }
    void wheelEvent(QWheelEvent*) override { ++wheel_events; }
};
void verify_exact_preview_lifecycle(const document::PartDocument& part,const std::string& feature_id) {
    const auto operations=part.kernel_operations();
    const auto found=std::ranges::find(operations,feature_id,&kernel::HistoryOperation::owner_id);
    check(found!=operations.end(),"Preview lifecycle fixture operation is missing");
    kernel::FeatureGroupRequest group;group.children.push_back(std::get<kernel::ExtrusionRequest>(found->primitive));
    app::FeatureExactPreview::Job job;job.operation={feature_id,group};job.source_generation="initial";
    std::string generation="initial";QWidget owner;app::FeatureExactPreview::Wire wire;unsigned publications=0;
    auto* preview=new app::FeatureExactPreview(&owner,[&](auto value){wire=std::move(value);++publications;},[](auto){},[&]{return generation;});
    const auto settled=[&] {
        for(unsigned i=0;i<500&&owner.property("featureExactPreviewState").toString()=="pending";++i)wait(10);
        check(owner.property("featureExactPreviewState").toString()!="pending","Exact preview worker did not finish");
    };
    const auto same_wire=[](const auto& first,const auto& second) {
        return std::ranges::equal(first,second,[](const auto& a,const auto& b){return a.points==b.points&&a.reference==b.reference;});
    };
    preview->request(job,{},false);wait(200);
    check(owner.property("featureExactPreviewCalculations").toInt()==0&&owner.property("featureExactPreviewState")=="unavailable",
        "Opening without a stored wire calculated geometry");
    kernel::OcctKernel engine;const auto stored=engine.calculate_feature_preview(job.operation,{});
    preview->clear();preview->request(job,stored,false);wait(200);
    check(same_wire(wire,stored)&&owner.property("featureExactPreviewCalculations").toInt()==0,"Opening did not reuse its stored exact wire");
    auto changed=job;
    for(double height:{11.,14.,12.}) {
        std::get<kernel::ExtrusionRequest>(std::get<kernel::FeatureGroupRequest>(changed.operation.primitive).children.front()).direction.z=height;
        preview->request(changed);
    }
    settled();
    check(owner.property("featureExactPreviewState")=="ready"&&owner.property("featureExactPreviewCalculations").toInt()==1,
        "Rapid exact-preview drafts were not combined");
    check(same_wire(wire,engine.calculate_feature_preview(changed.operation,{})),"The published exact wire is stale");
    preview->request(changed);wait(200);
    check(owner.property("featureExactPreviewCalculations").toInt()==1,"An unchanged exact draft calculated again");
    std::get<kernel::ExtrusionRequest>(std::get<kernel::FeatureGroupRequest>(changed.operation.primitive).children.front()).direction.z=15.;
    preview->request(changed);generation="changed";settled();
    check(owner.property("featureExactPreviewState")=="failed"&&wire.empty(),"A stale source generation published geometry");
    changed.source_generation=generation;preview->request(changed);
    std::this_thread::sleep_for(std::chrono::milliseconds(170));QCoreApplication::processEvents();
    delete preview;const auto before=publications;wait(300);
    check(publications==before,"A closed command published a worker result");
    std::cout<<"Exact preview lifecycle: stored/missing opening without calculation, debounce, same-input reuse, source invalidation and command destruction passed\n";
}
}
int main(int argc, char** argv) {
    QApplication app(argc,argv);
    try {
        QWidget window;window.setAttribute(Qt::WA_DontShowOnScreen); window.resize(1200,900);
        NavigationView view(&window); view.setGeometry(280,0,920,840);
        view.setStyleSheet("background:#151e28;");
        QLineEdit input(&window); input.setText("unchanged");
        ui::OperationActivity activity(&window,&view);
        window.show(); app.processEvents();
        {
            QApplication::setActiveWindow(&window);
            zima::app::CadRain rain(&window,&activity,[&] { return &view; },100);
            wait(140);
            check(!rain.isVisible(),"Disabled digital rain appeared");
            rain.configure(true,std::chrono::milliseconds(120));
            wait(30);
            rain.configure(true,std::chrono::milliseconds(500));
            wait(160);
            check(!rain.isVisible(),"Changing the idle period left the previous timeout armed");
            rain.configure(true,std::chrono::milliseconds(120));
            wait(170);
            check(rain.isVisible()&&rain.geometry()==view.geometry(),"Idle rain missed the canvas");
            const auto still=rain.grab().toImage();
            wait(190);
            check(still!=rain.grab().toImage(),"Digital rain was static");
            QPushButton target(&view);
            bool triggered=false;
            QObject::connect(&target,&QPushButton::clicked,[&]{triggered=true;});
            target.show();
            const auto click=[&](QPushButton& button) {
                const auto point=button.rect().center();
                for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                    QMouseEvent event(type,point,button.mapToGlobal(point),Qt::LeftButton,
                        type==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
                    app.sendEvent(&button,&event);
                }
            };
            click(target);
            check(rain.isHidden()&&!triggered,"Wake click reached the model");
            click(target);
            check(triggered,"Wake blocked the next click");
            triggered=false;
            {
                ui::OperationActivity::Scope scope(&activity,"STEP",nullptr,ui::OperationActivity::Presentation::Immediate);
                rain.begin_import();
                wait(25);
                check(rain.isHidden(),"Short import flashed rain");
                wait(140);
                check(rain.isVisible()&&activity.overlay()->isVisible()&&
                    window.childAt(activity.overlay()->geometry().center())!=&rain,"Rain covered STEP progress");
                QPushButton cancel(&window);
                bool cancelled=false;
                QObject::connect(&cancel,&QPushButton::clicked,[&]{cancelled=true;});
                QTimer::singleShot(5,&cancel,[&]{click(target);click(cancel);});
                ui::run_background_task([] {std::this_thread::sleep_for(std::chrono::milliseconds(80));},nullptr,&cancel);
                check(cancelled&&!triggered,"Task did not isolate its cancel button");
                rain.end_import();
                check(rain.isHidden(),"Rain outlived STEP import");
            }
            rain.configure(false,std::chrono::milliseconds(120));
            wait(150);
            check(rain.isHidden(),"Disabling rain left an idle timeout");
        }
        {
            ui::OperationActivity::Scope fast(&activity,"Fast operation");
            app.processEvents(); check(!activity.overlay()->isVisible(),"Fast work flashes the overlay");
        }
        wait(280); check(!activity.active()&&!activity.overlay()->isVisible(),"Retired delayed timer showed activity");
        {
            check(activity.overlay()->property("operationBubble").toBool(),"Missing shared activity bubble");
            PaintCounter paints;activity.overlay()->installEventFilter(&paints);
            ui::OperationActivity::Scope immediate(&activity,"Closing document",nullptr,ui::OperationActivity::Presentation::Immediate);
            check(activity.overlay()->isVisible()&&paints.paints>0,"Synchronous work started before immediate activity was painted");
            if(const auto out=qEnvironmentVariable("ZIMA_VERIFY_BUBBLE_CAPTURE");!out.isEmpty())
                check(activity.overlay()->grab().save(out+"/activity.png"),"Cannot capture activity bubble");
            {
                ui::OperationActivity::Scope nested(&activity,"Restoring Assembly view");
                check(activity.overlay()->isVisible(),"Nested work hid immediate activity");
            }
            check(activity.overlay()->isVisible(),"Ending nested work hid the owning activity");
        }
        check(!activity.active()&&!activity.overlay()->isVisible(),"Immediate activity did not retire");
        {
            ui::OperationActivity::Scope fast(&activity,"Next fast operation");
            app.processEvents();check(!activity.overlay()->isVisible(),"Immediate presentation changed the ordinary delay");
        }
        int starts{},finishes{};
        std::unique_ptr<workspace::CalculationExecutionScope> execution;
        const auto owner_thread=std::this_thread::get_id();
        std::thread::id worker_thread;
        activity.started=[&] {
            ++starts;
            execution=std::make_unique<workspace::CalculationExecutionScope>([&](auto task) {
                ui::run_background_task([&,task=std::move(task)] {
                    worker_thread=std::this_thread::get_id();
                    std::this_thread::sleep_for(std::chrono::milliseconds(700));
                    task();
                }, &view);
            });
        };
        activity.finished=[&] {++finishes; execution.reset();};
        auto original=document::PartDocument::create_default();
        auto sketch=sketcher::Sketch::create_default();static_cast<void>(sketch.add_circle(0,0,2));
        auto feature=document::PartDocument::create_extrusion_container(sketch.id);
        feature.extrusion.height=10; sketch.owner_container_id=feature.id;
        original.insert_history_entry(document::PartHistoryKind::Feature,feature.id);
        original.history.push_back(feature);original.sketches.push_back(sketch);original.resolve_constructions();
        kernel::OcctKernel kernel;
        auto synchronous=original;
        const auto baseline=workspace::calculate_part_with_resolved_references(kernel,synchronous);
        check(!baseline.empty()&&baseline.back().calculation_errors.empty(),"Activity fixture calculation failed");
        verify_exact_preview_lifecycle(original,feature.id);
        const auto source=original.serialized();
        TestProperties properties(&window);properties.show();app.processEvents();
        auto candidate=original;std::vector<kernel::BodyResult> result;
        int angle_before=-1,angle_after=-1;bool centered{},footer{},blocked{},foreground{},navigation{};
        QTimer::singleShot(330,&window,[&] {
            const auto* overlay=activity.overlay();
            angle_before=overlay->property("activityAngle").toInt();
            centered=overlay->isVisible()&&
                (overlay->geometry().center()-QRect(view.mapTo(&window,QPoint{}),view.size()).center()).manhattanLength()<=2;
            auto* indicator=properties.findChild<QWidget*>("operationConfirmationActivity");
            footer=indicator&&indicator->isVisible()&&!properties.buttons()->isEnabled();
            QKeyEvent key(QEvent::KeyPress,Qt::Key_A,Qt::NoModifier,"a");app.sendEvent(&input,&key);
            const auto numeric_text=properties.numeric->text();
            QKeyEvent decimal(QEvent::KeyPress,Qt::Key_Comma,Qt::NoModifier,",");
            app.sendEvent(properties.numeric->findChild<QLineEdit*>(),&decimal);
            properties.buttons()->button(QDialogButtonBox::Ok)->click();
            window.close();blocked=input.text()=="unchanged"&&window.isVisible()&&properties.numeric->text()==numeric_text;
            const QPointF start(100,100), moved(120,115);
            QMouseEvent short_press(QEvent::MouseButtonPress,start,start,
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QMouseEvent short_release(QEvent::MouseButtonRelease,start,start,
                Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
            app.sendEvent(&view,&short_press);app.sendEvent(&view,&short_release);
            QMouseEvent drag_press(QEvent::MouseButtonPress,start,start,
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            QMouseEvent drag_move(QEvent::MouseMove,moved,moved,
                Qt::NoButton,Qt::MiddleButton,Qt::NoModifier);
            QMouseEvent drag_release(QEvent::MouseButtonRelease,moved,moved,
                Qt::MiddleButton,Qt::NoButton,Qt::NoModifier);
            app.sendEvent(&view,&drag_press);app.sendEvent(&view,&drag_move);app.sendEvent(&view,&drag_release);
            QWheelEvent wheel(start,start,QPoint{},QPoint(0,120),Qt::NoButton,
                Qt::NoModifier,Qt::NoScrollPhase,false);
            app.sendEvent(&view,&wheel);
            QMouseEvent left_press(QEvent::MouseButtonPress,start,start,
                Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QMouseEvent right_press(QEvent::MouseButtonPress,start,start,
                Qt::RightButton,Qt::RightButton,Qt::NoModifier);
            QMouseEvent middle_double(QEvent::MouseButtonDblClick,start,start,
                Qt::MiddleButton,Qt::MiddleButton,Qt::NoModifier);
            app.sendEvent(&view,&left_press);app.sendEvent(&view,&right_press);
            app.sendEvent(&view,&middle_double);
            navigation=view.middle_presses==2&&view.middle_moves==1&&
                view.middle_releases==1&&view.wheel_events==1&&
                view.left_presses==0&&view.right_presses==0&&
                view.middle_double_clicks==0;
            const auto frame=window.grab();
            const auto probe=QPoint(overlay->x()+9,overlay->geometry().center().y());
            foreground=frame.toImage().pixelColor(QPoint(qRound(probe.x()*frame.devicePixelRatio()),
                qRound(probe.y()*frame.devicePixelRatio())))==QColor("#243448");
            frame.save("build/form-diagnostic/operation-activity-ui.png");
        });
        QTimer::singleShot(510,&window,[&] { angle_after=activity.overlay()->property("activityAngle").toInt(); });
        properties.work=[&] {
            result=workspace::calculate_part_with_resolved_references(kernel,candidate);
            return true;
        };
        properties.buttons()->button(QDialogButtonBox::Ok)->click();
        check(centered&&foreground,"Activity panel is not visible over Properties at the View center");
        check(footer&&blocked,"Busy confirmation or conflicting-input protection failed");
        check(navigation,"Busy calculation did not isolate View navigation from command input");
        check(angle_before>=0&&angle_before!=angle_after,"Activity animation froze during a real kernel calculation");
        check(worker_thread!=owner_thread&&std::this_thread::get_id()==owner_thread,"Calculation or result ownership thread is incorrect");
        check(!activity.active()&&!activity.overlay()->isVisible()&&!properties.isVisible(),"Successful confirmation left activity visible");
        check(original.serialized()==source&&candidate.serialized()==synchronous.serialized(),"Worker changed its source or calculation behavior");
        check(result.back().source_fingerprint==baseline.back().source_fingerprint&&
              std::abs(result.back().volume-baseline.back().volume)<1e-9,"Worker result differs from synchronous geometry");
        check(starts==1&&finishes==1,"Calculation scope lifecycle was not paired");
        // Exception cleanup and nested phase retirement must be reliable.
        properties.show();properties.work=[&] {
            workspace::CalculationExecutionScope failure([](auto) {throw std::runtime_error("expected activity failure");});
            static_cast<void>(workspace::calculate_part(kernel,original));return true;
        };
        properties.buttons()->button(QDialogButtonBox::Ok)->click();
        check(!activity.active()&&!activity.overlay()->isVisible()&&properties.isVisible()&&properties.buttons()->isEnabled(),"Failed calculation stranded activity or confirmation");
        check(properties.findChild<QLabel*>("propertiesSubmitError")->isVisible(),"Calculation exception was not shown");
        properties.reject();
        const auto outer=activity.begin("Outer operation");wait(270);
        const auto elapsed=[&]{return ui::operation_elapsed_milliseconds(activity);};
        const auto initial_elapsed=elapsed();
        const auto inner=activity.begin("Inner phase");
        check(elapsed()>=initial_elapsed,"Nested phase reset elapsed time");
        check(activity.overlay()->findChild<QLabel*>()->text()==QObject::tr("%1 s").arg(elapsed()/1000),"Nested work replaced the seconds-only display");
        wait(1100);
        check(activity.overlay()->property("elapsedSeconds").toLongLong()>=1&&
            activity.overlay()->findChild<QLabel*>()->text()==QObject::tr("%1 s").arg(elapsed()/1000),
            "Elapsed seconds did not advance while waiting");
        check(activity.update_message(inner,"Next phase")&&elapsed()>=initial_elapsed,
            "Progress message change reset elapsed time");
        activity.end(inner);
        check(activity.active()&&activity.overlay()->findChild<QLabel*>()->text()==QObject::tr("%1 s").arg(elapsed()/1000),"Nested completion retired its parent");
        view.resize(700,700);app.processEvents();
        check((activity.overlay()->geometry().center()-QRect(view.mapTo(&window,QPoint{}),view.size()).center()).manhattanLength()<=2,"Activity did not follow View resize");
        static_cast<void>(activity.begin("Unfinished child"));activity.end(outer);
        check(!activity.active()&&!activity.overlay()->isVisible()&&starts==finishes,"Outer exit left a nested activity or executor active");
        check(elapsed()==-1,"Finished operation retained an active clock");
        const auto next=activity.begin("New operation");
        check(elapsed()<100,"New operation did not reset its clock");activity.end(next);
        check(ui::operation_elapsed_text("Load 50%",61000)=="Load 50% — 61 s",
            "Elapsed duration wrapped minutes or modified percentage text");
        std::cout<<"Operation activity: delayed center overlay, foreground, OK indicator, live worker animation, private geometry, navigation-only input gate, exceptions and nested retirement passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
