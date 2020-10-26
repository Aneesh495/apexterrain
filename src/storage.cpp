#include "apex/storage.hpp"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <locale>
#include <optional>
#include <stdexcept>

namespace apex {
namespace {
constexpr std::size_t max_records=192;
constexpr std::size_t max_ticks=280000;

void expect(std::istream& in,std::string_view expected) {
    std::string token;
    if (!(in>>token)||token!=expected) throw std::runtime_error("expected "+std::string(expected));
}
bool bounded(double x,double min,double max) { return std::isfinite(x)&&x>=min&&x<=max; }
void require(bool result,std::string_view error) {
    if (!result) throw std::runtime_error(std::string(error));
}
void write_tune(std::ostream& out,const Tune& t) {
    out<<static_cast<int>(t.compound)<<' '<<static_cast<int>(t.law)<<' '<<t.brake_bias
       <<' '<<t.spring_scale<<' '<<t.final_scale<<' '<<t.abs<<' '<<t.tcs<<' '<<t.automatic<<' '<<t.stability;
}
Tune read_tune(std::istream& in) {
    Tune t;
    int c{},law{};
    require(static_cast<bool>(in>>c>>law>>t.brake_bias>>t.spring_scale>>t.final_scale
        >>t.abs>>t.tcs>>t.automatic>>t.stability),"invalid tune encoding");
    require(c>=0&&c<=2&&law>=0&&law<=1&&bounded(t.brake_bias,-.20,.20)&&
            bounded(t.spring_scale,.70,1.40)&&bounded(t.final_scale,.70,1.40),"tune outside supported range");
    t.compound=static_cast<Compound>(c);
    t.law=static_cast<TireLaw>(law);
    return t;
}
std::ifstream open_bounded(const std::filesystem::path& path,std::uintmax_t maximum) {
    require(std::filesystem::file_size(path)<=maximum,"artifact exceeds storage bound");
    std::ifstream in(path,std::ios::binary);
    in.imbue(std::locale::classic());
    require(static_cast<bool>(in),"artifact could not be opened");
    return in;
}
void require_end(std::istream& in) {
    std::string tail;
    require(!(in>>tail)&&in.eof(),"unexpected data after artifact");
}
}

Profile::Profile() {
    for (std::size_t i=0;i<fuel.size();++i) fuel[i]=vehicles()[i].tank;
}
unsigned Profile::cleared() const {
    return static_cast<unsigned>(std::ranges::find(medals,0u)-medals.begin());
}
unsigned Profile::points() const {
    unsigned score=0;
    for (unsigned medal:medals) score+=medal;
    return score;
}
bool Profile::unlocked(std::size_t car) const {
    constexpr std::array<unsigned,8> thresholds{0,0,1,3,4,6,8,10};
    return car<thresholds.size()&&cleared()>=thresholds[car];
}
bool Profile::repair(std::size_t car) {
    if (car>=damage.size()) return false;
    const auto cost=static_cast<unsigned>(std::ceil(damage[car]*180));
    if (credits<cost||cost==0) return false;
    credits-=cost;
    damage[car]=0;
    return true;
}
unsigned Profile::post_result(std::size_t round,const Race& race) {
    if (round>=events().size()||round>cleared()) return 0;
    const auto& entry=race.player();
    const auto& event=events()[round];
    if (race.track().course().id!=event.track||race.rules().format!=event.format||
        race.rules().laps!=event.laps||!unlocked(entry.car)) return 0;
    damage[entry.car]=entry.vehicle.damage;
    fuel[entry.car]=entry.vehicle.fuel;
    if (entry.outcome!=Outcome::finished&&entry.outcome!=Outcome::eliminated) return 0;
    const double time=entry.finish_time;
    const unsigned position=entry.finish_place;
    unsigned medal=1;
    if (entry.outcome==Outcome::finished) {
        medal=time<=event.target?(position==1?3u:2u):1u;
        add_record(race);
    }
    if (medals[round]<medal) {
        credits+=35*(medal-medals[round]);
        medals[round]=medal;
    }
    return medal;
}
void Profile::add_record(const Race& race) {
    const auto& entry=race.player();
    if (entry.outcome!=Outcome::finished||entry.penalty>0||!std::isfinite(entry.best_lap)) return;
    const auto& track=race.track().course().id;
    const auto car=vehicles()[entry.car].id;
    const auto format=race.rules().format;
    const auto wet=static_cast<int>(std::round(race.rules().wetness*100));
    const auto found=std::ranges::find_if(records,[&](const Record& r){
        return r.track==track&&r.car==car&&r.format==format&&r.wetness==wet;
    });
    if (found!=records.end()) found->seconds=std::min(found->seconds,entry.best_lap);
    else if (records.size()<max_records) records.push_back({track,std::string(car),format,wet,entry.best_lap});
}
void atomic_write(const std::filesystem::path& path,const std::function<void(std::ostream&)>& write) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    const auto nonce=std::chrono::steady_clock::now().time_since_epoch().count();
    auto temp=path;
    temp+=".tmp."+std::to_string(nonce);
    try {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        out.imbue(std::locale::classic());
        out<<std::setprecision(17);
        require(static_cast<bool>(out),"artifact temporary file could not be opened");
        write(out);
        out.close();
        require(static_cast<bool>(out),"artifact temporary write failed");
        std::filesystem::rename(temp,path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temp,ignored);
        throw;
    }
}
Control analog_control(const Settings& s,std::span<const float> axes) {
    const auto raw=[&](int index,bool invert)->std::optional<double> {
        if (index<0||static_cast<std::size_t>(index)>=axes.size()||!std::isfinite(axes[index]))
            return std::nullopt;
        return clamp(axes[index],-1,1)*(invert?-1:1);
    };
    const auto pedal=[](std::optional<double> voltage) {return voltage?unit((*voltage+1)*.5):0.;};
    const auto steering=raw(s.wheel?s.steer_axis:0,s.wheel&&s.invert_steer).value_or(0.);
    const auto deadzone=clamp(s.deadzone,0,.75);
    return {pedal(raw(s.wheel?s.throttle_axis:5,s.wheel&&s.invert_throttle)),
            pedal(raw(s.wheel?s.brake_axis:4,s.wheel&&s.invert_brake)),
            std::copysign(unit((std::abs(steering)-deadzone)/(1-deadzone)),steering)};
}
Profile read_profile(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) return {};
    auto in=open_bounded(path,65536);
    expect(in,"APEX_SAVE");
    int version{};
    require(static_cast<bool>(in>>version)&&(version>=1&&version<=4),"unsupported save schema");
    Profile p;
    expect(in,"career");
    require(static_cast<bool>(in>>p.credits>>p.selected)&&p.credits<=10000&&p.selected<vehicles().size(),"invalid career");
    for (auto& m:p.medals) require(static_cast<bool>(in>>m)&&m<=3,"invalid medal");
    auto& s=p.settings;
    expect(in,"settings");
    require(static_cast<bool>(in>>s.volume>>s.deadzone>>s.difficulty>>s.effects>>s.shake>>s.large_text)&&
            bounded(s.volume,0,1)&&bounded(s.deadzone,0,.75)&&bounded(s.difficulty,0,1),"invalid settings");
    if (version>=2) {
        for (std::size_t i=0;i<p.tunes.size();++i) {
            expect(in,"garage");
            require(static_cast<bool>(in>>p.damage[i]>>p.fuel[i])&&bounded(p.damage[i],0,1)
                    &&bounded(p.fuel[i],0,vehicles()[i].tank),"invalid garage values");
            p.tunes[i]=read_tune(in);
        }
        std::size_t count{};
        expect(in,"records");
        require(static_cast<bool>(in>>count)&&count<=max_records,"invalid record count");
        for (std::size_t i=0;i<count;++i) {
            Record r;
            unsigned mode{};
            require(static_cast<bool>(in>>r.track>>r.car>>mode>>r.wetness>>r.seconds)&&
                    r.track.size()<=40&&r.car.size()<=26&&mode<=8&&r.wetness>=0&&r.wetness<=100&&
                    bounded(r.seconds,.01,1800),"invalid record");
            r.format=static_cast<Format>(mode);
            p.records.push_back(std::move(r));
        }
    }
    if (version>=3) {
        expect(in,"input");
        require(static_cast<bool>(in>>s.wheel>>s.steer_axis>>s.throttle_axis>>s.brake_axis)
                &&s.steer_axis>=0&&s.steer_axis<=7&&s.throttle_axis>=0&&s.throttle_axis<=7
                &&s.brake_axis>=0&&s.brake_axis<=7,"invalid axis mapping");
        for (auto& k:s.keys) require(static_cast<bool>(in>>k)&&k>=32&&k<=348,"invalid key binding");
    }
    if (version>=4) {
        expect(in,"axis_polarity");
        require(static_cast<bool>(in>>s.invert_steer>>s.invert_throttle>>s.invert_brake),"invalid axis polarity");
    }
    if (!p.unlocked(p.selected)) p.selected=0;
    require_end(in);
    return p;
}
void write_profile(const std::filesystem::path& path,const Profile& p) {
    atomic_write(path,[&](std::ostream& out) {
        out<<"APEX_SAVE 4\ncareer "<<p.credits<<' '<<p.selected;
        for (const auto m:p.medals) out<<' '<<m;
        const auto& s=p.settings;
        out<<"\nsettings "<<s.volume<<' '<<s.deadzone<<' '<<s.difficulty<<' '<<s.effects<<' '
           <<s.shake<<' '<<s.large_text<<'\n';
        for (std::size_t i=0;i<p.tunes.size();++i) {
            out<<"garage "<<p.damage[i]<<' '<<p.fuel[i]<<' ';
            write_tune(out,p.tunes[i]);
            out<<'\n';
        }
        out<<"records "<<p.records.size()<<'\n';
        for (const auto& r:p.records)
            out<<r.track<<' '<<r.car<<' '<<static_cast<int>(r.format)<<' '<<r.wetness<<' '<<r.seconds<<'\n';
        out<<"input "<<s.wheel<<' '<<s.steer_axis<<' '<<s.throttle_axis<<' '<<s.brake_axis;
        for (int k:s.keys) out<<' '<<k;
        out<<"\naxis_polarity "<<s.invert_steer<<' '<<s.invert_throttle<<' '<<s.invert_brake<<'\n';
    });
}
std::filesystem::path asset_root() {
    if (const auto* value=std::getenv("APEX_ASSETS")) return value;
    return "assets";
}
const Track& track_by_id(std::span<const Track> tracks,std::string_view id) {
    for (const auto& t:tracks) if (t.course().id==id) return t;
    throw std::runtime_error("course not found: "+std::string(id));
}
RecordedControl RecordedControl::from(Control c) {
    return {static_cast<int>(std::round(unit(c.throttle)*4096)),static_cast<int>(std::round(unit(c.brake)*4096)),
            static_cast<int>(std::round(clamp(c.steer,-1,1)*4096)),
            static_cast<unsigned>(c.reverse)|(static_cast<unsigned>(c.shift_up)<<1)|
            (static_cast<unsigned>(c.shift_down)<<2)|(static_cast<unsigned>(c.recover)<<3)|
            (static_cast<unsigned>(c.service)<<4)};
}
Control RecordedControl::to_control() const {
    return {throttle/4096.,brake/4096.,steer/4096.,static_cast<bool>(buttons&1),static_cast<bool>(buttons&2),
            static_cast<bool>(buttons&4),static_cast<bool>(buttons&8),static_cast<bool>(buttons&16)};
}
std::filesystem::path ghost_path(const std::filesystem::path& root,std::string_view track,std::size_t car,double wetness) {
    const int wet=static_cast<int>(std::round(unit(wetness)*100));
    return root/"ghosts"/(std::string(track)+"-"+std::string(vehicles()[car].id)+"-"+std::to_string(wet)+".replay");
}
Replay replay_header(const Race& r,int grid) {
    Replay replay;
    replay.track=r.track().course().id;
    replay.car=r.player().car;
    replay.rules=r.rules();
    replay.tune=r.player().tune;
    replay.grid=grid;
    replay.start=r.starting_condition();
    return replay;
}
void seal_replay(Replay& replay,const Race& r) {
    replay.outcome=r.player().outcome;
    replay.finish_time=r.player().finish_time;
    replay.gates=static_cast<unsigned>(r.player().sectors.size());
    replay.laps=r.player().laps;
    replay.hash=r.state_hash();
}
Replay read_replay(const std::filesystem::path& path) {
    auto in=open_bounded(path,8*1024*1024);
    expect(in,"APEX_REPLAY");
    unsigned version{},mode{},outcome{};
    Replay r;
    require(static_cast<bool>(in>>version)&&(version==1||version==2),"unsupported replay schema");
    expect(in,"session");
    require(static_cast<bool>(in>>r.track>>r.car>>mode>>r.rules.laps>>r.rules.entrants>>r.rules.wetness
        >>r.rules.difficulty>>r.rules.seed>>r.rules.baseline>>r.grid)&&mode<=8&&r.track.size()<=40&&
        r.car<vehicles().size()&&r.grid>=0&&r.grid<r.rules.entrants,"invalid replay session");
    r.rules.format=static_cast<Format>(mode);
    expect(in,"tune");
    r.tune=read_tune(in);
    if (version>=2) {
        expect(in,"condition");
        require(static_cast<bool>(in>>r.start.fuel>>r.start.damage)&&bounded(r.start.fuel,-1,vehicles()[r.car].tank)&&
                bounded(r.start.damage,0,1),"invalid initial vehicle condition");
    }
    expect(in,"result");
    std::size_t count{};
    require(static_cast<bool>(in>>outcome>>r.finish_time>>r.gates>>r.laps>>r.hash>>count)&&outcome<=4&&
            bounded(r.finish_time,0,2600)&&r.gates<=72&&r.laps<=12&&count>0&&count<=max_ticks,"invalid replay result");
    r.outcome=static_cast<Outcome>(outcome);
    r.ticks.reserve(count);
    for (std::size_t i=0;i<count;++i) {
        RecordedControl c;
        require(static_cast<bool>(in>>c.throttle>>c.brake>>c.steer>>c.buttons)&&c.throttle>=0&&c.throttle<=4096&&
                c.brake>=0&&c.brake<=4096&&c.steer>=-4096&&c.steer<=4096&&c.buttons<32,"replay control out of range");
        r.ticks.push_back(c);
    }
    require_end(in);
    return r;
}
void write_replay(const std::filesystem::path& path,const Replay& r) {
    require(!r.ticks.empty()&&r.ticks.size()<=max_ticks,"replay tick count outside limit");
    atomic_write(path,[&](std::ostream& out) {
        out<<"APEX_REPLAY 2\nsession "<<r.track<<' '<<r.car<<' '<<static_cast<unsigned>(r.rules.format)
           <<' '<<r.rules.laps<<' '<<r.rules.entrants<<' '<<r.rules.wetness<<' '<<r.rules.difficulty
           <<' '<<r.rules.seed<<' '<<r.rules.baseline<<' '<<r.grid<<"\ntune ";
        write_tune(out,r.tune);
        out<<"\ncondition "<<r.start.fuel<<' '<<r.start.damage;
        out<<"\nresult "<<static_cast<unsigned>(r.outcome)<<' '<<r.finish_time<<' '<<r.gates<<' '<<r.laps
           <<' '<<r.hash<<' '<<r.ticks.size()<<'\n';
        for (const auto& c:r.ticks) out<<c.throttle<<' '<<c.brake<<' '<<c.steer<<' '<<c.buttons<<'\n';
    });
}
Race replay_race(const Replay& r,const Track& track,bool verify) {
    require(r.track==track.course().id,"replay course identity mismatch");
    Race race(track,r.rules,r.car,r.tune,r.grid,r.start);
    for (const auto& c:r.ticks) {
        require(!race.done(),"replay continues after terminal race");
        race.step(c.to_control());
    }
    if (verify) require(race.state_hash()==r.hash&&race.player().outcome==r.outcome&&
           race.player().finish_time==r.finish_time&&race.player().sectors.size()==r.gates&&
           race.player().laps==r.laps,"replay physical result differs from recorded claim");
    return race;
}
void telemetry_header(std::ostream& out) {
    out<<"tick,t,track,car,format,weather,x,y,z,vx,vy,vz,speed,a_long,a_lat,rpm,gear,fuel,damage,throttle,brake,steer,progress,gate,lap,outcome,total_engine,total_brake,total_drag,total_tire,total_collision";
    for (int i=0;i<4;++i) out<<",load_"<<i<<",grip_"<<i<<",slip_"<<i<<",angle_"<<i<<",fx_"<<i<<",fy_"<<i
                             <<",wheel_"<<i<<",temp_"<<i<<",wear_"<<i<<",abs_"<<i<<",tcs_"<<i<<",material_"<<i;
    out<<",wx_body,wy_body,wz_body,kinetic_j,work_drive_j,work_brakes_j,work_wheel_contact_j,work_wheel_limit_j,"
         "work_gravity_j,work_aero_j,work_ground_j,work_stability_j,work_barrier_j,"
         "work_angular_damping_j,work_integration_j,work_pair_j,work_recovery_j,audit_absolute_error_j\n";
}
void telemetry_sample(std::ostream& out,const Race& race,std::size_t index) {
    const auto& e=race.entrants().at(index);
    const auto& v=e.vehicle;
    out<<std::setprecision(11)<<race.tick()<<','<<race.seconds()<<','<<race.track().course().id<<','<<vehicles()[e.car].id
       <<','<<static_cast<unsigned>(race.rules().format)<<','<<race.rules().wetness<<','<<v.position.x<<','<<v.position.y
       <<','<<v.position.z<<','<<v.velocity.x<<','<<v.velocity.y<<','<<v.velocity.z<<','<<v.speed()<<','<<v.a_long<<','
       <<v.a_lat<<','<<v.engine_rpm<<','<<v.gear<<','<<v.fuel<<','<<v.damage<<','<<e.control.throttle<<','
       <<e.control.brake<<','<<e.control.steer<<','<<e.progress<<','<<e.next_gate<<','<<e.laps<<','
       <<outcome_name(e.outcome)<<','<<v.energy.engine<<','<<v.energy.brakes<<','<<v.energy.drag<<','
       <<v.energy.tire<<','<<v.energy.collision;
    for (const auto& w:v.wheels) out<<','<<w.load<<','<<w.grip<<','<<w.slip<<','<<w.angle<<','<<w.fx<<','<<w.fy
                                  <<','<<w.omega<<','<<w.temperature<<','<<w.wear<<','<<w.abs_active<<','<<w.tcs_active
                                  <<','<<surface_name(w.material);
    const auto& audit=v.audit;
    const auto body_rate=v.orientation.inverse(v.angular);
    out<<','<<body_rate.x<<','<<body_rate.y<<','<<body_rate.z<<','<<kinetic_energy(v,vehicles()[e.car])<<','<<audit.drive<<','<<audit.brakes
       <<','<<audit.wheel_contact<<','<<audit.wheel_limit<<','<<audit.gravity<<','<<audit.aero
       <<','<<audit.ground<<','<<audit.stability<<','<<audit.barrier<<','<<audit.angular_damping
       <<','<<audit.integration<<','<<audit.pair<<','<<audit.recovery<<','<<audit.absolute_error<<'\n';
}
}
