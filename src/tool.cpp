#include "apex/storage.hpp"
#include "career_tool.hpp"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace {
using namespace apex;
using Clock=std::chrono::steady_clock;
constexpr std::uint64_t cutoff=280000;

void require(bool condition,std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}
void result(const Race& race,std::ostream& out) {
    const auto& e=race.player();
    out<<std::setprecision(12)<<race.track().course().id<<','<<vehicles()[e.car].id<<','<<outcome_name(e.outcome)
       <<','<<e.finish_time<<','<<e.sectors.size()<<','<<e.laps<<','<<e.penalty<<','<<e.resets<<','<<e.serviced
       <<','<<e.departures<<','<<race.state_hash()<<','<<race.tick()<<'\n';
}
Tune road_setup(double wet,std::size_t car) {
    return Tune{wet>.43?Compound::rain:car==0?Compound::road:Compound::gravel};
}
void cook(std::span<const Track> tracks,const std::filesystem::path& dest) {
    std::filesystem::create_directories(dest);
    atomic_write(dest/"courses.csv",[&](std::ostream& out) {
        out<<"id,environment,type,length_m,samples,sectors,min_grip,max_grip\n";
        for (const auto& t:tracks) {
            const auto id=t.course().id;
            atomic_write(dest/(id+".course"),[&](auto& file){write_course(t.course(),file);});
            atomic_write(dest/(id+".obj"),[&](auto& file){t.export_obj(file);});
            atomic_write(dest/(id+"-timing.csv"),[&](auto& file){
                file<<"sector,distance_m,x_m,y_m,z_m,half_width_m\n";
                unsigned i{};
                for (const auto& g:t.gates())
                    file<<++i<<','<<g.distance<<','<<g.center.x<<','<<g.center.y<<','<<g.center.z<<','<<g.half_width<<'\n';
            });
            double lower=10,upper=0;
            for (const auto& p:t.road()) for (const auto m:{p.left,p.right}) {
                const auto grip=surface_grip(m,t.course().rain);lower=std::min(lower,grip);upper=std::max(upper,grip);
            }
            out<<id<<','<<t.course().environment<<','<<(t.course().closed?"closed":"open")<<','<<t.length()
               <<','<<t.road().size()<<','<<t.gates().size()<<','<<lower<<','<<upper<<'\n';
        }
    });
}
void recording(Race& race,const std::filesystem::path& dest,std::string_view name,bool demand_finish=true) {
    std::filesystem::create_directories(dest);
    std::ofstream telemetry(dest/(std::string(name)+".csv"));
    require(static_cast<bool>(telemetry),"could not open telemetry sink");
    telemetry_header(telemetry);
    auto replay=replay_header(race);
    PursuitState state;
    while (race.player().outcome==Outcome::running&&race.tick()<cutoff) {
        auto control=race.planned_control(0,state);
        // The wet brake probe uses a fixed control pulse in both arms.
        if (name.starts_with("oxide-")&&race.seconds()>=8.5&&race.seconds()<9.22) {
            control.throttle=0; control.brake=1;
        }
        auto input=RecordedControl::from(control);
        replay.ticks.push_back(input);
        race.step(input.to_control());
        if (race.tick()%6==0||race.player().outcome!=Outcome::running) telemetry_sample(telemetry,race);
    }
    require(race.tick()<cutoff,"recording reached tick ceiling");
    if (demand_finish) require(race.player().outcome==Outcome::finished,"recorded run did not finish");
    seal_replay(replay,race);
    write_replay(dest/(std::string(name)+".replay"),replay);
    replay_race(read_replay(dest/(std::string(name)+".replay")),race.track());
    result(race,std::cout);
}
void walkthrough(std::span<const Track> tracks,const std::filesystem::path& dest) {
    const auto& track=track_by_id(tracks,"oxide");
    const auto& event=preview_events()[6];
    const auto rules=event_rules(event,.57,19);
    auto tune=Tune{Compound::rain,TireLaw::fitted,.05,.92,1.11,true,true};
    Race assisted(track,rules,2,tune);
    recording(assisted,dest,"oxide-assisted");
    tune.abs=false;tune.tcs=false;
    Race unassisted(track,rules,2,tune);
    recording(unassisted,dest,"oxide-unassisted");
}
void campaign(std::span<const Track> tracks,const std::filesystem::path& dest) {
    std::filesystem::create_directories(dest);
    const auto save=dest/"fresh.save";
    require(!std::filesystem::exists(save),"campaign requires a fresh save path");
    Profile p=read_profile(save);
    std::ofstream out(dest/"campaign.csv");
    require(static_cast<bool>(out),"could not open campaign observations");
    out<<"round,track,outcome,time,gates,penalty,medal,credits,unlocked_rounds,serviced\n";
    for (std::size_t i=0;i<events().size();++i) {
        const auto& event=events()[i];
        const auto car=p.unlocked(i%vehicles().size())?i%vehicles().size():0;
        auto tune=road_setup(event.wetness,car);
        if (event.track=="oxide") tune=Tune{Compound::rain,TireLaw::fitted,.05,.92,1.11,true,true};
        Race race(track_by_id(tracks,event.track),event_rules(event,.57,static_cast<unsigned>(i+1)),car,tune,0,
                  {p.fuel[car],p.damage[car]});
        if (event.track=="oxide") recording(race,dest,"campaign-wet");
        else while (race.player().outcome==Outcome::running&&race.tick()<cutoff) race.step({},true);
        const auto medal=p.post_result(i,race);
        out<<std::setprecision(12)<<i+1<<','<<event.track<<','<<outcome_name(race.player().outcome)<<','
           <<race.player().finish_time<<','<<race.player().sectors.size()<<','<<race.player().penalty<<','
           <<medal<<','<<p.credits<<','<<p.cleared()<<','<<race.player().serviced<<'\n';
        out.flush();
        result(race,std::cout);
        require(medal>0&&p.cleared()==i+1,"campaign progression halted");
        write_profile(save,p);
        p=read_profile(save);
        require(p.cleared()==i+1,"campaign save lost completed event");
    }
}
void profiles(std::span<const Track> tracks,const std::filesystem::path& dest) {
    const auto& track=track_by_id(tracks,"saltglass");
    for (std::size_t i=0;i<vehicles().size();++i) {
        Race race(track,{Format::trial,1,1,.09,.57,1,false},i,road_setup(.09,i));
        recording(race,dest,vehicles()[i].id);
    }
}

void paired(std::span<const Track> tracks,const std::filesystem::path& dest,unsigned pairs) {
    require(pairs>0&&pairs<=200,"pair count out of range");
    std::filesystem::create_directories(dest);
    std::ofstream out(dest/"paired.csv");
    require(static_cast<bool>(out),"could not open pair observations");
    out<<"pair,seed,arm,wetness,track,car,outcome,time,sectors,laps,penalty,resets,serviced,departures,state,ticks\n";
    for (unsigned i=0;i<pairs;++i) {
        const auto& track=tracks[i%tracks.size()];
        const auto car=(i/tracks.size())%vehicles().size();
        const double wet=static_cast<double>(i%9)*.125;
        for (const bool baseline:{true,false}) {
            const Rules rules{Format::trial,1,1,wet,.57,i+100,baseline};
            Race race(track,rules,car,road_setup(wet,car));
            while (!race.done()&&race.tick()<cutoff) race.step({},true);
            out<<i<<','<<rules.seed<<','<<(baseline?"fixed":"planner")<<','<<wet<<',';
            result(race,out);
        }
        out.flush();
        if ((i+1)%25==0) std::cout<<"AI pairs "<<i+1<<'/'<<pairs<<std::endl;
    }
}
void races(std::span<const Track> tracks,const std::filesystem::path& dest,unsigned count) {
    require(count>0&&count<=300,"race count out of range");
    std::filesystem::create_directories(dest);
    std::ofstream out(dest/"races.csv");
    require(static_cast<bool>(out),"could not open race observations");
    out<<"race,seed,track,format,wetness,entrant,car,outcome,time,sectors,penalty,resets,serviced,departures,ticks,state\n";
    for (unsigned i=0;i<count;++i) {
        const auto& track=tracks[i%tracks.size()];
        const auto car=(i/3)%vehicles().size();
        const bool standard=(i/tracks.size())%5!=4;
        const auto& event=events()[i%events().size()];
        auto rules=standard?Rules{track.course().closed?Format::circuit:Format::sprint,1,4,.0,.57,i+701,false}
                           :event_rules(event,.57,i+701);
        rules.wetness=static_cast<double>(i%5)*.25;
        Race race(track,rules,car,road_setup(rules.wetness,car));
        while (!race.done()&&race.tick()<cutoff) race.step({},true);
        for (std::size_t j=0;j<race.entrants().size();++j) {
            const auto& e=race.entrants()[j];
            out<<std::setprecision(12)<<i<<','<<rules.seed<<','<<track.course().id<<','<<static_cast<int>(rules.format)
               <<','<<rules.wetness<<','<<j<<','<<vehicles()[e.car].id<<','<<outcome_name(e.outcome)<<','<<e.finish_time
               <<','<<e.sectors.size()<<','<<e.penalty<<','<<e.resets<<','<<e.serviced<<','<<e.departures<<','
               <<race.tick()<<','<<race.state_hash()<<'\n';
        }
        out.flush();
        if ((i+1)%25==0) std::cout<<"Races "<<i+1<<'/'<<count<<std::endl;
    }
}
void benchmark(std::span<const Track> tracks,const std::filesystem::path& dest) {
    const auto& track=track_by_id(tracks,"ashfall");
    Race race(track,{Format::mixed,4,12,.66,.57,913,false},7,road_setup(.66,7));
    std::filesystem::create_directories(dest);
    std::ofstream out(dest/"ticks.csv");
    out<<"tick,cars,ns\n";
    for (int i=0;i<21600;++i) {
        const auto before=Clock::now();
        race.step({},true);
        const auto after=Clock::now();
        if (i<360) continue;
        out<<race.tick()<<','<<race.entrants().size()<<','
           <<std::chrono::duration_cast<std::chrono::nanoseconds>(after-before).count()<<'\n';
        require(!race.done(),"benchmark workload finished prematurely");
    }
}
void soak(std::span<const Track> tracks,const std::filesystem::path& dest,unsigned seconds) {
    require(seconds>=120&&seconds<=14400,"soak duration outside 120 to 14400 simulated seconds");
    std::filesystem::create_directories(dest);
    std::ofstream out(dest/"soak.csv");
    out<<"target,segment,track,ticks,elapsed_sim,state,done\n";
    unsigned completed{},segment{};
    const unsigned goal=seconds*120;
    while (completed<goal) {
        const auto& t=tracks[segment%tracks.size()];
        const double wet=(segment%7)/6.;
        Race race(t,{t.course().closed?Format::circuit:Format::sprint,1,4,wet,.57,segment+361,false},
                  segment%vehicles().size(),road_setup(wet,segment%vehicles().size()));
        const unsigned limit=std::min(36000u,goal-completed);
        while (!race.done()&&race.tick()<limit) {
            race.step({},true);
            if (race.tick()%120==0)
                for (const auto& e:race.entrants()) require(finite(e.vehicle),"nonfinite soak state");
        }
        require(race.tick()>0,"soak made no progress");
        completed+=static_cast<unsigned>(race.tick());
        out<<goal<<','<<segment<<','<<t.course().id<<','<<race.tick()<<','<<completed/120.<<','<<race.state_hash()
           <<','<<race.done()<<'\n';
        ++segment;
    }
    std::cout<<"Soak "<<completed<<" ticks in "<<segment<<" sessions\n";
}
}

int main(int argc,char** argv) {
    try {
        require(argc>=3,"usage: apex-tool cook|campaign|profiles|walkthrough|verify-replay|import-ghost|paired|races|bench|soak OUTPUT [COUNT]");
        const std::string_view method=argv[1];
        const std::filesystem::path dest(argv[2]);
        const auto tracks=load_tracks(asset_root()/"tracks");
        if (method=="career-audit") career_tool::audit(tracks,dest);
        else if (method=="career-playthrough") career_tool::playthrough(tracks,dest,argc>3?std::stoul(argv[3]):0);
        else if (method=="course-check") career_tool::courses(tracks,dest);
        else if (method=="career-ai") career_tool::heldout(tracks,dest,argc>3?std::stoul(argv[3]):0);
        else if (method=="audit-replay") {
            const auto replay=read_replay(dest);
            career_tool::replay(replay_race(replay,track_by_id(tracks,replay.track)),std::cout);
        } else if (method=="cook") cook(tracks,dest);
        else if (method=="campaign") campaign(tracks,dest);
        else if (method=="profiles") profiles(tracks,dest);
        else if (method=="walkthrough") walkthrough(tracks,dest);
        else if (method=="verify-replay") {
            const auto replay=read_replay(dest);
            const auto race=replay_race(replay,track_by_id(tracks,replay.track));
            result(race,std::cout);
        } else if (method=="import-ghost") {
            require(argc==4,"usage: apex-tool import-ghost REPLAY STATE_DIR");
            const auto replay=read_replay(dest);
            require(replay.rules.format==Format::trial&&replay.rules.entrants==1,"only solo time trial ghosts can be shared");
            const auto race=replay_race(replay,track_by_id(tracks,replay.track));
            require(race.player().outcome==Outcome::finished&&race.player().penalty==0&&std::isfinite(race.player().best_lap),
                    "ghost must have a clean finish");
            const auto path=ghost_path(argv[3],replay.track,replay.car,replay.rules.wetness);
            if (std::filesystem::exists(path)) {
                const auto old=read_replay(path);
                const auto verified=replay_race(old,race.track());
                require(!std::isfinite(verified.player().best_lap)||verified.player().best_lap>race.player().best_lap,
                        "an equal or faster verified ghost is already present");
            }
            write_replay(path,replay);
            std::cout<<path.string()<<'\n';
        } else if (method=="paired") paired(tracks,dest,argc>3?std::stoul(argv[3]):200);
        else if (method=="races") races(tracks,dest,argc>3?std::stoul(argv[3]):300);
        else if (method=="bench") benchmark(tracks,dest);
        else if (method=="soak") soak(tracks,dest,argc>3?std::stoul(argv[3]):7200);
        else throw std::runtime_error("unknown command");
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<"apex-tool: "<<e.what()<<'\n';
        return 1;
    }
}
