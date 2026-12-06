#include "game_ui.hpp"

namespace apex::ui {
namespace {
const auto cream=color(0xf3ead4), brass=color(0xf0b777), muted=color(0xafb4a5), border=color(0x879790,145);
const auto panel=color(0x152321,214);
const Color corner_colors[]{color(0xf4b773),color(0xe6836c),color(0x98c6be),color(0xacbf77)};
void bar(Rectangle dimension,double p,Color paint) {
    rectangle(dimension,color(0x697773,90));
    dimension.width*=static_cast<float>(unit(p));
    rectangle(dimension,paint);
}
std::string whole(double n) {return std::to_string(static_cast<int>(n));}
}
void Game::draw_hud() {
    if (!race_) return;
    const float w=frame_.width,h=frame_.height;
    const auto& e=race_->player();
    const auto& v=e.vehicle;
    const auto& rule=race_->rules();
    const auto& t=race_->track();
    const auto panel_x=22.f,panel_y=20.f;
    const float bump=profile_.settings.large_text?3:0;
    const auto label=fonts_.label;
    rectangle(row(panel_x,panel_y,268,113),panel);edge(row(panel_x,panel_y,268,113),border);
    text(label,kind_==RunKind::replay?"VERIFIED REPLAY":std::string(format_name(rule.format)),37,33,14+bump,brass,1.2f);
    text(fonts_.display,t.course().name,35,55,23+bump,cream,-.2f);
    text(label,time_text(e.elapsed+e.penalty),36,89,24+bump,cream);
    if (e.penalty>0) text(label,"+"+whole(e.penalty)+"s",203,95,13,brass);
    const auto p=t.course().closed;
    const auto corridor_left=303.f,corridor_right=w-229.f;
    const auto tw=std::min({w*.36f,470.f,corridor_right-corridor_left});
    const auto tx=std::clamp(w*.5f-tw*.5f,corridor_left,corridor_right-tw);
    rectangle(row(tx,20,tw,51),panel);edge(row(tx,20,tw,51),border);
    const auto label_text=(p?"LAP "+std::to_string(std::min<unsigned>(rule.laps,e.laps+1))+"/"+std::to_string(rule.laps)+"    ":"")+
        "SECTOR "+std::to_string(std::min<unsigned>(6,e.next_gate+1))+"/6";
    text(label,label_text,tx+14,29,14+bump,cream);
    for (int i=0;i<6;++i) {
        const auto bw=(tw-34)/6;
        rectangle(row(tx+14+i*bw,54,bw-4,4),static_cast<unsigned>(i)<e.next_gate?brass:color(0x67736e,165));
    }
    const auto right=w-215;
    rectangle(row(right,20,192,163),panel);edge(row(right,20,192,163),border);
    const auto order=race_->standings();
    const auto pos=1+static_cast<int>(std::find(order.begin(),order.end(),0)-order.begin());
    text(label,(rule.entrants>1?"P"+std::to_string(pos)+" / "+std::to_string(rule.entrants):"TRACK MAP"),right+12,31,15+bump,brass);
    draw_map(label,t,row(right+10,50,174,122),race_.get());
    const float speed_y=h-144;
    rectangle(row(w-248,speed_y,226,121),panel);edge(row(w-248,speed_y,226,121),border);
    const auto speed=whole(planar(v.velocity)*3.6);
    text(fonts_.display,speed,w-227,speed_y+12,50+bump,cream,-1.1f);
    text(label,"km/h",w-123,speed_y+42,14,muted);
    text(fonts_.display,v.gear<0?"R":std::to_string(v.gear),w-80,speed_y+18,39,brass);
    bar(row(w-224,speed_y+77,180,6),v.engine_rpm/vehicles()[e.car].max_rpm,brass);
    text(label,whole(v.engine_rpm)+" RPM",w-223,speed_y+91,12,muted);
    text(label,whole(100*v.fuel/vehicles()[e.car].tank)+"% FUEL",w-111,speed_y+91,12,muted);
    const float left_y=h-84;
    rectangle(row(22,left_y,236,60),panel);edge(row(22,left_y,236,60),border);
    text(label,"THR",34,left_y+9,12,muted);bar(row(77,left_y+14,65,4),e.control.throttle,brass);
    text(label,"BRK",34,left_y+29,12,muted);bar(row(77,left_y+34,65,4),e.control.brake,color(0xd77c66));
    const bool abs=std::ranges::any_of(v.wheels,[](const Wheel& wheel){return wheel.abs_active;});
    const bool tcs=std::ranges::any_of(v.wheels,[](const Wheel& wheel){return wheel.tcs_active;});
    text(label,"ABS",159,left_y+10,12,abs?brass:muted);
    text(label,"TCS",201,left_y+10,12,tcs?brass:muted);
    text(label,"DMG "+whole(v.damage*100)+"%",159,left_y+29,12,v.damage>.35?brass:muted);
    if (race_->seconds()<.72&&page_==Page::race) {
        const auto n=race_->seconds()<0?std::to_string(static_cast<int>(std::ceil(-race_->seconds()))):"GO";
        const auto d=width(fonts_.display,n,82);
        text(fonts_.display,n,(w-d)*.5f,h*.26f,82,cream);
    }
    if (rule.format==Format::endurance&&!e.serviced) {
        const std::string pit=e.service_time>0?"SERVICING "+whole(100*e.service_time/3)+"%":"PIT SERVICE REQUIRED";
        text(label,pit,(w-width(label,pit,17))*.5f,h-55,17,brass);
    }
    if (e.off_time>.2) {
        const std::string off="RETURN TO THE MARKED COURSE";
        text(label,off,(w-width(label,off,17))*.5f,82,17,brass);
    }
    if (coach_&&race_->seconds()>=0) {
        const auto a=t.at(e.progress+4),b=t.at(e.progress+29);
        const auto turn=angle_between(a.tangent,b.tangent);
        const std::string tip=std::abs(turn)<.24?"UNWIND STEERING AND ACCELERATE":
            (turn>0?"RIGHT TURN  |  BRAKE BEFORE TURN-IN":"LEFT TURN  |  BRAKE BEFORE TURN-IN");
        text(label,tip,(w-width(label,tip,15))*.5f,h-86,15,brass);
    }
    if (kind_==RunKind::career&&e.outcome!=Outcome::running) {
        const std::string waiting="WAITING FOR FINAL CLASSIFICATION";
        text(label,waiting,(w-width(label,waiting,16))*.5f,h*.25f,16,brass);
    }
    if (race_->wetness()>0) text(label,"WET "+whole(race_->wetness()*100)+"%",tx+tw-84,29,13,brass);
    if (show_telemetry_) draw_telemetry(row(22,147,std::min(310.f,w*.33f),222));
}
void Game::draw_telemetry(Rectangle box) {
    rectangle(box,panel);edge(box,border);
    const auto label=fonts_.label;
    text(label,"TIRE LOAD / SLIP",box.x+11,box.y+10,14,brass);
    const float left=box.x+12;
    const float top=box.y+86;
    const float graph_w=box.width-24;
    const float graph_h=100;
    const auto& v=race_->player().vehicle;
    const char* names[]{"FL","FR","RL","RR"};
    for (int k=0;k<4;++k) {
        const auto& wheel=v.wheels[k];
        const float x=left+k*graph_w/4;
        text(label,names[k],x,box.y+34,13,corner_colors[k]);
        text(label,whole(wheel.load)+" N",x,box.y+50,11,cream);
        text(label,wheel.abs_active?"ABS":"",x,box.y+65,10,brass);
    }
    for (int line=0;line<=4;++line) {
        const float y=top+graph_h*line/4;
        DrawLineEx({left,y},{left+graph_w,y},1,color(0x748377,97));
    }
    for (std::size_t i=1;i<samples_.size();++i) {
        const float a=left+graph_w*static_cast<float>(i-1)/189;
        const float b=left+graph_w*static_cast<float>(i)/189;
        for (int k=0;k<4;++k) {
            const auto val=[&](std::size_t s){return top+graph_h*(1-static_cast<float>(unit(samples_[s].load[k]/8500)));};
            DrawLineEx({a,val(i-1)},{b,val(i)},1,corner_colors[k]);
            if (samples_[i].abs[k]) DrawPixelV({b,top+graph_h+3+k*2.f},corner_colors[k]);
        }
    }
    const std::string slip="CURRENT SLIP "+whole(v.wheels[0].slip*100)+" / "+whole(v.wheels[1].slip*100)+" / "+
        whole(v.wheels[2].slip*100)+" / "+whole(v.wheels[3].slip*100)+"%";
    text(label,slip,left,box.y+200,12,muted);
}
void Game::draw_overlay(bool result) {
    const auto w=frame_.width,h=frame_.height;
    rectangle(row(0,0,w,h),color(0x11201f,165));
    const float box_w=std::min(510.f,w*.59f),x=(w-box_w)*.5f,y=(h-336)*.5f;
    rectangle(row(x,y,box_w,336),color(0x172624,250));
    edge(row(x,y,box_w,336),border);
    const auto& e=race_->player();
    const auto title=result?std::string(outcome_name(e.outcome)):std::string("Race Paused");
    text(fonts_.label,race_->track().course().name,x+23,y+19,15,brass);
    text(fonts_.display,title,x+22,y+45,46,cream,-1);
    const float inner=box_w-46;
    if (result) {
        const std::string details=time_text(e.finish_time)+"  |  "+std::to_string(e.sectors.size())+" SECTORS  |  +"+whole(e.penalty)+"s";
        text(fonts_.label,details,x+23,y+106,17,cream);
        std::string secondary=medal_?"MEDAL "+std::to_string(medal_)+"  |  "+std::to_string(profile_.points())+" CUP POINTS":
            kind_==RunKind::qualifying?(qualification_passed_
                ?"GRID POSITION "+std::to_string(profile_.rounds[round_].grid+1):"QUALIFYING TIME MISSED"):
            kind_==RunKind::career&&profile_.rounds[round_].heat?"HEAT "+std::to_string(profile_.rounds[round_].heat)+" POSTED":
            "BEST CLEAN LAP "+time_text(e.best_lap);
        text(fonts_.label,secondary,x+23,y+134,14,brass);
        if (button(row(x+23,y+170,inner),"Continue","ENTER",true,true)) {
            if (kind_==RunKind::career&&medal_) {
                if (profile_.complete()&&round_+1==events().size()) {page(Page::credits);return;}
                if (round_+1<events().size()&&round_+1<=profile_.cleared()) select_round(round_+1);
            }
            page(kind_==RunKind::career||kind_==RunKind::qualifying?Page::campaign:Page::free_drive);return;
        }
        if (button(row(x+23,y+221,inner),"Watch replay","VERIFIED")) {begin_verified_replay();return;}
    } else {
        text(fonts_.regular,"V  Camera    T  Telemetry    C  Recovery",x+23,y+108,18,cream);
        if (button(row(x+23,y+153,inner),"Resume","ESC",true,true)) {page(Page::race);return;}
        if (button(row(x+23,y+203,inner),"Restart session",{},kind_!=RunKind::replay)) {
            if (kind_==RunKind::career||kind_==RunKind::qualifying) start_event(kind_==RunKind::qualifying);
            else {
                const auto rules=race_->rules();const auto* track=&race_->track();
                const auto coaching=coach_;
                begin(kind_,*track,rules,race_->starting_slot());
                coach_=coaching;
            }
            return;
        }
    }
    if (button(row(x+23,y+271,inner),"Main menu")) {page(Page::home);return;}
    if (!notice_.empty()) text(fonts_.regular,notice_,x+13,y+322,12,brass);
}
}
