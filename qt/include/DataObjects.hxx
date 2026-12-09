#pragma once

#ifndef DATAOBJECTS_HXX
#define DATAOBJECTS_HXX

#include <QOpenGLVertexArrayObject>
#include <QOpenGLFunctions_4_3_Core>
#include <QOpenGLBuffer>
#include <QVector3D>
#include <QVector4D>

namespace DataObjects
{
    // Object types
    constexpr float TYPE_DEAD_SLOT        = 0.0f;  // Empty buffer array slot, skip processing
    constexpr float TYPE_SGP4_SATELLITE   = 1.0f;  // Managed by CPU worker threads via SGP4
    constexpr float TYPE_KINETIC_DEBRIS   = 2.0f;  // Managed by GPU Compute Shader (Falling physics)
    constexpr float TYPE_TACTICAL_MISSILE = 3.0f;  // Managed by high-priority CPU/GPU path prediction
    constexpr float TYPE_INCOMING_THREAT  = 4.0f;  // Ballistic trajectory math

    // Unified State Identifiers mapped straight to metadata.z
    constexpr float STATE_LAUNCH_THRUST = 10.0f; // Accelerating along arc
    constexpr float STATE_BUS           = 12.0f; // Bus guidance
    constexpr float STATE_BALLISTIC     = 20.0f; // Pure un-thrusted gravitational re-entry
    constexpr float STATE_TERMINATED    = 30.0f; // Impact achieved / Dead slot

    // Stage state change IDs
    constexpr float MSL_STAGE_CHANGE    = 50.0f;
    constexpr float MSL_STAGE_CONTINUE  = 40.0f;
    constexpr float MSL_STAGE_LAUNCH    = 5.0f;
    constexpr float MSL_STAGE_1         = 4.0f;
    constexpr float MSL_STAGE_2         = 3.0f;
    constexpr float MSL_STAGE_3         = 2.0f;
    constexpr float MSL_STAGE_BUS       = 1.0f;
    constexpr float MSL_STAGE_BUS2      = 0.0f;

    constexpr float MSL_STAGE_END       = 6.0f;

    struct alignas (16) GpuEntityData
    {
        QVector4D position;  // xyz = Position | w = Scaling factor
        QVector4D velocity;  // xyz = cartesian velocity k/s | w = speed cache
        QVector4D metadata;  // x = lifespan (debris), initial boost time | y = Thrust N | z = State ID | w = TYPE_ID
        QVector4D tactical;  // x = remaining boost time | y = max speed m/s | z = initial mass | w = new mass
        QVector4D guidance1; // xyz = aim/target pos | w = stage
        QVector4D guidance2; // x = warhead mass | y = tank mass | z = flow rate | # MIRVs
        QVector4D guidance3; // x = stage steer : y = Bus axial thrust (N) | z = Bus att thrust | w = Stage flag
        QVector4D guidance4; // x = current loft | y - w reserved
        QVector4D metadata2; // x = Missile type | y = Range ref | z = new state | w = last update time
        QVector4D debug1;
        QVector4D debug2;
        QVector4D debug3;
        QVector4D debug4;
        QVector4D debug5;
    };

    struct alignas (16) atmosphereParams
    {
        float glRho;            // Base density (kg/m^3_
        float glHeight;         // base height (km)
        float glScaleHeight;    // Scale height (km)
    };

    struct StageParams
    {
        float thrust_N;
        float burn_s;
        float tank_kg;
        float flow_kgs;
    };

    struct RangeRow
    {          // one interpolated loft/steer line
        float range_km;
        float loft[3];
        float steer[3];
        float burnScale;
    };

    enum class ICBM_Type : int
    {
        LGM_30G = 1000,
        ICBM_END = 1999
    };

    enum class GBI_TYPE : int
    {
        THAAD = 2000,
        PAC_3 = 2001,
        PAC_2 = 2002,
        GBI_END = 2999
    };

    struct MissileType
    {
        int type;
        QString name;
        float maxRange_km;
        float maxAlt_km;
        float maxSpd_kms;
        float payload_kg;
        float axialThrust_n;
        float attitudeThrust_n;
        float busBoost_s;
        float initalMass_kg;
        float mirvs;
        std::array<StageParams, 6> stages;   // or vector if stage count varies
        std::vector<RangeRow> rangeTable;    // sorted by range_km
    };

    class MissileCatalog
    {
            std::vector<MissileType> types;
            std::unordered_map<int, int> byType;

        public:
            static float lerp (float a, float b, float u)
            {
                return a + (b - a) * u;
            }


            RangeRow interpolate (const MissileType& t, float range_km) const
            {
                RangeRow out{};
                const auto& table = t.rangeTable;

                if (table.empty())
                {
                    // Safe fallback: mid loft, full burn
                    out.range_km  = range_km;
                    out.loft[0]   = 0.80f;
                    out.loft[1]   = 0.60f;
                    out.loft[2]   = 0.45f;
                    out.steer[0]  = 0.40f;
                    out.steer[1]  = 0.45f;
                    out.steer[2]  = 0.50f;
                    out.burnScale = 1.0f;
                    return out;
                }

                if (range_km <= table.front().range_km)
                {
                    return table.front();
                }

                if (range_km >= table.back().range_km)
                {
                    return table.back();
                }

                // First row with range >= range_km
                size_t hi = 1;

                for (; hi < table.size(); ++hi)
                {
                    if (table[hi].range_km >= range_km)
                    {
                        break;
                    }
                }

                const size_t lo = hi - 1;

                const float r0 = table[lo].range_km;
                const float r1 = table[hi].range_km;
                const float u  = (r1 > r0) ? (range_km - r0) / (r1 - r0) : 0.0f;

                out.range_km  = range_km;
                out.burnScale = lerp (table[lo].burnScale, table[hi].burnScale, u);

                for (int i = 0; i < 3; ++i)
                {
                    out.loft[i]  = lerp (table[lo].loft[i],  table[hi].loft[i],  u);
                    out.steer[i] = lerp (table[lo].steer[i], table[hi].steer[i], u);
                }

                return out;
            }


            size_t getNumMissiles()
            {
                return types.size();
            }


            void rebuildIndex()
            {
                byType.clear();
                byType.reserve (types.size());

                for (int i = 0; i < static_cast<int>(types.size()); ++i)
                {
                    const int id = types[static_cast<size_t>(i)].type;

                    if (byType.find (id) != byType.end())
                    {
                        // duplicate type id in CSV — last one wins or log a warning
                    }

                    byType[id] = i;
                }

                for (auto& t : types)
                {
                    std::sort (t.rangeTable.begin(), t.rangeTable.end(),
                                [](const RangeRow& a, const RangeRow& b)
                                {
                                    return a.range_km < b.range_km;
                                }
                              );
                }
            }


            MissileType* find (int type)
            {
                const auto it = byType.find (type);

                if (it == byType.end())
                {
                    return nullptr;
                }

                const int idx = it->second;

                if (idx < 0 || static_cast<size_t>(idx) >= types.size())
                {
                    return nullptr;
                }

                return &types[static_cast<size_t>(idx)];
            }


            void addMissileType (MissileType missile)
            {
                types.push_back (missile);
            }


            MissileType* getMissile (int index)
            {
                return &types[static_cast<size_t>(index)];
            }  
    };
} // namespace DataObjects

#endif // DATAOBJECTS_HXX
