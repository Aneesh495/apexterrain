#include "apex/vehicle.hpp"
#include "apex/tire_reference.hpp"

namespace apex {
Slip measure_slip(double rim,double along,double across) {
    return {(rim-along)/std::max({2.2,std::abs(along),.75*std::abs(rim)}),
            std::atan2(across,std::max(2.2,std::abs(along)))};
}
TireForce tire_force(const TireQuery& q) {
    if (q.load<=0||q.grip<=0) return {};
    const double cap=q.grip*q.load*std::pow(clamp(q.load/3200.,.22,3.6),-.085);
    const double x=q.ratio*10.6;
    const double y=-(q.angle*8.7+q.camber*.35);
    const double demand=std::hypot(x,y);
    if (demand<1e-12) return {0,0,cap};
    // The fitted variant uses a synthetic normalized force curve, with no road data.
    const double saturation=q.law==TireLaw::brush
        ? 1-std::pow(1-unit(demand/3),3)
        : std::sin(fitted_shape*std::atan(fitted_rate*demand));
    const double scale=cap*saturation/demand;
    return {x*scale,y*scale,cap};
}
}
