// Clip only presentation strokes. Material and topology use the exact kernel
// cylinder intersection; these polylines never define a CAD reference.
std::vector<kernel::ViewerEdge> bounded_runout_wire(const MechSplineDraft& draft,
        const std::vector<kernel::ViewerEdge>& source) {
    const auto& p=draft.parent.mech_spline;
    const auto origin=draft.section.world_point(0,0),axis=unit(draft.section.normal());
    const double radius=.5*p.support_diameter.value_or(p.internal?p.minor_diameter:p.major_diameter);
    const auto radial=[&](V point){const auto d=sub(point,origin);return sub(d,mul(axis,dot(d,axis)));};
    std::vector<kernel::ViewerEdge> result;
    for(const auto& edge:source) {
        auto stroke=edge;stroke.points.clear();stroke.exact_spline.reset();
        const auto finish=[&]{if(stroke.points.size()>1)result.push_back(stroke);stroke.points.clear();};
        for(std::size_t i=1;i<edge.points.size();++i) {
            const auto a=edge.points[i-1],delta=sub(edge.points[i],a),r=radial(a),d=sub(delta,mul(axis,dot(delta,axis)));
            const double aa=dot(d,d),bb=2*dot(r,d),cc=dot(r,r)-radius*radius;
            std::vector<double> cuts{0.,1.};
            const double discriminant=bb*bb-4*aa*cc;
            if(aa>1.e-24&&discriminant>0.) {
                const double q=-.5*(bb+std::copysign(std::sqrt(discriminant),bb));
                for(double t:{q/aa,cc/q})if(t>0.&&t<1.)cuts.push_back(t);
            }
            std::ranges::sort(cuts);
            for(std::size_t j=1;j<cuts.size();++j) {
                const auto t=(cuts[j-1]+cuts[j])*.5;
                const double equation=aa*t*t+bb*t+cc;
                if((p.internal?equation>=-1.e-10:equation<=1.e-10)) {
                    if(stroke.points.empty())stroke.points.push_back(kernel::dimension_add(a,mul(delta,cuts[j-1])));
                    stroke.points.push_back(kernel::dimension_add(a,mul(delta,cuts[j])));
                }else finish();
            }
        }
        finish();
    }
    return result;
}
