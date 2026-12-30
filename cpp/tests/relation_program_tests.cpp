#include <zima/document/relation_program.hpp>
#include <zima/document/catalogue.hpp>
#include <cmath>
#include <numbers>
#include <iostream>
#include <stdexcept>

using namespace zima::document;
void check(bool value) { if(!value)throw std::runtime_error("Relation program assertion failed"); }
template<class F> void rejects(F f,int line=0) {
    try {f();}catch(const RelationError& e){check(!line||e.line==line);return;}
    throw std::runtime_error("Invalid relation accepted");
}

void angle_units() {
    const auto near=[](double a,double b){check(std::abs(a-b)<1e-11*std::max(1.,std::abs(b)));};
    for(const double degrees_per_unit:{1.,180./std::numbers::pi})for(const double length_scale:{1.,10.,1000.,25.4}) {
        RelationInputs input{{"d1",{{30./degrees_per_unit,{0,1,0}},true}},
            {"d2",{{25.4/length_scale,{1,0,0}},true}}, {"d3",{{0.,{0,1,0}},true}}, {"d4",{{0.,{1,0,0}},true}}};
        const auto run=[&](const std::string& source){return RelationProgram(source).evaluate(input,6,false,degrees_per_unit);};
        const auto n=[](const auto& values,const char* key){return std::get<double>(values.at(key).data);};
        auto values=run("d3 = asin(0.5)\nd4 = d2 * sin(d1)\nx = sind(d1)\ny = sin(pi/6)\nz = sind(30)\n");
        near(n(values,"d3")*degrees_per_unit,30);near(n(values,"d4")*length_scale,12.7);
        for(const auto* name:{"x","y","z"})near(n(values,name),.5);
        values=run("x = cos(d1)\ny = cosd(d1)\nz = tan(d1)\nw = tand(d1)");
        near(n(values,"x"),std::sqrt(3.)/2);near(n(values,"y"),std::sqrt(3.)/2);
        near(n(values,"z"),1/std::sqrt(3.));near(n(values,"w"),1/std::sqrt(3.));
        for(const auto& function:{"asin(0.5)","asind(0.5)","acos(0.5)","acosd(0.5)","atan(1)","atand(1)","atan2(d2,d2)","atan2d(d2,d2)"}) {
            values=run(std::string("d3 = ")+function);
            const double expected=std::string(function).starts_with("asin")?30:std::string(function).starts_with("acos")?60:45;
            near(n(values,"d3")*degrees_per_unit,expected);check(values.at("d3").units==std::array<int,3>{0,1,0});
        }
        values=run("x = sin(acos(0.5))\ny = sind(asind(0.5))\nd3 = atan2(-0,-1)");
        near(n(values,"x"),std::sqrt(3.)/2);near(n(values,"y"),.5);near(n(values,"d3")*degrees_per_unit,-180);
        values=run("d3 = atan2(-0,1)");check(n(values,"d3")==0&&std::signbit(n(values,"d3")));
        rejects([&]{run("x = sin(d2)");});rejects([&]{run("d3 = acos(2)");});
        input.at("d1").value.data=90./degrees_per_unit;
        rejects([&]{run("x = tan(d1)");});rejects([&]{run("x = tand(d1)");});
    }
}
void unit_conversion() {
    const std::array<double,3> scales{1./25.4,std::numbers::pi/180.,1000.};
    const auto scale=[&](const std::array<int,3>& units){double value=1;for(int i=0;i<3;++i)value*=std::pow(scales[i],units[i]);return value;};
    RelationInputs inputs{{"d1",{{50.,{1,0,0}},true}}, {"d2",{{100.,{1,0,0}},true}},
        {"d3",{{1.,{1,0,0}},true}}, {"d4",{{3.,{}},true}}, {"d5",{{30.,{0,1,0}},true}},
        {"material",{{std::string("Steel # 25.4")},true}}, {"model.mass",{{12.,{0,0,1}},false,true}}};
    const std::string source=
        "# preserve comments: d1 = 25.4 mm\n"
        "if d1 > 100\n d3 = d1 * 2 + 10 # multiplier versus length\n"
        "elseif d1 > 20 and material == \"Steel # 25.4\"\n d3 = round(d2 / 3, 1)\n"
        "else\n d3 = ceil(d2 / 3)\nendif\n"
        "d4 = 3\nlength = floor(d2) + 0.125\n"
        "if sin(d5) > 0.1\n guarded = asind(0.5)\nelse\n guarded = acos(2)\nendif\n"
        "area = d1 * d2\nvolume = d1^3\nroot = sqrt(d1*d1)\n"
        "angular_power = d1 ^ round((asin(0.5) + 30) / asin(0.5))\n"
        "ratio = d1 / d2\ntrig = sind(d5) + cos(d5)\n"
        "inverse = asind(0.5) + atan2d(d1,d2)\n"
        "nested = sin(asin(0.5)) + cosd(acosd(0.5))\n"
        "rounded_angle = round(asin(0.5) + 0.1234, 2)\n"
        "direct_inverse = atan2(d1,d2) # closing parentheses\n"
        "mass = model.mass\ndensity = model.mass / (d1^3)\n"
        "stock = \"⌀\" & d1 & \" x \" & d2 & \" # 25.4\"\n"
        "d5 = 30\n";
    const auto converted=RelationProgram(source).convert_units(inputs,scales);
    const auto direct=RelationProgram("mass = model.mass").convert_units(inputs,scales);
    check(direct.source=="mass = model.mass"&&direct.outputs.at("mass").factor==scales[2]);
    auto pending=inputs;
    pending.at("model.mass").value.data=std::string{};
    check(std::get<std::string>(RelationProgram(direct.source).evaluate_physical_parameters(pending).at("mass").data).empty());
    check(converted.source.find("# preserve comments: d1 = 25.4 mm")!=std::string::npos);
    check(converted.source.find("# multiplier versus length")!=std::string::npos);
    check(converted.source.find("\"Steel # 25.4\"")!=std::string::npos);
    check(converted.outputs.at("area").units==std::array<int,3>{2,0,0});
    check(converted.outputs.at("density").units==std::array<int,3>{-3,0,1});
    for(const double length:{5.,50.,500.}) {
        inputs.at("d1").value.data=length;auto new_inputs=inputs;
        for(auto& [name,input]:new_inputs)if(auto* number=std::get_if<double>(&input.value.data))*number*=scale(input.value.units);
        const auto before=RelationProgram(source).evaluate(inputs);
        const auto after=RelationProgram(converted.source).evaluate(new_inputs,3,false,180./std::numbers::pi);
        check(before.size()==after.size());
        for(const auto& [name,value]:before) {
            const auto& next=after.at(name);check(value.units==next.units&&value.data.index()==next.data.index());
            if(const auto* number=std::get_if<double>(&value.data)) {
                const double expected=*number*scale(value.units),actual=std::get<double>(next.data);
                check(std::abs(actual-expected)<1e-11*std::max(1.,std::abs(expected)));
            } else check(value.data==next.data);
        }
    }
    auto new_inputs=inputs;for(auto& [name,input]:new_inputs)if(auto* number=std::get_if<double>(&input.value.data))*number*=scale(input.value.units);
    const auto fixed=RelationProgram("SHEETMETAL_THICKNESS = d1 / 10\nd3 = SHEETMETAL_THICKNESS * 2").convert_units(inputs,scales,{"SHEETMETAL_THICKNESS"});
    const auto fixed_values=RelationProgram(fixed.source).evaluate(new_inputs,3,false,180./std::numbers::pi);
    check(std::abs(std::get<double>(fixed_values.at("SHEETMETAL_THICKNESS").data)-50)<1e-12);
    check(std::abs(std::get<double>(fixed_values.at("d3").data)-100*scales[0])<1e-12);
    const auto zero=RelationProgram("d3 = -0").convert_units(inputs,scales);
    check(std::signbit(std::get<double>(RelationProgram(zero.source).evaluate(new_inputs,3,false,180./std::numbers::pi).at("d3").data)));
    const auto inactive=RelationProgram("if false\nd3 = 1 / 0\nelse\nd3 = 10\nendif").convert_units(inputs,scales);
    check(std::abs(std::get<double>(RelationProgram(inactive.source).evaluate(new_inputs,3,false,180./std::numbers::pi).at("d3").data)-10*scales[0])<1e-14);
    rejects([&]{RelationProgram("if false\nx = d1 + d5\nendif").convert_units(inputs,scales);},2);
    rejects([&]{RelationProgram("if true\nx = d1\nelse\nx = d5\nendif").convert_units(inputs,scales);},4);
    rejects([&]{RelationProgram("x = d1^d4").convert_units(inputs,scales);},1);
    check(RelationProgram(source).convert_units(inputs,{1,1,1}).source==source);
    auto repeated=source;
    for(int i=0;i<6;++i) {
        const bool outward=i%2==0;const auto factors=outward?scales:std::array<double,3>{1/scales[0],1/scales[1],1/scales[2]};
        repeated=RelationProgram(repeated).convert_units(outward?inputs:new_inputs,factors,{},outward?1.:180./std::numbers::pi).source;
        const auto actual=RelationProgram(repeated).evaluate(outward?new_inputs:inputs,3,false,outward?180./std::numbers::pi:1.);
        const auto expected=RelationProgram(source).evaluate(inputs);
        for(const auto& [name,value]:expected) {
            const auto& next=actual.at(name);check(value.units==next.units&&value.data.index()==next.data.index());
            if(const auto* number=std::get_if<double>(&value.data)) {
                const double converted=*number*(outward?scale(value.units):1.);
                check(std::abs(std::get<double>(next.data)-converted)<1e-10*std::max(1.,std::abs(converted)));
            } else check(value.data==next.data);
        }
    }
}
void signed_coordinates() {
    const std::map<std::string,double> factors{{"d1",-1.},{"d3",-1.}};
    const std::string source="# d1 stays in this comment\nif d1 < 0\n d3 = d1 * 2\nelse\n d3 = 5\nendif\nlabel = \"d1\" & d1\nd2 = abs(d3)\n";
    const auto converted=RelationProgram(source).reexpress_values(factors);
    check(converted.find("# d1 stays in this comment")!=std::string::npos);
    check(converted.find("\"d1\"")!=std::string::npos);
    for(const double value:{-150.,-3.,0.,20.}) {
        RelationInputs old{{"d1",{{value,{1,0,0}},true}}, {"d2",{{0.,{1,0,0}},true}}, {"d3",{{0.,{1,0,0}},true}}};
        auto next=old;next.at("d1").value.data=-value;
        const auto before=RelationProgram(source).evaluate(old),after=RelationProgram(converted).evaluate(next);
        for(const auto& [name,item]:before) {
            const auto& actual=after.at(name);check(item.units==actual.units);
            if(const auto* number=std::get_if<double>(&item.data))
                check(std::abs(std::get<double>(actual.data)-*number*(factors.contains(name)?factors.at(name):1.))<1e-10);
            else check(actual.data==item.data);
        }
    }
    const auto zero=RelationProgram("d3 = -0").reexpress_values(factors);
    RelationInputs input{{"d3",{{0.,{1,0,0}},true}}};
    check(!std::signbit(std::get<double>(RelationProgram(zero).evaluate(input).at("d3").data)));
    rejects([&]{static_cast<void>(RelationProgram(source).reexpress_values({{"d1",0.}}));});
}
void missing_dimensions() {
    RelationInputs input{{"d1",{{10.,{1,0,0}},true}}, {"d2",{{20.,{1,0,0}},true}},
        {"model.mass",{{12.,{0,0,1}},false,true}}};
    const std::string source="# keep the authored text\nd42 = d1 * 2\nstock = \"M\" & d42\nlabel = stock & model.mass\nmass = model.mass\nd2 = d1 * 3\n";
    const RelationProgram original(source);std::vector<RelationError> issues;
    const auto active=original.without_missing_dimensions(input,&issues);
    check(issues.size()==3&&issues[0].line==2&&issues[1].line==3&&issues[2].line==4);
    for(const auto& issue:issues)check(issue.detail=="d42");
    check(original.target_expressions().size()==5&&active.target_expressions().size()==2);
    const auto calculated=active.evaluate(input);check(calculated.size()==2&&std::get<double>(calculated.at("d2").data)==30.);
    const auto physical=active.evaluate_physical_parameters(input);check(physical.size()==1&&std::get<double>(physical.at("mass").data)==12.);
    input["d42"]={{15.,{1,0,0}},true};issues.clear();
    const auto restored=original.without_missing_dimensions(input,&issues).evaluate(input);
    check(issues.empty()&&restored.size()==5&&std::get<double>(restored.at("d42").data)==20.);
    input.erase("d42");issues.clear();
    const RelationProgram guarded("if d42 > 1\nlabel = model.mass\nelse\nlabel = 0\nendif\nmass = model.mass");
    const auto safe=guarded.without_missing_dimensions(input,&issues).evaluate_physical_parameters(input);
    check(issues.size()==2&&safe.size()==1&&safe.contains("mass"));
    rejects([&]{RelationProgram("d42 = 1\nx = 1 / 0").without_missing_dimensions(input).evaluate(input);},2);
    rejects([&]{RelationProgram("d42 = 1\nx = misspelled").without_missing_dimensions(input).evaluate(input);},2);
    rejects([&]{RelationProgram("d42 = 1\nif misspelled > 0\nendif\nmass = model.mass").without_missing_dimensions(input).evaluate(input);},2);
    rejects([&]{RelationProgram("d42 = 1\nx = y\ny = x").without_missing_dimensions(input).evaluate(input);});
    rejects([&]{RelationProgram("d42 = 1\nmodel.mass = 1").without_missing_dimensions(input).evaluate(input);},2);
    rejects([&]{RelationProgram("d42 = 1\nd2 = model.mass").without_missing_dimensions(input).evaluate(input);},2);
    std::cout<<"Missing dimension targets, transitive dependents, guards, restoration and strict independent errors passed\n";
}
void requirements() {
    RelationInputs input{{"d1",{{25.,{1,0,0}},true}},{"d2",{{60.,{1,0,0}},true}},
        {"d3",{{5.,{0,1,0}},true}},{"model.mass",{{1.,{0,0,1}},false,true}}};
    const RelationProgram program(
        "require(stroke >= 20 and stroke <= d2 - 10)\n"
        "require(on_step(stroke, 5, 20))\n"
        "require(one_of(stroke, 20, 25, 50))\n"
        "stroke = d1\n");
    check(program.target_expressions().size()==1);
    check(program.evaluate(input).size()==1);
    check(program.evaluate_physical_parameters(input,3).empty());
    for(const double value:{20.,25.,50.}) {
        input.at("d1").value.data=value;
        check(std::get<double>(program.evaluate(input).at("stroke").data)==value);
    }
    const auto amended=program.convert_units(input,{1./25.4,1,1});
    auto imperial=input;
    for(const char* key:{"d1","d2"})std::get<double>(imperial.at(key).value.data)/=25.4;
    check(RelationProgram(amended.source).evaluate(imperial).size()==1);
    for(const auto [value,line]:{std::pair{19.,1},{55.,1},{21.,2},{30.,3}}) {
        input.at("d1").value.data=value;
        rejects([&]{(void)program.evaluate(input,3,true);},line);
    }
    input.at("d1").value.data=25.;
    for(const char* source:{"require(0)","require()","require(true) + (false)","require(d1 == d3)",
           "require(on_step(1,0))","require(on_step(1,-2))","require(on_step(0.3001,0.1))",
           "require(one_of(1,d1,d3))","require(unknown > 0)","require(model.mass > 0)",
           "require(x > 0)\nx = model.mass","require(d1 == 10)"})
        rejects([&]{(void)RelationProgram(source).evaluate(input);},1);
    check(RelationProgram("require(on_step(0.3,0.1))\nrequire(on_step(-0.2,0.1,0.3))\n"
        "require(on_step(20,1))\nrequire(one_of(0.1+0.2,0.3,0.4))").evaluate(input).empty());
    check(RelationProgram("require = 1\nrequire(require == 1)").evaluate(input).size()==1);
    check(RelationProgram("if false\nrequire(1 / 0 > 0)\nelseif true\nrequire(true)\nelse\nrequire(false)\nendif")
        .evaluate(input).empty());
    rejects([&]{(void)RelationProgram("if false\nrequire(unknown > 1)\nendif").evaluate(input);},2);
    rejects([&]{(void)RelationProgram("if model.mass > 0\nrequire(true)\nendif").evaluate(input);},2);
    rejects([&]{(void)RelationProgram("x = d88\nrequire(x > 0)").without_missing_dimensions(input);},2);
    rejects([&]{(void)RelationProgram("d88 = 1\nif d1 > 0\nrequire(false)\nendif")
        .without_missing_dimensions(input).evaluate(input);},3);
    check(RelationProgram("require(d1 < 0)").evaluate_physical_parameters(input,3).empty());
    const auto signed_text=RelationProgram("require(d1 > 2)").reexpress_values({{"d1",-1.}});
    input.at("d1").value.data=-25.;
    check(RelationProgram(signed_text).evaluate(input).empty());
}

void catalogue_preview() {
    const std::string source=
        "input(S, length)\ninput(D, length)\nrequire(S >= 1 and S <= 20 and on_step(S,1,1))\n"
        "total = S + 5\nif total < 15\n require(one_of(D,40,20,25))\n"
        "else\n require(one_of(D,60,40,total*4))\nendif\nrequire(D >= 20 and on_step(D,10))\n"
        "code = \"C\" & D & \"-\" & total\nmass = model.mass\nweight = mass & \" kg\"";
    const CatalogueProgram config(source);
    auto state=config.preview({{"S","1"},{"D","40"},{"mass","12"}});
    check(state.requirements_met&&state.inputs[0].minimum==1&&state.inputs[0].maximum==20&&
        state.inputs[0].increment==1&&state.inputs[1].choices==std::vector<double>{20,40});
    check(state.outputs.at("code")=="C40-6"&&!state.outputs.at("mass")&&!state.outputs.at("weight"));
    state=config.preview({{"S","20"},{"D","20"}});
    check(!state.requirements_met&&state.inputs[1].choices==std::vector<double>{40,60,100});
    state=config.preview({{"S","20"},{"D","100"}});
    check(state.requirements_met&&state.outputs.at("code")=="C100-25");
    for(const auto* input:{"0","1.5","21",""})check(!config.preview({{"S",input},{"D","40"}}).requirements_met);
    const CatalogueProgram family("input(L,length)\nif L > 0\nd12=L\nendif\nif d1==22\n"
        "require(one_of(d12,110,120,130))\nendif\nif d12<=125\nd73=d1*2+6\nelse\nd73=d1*2+12\nendif\n"
        "stock=\"M\" & d1 & \"x\" & d12");
    const std::map<std::string,std::string> row{{"d1","22"},{"d12","110"},{"d73","50"}};
    for(auto length:{"0","120","130","0"}) {
        const auto result=family.preview({{"L",length}},row);
        check(result.requirements_met&&result.inputs[0].choices.size()==3&&result.inputs[0].default_dimension=="d12");
        check(result.outputs.at("d73")==(std::string(length)=="130"?"56":"50"));
        check(result.outputs.at("stock")==std::string("M22x")+(std::string(length)=="0"?"110":length));
    }
    const auto partial=CatalogueProgram("input(L,length)\nx=y\ny=x\nbad=d5+L\nok=\"L=\" & L")
        .preview({{"L","1.234567"},{"bad","99"}},{},6);
    check(!partial.outputs.at("x")&&!partial.outputs.at("bad")&&partial.outputs.at("ok")=="L=1.234567");
}

int main() {
    try {
        catalogue_preview();
        requirements();
        angle_units();
        unit_conversion();
        signed_coordinates();
        missing_dimensions();
        RelationInputs inputs{{"d1",{{50.,{1,0,0}},true}}, {"d2",{{100.,{1,0,0}},true}},
            {"d3",{{1.,{1,0,0}},true}}, {"angle",{{30.,{0,1,0}},true}},
            {"material",{{std::string("Ocel")},true}}, {"model.mass",{{12.,{0,0,1}},false,true}}};
        auto values=RelationProgram("# text and dependencies\nstock = \"⌀\" & d1 & \"x\" & d2\nd3 = d1 + d2\nd1 = 25\n").evaluate(inputs);
        const auto physical=RelationProgram("d1 = 25\nd3 = 1 / 0\nmass = model.mass\nlabel = \"M=\" & mass & \" L=\" & d1\nunrelated = 1 / 0").evaluate_physical_parameters(inputs);
        check(physical.size()==2&&std::get<double>(physical.at("mass").data)==12);
        check(std::get<std::string>(physical.at("label").data)=="M=12 L=50");
        const auto conditional=RelationProgram("if model.mass > 10\nlabel = \"heavy\"\nelse\nlabel = \"light\"\nendif").evaluate_physical_parameters(inputs);
        check(std::get<std::string>(conditional.at("label").data)=="heavy");
        auto colored=inputs;colored["color"]={{std::string("#000000")},true};
        const auto appearance=RelationProgram("if model.mass > 0\ncolor = \"#FFFFFF\"\nendif\nlabel = color & model.mass").evaluate_physical_parameters(colored);
        check(appearance.size()==1&&std::get<std::string>(appearance.at("label").data)=="#00000012");
        check(std::get<double>(values.at("d3").data)==125);
        check(std::get<std::string>(values.at("stock").data)=="⌀25x100");
        values=RelationProgram("if d1 > 100\n d3 = 1 / 0\nelseif d1 > 20 and material == \"Ocel\"\n d3 = d2 / 2\nelse\n d3 = 1\nendif").evaluate(inputs);
        check(std::get<double>(values.at("d3").data)==50);
        values=RelationProgram("if d1 < 20\n d3 = 99\nendif\nx = d3 + 1").evaluate(inputs);
        check(!values.contains("d3")&&std::get<double>(values.at("x").data)==2);
        values=RelationProgram("d3 = d1 * sind(angle)\nx = -2^2\ny = 2^3^2\nz = round(12.345,2)").evaluate(inputs);
        check(std::abs(std::get<double>(values.at("d3").data)-25)<1e-10);
        check(std::get<double>(values.at("x").data)==-4&&std::get<double>(values.at("y").data)==512);
        check(std::get<double>(values.at("z").data)==12.35);
        values=RelationProgram("d3 = 10 * sind(angle)").evaluate(inputs);
        check(std::abs(std::get<double>(values.at("d3").data)-5)<1e-10);
        check(std::signbit(std::get<double>(RelationProgram("d3 = -0").evaluate(inputs).at("d3").data)));
        const std::string text="český text # = & \"d1\" \\ cesta\nдругой ряд";
        check(std::get<std::string>(RelationProgram("text = "+quote_relation_text(text)).evaluate(inputs).at("text").data)==text);
        rejects([&]{RelationProgram("x = y\ny = x").evaluate(inputs);});
        rejects([&]{RelationProgram("x = 1\nx = 2");},2);
        rejects([&]{RelationProgram("if true\nx = 1");},2);
        rejects([&]{RelationProgram("d3 = d1 + angle").evaluate(inputs);},1);
        rejects([&]{RelationProgram("d3 = d1 + sind(angle)").evaluate(inputs);},1);
        rejects([&]{RelationProgram("d3 = model.mass").evaluate(inputs);},1);
        rejects([&]{RelationProgram("x = model.mass\nd3 = x").evaluate(inputs);},2);
        rejects([&]{RelationProgram("if false\nx = missing\nendif").evaluate(inputs);},2);
        rejects([&]{RelationProgram("x = sqrt(-1)").evaluate(inputs);},1);
        rejects([&]{RelationProgram("x = 1 / 0").evaluate(inputs);},1);
        rejects([&]{RelationProgram("d999 = 10").evaluate(inputs);},1);
        rejects([&]{RelationProgram("x = \"unterminated");},1);
        rejects([&]{RelationProgram("if missing\nendif").validate(inputs);},1);
        rejects([&]{RelationProgram("x = d1^16\ny = x^16").evaluate(inputs);},2);
        std::string growth="x0 = \"1234567890\"\n";
        for(int i=1;i<22;++i)growth+="x"+std::to_string(i)+" = x"+std::to_string(i-1)+" & x"+std::to_string(i-1)+"\n";
        rejects([&]{RelationProgram(growth).evaluate(inputs);});
        std::cout<<"Relation text, conditions, dependencies, quantities, domain errors and signed zero passed\n";
    } catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
