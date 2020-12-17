#pragma once
#include "apex/vehicle.hpp"
#include <cstdint>
#include <limits>

namespace apex {
enum class Format { practice, qualifying, sprint, circuit, trial, stage, mixed, endurance, elimination, rallycross, pursuit };
enum class Outcome { running, finished, eliminated, dnf, disqualified };
enum class Start { standing, flying, pursuit };
struct Rules {
    Format format{Format::practice};
    int laps{1}, entrants{1};
    double wetness{}, difficulty{.57};
    unsigned seed{1};
    bool baseline{};
    Start start{};
    double final_wetness{-1};
    bool night{}, championship{};
    bool operator==(const Rules&) const = default;
};
std::string_view format_name(Format);
std::string_view outcome_name(Outcome);
struct StartingCondition {
    double fuel{-1}, damage{};
    bool operator==(const StartingCondition&) const = default;
};
struct Entrant {
    std::size_t car{};
    Tune tune;
    Vehicle vehicle,previous;
    Control control;
    Outcome outcome{Outcome::running};
    unsigned next_gate{}, laps{}, resets{}, departures{}, finish_place{};
    double delay{}, penalty{}, elapsed{}, lap_start{}, finish_time{};
    double best_lap{std::numeric_limits<double>::infinity()};
    double progress{},legal_distance{},off_time{},stuck{},service_time{},danger_time{};
    double cleared_distance{}, sector_time{};
    unsigned contacts{};
    bool serviced{},was_illegal{};
    std::vector<double> sectors;
    std::vector<double> lap_times;
};
struct PursuitState {
    double line{}, recovery{};
};
struct Opponent {
    Vec position,velocity;
    double distance{}, lateral{}, speed{};
};
class Planner {
public:
    Planner(const Track&, double wetness);
    Control drive(const Entrant&,std::span<const Entrant>,double difficulty,
                  PursuitState&,bool baseline,double pit_distance,double wetness) const;
    double profiled_speed(double distance) const;
private:
    const Track* track_;
    double wetness_;
    std::vector<double> speeds_;
};
class Race {
public:
    Race(const Track&, Rules, std::size_t player_car, Tune={},int starting_slot=0,StartingCondition={});
    void step(Control player={},bool autopilot=false);
    bool done() const;
    double wetness() const;
    const Track& track() const { return *track_; }
    const Rules& rules() const { return rules_; }
    int starting_slot() const { return starting_slot_; }
    StartingCondition starting_condition() const { return starting_; }
    const std::vector<Entrant>& entrants() const { return entrants_; }
    const Entrant& player() const { return entrants_.front(); }
    std::vector<std::size_t> standings() const;
    std::uint64_t tick() const { return tick_; }
    double seconds() const { return static_cast<double>(tick_)*tick_seconds-3.; }
    double pit_distance(std::size_t lane=0) const { return track_->start()+44.+11.*static_cast<double>(lane); }
    std::uint64_t state_hash() const;
    Control planned_control(std::size_t index,PursuitState&,bool baseline=false) const;
private:
    void update_entrant(Entrant&);
    void finish(Entrant&,Outcome,double);
    void recover(Entrant&);
    const Track* track_;
    Rules rules_;
    Planner planner_;
    StartingCondition starting_;
    std::vector<Entrant> entrants_;
    std::vector<PursuitState> pursuits_;
    std::uint64_t tick_{};
    unsigned finishers_{}, elimination_round_{};
    int starting_slot_{};
};
struct Event {
    std::string_view title,track;
    Format format;
    int laps,grid;
    double target,wetness;
    Start start{};
    double final_wetness{-1};
    bool night{};
    unsigned heats{1};
};
inline constexpr std::size_t preview_event_count=12, events_per_tier=6, event_count=36;
std::span<const Event> preview_events();
std::span<const Event> events();
std::string_view tier_name(std::size_t index);
std::size_t preview_round(std::size_t index);
double qualifying_target(const Event&);
Rules event_rules(const Event&,double difficulty=.57,unsigned seed=1);
Rules career_rules(std::size_t round,double difficulty,bool qualifying,unsigned heat=0);
}
