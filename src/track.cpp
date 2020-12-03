#include "apex/track.hpp"
#include <fstream>
#include <iomanip>
#include <locale>
#include <stdexcept>

namespace apex {
namespace {
constexpr double cell_size=26;
constexpr double search_margin=17;
constexpr std::size_t maximum_nodes=96;
constexpr std::string_view surface_names[]{"asphalt","gravel","dirt","grass","curb","snow"};

bool safe_id(std::string_view value) {
    return !value.empty()&&std::ranges::all_of(value,[](char c){
        return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-';
    });
}
Surface parse_surface(std::string_view name) {
    for (int i=0;i<static_cast<int>(std::size(surface_names));++i) if (name==surface_names[i]) return static_cast<Surface>(i);
    throw std::runtime_error("unknown course surface");
}
Vec catmull(Vec a, Vec b, Vec c, Vec d, double t) {
    return (b*2+(c-a)*t+(a*2-b*5+c*4-d)*(t*t)+(-a+b*3-c*3+d)*(t*t*t))*.5;
}
RoadPoint interpolate(const RoadPoint& a,const RoadPoint& b,double t) {
    return {mix(a.center,b.center,t),normalized(mix(a.tangent,b.tangent,t)),
            mix(a.distance,b.distance,t),mix(a.half_width,b.half_width,t),
            mix(a.bank,b.bank,t),a.left,a.right};
}
}

std::string_view surface_name(Surface s) { return surface_names[static_cast<int>(s)]; }
double surface_grip(Surface s,double wetness) {
    constexpr double dry[]{1.17,.83,.77,.59,.91,.50};
    constexpr double wet[]{.72,.64,.52,.34,.61,.35};
    const auto i=static_cast<int>(s);
    return mix(dry[i],wet[i],unit(wetness));
}
Course read_course(const std::filesystem::path& path) {
    if (std::filesystem::file_size(path)>65536) throw std::runtime_error("course exceeds 64 KiB");
    std::ifstream in(path);
    in.imbue(std::locale::classic());
    std::string magic,topology;
    int version{};
    Course c;
    if (!(in>>magic>>version>>c.id>>std::quoted(c.name)>>c.environment>>topology>>c.terrain_amplitude>>c.rain)
        || magic!="APEX_COURSE" || version!=1 || (topology!="closed" && topology!="open"))
        throw std::runtime_error("invalid course header: "+path.string());
    c.closed=topology=="closed";
    for (std::string record; in>>record;) {
        CourseNode n;
        std::string left,right_material;
        if (record!="node"|| !(in>>n.position.x>>n.position.y>>n.position.z>>n.half_width>>n.bank>>left>>right_material)
            || c.nodes.size()==maximum_nodes)
            throw std::runtime_error("invalid node: "+path.string());
        n.left=parse_surface(left);
        n.right=parse_surface(right_material);
        c.nodes.push_back(n);
    }
    return c;
}
void write_course(const Course& c,std::ostream& out) {
    out.imbue(std::locale::classic());
    out<<std::setprecision(10)<<"APEX_COURSE 1 "<<c.id<<' '<<std::quoted(c.name)<<' '<<c.environment
       <<' '<<(c.closed?"closed":"open")<<' '<<c.terrain_amplitude<<' '<<c.rain<<'\n';
    for (const auto& n:c.nodes)
        out<<"node "<<n.position.x<<' '<<n.position.y<<' '<<n.position.z<<' '<<n.half_width<<' '
           <<n.bank<<' '<<surface_name(n.left)<<' '<<surface_name(n.right)<<'\n';
}
Track::Track(Course course):source_(std::move(course)) {
    const auto& c=source_;
    if (!safe_id(c.id)||c.id.size()>40||c.name.empty()||c.name.size()>48||!safe_id(c.environment)||
        c.nodes.size()<4||c.nodes.size()>maximum_nodes||
        !(c.rain>=0&&c.rain<=1&&c.terrain_amplitude>=0&&c.terrain_amplitude<=4))
        throw std::runtime_error("course contract violation: "+c.id);
    const int count=static_cast<int>(c.nodes.size());
    const auto node=[&](int i)->const CourseNode& {
        return c.nodes[c.closed?(i+count)%count:std::clamp(i,0,count-1)];
    };
    const int segments=c.closed?count:count-1;
    for (int i=0;i<segments;++i) {
        const auto& a=node(i);
        const auto& b=node(i+1);
        const double span=planar(b.position-a.position);
        if (!(span>=14&&span<=430) || std::abs(b.position.y-a.position.y)/span>.29 ||
            !finite(a.position)|| !finite(b.position))
            throw std::runtime_error("course spacing or grade violation: "+c.id);
        const int subdivisions=static_cast<int>(std::ceil(span/4.0));
        for (int j=0;j<subdivisions;++j) {
            const double t=static_cast<double>(j)/subdivisions;
            road_.push_back({catmull(node(i-1).position,a.position,b.position,node(i+2).position,t),
                             {},0,mix(a.half_width,b.half_width,t),mix(a.bank,b.bank,t),a.left,a.right});
        }
    }
    const auto& last=node(segments);
    road_.push_back({last.position,{},0,last.half_width,last.bank,last.left,last.right});
    for (std::size_t i=0;i<road_.size();++i) {
        auto& p=road_[i];
        const auto before=i?i-1:(c.closed?road_.size()-2:0);
        const auto after=i+1<road_.size()?i+1:(c.closed?1:i);
        p.tangent=normalized(road_[after].center-road_[before].center);
        if (!(p.half_width>=5&&p.half_width<=18&&std::abs(p.bank)<=.32&&
              std::abs(p.center.x)<=2000&&std::abs(p.center.z)<=2000&&std::abs(p.tangent.y)<.40))
            throw std::runtime_error("course bank, width, bounds or spline grade violation: "+c.id);
        if (!i) continue;
        const auto& prev=road_[i-1];
        const auto span=apex::length(p.center-prev.center);
        if (span<.18||dot(p.tangent,prev.tangent)<.40)
            throw std::runtime_error("course folds between samples: "+c.id);
        p.distance=prev.distance+span;
        const auto a=cell({std::min(prev.center.x,p.center.x)-search_margin,0,
                           std::min(prev.center.z,p.center.z)-search_margin});
        const auto b=cell({std::max(prev.center.x,p.center.x)+search_margin,0,
                           std::max(prev.center.z,p.center.z)+search_margin});
        for (int x=a.x;x<=b.x;++x)
            for (int z=a.z;z<=b.z;++z) grid_[{x,z}].push_back(static_cast<std::uint32_t>(i-1));
    }
    if (length()<240||length()>5000) throw std::runtime_error("course length outside 240 to 5000 m");
    for (std::size_t i=0;i+1<road_.size();++i) {
        const auto& a=road_[i];
        const auto& b=road_[i+1];
        const auto segment=flat(b.center-a.center);
        for (std::size_t j=i+2;j+1<road_.size();++j) {
            const auto& p=road_[j];
            const double separation=p.distance-a.distance;
            const double route_gap=c.closed?std::min(separation,length()-separation):separation;
            if (route_gap<75) continue;
            const auto offset=flat(p.center-a.center);
            const double t=unit(dot(segment,offset)/dot(segment,segment));
            if (planar(offset-segment*t)<a.half_width+p.half_width+1)
                throw std::runtime_error("overlapping course ribbons: "+c.id);
        }
    }
    constexpr int sector_count=6;
    const double end=c.closed?length()+start():length()-13;
    for (int i=1;i<=sector_count;++i) {
        const auto s=mix(start(),end,static_cast<double>(i)/sector_count);
        const auto p=at(s);
        gates_.push_back({p.center,normalized(flat(p.tangent)),p.half_width+1.2,s});
    }
}
std::size_t Track::CellHash::operator()(Cell cell) const {
    return (static_cast<std::uint32_t>(cell.x)*0x9E3779B1u)^(static_cast<std::uint32_t>(cell.z)*0x85EBCA77u);
}
Track::Cell Track::cell(Vec p) {
    return {static_cast<int>(std::floor(p.x/cell_size)),static_cast<int>(std::floor(p.z/cell_size))};
}
RoadPoint Track::at(double s) const {
    if (source_.closed) {
        s=std::fmod(s,length());
        if (s<0) s+=length();
    } else s=clamp(s,0,length());
    const auto it=std::upper_bound(road_.begin(),road_.end(),s,
                                   [](double value,const RoadPoint& p){return value<p.distance;});
    if (it==road_.end()) return road_.back();
    const auto& a=*(it-1);
    return interpolate(a,*it,(s-a.distance)/(it->distance-a.distance));
}
Projection Track::project(Vec point) const {
    Projection best;
    const auto compare=[&](std::size_t i) {
        const auto& a=road_[i];
        const auto& b=road_[i+1];
        const auto ab=flat(b.center-a.center);
        const auto offset=flat(point-a.center);
        const double t=unit(dot(offset,ab)/dot(ab,ab));
        const auto d=offset-ab*t;
        const double error=dot(d,d);
        if (error>=best.error) return;
        best.point=interpolate(a,b,t);
        best.lateral=dot(d,right(best.point.tangent));
        best.error=error;
    };
    const auto found=grid_.find(cell(point));
    if (found!=grid_.end())
        for (const auto index:found->second) compare(index);
    if (best.error>search_margin*search_margin)
        for (std::size_t i=0;i+1<road_.size();++i) compare(i);
    best.error=std::sqrt(best.error);
    return best;
}
double Track::height(const Projection& p,Vec world) const {
    const double offset=p.lateral;
    const auto& q=p.point;
    const double off=std::max(0.0,p.error-q.half_width);
    const double curb=.085*std::sin(pi*unit(off/.85));
    const double gravel=source_.terrain_amplitude*.15*unit((off-.7)/7)*
                        std::sin(world.x*.26)*std::sin(world.z*.21);
    return q.center.y+std::tan(q.bank)*clamp(offset,-q.half_width-1.5,q.half_width+1.5)+curb+gravel;
}
Ground Track::ground(Vec point,double wetness) const {
    const auto p=project(point);
    const auto& q=p.point;
    const double off=std::max(0.0,p.error-q.half_width);
    Surface material=p.lateral<0?q.left:q.right;
    if (off>0) material=off<.85?Surface::curb:(off<6?Surface::gravel:Surface::grass);
    const Vec side=right(q.tangent);
    const double curb_slope=off>0&&off<.85?.085*pi/.85*std::cos(pi*off/.85)*std::copysign(1.,p.lateral):0;
    const double rough=source_.terrain_amplitude*.15*unit((off-.7)/7);
    const double lateral_slope=(off<1.5?std::tan(q.bank):0)+curb_slope;
    const Vec grade=normalized(flat(q.tangent))*q.tangent.y/std::max(.5,planar(q.tangent));
    const Vec gradient=grade+side*lateral_slope+
        Vec{rough*.26*std::cos(point.x*.26)*std::sin(point.z*.21),0,
            rough*.21*std::sin(point.x*.26)*std::cos(point.z*.21)};
    return {height(p,point),normalized(up-gradient,up),material,surface_grip(material,wetness),p.lateral,off};
}
bool Track::crosses(const Gate& g,Vec from,Vec to,double* fraction) const {
    const double a=dot(flat(from-g.center),g.tangent);
    const double b=dot(flat(to-g.center),g.tangent);
    if (a>=0||b<0||b-a<1e-9) return false;
    const double t=-a/(b-a);
    const Vec crossing=mix(from,to,t)-g.center;
    if (std::abs(dot(crossing,right(g.tangent)))>g.half_width || std::abs(crossing.y)>5) return false;
    if (fraction) *fraction=t;
    return true;
}
void Track::export_obj(std::ostream& out) const {
    out.imbue(std::locale::classic());
    out<<std::setprecision(9)<<"o "<<source_.id<<'\n';
    for (const auto& p:road_) {
        for (const double offset:{-p.half_width,0.,p.half_width}) {
            const auto v=p.center+right(p.tangent)*offset+up*(std::tan(p.bank)*offset);
            out<<"v "<<v.x<<' '<<v.y<<' '<<v.z<<'\n';
        }
    }
    for (std::size_t i=1;i<road_.size();++i) {
        const auto a=3*i-2;
        for (const auto b:{a,a+1}) out<<"f "<<b<<' '<<b+3<<' '<<b+4<<' '<<b+1<<'\n';
    }
}
std::vector<Track> load_tracks(const std::filesystem::path& path) {
    std::vector<std::filesystem::path> files;
    for (const auto& entry:std::filesystem::directory_iterator(path))
        if (entry.is_regular_file()&&entry.path().extension()==".course") files.push_back(entry.path());
    std::sort(files.begin(),files.end());
    if (files.empty()||files.size()>32) throw std::runtime_error("track catalog count outside 1 to 32");
    std::vector<Track> result;
    for (const auto& f:files) {
        auto course=read_course(f);
        for (const auto& track:result)
            if (track.course().id==course.id) throw std::runtime_error("duplicate track id: "+course.id);
        result.emplace_back(std::move(course));
    }
    return result;
}
}
