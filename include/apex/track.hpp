#pragma once
#include "apex/math.hpp"
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <string>
#include <limits>
#include <unordered_map>
#include <vector>

namespace apex {
enum class Surface { asphalt, gravel, dirt, grass, curb, snow };
std::string_view surface_name(Surface);
double surface_grip(Surface,double wetness);

struct CourseNode {
    Vec position;
    double half_width{}, bank{};
    Surface left{},right{};
};
struct Course {
    std::string id,name,environment;
    bool closed{true};
    double terrain_amplitude{}, rain{};
    std::vector<CourseNode> nodes;
};
struct RoadPoint {
    Vec center,tangent;
    double distance{},half_width{},bank{};
    Surface left{},right{};
};
struct Projection {
    RoadPoint point;
    double lateral{}, error{std::numeric_limits<double>::infinity()};
};
struct Ground {
    double height{};
    Vec normal{up};
    Surface surface{Surface::grass};
    double grip{}, lateral{}, offroad{};
};
struct Gate {
    Vec center, tangent;
    double half_width{}, distance{};
};

Course read_course(const std::filesystem::path&);
void write_course(const Course&,std::ostream&);

class Track {
public:
    explicit Track(Course course);
    const Course& course() const { return source_; }
    const std::vector<RoadPoint>& road() const { return road_; }
    const std::vector<Gate>& gates() const { return gates_; }
    double length() const { return road_.back().distance; }
    double start() const { return 12; }
    RoadPoint at(double distance) const;
    Projection project(Vec point) const;
    Ground ground(Vec point,double wetness) const;
    bool crosses(const Gate&,Vec from,Vec to,double* fraction=nullptr) const;
    void export_obj(std::ostream&) const;
    double height(const Projection&, Vec world) const;
private:
    struct Cell {
        int x,z;
        bool operator==(const Cell&) const = default;
    };
    struct CellHash { std::size_t operator()(Cell cell) const; };
    static Cell cell(Vec point);
    Course source_;
    std::vector<RoadPoint> road_;
    std::vector<Gate> gates_;
    std::unordered_map<Cell,std::vector<std::uint32_t>,CellHash> grid_;
};
std::vector<Track> load_tracks(const std::filesystem::path&);
}
