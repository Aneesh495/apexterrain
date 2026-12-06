#include "apex/race.hpp"
#include <bit>
#include <numeric>
#include <stdexcept>

namespace apex {
namespace {
constexpr std::string_view formats[]{"Practice","Qualifying","Sprint","Circuit","Time Trial",
                                     "Rally Stage","Mixed Surface","Endurance","Elimination","Rallycross","Pursuit"};
constexpr std::string_view outcomes[]{"RUNNING","FINISHED","ELIMINATED","DNF","DQ"};

bool solo(Format f) {
    return f==Format::practice||f==Format::qualifying||f==Format::trial;
}
}
std::string_view format_name(Format f) { return formats[static_cast<unsigned>(f)]; }
std::string_view outcome_name(Outcome o) { return outcomes[static_cast<unsigned>(o)]; }
Race::Race(const Track& track,Rules rules,std::size_t car,Tune tune,int starting_slot,StartingCondition start)
    :track_(&track),rules_(rules),planner_(track,unit(rules.wetness)),starting_(start) {
    if (static_cast<unsigned>(rules.format)>static_cast<unsigned>(Format::pursuit)||rules.laps<1||rules.laps>12||rules.entrants<1||
        rules.entrants>12||car>=vehicles().size()||!(rules.wetness>=0&&rules.wetness<=1)||
        !(rules.difficulty>=0&&rules.difficulty<=1)||
        static_cast<unsigned>(rules.start)>static_cast<unsigned>(Start::pursuit)||
        !(rules.final_wetness==-1||(rules.final_wetness>=0&&rules.final_wetness<=1))||
        !(tune.pressure_kpa>=160&&tune.pressure_kpa<=240))
        throw std::runtime_error("race settings out of range");
    if (!std::isfinite(start.fuel)||!(start.fuel>=-1&&start.fuel<=vehicles()[car].tank)||
        !(start.damage>=0&&start.damage<=1)) throw std::runtime_error("invalid starting vehicle condition");
    if (!track.course().closed&&rules.laps>1) throw std::runtime_error("open course has no laps");
    if (solo(rules.format)) rules_.entrants=1;
    starting_slot=std::clamp(starting_slot,0,rules_.entrants-1);
    starting_slot_=starting_slot;
    entrants_.resize(rules_.entrants);
    pursuits_.resize(rules_.entrants);
    const auto roster=rules.championship?vehicles().size():preview_vehicle_count;
    const int lane_count=rules_.entrants>8?3:2;
    for (int i=0;i<rules_.entrants;++i) {
        auto& e=entrants_[i];
        e.car=i==0?car:(static_cast<std::size_t>(i)+car+(rules.championship?rules.seed/11:rules.seed))%roster;
        e.tune=i==0?tune:Tune{rules.wetness>.44?Compound::rain:Compound::gravel};
        int grid=i==0?starting_slot:(i<=starting_slot?i-1:i);
        double stagger=3.5*(grid/lane_count);
        const double lateral=rules_.entrants==1?0:(grid%lane_count-(lane_count-1)*.5)*2.75;
        e.delay=rules.format==Format::stage?i*6.:rules.start==Start::pursuit?grid*1.2:0;
        double position=track.start()-1.25-stagger;
        if (rules.format==Format::stage) position=track.start()-1.25;
        e.vehicle=place_vehicle(vehicles()[e.car],track,position,rules.format==Format::stage?0:lateral,rules.wetness);
        if (rules.start==Start::flying) {
            constexpr double launch_speed=12.;
            const auto wheel_speed=launch_speed/vehicles()[e.car].wheel_radius;
            e.vehicle.velocity=track.at(position).tangent*launch_speed;
            for (auto& wheel:e.vehicle.wheels) wheel.omega=wheel_speed;
        }
        if (i==0) {
            if (start.fuel>=0) e.vehicle.fuel=start.fuel;
            e.vehicle.damage=start.damage;
        }
        e.previous=e.vehicle;
        e.legal_distance=position;
        e.progress=position;
        e.cleared_distance=position;
        e.sectors.reserve(6*rules.laps);
        e.lap_times.reserve(rules.laps);
    }
}

double Race::wetness() const {
    if (rules_.final_wetness<0) return rules_.wetness;
    return mix(rules_.wetness,rules_.final_wetness,unit((seconds()-10.)/40.));
}
Control Race::planned_control(std::size_t index,PursuitState& state,bool baseline) const {
    const auto& e=entrants_.at(index);
    const bool pit=rules_.format==Format::endurance&&!e.serviced&&
        (e.laps>=1||e.progress>track_->start()+6);
    const double driver=unit(rules_.difficulty+(index?(.023*(static_cast<int>((index+rules_.seed)%7)-3)):0));
    return planner_.drive(e,entrants_,driver,state,baseline,pit?pit_distance(index):0,wetness());
}

void Race::step(Control player,bool autopilot) {
    if (done()) return;
    ++tick_;
    if (seconds()<0) return;
    for (std::size_t i=0;i<entrants_.size();++i) {
        auto& e=entrants_[i];
        if (e.outcome!=Outcome::running||seconds()<e.delay) continue;
        e.previous=e.vehicle;
        e.control=i||autopilot?planned_control(i,pursuits_[i],rules_.baseline):player;
        if (e.control.recover) {
            recover(e);
            continue;
        }
        const auto p=track_->project(e.vehicle.position);
        const double from_pit=std::abs(p.point.distance-pit_distance(i));
        const bool parked=from_pit<8&&p.lateral>p.point.half_width*.45&&e.vehicle.speed()<2.1;
        if (e.control.service&&parked&&!e.serviced) {
            e.service_time+=tick_seconds;
            e.control.brake=1;
            e.control.throttle=0;
            if (e.service_time>=3.) {
                e.serviced=true;
                e.vehicle.fuel=vehicles()[e.car].tank;
                e.vehicle.damage=0;
                for (auto& w:e.vehicle.wheels) { w.temperature=22; w.wear=0; }
            }
        } else if (!e.serviced) e.service_time=0;
        bool wake=false;
        if (rules_.format!=Format::stage)
            for (const auto& other:entrants_) if (&e!=&other&&other.outcome==Outcome::running&&seconds()>=other.delay) {
                const auto d=flat(other.vehicle.position-e.vehicle.position);
                const double f=dot(d,e.vehicle.forward());
                if (f>4&&f<17&&std::abs(dot(d,right(e.vehicle.forward())))<2.2) wake=true;
            }
        step_vehicle(e.vehicle,vehicles()[e.car],e.tune,e.control,*track_,wetness(),tick_seconds,2,wake);
        update_entrant(e);
    }
    if (rules_.format!=Format::stage)
        for (std::size_t i=0;i<entrants_.size();++i)
            for (std::size_t j=i+1;j<entrants_.size();++j) {
                auto& a=entrants_[i];
                auto& b=entrants_[j];
                if (a.outcome==Outcome::running&&b.outcome==Outcome::running&&
                    seconds()>=a.delay&&seconds()>=b.delay&&
                    resolve_vehicles(a.vehicle,vehicles()[a.car],b.vehicle,vehicles()[b.car])) {
                    ++a.contacts;
                    ++b.contacts;
                }
            }
    if (rules_.format==Format::elimination && seconds()>32+elimination_round_*22.) {
        auto order=standings();
        std::erase_if(order,[&](std::size_t i){return entrants_[i].outcome!=Outcome::running;});
        if (order.size()>1) finish(entrants_[order.back()],Outcome::eliminated,seconds());
        if (order.size()==2) finish(entrants_[order.front()],Outcome::finished,seconds());
        ++elimination_round_;
    }
}
bool Race::done() const {
    return std::ranges::none_of(entrants_,[](const Entrant& e){return e.outcome==Outcome::running;});
}
void Race::finish(Entrant& e,Outcome outcome,double time) {
    e.outcome=outcome;
    e.finish_time=std::max(0.,time-e.delay)+e.penalty;
    if (outcome==Outcome::finished) e.finish_place=++finishers_;
}
void Race::recover(Entrant& e) {
    e.elapsed=seconds()-e.delay;
    if (e.resets>=6) { finish(e,Outcome::dnf,seconds()); return; }
    auto current=e.vehicle;
    const auto last_gate=e.next_gate?track_->gates()[e.next_gate-1].distance+e.laps*track_->length():e.lap_start>0?track_->start()+e.laps*track_->length():2.;
    const double baseline=std::max(last_gate+.35,e.cleared_distance-2.2);
    e.progress=baseline;
    e.legal_distance=baseline;
    e.vehicle=place_vehicle(vehicles()[e.car],*track_,baseline,0,wetness());
    e.vehicle.fuel=current.fuel;
    e.vehicle.damage=unit(current.damage+.025);
    e.vehicle.energy=current.energy;
    e.vehicle.audit=current.audit;
    const auto& spec=vehicles()[e.car];
    e.vehicle.audit.recovery+=kinetic_energy(e.vehicle,spec)-kinetic_energy(current,spec);
    for (std::size_t i=0;i<current.wheels.size();++i) {
        e.vehicle.wheels[i].wear=current.wheels[i].wear;
        e.vehicle.wheels[i].temperature=current.wheels[i].temperature;
    }
    e.previous=e.vehicle;
    ++e.resets;
    e.penalty+=5;
    e.stuck=0;
    e.off_time=0;
    e.was_illegal=false;
}
void Race::update_entrant(Entrant& e) {
    auto& v=e.vehicle;
    e.elapsed=seconds()-e.delay;
    if (!finite(v)||v.damage>=1||e.elapsed>120+rules_.laps*160) {
        finish(e,Outcome::dnf,seconds());
        return;
    }
    const auto p=track_->project(v.position);
    double candidate=p.point.distance;
    if (track_->course().closed) {
        const double length=track_->length();
        candidate+=std::round((e.progress-candidate)/length)*length;
    }
    const double delta=candidate-e.progress;
    const bool legal=p.error<=p.point.half_width+1.15;
    if (std::abs(delta)<3.1) e.progress=candidate;
    if (legal) {
        e.legal_distance=e.progress;
        if (e.progress-e.cleared_distance<8.0) e.cleared_distance=std::max(e.cleared_distance,e.progress);
        e.off_time=0;
        e.was_illegal=false;
    } else {
        e.off_time+=tick_seconds;
        if (e.off_time>.72&&!e.was_illegal) {
            ++e.departures;
            e.penalty+=2.5;
            e.was_illegal=true;
        }
        if (e.off_time>12||e.departures>12) { finish(e,Outcome::disqualified,seconds()); return; }
    }
    e.stuck=planar(v.velocity)<.8?e.stuck+tick_seconds:0;
    if (rules_.format==Format::practice&&e.next_gate==track_->gates().size()) return;
    const auto& gate=track_->gates().at(e.next_gate);
    double crossing{};
    const auto target=gate.distance+e.laps*track_->length();
    if (std::abs(e.progress-target)>5.5||std::abs(e.cleared_distance-target)>12||
        !track_->crosses(gate,e.previous.position,v.position,&crossing)) return;
    const double gate_time=e.elapsed-(1-crossing)*tick_seconds;
    e.sectors.push_back(gate_time-e.sector_time);
    e.sector_time=gate_time;
    ++e.next_gate;
    if (e.next_gate!=track_->gates().size()) return;
    ++e.laps;
    const double lap=gate_time-e.lap_start;
    e.lap_start=gate_time;
    e.lap_times.push_back(lap);
    if (e.departures==0&&e.resets==0) e.best_lap=std::min(e.best_lap,lap);
    if (rules_.format==Format::practice) {
        if (track_->course().closed&&e.laps<12) e.next_gate=0;
        return;
    }
    if (e.laps>=static_cast<unsigned>(rules_.laps)) {
        if (rules_.format==Format::endurance&&!e.serviced) finish(e,Outcome::disqualified,gate_time+e.delay);
        else finish(e,Outcome::finished,gate_time+e.delay);
    } else e.next_gate=0;
}
std::vector<std::size_t> Race::standings() const {
    std::vector<std::size_t> order(entrants_.size());
    std::iota(order.begin(),order.end(),0);
    std::stable_sort(order.begin(),order.end(),[&](std::size_t i,std::size_t j){
        const auto& a=entrants_[i]; const auto& b=entrants_[j];
        const auto rank=[](Outcome o){return o==Outcome::finished?0:o==Outcome::running?1:o==Outcome::eliminated?2:3;};
        if (rank(a.outcome)!=rank(b.outcome)) return rank(a.outcome)<rank(b.outcome);
        if (a.outcome==Outcome::finished) {
            const bool pursuit=rules_.start==Start::pursuit;
            return a.finish_time+(pursuit?a.delay:0)<b.finish_time+(pursuit?b.delay:0);
        }
        if (a.outcome==Outcome::eliminated) return a.finish_time>b.finish_time;
        return a.progress>b.progress;
    });
    return order;
}
std::uint64_t Race::state_hash() const {
    std::uint64_t hash=0xcbf29ce484222325ULL;
    const auto word=[&](std::uint64_t value){hash^=value; hash*=0x100000001b3ULL;};
    const auto real=[&](double value){word(std::bit_cast<std::uint64_t>(value));};
    const auto vec=[&](Vec value){real(value.x); real(value.y); real(value.z);};
    word(tick_);
    for (const auto& a:entrants_) {
        const auto& v=a.vehicle;
        vec(v.position);vec(v.velocity);vec(v.angular);
        real(v.orientation.w);real(v.orientation.x);real(v.orientation.y);real(v.orientation.z);
        real(v.engine_rpm);real(v.throttle_lag);real(v.clutch);real(v.fuel);real(v.damage);
        real(v.energy.engine);real(v.energy.brakes);real(v.energy.drag);real(v.energy.tire);real(v.energy.collision);
        word(v.gear);word(a.next_gate);word(a.laps);word(a.resets);word(a.departures);word(a.serviced);
        word(static_cast<unsigned>(a.outcome));real(a.penalty);real(a.finish_time);real(a.progress);
        real(a.cleared_distance);real(a.legal_distance);
        for (double s:a.sectors) real(s);
        for (const auto& w:v.wheels) {
            real(w.omega);real(w.load);real(w.relaxed_x);real(w.relaxed_y);real(w.temperature);real(w.wear);
        }
    }
    return hash;
}
}
