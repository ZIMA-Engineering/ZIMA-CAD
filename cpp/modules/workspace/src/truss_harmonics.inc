// Steady response to a single harmonic, without prestress or added mass.
double harmonic_amplitude(Point a,Point b){
    // Largest singular value of the two columns. Component maxima need
    // not occur together when the resultant traces an ellipse.
    const double x=dot(a,a),y=dot(b,b);
    return std::sqrt(.5*(x+y+std::hypot(x-y,2.*dot(a,b))));
}

HarmonicLoad::HarmonicLoad(const HarmonicBasis& basis,std::span<const Vector> forces)
    :basis_(basis),equilibrium_(basis.flexibility(forces)){
    for(const auto& mode:basis.modes){
        double participation=0.;
        for(std::size_t j=0;j<forces.size();++j)
            for(int k=0;k<3;++k)participation+=forces[j][k]*mode.translation[j][k];
        const double omega=2.*std::numbers::pi*mode.frequency_Hz;
        contributions_.push_back(participation/(omega*omega));
    }
}

void HarmonicLoad::evaluate(double Hz,double damping,HarmonicField& result,bool full)const{
    require(Hz>=0.&&Hz<=basis_.limit_Hz&&damping>0.&&damping<=1.);
    const auto count=full?basis_.mesh.nodes.size():basis_.joints;
    auto& a=result.cosine;
    auto& b=result.sine;
    a.displacement_mm.assign(equilibrium_.displacement_mm.begin(),equilibrium_.displacement_mm.begin()+count);
    b.displacement_mm.assign(count,Vector{});
    if(full){
        a.rotation_rad=equilibrium_.rotation_rad;
        b.rotation_rad.assign(a.rotation_rad.size(),Vector{});
    }
    for(std::size_t i=0;i<contributions_.size();++i){
        const auto& mode=basis_.modes[i];
        const double r=Hz/mode.frequency_Hz,x=1.-r*r,y=2.*damping*r;
        const double denom=x*x+y*y;
        // Replace the retained static terms by their damped complex
        // response. At zero frequency the correction is exactly zero.
        const double c=contributions_[i]*(x/denom-1.),s=contributions_[i]*y/denom;
        const auto add_mode=[&](auto& cosines,auto& sines,const auto& shape){
            for(std::size_t j=0;j<cosines.size();++j)for(int k=0;k<3;++k){
                cosines[j][k]+=c*shape[j][k];
                sines[j][k]+=s*shape[j][k];
            }
        };
        add_mode(a.displacement_mm,b.displacement_mm,mode.translation);
        if(full)add_mode(a.rotation_rad,b.rotation_rad,mode.rotation);
    }
    result.peak_mm=0.;
    const auto point=[](Vector u){return Point{u[0],u[1],u[2]};};
    for(std::size_t j=0;j<basis_.joints;++j){
        const double amplitude=harmonic_amplitude(point(a.displacement_mm[j]),point(b.displacement_mm[j]));
        require(std::isfinite(amplitude));
        result.peak_mm=std::max(result.peak_mm,amplitude);
    }
}
HarmonicField HarmonicLoad::at(double Hz,double damping)const{
    HarmonicField field;
    evaluate(Hz,damping,field,true);
    return field;
}

FrequencySweep HarmonicLoad::sweep(double damping)const{
    require(damping>0.&&damping<=1.);
    const double end=basis_.limit_Hz;
    std::set<double> grid{0.,end};
    for(int i=1;i<400;++i)grid.insert(end*(i/400.));
    // Resolve narrow peaks even when the uniform chart grid would miss them.
    for(const auto& mode:basis_.modes)for(int i=-24;i<=24;++i){
        const double f=mode.frequency_Hz*(1.+damping*i/6.);
        if(f>0.&&f<end)grid.insert(f);
    }
    HarmonicField temp;
    const auto sample=[&](double f){
        evaluate(f,damping,temp,false);
        return FrequencySample{f,temp.peak_mm};
    };
    FrequencySweep out;
    auto& samples=out.samples;
    for(double f:grid)samples.push_back(sample(f));
    // Refine each sampled local maximum, retaining the actual evaluated
    // frequency in the plot and in the peak navigation control.
    const auto count=samples.size();
    for(std::size_t i=1;i+1<count;++i){
        if(samples[i].mm<=samples[i-1].mm||samples[i].mm<samples[i+1].mm)continue;
        double a=samples[i-1].Hz,b=samples[i+1].Hz;
        for(int iter=0;iter<38;++iter){
            const auto left=sample(std::lerp(a,b,1./3.)),right=sample(std::lerp(a,b,2./3.));
            if(left.mm<right.mm)a=left.Hz;else b=right.Hz;
        }
        const auto peak=sample(std::midpoint(a,b));
        if(peak.mm>samples[i].mm)samples.push_back(peak);
    }
    std::ranges::sort(samples,{},&FrequencySample::Hz);
    out.maximum=*std::ranges::max_element(samples,{},&FrequencySample::mm);
    return out;
}
