#include "game_ui.hpp"
#include <rlgl.h>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace apex::ui {
namespace {
void screenshot(const std::filesystem::path& file) {
    rlDrawRenderBatchActive();
    auto image=LoadImageFromScreen();
    const auto path=file.string();
    const bool saved=ExportImage(image,path.c_str());
    UnloadImage(image);
    if (!saved) throw std::runtime_error("could not export render capture");
}
}
Game::Game(std::filesystem::path state,std::filesystem::path capture,bool real_time_capture,bool career_capture)
    :state_(std::move(state)),capture_(std::move(capture)),tracks_(load_tracks(asset_root()/"tracks")),
     career_capture_(career_capture),real_time_capture_(real_time_capture) {
    save_path_=state_/"career.save";
    const auto recovery=state_/"career-recovered.save";
    try { profile_=read_profile(save_path_); }
    catch (const std::exception&) {
        save_path_=recovery;
        try {
            profile_=read_profile(save_path_);
            notice_="Original save preserved. Using recovery profile.";
        } catch (const std::exception&) {
            save_path_.clear();
            notice_="Career and recovery saves could not be read. Saving suspended.";
        }
    }
    round_=std::min<std::size_t>(profile_.cleared(),events().size()-1);
    select_course(tracks_.front(),tracks_.front().course().rain);
    if (!capture_.empty()) std::filesystem::create_directories(capture_);
}
void Game::loop() {
    SetTargetFPS(capture_.empty()?120:60);
    std::ofstream frames;
    if (!capture_.empty()) {
        frames.open(capture_/"frames.csv");
        frames<<"frame,seconds,mode,ms,width,height,cars,effects\n";
    }
    unsigned frame_index=0;
    while (!WindowShouldClose()&&!capture_exit_) {
        frame_.begin();
        const double dt=std::min(.10,static_cast<double>(GetFrameTime()));
        if (!capture_.empty()) {
            if (career_capture_) pilot_career_capture(dt);
            else pilot_capture(dt);
        }
        update(dt);
        BeginDrawing();
        ClearBackground(BLACK);
        draw();
        if (!capture_pending_.empty()) {
            screenshot(capture_/capture_pending_);
            capture_pending_.clear();
        }
        EndDrawing();
        if (frames&&race_&&race_->seconds()>=0&&page_==Page::race)
            frames<<++frame_index<<','<<race_->seconds()<<','<<(accelerated_capture()?"accelerated":"real-time")
                  <<','<<GetFrameTime()*1000<<','<<GetRenderWidth()<<','<<GetRenderHeight()<<','
                  <<race_->entrants().size()<<','<<profile_.settings.effects<<'\n';
    }
}
void Game::persist() {
    if (save_path_.empty()) {notice_="Saving suspended. Existing profiles preserved.";return;}
    try {write_profile(save_path_,profile_);}
    catch (const std::exception& e) { notice_=std::string("Could not save: ")+e.what(); }
}
void Game::page(Page next) {
    page_=next;
    frame_.focus=0;
    frame_.previous=0;
    frame_.activate=false;
    if (next==Page::home) select_course(tracks_.front(),tracks_.front().course().rain);
}
void Game::select_course(const Track& track,double wetness) { scene_.set_track(&track,wetness); }
const Event& Game::selected_event() const { return events()[round_]; }
const Track& Game::selected_track() const { return tracks_[free_track_]; }
bool Game::trial_unlocked() const {
    const auto& id=selected_track().course().id;
    for (std::size_t i=0;i<events().size();++i) if (events()[i].track==id&&profile_.medals[i]) return true;
    return false;
}
void Game::select_round(std::size_t round) {
    round_=round;
    const auto& event=selected_event();
    select_course(track_by_id(tracks_,event.track),event.wetness);
}
void Game::begin(RunKind kind,const Track& track,Rules rules,int grid) {
    const auto selected=profile_.selected;
    begin(kind,Race(track,rules,selected,profile_.tunes[selected],grid));
}
void Game::begin(RunKind kind,Race session) {
    kind_=kind;
    coach_=false;
    qualification_passed_=false;
    race_=std::make_unique<Race>(std::move(session));
    const auto& track=race_->track();
    const auto& rules=race_->rules();
    const auto selected=race_->player().car;
    ghost_race_.reset();
    ghost_.reset();
    if (kind==RunKind::free_drive&&rules.format==Format::trial&&!pilot_) try {
        auto previous=read_replay(ghost_path(state_,track.course().id,selected,rules.wetness));
        if (previous.car==selected&&previous.rules.wetness==rules.wetness&&
            previous.rules.format==Format::trial&&previous.rules.entrants==1&&previous.rules.start==Start::standing&&
            previous.rules.final_wetness<0&&previous.outcome==Outcome::finished) {
            replay_race(previous,track);
            ghost_race_=std::make_unique<Race>(track,previous.rules,selected,previous.tune,previous.grid,previous.start);
            ghost_=std::move(previous);
        }
    } catch (const std::exception&) {}
    play_.reset();
    record_=replay_header(*race_);
    record_.ticks.reserve(12000);
    played_=ghost_tick_=0;
    samples_.clear();
    accumulator_=steered_=0;
    persisted_result_=false;
    notice_.clear();
    pilot_state_={};
    select_course(track,rules.wetness);
    scene_.reset_camera();
    page(Page::race);
    if (telemetry_.is_open()) telemetry_.close();
    std::filesystem::create_directories(state_);
    telemetry_.open(state_/"last-telemetry.csv",std::ios::trunc);
    if (telemetry_) telemetry_header(telemetry_);
}
void Game::start_event(bool qualify) {
    const auto& e=selected_event();
    const auto& t=track_by_id(tracks_,e.track);
    try { begin(qualify?RunKind::qualifying:RunKind::career,profile_.enter(round_,t,qualify)); }
    catch (const std::exception& e) {notice_=e.what();}
}
void Game::begin_verified_replay() {
    try {
        auto replay=read_replay(state_/"last-session.replay");
        const auto& track=track_by_id(tracks_,replay.track);
        replay_race(replay,track);
        race_=std::make_unique<Race>(track,replay.rules,replay.car,replay.tune,replay.grid,replay.start);
        play_=std::move(replay);
        kind_=RunKind::replay;
        played_=0;accumulator_=0;camera_=2;
        samples_.clear();
        select_course(track,race_->rules().wetness);
        scene_.reset_camera();
        notice_.clear();
        page(Page::race);
    } catch (const std::exception& e) { notice_=std::string("Replay unavailable: ")+e.what(); }
}
Control Game::input(double dt) {
    const auto& k=profile_.settings.keys;
    const auto held=[&](int i,int alt){return IsKeyDown(k[i])||IsKeyDown(alt);};
    const bool reverse=held(4,KEY_X);
    const double steer_key=static_cast<double>(held(3,KEY_RIGHT))-static_cast<double>(held(2,KEY_LEFT));
    steered_=mix(steered_,steer_key,1-std::exp(-dt*(steer_key==0?9.5:7.)));
    Control c;
    c.throttle=held(0,KEY_UP)||reverse?1:0;
    c.brake=held(1,KEY_DOWN)||IsKeyDown(KEY_SPACE)?1:0;
    c.steer=steered_;
    c.reverse=reverse;
    c.service=IsKeyDown(k[5]);
    c.recover=IsKeyPressed(k[6]);
    c.shift_up=IsKeyPressed(KEY_I);
    c.shift_down=IsKeyPressed(KEY_K);
    int id=-1;
    for (int i=0;i<4;++i) if (IsGamepadAvailable(i)) { id=i; break; }
    if (id>=0) {
        std::array<float,8> axes{};
        const auto count=std::clamp(GetGamepadAxisCount(id),0,static_cast<int>(axes.size()));
        for (int i=0;i<count;++i) axes[static_cast<std::size_t>(i)]=GetGamepadAxisMovement(id,i);
        const auto analog=analog_control(profile_.settings,std::span(axes).first(count));
        if (std::abs(analog.steer)>.01) c.steer=analog.steer;
        c.throttle=std::max(c.throttle,analog.throttle);
        c.brake=std::max(c.brake,analog.brake);
        c.recover|=IsGamepadButtonPressed(id,GAMEPAD_BUTTON_RIGHT_FACE_UP);
        c.reverse|=IsGamepadButtonDown(id,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT);
        c.service|=IsGamepadButtonDown(id,GAMEPAD_BUTTON_RIGHT_FACE_LEFT);
        c.shift_up|=IsGamepadButtonPressed(id,GAMEPAD_BUTTON_RIGHT_TRIGGER_1);
        c.shift_down|=IsGamepadButtonPressed(id,GAMEPAD_BUTTON_LEFT_TRIGGER_1);
        if (c.reverse) c.throttle=std::max(.45,c.throttle);
    }
    return c;
}
void Game::tick(Control control) {
    if (kind_==RunKind::replay) {
        if (played_==play_->ticks.size()||race_->done()) {page(Page::records);return;}
        race_->step(play_->ticks[played_++].to_control());
    } else {
        if (pilot_) {
            control=race_->planned_control(0,pilot_state_);
            if (!career_capture_&&race_->seconds()>=8.5&&race_->seconds()<9.22) {control.throttle=0;control.brake=1;}
        }
        const auto quantized=RecordedControl::from(control);
        if (record_.ticks.size()<260000) record_.ticks.push_back(quantized);
        race_->step(quantized.to_control());
    }
    if (ghost_&&ghost_tick_<ghost_->ticks.size()&&!ghost_race_->done())
        ghost_race_->step(ghost_->ticks[ghost_tick_++].to_control());
    if (race_->tick()%6==0) {
        LiveSample sample;
        for (std::size_t i=0;i<4;++i) {
            const auto& w=race_->player().vehicle.wheels[i];
            sample.load[i]=w.load; sample.slip[i]=w.slip; sample.abs[i]=w.abs_active;
        }
        if (samples_.size()==190) samples_.pop_front();
        samples_.push_back(sample);
        if (kind_!=RunKind::replay&&telemetry_&&race_->player().outcome==Outcome::running) telemetry_sample(telemetry_,*race_);
    }
    if (kind_!=RunKind::replay&&race_->player().outcome!=Outcome::running&&
        (kind_!=RunKind::career||race_->done())) finish();
}
void Game::finish() {
    if (persisted_result_) return;
    persisted_result_=true;
    if (telemetry_.is_open()) {telemetry_sample(telemetry_,*race_);telemetry_.close();}
    medal_=0;
    if (kind_==RunKind::qualifying) {
        qualification_passed_=profile_.post_qualifying(round_,*race_);
        if (qualification_passed_) persist();
    } else if (kind_==RunKind::career) {
        medal_=static_cast<int>(profile_.post_result(round_,*race_));
        persist();
    } else if (race_->rules().format==Format::trial) {
        profile_.add_record(*race_);
        persist();
    }
    if (!record_.ticks.empty()&&record_.ticks.size()==race_->tick()) try {
        seal_replay(record_,*race_);
        write_replay(state_/"last-session.replay",record_);
        if (kind_==RunKind::free_drive&&race_->rules().format==Format::trial&&
            race_->player().outcome==Outcome::finished&&race_->player().penalty==0&&
            std::isfinite(race_->player().best_lap)) {
            const auto path=ghost_path(state_,race_->track().course().id,record_.car,record_.rules.wetness);
            std::optional<Replay> old;
            if (std::filesystem::exists(path)) try {
                auto candidate=read_replay(path);
                const auto verified=replay_race(candidate,race_->track());
                if (verified.player().outcome==Outcome::finished&&verified.player().penalty==0)
                    old=std::move(candidate);
            } catch (const std::exception&) {}
            if (!old||old->car!=record_.car||old->rules.wetness!=record_.rules.wetness||old->finish_time>record_.finish_time)
                write_replay(path,record_);
        }
    } catch (const std::exception& e) { notice_=std::string("Replay write failed: ")+e.what(); }
    page(Page::result);
}
void Game::update(double dt) {
    if (binding_>=0&&page_==Page::settings) {
        const int value=GetKeyPressed();
        if (value==KEY_ESCAPE) binding_=-1;
        else if (value>=32&&value<=348) {
            profile_.settings.keys[static_cast<std::size_t>(binding_)]=value;
            binding_=-1;
            persist();
        }
    } else if (IsKeyPressed(KEY_ESCAPE)) {
        if (page_==Page::race) page(Page::pause);
        else if (page_==Page::pause) page(Page::race);
        else if (page_==Page::result) page(kind_==RunKind::career||kind_==RunKind::qualifying?Page::campaign:Page::free_drive);
        else if (page_!=Page::home) page(Page::home);
    }
    if (page_==Page::race&&race_) {
        if (IsKeyPressed(KEY_V)||IsGamepadButtonPressed(0,GAMEPAD_BUTTON_LEFT_FACE_UP)) {
            camera_=(camera_+1)%3;scene_.reset_camera();
        }
        if (IsKeyPressed(KEY_T)) show_telemetry_=!show_telemetry_;
        if (IsGamepadButtonPressed(0,GAMEPAD_BUTTON_MIDDLE_RIGHT)) {page(Page::pause);return;}
        if (pilot_&&accelerated_capture()) accumulator_+=std::max(dt,.30);
        else accumulator_+=dt;
        auto c=input(dt);
        while (accumulator_>=tick_seconds&&page_==Page::race) {
            tick(c);
            accumulator_-=tick_seconds;
            c.recover=c.shift_up=c.shift_down=false;
        }
        scene_.update_effects(*race_,dt,profile_.settings.effects);
    }
    audio_.update(race_&&page_==Page::race?&race_->player().vehicle:nullptr,profile_.settings.volume);
}
void Game::emit_capture(const char* name) { capture_pending_=name; }
void Game::pilot_career_capture(double dt) {
    capture_time_+=dt;
    if (capture_phase_==0&&capture_time_>.35) {
        if (profile_.cleared()!=0||profile_.qualified(0)) throw std::runtime_error("career capture needs a fresh profile");
        select_round(0);
        page(Page::campaign);
        emit_capture("00-license-entry.png");
        capture_phase_=1;
    } else if (capture_phase_==1&&capture_time_>.8) {
        pilot_=true;
        start_event(true);
        if (page_!=Page::race) throw std::runtime_error("license qualifying failed to start");
        capture_phase_=2;
    } else if (capture_phase_==2&&page_==Page::result) {
        if (!qualification_passed_) throw std::runtime_error("license qualification failed");
        emit_capture("01-qualifying-result.png");
        std::filesystem::copy_file(state_/"last-session.replay",capture_/"license-qualifying.replay");
        capture_phase_=3;
        capture_time_=0;
    } else if (capture_phase_==3&&capture_time_>.35) {
        start_event();
        if (page_!=Page::race) throw std::runtime_error("license race failed to start");
        capture_phase_=4;
    } else if (capture_phase_==4&&race_->seconds()>8) {
        show_telemetry_=true;
        emit_capture("02-license-telemetry.png");
        capture_phase_=5;
    } else if (capture_phase_==5&&page_==Page::result) {
        if (profile_.cleared()!=1) throw std::runtime_error("license result did not advance the profile");
        emit_capture("03-license-award.png");
        std::filesystem::copy_file(state_/"last-session.replay",capture_/"license-race.replay");
        std::filesystem::copy_file(state_/"last-telemetry.csv",capture_/"license-race.csv");
        std::filesystem::copy_file(save_path_,capture_/"career.save");
        capture_phase_=6;
        capture_time_=0;
    } else if (capture_phase_==6&&capture_time_>.30) {
        capture_exit_=true;
    }
}
void Game::pilot_capture(double dt) {
    capture_time_+=dt;
    if (capture_phase_==0&&capture_time_>.35) {emit_capture("00-menu.png");capture_phase_=1;}
    if (capture_phase_==1&&capture_time_>.95) {
        profile_.selected=2;
        profile_.tunes[2]=Tune{Compound::rain,TireLaw::fitted,.05,.92,1.11,true,true};
        const auto& e=preview_events()[6];
        pilot_=true;
        begin(RunKind::free_drive,track_by_id(tracks_,e.track),event_rules(e,.57,19));
        capture_phase_=2;
    }
    if (capture_phase_==2&&race_->seconds()>2.75) {
        emit_capture("01-wet-grid.png");capture_phase_=3;
    }
    if (capture_phase_==3&&race_->seconds()>4.5) {
        show_telemetry_=true;
        capture_phase_=4;
    }
    if (capture_phase_==4&&race_->seconds()>8.9) {
        emit_capture("02-telemetry.png");capture_phase_=5;
    }
    if (capture_phase_==5&&page_==Page::result) {
        emit_capture("03-finish.png");capture_phase_=6;capture_time_=0;
    }
    if (capture_phase_==6&&capture_time_>.45) {
        std::cout<<"Rendered race: "<<outcome_name(race_->player().outcome)<<' '<<race_->player().finish_time
                 <<" seconds, "<<race_->player().sectors.size()<<" sectors\n";
        std::filesystem::copy_file(state_/"last-session.replay",capture_/"rendered-session.replay",std::filesystem::copy_options::overwrite_existing);
        std::filesystem::copy_file(state_/"last-telemetry.csv",capture_/"rendered-session.csv",std::filesystem::copy_options::overwrite_existing);
        capture_exit_=true;
    }
}
}

int main(int argc,char** argv) {
    using namespace apex::ui;
    try {
        const char* configured=std::getenv("APEX_STATE");
        std::filesystem::path state=configured?configured:"build/local-state";
        std::filesystem::path capture;
        int w=1280,h=800;
        bool real_time_capture=false,career_capture=false;
        for (int i=1;i<argc;++i) {
            const std::string flag=argv[i];
            if (flag=="--capture"&&i+1<argc) capture=std::filesystem::absolute(argv[++i]);
            else if (flag=="--capture-career"&&i+1<argc) {
                capture=std::filesystem::absolute(argv[++i]);
                career_capture=true;
            } else if (flag=="--real-time-capture") real_time_capture=true;
            else if (flag=="--state"&&i+1<argc) state=std::filesystem::absolute(argv[++i]);
            else if (flag=="--size"&&i+2<argc) {w=std::stoi(argv[++i]);h=std::stoi(argv[++i]);}
            else throw std::runtime_error("usage: gravel-circuit [--state directory] [--capture directory | --capture-career directory] [--size width height] [--real-time-capture]");
        }
        SetTraceLogLevel(LOG_WARNING);
        SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
        InitWindow(w,h,"Gravel Circuit");
        if (!IsWindowReady()) throw std::runtime_error("OpenGL window could not be initialized");
        SetExitKey(KEY_NULL);
        SetWindowMinSize(850,530);
        {
            Game game(state,capture,real_time_capture,career_capture);
            game.loop();
        }
        CloseWindow();
        return 0;
    } catch (const std::exception& e) {
        std::cerr<<"Gravel Circuit: "<<e.what()<<'\n';
        if (IsWindowReady()) CloseWindow();
        return 1;
    }
}
