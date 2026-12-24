#pragma once
// Planar rigid bodies for the contact solver. X and Z span the floor; height is tracked separately.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace physics {
    inline constexpr double pi = std::numbers::pi;

    // Wraps an angle to [-pi, pi].
    [[nodiscard]] inline double wrap(double a) { return std::remainder(a, 2 * pi); }

    struct Vec2 {
        double x{}, z{};

        [[nodiscard]] constexpr Vec2 operator+(Vec2 b) const { return {x + b.x, z + b.z}; }
        [[nodiscard]] constexpr Vec2 operator-(Vec2 b) const { return {x - b.x, z - b.z}; }
        [[nodiscard]] constexpr Vec2 operator-() const { return {-x, -z}; }
        [[nodiscard]] constexpr Vec2 operator*(double s) const { return {x * s, z * s}; }
        [[nodiscard]] constexpr Vec2 operator/(double s) const { return {x / s, z / s}; }

        constexpr Vec2 &operator+=(Vec2 b) {
            x += b.x;
            z += b.z;
            return *this;
        }

        constexpr Vec2 &operator-=(Vec2 b) {
            x -= b.x;
            z -= b.z;
            return *this;
        }

        constexpr Vec2 &operator*=(double s) {
            x *= s;
            z *= s;
            return *this;
        }

        [[nodiscard]] constexpr double length2() const {
            return x * x + z * z;
        }

        [[nodiscard]] double length() const {
            return std::sqrt(length2());
        }

        [[nodiscard]] Vec2 unit() const {
            return *this / std::max(1e-12, length());
        }
    };

    [[nodiscard]] constexpr double dot(Vec2 a, Vec2 b) {
        return a.x * b.x + a.z * b.z;
    }

    [[nodiscard]] constexpr double cross(Vec2 a, Vec2 b) {
        return a.x * b.z - a.z * b.x;
    }

    [[nodiscard]] constexpr Vec2 perpendicular(Vec2 a) {
        return {-a.z, a.x};
    }

    [[nodiscard]] inline Vec2 rotate(Vec2 a, double r) {
        const double c = std::cos(r), s = std::sin(r);
        return {
            .x = a.x * c - a.z * s,
            .z = a.x * s + a.z * c
        };
    }

    // A box (halfW x halfH) or a circle (radius). Zero inverse mass makes the body static.
    struct Body {
        Vec2 p{}, v{};
        double angle{}, w{}, invMass{}, invI{}, halfW{.9}, halfH{2.1}, radius{.32};
        double friction{.45}, restitution{.15}, height{}, verticalExtent{1.6};
        bool circle{}, sleeping{};
        double sleepTimer{};
        std::uint32_t id{}; // unique within a world; keys the warm-start cache

        [[nodiscard]] constexpr bool isStatic() const { return invMass == 0; }

        constexpr void wake() {
            sleeping = false;
            sleepTimer = 0;
        }

        [[nodiscard]] constexpr Vec2 velocityAt(Vec2 point) const {
            return v + perpendicular(point - p) * w;
        }

        constexpr void applyImpulse(Vec2 impulse, Vec2 offset = {}) {
            wake();
            v += impulse * invMass;
            w += cross(offset, impulse) * invI;
        }

        // Also sets the moment of inertia of a uniform box; zero or less makes the body static.
        constexpr void setMass(double kilograms) {
            invMass = kilograms > 0 ? 1 / kilograms : 0;
            invI = kilograms > 0 ? 3 / (kilograms * (halfW * halfW + halfH * halfH)) : 0;
        }
    };
}
