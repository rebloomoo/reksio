#pragma once
// the debug overlay's Sekai layer, shared by the games whose WORLD runs on Sekai (riwc now, ric later): what Sekai
// collides with and the waypoint meshes it finds paths on, as lines on the screen's pixels. a game fills SekaiState
// from its own World and Sekai (riwc: objects/sekaistate_riwc.cpp) and this turns it into lines; nothing here knows
// a game's structs. the screen point of a sekai point (x, y, z) is the one World moves a linked graphic to: (offX + x,
// offY - y), z is depth; ode keeps sekai's (x, y, z) as (x, z, y), so an ode point (x, y, z) is at (offX + x, offY - z).
// read only: the state is pointers into the game's own memory for the length of one call, nothing is written there,
// nothing stepped. not engine behaviour: the overlay calls it only while it is on
#include <cstdint>
#include <vector>

namespace bloomoo::platform {

// one collision geom as ode holds it
struct SekaiGeom {
    enum Kind : uint8_t { Box, Sphere, Capsule, Plane, Trimesh };
    Kind kind;
    bool dynamic;            // a body Sekai moves
    bool enabled;            // ode collides it
    const double* pos;       // ode x, y, z
    const double* R;         // ode's 3x4 rotation, rows of four
    double size[4];          // box: the three sides; sphere: radius; capsule: radius, length; plane: a, b, c, d
    // trimesh: vertices (3 doubles, ode's axes, relative to pos before R) and triangles (3 indices)
    const void* meshKey;     // the mesh's owner, for the edge cache
    const double* verts;
    const int32_t* idx;
    uint32_t vcount, tcount;
};

// a waypoint mesh's edge, sekai x and y of both ends
struct SekaiEdge {
    float x0, y0, x1, y1;
    bool enabled;
};

// the way an entity walks, sekai x and y: from where it is (from) to its current target pts[target], then on along
// pts. a path (riwc: Entity::path, FindPath's and AddToPath's points, the front one its target) ends at its last
// point; a route (Entity::route with routeIdx) goes round to target again
struct SekaiPath {
    float fromX, fromY;
    std::vector<std::pair<float, float>> pts;
    int target = 0;
    bool loop = false;
};

struct SekaiState {
    double offX = 400, offY = 300;  // World's camera offsets
    double bkgX = 0, bkgY = 0;      // and its GETBKGPOSX/Y, where the scripts scroll the background to
    std::vector<SekaiGeom> geoms;   // cleared and refilled by the game, capacity kept
    std::vector<SekaiEdge> edges;
    std::vector<SekaiPath> paths;
    int nodes = 0;
};

struct SekaiLine {
    // Path: an entity's way and a cross on its current target, drawn last, over the rest
    enum Kind : uint8_t { Box, Sphere, Capsule, Plane, Trimesh, Waypoint, Path, Kinds };
    enum : uint8_t { Dynamic = 1, Disabled = 2 };
    float x0, y0, x1, y1;  // screen pixels, clipped to the screen
    Kind kind;
    uint8_t flags;
};

struct SekaiShapes {
    std::vector<SekaiLine> lines;  // cleared and refilled, capacity kept
    int geoms = 0;
    int nodes = 0;
    int paths = 0;
    bool capped = false;  // a trimesh had more edges than kMaxTrimeshEdges: every n-th is drawn
};

// the most edges one trimesh draws; the shipped ones have at most some twenty thousand before the repeats go
constexpr int kMaxTrimeshEdges = 40000;

// the lines of a state on a w x h screen. a trimesh's edges are worked out once and kept (by meshKey, its vertices
// and its rotation) while it stays in the states handed in
void sekaiLines(const SekaiState& st, int w, int h, SekaiShapes& out);

}  // namespace bloomoo::platform
