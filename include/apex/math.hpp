#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace apex {
constexpr double gravity = 9.80665;
constexpr double pi = std::numbers::pi_v<double>;
constexpr double tick_seconds = 1.0 / 120.0;

struct Vec {
    double x{}, y{}, z{};
    constexpr Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr Vec operator-() const { return {-x,-y,-z}; }
    constexpr Vec operator*(double k) const { return {x*k,y*k,z*k}; }
    constexpr Vec operator/(double k) const { return *this*(1.0/k); }
    constexpr Vec& operator+=(Vec b) { return *this = *this + b; }
    constexpr Vec& operator-=(Vec b) { return *this = *this - b; }
};
constexpr Vec up{0,1,0};
constexpr double dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
constexpr Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline double length(Vec a) { return std::sqrt(dot(a,a)); }
inline double planar(Vec a) { return std::hypot(a.x,a.z); }
inline Vec normalized(Vec a, Vec fallback = {0,0,1}) {
    const double n = length(a);
    return n > 1e-12 ? a/n : fallback;
}
inline Vec flat(Vec a) { return {a.x,0,a.z}; }
inline Vec right(Vec a) { return normalized(cross(up,a),{1,0,0}); }
inline double clamp(double n,double a,double b) { return std::clamp(n,a,b); }
inline double unit(double n) { return clamp(n,0,1); }
inline Vec mix(Vec a,Vec b,double t) { return a + (b-a)*t; }
inline double mix(double a,double b,double t) { return a + (b-a)*t; }
inline double radians(double degrees) { return degrees*pi/180.0; }
inline double angle_between(Vec a, Vec b) { return std::atan2(cross(a,b).y,dot(a,b)); }
inline bool finite(Vec a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }

struct Quaternion {
    double w{1},x{},y{},z{};
    Quaternion operator*(Quaternion b) const {
        return {w*b.w-x*b.x-y*b.y-z*b.z,w*b.x+x*b.w+y*b.z-z*b.y,
                w*b.y-x*b.z+y*b.w+z*b.x,w*b.z+x*b.y-y*b.x+z*b.w};
    }
    Vec rotate(Vec v) const {
        const Vec a{x,y,z};
        const Vec t = cross(a,v)*2;
        return v + t*w + cross(a,t);
    }
    Vec inverse(Vec v) const { return Quaternion{w,-x,-y,-z}.rotate(v); }
    static Quaternion axis(Vec direction,double angle) {
        const auto v = direction*std::sin(angle*.5);
        return {std::cos(angle*.5),v.x,v.y,v.z};
    }
    static Quaternion yaw(double a) { return axis(up,a); }
    Quaternion normalized() const {
        const auto n = std::sqrt(w*w+x*x+y*y+z*z);
        return {w/n,x/n,y/n,z/n};
    }
    Quaternion integrate(Vec world_rate, double dt) const {
        const auto rate = length(world_rate);
        return rate > 1e-12 ? (axis(world_rate/rate,rate*dt)*(*this)).normalized() : *this;
    }
};
}
