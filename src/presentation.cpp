#include "apex/presentation.hpp"
#include <rlgl.h>
#include <cstdio>

namespace apex::ui {
namespace {
constexpr auto white=Color{246,238,216,255};
constexpr auto pop=Color{229,174,96,255};
constexpr auto muted=Color{159,165,152,255};

Color shade(Color color,float scale) {
    return {static_cast<unsigned char>(std::clamp(color.r*scale,0.f,255.f)),
            static_cast<unsigned char>(std::clamp(color.g*scale,0.f,255.f)),
            static_cast<unsigned char>(std::clamp(color.b*scale,0.f,255.f)),color.a};
}
Color blend_color(Color a,Color b,double t) {
    return ColorLerp(a,b,static_cast<float>(t));
}
std::uint32_t random(std::uint32_t& state) {
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}
double sample(std::uint32_t& state) { return (random(state)&0xffff)/65535.; }

Vec lane_vertex(const RoadPoint& point,double offset,double extra=0) {
    return point.center+right(point.tangent)*offset+up*(std::tan(point.bank)*offset+extra);
}
Color surface_color(Surface s,const Palette& p,double wetness,std::size_t i) {
    Color base=p.shoulder;
    switch (s) {
        case Surface::asphalt: base=color(0x56575a); break;
        case Surface::gravel: base=blend_color(p.shoulder,color(0x706052),.48);break;
        case Surface::dirt: base=shade(p.shoulder,.78f);break;
        case Surface::grass: base=p.ground;break;
        case Surface::snow: base=color(0xc1d1d5);break;
        case Surface::curb: base=i%4<2?color(0xca6747):color(0xe1d8bc);break;
    }
    const double variation=.989+.012*std::sin(i*.11)+.007*std::cos(i*.43);
    return shade(blend_color(base,color(0x354d51),wetness*.26),static_cast<float>(variation*(1-wetness*.17)));
}

struct LandscapeMesh {
    std::vector<float> vertices;
    std::vector<unsigned char> colors;
    void vertex(Vec p,Color c) {
        vertices.insert(vertices.end(),{static_cast<float>(p.x),static_cast<float>(p.y),static_cast<float>(p.z)});
        colors.insert(colors.end(),{c.r,c.g,c.b,c.a});
    }
    void tri(Vec a,Vec b,Vec c,Color paint) {vertex(a,paint);vertex(c,paint);vertex(b,paint);}
    void quad(Vec a,Vec b,Vec c,Vec d,Color paint) {tri(a,b,c,paint);tri(a,c,d,paint);}
    Model upload() const {
        Mesh m{};
        m.vertexCount=static_cast<int>(vertices.size()/3);
        m.triangleCount=m.vertexCount/3;
        m.vertices=static_cast<float*>(MemAlloc(static_cast<unsigned>(vertices.size()*sizeof(float))));
        m.colors=static_cast<unsigned char*>(MemAlloc(static_cast<unsigned>(colors.size())));
        std::copy(vertices.begin(),vertices.end(),m.vertices);
        std::copy(colors.begin(),colors.end(),m.colors);
        UploadMesh(&m,false);
        return LoadModelFromMesh(m);
    }
};

void terrain_mesh(LandscapeMesh& mesh,const Track& track,const Palette& colors) {
    Vec min=track.road().front().center,max=min;
    for (const auto& p:track.road()) {
        min.x=std::min(min.x,p.center.x);max.x=std::max(max.x,p.center.x);
        min.z=std::min(min.z,p.center.z);max.z=std::max(max.z,p.center.z);
    }
    constexpr double cell=24;
    min.x-=128;min.z-=128;max.x+=128;max.z+=128;
    const auto point=[&](double x,double z) {
        const Vec v{x,0,z};
        const auto p=track.project(v);
        const auto far=unit((p.error-20)/120);
        const auto waves=std::sin(x*.023)*std::cos(z*.019);
        const auto y=track.height(p,v)-1.25+far*(track.course().terrain_amplitude*waves*11-3);
        return Vec{x,y,z};
    };
    for (double x=min.x;x<max.x;x+=cell) for (double z=min.z;z<max.z;z+=cell) {
        const auto a=point(x,z), b=point(x+cell,z),c=point(x+cell,z+cell),d=point(x,z+cell);
        const float tone=.93f+.07f*static_cast<float>(std::cos(x*.04+z*.09));
        mesh.quad(a,b,c,d,shade(colors.ground,tone));
    }
}
void ribbon_mesh(LandscapeMesh& mesh,const Track& track,const Palette& colors,double wetness) {
    const auto& road=track.road();
    for (std::size_t i=1;i<road.size();++i) {
        const auto& a=road[i-1]; const auto& b=road[i];
        for (const int sign:{-1,1}) {
            const auto material=sign<0?a.left:a.right;
            const auto c=surface_color(material,colors,wetness,i);
            const auto ordered=[&](Vec left_a,Vec right_a,Vec left_b,Vec right_b,Color paint) {
                if (sign>0) mesh.quad(left_a,right_a,right_b,left_b,paint);
                else mesh.quad(right_a,left_a,left_b,right_b,paint);
            };
            const auto strip=[&](double low,double high,double vertical,Color paint) {
                ordered(lane_vertex(a,low*sign,vertical),lane_vertex(a,sign*(a.half_width+high),vertical),
                        lane_vertex(b,low*sign,vertical),lane_vertex(b,sign*(b.half_width+high),vertical),paint);
            };
            strip(0,0,.012,c);
            const auto accent=blend_color(colors.shoulder,colors.ground,.35);
            ordered(lane_vertex(a,a.half_width*sign),lane_vertex(a,(a.half_width+15)*sign,-.60),
                    lane_vertex(b,b.half_width*sign),lane_vertex(b,(b.half_width+15)*sign,-.60),accent);
            ordered(lane_vertex(a,(a.half_width-.16)*sign,.025),lane_vertex(a,a.half_width*sign,.025),
                    lane_vertex(b,(b.half_width-.16)*sign,.025),lane_vertex(b,b.half_width*sign,.025),
                    shade(white,.8f));
            if (i%12<5&&std::abs(a.bank)>.045) {
                ordered(lane_vertex(a,a.half_width*sign,.030),lane_vertex(a,(a.half_width+.66)*sign,.055),
                        lane_vertex(b,b.half_width*sign,.030),lane_vertex(b,(b.half_width+.66)*sign,.055),
                        surface_color(Surface::curb,colors,wetness,i));
            }
            if (wetness>.36&&material==Surface::asphalt&&i%9<2)
                mesh.quad(lane_vertex(a,-.87,.016),lane_vertex(a,.67,.016),
                          lane_vertex(b,.78,.016),lane_vertex(b,-.71,.016),blend_color(c,colors.sky_bottom,.11));
        }
        if (i%6<2&&a.left==Surface::asphalt&&a.right==Surface::asphalt)
            mesh.quad(lane_vertex(a,-.05,.021),lane_vertex(a,.05,.021),
                      lane_vertex(b,.05,.021),lane_vertex(b,-.05,.021),shade(white,.70f));
    }
    const auto line=[&](double s,Color paint) {
        const auto p=track.at(s);
        for (int i=0;i<18;++i) {
            const auto left=(i/9.-1)*p.half_width;
            const auto right_edge=((i+1)/9.-1)*p.half_width;
            const auto next=track.at(s+.56);
            mesh.quad(lane_vertex(p,left,.034),lane_vertex(p,right_edge,.034),
                      lane_vertex(next,right_edge,.034),lane_vertex(next,left,.034),
                      i%2==0?paint:color(0x2a312e));
        }
    };
    line(track.start(),white);
    if (!track.course().closed) line(track.gates().back().distance,pop);
    const auto pit=track.start()+44;
    for (int i=0;i<12;++i) {
        const auto p=track.at(pit-8+i*1.3);
        const auto n=track.at(pit-7+i*1.3);
        mesh.quad(lane_vertex(p,p.half_width*.50,.04),lane_vertex(p,p.half_width*.53,.04),
                  lane_vertex(n,n.half_width*.53,.04),lane_vertex(n,n.half_width*.50,.04),pop);
    }
}

void shaded_body(Vec p,Vec size,double upper_scale,Color paint) {
    const Vec h=size*.5;
    const std::array<Vec,8> corners{
        p+Vec{-h.x,-h.y,-h.z},p+Vec{h.x,-h.y,-h.z},p+Vec{h.x,-h.y,h.z},p+Vec{-h.x,-h.y,h.z},
        p+Vec{-h.x*upper_scale,h.y,-h.z*upper_scale},p+Vec{h.x*upper_scale,h.y,-h.z*upper_scale},
        p+Vec{h.x*upper_scale,h.y,h.z*upper_scale},p+Vec{-h.x*upper_scale,h.y,h.z*upper_scale}
    };
    rlBegin(RL_QUADS);
    const auto face=[&](float light,std::array<int,4> order) {
        const auto c=shade(paint,light);
        rlColor4ub(c.r,c.g,c.b,c.a);
        for (const auto i:order) {
            const auto v=rl(corners[i]);
            rlVertex3f(v.x,v.y,v.z);
        }
    };
    face(1.12f,{4,7,6,5});
    face(.71f,{0,4,5,1});
    face(.83f,{1,5,6,2});
    face(.97f,{2,6,7,3});
    face(.88f,{3,7,4,0});
    face(.58f,{0,1,2,3});
    rlEnd();
}
void local_box(Vec position,Vec dimensions,Color paint) {
    shaded_body(position,dimensions,1.,paint);
}
void facing_box(Vec position,Vec direction,Vec dimensions,Color paint) {
    rlPushMatrix();
    rlTranslatef(static_cast<float>(position.x),static_cast<float>(position.y),static_cast<float>(position.z));
    rlRotatef(static_cast<float>(std::atan2(direction.x,direction.z)*180/pi),0,1,0);
    local_box({},dimensions,paint);
    rlPopMatrix();
}
}

Vector3 rl(Vec v) { return {static_cast<float>(v.x),static_cast<float>(v.y),static_cast<float>(v.z)}; }
Color color(unsigned hex,int a) { return {static_cast<unsigned char>(hex>>16),static_cast<unsigned char>(hex>>8),
                                         static_cast<unsigned char>(hex),static_cast<unsigned char>(a)}; }
void text(Font font,const std::string& value,float x,float y,float size,Color c,float spacing) {
    DrawTextEx(font,value.c_str(),{x,y},size,spacing,c);
}
float width(Font font,const std::string& value,float size,float spacing) {
    return MeasureTextEx(font,value.c_str(),size,spacing).x;
}
std::string time_text(double seconds) {
    if (!std::isfinite(seconds)) return "--:--.---";
    seconds=std::max(0.,seconds);
    char value[32];
    std::snprintf(value,sizeof(value),"%02d:%06.3f",static_cast<int>(seconds/60),std::fmod(seconds,60));
    return value;
}
void rectangle(Rectangle b,Color c) { DrawRectangleRec(b,c); }
void edge(Rectangle b,Color c) { DrawRectangleLinesEx(b,1,c); }
bool clicked(Rectangle b) {return CheckCollisionPointRec(GetMousePosition(),b)&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT);}

Palette palette(std::string_view name) {
    if (name=="canyon") return {color(0x5d8791),color(0xe9bc8e),color(0x8f654e),color(0xa17a56),color(0x886051),color(0x777950),color(0x523f3b)};
    if (name=="forest") return {color(0x648887),color(0xb0c2a3),color(0x57634c),color(0x777658),color(0x697566),color(0x405e48),color(0x34473d)};
    if (name=="industry") return {color(0x485e75),color(0xd0a18a),color(0x616964),color(0x828171),color(0x605858),color(0x637871),color(0x363f47)};
    if (name=="alpine") return {color(0x668ca1),color(0xd4d5b9),color(0x747f68),color(0x8e8c76),color(0x808889),color(0x576c59),color(0x4d6267)};
    if (name=="volcanic") return {color(0x636a79),color(0xd3a38c),color(0x655b59),color(0x85735d),color(0x6a5d59),color(0x777060),color(0x50484e)};
    return {color(0x428e9b),color(0xd2c592),color(0x717857),color(0xa39672),color(0x93917a),color(0x687450),color(0x4d6261)};
}

Scene::~Scene() { if (has_surface_) UnloadModel(surface_); }
void Scene::set_track(const Track* track,double wetness) {
    if (track_==track&&wetness==wetness_) return;
    if (has_surface_) UnloadModel(surface_);
    has_surface_=false;
    track_=track; wetness_=wetness;
    camera_valid_=false;scenery_.clear();particles_.clear();tracks_.clear();
    if (!track) return;
    colors_=palette(track->course().environment);
    LandscapeMesh mesh;
    terrain_mesh(mesh,*track,colors_);
    ribbon_mesh(mesh,*track,colors_,wetness);
    surface_=mesh.upload();
    has_surface_=true;
    random_=0x9ac4f981u;
    const bool industrial=track->course().environment=="industry", coast=track->course().environment=="coast";
    const bool woods=track->course().environment=="forest"||track->course().environment=="alpine";
    for (double s=15;s<track->length()-12;s+=17) {
        const auto p=track->at(s);
        for (const int side:{-1,1}) {
            const double scale=2+sample(random_)*7.5;
            const auto offset=p.half_width+14+sample(random_)*41;
            const Vec world=lane_vertex(p,side*offset);
            if (track->project(world).error<p.half_width+10) continue;
            const auto ground=track->ground(world,wetness);
            const auto point=Vec{world.x,ground.height-1.4,world.z};
            const auto size=Vec{scale,scale*(woods?1.5:.65),scale*1.3};
            const int kind=industrial?3:woods&&sample(random_)>.17?1:coast&&sample(random_)>.70?1:0;
            scenery_.push_back({rl(point),rl(size),shade(kind==1?colors_.plant:colors_.stone,
                              static_cast<float>(.75+sample(random_)*.35)),kind});
        }
    }
    const auto p=track->at(track->length()*.43);
    for (int i=0;i<23;++i) {
        const double angle=static_cast<double>(i)/23*2*pi;
        const auto radius=290+sample(random_)*165;
        const auto scale=32+sample(random_)*80;
        const Vec point=p.center+Vec{std::sin(angle)*radius,-37,std::cos(angle)*radius};
        scenery_.push_back({rl(point),rl({scale,scale*(.45+sample(random_)*.84),scale}),
                            blend_color(colors_.dark,colors_.sky_bottom,.28+sample(random_)*.17),2});
    }
}
void Scene::atmosphere(int w,int h,double wetness) const {
    if (wetness<0) wetness=wetness_;
    const auto fog=Color{137,155,159,255};
    DrawRectangleGradientV(0,0,w,h,blend_color(colors_.sky_top,fog,wetness*.42),
                           blend_color(colors_.sky_bottom,fog,wetness*.35));
    if (wetness<.61) {
        DrawCircleGradient({w*.8f,h*.2f},static_cast<float>(h)*.092f,color(0xffe3af,125),color(0xffe3af,0));
        DrawCircle(w*4/5,h/5,static_cast<float>(h)*.031f,color(0xffedbd,223));
    }
}
void Scene::draw_car(const Vehicle& v,const VehicleSpec& spec,const Vehicle* previous,double alpha,bool ghost) {
    const Vec position=previous?mix(previous->position,v.position,alpha):v.position;
    const auto heading=normalized(previous?mix(previous->forward(),v.forward(),alpha):v.forward());
    const auto up_direction=v.orientation.rotate(up);
    const auto side=right(heading);
    const auto body_right=normalized(cross(up_direction,heading),side);
    const auto body_up=normalized(cross(heading,body_right),up);
    const float transform[]{
        static_cast<float>(body_right.x),static_cast<float>(body_right.y),static_cast<float>(body_right.z),0,
        static_cast<float>(body_up.x),static_cast<float>(body_up.y),static_cast<float>(body_up.z),0,
        static_cast<float>(heading.x),static_cast<float>(heading.y),static_cast<float>(heading.z),0,
        static_cast<float>(position.x),static_cast<float>(position.y),static_cast<float>(position.z),1};
    const auto paint=ghost?color(0xb9e5dc,106):blend_color(color(spec.paint),color(0x4c3d39),v.damage*.8);
    const float length=static_cast<float>(spec.wheelbase+1.08);
    const double actual_width=spec.track+.39;
    const auto rubber=color(0x222522,ghost?95:255);
    if (!ghost) {
        const auto ground=track_->ground(position,wetness_);
        DrawCylinder(rl({position.x,ground.height+.026,position.z}),1.06f,1.06f,.014f,18,color(0x202223,115));
    }
    rlPushMatrix();
    rlMultMatrixf(transform);
    shaded_body({0,.16,0},{actual_width,.45,length},.97,paint);
    local_box({0,.38,length*.18},{actual_width*.88,.15,length*.41},shade(paint,1.12f));
    shaded_body({0,.48,-length*.035},{actual_width*.87,.43,length*.59},.78,color(0x253b44,ghost?96:255));
    shaded_body({0,.72,-length*.04},{actual_width*.70,.12,length*.45},.92,shade(paint,1.09f));
    local_box({0,.03,-length*.49},{actual_width*.93,.15,.17},rubber);
    if (spec.lift_area>.20) {
        local_box({0,.49,-length*.435},{actual_width*.87,.075,.27},rubber);
        for (double side_sign:{-.63,.63}) local_box({side_sign,.38,-length*.435},{.07,.25,.105},rubber);
    }
    for (const double sign:{-1,1}) {
        local_box({sign*actual_width*.36,.23,-length*.504},{.30,.12,.044},
                  color(v.damage>.45?0x7e4d39:0xef7051,ghost?87:255));
        local_box({sign*actual_width*.34,.25,length*.502},{.30,.12,.042},color(0xf5e9bd,ghost?87:255));
    }
    local_box({0,.225,-length*.509},{.32,.105,.022},white);
    rlPopMatrix();
    if (ghost) return;
    for (const auto& wheel:v.wheels) {
        const auto center=wheel.hub+(position-v.position);
        const auto shift=body_right*.145;
        const float radius=static_cast<float>(spec.wheel_radius);
        DrawCylinderEx(rl(center-shift),rl(center+shift),radius,radius,10,rubber);
        const auto outer=shift*1.05;
        DrawCylinderEx(rl(center-outer),rl(center+outer),radius*.57f,radius*.57f,8,color(0x737b76));
        const auto radius_direction=normalized(body_up*std::cos(wheel.rotation)+heading*std::sin(wheel.rotation));
        DrawLine3D(rl(center+outer),rl(center+outer+radius_direction*(radius*.52)),white);
    }
}
void Scene::update_effects(const Race& race,double dt,bool enabled) {
    if (!enabled) return;
    for (auto& p:particles_) {
        p.life-=dt; p.position+=p.velocity*dt;p.velocity+=up*(dt*.37);
    }
    while (!particles_.empty()&&particles_.front().life<0) particles_.pop_front();
    effects_accumulator_+=dt;
    if (effects_accumulator_<.035) return;
    effects_accumulator_=0;
    for (const auto& e:race.entrants()) {
        if (e.vehicle.speed()<4||e.outcome!=Outcome::running) continue;
        for (std::size_t i=2;i<4;++i) {
            const auto& w=e.vehicle.wheels[i];
            if (!w.touching) continue;
            const double sliding=std::abs(w.slip)+std::abs(w.angle)*.8;
            const bool dusty=w.material!=Surface::asphalt;
            if (sliding>.14&&!dusty) {
                if (tracks_.size()==720) tracks_.pop_front();
                tracks_.push_back({w.contact+up*.033,w.contact+up*.033-e.vehicle.velocity*.029});
            }
            if (!dusty&&race.wetness()<.35&&sliding<.13) continue;
            if (particles_.size()==310) particles_.pop_front();
            const Vec slight{sample(random_)-.5,.8+sample(random_),sample(random_)-.5};
            const auto tint=dusty?colors_.shoulder:color(0xced4c6);
            particles_.push_back({w.contact+up*.18,slight-e.vehicle.velocity*.15,
                                  .35+sample(random_)*.50,.09+sample(random_)*.12,tint});
        }
    }
}
void Scene::draw(Camera3D camera,const Race* race,const Vehicle* ghost,double alpha,bool effects,bool overlays) {
    if (!track_) return;
    BeginMode3D(camera);
    rlDisableBackfaceCulling();
    const double rain_delta=race?std::max(0.,race->wetness()-wetness_):0.;
    if (has_surface_) DrawModel(surface_,{0,0,0},1,blend_color(WHITE,color(0x85a7c2),rain_delta*.65));
    rlEnableBackfaceCulling();
    for (const auto& object:scenery_) {
        const auto& p=object.position; const auto& d=object.dimensions;
        const auto dx=p.x-camera.position.x;const auto dz=p.z-camera.position.z;
        if (dx*dx+dz*dz>280000||(object.shape!=2&&!effects&&dx*dx+dz*dz>17500)) continue;
        if (object.shape==1) {
            DrawCylinder({p.x,p.y,p.z},d.x*.047f,d.x*.09f,d.y*.71f,5,colors_.dark);
            DrawCylinder({p.x,p.y+d.y*.22f,p.z},.06f,d.x*.43f,d.y*.69f,7,object.paint);
            DrawCylinder({p.x,p.y+d.y*.50f,p.z},.025f,d.x*.32f,d.y*.53f,7,shade(object.paint,1.08f));
        } else if (object.shape==4) {
            DrawCubeV(p,d,object.paint);
            DrawCube({p.x,p.y+.46f,p.z},.24f,.16f,.24f,pop);
        } else if (object.shape==3) {
            shaded_body({p.x,p.y+d.y*1.3f,p.z},{d.x*1.5f,d.y*2.6f,d.z},1.,object.paint);
            shaded_body({p.x,p.y+d.y*2.65f,p.z},{d.x*1.58f,.44,d.z*1.10f},.92,colors_.dark);
            for (int pane=-1;pane<=1;++pane) {
                shaded_body({p.x+pane*d.x*.36f,p.y+d.y*1.49f,p.z-d.z*.507f},
                            {d.x*.22f,d.y*.38f,.09},1.,color(0x9caa99));
                shaded_body({p.x-d.x*.756f,p.y+d.y*1.49f,p.z+pane*d.z*.27f},
                            {.08,d.y*.38f,d.z*.14f},1.,color(0x657b77));
            }
        } else {
            DrawCylinder({p.x,p.y-3,p.z},object.shape==2?.3f:d.x*.21f,d.x*.75f,d.y,object.shape==2?5:6,object.paint);
            if (object.shape==2&&track_->course().environment=="alpine")
                DrawCylinder({p.x,p.y-3+d.y*.75f,p.z},.3f,d.x*.192f,d.y*.25f,5,white);
        }
    }
    for (std::size_t i=0;i<track_->gates().size();++i) {
        const auto& gate=track_->gates()[i];
        const auto p=track_->at(gate.distance);
        const double dx=p.center.x-camera.position.x,dz=p.center.z-camera.position.z;
        if (dx*dx+dz*dz>62500) continue;
        const auto side=right(p.tangent);
        const auto paint=i+1==track_->gates().size()?pop:color(0x8fbbb0);
        for (int sign:{-1,1}) {
            const auto v=lane_vertex(p,(p.half_width+.24)*sign,1.0);
            facing_box(v,p.tangent,{.18,2.05,.22},paint);
            facing_box(v+up*.76,p.tangent,{.46,.23,.39},paint);
        }
        if (overlays||i+1==track_->gates().size())
            DrawLine3D(rl(p.center-side*p.half_width+up*.09),rl(p.center+side*p.half_width+up*.09),paint);
    }
    if (race&&race->rules().format==Format::endurance) {
        const auto pit=track_->at(race->pit_distance());
        const auto color=race->player().serviced?Color{108,157,130,255}:pop;
        for (double s:{-7.,7.}) {
            const auto marker=track_->at(pit.distance+s);
            DrawLine3D(rl(lane_vertex(marker,marker.half_width*.45,.12)),
                       rl(lane_vertex(marker,marker.half_width*.96,.12)),color);
            facing_box(lane_vertex(marker,marker.half_width+.08,.55),marker.tangent,{.24,.9,.23},color);
        }
    }
    if (overlays) {
        const auto& points=track_->road();
        for (std::size_t i=1;i<points.size();++i)
            DrawLine3D(rl(points[i-1].center+up*.08),rl(points[i].center+up*.08),pop);
    }
    if (race) {
        for (const auto& e:race->entrants()) {
            if (race->rules().format==Format::stage&&&e!=&race->player()) continue;
            if (e.outcome==Outcome::running||&e==&race->player())
                draw_car(e.vehicle,vehicles()[e.car],&e.previous,alpha,false);
        }
        if (ghost) draw_car(*ghost,vehicles()[race->player().car],nullptr,alpha,true);
    } else {
        const auto parked=place_vehicle(vehicles()[2],*track_,track_->start()+13,0,wetness_);
        draw_car(parked,vehicles()[2],nullptr,alpha,false);
    }
    if (effects) {
        for (const auto& skid:tracks_) DrawLine3D(rl(skid.first),rl(skid.second),color(0x282624,125));
        for (const auto& p:particles_) if (p.life>0)
            DrawSphereEx(rl(p.position),static_cast<float>(p.size*(1.4-p.life)),3,5,
                         ColorAlpha(p.color,static_cast<float>(p.life*.55)));
    }
    EndMode3D();
}

Camera3D Scene::orbit(double second) const {
    const auto p=track_->at(track_->start()+27);
    const auto body=normalized(flat(p.tangent));
    const auto lateral=right(body);
    const double drift=std::sin(second*.13)*8;
    return {rl(p.center-body*(28+drift)+lateral*(25+drift)+up*11.5),
            rl(p.center+body*18-lateral*3+up*1.8),{0,1,0},49,CAMERA_PERSPECTIVE};
}
Camera3D Scene::follow(const Race& race,int mode,double alpha,bool shake) {
    const auto& e=race.player();
    const auto f=normalized(flat(mix(e.previous.forward(),e.vehicle.forward(),alpha)));
    const auto p=mix(e.previous.position,e.vehicle.position,alpha);
    const auto speed=e.vehicle.speed();
    const double bounce=shake?std::sin(race.seconds()*51)*unit(speed/35)*.062:0;
    Vec wanted=p-f*(8.4+unit(speed/42)*2.5)+up*(3.9+bounce);
    Vec target=p+f*(12+speed*.14)+up*.68;
    float view=62+static_cast<float>(speed*.20);
    if (mode==1) {
        wanted=p+f*1.42+up*(.64+bounce);
        target=p+f*30+up*.57;
        view=67;
    } else if (mode==2) {
        const auto q=track_->at(track_->project(p).point.distance+16);
        wanted=q.center+right(q.tangent)*15+up*7;
        target=p+up*.45;
        view=53;
    }
    if (!camera_valid_||length(wanted-eye_)>23) {eye_=wanted;target_=target;camera_valid_=true;}
    const double smoothing=1-std::exp(-std::min(.06,static_cast<double>(GetFrameTime()))*(mode==1?25:11));
    eye_=mix(eye_,wanted,smoothing);
    target_=mix(target_,target,smoothing);
    return {rl(eye_),rl(target_),{0,1,0},view,CAMERA_PERSPECTIVE};
}
void draw_map(Font font,const Track& t,Rectangle bounds,const Race* race,bool sectors) {
    auto min=t.road().front().center,max=min;
    for (const auto& p:t.road()) {
        min.x=std::min(min.x,p.center.x);min.z=std::min(min.z,p.center.z);
        max.x=std::max(max.x,p.center.x);max.z=std::max(max.z,p.center.z);
    }
    const double scale=std::min(bounds.width/std::max(1.,max.x-min.x),bounds.height/std::max(1.,max.z-min.z))*.87;
    const auto center=(min+max)*.5;
    const auto map=[&](Vec p) {
        return Vector2{bounds.x+bounds.width*.5f+static_cast<float>((p.x-center.x)*scale),
                       bounds.y+bounds.height*.5f-static_cast<float>((p.z-center.z)*scale)};
    };
    const auto& road=t.road();
    for (std::size_t i=1;i<road.size();++i) {
        DrawLineEx(map(road[i-1].center),map(road[i].center),4,color(0x263532));
        DrawLineEx(map(road[i-1].center),map(road[i].center),2,muted);
    }
    if (sectors) {
        for (std::size_t i=0;i<t.gates().size();++i) {
            const auto at=map(t.gates()[i].center);
            DrawCircleV(at,3,pop);
            text(font,std::to_string(i+1),at.x+6,at.y-6,11,white);
        }
    }
    if (race) for (auto it=race->entrants().rbegin();it!=race->entrants().rend();++it) {
        if (it->outcome!=Outcome::running&&&*it!=&race->player()) continue;
        const auto p=map(it->vehicle.position);
        DrawCircleV(p,&*it==&race->player()?4.8f:2.9f,&*it==&race->player()?pop:white);
    }
}
}
