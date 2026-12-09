#include "Physics.hxx" 

#include <iostream>
#include <cmath>
#include <algorithm>
#include <iomanip>  

namespace Globe
{  
    // Helper to get Earth's active rotation axis based on your tilt model
    QVector3D Physics::getEarthRotationAxis()
    {
        // If the tilt leans along the X-axis:
        return QVector3D (0.0f, qCos (qDegreesToRadians (Config::getInstance().DEFAULT_TILT)),
                          qSin (qDegreesToRadians (Config::getInstance().DEFAULT_TILT))
                         ).normalized();
    }


    // Optimized glsl atmosphere lookup
    float Physics::getAtmosphericDensity (float alt_km)
    {
        if (alt_km >= 1000.0f || alt_km < 0.0f) return 0.0f;

        float rho_0 = 0.0f; float h_0 = 0.0f; float H = 1.0f;

        if      (alt_km < 25.0f)  { rho_0 = 1.225f;     h_0 = 0.0f;   H = 7.249f;  }
        else if (alt_km < 50.0f)  { rho_0 = 4.008e-2f;  h_0 = 25.0f;  H = 6.332f;  }
        else if (alt_km < 80.0f)  { rho_0 = 1.027e-3f;  h_0 = 50.0f;  H = 6.593f;  }
        else if (alt_km < 120.0f) { rho_0 = 1.846e-5f;  h_0 = 80.0f;  H = 8.024f;  }
        else if (alt_km < 200.0f) { rho_0 = 2.238e-8f;  h_0 = 120.0f; H = 30.15f;  }
        else if (alt_km < 400.0f) { rho_0 = 2.789e-10f; h_0 = 200.0f; H = 44.15f;  }
        else if (alt_km < 600.0f) { rho_0 = 2.915e-12f; h_0 = 400.0f; H = 59.56f;  }
        else                      { rho_0 = 1.524e-13f; h_0 = 600.0f; H = 87.97f;  }

        return rho_0 * glslcompat::exp (-(alt_km - h_0) / H);
    }


    glslcompat::vec3 Physics::evaluateAcceleration (glslcompat::vec3 posPhysics, glslcompat::vec3 velPhysics,
                                                    float mass, float state,
                                                    float thrustAccel, glslcompat::vec3 thrustDir
                                                   )
    {
        float r_mag = glslcompat::max (glslcompat::length (posPhysics), 1.0f);
        
        // 1. Central Gravity
        glslcompat::vec3 acc = posPhysics * (-Globe::earthMu / (r_mag * r_mag * r_mag));
        
        // 2. Earth Rotation Effects (Coriolis & Centrifugal)
        // Assumes Earth rotates around the true physical Z axis
        glslcompat::vec3 omegaVec = glslcompat::vec3 (0.0f, Globe::EARTH_ROTATION_SPEED, 0.0f);
        acc += -2.0f * glslcompat::cross (omegaVec, velPhysics)
               - glslcompat::cross (omegaVec, glslcompat::cross (omegaVec, posPhysics));
        
        // 3. Aerodynamic Drag (Cd = 1.20 for generic debris baseline)
        float alt_km = (r_mag - Globe::earthRadiusKm);

        if (alt_km > 0.0f && alt_km < 1000.0f && mass > 0.0f)
        {
            float rho = getAtmosphericDensity (alt_km);
            float v_mag = glslcompat::length (velPhysics);

            if (rho > 0.0f && v_mag > 0.0f && mass > 0.0f)
            {
                float area = 1.5f; // Estimated baseline area
                float Cd = 1.2f;
                float drag_scalar = -0.5f * rho * Cd * area / mass * v_mag;
                acc += velPhysics * drag_scalar;
            }

            if (thrustAccel > 0.0f)
            {
                acc += thrustDir * thrustAccel;
            }

            return acc;
        }

        return acc;
    }


    // --- ballistic ---
    void Physics::rk4Ballistic (State& s, float mass, float stateFlag,
                                glslcompat::vec3 thrustDir, float dt)
    {

        std::cout << "Physics::rk4Ballistic()" << std::endl;

        auto accel = [&](const glslcompat::vec3& pos, const glslcompat::vec3& vel)
        {
            return evaluateAcceleration (pos, vel, mass, stateFlag, 0.0f, thrustDir);
        };

        glslcompat::vec3 k1_v = s.v;
        glslcompat::vec3 k1_a = accel (s.r, k1_v);

        glslcompat::vec3 k2_v = s.v + k1_a * (dt * 0.5f);
        glslcompat::vec3 k2_a = accel (s.r + k1_v * (dt * 0.5f), k2_v);

        glslcompat::vec3 k3_v = s.v + k2_a * (dt * 0.5f);
        glslcompat::vec3 k3_a = accel (s.r + k2_v * (dt * 0.5f), k3_v);

        glslcompat::vec3 k4_v = s.v + k3_a * dt;
        glslcompat::vec3 k4_a = accel (s.r + k3_v * dt, k4_v);

        s.r += (k1_v + 2.0f * k2_v + 2.0f * k3_v + k4_v) * (dt / 6.0f);
        s.v += (k1_a + 2.0f * k2_a + 2.0f * k3_a + k4_a) * (dt / 6.0f);
    }


    void Physics::rk4Thrust (State& s, float stateFlag, glslcompat::vec3 thrustDir,
                             float N, float stageBurnTimeElapsed,
                             const DataObjects::GpuEntityData& entity, float dt
                            )
    {
        std::cout << "Physics::rk4Thrust()" << std::endl;

        auto massAt = [&](float elapsed) -> float
        {
            if (stateFlag == DataObjects::STATE_BUS)
            {
                return entity.tactical.w();
            }

            return glslcompat::max (entity.guidance2.x(),
                                   entity.tactical.z() - entity.guidance2.z() * elapsed);
        };

        float m1 = massAt (stageBurnTimeElapsed);
        float a1 = (N / m1) / 1000.0f;
        glslcompat::vec3 k1_v = s.v;
        glslcompat::vec3 k1_a = evaluateAcceleration (s.r, k1_v, m1, stateFlag, a1, thrustDir);

        float m2 = massAt (stageBurnTimeElapsed + dt * 0.5f);
        float a2 = (N / m2) / 1000.0f;
        glslcompat::vec3 k2_v = s.v + k1_a * (dt * 0.5f);
        glslcompat::vec3 k2_a = evaluateAcceleration (s.r + k1_v * (dt * 0.5f), k2_v, m2, stateFlag, a2, thrustDir);

        float m3 = m2;
        glslcompat::vec3 k3_v = s.v + k2_a * (dt * 0.5f);
        glslcompat::vec3 k3_a = evaluateAcceleration (s.r + k2_v * (dt * 0.5f), k3_v, m3, stateFlag, a2, thrustDir);

        float m4 = massAt (stageBurnTimeElapsed + dt);
        float a4 = (N / m4) / 1000.0f;
        glslcompat::vec3 k4_v = s.v + k3_a * dt;
        glslcompat::vec3 k4_a = evaluateAcceleration (s.r + k3_v * dt, k4_v, m4, stateFlag, a4, thrustDir);

        s.r += (k1_v + 2.0f * k2_v + 2.0f * k3_v + k4_v) * (dt / 6.0f);
        s.v += (k1_a + 2.0f * k2_a + 2.0f * k3_a + k4_a) * (dt / 6.0f);

        // speed clamp (unchanged)
        if (entity.tactical.y() > 0.0f)
        {
            float spd = glslcompat::length (s.v);

            if (spd > entity.tactical.y())
            {
                s.v *= entity.tactical.y() / spd;
            }
        }
    }


    // Predicts where a ground point moves over a flight duration (Time of Flight)
    QVector3D Physics::getTargetPositionAtTime (const QVector3D& initialTargetPosPhysics, float timeOfFlight)
    {
        float angle = EARTH_ROTATION_SPEED * timeOfFlight;
        QVector3D rotationAxis = getEarthRotationAxis();
        
        // Rodrigues' Rotation Formula to rotate target around the tilted axis
        QVector3D rotatedPos = initialTargetPosPhysics * qCos (angle)
                               + QVector3D::crossProduct (rotationAxis, initialTargetPosPhysics) * qSin (angle)
                               + rotationAxis * QVector3D::dotProduct (rotationAxis, initialTargetPosPhysics)
                               * (1.0f - qCos (angle));
        return rotatedPos;
    }


    QVector3D Physics::gravity (const QVector3D& r)
    {
        float rmag = glslcompat::length (r);

        return -Globe::earthMu * r / (rmag * rmag * rmag);   // point mass
        // optional J2 term can be added here
    }


    QVector3D Physics::predictImpact (QVector3D r, QVector3D v,
                                      Objects::GuidedMissile::MissileParams params,
                                      const DataObjects::GpuEntityData& missileData,
                                      float maxTime
                                     )
    {
        State s {r, v};
        const float dt = 1.0f;
        float t = 0.0f;

        while (t < maxTime && glslcompat::length (s.r) > Globe::earthRadiusKm)
        {
            // ballistic coast for prediction
            rk4Ballistic (s, missileData.tactical.w(), params.m_stage,
                          glslcompat::xyz (params.m_velocity), dt
                         );
            t += dt;
        }

        return glslcompat::safeNormalize (s.r);
    }
}// namespace Globe
