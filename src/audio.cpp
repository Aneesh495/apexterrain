#include "game_ui.hpp"

namespace apex::ui {
MotorAudio* MotorAudio::self_{};
MotorAudio::MotorAudio() {
    InitAudioDevice();
    enabled_=IsAudioDeviceReady();
    if (!enabled_) return;
    SetAudioStreamBufferSizeDefault(1024);
    stream_=LoadAudioStream(44100,32,1);
    self_=this;
    SetAudioStreamCallback(stream_,stream);
    PlayAudioStream(stream_);
}
MotorAudio::~MotorAudio() {
    if (!enabled_) return;
    StopAudioStream(stream_);
    UnloadAudioStream(stream_);
    CloseAudioDevice();
    self_=nullptr;
}
void MotorAudio::update(const Vehicle* vehicle,double gain) {
    if (!enabled_) return;
    rpm_.store(static_cast<float>(vehicle?vehicle->engine_rpm:0),std::memory_order_relaxed);
    gas_.store(static_cast<float>(vehicle?vehicle->throttle_lag:0),std::memory_order_relaxed);
    double roughness=0;
    if (vehicle)
        for (const auto& w:vehicle->wheels)
            if (w.touching)
                roughness+=std::abs(w.angle)*.38+std::abs(w.slip)*.14+
                           (w.material==Surface::asphalt?0:unit(vehicle->speed()/32)*.16);
    rough_.store(static_cast<float>(unit(roughness)),std::memory_order_relaxed);
    volume_.store(static_cast<float>(vehicle?gain:0),std::memory_order_relaxed);
}
void MotorAudio::stream(void* samples,unsigned count) {
    auto* out=static_cast<float*>(samples);
    auto* a=self_;
    if (!a) { std::fill_n(out,count,0.f); return; }
    constexpr float cycle=static_cast<float>(2*pi);
    const auto rpm=a->rpm_.load(std::memory_order_relaxed);
    const auto gas=a->gas_.load(std::memory_order_relaxed);
    const auto rough=a->rough_.load(std::memory_order_relaxed);
    const auto volume=a->volume_.load(std::memory_order_relaxed);
    const float increment=(rpm/60*2.f)*cycle/44100.f;
    for (unsigned i=0;i<count;++i) {
        a->phase_+=increment;
        if (a->phase_>=cycle) a->phase_-=cycle;
        a->noise_=1664525u*a->noise_+1013904223u;
        const float noise=(static_cast<float>((a->noise_>>15)&65535)/32767.5f-1);
        a->filtered_+=.15f*(noise-a->filtered_);
        const float motor=.26f*std::sin(a->phase_)+.095f*std::sin(a->phase_*2)+.052f*std::sin(a->phase_*3);
        out[i]=volume*(motor*(.29f+gas*.9f)+rough*(.19f*a->filtered_+.045f*noise));
    }
}
Fonts::Fonts() {
    regular=load({"/System/Library/Fonts/Supplemental/Arial.ttf","/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"},53);
    display=load({"/System/Library/Fonts/Supplemental/Arial Bold.ttf","/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},98);
    label=load({"/System/Library/Fonts/Supplemental/Courier New Bold.ttf","/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"},33);
}
Fonts::~Fonts() { for (const auto f:allocated_) UnloadFont(f); }
Font Fonts::load(std::initializer_list<const char*> paths,int size) {
    for (const auto* path:paths) if (FileExists(path)) {
        const auto f=LoadFontEx(path,size,nullptr,0);
        if (f.texture.id==GetFontDefault().texture.id) continue;
        SetTextureFilter(f.texture,TEXTURE_FILTER_BILINEAR);
        allocated_.push_back(f);
        return f;
    }
    return GetFontDefault();
}
}
