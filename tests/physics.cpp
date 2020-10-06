#include "apex/storage.hpp"
#include <fstream>
#include <iostream>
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
void physics() {
    const auto s=vehicles()[0];
    const auto track=fixture();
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
    check("collision momentum",near(a.velocity.z+b.velocity.z,10,1e-12));
    check("collision dissipates kinetic energy",a.damage>0&&b.energy.collision>0&&
          a.velocity.z*a.velocity.z+b.velocity.z*b.velocity.z<100);
    const auto& g=track.gates().front();
    double fraction{};
    check("swept checkpoint interpolation",track.crosses(g,g.center-g.tangent*2,g.center+g.tangent,&fraction)&&near(fraction,2./3,1e-12));
    check("reject reverse and off-width checkpoint",!track.crosses(g,g.center+g.tangent,g.center-g.tangent)&&
          !track.crosses(g,g.center+Vec{14,0,-2},g.center+Vec{14,0,2}));
}
void integration(const std::filesystem::path& tmp) {
    const auto tracks=load_tracks(asset_root()/"tracks");
    check("original content inventory",tracks.size()==12&&vehicles().size()==8&&events().size()==12);
    int clean{};
    for (const auto& track:tracks) {
        Race r(track,{Format::trial,1,1,track.course().rain,.57,63,false},2,Tune{Compound::rain});
        while (!r.done()&&r.tick()<30000) r.step({},true);
        clean+=r.player().outcome==Outcome::finished&&r.player().sectors.size()==6&&r.player().penalty==0;
    }
    check("all courses have clean time trials",clean==12);
    const auto& t=tracks.front();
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
    for (int i=0;i<361;++i) reset.step();
    const auto previous=reset.player().next_gate;
    reset.step(Control{.recover=true});
    check("recovery adds penalty with no sector advance",reset.player().next_gate==previous&&reset.player().penalty==5);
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
        if (argc>1) integration(argv[1]);
        std::cout<<passes<<" passed, "<<failures<<" failed\n";
        return failures?1:0;
    } catch (const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 2;
    }
}
