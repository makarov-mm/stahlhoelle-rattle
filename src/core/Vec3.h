#pragma once
// Minimal vector maths: just enough for the camera and the scene (no GLM).

#include <cmath>

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    friend constexpr bool operator==(Vec3, Vec3) = default;
};

[[nodiscard]] constexpr Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {
        .x = a.x + b.x,
        .y = a.y + b.y, 
        .z = a.z + b.z
    };
}

[[nodiscard]] constexpr Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {
        .x = a.x - b.x, 
        .y = a.y - b.y, 
        .z = a.z - b.z
    };
}

[[nodiscard]] constexpr Vec3 operator-(const Vec3& a) {
    return {
        .x = -a.x,
        .y = -a.y,
        .z = -a.z
    };
}

[[nodiscard]] constexpr Vec3 operator*(const Vec3& a, const float s) {
    return {
        .x = a.x * s, 
        .y = a.y * s, 
        .z = a.z * s
    };
}

[[nodiscard]] constexpr float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

[[nodiscard]] constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {
        .x = a.y * b.z - a.z * b.y, 
        .y = a.z * b.x - a.x * b.z,
        .z = a.x * b.y - a.y * b.x
    };
}

[[nodiscard]] inline float length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

// A zero vector stays zero.
[[nodiscard]] inline Vec3 normalize(const Vec3& v) {
    const float len = length(v);
    return len > 0.0f ? v * (1.0f / len) : v;
}
