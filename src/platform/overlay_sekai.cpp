// the debug overlay's Sekai layer (overlay_sekai.h): wireframes of a game's Sekai state on the screen
#include "platform/overlay_sekai.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace bloomoo::platform {

namespace {

struct View {
    double offX, offY;
    double w, h;
    SekaiShapes* out;

    double sx(const double* p) const { return offX + p[0]; }
    double sy(const double* p) const { return offY - p[2]; }

    // liang-barsky against the screen and a pixel around it
    void line(double x0, double y0, double x1, double y1, SekaiLine::Kind k, uint8_t f) const {
        double t0 = 0, t1 = 1;
        const double dx = x1 - x0, dy = y1 - y0;
        const double p[4] = {-dx, dx, -dy, dy};
        const double q[4] = {x0 + 1, w - x0, y0 + 1, h - y0};
        for (int i = 0; i < 4; i++) {
            if (p[i] == 0) {
                if (q[i] < 0) return;
                continue;
            }
            const double r = q[i] / p[i];
            if (p[i] < 0) {
                if (r > t1) return;
                t0 = std::max(t0, r);
            } else {
                if (r < t0) return;
                t1 = std::min(t1, r);
            }
        }
        if (!(t0 <= t1)) return;  // a nan as well
        out->lines.push_back({(float)(x0 + t0 * dx), (float)(y0 + t0 * dy), (float)(x0 + t1 * dx),
                              (float)(y0 + t1 * dy), k, f});
    }

    void circle(double cx, double cy, double r, SekaiLine::Kind k, uint8_t f) const {
        if (!(r > 0) || cx + r < -1 || cy + r < -1 || cx - r > w || cy - r > h) return;
        const int n = std::clamp((int)(r * 0.5) + 12, 12, 64);
        double px = cx + r, py = cy;
        for (int i = 1; i <= n; i++) {
            const double a = 6.283185307179586 * i / n;
            const double nx = cx + r * std::cos(a), ny = cy + r * std::sin(a);
            line(px, py, nx, ny, k, f);
            px = nx;
            py = ny;
        }
    }
};

// R (3x4, rows of four) times v
void rot(const double* R, const double* v, double* out) {
    for (int i = 0; i < 3; i++) out[i] = R[i * 4] * v[0] + R[i * 4 + 1] * v[1] + R[i * 4 + 2] * v[2];
}

void box(const View& v, const SekaiGeom& g, uint8_t f) {
    double c[8][2];
    for (int i = 0; i < 8; i++) {
        const double l[3] = {(i & 1 ? 0.5 : -0.5) * g.size[0], (i & 2 ? 0.5 : -0.5) * g.size[1],
                             (i & 4 ? 0.5 : -0.5) * g.size[2]};
        double r[3];
        rot(g.R, l, r);
        const double p[3] = {g.pos[0] + r[0], g.pos[1] + r[1], g.pos[2] + r[2]};
        c[i][0] = v.sx(p);
        c[i][1] = v.sy(p);
    }
    // the twelve edges: corners that differ in one bit
    for (int i = 0; i < 8; i++)
        for (int b = 1; b < 8; b <<= 1)
            if (!(i & b)) v.line(c[i][0], c[i][1], c[i | b][0], c[i | b][1], SekaiLine::Box, f);
}

// a capped cylinder along its local z: the circles of both caps and the two lines along its sides
void capsule(const View& v, const SekaiGeom& g, uint8_t f) {
    const double r = g.size[0], half = g.size[1] * 0.5;
    const double ax[3] = {g.R[2] * half, g.R[6] * half, g.R[10] * half};
    const double a[3] = {g.pos[0] + ax[0], g.pos[1] + ax[1], g.pos[2] + ax[2]};
    const double b[3] = {g.pos[0] - ax[0], g.pos[1] - ax[1], g.pos[2] - ax[2]};
    const double x0 = v.sx(a), y0 = v.sy(a), x1 = v.sx(b), y1 = v.sy(b);
    v.circle(x0, y0, r, SekaiLine::Capsule, f);
    v.circle(x1, y1, r, SekaiLine::Capsule, f);
    const double len = std::hypot(x1 - x0, y1 - y0);
    if (!(len > 0.5)) return;  // seen end on
    const double nx = -(y1 - y0) / len * r, ny = (x1 - x0) / len * r;
    v.line(x0 + nx, y0 + ny, x1 + nx, y1 + ny, SekaiLine::Capsule, f);
    v.line(x0 - nx, y0 - ny, x1 - nx, y1 - ny, SekaiLine::Capsule, f);
}

// a x + b y + c z = d where it crosses depth 0 (ode y); one facing the screen has no line
void plane(const View& v, const SekaiGeom& g, uint8_t f) {
    const double a = g.size[0], c = g.size[2], d = g.size[3];
    const double n = a * a + c * c;
    if (!(n > 1e-6)) return;
    const double p0[3] = {a * d / n, 0, c * d / n};
    const double big = 1e5;
    const double p1[3] = {p0[0] - c * big, 0, p0[2] + a * big};
    const double p2[3] = {p0[0] + c * big, 0, p0[2] - a * big};
    v.line(v.sx(p1), v.sy(p1), v.sx(p2), v.sy(p2), SekaiLine::Plane, f);
}

// a trimesh's edges once, turned by its R and projected, relative to its position: one shared by two triangles, or
// two that fall on the same quarter pixels, is drawn once
struct MeshEdges {
    const double* verts = nullptr;
    uint32_t vcount = 0, tcount = 0;
    std::array<double, 6> sample{};  // the first and last vertex: a new mesh where an old one was is told apart
    std::array<double, 12> R{};
    std::vector<float> edges;  // x0, y0, x1, y1 relative to the geom's screen point
    bool capped = false;
    unsigned seen = 0;
};
std::unordered_map<const void*, MeshEdges> g_meshes;
unsigned g_frame = 0;

const MeshEdges& meshEdges(const SekaiGeom& g) {
    MeshEdges& m = g_meshes[g.meshKey];
    m.seen = g_frame;
    std::array<double, 12> R;
    std::copy(g.R, g.R + 12, R.begin());
    std::array<double, 6> sample{};
    if (g.vcount) {
        std::copy(g.verts, g.verts + 3, sample.begin());
        std::copy(g.verts + (size_t)(g.vcount - 1) * 3, g.verts + (size_t)g.vcount * 3, sample.begin() + 3);
    }
    if (m.verts == g.verts && m.vcount == g.vcount && m.tcount == g.tcount && m.sample == sample && m.R == R)
        return m;
    m.verts = g.verts;
    m.vcount = g.vcount;
    m.tcount = g.tcount;
    m.sample = sample;
    m.R = R;
    m.edges.clear();
    m.capped = false;
    std::vector<std::array<int32_t, 4>> keys;
    keys.reserve((size_t)g.tcount * 3);
    for (uint32_t k = 0; k < g.tcount; k++) {
        int32_t p[3][2];
        for (int j = 0; j < 3; j++) {
            const int32_t i = g.idx[k * 3 + j];
            if (i < 0 || (uint32_t)i >= g.vcount) return m;  // no such mesh is built; nothing drawn then
            double r[3];
            rot(g.R, g.verts + (size_t)i * 3, r);
            p[j][0] = (int32_t)std::lround(r[0] * 4);
            p[j][1] = (int32_t)std::lround(-r[2] * 4);
        }
        for (int j = 0; j < 3; j++) {
            const int32_t* a = p[j];
            const int32_t* b = p[(j + 1) % 3];
            if (a[0] == b[0] && a[1] == b[1]) continue;
            if (std::make_pair(a[0], a[1]) < std::make_pair(b[0], b[1])) keys.push_back({a[0], a[1], b[0], b[1]});
            else keys.push_back({b[0], b[1], a[0], a[1]});
        }
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    size_t step = 1;
    if (keys.size() > (size_t)kMaxTrimeshEdges) {
        step = (keys.size() + kMaxTrimeshEdges - 1) / kMaxTrimeshEdges;
        m.capped = true;
    }
    m.edges.reserve(keys.size() / step * 4 + 4);
    for (size_t i = 0; i < keys.size(); i += step)
        for (int j = 0; j < 4; j++) m.edges.push_back(keys[i][j] * 0.25f);
    return m;
}

void trimesh(const View& v, const SekaiGeom& g, uint8_t f) {
    if (!g.verts || !g.idx || !g.meshKey) return;
    const MeshEdges& m = meshEdges(g);
    if (m.capped) v.out->capped = true;
    const double ox = v.sx(g.pos), oy = v.sy(g.pos);
    for (size_t i = 0; i + 3 < m.edges.size(); i += 4)
        v.line(ox + m.edges[i], oy + m.edges[i + 1], ox + m.edges[i + 2], oy + m.edges[i + 3], SekaiLine::Trimesh, f);
}

}  // namespace

void sekaiLines(const SekaiState& st, int w, int h, SekaiShapes& out) {
    out.lines.clear();
    out.geoms = 0;
    out.nodes = st.nodes;
    out.capped = false;
    g_frame++;
    // what does not move goes by whole pixels with the background: the scripts put it at GETBKGPOSX/Y taken whole,
    // toward 0 (NUREK's background y is 200 + (int)GETBKGPOSY, measured pass by pass), and the camera keeps
    // off + bkg the same as it scrolls (Camera::update: 400 in x, 300 in y). on the unrounded camera each vertex's
    // pixel turned over at its own fraction, and the meshes and walls wobbled against the picture by a pixel. what
    // moves keeps the unrounded camera, as World's _ftol(off + x) of its graphic has it
    const double fixX = std::round(st.offX + st.bkgX) - std::trunc(st.bkgX);
    const double fixY = std::round(st.offY + st.bkgY) - std::trunc(st.bkgY);
    const View v{st.offX, st.offY, (double)w, (double)h, &out};
    const View still{fixX, fixY, (double)w, (double)h, &out};
    // the waypoint meshes under the bodies
    for (const SekaiEdge& e : st.edges)
        still.line(fixX + e.x0, fixY - e.y0, fixX + e.x1, fixY - e.y1, SekaiLine::Waypoint,
                   e.enabled ? 0 : SekaiLine::Disabled);
    for (const SekaiGeom& g : st.geoms) {
        if (!g.pos || !g.R) continue;
        uint8_t f = g.dynamic ? SekaiLine::Dynamic : 0;
        if (!g.enabled) f |= SekaiLine::Disabled;
        out.geoms++;
        const View& gv = g.dynamic ? v : still;
        switch (g.kind) {
        case SekaiGeom::Box: box(gv, g, f); break;
        case SekaiGeom::Sphere: gv.circle(gv.sx(g.pos), gv.sy(g.pos), g.size[0], SekaiLine::Sphere, f); break;
        case SekaiGeom::Capsule: capsule(gv, g, f); break;
        case SekaiGeom::Plane: plane(gv, g, f); break;
        case SekaiGeom::Trimesh: trimesh(gv, g, f); break;
        }
    }
    // the ways the entities walk, over everything: from the entity to its target, a cross on the target, then the
    // rest of the points (a route round to its target again)
    out.paths = 0;
    for (const SekaiPath& p : st.paths) {
        const int n = (int)p.pts.size();
        if (n == 0 || p.target < 0 || p.target >= n) continue;
        out.paths++;
        // the points are the meshes' (still), the entity is a body
        auto sx = [&](int i) { return fixX + p.pts[(size_t)i].first; };
        auto sy = [&](int i) { return fixY - p.pts[(size_t)i].second; };
        const double tx = sx(p.target), ty = sy(p.target);
        v.line(st.offX + p.fromX, st.offY - p.fromY, tx, ty, SekaiLine::Path, 0);
        v.line(tx - 4, ty - 4, tx + 4, ty + 4, SekaiLine::Path, 0);
        v.line(tx - 4, ty + 4, tx + 4, ty - 4, SekaiLine::Path, 0);
        const int steps = p.loop ? n : n - 1 - p.target;
        for (int k = 0; k < steps; k++) {
            const int a = (p.target + k) % n, b = (p.target + k + 1) % n;
            v.line(sx(a), sy(a), sx(b), sy(b), SekaiLine::Path, 0);
        }
    }
    // the trimeshes gone since the last look
    for (auto it = g_meshes.begin(); it != g_meshes.end();)
        it = it->second.seen == g_frame ? std::next(it) : g_meshes.erase(it);
}

}  // namespace bloomoo::platform
