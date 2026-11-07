#pragma once

#include "CanvasCamera.h"
#include <DirectXMath.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace Canvas {

using ArrowId = uint64_t;

// Line shape of a mind-map arrow.
enum class ArrowStyle { Straight = 0, Curved = 1, Orthogonal = 2 };

// A drawing-only arrow between canvas objects (text frames, images, nodes) or free points.
// It carries no data and has nothing to do with node ports and connections.
struct CanvasArrow {
    ArrowId id{0};
    uint64_t fromId{0}, toId{0}; // 0 = free end at fromPoint / toPoint
    Point2D fromPoint, toPoint;
    ArrowStyle style{ArrowStyle::Straight};
    DirectX::XMFLOAT4 color{0.133f, 0.827f, 0.933f, 1.0f}; // cyan #22d3ee
    bool selected{false};
    bool cutTarget{false}; // crossed by the scissors stroke
};

namespace ArrowGeometry {

// Sides: 0 left, 1 right, 2 top, 3 bottom.
inline Point2D sideAnchor(const Rect& r, int side) {
    switch (side) {
    case 0: return {r.left(), r.y + r.height * 0.5f};
    case 1: return {r.right(), r.y + r.height * 0.5f};
    case 2: return {r.x + r.width * 0.5f, r.top()};
    default: return {r.x + r.width * 0.5f, r.bottom()};
    }
}
inline Point2D sideNormal(int side) {
    switch (side) {
    case 0: return {-1, 0};
    case 1: return {1, 0};
    case 2: return {0, -1};
    default: return {0, 1};
    }
}
inline float dist(Point2D a, Point2D b) { return std::hypot(b.x - a.x, b.y - a.y); }
inline Point2D axisToward(Point2D from, Point2D to) {
    const float dx = to.x - from.x, dy = to.y - from.y;
    if (std::abs(dx) >= std::abs(dy)) return {dx >= 0 ? 1.f : -1.f, 0};
    return {0, dy >= 0 ? 1.f : -1.f};
}

struct Ends {
    Point2D p0, p3; // start and tip
    Point2D n0, n3; // outward directions at both ends
};

// Each attached end sits on the side of its object that gives the shortest path to the other end.
inline Ends resolve(const std::optional<Rect>& a, Point2D freeA, const std::optional<Rect>& b, Point2D freeB) {
    constexpr float away = 1e5f; // penalty for a side that faces away from the target
    Ends e;
    if (a && b) {
        float best = 1e30f;
        for (int sa = 0; sa < 4; ++sa)
            for (int sb = 0; sb < 4; ++sb) {
                const auto pa = sideAnchor(*a, sa), pb = sideAnchor(*b, sb);
                const auto na = sideNormal(sa), nb = sideNormal(sb);
                const float dx = pb.x - pa.x, dy = pb.y - pa.y;
                float score = dist(pa, pb);
                if (na.x * dx + na.y * dy < 0) score += away;
                if (-(nb.x * dx + nb.y * dy) < 0) score += away;
                if (score < best) { best = score; e = {pa, pb, na, nb}; }
            }
        return e;
    }
    auto attach = [&](const Rect& r, Point2D target, Point2D& p, Point2D& n) {
        float best = 1e30f;
        for (int s = 0; s < 4; ++s) {
            const auto ps = sideAnchor(r, s), ns = sideNormal(s);
            float score = dist(ps, target);
            if (ns.x * (target.x - ps.x) + ns.y * (target.y - ps.y) < 0) score += away;
            if (score < best) { best = score; p = ps; n = ns; }
        }
    };
    if (a) {
        attach(*a, freeB, e.p0, e.n0);
        e.p3 = freeB;
        e.n3 = axisToward(freeB, e.p0);
    } else if (b) {
        attach(*b, freeA, e.p3, e.n3);
        e.p0 = freeA;
        e.n0 = axisToward(freeA, e.p3);
    } else {
        e.p0 = freeA;
        e.p3 = freeB;
        e.n0 = axisToward(freeA, freeB);
        e.n3 = {-e.n0.x, -e.n0.y};
    }
    return e;
}

// World-space polyline from the start to the tip.
inline std::vector<Point2D> path(const Ends& e, ArrowStyle style) {
    std::vector<Point2D> pts;
    if (style == ArrowStyle::Straight) {
        pts = {e.p0, e.p3};
    } else if (style == ArrowStyle::Curved) {
        const float k = std::max(40.f, dist(e.p0, e.p3) * 0.4f);
        const Point2D c1{e.p0.x + e.n0.x * k, e.p0.y + e.n0.y * k};
        const Point2D c2{e.p3.x + e.n3.x * k, e.p3.y + e.n3.y * k};
        constexpr int n = 32;
        for (int i = 0; i <= n; ++i) {
            const float t = float(i) / n, u = 1 - t;
            pts.push_back({u * u * u * e.p0.x + 3 * u * u * t * c1.x + 3 * u * t * t * c2.x + t * t * t * e.p3.x,
                           u * u * u * e.p0.y + 3 * u * u * t * c1.y + 3 * u * t * t * c2.y + t * t * t * e.p3.y});
        }
    } else {
        constexpr float m = 24.f;
        const Point2D a{e.p0.x + e.n0.x * m, e.p0.y + e.n0.y * m};
        const Point2D b{e.p3.x + e.n3.x * m, e.p3.y + e.n3.y * m};
        const bool h0 = e.n0.x != 0, h3 = e.n3.x != 0;
        std::vector<Point2D> raw{e.p0, a};
        if (h0 && h3) {
            const float mx = (a.x + b.x) * 0.5f;
            raw.push_back({mx, a.y});
            raw.push_back({mx, b.y});
        } else if (!h0 && !h3) {
            const float my = (a.y + b.y) * 0.5f;
            raw.push_back({a.x, my});
            raw.push_back({b.x, my});
        } else if (h0) {
            raw.push_back({b.x, a.y});
        } else {
            raw.push_back({a.x, b.y});
        }
        raw.push_back(b);
        raw.push_back(e.p3);
        // Drop repeated and collinear points so corners stay sharp right angles.
        for (const auto& p : raw) {
            if (!pts.empty() && dist(pts.back(), p) < 0.01f) continue;
            if (pts.size() >= 2) {
                const auto& p1 = pts[pts.size() - 2];
                const auto& p2 = pts.back();
                const float cross = (p2.x - p1.x) * (p.y - p2.y) - (p2.y - p1.y) * (p.x - p2.x);
                const float dot = (p2.x - p1.x) * (p.x - p2.x) + (p2.y - p1.y) * (p.y - p2.y);
                if (std::abs(cross) < 0.01f && dot > 0) { pts.back() = p; continue; }
            }
            pts.push_back(p);
        }
        if (pts.size() < 2) pts = {e.p0, e.p3};
        // Round every turn: each corner becomes a short arc tangent to both legs.
        if (pts.size() > 2) {
            std::vector<Point2D> rounded{pts.front()};
            for (size_t i = 1; i + 1 < pts.size(); ++i) {
                const auto &p0 = pts[i - 1], &c = pts[i], &p1 = pts[i + 1];
                const float r = std::min({14.f, dist(p0, c) * 0.5f, dist(c, p1) * 0.5f});
                if (r < 0.5f) { rounded.push_back(c); continue; }
                const float l0 = dist(p0, c), l1 = dist(c, p1);
                const Point2D in{c.x + (p0.x - c.x) / l0 * r, c.y + (p0.y - c.y) / l0 * r};
                const Point2D out{c.x + (p1.x - c.x) / l1 * r, c.y + (p1.y - c.y) / l1 * r};
                // Circular quarter arc: centre is the corner of the in-c-out square opposite to c.
                const Point2D o{in.x + out.x - c.x, in.y + out.y - c.y};
                constexpr int n = 8;
                const float a0 = std::atan2(in.y - o.y, in.x - o.x);
                float sweep = std::atan2(out.y - o.y, out.x - o.x) - a0;
                if (sweep > 3.14159265f) sweep -= 6.2831853f;
                if (sweep < -3.14159265f) sweep += 6.2831853f;
                for (int k = 0; k <= n; ++k) {
                    const float t = a0 + sweep * float(k) / n;
                    rounded.push_back({o.x + std::cos(t) * r, o.y + std::sin(t) * r});
                }
            }
            rounded.push_back(pts.back());
            pts.swap(rounded);
        }
    }
    return pts;
}

inline float distanceToSegment(Point2D p, Point2D a, Point2D b) {
    const float dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
    float t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.f;
    t = std::clamp(t, 0.f, 1.f);
    return dist(p, {a.x + dx * t, a.y + dy * t});
}
inline float distanceToPath(Point2D p, const std::vector<Point2D>& pts) {
    float best = 1e30f;
    for (size_t i = 1; i < pts.size(); ++i) best = std::min(best, distanceToSegment(p, pts[i - 1], pts[i]));
    return best;
}
inline bool segmentsCross(Point2D a, Point2D b, Point2D c, Point2D d) {
    auto orient = [](Point2D p, Point2D q, Point2D r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
    const float o1 = orient(a, b, c), o2 = orient(a, b, d), o3 = orient(c, d, a), o4 = orient(c, d, b);
    return ((o1 > 0) != (o2 > 0)) && ((o3 > 0) != (o4 > 0));
}
inline bool pathsCross(const std::vector<Point2D>& a, const std::vector<Point2D>& b) {
    for (size_t i = 1; i < a.size(); ++i)
        for (size_t j = 1; j < b.size(); ++j)
            if (segmentsCross(a[i - 1], a[i], b[j - 1], b[j])) return true;
    return false;
}

} // namespace ArrowGeometry
} // namespace Canvas
