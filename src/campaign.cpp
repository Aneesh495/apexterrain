#include "apex/race.hpp"

namespace apex {
namespace {
constexpr std::array<Event,preview_event_count> preview{{
        {"Club License","saltglass",Format::trial,1,1,76,0},
        {"Breakwater Dash","brine",Format::sprint,1,4,72,.22},
        {"Red Dust Trophy","rustwell",Format::circuit,1,5,92,0},
        {"Quarry Notes","switchyard",Format::stage,1,4,84,.13},
        {"Under the Canopy","larchgate",Format::mixed,1,5,116,.68},
        {"Green Torrent","mossline",Format::stage,1,4,94,.70},
        {"Terminal at Dusk","oxide",Format::mixed,1,6,108,.88},
        {"Last Shift","foundry",Format::sprint,1,5,76,.28},
        {"Summit Relay","cairn",Format::endurance,2,5,186,.32},
        {"Traverse Trial","scree",Format::trial,1,1,96,.26},
        {"Ashfall Knockout","ashfall",Format::elimination,3,4,120,.06},
        {"Crater Final","cinder",Format::stage,1,5,106,.40},
}};
constexpr std::array<Event,event_count> career{{
    preview[0],
    preview[1],
    {"Windward Brake Test","windward",Format::trial,1,1,77,0,Start::flying},
    {"Tideworks Cup","tideworks",Format::circuit,1,4,87,.07},
    {"Crosswind Sprint","windward",Format::sprint,1,4,76,.25},
    {"Banking License","tideworks",Format::trial,1,1,84,.24},
    preview[2],
    preview[3],
    {"Ochre Standing Stage","ochre",Format::stage,1,3,98,.10},
    {"Dry Fork Out and Back","dryfork",Format::stage,1,3,99,.31},
    {"Bench Flying Stage","ochre",Format::stage,1,3,95,.34,Start::flying},
    {"Fork Split","dryfork",Format::sprint,1,4,102,.21},
    preview[4],
    preview[5],
    {"Alder Rain Notes","alder",Format::stage,1,3,100,.68,Start::standing,.92},
    {"Hoarfrost Cup","hoarfrost",Format::circuit,1,4,110,.66},
    {"Alder Night Run","alder",Format::mixed,1,1,102,.92,Start::standing,-1,true},
    {"Snowline Trial","hoarfrost",Format::trial,1,1,115,.86,Start::flying},
    preview[6],
    preview[7],
    {"Gantry Split Test","gantry",Format::trial,1,1,107,.29,Start::flying},
    {"Ballast Rotation","ballast",Format::circuit,1,5,118,.10,Start::standing,.55},
    {"Proving Ground Service","gantry",Format::endurance,2,4,209,.32},
    {"Night Freight","ballast",Format::mixed,1,4,124,.65,Start::standing,.83,true},
    preview[8],
    preview[9],
    {"Glacier Ascent","glacier",Format::stage,1,3,113,.46},
    {"Basalt Descent","basaltrun",Format::sprint,1,4,108,.18},
    {"Shelf Changeover","glacier",Format::trial,1,1,117,.37,Start::flying,.80},
    {"Runoff Pursuit","basaltrun",Format::pursuit,1,4,115,.48,Start::pursuit},
    preview[10],
    preview[11],
    {"Flint Heat Cup","switchback",Format::rallycross,1,4,121,.18,Start::standing,-1,false,3},
    {"Caldera Long Race","caldera",Format::endurance,2,4,215,.37,Start::standing,.67},
    {"Flint Pursuit","switchback",Format::pursuit,1,4,123,.26,Start::pursuit},
    {"Ember Championship","caldera",Format::rallycross,1,4,133,.52,Start::standing,.74,true,2},
}};
constexpr std::array<std::string_view,6> tiers{
    "Club License","Gravel Stages","Forest and Snow","Factory Challenge","High Country","Ember Finals"
};
}
std::span<const Event> preview_events() { return preview; }
std::span<const Event> events() { return career; }
std::string_view tier_name(std::size_t index) { return tiers.at(index/events_per_tier); }
std::size_t preview_round(std::size_t index) {
    return index/2*events_per_tier+index%2;
}
double qualifying_target(const Event& event) {
    return event.format==Format::elimination?event.target*.75:event.target/event.laps;
}
Rules event_rules(const Event& e,double difficulty,unsigned seed) {
    return {e.format,e.laps,e.grid,e.wetness,difficulty,seed,false};
}
Rules career_rules(std::size_t round,double difficulty,bool qualifying,unsigned heat) {
    const auto& event=career.at(round);
    auto rules=event_rules(event,difficulty,static_cast<unsigned>((round+1)*11+heat));
    rules.championship=true;
    rules.start=event.start;
    rules.final_wetness=event.final_wetness;
    rules.night=event.night;
    if (heat) {
        rules.wetness=unit(rules.wetness+heat*.08);
        if (rules.final_wetness>=0) rules.final_wetness=unit(rules.final_wetness+heat*.08);
    }
    if (qualifying) {
        rules.format=Format::qualifying;
        rules.laps=1;
        rules.entrants=1;
        rules.final_wetness=-1;
        rules.start=Start::standing;
    }
    return rules;
}
}
