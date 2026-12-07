#pragma once
#include <zima/kernel/appearance.hpp>
#include <cmath>
#include <numbers>

namespace zima::kernel {
inline SurfaceStyle surface_style_in_frame(SurfaceStyle style,const std::array<double,12>& source_from_scene) {
    if(!style.texture)return style;
    const auto old=style.texture->frame;auto& next=style.texture->frame;
    for(unsigned row=0;row<3;++row)for(unsigned col=0;col<4;++col) {
        next[row*4+col]=col==3?old[row*4+3]:0;
        for(unsigned k=0;k<3;++k)next[row*4+col]+=old[row*4+k]*source_from_scene[k*4+col];
    }
    return style;
}
// One mathematical mapping shared by CPU shading and GPU uniform preparation.
// UVs are dimensionless repeats; image row zero corresponds to v=0.
inline std::array<std::array<double,4>,2> texture_uv_rows(const SurfaceTexture& t) {
    const unsigned a=t.plane==2?1:0, b=t.plane==0?1:2;
    const double angle=t.rotation_degrees*std::numbers::pi/180;
    const double c=std::cos(angle),s=std::sin(angle);
    std::array<std::array<double,4>,2> rows{};
    for(unsigned i=0;i<4;++i) {
        rows[0][i]=(c*t.frame[a*4+i]+s*t.frame[b*4+i])/t.size_mm[0];
        rows[1][i]=(-s*t.frame[a*4+i]+c*t.frame[b*4+i])/t.size_mm[1];
    }
    rows[0][3]-=t.offset_mm[0]/t.size_mm[0];
    rows[1][3]-=t.offset_mm[1]/t.size_mm[1];
    return rows;
}
inline std::array<double,3> sample_surface_texture(const SurfaceImage& image,double u,double v) {
    const double x=(u-std::floor(u))*image.width-.5;
    const double y=(v-std::floor(v))*image.height-.5;
    const int ix=static_cast<int>(std::floor(x)),iy=static_cast<int>(std::floor(y));
    const double fx=x-ix,fy=y-iy;
    std::array<double,3> result{};
    for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx) {
        const auto col=(ix+static_cast<int>(dx)+image.width)%image.width;
        const auto row=(iy+static_cast<int>(dy)+image.height)%image.height;
        const double weight=(dx?fx:1-fx)*(dy?fy:1-fy)/255.;
        for(unsigned k=0;k<3;++k)result[k]+=image.rgb[(row*image.width+col)*3+k]*weight;
    }
    return result;
}
} // namespace zima::kernel
