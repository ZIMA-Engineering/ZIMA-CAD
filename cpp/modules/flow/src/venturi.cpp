#include <zima/flow/venturi.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace zima::flow {
namespace {
constexpr double pi = std::numbers::pi;

void unit(double value) {
    if (!(value >= 0. && value <= 1.)) throw std::invalid_argument("Venturi coordinate");
}

void validate(OperatingPoint op) {
    for (double v : {op.diameter_m, op.inlet_m_s, op.density_kg_m3})
        if (!(std::isfinite(v) && v > 0.)) throw std::invalid_argument("Venturi input");
}

// The structured mesh is numbered radially first. Eliminate the prescribed
// values before factorization and keep only the upper band of the SPD matrix.
struct Band {
    int width;
    std::vector<double> matrix, rhs;

    Band(int size, int width) : width(width), matrix(size * width), rhs(size) {}
    double* row(int i) { return matrix.data() + i * width; }

    void solve() {
        const int count = static_cast<int>(rhs.size());
        for (int i = 0; i < count; ++i) {
            const double* a = row(i);
            if (!(a[0] > 0.)) throw std::runtime_error("Venturi factorization");
            const int end = std::min(width, count - i);
            for (int j = 1; j < end; ++j) {
                if (a[j] == 0.) continue;
                const double factor = a[j] / a[0];
                double* b = row(i+j);
                for (int k = j; k < end; ++k) b[k-j] -= factor * a[k];
                rhs[i+j] -= factor * rhs[i];
            }
        }
        for (int i = count - 1; i >= 0; --i) {
            const double* a = row(i);
            for (int j = 1; j < std::min(width, count-i); ++j) rhs[i] -= a[j]*rhs[i+j];
            rhs[i] /= a[0];
        }
    }
};

struct Interpolation { double value, derivative; };

Interpolation hermite(double a, double b, double da, double db, double t) {
    const double c = 3.*(b-a)-2.*da-db, d = da+db-2.*(b-a);
    return {a+t*(da+t*(c+t*d)), da+t*(2.*c+t*3.*d)};
}

template<class Value>
Interpolation interpolate(int i, int last, double t, bool even, Value at) {
    const double a = at(i), b = at(i+1);
    const double da = i ? .5*(b-at(i-1)) : (even ? 0. : .5*(4.*b-3.*a-at(2)));
    const double db = i+1 < last ? .5*(at(i+2)-a) : .5*(3.*b-4.*a+at(i-1));
    return hermite(a,b,da,db,t);
}
} // namespace

// Straight inlet, cosine contraction, straight throat, cosine diffuser and
// straight outlet. All dimensions normalized by inlet radius.
double Venturi::radius_ratio(double x) const {
    unit(x);
    const double z = x*length_in_radii;
    if (z <= 3. || z >= 17.) return 1.;
    if (z >= 7. && z <= 9.) return ratio_;
    const double t = z < 7. ? (z-3.)/4. : (17.-z)/8.;
    return 1.-.5*(1.-ratio_)*(1.-std::cos(pi*t));
}

double Venturi::slope(double x) const {
    const double z = x*length_in_radii;
    if (z <= 3. || z >= 17. || (z >= 7. && z <= 9.)) return 0.;
    const double length = z < 7. ? 4. : -8.;
    const double t = z < 7. ? (z-3.)/4. : (17.-z)/8.;
    return -.5*(1.-ratio_)*pi*std::sin(pi*t)/length;
}

Venturi::Venturi(double throat_ratio, unsigned resolution) : ratio_(throat_ratio), n_(resolution) {
    if (!(ratio_ >= .25 && ratio_ <= 1.) || n_ < 4 || n_ > 64)
        throw std::invalid_argument("Venturi geometry or resolution");
    const int n = static_cast<int>(n_), nx = n*int(length_in_radii);
    field_.assign((nx+1)*(n+1),1.);
    if (ratio_ == 1.) return;

    // Normalized Stokes stream function Psi = r^2 W. Irrotationality
    // becomes div(r^3 grad W) = 0, regular on the axis. Boundary data are
    // W = 1 at each end and W = 1/R^2 on the wall (constant total flux).
    // Solve for W-1 with bilinear elements on (z,eta), r = eta R(z).
    Band band((nx-1)*n, n+2);
    constexpr double q = .38729833462074168852;
    constexpr double points[] = {.5-q,.5,.5+q}, weights[] = {5./18,8./18,5./18};
    const auto index = [=](int i,int j) {
        return !i || i == nx || j == n ? -1 : (i-1)*n+j;
    };
    for (int i = 0; i < nx; ++i) {
        const double left = radius_ratio(double(i)/nx), right = radius_ratio(double(i+1)/nx);
        const double bc[] = {0.,0.,1./(left*left)-1.,1./(right*right)-1.};
        for (int a = 0; a < 3; ++a) {
            const double s = points[a], x = (i+s)/nx;
            const double R = radius_ratio(x), dz = slope(x);
            for (int j = 0; j < n; ++j) {
                const int id[] = {index(i,j),index(i+1,j),index(i,j+1),index(i+1,j+1)};
                for (int b = 0; b < 3; ++b) {
                    const double t = points[b], eta = (j+t)/n;
                    const double weight = weights[a]*weights[b]*eta*eta*eta*R*R;
                    const double ds[] = {t-1.,1.-t,-t,t}, dt[] = {s-1.,-s,1.-s,s};
                    double grad[4];
                    for (int k = 0; k < 4; ++k) grad[k] = R*ds[k]-eta*dz*dt[k];
                    for (int k = 0; k < 4; ++k) {
                        if (id[k] < 0) continue;
                        for (int l = 0; l < 4; ++l) {
                            const double v = weight*(grad[k]*grad[l]+dt[k]*dt[l]);
                            if (id[l] >= id[k]) band.row(id[k])[id[l]-id[k]] += v;
                            else if (id[l] < 0 && j == n-1) band.rhs[id[k]] -= v*bc[l];
                        }
                    }
                }
            }
        }
    }
    band.solve();
    // Interpolate F = R^2 W so Psi = eta^2 F stays exactly constant on
    // the true curved wall, even between stations and at both transitions.
    for (int i = 1; i < nx; ++i) {
        const double R = radius_ratio(double(i)/nx);
        for (int j = 0; j < n; ++j) field_[i*(n+1)+j] = R*R*(1.+band.rhs[index(i,j)]);
    }
}

Venturi::Field Venturi::field(double x, double eta) const {
    unit(x);
    unit(eta);
    const int n = static_cast<int>(n_), nx = n*int(length_in_radii);
    const int i = std::min(int(x*nx),nx-1), j = std::min(int(eta*n),n-1);
    // Four radial interpolants, including one-sided end tangents.
    const int start = std::clamp(i-1,0,nx-3);
    Interpolation values[4];
    for (int k = 0; k < 4; ++k)
        values[k] = interpolate(j,n,eta*n-j,true,[&](int r){return field_[(start+k)*(n+1)+r];});
    const auto f = interpolate(i,nx,x*nx-i,false,[&](int l){return values[l-start].value;});
    const auto d = interpolate(i,nx,x*nx-i,false,[&](int l){return values[l-start].derivative;});
    return {f.value, f.derivative*n, d.value*n};
}

double Venturi::volume_m3_s(OperatingPoint op) const {
    validate(op);
    return pi*.25*op.diameter_m*op.diameter_m*op.inlet_m_s;
}

double Venturi::mean_speed(double x, OperatingPoint op) const {
    validate(op);
    const double r = radius_ratio(x);
    return op.inlet_m_s/(r*r);
}

Sample Venturi::sample(double x, double eta, OperatingPoint op) const {
    validate(op);
    const double R = radius_ratio(x);
    const auto [f,dx,dr] = field(x,eta);
    const double u = op.inlet_m_s*(f+.5*eta*dr)/(R*R);
    const double v = eta*(slope(x)*u-.5*op.inlet_m_s*dx/R);
    const double speed = std::hypot(u,v);
    return {u,v,speed,.5*op.density_kg_m3*(op.inlet_m_s-speed)*(op.inlet_m_s+speed),eta*eta*f};
}

double Venturi::streamline(double x, double flux_fraction) const {
    unit(x);
    unit(flux_fraction);
    if (flux_fraction == 0. || flux_fraction == 1.) return flux_fraction;
    double eta = std::sqrt(flux_fraction);
    double lo = 0., hi = 1.;
    for (int i = 0; i < 50; ++i) {
        const auto [f,dx,dr] = field(x,eta);
        const double residual = eta*eta*f-flux_fraction;
        if (std::abs(residual) < 1.e-13*flux_fraction) return eta;
        if (residual < 0.) lo = eta;
        else hi = eta;
        const double next = eta-residual/(eta*(2.*f+eta*dr));
        eta = next > lo && next < hi ? next : .5*(lo+hi);
    }
    throw std::runtime_error("Venturi streamline");
}
} // namespace zima::flow
