#include "controller_input.hpp"
#include <QCoreApplication>
#include <QFile>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace zima::app::controller;
static void check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
static void check_axis_mapping() {
    const auto legacy=decode(R"({"schema":1,"profiles":{"hid:old/model":{"inverted":[true]},"navigo:COM2/model":{}}})");
    const auto hid=legacy.profile("hid:old",Context::Model);
    check(hid.sources==AxisSources{0,2,1,3,5,4}&&hid.inverted[0]&&
        legacy.profile("hid:new",Context::Sketch).sources==hid.sources,"Previous HID mapping changed");
    check(legacy.profile("navigo:COM2",Context::Model).sources==AxisSources{0,1,2,3,4,5},"Previous serial mapping changed");
    for(const auto& bad: {QJsonArray{0,1,2},QJsonArray{0,1,2,3,4,4},QJsonArray{0,1,2,3,4,6},
        QJsonArray{0,1,2,3,4,-2},QJsonArray{0,1,2,3,4,4.5},QJsonArray{0,1,2,3,4,"5"}})
        check(decode_sources(bad,hid.sources)==hid.sources,"Malformed mapping did not fall back to device defaults");

    Profile p;p.pan_speed=2;p.zoom_speed=3;p.rotation_speed=4;p.dead_zone=.2;
    p.inverted={true,false,true,false,true,false};
    int permutations=0;
    do {
        ++permutations;
        for(int source=0;source<6;++source) {
            MotionState state;Axes signal{};signal[source]=.6;
            state.update(signal,1u<<source,10);
            const auto motion=state.advance(p,.02,11);
            const Axes actual{motion.pan_x,motion.pan_y,motion.zoom,motion.rotation[0],motion.rotation[1],motion.rotation[2]};
            const Axes expected{-.02,.02,-.045,3.6,-3.6,3.6};
            for(int row=0;row<6;++row)
                check(std::abs(actual[row]-(p.sources[row]==source?expected[row]:0))<1e-12,
                    "Mapped axis, sensitivity, dead zone or reversal is wrong");
        }
    } while(std::next_permutation(p.sources.begin(),p.sources.end()));
    check(permutations==720,"Incomplete mapping coverage");

    p.sources={5,-1,0,1,2,-1};p.rotation=false;
    MotionState partial;
    partial.update({1,1,1,0,0,0},7,10);
    partial.update({0,0,0,1,1,1},56,200);
    const auto moved=partial.advance(p,.02,201);
    check(moved.pan_x<0&&moved.pan_y==0&&moved.zoom==0&&moved.rotation==std::array<double,3>{},
        "Routing lost physical timestamps, inactive axes or rotation lock");
    Preferences settings;settings.set_profile("hid:old",Context::Drawing,p);
    const auto saved=decode(encode(settings));
    check(saved==settings&&saved.profile("hid:old",Context::Model).sources==hid.sources&&
        saved.profile("hid:other",Context::Drawing).sources==hid.sources,"Mapping leaked between contexts or devices");
    std::cout<<"Axis mapping: 720 permutations, 4320 single-axis inputs, legacy profiles and partial reports passed\n";
}
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    try {
        check_axis_mapping();
        Preferences preferences;preferences.selected_device="hid:test";
        Profile profile;profile.pan_speed=2.3;profile.rotation_speed=.8;profile.zoom_speed=1.6;
        profile.inverted[4]=true;profile.buttons={{1,"fitViewAction"},{21,"standardTopAction"}};
        preferences.set_profile("hid:test",Context::Model,profile);
        preferences.set_profile("hid:test",Context::Sketch,preferences.profile("hid:test",Context::Sketch));
        check(decode(encode(preferences))==preferences,"Device/context preferences did not round-trip");
        check(!Preferences{}.profile("test",Context::Sketch).rotation&&!Preferences{}.profile("test",Context::Drawing).rotation,"Planar contexts rotate by default");
        auto malformed=decode(R"({"schema":1,"navigoRange":-5,"profiles":{"test/model":{"pan":-3,"deadZone":8,"buttons":{"-1":"bad","129":"bad","2":"fitViewAction"}}}})");
        check(malformed.navigo_range==100&&malformed.profile("test",Context::Model).pan_speed==1,"Invalid preferences not bounded");
        check(malformed.profile("test",Context::Model).buttons.size()==1,"Invalid button IDs accepted");

        NaviGoParser parser;std::vector<Axes> frames;
        const auto feed=[&](const QByteArray& bytes){parser.feed(bytes,[&](const Axes& frame){frames.push_back(frame);});};
        feed("0,0,50,");check(frames.empty(),"Partial serial frame accepted");
        feed("0,0,0\r\n0,0,0,0,0,0\nINFO: ready\n1,2,0,3,4,5\n");
        check(frames.size()==3&&frames[0][2]==50&&frames[1][2]==0&&frames[2][5]==5,"Serial chunks or zoom impulse lost");
        feed("nan,0,0,0,0,0\n0,0,inf,0,0,0\n0,0,0,0,0\n0,0,0,0,0,0,0\n");
        check(frames.size()==3,"Invalid serial motion accepted");
        feed(QByteArray(10000,'x')+"0,0,50,0,0,0\n0,0,-50,0,0,0\n");
        check(frames.size()==4&&frames.back()[2]==-50,"Oversized serial line poisoned framing");
        for(int split=0;split<18;++split) {
            NaviGoParser separate;int count=0;const QByteArray line="1,2,3,4,5,6\r\n";
            separate.feed(line.left(split),[&](const Axes&){++count;});
            separate.feed(line.mid(split),[&](const Axes&){++count;});check(count==1,"Serial split boundary failed");
        }
        Profile defaults;defaults.dead_zone=0;
        check(response(.03,.04)==0&&response(-.04,.04)==0&&std::abs(response(.52,.04)-.5)<1e-12,"Dead zone response is wrong");
        {
            MotionState reverse;Profile profile;profile.dead_zone=0;profile.inverted.fill(true);profile.rotation=false;
            reverse.update({1,1,1,1,1,1},0x3f,10);const auto motion=reverse.advance(profile,.02,10);
            check(motion.pan_x<0&&motion.pan_y<0&&motion.zoom<0&&motion.rotation==std::array<double,3>{},"Axis reversal or rotation lock failed");
        }
        const auto ports=SerialReader::ports();
        check(!ports.contains(QString{}),"Empty serial port name");
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_SERIAL_PORTS"))
            check(ports==qEnvironmentVariable("ZIMA_VERIFY_SERIAL_PORTS").split(',',Qt::SkipEmptyParts),"Windows serial port list differs from registry");
        std::cout<<"Enumerated serial ports: "<<ports.join(',').toStdString()<<'\n';
        {
            SerialSample sample;MotionState motion,diagnostics;
            NaviGoParser stream;
            stream.feed("0,0,50,0,0,0\r\n0,0,0,0,0,0\r\n0,0,50,0,0,0\r\n0,0,0,0,0,0\r\n",
                [&](const Axes& axes){sample.record(axes,10);});
            sample.apply(motion,diagnostics,100.);
            check(std::abs(motion.advance(defaults,.016,10).zoom-2*std::log(1.15))<1e-12&&
                motion.advance(defaults,.016,26).zoom==0,"Legacy zoom pulses were lost or repeated");
            auto remapped=defaults;std::swap(remapped.sources[1],remapped.sources[2]);
            remapped.inverted[1]=true;remapped.pan_speed=2;
            sample.apply(motion,diagnostics,100.);
            auto step=motion.advance(remapped,.016,26);
            check(std::abs(step.pan_y+4*std::log(1.15)/1.5)<1e-12&&step.zoom==0&&motion.advance(remapped,.016,42).empty(),
                "A reassigned Z pulse failed to move exactly once on the selected row");
            remapped.sources[1]=-1;
            sample.apply(motion,diagnostics,100.);
            check(motion.advance(remapped,.016,26).empty(),"Unassigned Z pulse leaked into zoom");
            sample.zoom_steps=0;sample.record({0,25,-50},50);sample.record({0,25,-50},60);
            sample.apply(motion,diagnostics,100.);
            remapped.sources[1]=2;
            const auto held=motion.advance(remapped,.02,60);
            check(std::abs(held.pan_y-.02)<1e-12&&std::abs(held.zoom-.0075)<1e-12,"Held NaviGo Y/Z swap failed");
        }
        for(const int rate:{30,60,91,125,250}) {
            SerialSample sample;MotionState motion,diagnostics;
            sample.record({0,0,-50},0);
            sample.apply(motion,diagnostics,100.);
            check(diagnostics.axes[2]==-.5&&motion.advance(defaults,.01,0).zoom==0,"First frame triggered a wheel step or hid Z");
            double zoom=0;
            for(int i=1;i<=rate;++i) {
                const auto now=1000*i/rate;
                sample.record({0,0,-50},now);
                sample.apply(motion,diagnostics,100.);
                zoom+=motion.advance(defaults,1./rate,now).zoom;
            }
            check(std::abs(zoom+.75)<1e-12&&sample.zoom_steps==0,"Held zoom depends on serial rate");
            Profile inverted=defaults;inverted.inverted[2]=true;
            check(motion.advance(inverted,.016,1016).zoom>0&&motion.advance(defaults,.016,1151).zoom==0,"Inverted or stale serial zoom");
            sample.record({},1200);sample.apply(motion,diagnostics,100.);
            check(motion.advance(defaults,.016,1200).zoom==0&&diagnostics.axes[2]==0,"Zoom release leaked motion");
        }
        if(qEnvironmentVariableIsSet("ZIMA_VERIFY_NAVIGO_CAPTURE")) {
            QFile file(qEnvironmentVariable("ZIMA_VERIFY_NAVIGO_CAPTURE"));
            check(file.open(QIODevice::ReadOnly),"Cannot open serial capture");
            int count=0,negative=0,positive=0;
            SerialSample sample;MotionState motion,remapped,diagnostics;NaviGoParser stream;
            auto swapped=defaults;std::swap(swapped.sources[1],swapped.sources[2]);
            while(!file.atEnd()) {
                const auto line=file.readLine().trimmed();
                if(!line.startsWith('['))continue;
                const auto now=qint64(++count)*11;
                bool parsed=false;
                stream.feed(line.mid(line.indexOf(']')+1).trimmed()+"\r\n",[&](const Axes& axes){
                    parsed=true;sample.record(axes,now);sample.apply(motion,diagnostics,100.);
                    if(axes[2]<0)++negative;
                    if(axes[2]>0)++positive;
                    check(diagnostics.axes[2]==axes[2]/100.&&sample.zoom_steps==0,"Recorded Z misclassified");
                    const double expected=sample.continuous_zoom?axes[2]*.011*1.5/100.:0.;
                    check(std::abs(motion.advance(defaults,.011,now).zoom-expected)<1e-12,"Incorrect recorded zoom");
                    sample.apply(remapped,diagnostics,100.);
                    const auto moved=remapped.advance(swapped,.011,now);
                    check(std::abs(moved.pan_y-expected/1.5)<1e-12&&
                        std::abs(moved.zoom-std::clamp(axes[1]/100.,-1.,1.)*.011*1.5)<1e-12,
                        "Incorrect swapped Y/Z during NaviGo replay");
                });
                check(parsed,"Invalid capture row");
            }
            check(count==467&&negative==55&&positive==86,"Incomplete NaviGo v2.1.1 recording");
            std::cout<<"NaviGo v2.1.1 replay: "<<count<<" frames, "<<negative<<" negative and "<<positive<<" positive Z\n";
        }
        for(int rate:{30,60,91,120,250}) {
            MotionState state;Motion sum;
            for(int frame=1;frame<=2*rate;++frame) {
                const qint64 now=frame*1000/rate;state.update({.5,-.25,.2,.1,.2,.3},0x3f,now);
                const auto motion=state.advance(defaults,1./rate,now);
                sum.pan_x+=motion.pan_x;sum.pan_y+=motion.pan_y;sum.zoom+=motion.zoom;
                for(int i=0;i<3;++i)sum.rotation[i]+=motion.rotation[i];
            }
            check(std::abs(sum.pan_x-1)<1e-12&&std::abs(sum.pan_y+.5)<1e-12&&std::abs(sum.zoom-.6)<1e-12,"Motion depends on timer frequency");
            check(std::abs(sum.rotation[2]-54)<1e-10,"Rotation integration failed");
        }
        MotionState state;state.update({1,0,0,.5,0,0},9,100);
        check(state.advance(defaults,.016,251).empty(),"Stale motion did not stop");
        state.update({1,0,0,0,0,0},1,300);state.update({0,0,0,.5,0,0},8,500);
        const auto partial=state.advance(defaults,.016,500);
        check(partial.pan_x==0&&partial.rotation[0]>0,"Separate HID report freshness lost");
        state.update({1,0,0,0,0,0},1,600);
        check(state.advance(defaults,.2,600).empty(),"Long UI stall integrated stale motion");
        state.update({std::numeric_limits<double>::quiet_NaN(),0,0,0,0,0},1,700);
        check(state.advance(defaults,.016,700).empty(),"Nonfinite input moved camera");
        state.zoom_impulse=.4;state.impulse_received=800;
        check(std::abs(state.advance(defaults,.016,800).zoom-.4)<1e-12&&state.advance(defaults,.016,810).zoom==0,"Impulse repeated or disappeared");
        check(state.buttons({1,21})==QSet<int>({1,21})&&state.buttons({1,21}).isEmpty()&&state.buttons({21}).isEmpty(),"Button edges repeat");
        check(state.buttons({1,21})==QSet<int>({1}),"Released/repressed button not detected");

        InputService service(0);service.refresh_devices({{"test","Test","USB HID",{1,2},true}});
        Preferences config;config.selected_device="test";service.configure(config);
        Target target{"document/model",Context::Model,true};service.target=[&]{return target;};
        int commands=0,motions=0;service.command=[&](const QString& command){check(command=="fitViewAction","Unexpected command");++commands;};
        service.navigate=[&](const Motion&){++motions;};
        const auto start=monotonic_ms();service.advance(start);
        service.receive_buttons("test",{1});service.receive_buttons("test",{1});check(commands==1,"Held button repeated its command");
        target.commands=false;service.receive_buttons("test",{});service.receive_buttons("test",{1});check(commands==1,"Dialog/text entry allowed a command");
        service.receive_motion("test",{1,0,0,0,0,0},1);service.advance(start+16);check(motions==1,"Active controller did not navigate");
        target.identity.clear();service.advance(start+32);service.receive_motion("test",{1,0,0,0,0,0},1);service.advance(start+48);
        check(motions==1&&service.state("test").axes[0]==1,"Focus gating or independent diagnostics failed");
        target.identity="second/model";service.advance(start+64);check(motions==1,"Old motion leaked into a new tab");
        service.refresh_devices({{"test","Test","USB HID",{1,2},false}});
        check(service.selected_device().isEmpty()&&service.state("test").axes==Axes{}&&service.state("test").held.isEmpty(),"Disconnected descriptor retained input");
        service.refresh_devices({});check(service.selected_device().isEmpty()&&service.state("test").axes==Axes{},"Disconnect retained input");
        std::cout<<"Controller preferences, parser framing, impulse retention, finite/timed motion, focus, buttons and disconnect passed\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
