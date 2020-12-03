#include "apex/vehicle.hpp"

namespace apex {
namespace {
constexpr double max_angular=1450;
double axle_distance(const VehicleSpec& s,int wheel) {
    return wheel<2?s.wheelbase*(1-s.front_weight):-s.wheelbase*s.front_weight;
}
Vec mount(const VehicleSpec& s,int i) {
    return {(i%2==0?-1:1)*s.track*.5,0,axle_distance(s,i)};
}
Vec inertia(const VehicleSpec& s) {
    return {s.mass*(s.wheelbase*s.wheelbase+.78)/12,
            s.mass*(std::pow(s.wheelbase+1.02,2)+s.track*s.track)/12,
            s.mass*(s.track*s.track+.53)/8};
}
double rotational_energy(Vec omega,Vec inertia) {
    return .5*(inertia.x*omega.x*omega.x+inertia.y*omega.y*omega.y+inertia.z*omega.z*omega.z);
}
double wheel_energy(double omega,double inertia) { return .5*inertia*omega*omega; }
double compound(const Tune& t,Surface material,double wetness) {
    const bool hard=material==Surface::asphalt||material==Surface::curb;
    switch (t.compound) {
    case Compound::road: return hard?mix(1.04,.89,wetness):.87;
    case Compound::gravel: return hard?.92:1.12;
    case Compound::rain: return hard?mix(.94,1.16,wetness):mix(.95,1.08,wetness);
    }
    return 1;
}

void prepare_powertrain(Vehicle& v,const VehicleSpec& s,const Tune& tune,Control c,double dt) {
    const double forward=dot(v.velocity,v.forward());
    const auto old=v.gear;
    if (std::abs(forward)<1.8 && c.reverse && v.gear>=0) v.gear=-1;
    if (v.gear==-1 && !c.reverse && std::abs(forward)<1.05) v.gear=1;
    if (v.gear>0) {
        if (tune.automatic&&v.shift_time<=0) {
            if (v.engine_rpm>s.max_rpm*.84&&v.gear<6) ++v.gear;
            else if (v.engine_rpm<s.max_rpm*.36&&v.gear>1) --v.gear;
        } else if (!tune.automatic) {
            v.gear=std::clamp(v.gear+static_cast<int>(c.shift_up)-static_cast<int>(c.shift_down),1,6);
        }
    }
    if (v.gear!=old) v.shift_time=.16;
    v.shift_time=std::max(0.,v.shift_time-dt);
    const auto driven=[&](int i){return s.drive==Drive::all||(i<2)==(s.drive==Drive::front);};
    double axle_speed{};
    int driven_count{};
    for (int i=0;i<4;++i) if (driven(i)) { axle_speed+=std::abs(v.wheels[i].omega); ++driven_count; }
    const double rpm=std::abs(ratio_for(v.gear,s.final_drive*tune.final_scale))*axle_speed/driven_count*30/pi;
    const double engage=unit(std::abs(forward)/5);
    v.clutch=mix(.54,1.,engage)*(1-unit(v.shift_time/.16));
    const double target=clamp(std::max(rpm,950.+(1-engage)*c.throttle*1450),950.,s.max_rpm*1.08);
    v.engine_rpm=mix(v.engine_rpm,target,1-std::exp(-dt/.09));
    v.throttle_lag=mix(v.throttle_lag,c.throttle,1-std::exp(-dt/.10));
}

void substep(Vehicle& v,const VehicleSpec& s,const Tune& t,Control c,const Track& track,
             double wetness,double dt,bool wake) {
    prepare_powertrain(v,s,t,c,dt);
    const auto before=kinetic_energy(v,s);
    EnergyAudit audit;
    const Vec old_velocity=v.velocity, old_angular=v.angular;
    const Vec fwd=v.forward();
    const Vec local_velocity=v.orientation.inverse(v.velocity);
    const auto speed=v.speed();
    constexpr double rho=1.225;
    const double wake_factor=wake?.89:1.;
    const auto drag=v.velocity*(-.5*rho*s.drag_area*speed*wake_factor);
    const auto lift=up*(-.5*rho*s.lift_area*speed*speed*wake_factor);
    const Vec weight{0,-s.mass*gravity,0};
    Vec force=weight+drag+lift;
    const Vec aero_moment=cross(v.orientation.rotate({0,0,-.14}),lift);
    Vec moment=aero_moment;
    Vec ground_force,ground_moment,barrier_force,barrier_moment;
    double stability_moment=0;
    v.energy.drag+=-dot(v.velocity,drag)*dt;
    const double ratio=ratio_for(v.gear,s.final_drive*t.final_scale);
    const double combustion=engine_torque(s,v.engine_rpm)*v.throttle_lag*(1-v.damage*.55)*(v.fuel>0);
    const double pump=v.engine_rpm>1500?(1-v.throttle_lag)*(.046*s.peak_torque+v.engine_rpm*.002):0;
    v.energy.engine+=combustion*v.engine_rpm*pi/30*dt;
    v.fuel=std::max(0.,v.fuel-(.00024+combustion*v.engine_rpm*pi/30/(.29*32e6))*dt);
    const auto drive=distribute_drive(s,v.wheels,(combustion-pump)*ratio*v.clutch*.91);

    struct Suspension { Vec mount,lever,velocity; Ground ground; double raw{}; };
    std::array<Suspension,4> susp;
    const Vec body_up=v.orientation.rotate(up);
    const double steer_reduction=1/(1+std::abs(local_velocity.z)*.021);
    const auto steer=c.steer*s.steering*steer_reduction;
    unsigned contacts=0;
    for (int i=0;i<4;++i) {
        auto& w=v.wheels[i];
        auto& a=susp[i];
        a.mount=v.position+v.orientation.rotate(mount(s,i));
        a.ground=track.ground(a.mount,wetness);
        w.contact={a.mount.x,a.ground.height,a.mount.z};
        a.lever=w.contact-v.position;
        a.velocity=v.velocity+cross(v.angular,a.lever);
        const double rest=s.cg_height-s.wheel_radius+.10;
        const double extension=dot(a.mount-w.contact,a.ground.normal)-s.wheel_radius;
        w.compression=clamp(rest-extension,0,s.travel);
        w.travel=std::max(0.,extension);
        w.touching=rest>=extension&&dot(body_up,a.ground.normal)>.34;
        if (!w.touching) continue;
        ++contacts;
        const double compression_speed=dot(a.velocity,a.ground.normal);
        const double bump=std::max(0.,rest-extension-s.travel);
        // Spring preload encodes axle CG placement rather than a separate sprung-mass state.
        const double spring=s.spring*t.spring_scale;
        a.raw=w.compression*spring+bump*spring*4-s.damper*compression_speed*(compression_speed>0?.76:1.);
    }
    const double pressure_offset=(t.pressure_kpa-200)/40;
    for (int i=0;i<4;++i) {
        auto& w=v.wheels[i];
        const auto& a=susp[i];
        const double side=i%2==0?-1:1;
        const double roll=s.antiroll*(w.compression-v.wheels[i^1].compression);
        w.load=w.touching?clamp(a.raw+roll,0,s.mass*gravity*1.6):0.;
        w.material=a.ground.surface;
        const double steer_wheel=i<2
            ? std::atan2(std::sin(steer),std::cos(steer)-side*s.track*.5/s.wheelbase*std::sin(steer))+side*s.toe
            : -side*s.toe*.50;
        const auto tire_heading=v.orientation.rotate({std::sin(steer_wheel),0,std::cos(steer_wheel)});
        const auto heading=normalized(tire_heading-a.ground.normal*dot(tire_heading,a.ground.normal));
        const auto across=normalized(cross(a.ground.normal,heading));
        const auto along=dot(a.velocity,heading);
        const auto lateral=dot(a.velocity,across);
        const double old_omega=w.omega;
        const auto prior=measure_slip(old_omega*s.wheel_radius,along,lateral);
        w.abs_active=t.abs&&c.brake>.05&&std::abs(along)>4&&prior.ratio*along<-.16*std::abs(along);
        w.tcs_active=t.tcs&&c.throttle>.19&&prior.ratio*ratio>0&&std::abs(prior.ratio)>.20&&w.load>0;
        const double bias=clamp(s.front_brake+t.brake_bias,.43,.78);
        const double brake_torque=(i<2?bias:1-bias)*s.brakes*c.brake*(w.abs_active?.30:1.);
        const double drive_torque=drive[i]*(w.tcs_active?.48:1.);
        const double omega_before_brake=old_omega+drive_torque/s.wheel_inertia*dt;
        const double free_omega=std::copysign(
            std::max(0.,std::abs(omega_before_brake)-brake_torque/s.wheel_inertia*dt),omega_before_brake);
        const auto measured=measure_slip(free_omega*s.wheel_radius,along,lateral);
        w.slip=measured.ratio;
        w.angle=measured.angle;
        const double relaxation=1-std::exp(-std::max(3.,std::abs(along))*dt/(.33*(1-.12*pressure_offset)));
        const double heat_factor=1-.0015*std::abs(w.temperature-57);
        const bool hard=w.material==Surface::asphalt||w.material==Surface::curb;
        const double footprint=1+(hard?.015:-.075)*pressure_offset-.025*pressure_offset*pressure_offset;
        w.grip=a.ground.grip*compound(t,w.material,wetness)*heat_factor*(1-w.wear*.24)*footprint;
        const double inertial=dt*s.wheel_radius*s.wheel_radius/s.wheel_inertia;
        const double softening=1+relaxation*3.5*w.grip*w.load*inertial/std::max(2.2,std::abs(along));
        w.relaxed_x=mix(w.relaxed_x,w.slip/softening,relaxation);
        w.relaxed_y=mix(w.relaxed_y,w.angle,relaxation);
        if (!w.touching) {
            w.relaxed_x*=.98;
            w.relaxed_y*=.98;
        }
        const double camber=s.camber*side+dot(v.orientation.rotate({1,0,0}),a.ground.normal);
        const auto response=tire_force({t.law,w.load,w.grip,w.relaxed_x,w.relaxed_y,camber});
        w.fx=response.longitudinal;
        w.fy=response.lateral;
        // Bound the reaction to the impulse that consumes the rim/road speed error.
        const double slip_speed=free_omega*s.wheel_radius-along;
        if (w.fx*slip_speed<=0) w.fx=0;
        else w.fx=std::copysign(std::min(std::abs(w.fx),std::abs(slip_speed)/inertial),w.fx);
        const auto unconstrained=free_omega-w.fx*s.wheel_radius/s.wheel_inertia*dt;
        w.omega=clamp(unconstrained,-max_angular,max_angular);
        audit.drive+=drive_torque*dt*(old_omega+omega_before_brake)*.5;
        audit.brakes+=(free_omega-omega_before_brake)*s.wheel_inertia*(free_omega+omega_before_brake)*.5;
        audit.wheel_contact-=w.fx*s.wheel_radius*dt*(free_omega+unconstrained)*.5;
        audit.wheel_limit+=wheel_energy(w.omega,s.wheel_inertia)-wheel_energy(unconstrained,s.wheel_inertia);
        w.rotation=std::remainder(w.rotation+w.omega*dt,2*pi);
        w.hub=a.mount+up*(w.touching?a.ground.height+s.wheel_radius-a.mount.y:-std::min(.15,w.travel));
        const double roll_resistance=w.load*.017*std::tanh(along*.8);
        const auto reaction=a.ground.normal*w.load+heading*(w.fx-roll_resistance)+across*w.fy;
        force+=reaction;
        const auto reaction_moment=cross(a.lever,reaction);
        moment+=reaction_moment;
        ground_force+=reaction;
        ground_moment+=reaction_moment;
        const double dissipation=std::max(0.,w.fx*(w.omega*s.wheel_radius-along)-w.fy*lateral);
        v.energy.tire+=(dissipation+roll_resistance*along)*dt;
        v.energy.brakes+=std::abs(omega_before_brake-free_omega)*s.wheel_inertia*
                         (std::abs(omega_before_brake)+std::abs(free_omega))*.5;
        w.temperature=clamp(w.temperature+(dissipation*.0012*(1-.15*pressure_offset)-(w.temperature-(22-wetness*7))*.29)*dt,10,145);
        w.wear=unit(w.wear+dissipation*dt*2e-9);
    }
    if (t.stability&&contacts>=2&&speed>8) {
        const double target=std::tan(steer)*local_velocity.z/s.wheelbase;
        stability_moment=clamp((target-v.angular.y)*s.mass*.36,-s.mass*1.05,s.mass*1.05);
        moment.y+=stability_moment;
    }
    v.airborne=contacts==0?v.airborne+dt:0;
    const auto bodyground=track.ground(v.position,wetness);
    const double belly=bodyground.height-v.position.y+.26;
    if (belly>0) {
        const double impact=std::max(0.,-dot(v.velocity,bodyground.normal));
        const auto belly_force=bodyground.normal*s.mass*clamp(belly*85+impact*10,0,100);
        force+=belly_force;
        barrier_force+=belly_force;
        v.damage=unit(v.damage+impact*dt*.08);
        v.energy.collision+=impact*impact*s.mass*dt;
    }

    const auto p=track.project(v.position);
    if (p.error>p.point.half_width+9.4 && std::abs(p.lateral)>p.point.half_width+6) {
        const auto toward=right(p.point.tangent)*-std::copysign(1.,p.lateral);
        const double incoming=std::max(0.,-dot(v.velocity,toward));
        const auto barrier=toward*(s.mass*std::min(115.,(p.error-p.point.half_width-9.4)*8+incoming*24));
        force+=barrier;
        const auto wall_moment=cross(v.orientation.rotate({0,-.09,local_velocity.z>0?.45:-.45}),barrier)*.31;
        moment+=wall_moment;
        barrier_force+=barrier;
        barrier_moment+=wall_moment;
        v.damage=unit(v.damage+incoming*dt*.032);
        v.energy.collision+=incoming*length(barrier)*dt;
    }
    const auto acceleration=force/s.mass;
    v.a_long=dot(acceleration,fwd);
    v.a_lat=dot(acceleration,v.orientation.rotate({1,0,0}));
    v.velocity+=acceleration*dt;
    v.position+=v.velocity*dt;
    const auto I=inertia(s);
    const auto w=v.orientation.inverse(v.angular);
    const auto angular_momentum=Vec{I.x*w.x,I.y*w.y,I.z*w.z};
    const auto gyroscopic=-cross(w,angular_momentum);
    const auto torque=v.orientation.inverse(moment)+gyroscopic;
    v.angular+=v.orientation.rotate({torque.x/I.x,torque.y/I.y,torque.z/I.z})*dt;
    const auto mid_velocity=(old_velocity+v.velocity)*.5;
    const auto mid_angular=(old_angular+v.angular)*.5;
    const auto work=[&](Vec applied_force,Vec applied_moment) {
        return dt*(dot(applied_force,mid_velocity)+dot(applied_moment,mid_angular));
    };
    audit.gravity=work(weight,{});
    audit.aero=work(drag+lift,aero_moment);
    audit.ground=work(ground_force,ground_moment);
    audit.stability=work({},{0,stability_moment,0});
    audit.barrier=work(barrier_force,barrier_moment);
    audit.integration=dt*dot(gyroscopic,v.orientation.inverse(mid_angular));
    const auto pre_damping=rotational_energy(v.orientation.inverse(v.angular),I);
    v.angular=v.angular*std::exp(-dt*.42);
    const auto pre_rotation=rotational_energy(v.orientation.inverse(v.angular),I);
    audit.angular_damping=pre_rotation-pre_damping;
    v.orientation=v.orientation.integrate(v.angular,dt);
    audit.integration+=rotational_energy(v.orientation.inverse(v.angular),I)-pre_rotation;
    auto& sum=v.audit;
    sum.absolute_error+=std::abs((kinetic_energy(v,s)-before)-audit.work());
    sum.drive+=audit.drive;
    sum.brakes+=audit.brakes;
    sum.wheel_contact+=audit.wheel_contact;
    sum.wheel_limit+=audit.wheel_limit;
    sum.gravity+=audit.gravity;
    sum.aero+=audit.aero;
    sum.ground+=audit.ground;
    sum.stability+=audit.stability;
    sum.barrier+=audit.barrier;
    sum.angular_damping+=audit.angular_damping;
    sum.integration+=audit.integration;
}
}

double EnergyAudit::work() const {
    return drive+brakes+wheel_contact+wheel_limit+gravity+aero+ground+stability+barrier+
           angular_damping+integration+pair+recovery;
}
double kinetic_energy(const Vehicle& v,const VehicleSpec& s) {
    double energy=.5*s.mass*dot(v.velocity,v.velocity)+rotational_energy(v.orientation.inverse(v.angular),inertia(s));
    for (const auto& w:v.wheels) energy+=wheel_energy(w.omega,s.wheel_inertia);
    return energy;
}

Vehicle place_vehicle(const VehicleSpec& s,const Track& track,double distance,double offset,double wetness) {
    const auto p=track.at(distance);
    const auto tangent=normalized(flat(p.tangent));
    const auto center=p.center+right(tangent)*offset;
    const auto terrain=track.ground(center,wetness);
    const auto pitch=-std::asin(clamp(p.tangent.y,-1,1));
    const auto roll=p.bank;
    Vehicle v;
    v.position={center.x,terrain.height+s.cg_height,center.z};
    v.orientation=Quaternion::yaw(std::atan2(tangent.x,tangent.z))*
                  Quaternion::axis({1,0,0},pitch)*Quaternion::axis({0,0,1},roll);
    v.fuel=s.tank;
    for (int i=0;i<4;++i) v.wheels[i].hub=v.position+v.orientation.rotate(mount(s,i));
    return v;
}
void step_vehicle(Vehicle& v,const VehicleSpec& s,const Tune& t,Control c,const Track& track,
                  double wetness,double dt,int count,bool wake) {
    if (!(dt>0&&dt<=.1&&count>=1&&count<=8)) return;
    c.throttle=unit(c.throttle);
    c.brake=unit(c.brake);
    c.steer=clamp(c.steer,-1,1);
    for (int i=0;i<count;++i) {
        substep(v,s,t,c,track,wetness,dt/count,wake);
        c.shift_up=c.shift_down=false;
    }
}
bool resolve_vehicles(Vehicle& a,const VehicleSpec& sa,Vehicle& b,const VehicleSpec& sb) {
    const auto delta=flat(b.position-a.position);
    const auto distance=planar(delta);
    if (distance>=2.18||std::abs(a.position.y-b.position.y)>1.3) return false;
    const auto normal=normalized(delta,{1,0,0});
    const double closing=dot(a.velocity-b.velocity,normal);
    if (closing<=0) return false;
    const double inv_mass=1/sa.mass+1/sb.mass;
    const double impulse=closing*1.06/inv_mass;
    const auto old_a=a.velocity, old_b=b.velocity;
    a.velocity-=normal*(impulse/sa.mass);
    b.velocity+=normal*(impulse/sb.mass);
    a.audit.pair-=impulse*dot(normal,(old_a+a.velocity)*.5);
    b.audit.pair+=impulse*dot(normal,(old_b+b.velocity)*.5);
    const double loss=.5*closing*closing/inv_mass*(1-.06*.06);
    a.energy.collision+=loss*.5;
    b.energy.collision+=loss*.5;
    a.damage=unit(a.damage+loss/130000);
    b.damage=unit(b.damage+loss/130000);
    return true;
}
bool finite(const Vehicle& v) {
    if (!(finite(v.position)&&finite(v.velocity)&&finite(v.angular)&&finite(v.forward())&&
          std::isfinite(v.engine_rpm)&&std::isfinite(v.fuel)&&std::isfinite(v.damage))) return false;
    for (const auto& w:v.wheels)
        if (!(finite(w.hub)&&std::isfinite(w.omega)&&std::isfinite(w.load)&&std::isfinite(w.fx)&&std::isfinite(w.fy)))
            return false;
    return true;
}
}
