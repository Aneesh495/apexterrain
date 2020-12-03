#include "apex/race.hpp"

namespace apex {
Planner::Planner(const Track& track,double wetness):track_(&track),wetness_(wetness) {
    const auto& road=track.road();
    speeds_.reserve(road.size());
    for (const auto& p:road) {
        const auto a=track.at(p.distance-8);
        const auto b=track.at(p.distance+8);
        const double curvature=std::abs(angle_between(a.tangent,b.tangent))/16;
        const double grip=std::min(surface_grip(p.left,wetness),surface_grip(p.right,wetness));
        speeds_.push_back(clamp(std::sqrt(gravity*grip*.61/std::max(.002,curvature)),9.5,34));
    }
    const auto count=speeds_.size();
    for (int sweep=0;sweep<2;++sweep) {
        if (track.course().closed) speeds_.back()=std::min(speeds_.back(),speeds_.front());
        for (std::size_t i=count-1;i>0;--i) {
            const double distance=road[i].distance-road[i-1].distance;
            speeds_[i-1]=std::min(speeds_[i-1],std::sqrt(speeds_[i]*speeds_[i]+2*3.8*distance));
        }
    }
}
double Planner::profiled_speed(double distance) const {
    const auto s=track_->at(distance).distance;
    const auto& road=track_->road();
    const auto it=std::lower_bound(road.begin(),road.end(),s,
                                   [](const RoadPoint& p,double value){return p.distance<value;});
    return speeds_[std::min(speeds_.size()-1,static_cast<std::size_t>(it-road.begin()))];
}

Control Planner::drive(const Entrant& self,std::span<const Entrant> grid,double difficulty,
                       PursuitState& state,bool baseline,double pit_distance,double wetness) const {
    const auto& v=self.vehicle;
    const auto& spec=vehicles()[self.car];
    const auto p=track_->project(v.position);
    const double s=p.point.distance;
    const double speed=planar(v.velocity);
    const Vec heading=normalized(flat(v.forward()));
    const double lookahead=clamp(5.2+speed*.44,5,23);
    const auto waypoint=track_->at(s+lookahead);
    const Vec direction=normalized(flat(p.point.tangent));
    const auto previous=track_->at(s-14);
    const auto upcoming=track_->at(s+24);
    const double swing=angle_between(previous.tangent,upcoming.tangent);
    double desired_line=baseline?0:clamp(-swing*2.6,-1.6,1.6);
    double target_speed=baseline?20.5:profiled_speed(s+2)*mix(.81,1.06,difficulty);
    const double far_ahead=profiled_speed(s+lookahead+9);
    if (!baseline) target_speed=std::min(target_speed,std::sqrt(far_ahead*far_ahead+5*lookahead));
    if (!baseline&&wetness!=wetness_) {
        const auto material=p.lateral<0?p.point.left:p.point.right;
        target_speed*=std::sqrt(surface_grip(material,wetness)/surface_grip(material,wetness_));
    }
    const bool pit=pit_distance>0;
    const double pit_delta=pit_distance-s;
    if (pit&&pit_delta>-7&&pit_delta<48) {
        desired_line=p.point.half_width*.70;
        target_speed=clamp((pit_delta-1)*.43,2.4,13);
    }
    if (!baseline && !(pit&&pit_delta<35&&pit_delta>-8)) for (const auto& other:grid) {
        if (&other==&self||other.outcome!=Outcome::running) continue;
        const auto delta=flat(other.vehicle.position-v.position);
        const double forward=dot(delta,direction);
        const double lateral=dot(delta,right(direction));
        if (forward<1||forward>18||std::abs(lateral)>4.9) continue;
        if (std::abs(lateral+state.line-p.lateral)<3.2) desired_line=p.lateral+(lateral>=0?-3.3:3.3);
        if (forward<6&&std::abs(lateral)<2.2) target_speed=std::min(target_speed,other.vehicle.speed()*.80+1.2);
    }
    desired_line=clamp(desired_line,-p.point.half_width+1.8,p.point.half_width-1.8);
    state.line=mix(state.line,desired_line,pit?.06:.035);

    const auto target=waypoint.center+right(waypoint.tangent)*state.line;
    const auto aim=normalized(flat(target-v.position),direction);
    const double error=angle_between(heading,aim);
    const double body_speed=dot(v.velocity,heading);
    const double look_angle=angle_between(direction,normalized(flat(waypoint.tangent)));
    const double steer_limit=spec.steering/(1+std::abs(body_speed)*.021);
    const double geometric=std::atan2(2*spec.wheelbase*std::sin(error),lookahead);
    const double yaw_rate=body_speed*std::tan(geometric)/spec.wheelbase;
    Control result;
    result.steer=clamp((geometric+.19*error+.14*(yaw_rate-v.angular.y))/steer_limit,-1,1);
    if (p.error>p.point.half_width || std::abs(error)>.55)
        target_speed=std::min(target_speed,mix(5.,13.,1-unit(std::abs(error)/pi)));
    if (!baseline && std::abs(look_angle)>.5) target_speed=std::min(18.,target_speed);
    const double error_speed=target_speed-body_speed;
    const bool launch=s<14.0&&std::abs(error)<.50;
    result.throttle=unit(error_speed*.25+(target_speed>3?.16:0));
    if (launch&&speed<4) result.throttle=std::max(.55,result.throttle);
    result.brake=unit(-error_speed*.23);
    if (pit&&std::abs(pit_delta)<7.25&&p.lateral>p.point.half_width*.49) {
        result.service=true;
        result.brake=.84;
        result.throttle=0;
    }
    if ((self.stuck>3.2&&std::abs(error)>1.1)||dot(v.orientation.rotate(up),up)<.30)
        state.recovery+=tick_seconds;
    else state.recovery=std::max(0.,state.recovery-2*tick_seconds);
    if (state.recovery>.8&&state.recovery<2.7) {
        result.throttle=.45;
        result.brake=0;
        result.steer=error>0?-1:1;
        result.reverse=true;
    }
    result.recover=(state.recovery>3.1||self.stuck>10||self.off_time>8||self.progress-self.cleared_distance>32)&&!result.service;
    return result;
}
}
