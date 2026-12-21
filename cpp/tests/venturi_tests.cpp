#include <zima/flow/venturi.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>

using namespace zima::flow;

static void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

template<class Run>
void invalid(Run run) {
    try { run(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("Invalid flow input accepted");
}

int main() try {
    constexpr OperatingPoint water{};
    const Venturi pipe(1.);
    for (double x : {0.,.135,.51,.88,1.}) for (double e : {0.,.25,.78,1.}) {
        const auto p = pipe.sample(x,e,water);
        check(p.axial_m_s==2. && p.radial_m_s==0. && p.pressure_change_Pa==0.,"Straight pipe");
    }
    invalid([]{Venturi bad(.12);});
    invalid([]{Venturi bad(1.05);});
    invalid([]{Venturi bad(.5,0);});
    invalid([&]{(void)pipe.volume_m3_s({1.,0.,1.});});
    invalid([&]{(void)pipe.sample(.2,1.1,water);});
    invalid([&]{(void)pipe.streamline(0.,std::numeric_limits<double>::quiet_NaN());});
    invalid([&]{(void)pipe.sample(.5,.4,{1.,1.,-1.});});

    auto start = std::chrono::steady_clock::now();
    const Venturi tube(.5);
    std::cout << "Solve " << std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() << " ms\n";
    check(std::abs(tube.volume_m3_s(water)-std::numbers::pi/200.) < 1.e-14,"Volume");
    check(tube.mean_speed(Venturi::throat,water)==8.,"Area ratio");
    const auto centre=tube.sample(Venturi::throat,0.,water);
    std::cout << "Default throat centre " << centre.speed_m_s << " m/s " << centre.pressure_change_Pa << " Pa\n";
    check(std::abs(centre.pressure_change_Pa+30000.)<80.,"Long throat vs 1D Bernoulli");
    check(std::abs(tube.sample(1.,.7,water).pressure_change_Pa)<.01,"Recovery");
    const auto slow=tube.sample(.25,.55,water);
    const auto fast=tube.sample(.25,.55,{.2,6.,1.25});
    check(std::abs(fast.speed_m_s/slow.speed_m_s-3.)<1.e-12 &&
          std::abs(fast.pressure_change_Pa/slow.pressure_change_Pa-.01125)<1.e-12,"Operating point");
    check(slow.radial_m_s<0. && tube.sample(.65,.55,water).radial_m_s>0.,"Radial flow");

    // Independent solution of div(r grad(phi)) = 0 for the velocity
    // potential, with end fluxes and a natural no-through-flow wall.
    // 2160 x 108 elements. See the Venturi verification note.
    struct Reference { double z, eta, axial, radial; };
    constexpr Reference reference[] = {
        {4.,.5,2.373192476,-.164332426}, {5.,1.,3.456187566,-.678628620},
        {6.,.5,6.084060329,-.402962529}, {6.75,1.,7.980593423,-.305704979},
        {8.,0.,7.999940836,0.}, {11.,.5,6.085876448,.208727548},
        {13.,1.,3.530080166,.346567595}, {16.,.5,2.088432559,.039472572}
    };
    double error=0.;
    for(const auto& v:reference) {
        const auto p=tube.sample(v.z/20.,v.eta,water);
        error=std::max(error,std::hypot(p.axial_m_s-v.axial,p.radial_m_s-v.radial));
    }
    std::cout<<"Largest velocity difference vs. independent potential "<<error<<" m/s\n";
    check(error<.003,"Independent potential");
    for (double ratio : {.25,.5,.94}) {
        Venturi duct(ratio);
        for (double x : {0.,.12,.176,.25,.325,.35,.4,.45,.473,.68,.85,.96,1.}) {
            const double R=duct.radius_ratio(x);
            const auto wall=duct.sample(x,1.,water);
            if (x>.01 && x<.99) {
                const double slope=(duct.radius_ratio(x+1.e-7)-duct.radius_ratio(x-1.e-7))/4.e-6;
                check(std::abs(wall.radial_m_s-slope*wall.axial_m_s)<1.e-5,"Impermeable wall");
            }
            check(duct.sample(x,0.,water).radial_m_s==0.,"Axis");
            double total=0.;
            // Simpson integration of the reconstructed physical velocity.
            for (int j=0; j<=240; ++j) {
                const double e=j/240.;
                const auto p=duct.sample(x,e,water);
                check(p.axial_m_s>0. && std::abs(p.pressure_change_Pa+500.*p.speed_m_s*p.speed_m_s-2000.)<1.e-7,"Energy");
                total+=(j==0||j==240?1.:j%2?4.:2.)*e*p.axial_m_s;
            }
            check(std::abs(total*R*R/720.-1.)<2.e-8,"Flux integral");
            for (double q : {0.,.0001,.16,.55,.973,1.}) {
                const auto e=duct.streamline(x,q);
                check(std::abs(duct.sample(x,e,water).flux_fraction-q)<1.e-11,"Streamline drift");
            }
        }
    }
    Venturi coarse(.5,12),fine(.5,48);
    double d1=0.,d2=0.;
    for(int i=1;i<200;++i) for(double e:{0.,.4,.8,1.}) {
        const double x=i/200.;
        const double u=tube.sample(x,e,water).speed_m_s;
        d1+=std::pow(u-coarse.sample(x,e,water).speed_m_s,2);
        d2+=std::pow(u-fine.sample(x,e,water).speed_m_s,2);
    }
    std::cout<<"Velocity RMS change 12/24/48 "<<std::sqrt(d1/796.)<<" -> "<<std::sqrt(d2/796.)<<" m/s\n";
    check(d2<.4*d1 && std::sqrt(d2/796.)<.012,"Mesh refinement");
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
