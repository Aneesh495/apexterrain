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
void write_tune(std::ostream& out,const Tune& t,bool extended) {
    out<<static_cast<int>(t.compound)<<' '<<static_cast<int>(t.law)<<' '<<t.brake_bias
       <<' '<<t.spring_scale<<' '<<t.final_scale<<' '<<t.abs<<' '<<t.tcs<<' '<<t.automatic<<' '<<t.stability;
    if (extended) out<<' '<<t.pressure_kpa;
}
Tune read_tune(std::istream& in,bool extended) {
    Tune t;
    int c{},law{};
    require(static_cast<bool>(in>>c>>law>>t.brake_bias>>t.spring_scale>>t.final_scale
        >>t.abs>>t.tcs>>t.automatic>>t.stability),"invalid tune encoding");
    require(c>=0&&c<=2&&law>=0&&law<=1&&bounded(t.brake_bias,-.20,.20)&&
            bounded(t.spring_scale,.70,1.40)&&bounded(t.final_scale,.70,1.40),"tune outside supported range");
    t.compound=static_cast<Compound>(c);
    t.law=static_cast<TireLaw>(law);
    if (extended) require(static_cast<bool>(in>>t.pressure_kpa)&&bounded(t.pressure_kpa,160,240),
                          "invalid tire pressure");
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
    tunes[9]=Tune{.compound=Compound::gravel,.spring_scale=.92,.pressure_kpa=175};
    tunes[10]=Tune{.brake_bias=-.025,.spring_scale=1.08,.pressure_kpa=215};
    tunes[11]=Tune{.compound=Compound::rain,.stability=true,.pressure_kpa=190};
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
    constexpr std::array<unsigned,vehicle_count> thresholds{0,0,1,3,4,6,8,10,5,13,19,25};
    return car<thresholds.size()&&std::ranges::count_if(medals,[](unsigned medal){return medal>0;})>=thresholds[car];
}
bool Profile::repair(std::size_t car) {
    if (car>=damage.size()) return false;
    const auto cost=static_cast<unsigned>(std::ceil(damage[car]*180));
    if (credits<cost||cost==0) return false;
    credits-=cost;
    damage[car]=0;
    return true;
}
bool Profile::refuel(std::size_t car) {
    if (car>=fuel.size()) return false;
    const auto cost=static_cast<unsigned>(std::ceil((vehicles()[car].tank-fuel[car])*.8));
    if (cost==0||credits<cost) return false;
    credits-=cost;
    fuel[car]=vehicles()[car].tank;
    return true;
}
bool Profile::qualified(std::size_t round) const {
    return round<rounds.size()&&rounds[round].grid>=0&&rounds[round].car==static_cast<int>(selected);
}
Race Profile::enter(std::size_t round,const Track& track,bool qualifying) const {
    require(round<events().size()&&round<=cleared(),"event is locked");
    require(track.course().id==events()[round].track&&unlocked(selected),"wrong course or locked car");
    const auto& progress=rounds[round];
    require(qualifying?progress.heat==0:qualified(round),"qualify with the selected car first");
    const auto initial=qualifying?StartingCondition{}:StartingCondition{fuel[selected],damage[selected]};
    return Race(track,career_rules(round,settings.difficulty,qualifying,progress.heat),
                selected,tunes[selected],qualifying?0:progress.grid,initial);
}
bool Profile::post_qualifying(std::size_t round,const Race& race) {
    if (round>=events().size()||round>cleared()||rounds[round].heat||!unlocked(selected)) return false;
    const auto& event=events()[round];
    const auto& entry=race.player();
    const double single_lap_target=qualifying_target(event);
    if (race.track().course().id!=event.track||race.rules()!=career_rules(round,settings.difficulty,true)||
        race.starting_condition()!=StartingCondition{}||race.starting_slot()!=0||
        entry.car!=selected||entry.tune!=tunes[selected]||
        entry.outcome!=Outcome::finished||entry.finish_time>single_lap_target*1.4) return false;
    const double factor=entry.finish_time/single_lap_target;
    rounds[round].grid=std::clamp(static_cast<int>((factor-.58)*10),0,event.grid-1);
    rounds[round].car=static_cast<int>(selected);
    return true;
}
unsigned Profile::post_result(std::size_t round,const Race& race) {
    if (!qualified(round)||round>cleared()||!unlocked(selected)||!race.done()) return 0;
    const auto& entry=race.player();
    const auto& event=events()[round];
    auto& progress=rounds[round];
    const StartingCondition expected{fuel[selected],damage[selected]};
    if (race.track().course().id!=event.track||entry.car!=selected||entry.tune!=tunes[selected]||
        race.rules()!=career_rules(round,settings.difficulty,false,progress.heat)||
        race.starting_condition()!=expected||race.starting_slot()!=progress.grid) return 0;
    damage[selected]=entry.vehicle.damage;
    fuel[selected]=entry.vehicle.fuel;
    if (entry.outcome!=Outcome::finished&&!(entry.outcome==Outcome::eliminated&&
        event.format==Format::elimination&&!entry.sectors.empty())) return 0;
    if (event.grid==1&&entry.finish_time>event.target*1.4) return 0;

    const auto order=race.standings();
    auto player_place=std::ranges::find(order,0u)-order.begin();
    double time=entry.finish_time;
    if (event.heats>1) {
        for (std::size_t rank=0;rank<order.size();++rank) {
            const auto index=order[rank];
            const auto& driver=race.entrants()[index];
            if (driver.outcome==Outcome::finished)
                progress.heat_points[index]+=static_cast<unsigned>(order.size()-rank);
            progress.heat_times[index]+=driver.outcome==Outcome::finished?driver.finish_time:2600.;
        }
        if (++progress.heat<event.heats) return 0;
        time=progress.heat_times[0]/event.heats;
        player_place=0;
        for (std::size_t i=1;i<order.size();++i)
            player_place+=progress.heat_points[i]>progress.heat_points[0]||
                (progress.heat_points[i]==progress.heat_points[0]&&progress.heat_times[i]<progress.heat_times[0]);
        progress={};
    }
    unsigned medal=1;
    if (entry.outcome==Outcome::finished) {
        medal=time<=event.target?(player_place==0?3u:2u):1u;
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
namespace {
void atomic_write_checked(const std::filesystem::path& path,const std::function<void(std::ostream&)>& write,
                          const std::function<void(const std::filesystem::path&)>& validate) {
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
        if (validate) validate(temp);
        std::filesystem::rename(temp,path);
    } catch (...) {
        std::error_code ignored;
        std::filesystem::remove(temp,ignored);
        throw;
    }
}
}
void atomic_write(const std::filesystem::path& path,const std::function<void(std::ostream&)>& write) {
    atomic_write_checked(path,write,{});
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
    require(static_cast<bool>(in>>version)&&(version>=1&&version<=5),"unsupported save schema");
    Profile p;
    expect(in,"career");
    require(static_cast<bool>(in>>p.credits>>p.selected)&&p.credits<=10000&&p.selected<vehicles().size(),"invalid career");
    const bool expanded=version>=5;
    require(expanded||p.selected<preview_vehicle_count,"invalid preview vehicle");
    for (std::size_t i=0;i<(expanded?event_count:preview_event_count);++i) {
        auto& medal=p.medals[expanded?i:preview_round(i)];
        require(static_cast<bool>(in>>medal)&&medal<=3,"invalid medal");
    }
    auto& s=p.settings;
    expect(in,"settings");
    require(static_cast<bool>(in>>s.volume>>s.deadzone>>s.difficulty>>s.effects>>s.shake>>s.large_text)&&
            bounded(s.volume,0,1)&&bounded(s.deadzone,0,.75)&&bounded(s.difficulty,0,1),"invalid settings");
    if (version>=2) {
        for (std::size_t i=0;i<(expanded?vehicle_count:preview_vehicle_count);++i) {
            expect(in,"garage");
            require(static_cast<bool>(in>>p.damage[i]>>p.fuel[i])&&bounded(p.damage[i],0,1)
                    &&bounded(p.fuel[i],0,vehicles()[i].tank),"invalid garage values");
            p.tunes[i]=read_tune(in,expanded);
        }
        std::size_t count{};
        expect(in,"records");
        require(static_cast<bool>(in>>count)&&count<=max_records,"invalid record count");
        for (std::size_t i=0;i<count;++i) {
            Record r;
            unsigned mode{};
            require(static_cast<bool>(in>>r.track>>r.car>>mode>>r.wetness>>r.seconds)&&
                    r.track.size()<=40&&r.car.size()<=26&&mode<=static_cast<unsigned>(Format::pursuit)&&r.wetness>=0&&r.wetness<=100&&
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
    if (expanded) {
        for (std::size_t i=0;i<event_count;++i) {
            expect(in,"round");
            auto& progress=p.rounds[i];
            const auto& event=events()[i];
            require(static_cast<bool>(in>>progress.grid>>progress.car>>progress.heat)&&
                progress.grid>=-1&&progress.grid<event.grid&&progress.car>=-1&&
                progress.car<static_cast<int>(vehicle_count)&&progress.heat<event.heats&&
                (progress.grid<0)==(progress.car<0)&&(!progress.heat||progress.car>=0),
                "invalid championship progress");
            for (int j=0;j<event.grid&&progress.heat;++j) {
                require(static_cast<bool>(in>>progress.heat_points[j]>>progress.heat_times[j])&&
                    progress.heat_points[j]<=progress.heat*static_cast<unsigned>(event.grid)&&
                    bounded(progress.heat_times[j],.01,progress.heat*2600.),"invalid heat aggregate");
            }
        }
    }
    if (!p.unlocked(p.selected)) p.selected=0;
    require_end(in);
    return p;
}
void write_profile(const std::filesystem::path& path,const Profile& p) {
    atomic_write_checked(path,[&](std::ostream& out) {
        out<<"APEX_SAVE 5\ncareer "<<p.credits<<' '<<p.selected;
        for (const auto m:p.medals) out<<' '<<m;
        const auto& s=p.settings;
        out<<"\nsettings "<<s.volume<<' '<<s.deadzone<<' '<<s.difficulty<<' '<<s.effects<<' '
           <<s.shake<<' '<<s.large_text<<'\n';
        for (std::size_t i=0;i<p.tunes.size();++i) {
            out<<"garage "<<p.damage[i]<<' '<<p.fuel[i]<<' ';
            write_tune(out,p.tunes[i],true);
            out<<'\n';
        }
        out<<"records "<<p.records.size()<<'\n';
        for (const auto& r:p.records)
            out<<r.track<<' '<<r.car<<' '<<static_cast<int>(r.format)<<' '<<r.wetness<<' '<<r.seconds<<'\n';
        out<<"input "<<s.wheel<<' '<<s.steer_axis<<' '<<s.throttle_axis<<' '<<s.brake_axis;
        for (int k:s.keys) out<<' '<<k;
        out<<"\naxis_polarity "<<s.invert_steer<<' '<<s.invert_throttle<<' '<<s.invert_brake<<'\n';
        for (std::size_t i=0;i<event_count;++i) {
            const auto& progress=p.rounds[i];
            out<<"round "<<progress.grid<<' '<<progress.car<<' '<<progress.heat;
            for (int j=0;j<events()[i].grid&&progress.heat;++j)
                out<<' '<<progress.heat_points[j]<<' '<<progress.heat_times[j];
            out<<'\n';
        }
    },[](const std::filesystem::path& candidate) {
        // Do not replace a valid save with bytes the next launch cannot read.
        static_cast<void>(read_profile(candidate));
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
bool ghost_eligible(const Race& race) {
    const auto& rules=race.rules();
    const auto& player=race.player();
    return rules.format==Format::trial&&rules.entrants==1&&rules.laps==1&&rules.start==Start::standing&&
        rules.final_wetness<0&&player.outcome==Outcome::finished&&player.penalty==0&&std::isfinite(player.best_lap);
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
    replay.grid=r.starting_slot();
    require(grid==0||grid==replay.grid,"replay starting grid mismatch");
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
    require(static_cast<bool>(in>>version)&&(version>=1&&version<=3),"unsupported replay schema");
    expect(in,"session");
    require(static_cast<bool>(in>>r.track>>r.car>>mode>>r.rules.laps>>r.rules.entrants>>r.rules.wetness
        >>r.rules.difficulty>>r.rules.seed>>r.rules.baseline>>r.grid)&&mode<=(version>=3?static_cast<unsigned>(Format::pursuit):8)&&r.track.size()<=40&&
        r.car<vehicles().size()&&r.grid>=0&&r.grid<r.rules.entrants,"invalid replay session");
    r.rules.format=static_cast<Format>(mode);
    if (version>=3) {
        unsigned start{};
        expect(in,"conditions");
        require(static_cast<bool>(in>>start>>r.rules.final_wetness>>r.rules.night>>r.rules.championship)&&
                start<=static_cast<unsigned>(Start::pursuit)&&
                (r.rules.final_wetness==-1||bounded(r.rules.final_wetness,0,1)),"invalid session conditions");
        r.rules.start=static_cast<Start>(start);
    }
    expect(in,"tune");
    r.tune=read_tune(in,version>=3);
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
        const bool extended=r.rules.championship||r.rules.night||r.rules.start!=Start::standing||
            r.rules.final_wetness>=0||r.tune.pressure_kpa!=200||r.rules.format>Format::elimination;
        out<<"APEX_REPLAY "<<(extended?3:2)<<"\nsession "<<r.track<<' '<<r.car<<' '<<static_cast<unsigned>(r.rules.format)
           <<' '<<r.rules.laps<<' '<<r.rules.entrants<<' '<<r.rules.wetness<<' '<<r.rules.difficulty
           <<' '<<r.rules.seed<<' '<<r.rules.baseline<<' '<<r.grid;
        if (extended)
            out<<"\nconditions "<<static_cast<unsigned>(r.rules.start)<<' '<<r.rules.final_wetness
               <<' '<<r.rules.night<<' '<<r.rules.championship;
        out<<"\ntune ";
        write_tune(out,r.tune,extended);
        out<<"\ncondition "<<r.start.fuel<<' '<<r.start.damage;
        out<<"\nresult "<<static_cast<unsigned>(r.outcome)<<' '<<r.finish_time<<' '<<r.gates<<' '<<r.laps
           <<' '<<r.hash<<' '<<r.ticks.size()<<'\n';
        for (const auto& c:r.ticks) out<<c.throttle<<' '<<c.brake<<' '<<c.steer<<' '<<c.buttons<<'\n';
    });
}
Race replay_race(const Replay& r,const Track& track,bool verify,
                 const std::function<void(const Race&)>& observe) {
    require(r.track==track.course().id,"replay course identity mismatch");
    Race race(track,r.rules,r.car,r.tune,r.grid,r.start);
    for (const auto& c:r.ticks) {
        require(!race.done(),"replay continues after terminal race");
        race.step(c.to_control());
        if (observe) observe(race);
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
       <<','<<static_cast<unsigned>(race.rules().format)<<','<<race.wetness()<<','<<v.position.x<<','<<v.position.y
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
