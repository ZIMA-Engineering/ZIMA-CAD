// Included in sketch_truss.cpp to share its assembly, arc transport and sparse
// symmetric factorization. The static load vector is never used as an excitation.
namespace {
using Column=std::vector<double>;
using Columns=std::vector<Column>;
using Row12=std::array<double,12>;

// N, mm and seconds imply a mass unit of 1000 kg. Integrate linear axial
// motion and twist, and the same cubic transverse field used for bending.
// Polar area inertia is Iy+Iz, not the Saint-Venant torsion constant.
double consistent_mass(SymmetricRows& mass,const Mesh& mesh,const Definition& d,double density,
                       const Column& lengths){
    double kg=0;
    // Translational inertia only, once per authored joint. Extra nodes used
    // for released ends or arc refinement have zero added mass.
    for(std::size_t i=0;i<d.joints.size();++i)if(const double point=d.joints[i].mass_kg){
        kg+=point;
        for(std::size_t j=0;j<3;++j){
            const auto k=i*(d.frame?6:3)+j;
            mass[k][k]+=point*.001;
        }
    }
    for(std::size_t k=0;k<mesh.members.size();++k){
        const auto& m=mesh.members[k];
        const auto& s=d.sections[k];
        const auto span=sub(mesh.nodes[m.b],mesh.nodes[m.a]);
        // Integrate over the authored length, including on circular arcs.
        // Slopes and strains still use the analysis element chord.
        const double rho=s.material?s.material->density_kg_m3:density;
        const double L=length(span),weight=rho*1.e-12*s.area_mm2*lengths[k];
        require(L>tolerance_mm&&weight>0.&&std::isfinite(weight));
        kg+=1000.*weight;
        const auto x=scale(span,1./L);
        const auto y=transverse_axis(x),z=cross(x,y);
        const int stride=d.frame?6:3;
        const auto index=[&](int i){return stride*(i<stride?m.a:m.b)+i%stride;};
        const auto product=[&](const Row12& a,const Row12& b,double f){
            for(int i=0;i<2*stride;++i)if(a[i]!=0.)
                for(int j=0;j<2*stride;++j)if(b[j]!=0.&&index(i)<=index(j))
                    mass[index(i)][index(j)]+=a[i]*b[j]*f;
        };
        const auto project=[](int i,Point v){
            Row12 row{};row[i]=v.x;row[i+1]=v.y;row[i+2]=v.z;return row;
        };
        const auto linear=[&](Point v,int offset,double w){
            const auto a=project(offset,v),b=project(stride+offset,v);
            product(a,a,w/3);product(b,b,w/3);product(a,b,w/6);product(b,a,w/6);
        };
        if(!d.frame){
            linear({1,0,0},0,weight);linear({0,1,0},0,weight);linear({0,0,1},0,weight);
            continue;
        }
        linear(x,0,weight);
        linear(x,3,weight*(s.bending.iy_mm4+s.bending.iz_mm4)/s.area_mm2);
        const auto bending=[&](Point v,Point axis){
            const auto slope=scale(axis,L);
            const Row12 field[]{project(0,v),project(3,slope),project(6,v),project(9,slope)};
            constexpr int c[4][4]={{156,22,54,-13},{22,4,13,-3},{54,13,156,-22},{-13,-3,-22,4}};
            for(int i=0;i<4;++i)for(int j=0;j<4;++j)product(field[i],field[j],weight*c[i][j]/420.);
        };
        bending(y,z);bending(z,scale(y,-1));
    }
    require(std::isfinite(kg));
    return kg;
}

// Store only the upper triangle, without map traversal in the iteration.
struct SparseOperator {
    std::vector<std::size_t> first;
    std::vector<std::pair<std::size_t,double>> terms;
    Column diag;
    explicit SparseOperator(const SymmetricRows& rows){
        for(std::size_t i=0;i<rows.size();++i){
            first.push_back(terms.size());
            const auto& row=rows[i];
            require(row.contains(i)&&row.at(i)>0.&&std::isfinite(row.at(i)));
            diag.push_back(row.at(i));
            for(auto [j,k]:row)if(i!=j&&k!=0.)terms.emplace_back(j,k);
        }
        first.push_back(terms.size());
    }
    Column multiply(const Column& u)const{
        Column f(u.size());
        for(std::size_t i=0;i<u.size();++i){
            f[i]+=diag[i]*u[i];
            for(auto t=first[i];t<first[i+1];++t){
                const auto [j,k]=terms[t];f[i]+=k*u[j];f[j]+=k*u[i];
            }
        }
        return f;
    }
    // Only called on the rows after symmetric elimination.
    Column inverse(Column f)const{
        for(std::size_t i=0;i<f.size();++i){
            const double a=f[i]/diag[i];
            for(auto t=first[i];t<first[i+1];++t)f[terms[t].first]-=terms[t].second*a;
        }
        for(std::size_t i=f.size();i-->0;){
            for(auto t=first[i];t<first[i+1];++t)f[i]-=terms[t].second*f[terms[t].first];
            f[i]/=diag[i];
        }
        return f;
    }
};
double inner(const Column& x,const Column& y){return std::inner_product(x.begin(),x.end(),y.begin(),0.);}
void accumulate_column(Column& out,double a,const Column& v){
    for(std::size_t i=0;i<v.size();++i)out[i]+=a*v[i];
}

// Symmetric Jacobi diagonalization of the small projected inverse operator.
// Return orthogonal columns (stored as rows) in decreasing inverse eigenvalue.
Columns ritz_vectors(Columns a){
    const auto n=a.size();
    Columns q(n,Column(n));
    for(std::size_t i=0;i<n;++i)q[i][i]=1.;
    for(int sweep=0;sweep<60;++sweep){
        bool changed=false;
        for(std::size_t i=0;i<n;++i)for(auto j=i+1;j<n;++j){
            const double b=a[i][j],delta=.5*(a[j][j]-a[i][i]);
            if(std::abs(b)<=4*std::numeric_limits<double>::epsilon()*std::sqrt(std::abs(a[i][i]*a[j][j])))continue;
            const double t=b/(delta+std::copysign(std::hypot(delta,b),delta));
            const double c=1./std::sqrt(1.+t*t),s=c*t;
            const auto rotate_pair=[=](double& u,double& v){
                const double r=c*u-s*v;v=s*u+c*v;u=r;
            };
            for(std::size_t k=0;k<n;++k){
                rotate_pair(q[i][k],q[j][k]);
                if(k==i||k==j)continue;
                rotate_pair(a[i][k],a[j][k]);
                a[k][i]=a[i][k];a[k][j]=a[j][k];
            }
            a[i][i]-=t*b;a[j][j]+=t*b;a[i][j]=a[j][i]=0.;
            changed=true;
        }
        if(!changed){
            std::vector<std::size_t> ids(n);std::iota(ids.begin(),ids.end(),0);
            std::stable_sort(ids.begin(),ids.end(),[&](auto i,auto j){return a[i][i]>a[j][j];});
            Columns ordered;
            for(auto i:ids)ordered.push_back(std::move(q[i]));
            return ordered;
        }
    }
    throw std::runtime_error("Projected eigensystem did not converge");
}

// Block inverse iteration with reorthogonalization in the mass metric.
// A block preserves independent directions at repeated eigenfrequencies.
struct Eigenpair {double omega2,residual;Column shape;};
std::vector<Eigenpair> lowest_modes(SymmetricRows k,const SymmetricRows& m,unsigned requested,
                                    std::optional<SparseOperator>& storage){
    const auto n=k.size(),count=std::min(n,std::size_t(requested)),width=std::min(n,2*count+8);
    if(!n)throw std::domain_error("No free degrees of freedom");
    std::vector<std::size_t> order(n);std::iota(order.begin(),order.end(),0);
    Column zero(n);
    for(std::size_t i=0;i<n;++i)k[i].try_emplace(i,0.);
    const SparseOperator mass(m);
    // Preserve K to check each mode against the assembled physical equations.
    auto factors=k;
    solve_equations(factors,zero,order,[&](std::size_t i)->double&{return zero[i];});
    const SparseOperator stiffness(k);
    const auto& factor=storage.emplace(factors);
    factors.clear();k.clear();
    std::mt19937 gen(7319);
    Columns basis(width,Column(n));
    for(auto& col:basis)for(std::size_t i=0;i<n;++i)
        col[i]=(double(gen())/gen.max()-.5)/std::sqrt(mass.diag[i]);
    for(int iteration=0;iteration<120;++iteration){
        Columns mv(width),w(width),h(width,Column(width));
        for(std::size_t i=0;i<width;++i){
            auto& v=basis[i];
            for(int pass=0;pass<2;++pass)
                for(std::size_t j=0;j<i;++j)accumulate_column(v,-inner(v,mv[j]),basis[j]);
            mv[i]=mass.multiply(v);
            const double norm=std::sqrt(inner(v,mv[i]));
            require(norm>0.&&std::isfinite(norm));
            for(auto& x:v)x/=norm;
            for(auto& x:mv[i])x/=norm;
            w[i]=factor.inverse(mv[i]);
            for(std::size_t j=0;j<=i;++j)h[j][i]=h[i][j]=inner(mv[j],w[i]);
        }
        const auto q=ritz_vectors(std::move(h));
        std::vector<Eigenpair> modes;
        for(std::size_t i=0;i<width;++i){
            auto& u=basis[i];std::fill(u.begin(),u.end(),0.);
            for(std::size_t j=0;j<width;++j)accumulate_column(u,q[i][j],w[j]);
            if(i>=count)continue;
            const auto mu=mass.multiply(u),ku=stiffness.multiply(u);
            const double modal_mass=inner(u,mu),lambda=inner(u,ku)/modal_mass;
            require(lambda>0.&&std::isfinite(lambda));
            // Diagonal stiffness scaling makes the residual independent of
            // the units of nodal translations versus rotations.
            double err=0.,ref=0.;
            for(std::size_t j=0;j<n;++j){
                const double b=lambda*mu[j],r=ku[j]-b;
                err+=r*r/stiffness.diag[j];ref+=b*b/stiffness.diag[j];
            }
            const auto residual=std::sqrt(err/ref);
            if(!(residual<=1.e-7))continue;
            const double largest=*std::ranges::max_element(u,{},[](double x){return std::abs(x);});
            const double normalization=std::copysign(std::sqrt(modal_mass),largest);
            for(double& x:u)x/=normalization;
            modes.push_back({lambda,residual,u});
        }
        if(modes.size()==count){
            std::stable_sort(modes.begin(),modes.end(),[](const auto& a,const auto& b){return a.omega2<b.omega2;});
            return modes;
        }
    }
    throw std::runtime_error("Mode residual exceeds tolerance");
}

void assemble_modes(ModeSet& result,const Mesh& mesh,const Definition& d,double density,unsigned requested,
                    unsigned divisions,double max_angle,HarmonicBasis* harmonic){
    document::validate_truss(d,true);
    require(!has_cables(d)); // Requires a tangent stiffness at the loaded equilibrium.
    require(d.joints.size()==mesh.nodes.size()&&d.sections.size()==mesh.members.size());
    require(std::isfinite(density)&&density>0.&&requested>0&&requested<=24);
    require(divisions>0&&divisions<=64&&max_angle>=.1&&max_angle<=30.);
    for(std::size_t i=0;i<mesh.members.size();++i)
        require(mesh.members[i].a==d.sections[i].first&&mesh.members[i].b==d.sections[i].second);
    result.density_kg_m3=density;
    auto& fine=result.mesh;
    Definition input;
    Stiffness stiffness;
    const unsigned stride=d.frame?6:3;
    std::vector<std::size_t> parent;
    std::vector<std::size_t> first;
    if(d.frame){
        refine_frame(mesh,d,max_angle,divisions,fine,input,first);
        // An end release has a dynamic slope of its own. Duplicate the end
        // locally, then identify its translations with the authored joint
        // in BOTH matrices. Never statically condense a slope with inertia.
        parent.resize(fine.nodes.size());std::iota(parent.begin(),parent.end(),0);
        const auto release=[&](std::size_t& end,unsigned& id){
            if(!input.joints[end].rotation.hinged)return;
            parent.push_back(end);
            fine.nodes.push_back(fine.nodes[end]);
            document::TrussJoint duplicate;
            duplicate.fixed=input.joints[end].fixed;
            input.joints.push_back(duplicate);
            id=unsigned(end=fine.nodes.size()-1);
        };
        for(std::size_t i=0;i<fine.members.size();++i){
            release(fine.members[i].a,input.sections[i].first);
            release(fine.members[i].b,input.sections[i].second);
        }
        for(auto& j:input.joints){j.force_N={};j.rotation.moment_Nmm={};}
        for(auto& s:input.sections)s.temperature={};
        straight_frame(fine,input,&stiffness);
    }else{
        fine=mesh;input=d;
        first.resize(mesh.members.size()+1);std::iota(first.begin(),first.end(),0);
        std::vector<Section> sections;
        std::vector<Condition> conditions;
        for(const auto& s:d.sections)sections.push_back({s.young_MPa,s.area_mm2,{}});
        for(const auto& j:d.joints)conditions.push_back({j.fixed,{}});
        pin_truss(mesh,sections,conditions,&stiffness);
    }
    const auto dofs=stiffness.matrix.size();
    SymmetricRows mass(dofs);
    Column lengths(fine.members.size());
    for(std::size_t i=0;i<mesh.members.size();++i){
        const auto& m=mesh.members[i];
        const double L=member_length(mesh,m);
        for(auto j=first[i];j<first[i+1];++j)lengths[j]=L/double(first[i+1]-first[i]);
    }
    result.mass_kg=consistent_mass(mass,fine,input,density,lengths);
    // Number internal stations first to eliminate short chains before joints.
    std::vector<std::size_t> id(dofs,dofs);
    std::size_t n=0;
    for(auto it=stiffness.free.rbegin();it!=stiffness.free.rend();++it){
        const auto i=*it;
        if(!d.frame||i%6>=3||parent[i/6]==i/6)id[i]=n++;
    }
    if(d.frame)for(auto i:stiffness.free)if(i%6<3)id[i]=id[6*parent[i/6]+i%6];
    const auto reduce=[&](const SymmetricRows& a){
        SymmetricRows rows(n);
        for(std::size_t i=0;i<dofs;++i)if(id[i]!=dofs)
            for(const auto& [j,v]:a[i])if(id[j]!=dofs&&v!=0.)
                rows[std::min(id[i],id[j])][std::max(id[i],id[j])]+=v*((id[i]==id[j]&&i!=j)?2.:1.);
        return rows;
    };
    std::optional<SparseOperator> factor;
    for(const auto& pair:lowest_modes(reduce(stiffness.matrix),reduce(mass),requested,factor)){
        auto& mode=result.modes.emplace_back();
        mode.frequency_Hz=std::sqrt(pair.omega2)/(2.*std::numbers::pi);
        mode.relative_residual=pair.residual;
        mode.translation.resize(fine.nodes.size());
        if(d.frame)mode.rotation.resize(fine.nodes.size());
        for(auto i:stiffness.free){
            auto& values=i%stride<3?mode.translation:mode.rotation;
            values[i/stride][i%3]=pair.shape[id[i]];
        }
    }
    if(!harmonic)return;
    const auto joints=mesh.nodes.size(),stations=fine.nodes.size();
    harmonic->joints=joints;
    // Keep a margin below the truncation boundary. With a complete
    // eigensystem it is safe to show the final resonance and its tail.
    harmonic->limit_Hz=result.modes.back().frequency_Hz*(result.modes.size()==n?1.5:.55);
    harmonic->flexibility=[joints,stations,stride,n,id=std::move(id),factor=std::move(*factor)](std::span<const Vector> forces){
        require(forces.size()==joints);
        Column rhs(n);
        for(std::size_t j=0;j<joints;++j)for(int k=0;k<3;++k){
            const auto i=id[stride*j+k];
            require(std::isfinite(forces[j][k]));
            if(i<n)rhs[i]+=forces[j][k];
        }
        const auto u=factor.inverse(std::move(rhs));
        FrameResult field;
        field.displacement_mm.resize(stations);
        if(stride==6)field.rotation_rad.resize(stations);
        for(std::size_t i=0;i<id.size();++i)if(id[i]<n){
            auto& v=i%stride<3?field.displacement_mm:field.rotation_rad;
            v[i/stride][i%3]=u[id[i]];
        }
        return field;
    };
}
} // namespace

ModeSet natural_modes(const Mesh& mesh,const Definition& d,double density,unsigned requested,
                      unsigned divisions,double max_angle){
    ModeSet result;
    assemble_modes(result,mesh,d,density,requested,divisions,max_angle,nullptr);
    return result;
}

HarmonicBasis harmonic_basis(const Mesh& mesh,const Definition& d,double density){
    HarmonicBasis basis;
    assemble_modes(basis,mesh,d,density,24,6,2.5,&basis);
    return basis;
}
