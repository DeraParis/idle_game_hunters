#pragma once
#include <array>
#include <cmath>
#include <vector>

#include "backend/Forest.hpp"
#include "frontend/Gl.hpp"

// Small tools shared by everything that draws in 3D.

struct Vertex {
    Vec3 position, normal;
};

struct Instance {
    Vec3 position, scale;
    float yaw;
    Vec3 color;
};

// The volume seen through a projection matrix, perspective or orthographic.
class Frustum {
public:
    explicit Frustum(const Mat4& m) {
        for (int i = 0; i < 6; ++i) {
            const int row = i / 2;
            const float sign = i % 2 ? -1.0f : 1.0f;
            const auto k = [&](int c) { return m.m[size_t(c * 4 + 3)] + sign * m.m[size_t(c * 4 + row)]; };
            const Vec3 n{k(0), k(1), k(2)};
            const float inv = 1 / length(n);
            planes_[size_t(i)] = {n * inv, k(3) * inv};
        }
    }
    bool seesSphere(Vec3 center, float radius) const {
        for (const Plane& p : planes_)
            if (dot(p.normal, center) + p.offset < -radius) return false;
        return true;
    }
    bool seesBox(Vec3 low, Vec3 high) const {
        for (const Plane& p : planes_) {
            const Vec3 corner{p.normal.x > 0 ? high.x : low.x, p.normal.y > 0 ? high.y : low.y,
                              p.normal.z > 0 ? high.z : low.z};
            if (dot(p.normal, corner) + p.offset < 0) return false;
        }
        return true;
    }

private:
    struct Plane { Vec3 normal; float offset; };
    std::array<Plane, 6> planes_;
};

using Triangles = std::vector<Vertex>;

inline void addFlat(Triangles& out, Vec3 a, Vec3 b, Vec3 c) {  // counter-clockwise from outside
    const Vec3 n = normalize(cross(b - a, c - a));
    out.insert(out.end(), {{a, n}, {b, n}, {c, n}});
}

// Sphere of radius 1, dented like foliage or smooth.
inline Triangles ball(int subdivisions, bool foliage) {
    std::vector<std::array<Vec3, 3>> faces;
    for (const float sx : {-1.0f, 1.0f})
        for (const float sy : {-1.0f, 1.0f})
            for (const float sz : {-1.0f, 1.0f}) {
                std::array<Vec3, 3> f{Vec3{sx, 0, 0}, Vec3{0, sy, 0}, Vec3{0, 0, sz}};
                if (sx * sy * sz < 0) std::swap(f[1], f[2]);
                faces.push_back(f);
            }
    for (int s = 0; s < subdivisions; ++s) {
        std::vector<std::array<Vec3, 3>> finer;
        for (const auto& [a, b, c] : faces) {
            const Vec3 ab = normalize(a + b), bc = normalize(b + c), ca = normalize(c + a);
            finer.insert(finer.end(), {{a, ab, ca}, {ab, b, bc}, {ca, bc, c}, {ab, bc, ca}});
        }
        faces = std::move(finer);
    }
    const auto dent = [&](Vec3 v) { return foliage ? v * blobSurface(v) : v; };
    Triangles out;
    for (const auto& [a, b, c] : faces) addFlat(out, dent(a), dent(b), dent(c));
    if (!foliage)
        for (Vertex& v : out) v.normal = normalize(v.position);
    return out;
}

inline Vec3 linear(Vec3 c) { return {std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)}; }  // from sRGB

inline GLuint createBuffer(GLenum target, const void* data, size_t bytes) {
    GLuint buffer;
    gl::GenBuffers(1, &buffer);
    gl::BindBuffer(target, buffer);
    gl::BufferData(target, GLsizeiptr(bytes), data, GL_STATIC_DRAW);
    return buffer;
}

inline GLuint createVertexArray() {
    GLuint array;
    gl::GenVertexArrays(1, &array);
    gl::BindVertexArray(array);
    return array;
}

inline void attribute(GLuint location, int components, size_t stride, size_t offset, GLuint divisor = 0) {
    gl::EnableVertexAttribArray(location);
    gl::VertexAttribPointer(location, components, GL_FLOAT, GL_FALSE, GLsizei(stride),
                            reinterpret_cast<const void*>(offset));
    gl::VertexAttribDivisor(location, divisor);
}

inline void set(GLuint program, const char* name, float v) { gl::Uniform1f(gl::GetUniformLocation(program, name), v); }
inline void set(GLuint program, const char* name, int v) { gl::Uniform1i(gl::GetUniformLocation(program, name), v); }
inline void set(GLuint program, const char* name, Vec3 v) {
    gl::Uniform3f(gl::GetUniformLocation(program, name), v.x, v.y, v.z);
}
inline void set(GLuint program, const char* name, const Mat4& v) {
    gl::UniformMatrix4fv(gl::GetUniformLocation(program, name), 1, GL_FALSE, v.m.data());
}

template <class T>
void drawInstances(GLuint vertexArray, GLuint buffer, GLsizei vertexCount, const std::vector<T>& instances) {
    if (instances.empty()) return;
    gl::BindBuffer(GL_ARRAY_BUFFER, buffer);
    gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(instances.size() * sizeof(T)), instances.data(), GL_STREAM_DRAW);
    gl::BindVertexArray(vertexArray);
    gl::DrawArraysInstanced(GL_TRIANGLES, 0, vertexCount, GLsizei(instances.size()));
}
