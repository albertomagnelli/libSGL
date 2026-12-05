#include "StrokeTessellate.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sgl::detail {

namespace {

constexpr f32 kPi             = 3.14159265358979323846f;
constexpr f32 kEpsilon        = 1e-6f;
// Hoechster Oeffnungswinkel eines Segments eines Round-Joins oder Round-Caps.
constexpr f32 kRoundJoinStep  = 0.2617993877991494f;  // 15 Grad

// Ein Punkt einer dicken Polylinie. Die beiden Kantenbahnen laufen entlang der
// +LineNormal- und der -LineNormal-Seite und bleiben auch an Wendepunkten
// stetig. Welche davon die Aussenseite ist, wird nur fuer die Join-Geometrie
// bestimmt; fuer den Dreiecksstreifen ist diese Zuordnung irrelevant.
struct StrokePoint {
    vec2 position{};
    vec2 plusIn{};       // +Seite des eingehenden Segments
    vec2 plusOut{};      // +Seite des ausgehenden Segments
    vec2 minusIn{};      // -Seite des eingehenden Segments
    vec2 minusOut{};     // -Seite des ausgehenden Segments
    bool splitOuter{false};
    bool outerIsPlus{false};
    bool roundCap{false};
};

vec2 LineDirection(const vec2 from, const vec2 to) {
    const vec2 delta = to - from;
    const f32  length = std::sqrt((delta.x * delta.x) + (delta.y * delta.y));
    if (length <= kEpsilon) return vec2(0.0f);
    return delta / length;
}

vec2 LineNormal(const vec2 direction) { return vec2(-direction.y, direction.x); }

f32 LineLength(const vec2 vector) {
    return std::sqrt((vector.x * vector.x) + (vector.y * vector.y));
}

// Wendewinkel zweier Segmentrichtungen: 0 = geradeaus, kPi = Kehre.
f32 LineTurnAngle(const vec2 directionIn, const vec2 directionOut) {
    const f32 dot = std::clamp((directionIn.x * directionOut.x) +
                                   (directionIn.y * directionOut.y),
                               -1.0f, 1.0f);
    return std::acos(dot);
}

// Segmente eines Kreisbogens: hochstens kRoundJoinStep pro Segment.
i32 RoundArcSegments(const f32 sweep) {
    return std::clamp(static_cast<i32>(std::ceil(std::abs(sweep) / kRoundJoinStep)), 1, 32);
}

// Stuetzstellen ohne aufeinanderfolgende Duplikate; bei closed auch ohne
// wiederholten Schlusspunkt.
std::vector<vec2> BuildPath(const std::span<const vec2> points, const bool closed) {
    std::vector<vec2> path;
    path.reserve(points.size());
    for (const vec2& point : points) {
        if (!path.empty() && LineLength(point - path.back()) <= kEpsilon) continue;
        path.push_back(point);
    }
    if (closed && path.size() > 1 && LineLength(path.front() - path.back()) <= kEpsilon) {
        path.pop_back();
    }
    return path;
}

void AppendTriangle(StrokeGeometry& out, const vec2 a, const vec2 la, const vec2 b,
                    const vec2 lb, const vec2 c, const vec2 lc) {
    const u32 base = static_cast<u32>(out.positions.size());

    out.positions.push_back(a);
    out.positions.push_back(b);
    out.positions.push_back(c);
    out.local.push_back(la);
    out.local.push_back(lb);
    out.local.push_back(lc);

    out.indices.push_back(base);
    out.indices.push_back(base + 1u);
    out.indices.push_back(base + 2u);
}

// Kreisbogen von der Seitennormalen fromNormal um sweep Radiant um arcCenter.
// Die Dreiecke blaettern vom fanCenter weg; das Vorzeichen von sweep kehrt ihre
// Orientierung um, damit sie zu den Segmentdreiecken passen. arcLocal gilt fuer
// alle Punkte auf dem Bogen (Aussenkante), fanLocal fuer den Faechermittelpunkt.
void AppendArc(StrokeGeometry& out, const vec2 fanCenter, const vec2 fanLocal,
               const vec2 arcCenter, const vec2 fromNormal, const f32 sweep,
               const f32 radius, const vec2 arcLocal) {
    const i32 steps = RoundArcSegments(sweep);
    const f32 fromAngle = std::atan2(fromNormal.y, fromNormal.x);

    const u32 fan = static_cast<u32>(out.positions.size());
    out.positions.push_back(fanCenter);
    out.local.push_back(fanLocal);

    u32 previous = static_cast<u32>(out.positions.size());
    out.positions.push_back(arcCenter + (fromNormal * radius));
    out.local.push_back(arcLocal);

    for (i32 step = 1; step <= steps; ++step) {
        const f32 angle = fromAngle + (sweep * (static_cast<f32>(step) / static_cast<f32>(steps)));
        const u32 current = static_cast<u32>(out.positions.size());
        out.positions.push_back(arcCenter + (vec2(std::cos(angle), std::sin(angle)) * radius));
        out.local.push_back(arcLocal);

        if (sweep >= 0.0f) {
            out.indices.push_back(fan);
            out.indices.push_back(previous);
            out.indices.push_back(current);
        } else {
            out.indices.push_back(fan);
            out.indices.push_back(current);
            out.indices.push_back(previous);
        }
        previous = current;
    }
}

// Ein zusammenhaengender Strich: Segmente als Dreiecksstreifen, dazu Joins an
// den inneren Punkten und Caps an den offenen Enden.
void AppendStrokeRun(const std::span<const vec2> points, const bool closed, const LineStyle& style,
                     StrokeGeometry& out) {
    const std::vector<vec2> path = BuildPath(points, closed);

    const std::size_t count = path.size();
    if (count < 2) return;

    const std::size_t segmentCount = closed ? count : count - 1;
    if (segmentCount == 0) return;

    const f32 half       = std::max(style.width, 1e-4f) * 0.5f;
    const f32 miterLimit = std::max(style.miterLimit, 1.0f);

    std::vector<StrokePoint> stroke(count);

    for (std::size_t i = 0; i < count; ++i) {
        StrokePoint& point = stroke[i];
        point.position = path[i];

        const bool hasIn  = closed || i > 0;
        const bool hasOut = closed || (i + 1) < count;
        const std::size_t previous = (i + count - 1) % count;
        const std::size_t next     = (i + 1) % count;

        if (hasIn && hasOut) {
            const vec2 directionIn  = LineDirection(path[previous], path[i]);
            const vec2 directionOut = LineDirection(path[i], path[next]);
            const vec2 normalIn     = LineNormal(directionIn);
            const vec2 normalOut    = LineNormal(directionOut);
            const f32  cross = (directionIn.x * directionOut.y) - (directionIn.y * directionOut.x);
            const f32  turn  = LineTurnAngle(directionIn, directionOut);

            if (turn <= kEpsilon) {
                point.plusIn = point.plusOut = path[i] + (normalIn * half);
                point.minusIn = point.minusOut = path[i] - (normalIn * half);
                continue;
            }

            // Aussenseite ist die Seite, auf die die Polylinie abbiegt.
            const f32 side = cross >= 0.0f ? 1.0f : -1.0f;
            vec2      bisector = normalIn + normalOut;
            const f32 bisectorLength = LineLength(bisector);

            if (bisectorLength <= kEpsilon) {
                // Kehre: die Normalen zeigen gegeneinander, ein Spitzwinkel
                // existiert nicht. Die Aussenseite bleibt geteilt, die
                // Innenseite faellt auf den Mittelpunkt zusammen.
                if (side >= 0.0f) {
                    point.plusIn  = path[i] + (normalIn * half);
                    point.plusOut = path[i] + (normalOut * half);
                    point.minusIn = point.minusOut = path[i];
                    point.outerIsPlus = true;
                } else {
                    point.minusIn  = path[i] - (normalIn * half);
                    point.minusOut = path[i] - (normalOut * half);
                    point.plusIn = point.plusOut = path[i];
                    point.outerIsPlus = false;
                }
                point.splitOuter = true;
                continue;
            }

            bisector = bisector / bisectorLength;
            const f32 cosHalf =
                std::max((bisector.x * normalIn.x) + (bisector.y * normalIn.y), 0.02f);
            const f32 miterDistance = half / cosHalf;
            const vec2 plusTrack    = path[i] + (bisector * miterDistance);
            const vec2 minusTrack   = path[i] - (bisector * miterDistance);

            if (style.join == LineJoin::Miter && miterDistance <= (miterLimit * half)) {
                point.plusIn = point.plusOut = plusTrack;
                point.minusIn = point.minusOut = minusTrack;
            } else {
                // Bevel/Round: die Aussenseite wird in zwei Punkte aufgeteilt.
                if (side >= 0.0f) {
                    point.plusIn  = path[i] + (normalIn * half);
                    point.plusOut = path[i] + (normalOut * half);
                    point.minusIn = point.minusOut = minusTrack;
                    point.outerIsPlus = true;
                } else {
                    point.minusIn  = path[i] - (normalIn * half);
                    point.minusOut = path[i] - (normalOut * half);
                    point.plusIn = point.plusOut = plusTrack;
                    point.outerIsPlus = false;
                }
                point.splitOuter = true;
            }
            continue;
        }

        // Offenes Ende: Cap.
        const vec2 direction = hasOut ? LineDirection(path[i], path[next])
                                      : LineDirection(path[previous], path[i]);
        const vec2 normal  = LineNormal(direction);
        const vec2 extend  = style.cap == LineCap::Square
                                 ? (hasOut ? direction * (-half) : direction * half)
                                 : vec2(0.0f);

        point.plusIn = point.plusOut = path[i] + (normal * half) + extend;
        point.minusIn = point.minusOut = path[i] - (normal * half) + extend;
        point.roundCap = style.cap == LineCap::Round;
    }

    // Segmente: ein Dreiecksstreifen, dessen gemeinsame Kanten die Joinkanten sind.
    // local.x traegt die Querkoordinate (Aussenkante +1, Innenkante -1); der
    // Fragment-Shader glaettet daraus die Laengskanten. Butt-/Square-Stirnkanten
    // bleiben MSAA ueberlassen, round Caps glaettet der Bogen selbst.
    for (std::size_t i = 0; i < segmentCount; ++i) {
        const StrokePoint& from = stroke[i];
        const StrokePoint& to   = stroke[(i + 1) % count];

        const u32 base = static_cast<u32>(out.positions.size());

        out.positions.push_back(from.plusOut);
        out.positions.push_back(from.minusOut);
        out.positions.push_back(to.minusIn);
        out.positions.push_back(to.plusIn);

        out.local.emplace_back(1.0f, 0.0f);
        out.local.emplace_back(-1.0f, 0.0f);
        out.local.emplace_back(-1.0f, 0.0f);
        out.local.emplace_back(1.0f, 0.0f);

        out.indices.push_back(base + 0u);
        out.indices.push_back(base + 1u);
        out.indices.push_back(base + 2u);

        out.indices.push_back(base + 0u);
        out.indices.push_back(base + 2u);
        out.indices.push_back(base + 3u);
    }

    // Joins: Bevel als Dreieck, Round als Kreisbogen zwischen den Aussenseiten.
    for (std::size_t i = 0; i < count; ++i) {
        if (!stroke[i].splitOuter) continue;
        if (!closed && (i == 0 || (i + 1) == count)) continue;

        const vec2 directionIn  = LineDirection(path[(i + count - 1) % count], path[i]);
        const vec2 directionOut = LineDirection(path[i], path[(i + 1) % count]);
        const f32  cross = (directionIn.x * directionOut.y) - (directionIn.y * directionOut.x);
        const f32  turn  = LineTurnAngle(directionIn, directionOut);
        if (turn <= kEpsilon) continue;

        const f32 side = cross >= 0.0f ? 1.0f : -1.0f;

        const bool plusOuter = stroke[i].outerIsPlus;
        const vec2 outerIn   = plusOuter ? stroke[i].plusIn : stroke[i].minusIn;
        const vec2 outerOut  = plusOuter ? stroke[i].plusOut : stroke[i].minusOut;
        const vec2 inner     = plusOuter ? stroke[i].minusIn : stroke[i].plusIn;
        const vec2 outerLocal(plusOuter ? 1.0f : -1.0f, 0.0f);
        const vec2 innerLocal(-outerLocal.x, 0.0f);

        if (style.join == LineJoin::Round) {
            const vec2 outerNormal = (outerIn - path[i]) / half;
            AppendArc(out, inner, innerLocal, path[i], outerNormal, side * turn, half,
                      outerLocal);
        } else if (side >= 0.0f) {
            AppendTriangle(out, outerIn, outerLocal, outerOut, outerLocal, inner, innerLocal);
        } else {
            AppendTriangle(out, outerIn, outerLocal, inner, innerLocal, outerOut, outerLocal);
        }
    }

    // Caps: Halbkreis um den Endpunkt, von der Aussenseite durch die Rueckseite
    // zur Innenseite. Der Faechermittelpunkt liegt auf der Mittellinie (local 0),
    // der Bogen auf der Aussenkante (local 1).
    if (!closed) {
        if (stroke.front().roundCap) {
            AppendArc(out, path[0], vec2(0.0f, 0.0f), path[0],
                      LineNormal(LineDirection(path[0], path[1])), kPi, half,
                      vec2(1.0f, 0.0f));
        }
        if (stroke.back().roundCap) {
            AppendArc(out, path[count - 1], vec2(0.0f, 0.0f), path[count - 1],
                      LineNormal(LineDirection(path[count - 2], path[count - 1])) * -1.0f, kPi,
                      half, vec2(1.0f, 0.0f));
        }
    }
}

// Strichmuster: die Polylinie wird nach Bogenlaenge in Striche und Lücken
// geschnitten. Ein Strich, der ueber den Nahtpunkt einer geschlossenen Polylinie
// laeuft, wird mit dem ersten Strich zusammengefuigt.
void AppendDashedStroke(const std::span<const vec2> points, const bool closed,
                        const LineStyle& style, StrokeGeometry& out) {
    const f32 dash = std::max(style.dashLength, 1e-4f);
    const f32 gap  = style.gapLength;
    if (gap <= kEpsilon) {
        AppendStrokeRun(points, closed, style, out);
        return;
    }

    const std::vector<vec2> path = BuildPath(points, closed);
    if (path.size() < 2) return;

    std::vector<std::vector<vec2>> runs;
    std::vector<vec2> run;
    run.push_back(path[0]);

    f32 remaining = dash;
    bool drawing  = true;

    const std::size_t segmentCount = closed ? path.size() : path.size() - 1;
    for (std::size_t i = 0; i < segmentCount; ++i) {
        const vec2 from   = path[i];
        const vec2 to     = path[(i + 1) % path.size()];
        const f32  length = LineLength(to - from);
        if (length <= kEpsilon) continue;

        const vec2 direction = LineDirection(from, to);
        f32        travelled = 0.0f;

        while (travelled < (length - kEpsilon)) {
            const f32 available = length - travelled;
            if (remaining <= (available + kEpsilon)) {
                const vec2 cut = from + (direction * (travelled + remaining));
                if (drawing) {
                    run.push_back(cut);
                    if (run.size() >= 2) runs.push_back(run);
                    run.clear();
                    run.push_back(cut);
                }
                travelled += remaining;
                remaining = drawing ? gap : dash;
                drawing   = !drawing;
            } else {
                if (drawing) run.push_back(to);
                remaining -= available;
                travelled  = length;
            }
        }
    }

    if (drawing && run.size() >= 2) runs.push_back(std::move(run));

    if (closed && runs.size() > 1) {
        const std::vector<vec2>& tail = runs.back();
        std::vector<vec2>&       head = runs.front();
        if (tail.back() == head.front()) {
            std::vector<vec2> merged = tail;
            merged.insert(merged.end(), head.begin() + 1, head.end());
            head = std::move(merged);
            runs.pop_back();
        }
    }

    for (const std::vector<vec2>& strokeRun : runs) {
        AppendStrokeRun(std::span<const vec2>(strokeRun), false, style, out);
    }
}

}  // namespace

bool IsThinStroke(const LineStyle& style) noexcept {
    const f32 width = style.width > 0.0f ? style.width : 1.0f;
    return width <= 1.0f;
}

LineStyle WithWidth(const LineStyle& style, const f32 width) {
    LineStyle copy = style;
    copy.width     = width;
    return copy;
}

void TessellateStroke(const std::span<const vec2> points, const bool closed,
                      const LineStyle& style, StrokeGeometry& out) {
    if (style.dashed) AppendDashedStroke(points, closed, style, out);
    else AppendStrokeRun(points, closed, style, out);
}

}  // namespace sgl::detail
