#include "game_ui.hpp"
#include <iomanip>
#include <sstream>

namespace apex::ui {
namespace {
const Color ink=color(0x171f20), cream=color(0xf5ead3), brass=color(0xf0b777);
const Color muted=color(0xafb4a5), border=color(0x788179,153), pale=color(0xcecfb2);
std::string num(double v,int n=0) {
    std::ostringstream s;s<<std::fixed<<std::setprecision(n)<<v;return s.str();
}
std::string flag(bool v) {return v?"ON":"OFF";}
bool pressed(int k,int pad) {return IsKeyPressed(k)||IsGamepadButtonPressed(0,pad);}
const char* free_modes[]{"Practice","Time Trial","Race"};
const char* key_names[]{"Throttle","Brake","Steer left","Steer right","Reverse","Service","Recovery"};
}
void Frame::begin() {
    width=static_cast<float>(GetScreenWidth());height=static_cast<float>(GetScreenHeight());
    if (previous>0) {
        if (pressed(KEY_TAB,GAMEPAD_BUTTON_LEFT_FACE_DOWN)||IsKeyPressed(KEY_DOWN)) focus=(focus+1)%previous;
        if (pressed(KEY_UP,GAMEPAD_BUTTON_LEFT_FACE_UP)) focus=(focus+previous-1)%previous;
    }
    activate=pressed(KEY_ENTER,GAMEPAD_BUTTON_RIGHT_FACE_DOWN);
    used=0;
}
bool Frame::button(Font font,Rectangle box,const std::string& label,const std::string& detail,bool enabled,bool strong) {
    const int index=used++;
    const bool active=index==focus;
    const bool hovering=CheckCollisionPointRec(GetMousePosition(),box);
    const bool highlighted=active||hovering;
    rectangle(box,strong&&enabled?(highlighted?color(0xffca8a):brass):
                   highlighted&&enabled?color(0x43534f,244):color(0x1e2827,233));
    edge(box,highlighted&&enabled?brass:color(0x788179,82));
    const Color label_color=!enabled?color(0x869088):strong?ink:cream;
    text(font,label,box.x+13,box.y+box.height*.5f-9,17,label_color,.33f);
    if (!detail.empty()) text(font,detail,box.x+box.width-12-apex::ui::width(font,detail,13),box.y+box.height*.5f-7,
                               13,strong&&enabled?ink:muted);
    const bool chose=enabled&&((active&&activate)||clicked(box));
    if (chose) {activate=false;focus=index;}
    return chose;
}
Rectangle Game::row(float x,float y,float w,float h) const {return {x,y,w,h};}
bool Game::button(Rectangle box,const std::string& label,const std::string& detail,bool enabled,bool strong) {
    return frame_.button(fonts_.regular,box,label,detail,enabled,strong);
}
void Game::section(const std::string& name,float x,float y) {
    text(fonts_.display,name,x,y,45,cream,-.65f);
}
void Game::draw() {
    const bool on_track=page_==Page::race||page_==Page::pause||page_==Page::result;
    const auto* active=on_track?race_.get():nullptr;
    scene_.atmosphere(static_cast<int>(frame_.width),static_cast<int>(frame_.height),active?active->wetness():-1);
    const auto alpha=unit(accumulator_/tick_seconds);
    const auto camera=active?scene_.follow(*active,camera_,alpha,profile_.settings.shake):scene_.orbit(GetTime());
    const Vehicle* ghost=active&&ghost_race_&&ghost_tick_>360&&!ghost_race_->done()?&ghost_race_->player().vehicle:nullptr;
    scene_.draw(camera,active,ghost,alpha,profile_.settings.effects,page_==Page::workshop);
    if (on_track) {
        if (active->rules().night)
            DrawRectangle(0,0,static_cast<int>(frame_.width),static_cast<int>(frame_.height),color(0x132849,105));
        draw_hud();
        if (page_!=Page::race) draw_overlay(page_==Page::result);
    } else menu();
    frame_.previous=frame_.used;
    if (frame_.used>0) frame_.focus=std::clamp(frame_.focus,0,frame_.used-1);
}
void Game::menu() {
    const float w=frame_.width,h=frame_.height;
    const bool home=page_==Page::home;
    const float panel=std::min(600.f,w*.58f);
    DrawRectangleGradientH(0,0,static_cast<int>(std::min(w,panel+178)),static_cast<int>(h),color(0x101b1c,253),color(0x101b1c,0));
    DrawRectangleGradientV(0,0,static_cast<int>(w),96,color(0x111a1b,230),color(0x172122,0));
    DrawRectangleGradientV(0,static_cast<int>(h)-101,static_cast<int>(w),101,color(0x101b1c,0),color(0x101b1c,232));
    const float margin=std::clamp(w*.048f,36.f,70.f);
    const auto right=w-margin;
    const auto left=margin;
    const auto content=std::min(446.f,w*.48f);
    DrawLineEx({left,35},{left+23,35},3,brass);
    text(fonts_.label,"GRAVEL CIRCUIT",left+32,26,18,cream,1.15f);
    const auto garage=std::to_string(profile_.points())+" CUP POINTS    "+std::to_string(profile_.credits)+" CR";
    text(fonts_.label,garage,right-width(fonts_.label,garage,16),28,16,cream);
    DrawLineEx({left,59},{right,59},1,border);

    if (!home) {
        const auto back=row(left,76,113,32);
        if (button(back,"Back","ESC")) {page(Page::home);return;}
    }
    const float y=home?std::max(81.f,h*.13f):119.f;
    switch (page_) {
    case Page::home: draw_home(left,y,content);break;
    case Page::campaign: draw_campaign(left,y,content);break;
    case Page::free_drive: draw_free(left,y,content);break;
    case Page::garage: draw_garage(left,y,content);break;
    case Page::settings: draw_settings(left,y,content);break;
    case Page::guide: draw_guide(left,y,content);break;
    case Page::workshop: draw_workshop(left,y,content);break;
    case Page::records: draw_records(left,y,content);break;
    case Page::credits: draw_credits(left,y,content);break;
    default: break;
    }
    const auto bottom=h-31;
    DrawLineEx({left,bottom-12},{right,bottom-12},1,border);
    text(fonts_.label,notice_.empty()?"ARROWS MOVE    ENTER SELECT    ESC BACK":notice_,left,bottom,14,notice_.empty()?muted:brass);
    const std::string version="APEX TERRAIN";
    text(fonts_.label,version,right-width(fonts_.label,version,14),bottom,14,pale);
}
void Game::draw_home(float x,float y,float w) {
    const float h=frame_.height;
    const float title=h<650?69:105;
    text(fonts_.display,"Gravel",x-4,y,title,cream,-2);
    text(fonts_.display,"Circuit",x-4,y+title*.82f,title,brass,-2);
    const float menu_y=y+title*1.78f+(h<650?10:30);
    const float step=h<650?31:47;
    const float height=step-4;
    const std::string status=std::to_string(profile_.cleared())+" / "+std::to_string(events().size())+" ROUNDS";
    if (button(row(x,menu_y,w,height),"Campaign",status,true,true)) {
        select_round(std::min<std::size_t>(profile_.cleared(),events().size()-1));
        page(Page::campaign);return;
    }
    if (button(row(x,menu_y+step,w,height),"Free Drive",std::to_string(tracks_.size())+" COURSES")) {
        select_course(selected_track(),selected_track().course().rain);page(Page::free_drive);return;
    }
    if (button(row(x,menu_y+2*step,w,height),"Garage",std::string(vehicles()[profile_.selected].name))) {
        page(Page::garage);return;
    }
    if (button(row(x,menu_y+3*step,w*.53f-3,height),"Driving Guide")) {page(Page::guide);return;}
    if (button(row(x+w*.53f+3,menu_y+3*step,w*.47f-3,height),"Records")) {page(Page::records);return;}
    if (button(row(x,menu_y+4*step,w*.53f-3,height),"Course Workshop")) {page(Page::workshop);return;}
    if (button(row(x+w*.53f+3,menu_y+4*step,w*.47f-3,height),"Settings")) {page(Page::settings);return;}
    const float right_edge=frame_.width-x;
    const float tile_w=std::min(225.f,frame_.width*.22f);
    const auto tile=row(right_edge-tile_w,h*.80f,tile_w,70);
    rectangle(tile,color(0x152524,195));edge(tile,border);
    text(fonts_.label,"COAST / ASPHALT",tile.x+15,tile.y+12,13,brass);
    text(fonts_.regular,tracks_.front().course().name,tile.x+15,tile.y+32,21,cream);
}
void Game::draw_campaign(float x,float y,float w) {
    section("Championship",x,y);
    const auto& e=selected_event();
    const auto& t=track_by_id(tracks_,e.track);
    const auto& progress=profile_.rounds[round_];
    const std::string position="ROUND "+std::to_string(round_+1)+" / "+std::to_string(events().size());
    text(fonts_.label,position+"   "+std::string(tier_name(round_)),x,y+54,15,brass);
    text(fonts_.display,std::string(e.title),x,y+77,29,cream);
    std::string conditions=std::string(format_name(e.format))+"  |  "+num(t.length()*.001,2)+" km  |  "+num(e.wetness*100)+"% wet";
    if (e.final_wetness>=0) conditions+=" to "+num(e.final_wetness*100)+"%";
    if (e.night) conditions+="  |  Night";
    text(fonts_.regular,conditions,x,y+115,16,pale);
    const bool open=round_<=profile_.cleared();
    const bool qualified=profile_.qualified(round_);
    const auto by=y+150;
    const auto grid=qualified?"P"+std::to_string(progress.grid+1):open?"QUALIFY FIRST":"FINISH PREVIOUS";
    const auto entry=e.heats>1?"Start heat "+std::to_string(progress.heat+1)+" / "+std::to_string(e.heats):"Start event";
    if (button(row(x,by,w),entry,grid,open&&qualified,true)) {start_event();return;}
    const auto target=progress.heat>0?std::string(vehicles()[progress.car].name):time_text(qualifying_target(e)*1.4);
    if (button(row(x,by+47,w),"Qualifying",target,open&&progress.heat==0)) {start_event(true);return;}
    if (button(row(x,by+94,w*.5f-4,38),"Previous round",{},round_>0)) {select_round(round_-1);return;}
    if (button(row(x+w*.5f+4,by+94,w*.5f-4,38),"Next round",{},round_+1<events().size())) {select_round(round_+1);return;}
    const auto car=std::string(vehicles()[profile_.selected].name);
    text(fonts_.label,car+"   MEDAL "+std::to_string(profile_.medals[round_]),x,by+143,14,muted);
    if (profile_.complete()&&button(row(x,by+168,w,35),"Championship credits")) {page(Page::credits);return;}
    const float map_width=std::min(frame_.width*.32f,320.f);
    const auto map=row(frame_.width-map_width-x,frame_.height*.59f,map_width,frame_.height*.28f);
    rectangle(map,color(0x152524,196));edge(map,border);
    draw_map(fonts_.label,t,map,nullptr,true);
}
void Game::draw_free(float x,float y,float w) {
    section("Free Drive",x,y);
    const auto& t=selected_track();
    const double wet=free_wetness_<0?t.course().rain:free_wetness_;
    text(fonts_.display,t.course().name,x,y+65,27,cream);
    text(fonts_.label,t.course().environment+"  |  "+num(t.length()*.001,2)+" km  |  "+(t.course().closed?"LOOP":"POINT TO POINT"),x,y+101,15,brass);
    const auto by=y+139;
    if (button(row(x,by,w*.5f-4),"Previous course",{},free_track_>0)) {
        --free_track_;select_course(selected_track(),free_wetness_<0?selected_track().course().rain:free_wetness_);return;
    }
    if (button(row(x+w*.5f+4,by,w*.5f-4),"Next course",{},free_track_+1<tracks_.size())) {
        ++free_track_;select_course(selected_track(),free_wetness_<0?selected_track().course().rain:free_wetness_);return;
    }
    if (button(row(x,by+46,w),"Session",free_modes[free_mode_])) free_mode_=(free_mode_+1)%3;
    if (button(row(x,by+92,w),"Weather",num(wet*100)+"% WET")) {
        free_wetness_=free_wetness_<0?0:free_wetness_+.25;
        if (free_wetness_>1) free_wetness_=-1;
        select_course(t,free_wetness_<0?t.course().rain:free_wetness_);
    }
    const bool can_drive=free_mode_!=1||trial_unlocked();
    if (button(row(x,by+143,w),"Drive",can_drive?std::string(vehicles()[profile_.selected].name):"CLEAR A COURSE EVENT",can_drive,true)) {
        const auto mode=free_mode_==0?Format::practice:free_mode_==1?Format::trial:t.course().closed?Format::circuit:Format::sprint;
        begin(RunKind::free_drive,t,{mode,1,free_mode_==2?5:1,wet,profile_.settings.difficulty,1,false});
    }
}
void Game::draw_garage(float x,float y,float w) {
    section("Garage",x,y);
    auto i=profile_.selected;
    const auto& car=vehicles()[i];
    auto& t=profile_.tunes[i];
    text(fonts_.display,std::string(car.name),x,y+54,29,cream);
    text(fonts_.label,std::string(drive_name(car.drive))+"  |  "+num(car.mass)+" kg  |  "+num(car.peak_torque)+" Nm",x,y+89,15,brass);
    const float by=y+119, step=frame_.height<620?32:39;
    const auto bx=[&](int col,int line){return row(x+col*(w*.5f+3),by+line*step,w*.5f-3,step-4);};
    if (button(bx(0,0),"Previous",{},i>0)) {--profile_.selected;persist();return;}
    if (button(bx(1,0),"Next car",i+1<vehicles().size()&&!profile_.unlocked(i+1)?"LOCKED":"",profile_.unlocked(i+1))) {
        ++profile_.selected;persist();return;
    }
    if (button(bx(0,1),"Tire",std::string(compound_name(t.compound)))) {t.compound=static_cast<Compound>((static_cast<int>(t.compound)+1)%3);persist();}
    if (button(bx(1,1),"Tire law",t.law==TireLaw::brush?"BRUSH":"FITTED")) {t.law=t.law==TireLaw::brush?TireLaw::fitted:TireLaw::brush;persist();}
    if (button(bx(0,2),"Brake bias",num(t.brake_bias*100)+"%")) {t.brake_bias=t.brake_bias>.075?-.08:t.brake_bias+.02;persist();}
    if (button(bx(1,2),"Springs",num(t.spring_scale*100)+"%")) {t.spring_scale=t.spring_scale>1.10?.85:t.spring_scale+.05;persist();}
    if (button(bx(0,3),"Final gear",num(t.final_scale*100)+"%")) {t.final_scale=t.final_scale>1.10?.85:t.final_scale+.05;persist();}
    if (button(bx(1,3),"Gearbox",t.automatic?"AUTO":"MANUAL")) {t.automatic=!t.automatic;persist();}
    if (button(bx(0,4),"ABS",flag(t.abs))) {t.abs=!t.abs;persist();}
    if (button(bx(1,4),"Traction assist",flag(t.tcs))) {t.tcs=!t.tcs;persist();}
    if (button(bx(0,5),"Stability",flag(t.stability))) {t.stability=!t.stability;persist();}
    const auto repair_cost=std::ceil(profile_.damage[i]*180);
    if (button(bx(1,5),"Repair",num(repair_cost)+" CR",repair_cost>0&&profile_.credits>=repair_cost)) {profile_.repair(i);persist();}
    const auto fuel_cost=static_cast<unsigned>(std::ceil((car.tank-profile_.fuel[i])*.8));
    if (button(bx(0,6),"Refuel",num(fuel_cost)+" CR",fuel_cost>0&&profile_.credits>=fuel_cost)) {
        profile_.refuel(i);persist();
    }
    if (button(bx(1,6),"Pressure",num(t.pressure_kpa)+" kPa")) {
        t.pressure_kpa=t.pressure_kpa>=240?160:t.pressure_kpa+10;persist();
    }
}
void Game::draw_settings(float x,float y,float w) {
    section("Settings",x,y);
    auto& s=profile_.settings;
    const float by=y+64, step=frame_.height<620?34:39;
    const auto bx=[&](int col,int line){return row(x+col*(w*.5f+3),by+line*step,w*.5f-3,step-4);};
    if (button(bx(0,0),"Volume",num(s.volume*100)+"%")) {s.volume=s.volume>.95?0:s.volume+.10;persist();}
    if (button(bx(1,0),"AI speed",num(s.difficulty*100))) {s.difficulty=s.difficulty>.85?.17:s.difficulty+.10;persist();}
    if (button(bx(0,1),"Visual effects",flag(s.effects))) {s.effects=!s.effects;persist();}
    if (button(bx(1,1),"Camera shake",flag(s.shake))) {s.shake=!s.shake;persist();}
    if (button(bx(0,2),"Large HUD",flag(s.large_text))) {s.large_text=!s.large_text;persist();}
    if (button(bx(1,2),"Dead zone",num(s.deadzone*100)+"%")) {s.deadzone=s.deadzone>.25?.03:s.deadzone+.05;persist();}
    for (int i=0;i<7;++i) {
        const auto v=s.keys[static_cast<std::size_t>(i)];
        const auto name=binding_==i?std::string("PRESS A KEY"):v>=65&&v<=90?std::string(1,static_cast<char>(v)):std::to_string(v);
        if (button(bx(i%2,i/2+3),key_names[i],name)) binding_=i;
    }
    if (button(bx(1,6),"Wheel mode",flag(s.wheel))) {s.wheel=!s.wheel;persist();}
    if (s.wheel) {
        const auto axis=[&](int column,int line,std::string label,int& index,bool& inverted) {
            if (button(bx(column,line),label,std::to_string(index)+(inverted?" INV":""))) {
                index=(index+1)%8;
                if (index==0) inverted=!inverted;
                persist();
            }
        };
        axis(0,7,"Steer axis",s.steer_axis,s.invert_steer);
        axis(1,7,"Throttle axis",s.throttle_axis,s.invert_throttle);
        axis(0,8,"Brake axis",s.brake_axis,s.invert_brake);
    }
}
void Game::draw_guide(float x,float y,float w) {
    section("Driving Guide",x,y);
    const auto compact=frame_.height<620;
    const float step=compact?45:60;
    const std::string labels[]{"Make room for braking","Find an open line","Read the tires","Recover or service"};
    const std::string descriptions[]{"Lift and brake before the curve. Add power as the steering unwinds.",
        "Use the full marked road. Cross the numbered sectors in order.",
        "Press T for wheel load and slip. Active ABS lights up on each wheel.",
        "C recovers for five seconds. E services in the marked pit lane."};
    for (int i=0;i<4;++i) {
        text(fonts_.display,labels[i],x,y+66+i*step,compact?17:20,brass);
        text(fonts_.regular,descriptions[i],x,y+90+i*step,compact?12:14,cream);
    }
    if (button(row(x,y+69+4*step,w),"Practice these skills","SALTGLASS",true,true)) {
        const auto& t=tracks_.front();
        begin(RunKind::free_drive,t,{Format::practice,1,1,0,.57,1,false});
        coach_=true;
    }
}
void Game::draw_workshop(float x,float y,float w) {
    section("Course Workshop",x,y);
    if (!work_) {work_=selected_track().course();workshop_track_=std::make_unique<Track>(*work_);}
    select_course(*workshop_track_,work_->rain);
    auto& c=*work_;
    const auto& n=c.nodes[node_];
    text(fonts_.display,c.name,x,y+58,24,cream);
    text(fonts_.label,"CONTROL POINT "+std::to_string(node_+1)+" / "+std::to_string(c.nodes.size()),x,y+91,15,brass);
    const float by=y+122;
    const auto pair=[&](int i,bool right_hand){return row(x+(right_hand?w*.5f+4:0),by+i*38,w*.5f-4,34);};
    if (button(pair(0,false),"Previous node",{},node_>0)) --node_;
    if (button(pair(0,true),"Next node",{},node_+1<c.nodes.size())) ++node_;
    const auto apply=[&](auto edit) {
        auto attempt=c;
        edit(attempt.nodes[node_]);
        try {
            auto verified=std::make_unique<Track>(attempt);
            select_course(*verified,c.rain);
            workshop_track_=std::move(verified);
            work_=std::move(attempt);
            notice_.clear();
        } catch (const std::exception& e) {notice_=e.what();}
    };
    if (button(pair(1,false),"Higher",num(n.position.y,1)+" m")) {apply([](CourseNode& q){q.position.y+=.5;});return;}
    if (button(pair(1,true),"Lower")) {apply([](CourseNode& q){q.position.y-=.5;});return;}
    if (button(pair(2,false),"Widen",num(n.half_width,1)+" m")) {apply([](CourseNode& q){q.half_width+=.25;});return;}
    if (button(pair(2,true),"Narrow")) {apply([](CourseNode& q){q.half_width-=.25;});return;}
    if (button(pair(3,false),"Bank right",num(n.bank*180/pi,1)+" deg")) {apply([](CourseNode& q){q.bank+=.02;});return;}
    if (button(pair(3,true),"Bank left")) {apply([](CourseNode& q){q.bank-=.02;});return;}
    if (button(pair(4,false),"Left surface",std::string(surface_name(n.left)))) {apply([](CourseNode& q){q.left=static_cast<Surface>((static_cast<int>(q.left)+1)%3);});return;}
    if (button(pair(4,true),"Right surface",std::string(surface_name(n.right)))) {apply([](CourseNode& q){q.right=static_cast<Surface>((static_cast<int>(q.right)+1)%3);});return;}
    if (button(row(x,by+192,w,34),"Export checked course","COURSE + OBJ",true,true)) export_workshop();
    const float map_width=std::min(frame_.width*.30f,330.f);
    const auto map=row(frame_.width-map_width-x,frame_.height*.58f,map_width,frame_.height*.30f);
    rectangle(map,color(0x152524,197));edge(map,border);
    if (workshop_track_) draw_map(fonts_.label,*workshop_track_,map,nullptr,true);
}
void Game::draw_credits(float x,float y,float w) {
    section("Championship complete",x,y);
    text(fonts_.regular,std::to_string(profile_.points())+" cup points across all six tiers",x,y+64,22,brass);
    text(fonts_.regular,"Gravel Circuit by the Apex Terrain contributors",x,y+105,18,cream);
    text(fonts_.regular,"Vehicle simulation, course design and presentation",x,y+134,16,pale);
    text(fonts_.regular,"Platform and input provided by raylib and GLFW",x,y+160,16,pale);
    if (button(row(x,y+222,w),"Drive an unlocked time trial",{},true,true)) {
        free_mode_=1;
        select_course(selected_track(),selected_track().course().rain);
        page(Page::free_drive);
    }
}
void Game::export_workshop() {
    try {
        const auto folder=state_/"workshop";
        atomic_write(folder/(work_->id+".course"),[&](std::ostream& out){write_course(*work_,out);});
        atomic_write(folder/(work_->id+".obj"),[&](std::ostream& out){workshop_track_->export_obj(out);});
        notice_="Exported "+work_->id+" in the workshop folder.";
    } catch (const std::exception& e) {notice_=e.what();}
}
void Game::draw_records(float x,float y,float w) {
    section("Records & Replays",x,y);
    if (button(row(x,y+65,w),"Play last replay","VERIFY & VIEW",std::filesystem::exists(state_/"last-session.replay"),true)) {
        begin_verified_replay();return;
    }
    const auto count=std::min<std::size_t>(profile_.records.size(),frame_.height<625?6:9);
    if (!count) text(fonts_.regular,"Your clean timed runs appear here.",x,y+138,18,pale);
    for (std::size_t i=0;i<count;++i) {
        const auto& r=profile_.records[profile_.records.size()-1-i];
        const float at=y+126+static_cast<float>(i)*32;
        DrawLineEx({x,at+23},{x+w,at+23},1,border);
        text(fonts_.regular,r.track+" / "+r.car,x,at,14,cream);
        text(fonts_.label,time_text(r.seconds),x+w-104,at,15,brass);
    }
}
}
