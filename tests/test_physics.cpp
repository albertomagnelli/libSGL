#include <catch_amalgamated.hpp>

#include <span>
#include <vector>

#include <sgl/Physics2d.hpp>
#include <sgl/Physics3d.hpp>

using namespace sgl;

TEST_CASE("Physics2d: AABB- und Kreis-Abfragen", "[physics2d]") {
    const Aabb2d box = Aabb2d::FromCenter(vec2(0.0f, 0.0f), vec2(1.0f, 2.0f));
    REQUIRE(box.isValid());
    REQUIRE(box.size().x == Catch::Approx(2.0f));
    REQUIRE(box.size().y == Catch::Approx(4.0f));

    REQUIRE(Contains(box, vec2(0.0f, 0.0f)));
    REQUIRE(Contains(box, vec2(1.0f, 2.0f)));
    REQUIRE_FALSE(Contains(box, vec2(1.01f, 0.0f)));

    REQUIRE(Overlaps(box, Aabb2d::FromCenter(vec2(1.5f, 0.0f), vec2(1.0f, 1.0f))));
    REQUIRE_FALSE(Overlaps(box, Aabb2d::FromCenter(vec2(3.0f, 0.0f), vec2(1.0f, 1.0f))));

    const Circle2d circle{vec2(2.0f, 0.0f), 1.0f};
    REQUIRE(Overlaps(box, circle));
    REQUIRE(Overlaps(circle, box));
    REQUIRE(Contains(circle, vec2(2.0f, 0.0f)));
    REQUIRE(Overlaps(circle, Circle2d{vec2(3.5f, 0.0f), 1.0f}));
    REQUIRE_FALSE(Overlaps(circle, Circle2d{vec2(4.1f, 0.0f), 1.0f}));
}

TEST_CASE("Physics2d: Raycasts", "[physics2d]") {
    const Aabb2d box = Aabb2d::FromCenter(vec2(0.0f, 0.0f), vec2(1.0f, 1.0f));
    const auto boxHit = Raycast(Ray2d{vec2(-3.0f, 0.0f), vec2(1.0f, 0.0f)}, box);
    REQUIRE(boxHit.has_value());
    REQUIRE(boxHit->distance == Catch::Approx(2.0f));
    REQUIRE(boxHit->point.x == Catch::Approx(-1.0f));
    REQUIRE(boxHit->normal.x == Catch::Approx(-1.0f));

    const Circle2d circle{vec2(0.0f, 0.0f), 1.0f};
    const auto circleHit = Raycast(Ray2d{vec2(-2.0f, 0.0f), vec2(1.0f, 0.0f)}, circle);
    REQUIRE(circleHit.has_value());
    REQUIRE(circleHit->distance == Catch::Approx(1.0f));
    REQUIRE(circleHit->normal.x == Catch::Approx(-1.0f));

    REQUIRE_FALSE(Raycast(Ray2d{vec2(-2.0f, 3.0f), vec2(1.0f, 0.0f)}, circle).has_value());
}

TEST_CASE("Physics2d: SweptAabb und MoveAndSlide", "[physics2d]") {
    const Aabb2d moving = Aabb2d::FromCenter(vec2(0.0f, 0.0f), vec2(0.5f, 0.5f));
    const Aabb2d wall = Aabb2d::FromCenter(vec2(5.0f, 0.0f), vec2(0.5f, 0.5f));

    f32 time = 0.0f;
    vec2 normal{0.0f};
    REQUIRE(SweptAabb(moving, vec2(10.0f, 0.0f), wall, time, normal));
    REQUIRE(time == Catch::Approx(0.4f).margin(0.001f));
    REQUIRE(normal.x == Catch::Approx(-1.0f));

    Aabb2d player = moving;
    Motion2d motion;
    motion.velocity = vec2(10.0f, 0.0f);
    const std::vector<Aabb2d> colliders{wall};
    const MoveResult2d result = MoveAndSlide(player, motion, 1.0f, colliders);
    REQUIRE(result.collisions == 1);
    REQUIRE(player.center().x == Catch::Approx(4.0f).margin(0.01f));
    REQUIRE(motion.velocity.x == Catch::Approx(0.0f).margin(0.001f));
}

TEST_CASE("Physics2d: Schwerkraft landet auf dem Boden", "[physics2d]") {
    Aabb2d player = Aabb2d::FromCenter(vec2(0.0f, 0.0f), vec2(0.5f, 0.5f));
    const Aabb2d ground = Aabb2d::FromCenter(vec2(0.0f, 5.0f), vec2(5.0f, 0.5f));
    const std::vector<Aabb2d> colliders{ground};

    Motion2d motion;
    ApplyGravity(motion, vec2(0.0f, 10.0f), 1.0f);
    REQUIRE(motion.velocity.y == Catch::Approx(10.0f));
    const MoveResult2d result = MoveAndSlide(player, motion, 1.0f, colliders);

    REQUIRE(result.grounded);
    REQUIRE(player.center().y == Catch::Approx(4.0f).margin(0.01f));
    REQUIRE(motion.velocity.y == Catch::Approx(0.0f).margin(0.001f));
}

TEST_CASE("Physics2d: Bewegung auf dem Boden bleibt moeglich", "[physics2d]") {
    Aabb2d player = Aabb2d::FromCenter(vec2(0.0f, 4.0f), vec2(0.5f, 0.5f));
    const Aabb2d ground = Aabb2d::FromCenter(vec2(0.0f, 5.0f), vec2(5.0f, 0.5f));
    const std::vector<Aabb2d> colliders{ground};

    Motion2d motion;
    motion.velocity = vec2(10.0f, 10.0f);
    const MoveResult2d result = MoveAndSlide(player, motion, 0.1f, colliders);

    REQUIRE(result.grounded);
    REQUIRE(player.center().x == Catch::Approx(1.0f).margin(0.01f));
    REQUIRE(player.center().y == Catch::Approx(4.0f).margin(0.01f));
    REQUIRE(motion.velocity.x == Catch::Approx(10.0f).margin(0.001f));
}

TEST_CASE("Physics3d: AABB-, Sphere- und Capsule-Abfragen", "[physics3d]") {
    const Aabb3d box = Aabb3d::FromCenter(vec3(0.0f), vec3(1.0f));
    REQUIRE(box.isValid());
    REQUIRE(Contains(box, vec3(0.0f)));
    REQUIRE_FALSE(Contains(box, vec3(2.0f, 0.0f, 0.0f)));

    REQUIRE(Overlaps(box, Aabb3d::FromCenter(vec3(1.5f, 0.0f, 0.0f), vec3(1.0f))));
    REQUIRE_FALSE(Overlaps(box, Aabb3d::FromCenter(vec3(3.0f, 0.0f, 0.0f), vec3(1.0f))));

    const Sphere3d sphere{vec3(2.0f, 0.0f, 0.0f), 1.0f};
    REQUIRE(Overlaps(box, sphere));
    REQUIRE(Overlaps(sphere, box));

    const Capsule3d capsule{vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), 0.5f};
    REQUIRE(Contains(capsule, vec3(0.0f, 0.0f, 0.4f)));
    REQUIRE(Overlaps(capsule, Sphere3d{vec3(0.8f, 0.0f, 0.0f), 0.4f}));
    REQUIRE(Overlaps(capsule, Capsule3d{vec3(0.9f, -1.0f, 0.0f), vec3(0.9f, 1.0f, 0.0f), 0.5f}));
    REQUIRE_FALSE(Overlaps(capsule, Sphere3d{vec3(2.0f, 0.0f, 0.0f), 0.4f}));
}

TEST_CASE("Physics3d: Raycasts", "[physics3d]") {
    const Aabb3d box = Aabb3d::FromCenter(vec3(0.0f), vec3(1.0f));
    const auto boxHit = Raycast(Ray3d{vec3(-3.0f, 0.0f, 0.0f), vec3(1.0f, 0.0f, 0.0f)}, box);
    REQUIRE(boxHit.has_value());
    REQUIRE(boxHit->distance == Catch::Approx(2.0f));
    REQUIRE(boxHit->normal.x == Catch::Approx(-1.0f));

    const auto sphereHit =
        Raycast(Ray3d{vec3(-2.0f, 0.0f, 0.0f), vec3(1.0f, 0.0f, 0.0f)}, Sphere3d{vec3(0.0f), 1.0f});
    REQUIRE(sphereHit.has_value());
    REQUIRE(sphereHit->distance == Catch::Approx(1.0f));

    const auto planeHit = Raycast(Ray3d{vec3(0.0f, 3.0f, 0.0f), vec3(0.0f, -1.0f, 0.0f)},
                                  Plane3d{vec3(0.0f, 1.0f, 0.0f), 0.0f});
    REQUIRE(planeHit.has_value());
    REQUIRE(planeHit->distance == Catch::Approx(3.0f));
    REQUIRE(planeHit->normal.y == Catch::Approx(1.0f));

    const Capsule3d capsule{vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f), 0.5f};
    const auto capsuleHit =
        Raycast(Ray3d{vec3(-2.0f, 0.0f, 0.0f), vec3(1.0f, 0.0f, 0.0f)}, capsule);
    REQUIRE(capsuleHit.has_value());
    REQUIRE(capsuleHit->distance == Catch::Approx(1.5f));
    REQUIRE(capsuleHit->normal.x == Catch::Approx(-1.0f));
}

TEST_CASE("Physics3d: SweptAabb und MoveAndSlide nach unten", "[physics3d]") {
    const Aabb3d moving = Aabb3d::FromCenter(vec3(0.0f), vec3(0.5f));
    const Aabb3d wall = Aabb3d::FromCenter(vec3(5.0f, 0.0f, 0.0f), vec3(0.5f));

    f32 time = 0.0f;
    vec3 normal{0.0f};
    REQUIRE(SweptAabb(moving, vec3(10.0f, 0.0f, 0.0f), wall, time, normal));
    REQUIRE(time == Catch::Approx(0.4f).margin(0.001f));
    REQUIRE(normal.x == Catch::Approx(-1.0f));

    Aabb3d player = Aabb3d::FromCenter(vec3(0.0f, 3.0f, 0.0f), vec3(0.5f));
    const Aabb3d ground = Aabb3d::FromCenter(vec3(0.0f), vec3(5.0f, 0.5f, 5.0f));
    const std::vector<Aabb3d> colliders{ground};

    Motion3d motion;
    ApplyGravity(motion, vec3(0.0f, -10.0f, 0.0f), 1.0f);
    const MoveResult3d result = MoveAndSlide(player, motion, 1.0f, colliders);

    REQUIRE(result.grounded);
    REQUIRE(player.center().y == Catch::Approx(1.0f).margin(0.01f));
    REQUIRE(motion.velocity.y == Catch::Approx(0.0f).margin(0.001f));
}

TEST_CASE("Physics3d: Bewegung auf dem Boden bleibt moeglich", "[physics3d]") {
    Aabb3d player = Aabb3d::FromCenter(vec3(0.0f, 1.0f, 0.0f), vec3(0.5f));
    const Aabb3d ground = Aabb3d::FromCenter(vec3(0.0f), vec3(5.0f, 0.5f, 5.0f));
    const std::vector<Aabb3d> colliders{ground};

    Motion3d motion;
    motion.velocity = vec3(10.0f, -10.0f, 0.0f);
    const MoveResult3d result = MoveAndSlide(player, motion, 0.1f, colliders);

    REQUIRE(result.grounded);
    REQUIRE(player.center().x == Catch::Approx(1.0f).margin(0.01f));
    REQUIRE(player.center().y == Catch::Approx(1.0f).margin(0.01f));
    REQUIRE(motion.velocity.x == Catch::Approx(10.0f).margin(0.001f));
}
