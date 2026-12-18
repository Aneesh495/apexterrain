#include "apex/storage.hpp"
#include "contact_reference.hpp"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace apex;
int passes{},failures{};
void check(std::string_view name,bool result) {
    std::cout<<(result?"PASS ":"FAIL ")<<name<<'\n';
    result?++passes:++failures;
}
bool near(double actual,double expected,double tolerance) { return std::abs(actual-expected)<=tolerance; }
Track fixture(Surface left=Surface::asphalt,Surface right=Surface::asphalt,double grade=0,double bank=0) {
    Course c{"fixture","Analytic straight","test",false,0,0,{}};
    for (int i=0;i<5;++i) c.nodes.push_back({{0,grade*140*i,140.*i},10.,bank,left,right});
    return Track(c);
}
void spin(Vehicle& v,const VehicleSpec& s,double speed) {
    v.velocity={0,0,speed};
    for (auto& w:v.wheels) w.omega=speed/s.wheel_radius;
}
double total_load(const Vehicle& v) {
    double load=0;
    for (const auto& w:v.wheels) load+=w.load;
    return load;
}
double integration_error(int substeps,const Track& track,const VehicleSpec& s) {
    auto v=place_vehicle(s,track,75,0,0);
    v.position.y+=40;
    for (int i=0;i<60;++i) step_vehicle(v,s,{},Control{},track,0,tick_seconds,substeps);
    const double drop=v.position.y-(s.cg_height+40);
    return std::abs(drop+gravity*.125);
}
void contact_references(const Track& track,VehicleSpec s) {
    s.front_weight=.5;
    s.antiroll=s.camber=s.toe=s.drag_area=s.lift_area=0;
    const double contact_height=s.cg_height+.10, drop=.08;
    const double duration=22*tick_seconds;
    const auto exact=reference::landing(duration,drop,contact_height,gravity,s.mass,4*s.spring,4*s.damper);
    const auto land=[&](int substeps) {
        auto car=place_vehicle(s,track,75,0,0);
        car.position.y=contact_height+drop;
        for (int i=0;i<22;++i) step_vehicle(car,s,{},Control{},track,0,tick_seconds,substeps);
        return car;
    };
    const auto coarse=land(2),fine=land(8);
    const auto height_error=std::abs(fine.position.y-exact.height);
    const auto speed_error=std::abs(fine.velocity.y-exact.velocity);
    std::cout<<"REF landing_height_error_m="<<height_error<<" landing_speed_error_mps="<<speed_error<<'\n';
    check("flat landing matches the closed-form compression phase",height_error<.0015&&speed_error<.020&&total_load(fine)>0);
    check("landing height converges under smaller steps",height_error<std::abs(coarse.position.y-exact.height));

    auto wall=place_vehicle(s,track,90,18.9,0);
    wall.position.y+=.55;
    wall.velocity={52,0,0};
    const double hit_time=(19.4-18.9)/52;
    const double remaining=12*tick_seconds-hit_time;
    const double expected_speed=52-115*remaining;
    const double expected_x=19.4+52*remaining-115*remaining*remaining*.5;
    const auto before=kinetic_energy(wall,s);
    for (int i=0;i<12;++i) step_vehicle(wall,s,{},Control{},track,0,tick_seconds,8);
    std::cout<<"REF wall_position_error_m="<<std::abs(wall.position.x-expected_x)
             <<" wall_speed_error_mps="<<std::abs(wall.velocity.x-expected_speed)<<'\n';
    check("high-speed wall encounter matches a piecewise analytic reference",
          near(wall.position.x,expected_x,.012)&&near(wall.velocity.x,expected_speed,.125)&&wall.damage>0);
    check("barrier work closes the impact balance",wall.audit.barrier<0&&
          near(kinetic_energy(wall,s)-before,wall.audit.work(),1e-6));
}
void physics() {
    const auto s=vehicles()[0];
    const auto track=fixture();
    contact_references(track,s);
    check("right-handed basis",dot(cross({1,0,0},up),{0,0,1})==1);
    check("positive yaw turns right",Quaternion::yaw(pi/2).rotate({0,0,1}).x>.99999);
    check("quaternion inverse",length(Quaternion::yaw(.7).inverse(Quaternion::yaw(.7).rotate({4,2,1}))-Vec{4,2,1})<1e-12);
    auto v=place_vehicle(s,track,75,0,0);
    for (int i=0;i<720;++i) step_vehicle(v,s,{},Control{},track,0);
    const auto load=total_load(v);
    check("static vertical force",near(load,s.mass*gravity,s.mass*gravity*.002));
    check("static front reaction",near((v.wheels[0].load+v.wheels[1].load)/load,s.front_weight,.006));
    check("static mirror load",near(v.wheels[0].load,v.wheels[1].load,5));
    check("static motion bounded",planar(v.velocity)<.12);
    auto airborne=v;
    airborne.position.y+=10;
    step_vehicle(airborne,s,{},Control{},track,0);
    check("airborne zero load and retained vertical velocity",total_load(airborne)==0&&airborne.velocity.y<-.075);
    const auto e1=integration_error(1,track,s),e2=integration_error(2,track,s),e4=integration_error(4,track,s);
    check("ballistic integration convergence",e4<e2&&e2<e1&&e1<.040);
    double u=0;
    for (int n:{1,2,4,8}) {
        const auto e=integration_error(n,track,s);
        if (u) check("substep sweep reduces position error "+std::to_string(n),e<u);
        u=e;
    }
    auto braking=v;
    spin(braking,s,25);
    for (int i=0;i<50;++i) step_vehicle(braking,s,{},Control{0,1,0},track,0);
    check("brakes lower speed",braking.speed()<24);
    check("brake work positive",braking.energy.brakes>5000&&braking.energy.engine<1);
    const double lf=braking.wheels[0].load+braking.wheels[1].load;
    const double expected=s.mass*gravity*s.front_weight+s.mass*std::abs(braking.a_long)*s.cg_height/s.wheelbase;
    check("braking load transfer direction",lf>s.mass*gravity*s.front_weight+180);
    check("brake pitch close to quasi-static estimate",near(lf,expected,700));
    auto turning=v;
    spin(turning,s,17);
    for (int i=0;i<120;++i) step_vehicle(turning,s,{},Control{.18,0,.25},track,0);
    check("positive steering lateral response",turning.position.x>v.position.x+.6&&turning.angular.y>.08);
    check("turning loads outer wheels",turning.wheels[0].load+turning.wheels[2].load>turning.wheels[1].load+turning.wheels[3].load+100);
    const auto split=fixture(Surface::asphalt,Surface::gravel);
    auto split_car=place_vehicle(s,split,65,0,.7);
    spin(split_car,s,26);
    for (int i=0;i<22;++i) step_vehicle(split_car,s,{},Control{0,1,0},split,.7);
    check("split mu distinguishes contact patches",split_car.wheels[0].grip>split_car.wheels[1].grip+.06);
    check("split mu vehicle stays finite",finite(split_car)&&split_car.speed()<26);
    const auto ramp=fixture(Surface::asphalt,Surface::asphalt,0,.11);
    auto zero_roll=s, stiff_roll=s;
    zero_roll.antiroll=0;stiff_roll.antiroll=14500;
    auto soft=place_vehicle(zero_roll,ramp,55,0,0);
    soft.orientation={};
    auto stiff=soft;
    step_vehicle(soft,zero_roll,{},Control{},ramp,0,tick_seconds,1);
    step_vehicle(stiff,stiff_roll,{},Control{},ramp,0,tick_seconds,1);
    check("antiroll transfers one-tick axle load",std::abs(stiff.wheels[0].load-stiff.wheels[1].load)>
          std::abs(soft.wheels[0].load-soft.wheels[1].load)+500);
    auto curb=place_vehicle(s,track,85,8.9,0);
    for (int i=0;i<60;++i) step_vehicle(curb,s,{},Control{.35,0,.33},track,0);
    check("curb traversal stays finite and respects bump travel",finite(curb)&&std::ranges::all_of(
          curb.wheels,[&](const Wheel& w){return w.compression>=0&&w.compression<=s.travel;}));
    auto driven=place_vehicle(vehicles()[7],track,40,0,1);
    bool traction_pulse=false;
    for (int i=0;i<125;++i) {
        step_vehicle(driven,vehicles()[7],{},Control{1,0,0},track,1);
        for (const auto& w:driven.wheels) traction_pulse|=w.tcs_active;
    }
    check("wet launch exercises TCS and positive engine work",traction_pulse&&driven.energy.engine>1000&&
          driven.fuel<vehicles()[7].tank&&driven.energy.tire>0&&driven.energy.drag>0);
    check("driven wheel work and chassis work close the launch balance",
          driven.audit.drive>0&&driven.audit.aero<0&&driven.audit.absolute_error<1e-6&&
          near(kinetic_energy(driven,vehicles()[7]),driven.audit.work(),1e-6));
    auto dragcar=place_vehicle(s,track,55,0,0);
    dragcar.position.y+=40;
    spin(dragcar,s,40);
    step_vehicle(dragcar,s,{},Control{},track,0,tick_seconds,1);
    check("analytic first-tick aero loss",near(dragcar.energy.drag,.5*1.225*s.drag_area*40*40*40*tick_seconds,1e-9));
    auto reverse=place_vehicle(s,track,60,0,0);
    for (int i=0;i<240;++i) step_vehicle(reverse,s,{},Control{.75,0,0,true},track,0);
    check("physical reverse",reverse.gear==-1&&reverse.velocity.z<-.8);
    auto no_assist=v, assisted=v;
    spin(no_assist,s,26);spin(assisted,s,26);
    bool pulses=false;
    Tune unassisted;unassisted.abs=false;unassisted.tcs=false;
    for (int i=0;i<120;++i) {
        step_vehicle(assisted,s,{},Control{0,1,0},track,.8);
        step_vehicle(no_assist,s,unassisted,Control{0,1,0},track,.8);
        for (const auto& w:assisted.wheels) pulses|=w.abs_active;
    }
    check("ABS pulse affects wheel evolution",pulses&&std::abs(assisted.wheels[0].omega-no_assist.wheels[0].omega)>.2);
    check("signed reverse slip",measure_slip(-10,-8,0).ratio<0&&measure_slip(10,8,0).ratio>0);
    check("small-speed regularization",near(measure_slip(.01,0,.01).ratio,.01/2.2,1e-12));
    check("locked forward and reverse sign",measure_slip(0,20,0).ratio==-1&&measure_slip(0,-20,0).ratio==1);
    bool circles=true;
    for (const auto law:{TireLaw::brush,TireLaw::fitted})
        for (double load_raw:{500.,1500.,3200.,6800.,12000.})
            for (double slip:{-1.5,-.3,0.,.3,1.5})
                for (double angle:{-.8,-.3,0.,.3,.8}) {
                    const auto force=tire_force({law,load_raw,.81,slip,angle,0});
                    const auto capacity=.81*load_raw*std::pow(clamp(load_raw/3200.,.22,3.6),-.085);
                    circles&=std::hypot(force.longitudinal,force.lateral)<=capacity+1e-8;
                }
    check("combined friction envelope over 250 points",circles);
    check("zero load and zero grip produce no force",tire_force({TireLaw::brush,0,1,.2,.4,0}).longitudinal==0&&
          tire_force({TireLaw::fitted,1600,0,.2,.4,0}).lateral==0);
    check("tire force reverses with longitudinal slip",tire_force({TireLaw::brush,3200,1,-.05,0,0}).longitudinal<0);
    check("fast tire load is sublinear",tire_force({TireLaw::brush,6400,1,1,0,0}).limit<6400);
    check("different nonlinear laws",std::abs(tire_force({TireLaw::brush,3200,1,.08,.03,0}).longitudinal-
          tire_force({TireLaw::fitted,3200,1,.08,.03,0}).longitudinal)>100);
    check("asphalt grip decreases in rain",surface_grip(Surface::asphalt,1)<surface_grip(Surface::asphalt,0));
    check("gravity normal and grade",near(fixture(Surface::asphalt,Surface::asphalt,.1).ground({0,0,170},0).normal.z,
          -.1/std::sqrt(1.01),.005));
    check("bank raises right side",near(fixture(Surface::asphalt,Surface::asphalt,0,.1).ground({5,0,70},0).height,
          5*std::tan(.1),.003));
    check("curb and gravel are distinct",track.ground({10.4,0,100},0).surface==Surface::curb&&
          track.ground({13,0,100},0).surface==Surface::gravel);
    check("engine limiter",engine_torque(s,s.max_rpm)==0&&engine_torque(s,s.max_rpm*.5)==s.peak_torque);
    check("reverse/neutral/forward ratios",ratio_for(-1,4)<0&&ratio_for(0,4)==0&&ratio_for(2,4)<ratio_for(1,4));
    auto wheels=v.wheels;
    wheels[0].omega=1;wheels[1].omega=75;
    const auto front=distribute_drive(s,wheels,100);
    const auto locked=distribute_drive(vehicles()[5],wheels,100);
    check("open front differential preserves equal drive",front[0]==50&&front[1]==50&&front[2]==0);
    check("locked driveline sends torque to slow contact",locked[0]>locked[1]&&
          near(locked[0]+locked[1]+locked[2]+locked[3],100,1e-10));
    auto a=place_vehicle(s,track,20,0,0);
    auto b=place_vehicle(s,track,21.6,0,0);
    a.velocity={0,0,10};
    resolve_vehicles(a,s,b,s);
    check("pair work reconciles both kinetic energies",
          near(a.audit.pair+b.audit.pair,kinetic_energy(a,s)+kinetic_energy(b,s)-.5*s.mass*100,1e-7));
    check("collision momentum",near(a.velocity.z+b.velocity.z,10,1e-12));
    check("collision dissipates kinetic energy",a.damage>0&&b.energy.collision>0&&
          a.velocity.z*a.velocity.z+b.velocity.z*b.velocity.z<100);
    const auto& g=track.gates().front();
    double fraction{};
    check("swept checkpoint interpolation",track.crosses(g,g.center-g.tangent*2,g.center+g.tangent,&fraction)&&near(fraction,2./3,1e-12));
    check("reject reverse and off-width checkpoint",!track.crosses(g,g.center+g.tangent,g.center-g.tangent)&&
          !track.crosses(g,g.center+Vec{14,0,-2},g.center+Vec{14,0,2}));
}
void inputs() {
    Settings settings;
    const std::array<float,6> gamepad{.5f,0,0,0,-1,1};
    auto normal=analog_control(settings,gamepad);
    check("standard gamepad uses centered steering and independent triggers",
          near(normal.steer,(.5-.13)/.87,1e-12)&&normal.throttle==1&&normal.brake==0);
    settings.steer_axis=2;settings.throttle_axis=1;settings.brake_axis=0;
    settings.invert_steer=true;settings.invert_throttle=true;
    check("disabled wheel mapping leaves the standard gamepad unchanged",analog_control(settings,gamepad).throttle==1);
    settings.wheel=true;
    const std::array<float,3> wheel{-1,-1,.7f};
    auto inverted=analog_control(settings,wheel);
    check("wheel mapping inverts steering and throttle without applying brake",
          inverted.steer<-.60&&inverted.throttle==1&&inverted.brake==0);
    const std::array<float,1> incomplete{std::numeric_limits<float>::quiet_NaN()};
    auto missing=analog_control(settings,incomplete);
    check("missing and nonfinite axes stay neutral",missing.throttle==0&&missing.brake==0&&missing.steer==0);
}
void integration(const std::filesystem::path& tmp) {
    const auto tracks=load_tracks(asset_root()/"tracks");
    check("expanded content inventory",tracks.size()==24&&vehicles().size()==12&&events().size()==36);
    check("preview rounds preserve track identities",std::ranges::all_of(preview_events(),[&](const Event& e){
        return events()[preview_round(static_cast<std::size_t>(&e-preview_events().data()))].track==e.track;
    }));
    int clean{};
    for (const auto& track:tracks) {
        Race r(track,{Format::trial,1,1,track.course().rain,.57,63,false},2,Tune{Compound::rain});
        while (!r.done()&&r.tick()<30000) r.step({},true);
        clean+=r.player().outcome==Outcome::finished&&r.player().sectors.size()==6&&r.player().penalty==0;
    }
    check("all courses have clean time trials",clean==24);
    const auto& t=tracks.front();
    const auto& snow=track_by_id(tracks,"hoarfrost");
    check("snow has a distinct wet traction limit",
          surface_grip(Surface::snow,.8)<surface_grip(Surface::gravel,.8));
    auto standing=Race(t,{Format::trial,1,1,0,.57,1,false},0);
    auto flying=Race(t,{.format=Format::trial,.start=Start::flying},0);
    check("flying start sets translational and wheel launch speed",
          standing.player().vehicle.speed()==0&&near(flying.player().vehicle.speed(),12,1e-10)&&
          near(flying.player().vehicle.wheels[0].omega*vehicles()[0].wheel_radius,12,1e-10));
    Race rain(snow,{.format=Format::trial,.wetness=.2,.final_wetness=.8},0);
    while (rain.tick()<3960) rain.step();
    check("weather reaches midpoint on the race clock",near(rain.wetness(),.5,1e-10));
    auto regular=place_vehicle(vehicles()[9],snow,35,0,.70);
    auto soft=regular;
    auto low=Tune{.compound=Compound::gravel,.pressure_kpa=165};
    auto reference=low;
    reference.pressure_kpa=200;
    for (int i=0;i<240;++i) {
        step_vehicle(regular,vehicles()[9],reference,Control{.throttle=.75},snow,.70);
        step_vehicle(soft,vehicles()[9],low,Control{.throttle=.75},snow,.70);
    }
    check("pressure changes contact grip under identical inputs",
          soft.wheels[0].grip>regular.wheels[0].grip&&std::abs(soft.speed()-regular.speed())>1e-4);
    Race r(t,{Format::trial,1,1,.1,.57,7,false},0);
    auto log=replay_header(r);
    PursuitState driver;
    while (!r.done()&&r.tick()<15000) {
        const auto c=RecordedControl::from(r.planned_control(0,driver));
        log.ticks.push_back(c);
        r.step(c.to_control());
    }
    seal_replay(log,r);
    std::filesystem::create_directories(tmp);
    write_replay(tmp/"race.replay",log);
    check("replay exact on target",replay_race(read_replay(tmp/"race.replay"),t).state_hash()==r.state_hash());
    log.finish_time-=1;
    bool rejected=false;
    try {replay_race(log,t);} catch (const std::exception&) {rejected=true;}
    check("replay semantic rejection",rejected);
    Race reset(t,{Format::trial,1,1,0,.57,1,false},0);
    for (int i=0;i<650;++i) reset.step(Control{.throttle=.8});
    const auto previous=reset.player().next_gate;
    const auto erased=kinetic_energy(reset.player().vehicle,vehicles()[0]);
    reset.step(Control{.recover=true});
    check("recovery adds penalty with no sector advance",reset.player().next_gate==previous&&reset.player().penalty==5);
    check("recovery work reconciles the discarded motion",erased>100&&near(reset.player().vehicle.audit.recovery,-erased,1e-6)&&
          near(reset.player().vehicle.audit.work(),0,1e-6));
    const auto path=tmp/"old.save";
    {
        std::ofstream out(path);
        out<<"APEX_SAVE 1\ncareer 222 0 3 2 0 0 0 0 0 0 0 0 0 0\nsettings .55 .1 .5 1 0 0\n";
    }
    const auto p=read_profile(path);
    write_profile(tmp/"migrated.save",p);
    const auto migrated=read_profile(tmp/"migrated.save");
    check("v1 save upgrades with progression",migrated.cleared()==2&&migrated.points()==5&&migrated.credits==222&&
          migrated.settings.keys[0]==87);
    Profile garage;
    // The expanded garage includes cars with pressures between the 10-kPa marks.
    garage.selected=10;
    auto& tune=garage.tunes[garage.selected];
    bool pressure_round_trips=true;
    for (double expected : {225.,235.,240.,160.,170.}) {
        tune.cycle_pressure();
        write_profile(tmp/"garage-pressure.save",garage);
        try {
            pressure_round_trips &= tune.pressure_kpa==expected &&
                read_profile(tmp/"garage-pressure.save").tunes[garage.selected].pressure_kpa==expected;
        } catch (const std::exception&) { pressure_round_trips=false; }
    }
    check("garage pressure cycles and reloads from a staggered factory pressure",pressure_round_trips);
    const auto protected_save=tmp/"preserve-valid.save";
    write_profile(protected_save,migrated);
    auto invalid_profile=migrated;
    invalid_profile.settings.deadzone=.9;
    bool protected_previous_save=false;
    try {
        write_profile(protected_save,invalid_profile);
    } catch (const std::exception&) {
        try {
            const auto saved=read_profile(protected_save);
            protected_previous_save=saved.credits==migrated.credits&&
                saved.settings.deadzone==migrated.settings.deadzone;
        } catch (const std::exception&) {}
    }
    check("reject an unreadable replacement without losing the previous save",protected_previous_save);
    auto wheel_profile=migrated;
    wheel_profile.settings.wheel=true;
    wheel_profile.settings.invert_steer=true;
    wheel_profile.settings.invert_brake=true;
    write_profile(tmp/"wheel.save",wheel_profile);
    const auto saved_wheel=read_profile(tmp/"wheel.save").settings;
    check("expanded profile persists wheel polarity",saved_wheel.wheel&&saved_wheel.invert_steer&&
          saved_wheel.invert_brake&&!saved_wheel.invert_throttle);
    {
        std::ofstream out(path,std::ios::app);
        out<<"corrupt\n";
    }
    rejected=false;
    try {read_profile(path);} catch (const std::exception&) {rejected=true;}
    check("reject malformed save",rejected);
}
}
int main(int argc,char** argv) {
    try {
        physics();
        inputs();
        if (argc>1) integration(argv[1]);
        std::cout<<passes<<" passed, "<<failures<<" failed\n";
        return failures?1:0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 2;
    }
}
