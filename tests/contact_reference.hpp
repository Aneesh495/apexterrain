#pragma once

#include <cmath>

namespace reference {
struct VerticalState {
    double height,velocity;
};

// Ballistic flight followed by underdamped compression on a flat, symmetric landing.
inline VerticalState landing(double t,double drop_above_contact,double contact_height,double gravity,
                             double mass,double total_spring,double total_damping) {
    const double touchdown=std::sqrt(2*drop_above_contact/gravity);
    if (t<=touchdown) return {contact_height+drop_above_contact-gravity*t*t*.5,-gravity*t};
    const double elapsed=t-touchdown;
    const double decay=total_damping/(2*mass);
    const double frequency=std::sqrt(total_spring/mass-decay*decay);
    const double equilibrium=mass*gravity/total_spring;
    const double a=-equilibrium,b=(gravity*touchdown+decay*a)/frequency;
    const double wave=a*std::cos(frequency*elapsed)+b*std::sin(frequency*elapsed);
    const double slope=frequency*(-a*std::sin(frequency*elapsed)+b*std::cos(frequency*elapsed));
    const double envelope=std::exp(-decay*elapsed);
    return {contact_height-equilibrium-envelope*wave,-envelope*(slope-decay*wave)};
}
}
