#pragma once
#include "apex/storage.hpp"
#include <raylib.h>
#include <deque>

namespace apex::ui {
Vector3 rl(Vec);
Color color(unsigned,int alpha=255);
void text(Font,const std::string&,float x,float y,float size,Color c,float spacing=.6f);
float width(Font,const std::string&,float size,float spacing=.6f);
std::string time_text(double);
void rectangle(Rectangle,Color);
void edge(Rectangle,Color);
bool clicked(Rectangle);

struct Palette {
    Color sky_top,sky_bottom,ground,shoulder,stone,plant,dark;
};
Palette palette(std::string_view environment);
struct Scenery {
    Vector3 position,dimensions;
    Color paint;
    int shape{};
};
struct Particle {
    Vec position,velocity;
    double life{},size{};
    Color color;
};

class Scene {
public:
    Scene()=default;
    ~Scene();
    Scene(const Scene&)=delete;
    Scene& operator=(const Scene&)=delete;
    void set_track(const Track*,double wetness);
    void atmosphere(int screen_width,int screen_height,double wetness=-1) const;
    void update_effects(const Race&,double dt,bool enabled);
    void draw(Camera3D,const Race*,const Vehicle* ghost,double blend,bool effects,bool overlays=false);
    Camera3D orbit(double time) const;
    Camera3D follow(const Race&,int mode,double blend,bool shake);
    void reset_camera() { camera_valid_=false; }
private:
    void draw_car(const Vehicle&,const VehicleSpec&,const Vehicle*,double,bool);
    const Track* track_{};
    Model surface_{};
    bool has_surface_{},camera_valid_{};
    double wetness_{},effects_accumulator_{};
    Palette colors_{};
    std::vector<Scenery> scenery_;
    std::deque<Particle> particles_;
    std::deque<std::pair<Vec,Vec>> tracks_;
    Vec eye_,target_;
    std::uint32_t random_{};
};
void draw_map(Font,const Track&,Rectangle,const Race* race=nullptr,bool sectors=false);
}
