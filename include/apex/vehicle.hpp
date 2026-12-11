#pragma once
#include "apex/track.hpp"
#include <array>
#include <span>

namespace apex {
enum class Drive { front, rear, all };
enum class Differential { open, limited, locked };
enum class Compound { road, gravel, rain };
enum class TireLaw { brush, fitted };

struct VehicleSpec {
    std::string_view id,name;
    Drive drive;
    Differential differential;
    double mass,wheelbase,track,front_weight,cg_height,wheel_radius,wheel_inertia;
    double spring,damper,travel,antiroll,steering,camber,toe;
    double peak_torque,max_rpm,final_drive,brakes,front_brake,drag_area,lift_area,tank;
    unsigned paint;
};
inline constexpr std::size_t preview_vehicle_count=8, vehicle_count=12;
std::span<const VehicleSpec> vehicles();
std::string_view drive_name(Drive);
std::string_view compound_name(Compound);
struct Tune {
    Compound compound{Compound::road};
    TireLaw law{TireLaw::brush};
    double brake_bias{}, spring_scale{1}, final_scale{1};
    bool abs{true},tcs{true}, automatic{true}, stability{false};
    double pressure_kpa{200};
    void cycle_pressure() { pressure_kpa=pressure_kpa>=240?160:std::min(pressure_kpa+10,240.); }
    bool operator==(const Tune&) const = default;
};
struct Control {
    double throttle{}, brake{}, steer{};
    bool reverse{}, shift_up{}, shift_down{}, recover{}, service{};
};
struct Wheel {
    double omega{}, rotation{}, compression{}, load{}, slip{}, angle{}, fx{}, fy{}, grip{};
    double relaxed_x{},relaxed_y{}, temperature{22}, wear{}, travel{};
    Vec contact,hub;
    Surface material{Surface::grass};
    bool touching{}, abs_active{}, tcs_active{};
};
struct EnergyAudit {
    double drive{},brakes{},wheel_contact{},wheel_limit{};
    double gravity{},aero{},ground{},stability{},barrier{};
    double angular_damping{},integration{},pair{},recovery{};
    double absolute_error{};
    double work() const;
};
struct Energy {
    double engine{},brakes{},drag{},tire{},collision{};
};
struct Vehicle {
    Vec position,velocity,angular;
    Quaternion orientation;
    std::array<Wheel,4> wheels;
    double engine_rpm{950},throttle_lag{}, clutch{}, fuel{}, damage{}, a_long{}, a_lat{};
    double shift_time{}, airborne{};
    int gear{1};
    Energy energy;
    EnergyAudit audit;
    double speed() const { return length(velocity); }
    Vec forward() const { return orientation.rotate({0,0,1}); }
};
struct Slip {
    double ratio{},angle{};
};
struct TireForce {
    double longitudinal{},lateral{},limit{};
};
struct TireQuery {
    TireLaw law;
    double load,grip,ratio,angle,camber;
};
Slip measure_slip(double spin_speed,double forward_speed,double lateral_speed);
TireForce tire_force(const TireQuery&);
double engine_torque(const VehicleSpec&,double rpm);
double ratio_for(int gear,double final_drive);
std::array<double,4> distribute_drive(const VehicleSpec&,const std::array<Wheel,4>&,double torque);
Vehicle place_vehicle(const VehicleSpec&,const Track&,double s,double offset,double wetness);
void step_vehicle(Vehicle&,const VehicleSpec&,const Tune&,Control,const Track&,double wetness,
                  double dt=tick_seconds,int substeps=2,bool traffic_wake=false);
bool resolve_vehicles(Vehicle&,const VehicleSpec&,Vehicle&,const VehicleSpec&);
double kinetic_energy(const Vehicle&,const VehicleSpec&);
bool finite(const Vehicle&);
}
