#pragma once
#include <zima/kernel/geometry_kernel.hpp>
#include <algorithm>

namespace zima::kernel::rational {
using H=std::array<double,4>;

// Exact knot insertion exposes the polynomial numerator of each rational curve
// span. Convex-hull subdivision isolates crossings and even-multiplicity roots
// without flattening the trimming curve into display segments.
struct BezierSpan {double first,last;std::vector<H> poles;};
inline std::vector<BezierSpan> bezier_spans(const BSplineGeometry& curve) {
    auto knots=curve.knots;std::vector<H> poles;
    for(std::size_t i=0;i<curve.poles.size();++i) {
        const auto p=curve.poles[i];const double w=curve.weights[i];poles.push_back({p.x*w,p.y*w,p.z*w,w});
    }
    std::vector<double> interior;
    for(std::size_t i=curve.degree+1;i<curve.poles.size();++i)
        if(interior.empty()||interior.back()!=knots[i])interior.push_back(knots[i]);
    for(double u:interior)while(unsigned(std::count(knots.begin(),knots.end(),u))<curve.degree) {
        const auto k=std::size_t(std::upper_bound(knots.begin(),knots.end(),u)-knots.begin()-1);
        const auto multiplicity=std::size_t(std::count(knots.begin(),knots.end(),u));
        std::vector<H> next(poles.size()+1);
        for(std::size_t i=0;i<=k-curve.degree;++i)next[i]=poles[i];
        for(std::size_t i=k-multiplicity;i<poles.size();++i)next[i+1]=poles[i];
        for(std::size_t i=k-curve.degree+1;i<=k-multiplicity;++i) {
            const double a=(u-knots[i])/(knots[i+curve.degree]-knots[i]);
            for(unsigned c=0;c<4;++c)next[i][c]=(1-a)*poles[i-1][c]+a*poles[i][c];
        }
        poles=std::move(next);knots.insert(knots.begin()+k+1,u);
    }
    std::vector<BezierSpan> result;
    const double low=curve.knots[curve.degree],range=curve.knots[curve.poles.size()]-low;
    for(std::size_t k=curve.degree;k<poles.size();++k)if(knots[k+1]>knots[k])
        result.push_back({(knots[k]-low)/range,(knots[k+1]-low)/range,
            {poles.begin()+k-curve.degree,poles.begin()+k+1}});
    return result;
}
}
