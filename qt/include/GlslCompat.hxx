#pragma once

#ifndef GLSLCOMPAT_HXX
#define GLSLCOMPAT_HXX

#include <QVector3D>
#include <QVector4D>
#include <cmath>
#include <algorithm>

namespace glslcompat
{
    using vec3 = QVector3D;
    using vec4 = QVector4D;

    // Component-wise vector multiplication/division (matches GLSL vec3 * vec3 and vec3 / vec3)
    // Note: QVector3D already defines operator* and operator/ for component-wise vec3 math in Qt 6!

    inline float length (const vec3& v) noexcept
    {
        // Matches SPIR-V OpExtInst Length (dot + sqrt) without QVector3D::length() qHypot branching
        return std::sqrt (QVector3D::dotProduct (v, v));
    }


    inline vec3 normalize (const vec3& v) noexcept
    {
        float lenSq = QVector3D::dotProduct (v, v);
        return (lenSq > 0.0f) ? (v * (1.0f / std::sqrt (lenSq))) : vec3 (0.0f, 0.0f, 0.0f);
    }


    inline float dot (const vec3& a, const vec3& b) noexcept
    {
        return QVector3D::dotProduct (a, b);
    }


    inline vec3 cross (const vec3& a, const vec3& b) noexcept
    {
        return QVector3D::crossProduct (a, b);
    }


    inline vec3 mix (const vec3& x, const vec3& y, float a) noexcept
    {
        return x * (1.0f - a) + y * a;
    }


    inline float clamp (float x, float minVal, float maxVal) noexcept
    {
        return std::min (std::max (x, minVal), maxVal);
    }


    inline float max (float a, float b) noexcept
    {
        return std::max (a, b);
    }


    inline float min (float a, float b) noexcept
    {
        return std::min (a, b);
    }


    inline vec3 max (const vec3& a, const vec3& b) noexcept
    {
        return vec3 (std::max (a.x(), b.x()), std::max (a.y(), b.y()), std::max (a.z(), b.z()));
    }


    inline vec3 min (const vec3& a, const vec3& b) noexcept
    {
        return vec3 (std::min (a.x(), b.x()), std::min (a.y(), b.y()), std::min (a.z(), b.z()));
    }


    inline float step (float edge, float x) noexcept
    {
        return (x < edge) ? 0.0f : 1.0f;
    }


    inline float smoothstep (float edge0, float edge1, float x) noexcept
    {
        float t = clamp ((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }


    // Mimics reading: vec3 p = v4.xyz;
    inline vec3 xyz (const vec4& v) noexcept
    {
        return v.toVector3D(); // Built into QVector4D!
    }


    // Mimics writing: v4.xyz = p; (preserves v4.w untouched)
    inline void setXYZ (vec4& target, const vec3& v) noexcept
    {
        target.setX (v.x());
        target.setY (v.y());
        target.setZ (v.z());
    }


    // Mimics constructing: vec4 (v3, w)
    inline vec4 make_vec4 (const vec3& v, float w) noexcept
    {
        return vec4 (v, w); // Built into QVector4D!
    }


    // Planar swizzles (e.g., for ground range or horizontal velocity)
    inline QVector2D xy (const vec3& v) noexcept
    {
        return QVector2D (v.x(), v.y()); 
    }


    inline QVector2D xz (const vec3& v) noexcept
    {
        return QVector2D (v.x(), v.z());
    }


    // Component-wise GLSL functions missing from QVector3D
    inline vec3 abs (const vec3& v) noexcept 
    {
        return vec3 (std::abs(v.x()), std::abs(v.y()), std::abs(v.z()));
    }


    inline float sign (float x) noexcept
    {
        return (x > 0.0f) ? 1.0f : ((x < 0.0f) ? -1.0f : 0.0f);
    }


    inline vec3 sign (const vec3& v) noexcept
    {
        return vec3 (sign (v.x()), sign (v.y()), sign (v.z()));
    }


    // GLSL mod(x, y) is x - y * floor(x / y) (differs from C++ fmod for negative numbers!)
    inline float mod (float x, float y) noexcept
    {
        return x - y * std::floor (x / y);
    }


    inline vec3 mod (const vec3& x, float y) noexcept
    {
        return vec3 (mod (x.x(), y), mod (x.y(), y), mod (x.z(), y));
    }


    // Scalar inversesqrt(float)
    inline float inversesqrt (float x) noexcept
    {
        return 1.0f / std::sqrt (x);
    }


    // Component-wise inversesqrt(vec3)
    inline vec3 inversesqrt (const vec3& v) noexcept
    {
        return vec3 (1.0f / std::sqrt (v.x()),
                     1.0f / std::sqrt (v.y()),
                     1.0f / std::sqrt (v.z())
                    );
    }


    // Component-wise inversesqrt(vec4)
    inline vec4 inversesqrt (const vec4& v) noexcept
    {
        return vec4 (1.0f / std::sqrt (v.x()),
                     1.0f / std::sqrt (v.y()),
                     1.0f / std::sqrt (v.z()),
                     1.0f / std::sqrt (v.w())
                    );
    }


    inline float exp (float x) noexcept
    {
        return std::exp (x);
    }


    inline vec3 exp (const vec3& v) noexcept
    {
        return vec3 (std::exp (v.x()), std::exp (v.y()), std::exp (v.z()));
    }


    inline glslcompat::vec3 safeNormalize (vec3 v)
    {
        float lenSq = glslcompat::dot (v, v);
        return (lenSq > 1e-24f) ? (v * glslcompat::inversesqrt (lenSq)) : vec3 (0.0f, 0.0f, 0.0f);
    }
} // namespace glslcompat

#endif // GLSLCOMPAT_HXX
