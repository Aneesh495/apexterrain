#pragma once
#include "apex/presentation.hpp"
#include <atomic>
#include <fstream>
#include <memory>
#include <optional>

namespace apex::ui {
enum class Page { home, campaign, free_drive, garage, settings, guide, workshop, records, credits, race, pause, result };
enum class RunKind { career, free_drive, qualifying, replay };
class MotorAudio {
public:
    MotorAudio();
    ~MotorAudio();
    void update(const Vehicle*,double volume);
private:
    static void stream(void*,unsigned);
    static MotorAudio* self_;
    AudioStream stream_{};
    bool enabled_{};
    std::atomic<float> rpm_{0}, rough_{0}, gas_{0}, volume_{0};
    float phase_{}, filtered_{};
    std::uint32_t noise_{0x842873a1};
};
class Fonts {
public:
    Fonts();
    ~Fonts();
    Font label,regular,display;
private:
    std::vector<Font> allocated_;
    Font load(std::initializer_list<const char*> paths,int size);
};
struct Frame {
    float width{},height{};
    int focus{},used{},previous{};
    bool activate{};
    void begin();
    bool button(Font,Rectangle,const std::string&,const std::string& info={},bool enabled=true,bool strong=false);
};
struct LiveSample {
    std::array<double,4> load,slip;
    std::array<bool,4> abs;
};

class Game {
public:
    Game(std::filesystem::path state,std::filesystem::path capture,bool real_time_capture,bool career_capture=false);
    void loop();
private:
    void page(Page);
    void persist();
    void begin(RunKind,const Track&,Rules,int grid=0);
    void begin(RunKind,Race);
    void start_event(bool qualify=false);
    void select_round(std::size_t);
    bool trial_unlocked() const;
    void begin_verified_replay();
    void update(double dt);
    void tick(Control);
    void finish();
    void draw();
    void menu();
    void draw_home(float x,float y,float w);
    void draw_campaign(float x,float y,float w);
    void draw_free(float x,float y,float w);
    void draw_garage(float x,float y,float w);
    void draw_settings(float x,float y,float w);
    void draw_guide(float x,float y,float w);
    void draw_workshop(float x,float y,float w);
    void draw_records(float x,float y,float w);
    void draw_credits(float x,float y,float w);
    void draw_hud();
    void draw_telemetry(Rectangle);
    void draw_overlay(bool result);
    void select_course(const Track&,double wetness);
    void export_workshop();
    bool accelerated_capture() const { return !real_time_capture_&&(career_capture_||capture_phase_>=5); }
    void pilot_capture(double dt);
    void pilot_career_capture(double dt);
    Control input(double dt);
    void emit_capture(const char* filename);
    Rectangle row(float x,float y,float w,float h=43) const;
    bool button(Rectangle,const std::string&,const std::string& detail={},bool enabled=true,bool strong=false);
    const Track& selected_track() const;
    const Event& selected_event() const;
    void section(const std::string&,float x,float y);

    std::filesystem::path state_,capture_,save_path_;
    std::vector<Track> tracks_;
    Profile profile_;
    Scene scene_;
    Fonts fonts_;
    MotorAudio audio_;
    Frame frame_;
    Page page_{Page::home};
    RunKind kind_{RunKind::free_drive};
    std::unique_ptr<Race> race_,ghost_race_;
    Replay record_;
    std::optional<Replay> play_,ghost_;
    std::optional<Course> work_;
    std::unique_ptr<Track> workshop_track_;
    std::deque<LiveSample> samples_;
    std::ofstream telemetry_;
    std::size_t free_track_{},round_{},node_{},played_{},ghost_tick_{};
    int free_mode_{},camera_{},binding_{-1},medal_{},capture_phase_{};
    double accumulator_{},steered_{},free_wetness_{-1},capture_time_{};
    std::string notice_,capture_pending_;
    bool career_capture_{},show_telemetry_{},coach_{},qualification_passed_{},resume_{},capture_exit_{},restart_{},persisted_result_{},pilot_{},real_time_capture_{};
    PursuitState pilot_state_;
};
}
