#include "apex/vehicle.hpp"

namespace apex {
double engine_torque(const VehicleSpec& spec,double rpm) {
    constexpr std::array curve{.46,.65,.85,.97,1.0,.95,.83,.54,0.0};
    const double position=clamp(rpm/spec.max_rpm*8,0,8);
    const auto i=std::min(7,static_cast<int>(position));
    return spec.peak_torque*mix(curve[i],curve[i+1],position-i);
}
double ratio_for(int gear,double final_drive) {
    constexpr double ratios[]{-3.05,0.,3.20,2.17,1.57,1.20,.96,.78};
    return ratios[std::clamp(gear,-1,6)+1]*final_drive;
}
std::array<double,4> distribute_drive(const VehicleSpec& spec,const std::array<Wheel,4>& wheels,double total) {
    std::array<double,4> torque{};
    const double front=spec.drive==Drive::front?1:spec.drive==Drive::rear?0:.47;
    for (int i=0;i<4;i+=2) {
        const double axle=total*(i==0?front:1-front);
        if (axle==0) continue;
        const double split=axle*.5;
        const double speed_difference=wheels[i+1].omega-wheels[i].omega;
        const double coupling=spec.differential==Differential::locked?16:
                              spec.differential==Differential::limited?6:0;
        const double transfer=clamp(speed_difference*coupling,-std::abs(axle)*.43,std::abs(axle)*.43);
        torque[i]=split+transfer;
        torque[i+1]=split-transfer;
    }
    return torque;
}
}
