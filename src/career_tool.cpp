#include "career_tool.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>

namespace apex::career_tool {
namespace {
constexpr auto max_ticks=260000u;

void check(bool value,std::string_view problem) {
    if (!value) throw std::runtime_error(std::string(problem));
}
std::ofstream report(const std::filesystem::path& dest,std::string_view header) {
    auto out=std::ofstream(dest);
    check(static_cast<bool>(out),"could not open observation file");
    out<<std::setprecision(17)<<header<<'\n';
    return out;
}
Tune setup(const Track& track,double wetness) {
    const auto loose=std::ranges::count_if(track.road(),[](const RoadPoint& p){
        return p.left!=Surface::asphalt||p.right!=Surface::asphalt;
    });
    return Tune{wetness>.44?Compound::rain:loose*2>static_cast<long>(track.road().size())?Compound::gravel:Compound::road};
}
void run(Race& race,const std::filesystem::path& path={},bool force_failure=false) {
    auto recording=replay_header(race);
    PursuitState driver;
    while (!race.done()&&race.tick()<max_ticks) {
        auto control=race.planned_control(0,driver);
        if (force_failure&&race.tick()>400)
            control=Control{.recover=race.tick()%18==0};
        const auto submitted=RecordedControl::from(control);
        if (!path.empty()) recording.ticks.push_back(submitted);
        race.step(submitted.to_control());
    }
    check(race.done(),"race reached tick ceiling");
    if (path.empty()) return;
    seal_replay(recording,race);
    write_replay(path,recording);
}
}

void audit(std::span<const Track> tracks,const std::filesystem::path& dest) {
    std::filesystem::create_directories(dest);
    auto out=report(dest/"catalog.tsv","round\ttier\ttitle\ttrack\tformat\tlaps\tgrid\ttarget\twetness\tstart\tfinal_wetness\tnight\theats\tpreview");
    for (std::size_t i=0;i<events().size();++i) {
        const auto& e=events()[i];
        const auto& c=track_by_id(tracks,e.track);
        check(e.laps==1||c.course().closed,"open course assigned multiple laps");
        const bool preview=std::ranges::any_of(preview_events(),[&](const Event& old){return old.title==e.title;});
        out<<i+1<<'\t'<<tier_name(i)<<'\t'<<e.title<<'\t'<<e.track<<'\t'<<static_cast<unsigned>(e.format)
           <<'\t'<<e.laps<<'\t'<<e.grid<<'\t'<<e.target<<'\t'<<e.wetness<<'\t'<<static_cast<unsigned>(e.start)
           <<'\t'<<e.final_wetness<<'\t'<<e.night<<'\t'<<e.heats<<'\t'<<preview<<'\n';
    }
    auto fleet=report(dest/"fleet.tsv","index\tid\tdrive\tdiff\tmass\twheelbase\tfront_weight\tcenter_height\tspring\tdamper\ttravel\ttorque\trpm\tfinal_drive\tbrakes\tfront_brake\ttank");
    std::size_t i=0;
    for (const auto& v:vehicles())
        fleet<<i++<<'\t'<<v.id<<'\t'<<drive_name(v.drive)<<'\t'<<static_cast<unsigned>(v.differential)
             <<'\t'<<v.mass<<'\t'<<v.wheelbase<<'\t'<<v.front_weight<<'\t'<<v.cg_height
             <<'\t'<<v.spring<<'\t'<<v.damper<<'\t'<<v.travel<<'\t'<<v.peak_torque<<'\t'<<v.max_rpm
             <<'\t'<<v.final_drive<<'\t'<<v.brakes<<'\t'<<v.front_brake<<'\t'<<v.tank<<'\n';
}
void playthrough(std::span<const Track> tracks,const std::filesystem::path& dest,unsigned witness,std::size_t rounds) {
    check(witness<=1,"witness must be 0 or 1");
    check(rounds>0&&rounds<=event_count,"playthrough rounds out of range");
    std::filesystem::create_directories(dest);
    const auto save=dest/"career.save";
    check(!std::filesystem::exists(save),"playthrough requires a fresh profile");
    auto out=report(dest/"progress.tsv",
        "round\tsession\tcar\toutcome\ttime\tsectors\tpenalty\tserviced\tmedal\tpoints\tcredits\tcleared\theat\tstate\ttire_c\twear");
    auto actions=report(dest/"garage.tsv","round\tcar\taction\tcredits\tfuel\tdamage\tcompound");
    Profile profile;
    const auto action=[&](std::size_t round,std::string_view name) {
        const auto car=profile.selected;
        actions<<round+1<<'\t'<<vehicles()[car].id<<'\t'<<name<<'\t'<<profile.credits<<'\t'
               <<profile.fuel[car]<<'\t'<<profile.damage[car]<<'\t'<<static_cast<unsigned>(profile.tunes[car].compound)<<std::endl;
    };
    profile.settings.difficulty=witness?.48:.57;
    const auto observe=[&](std::size_t round,std::string_view session,const Race& race,unsigned medal) {
        const auto& e=race.player();
        out<<round+1<<'\t'<<session<<'\t'<<vehicles()[e.car].id<<'\t'<<outcome_name(e.outcome)
           <<'\t'<<e.finish_time<<'\t'<<e.sectors.size()<<'\t'<<e.penalty<<'\t'<<e.serviced<<'\t'
           <<medal<<'\t'<<profile.points()<<'\t'<<profile.credits<<'\t'<<profile.cleared()
           <<'\t'<<profile.rounds[round].heat<<'\t'<<race.state_hash()
           <<'\t'<<e.vehicle.wheels[0].temperature<<'\t'<<e.vehicle.wheels[0].wear<<std::endl;
    };
    const auto checkpoint=[&]{
        write_profile(save,profile);
        profile=read_profile(save);
    };
    for (std::size_t round=0;round<rounds;++round) {
        const auto& event=events()[round];
        const auto& track=track_by_id(tracks,event.track);
        profile.selected=0;
        if (witness) {
            constexpr std::size_t candidates[]{1,2,4,5,8,9,10,11};
            const auto car=candidates[round/5];
            if (profile.unlocked(car)) profile.selected=car;
        }
        auto& tune=profile.tunes[profile.selected];
        tune=setup(track,event.wetness);
        if (witness) {tune.brake_bias=.035;tune.pressure_kpa=185;}
        const auto prefix=std::to_string(round+1)+"-";
        auto qualifying=profile.enter(round,track,true);
        run(qualifying,dest/(prefix+"qualifying.replay"));
        const bool qualified=profile.post_qualifying(round,qualifying);
        observe(round,"qualifying",qualifying,0);
        check(qualified,"qualifying failed in round "+std::to_string(round+1));
        checkpoint();
        if (witness&&round==2) {
            auto retry=profile.enter(round,track,false);
            run(retry,dest/(prefix+"retry.replay"),true);
            const auto denied=profile.post_result(round,retry);
            observe(round,"retry",retry,denied);
            check(denied==0&&retry.player().outcome==Outcome::dnf&&retry.player().penalty==30&&
                  profile.damage[profile.selected]>.10,"recovery and retry path did not execute");
            checkpoint();
            check(profile.repair(profile.selected),"garage repair failed");
            checkpoint();
            action(round,"repair");
            check(profile.refuel(profile.selected),"garage refuel failed");
            checkpoint();
            action(round,"refuel");
        }
        if (witness&&round==14) {
            check(profile.tunes[profile.selected].compound==Compound::rain,"wet setup unavailable");
            profile.tunes[profile.selected].compound=Compound::gravel;
            checkpoint();
            action(round,"gravel");
            profile.tunes[profile.selected].compound=Compound::rain;
            checkpoint();
            action(round,"rain");
        }
        for (unsigned heat=0;heat<event.heats;++heat) {
            auto race=profile.enter(round,track,false);
            const auto name="heat-"+std::to_string(heat+1);
            run(race,dest/(prefix+name+".replay"));
            const auto medal=profile.post_result(round,race);
            observe(round,name,race,medal);
            check(heat+1==event.heats?medal>0:profile.rounds[round].heat==heat+1,
                  "championship progression stopped in round "+std::to_string(round+1)+" "+name);
            checkpoint();
        }
        check(profile.cleared()==round+1,"saved profile lost progression");
        std::cout<<"Round "<<round+1<<" / "<<events().size()<<" "<<event.title<<std::endl;
    }
    check(rounds<event_count||profile.complete(),"credits did not unlock");
}
namespace {
void finish_comparison(Race& race,Replay record,const std::filesystem::path& dest,std::string_view arm,
                       std::ostream& out) {
    const auto shared_ticks=record.ticks.size();
    const RecordedControl extension{1024,0,record.ticks.back().steer,0};
    while (!race.done()&&record.ticks.size()<shared_ticks+300) {
        record.ticks.push_back(extension);
        race.step(extension.to_control());
    }
    const auto& e=race.player();
    check(e.outcome==Outcome::finished&&e.sectors.size()==6,"Hoarfrost comparison did not finish both laps");
    seal_replay(record,race);
    write_replay(dest/("hoarfrost-full-"+std::string(arm)+".replay"),record);
    out<<arm<<'\t'<<shared_ticks<<'\t'<<race.tick()<<'\t'<<e.finish_time<<'\t'<<e.vehicle.energy.brakes
       <<'\t'<<e.vehicle.energy.tire<<'\t'<<e.penalty<<std::endl;
}
}
void comparison(std::span<const Track> tracks,const std::filesystem::path& dest) {
    std::filesystem::create_directories(dest);
    auto summary=report(dest/"comparison.tsv",
        "course\tskill\tarm\tsame_input_ticks\ttrack_distance_m\tspeed_m_s\tbrake_j\ttire_j\tfinish\ttime_s");
    for (const auto id:{"oxide","hoarfrost","gantry","basaltrun"}) {
        const auto& track=track_by_id(tracks,id);
        const std::string_view course=id;
        const std::size_t car=course=="oxide"?2:course=="hoarfrost"?9:course=="gantry"?10:11;
        const double wet=course=="oxide"?.88:track.course().rain;
        const auto reference=setup(track,wet);
        auto tuned=reference;
        if (course=="oxide") tuned.brake_bias=.025;
        else if (course=="hoarfrost") tuned.pressure_kpa=170;
        else if (course=="gantry") tuned.spring_scale=1.18;
        else tuned.final_scale=1.15;
        for (const auto difficulty:{.40,.72}) {
            const Rules rules{Format::trial,1,1,wet,difficulty,61,false};
            Race standard(track,rules,car,reference), modified(track,rules,car,tuned);
            auto base=replay_header(standard), variant=replay_header(modified);
            const auto stem=std::string(id)+(difficulty<.5?"-steady":"-fast");
            auto telemetry_a=std::ofstream(dest/(stem+"-base.csv"));
            auto telemetry_b=std::ofstream(dest/(stem+"-tuned.csv"));
            check(static_cast<bool>(telemetry_a)&&static_cast<bool>(telemetry_b),"comparison telemetry open failed");
            telemetry_header(telemetry_a);telemetry_header(telemetry_b);
            PursuitState driver;
            while (!standard.done()&&!modified.done()&&standard.tick()<max_ticks) {
                auto control=standard.planned_control(0,driver);
                if (standard.seconds()>=8&&standard.seconds()<9) {control.throttle=0;control.brake=.85;}
                const auto input=RecordedControl::from(control);
                base.ticks.push_back(input);variant.ticks.push_back(input);
                standard.step(input.to_control());modified.step(input.to_control());
                if (standard.tick()%12==0||standard.done()||modified.done()) {
                    telemetry_sample(telemetry_a,standard);
                    telemetry_sample(telemetry_b,modified);
                }
            }
            check(standard.done()||modified.done(),"comparison reached tick ceiling");
            for (const auto& pair:{std::pair{&standard,&base},std::pair{&modified,&variant}}) {
                const auto* race=pair.first;
                const auto& e=race->player();
                const std::string arm=race==&standard?"base":"tuned";
                seal_replay(*pair.second,*race);
                write_replay(dest/(stem+"-"+arm+".replay"),*pair.second);
                summary<<id<<'\t'<<difficulty<<'\t'<<arm<<'\t'<<race->tick()<<'\t'<<e.progress
                       <<'\t'<<e.vehicle.speed()<<'\t'<<e.vehicle.energy.brakes<<'\t'<<e.vehicle.energy.tire
                       <<'\t'<<outcome_name(e.outcome)<<'\t'<<e.finish_time<<std::endl;
            }
            if (course=="hoarfrost"&&difficulty==.40) {
                auto duel=report(dest/"hoarfrost-full-laps.tsv",
                    "arm\tsame_input_ticks\tfinish_tick\tfinish_s\tbrakes_j\ttire_j\tpenalty_s");
                finish_comparison(standard,std::move(base),dest,"base",duel);
                finish_comparison(modified,std::move(variant),dest,"tuned",duel);
            }
        }
    }
}
void courses(std::span<const Track> tracks,const std::filesystem::path& dest) {
    std::filesystem::create_directories(dest);
    auto out=report(dest/"course-check.tsv","subject\ttrack\tcar\toutcome\tseconds\tsectors\tpenalty");
    const auto probe=[&](const Track& t,std::size_t car,bool fleet) {
        const double wet=std::min(.80,t.course().rain);
        Race race(t,{Format::trial,1,1,wet,.57,101,false},car,setup(t,wet));
        run(race);
        const auto& e=race.player();
        out<<(fleet?"fleet":"course")<<'\t'<<t.course().id<<'\t'<<vehicles()[car].id<<'\t'
           <<outcome_name(e.outcome)<<'\t'<<e.finish_time<<'\t'<<e.sectors.size()<<'\t'<<e.penalty<<std::endl;
        check(e.outcome==Outcome::finished&&e.sectors.size()==6,"course or vehicle trial failed");
    };
    for (const auto& t:tracks) probe(t,2,false);
    for (std::size_t car=0;car<vehicles().size();++car) probe(track_by_id(tracks,"gantry"),car,true);
}
void heldout(std::span<const Track> tracks,const std::filesystem::path& dest,unsigned shard) {
    check(shard<6,"held-out shard must be 0 through 5");
    std::filesystem::create_directories(dest);
    auto out=report(dest/("ai-"+std::to_string(shard)+".tsv"),
        "race\tseed\ttrack\tcar\tentrant\toutcome\tseconds\tsectors\tcontacts\tpenalty\tresets\tserviced\tticks");
    for (unsigned i=shard*100;i<(shard+1)*100;++i) {
        const auto round=(i*17)%events().size();
        const auto& t=track_by_id(tracks,events()[round].track);
        auto rules=career_rules(round,.46+(i%7)*.073,false);
        rules.seed=7201+i*13;
        rules.wetness=(i%9)*.125;
        const auto car=(i/7)%vehicles().size();
        Race race(t,rules,car,setup(t,rules.wetness),i%rules.entrants);
        std::filesystem::path witness;
        if (i%100==0) witness=dest/("heldout-"+std::to_string(i)+".replay");
        run(race,witness);
        std::size_t index=0;
        for (const auto& e:race.entrants())
            out<<i<<'\t'<<rules.seed<<'\t'<<t.course().id<<'\t'<<vehicles()[e.car].id<<'\t'<<index++
               <<'\t'<<outcome_name(e.outcome)<<'\t'<<e.finish_time<<'\t'<<e.sectors.size()<<'\t'<<e.contacts
               <<'\t'<<e.penalty<<'\t'<<e.resets<<'\t'<<e.serviced<<'\t'<<race.tick()<<'\n';
        out.flush();
    }
}
void replay(const Replay& input,const Track& track,std::ostream& out) {
    out<<std::setprecision(17);
    std::array<std::size_t,12> seen{};
    const auto race=replay_race(input,track,true,[&](const Race& frame){
        for (std::size_t i=0;i<frame.entrants().size();++i) {
            const auto& lane=frame.entrants()[i];
            if (lane.sectors.size()==seen[i]) continue;
            const auto& gate=track.gates()[seen[i]%track.gates().size()];
            const auto a=lane.previous.position,b=lane.vehicle.position;
            out<<"gate\t"<<i<<'\t'<<++seen[i]<<'\t'<<frame.tick()<<'\t'<<lane.sectors.back()
               <<'\t'<<a.x<<'\t'<<a.y<<'\t'<<a.z<<'\t'<<b.x<<'\t'<<b.y<<'\t'<<b.z
               <<'\t'<<gate.center.x<<'\t'<<gate.center.y<<'\t'<<gate.center.z<<'\t'<<gate.tangent.x<<'\t'<<gate.tangent.z
               <<'\t'<<gate.half_width<<'\n';
        }
    });
    out<<"state\t"<<race.state_hash()<<'\t'<<race.tick()<<'\n';
    const auto order=race.standings();
    for (auto i:order) {
        const auto& e=race.entrants()[i];
        out<<"entrant\t"<<i<<'\t'<<outcome_name(e.outcome)<<'\t'<<e.finish_time<<'\t'<<e.delay<<'\t'<<e.penalty<<'\t'
           <<e.laps<<'\t'<<e.serviced<<'\t'<<e.vehicle.fuel<<'\t'<<e.vehicle.damage<<'\t'
           <<e.vehicle.wheels[0].temperature<<'\t'<<e.vehicle.wheels[0].wear<<'\t'<<e.contacts;
        for (double sector:e.sectors) out<<'\t'<<sector;
        out<<'\n';
        for (double lap:e.lap_times) out<<"lap\t"<<i<<'\t'<<lap<<'\n';
    }
    const auto& v=race.player().vehicle;
    out<<"motion\t"<<race.player().progress<<'\t'<<v.speed()<<'\t'<<v.energy.brakes<<'\t'<<v.energy.tire<<'\n';
}
}
