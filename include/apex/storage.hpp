#pragma once
#include "apex/race.hpp"
#include <functional>

namespace apex {
struct Settings {
    double volume{.45}, deadzone{.13}, difficulty{.57};
    bool effects{true}, shake{true}, large_text{}, wheel{};
    int throttle_axis{5},brake_axis{4},steer_axis{0};
    bool invert_throttle{}, invert_brake{}, invert_steer{};
    std::array<int,7> keys{87,83,65,68,82,69,67};
};
Control analog_control(const Settings&,std::span<const float> axes);
struct Record {
    std::string track,car;
    Format format{Format::trial};
    int wetness{};
    double seconds{};
};
struct RoundProgress {
    int grid{-1}, car{-1};
    unsigned heat{};
    std::array<unsigned,12> heat_points{};
    std::array<double,12> heat_times{};
};
struct Profile {
    Profile();
    std::array<unsigned,event_count> medals{};
    std::array<RoundProgress,event_count> rounds{};
    std::array<Tune,vehicle_count> tunes{};
    std::array<double,vehicle_count> damage{};
    std::array<double,vehicle_count> fuel{};
    std::vector<Record> records;
    Settings settings;
    unsigned credits{150};
    std::size_t selected{};
    unsigned cleared() const;
    unsigned points() const;
    bool unlocked(std::size_t car) const;
    bool repair(std::size_t car);
    bool refuel(std::size_t car);
    bool complete() const { return cleared()==event_count; }
    bool qualified(std::size_t round) const;
    bool post_qualifying(std::size_t round,const Race&);
    Race enter(std::size_t round,const Track&,bool qualifying) const;
    void add_record(const Race&);
    unsigned post_result(std::size_t round,const Race& race);
};
Profile read_profile(const std::filesystem::path&);
void write_profile(const std::filesystem::path&,const Profile&);
void atomic_write(const std::filesystem::path&,const std::function<void(std::ostream&)>&);
std::filesystem::path asset_root();
const Track& track_by_id(std::span<const Track>,std::string_view);

struct RecordedControl {
    int throttle{},brake{},steer{};
    unsigned buttons{};
    static RecordedControl from(Control);
    Control to_control() const;
};
struct Replay {
    std::string track;
    std::size_t car{};
    Rules rules;
    Tune tune;
    int grid{};
    StartingCondition start;
    Outcome outcome{};
    double finish_time{};
    unsigned gates{}, laps{};
    std::uint64_t hash{};
    std::vector<RecordedControl> ticks;
};
bool ghost_eligible(const Race&);
std::filesystem::path ghost_path(const std::filesystem::path&,std::string_view track,std::size_t car,double wetness);
Replay replay_header(const Race&,int grid=0);
void seal_replay(Replay&,const Race&);
Replay read_replay(const std::filesystem::path&);
void write_replay(const std::filesystem::path&,const Replay&);
Race replay_race(const Replay&,const Track&,bool verify=true,
                 const std::function<void(const Race&)>& observe={});
void telemetry_header(std::ostream&);
void telemetry_sample(std::ostream&,const Race&,std::size_t index=0);
}
