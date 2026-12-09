#pragma once

#ifndef PHYSICS_HXX
#define PHYSICS_HXX

#include "Utility.hxx"
#include <algorithm>
#include "GuidedMissile.hxx"
#include "GlslCompat.hxx"

namespace Globe
{
    // Grouping components to cleanly interface with OpenGL buffers
    struct MissileState
    {
        QVector3D pos; // Position relative to Earth's center (meters)
        QVector3D vel; // Velocity vector (meters/second)
    };

    class Physics
    {
        public:

            struct ECEFInterceptSolution
            {
                double flight_time_sec;          // Converged flight time T
                double inertial_range_km;        // Corrected arc distance to feed into your loft table
                float inertial_central_angle;    // Corrected central angle psi (radians)
                QVector3D intercept_pos_ecef;    // Normalized unit vector where target will be at t = T
                QVector3D launch_tangent_dir;    // Unit vector along Earth's surface at launch pointing to intercept
            };


            struct State
            {
                QVector3D r, v;
            };

            static QVector3D evaluateAcceleration (QVector3D posPhysics, QVector3D velPhysics,
                                                   float mass,
                                                   float state, float thrustAccel, 
                                                   QVector3D thrustDir
                                                  );


            /* after rk4Ballistic / rk4Thrust returns
            glslcompat::setXYZ(entity.position, s.r * glScaleFactor);
            float speed = glslcompat::length(s.v);
            entity.velocity = glslcompat::make_vec4(glslcompat::safeNormalize(s.v), speed);
            */
            static void rk4Ballistic(State& s, float mass, float stateFlag,
                                     glslcompat::vec3 thrustDir, float dt);
            static void rk4Thrust (State& s, float stateFlag, glslcompat::vec3 thrustDir,
                                   float N, float stageBurnTimeElapsed,
                                   const DataObjects::GpuEntityData& entity, float dt);


            static float getAtmosphericDensity (float alt_km);
            static QVector3D gravity (const QVector3D& r);
            static QVector3D predictImpact (QVector3D r, QVector3D v,
                                           Objects::GuidedMissile::MissileParams params,
                                           const DataObjects::GpuEntityData& missileData,
                                           float maxTime = 2500
                                          );


            // Estimate flight time (seconds) from central angle psi (radians)
            // Replace or blend this with the 3-stage loft table's flight times for max precision
            static float estimateFlightTime (float psi)
            {
                using namespace glslcompat;

                //std::cout << "Physics::estimateFlightTime" << std::endl;

                if (psi <= SimCore::epsilon)
                {
                    return 0.0f;
                }

                float c = 2.0f * Globe::earthRadiusKm * std::sin (psi / 2.0f);
                float a = (2.0f * Globe::earthRadiusKm + c) / 4.0f;
                float s = Globe::earthRadiusKm + (c / 2.0f);

                float sin_half_alpha = clamp (sqrt (s / (2.0f * a)), 0.0f, 1.0f);
                float sin_half_beta  = clamp (sqrt ((s - c) / (2.0f * a)), 0.0f, 1.0f);

                float alpha = 2.0f * std::asin (sin_half_alpha);
                float beta  = 2.0f * std::asin (sin_half_beta);

                //std::cout << "EARTH_RADIUS_KM: " << Globe::earthRadiusKm << std::endl
                //          << "c: " << c << ", s: " << s <<  ", a: " << a << std::endl
                //          << "sin_half_alpha: " << sin_half_alpha << std::endl
                //          << "sin_half_beta:  "  << sin_half_beta << std::endl
                //          << "alpha:          " << alpha << std::endl
                //          << "beta:           "  << beta << std::endl;

                float mean_motion = sqrt (Globe::earthMu / (a * a * a));

                return (1.0f / mean_motion) * ((alpha - std::sin (alpha)) - (beta - std::sin (beta)));
            }


            static ECEFInterceptSolution solveECEFIntercept (QVector3D launch_pos,
                    QVector3D target_pos_t0,
                    float loft_rad = 0.25f,   // typical stage-1 loft
                    int iterations = 7)
            {
                launch_pos     = glslcompat::safeNormalize (launch_pos);
                target_pos_t0  = glslcompat::safeNormalize (target_pos_t0);

                QVector3D virtual_target = target_pos_t0;
                float tof = 0.0f;
                float psi = 0.0f;

                for (int i = 0; i < iterations; ++i)
                {
                    float cos_psi = glslcompat::clamp (glslcompat::dot (launch_pos, virtual_target), -1.0f, 1.0f);
                    psi = std::acos (cos_psi);

                    // loft-aware chord / semi-major estimate (still closed-form)
                    float c = 2.0f * Globe::earthRadiusKm * std::sin (psi * 0.5f);
                    float a = (2.0f * Globe::earthRadiusKm + c * (1.0f + loft_rad)) / 4.0f;
                    float mean_motion = std::sqrt (Globe::earthMu / (a * a * a));
                    float alpha = 2.0f * std::asin (glslcompat::clamp (std::sqrt ((Globe::earthRadiusKm + c * 0.5f)
                                                                                  / (2.0f * a)
                                                                                 ),
                                                                       0.0f, 1.0f
                                                                      )
                                                   );
                    tof = (alpha - std::sin (alpha)) / mean_motion;

                    // Earth rotation about the model’s north axis (+Y)
                    float rotation_angle = Globe::EARTH_ROTATION_SPEED * tof;
                    virtual_target = rotateAroundNorthY (target_pos_t0, rotation_angle);

                    //std::cout << "cos_psi: " << cos_psi << std::endl
                    //          << "tof:      " << tof << std::endl
                    //          << "psi:      " << psi << std::endl
                    //          << "rotation: " << rotation_angle << std::endl
                    //          << "target:  (" << virtual_target.x()
                    //          << ", "         << virtual_target.y()
                    //          << ", "         << virtual_target.z()
                    //          << ")"          << std::endl    << std::endl;
                }

                // Project intercept point onto launch site's local horizon plane for initial steering direction
                QVector3D tangent_dir = glslcompat::safeNormalize (virtual_target - launch_pos
                                                                   * glslcompat::dot (launch_pos, virtual_target)
                                                                  );

                ECEFInterceptSolution sol;
                sol.flight_time_sec = tof;
                sol.inertial_central_angle = psi;
                sol.inertial_range_km = (psi * Globe::earthRadiusKm);
                sol.intercept_pos_ecef = virtual_target;
                sol.launch_tangent_dir = tangent_dir;

                return sol;
            }


            /* Background predictor loop to estimate where a specific configuration will impact
            static QVector3D simulateForwardToImpact (QVector3D pos, QVector3D vel, float initialMass, 
                                                      float thrustForceN, float burnTime, float massFlowRate, 
                                                      float dt, float& out_tof
                                                     ) 
            {
                float time = 0.0f;
                float currentMass = initialMass;

                while (pos.length() >= Globe::earthRadiusKm && time < 6000.0f)
                {
                    float activeThrust = (time < burnTime) ? thrustForceN : 0.0f;

                    QVector3D thrustDir = (vel.length() > 1e-5f) ? vel.normalized() : pos.normalized();

                    // Standard RK4 Step for predictive profiling
                    QVector3D k1_v = vel;
                    QVector3D k1_a = evaluateAcceleration (pos, k1_v, currentMass, activeThrust, thrustDir);

                    QVector3D k2_v = vel + k1_a * (dt * 0.5f);
                    QVector3D k2_a = evaluateAcceleration (pos + k1_v * (dt * 0.5f), k2_v, currentMass, activeThrust, thrustDir);

                    QVector3D k3_v = vel + k2_a * (dt * 0.5f);
                    QVector3D k3_a = evaluateAcceleration (pos + k2_v * (dt * 0.5f), k3_v, currentMass, activeThrust, thrustDir);

                    QVector3D k4_v = vel + k3_a * dt;
                    QVector3D k4_a = evaluateAcceleration (pos + k3_v * dt, k4_v, currentMass, activeThrust, thrustDir);

                    pos += (k1_v + k2_v * 2.0f + k3_v * 2.0f + k4_v) * (dt / 6.0f);
                    vel += (k1_a + k2_a * 2.0f + k3_a * 2.0f + k4_a) * (dt / 6.0f);

                    // Linearly drain fuel reserves during engine operation windows
                    if (time < burnTime)
                    {
                        currentMass = std::max (14050.0f, currentMass - (massFlowRate * dt));
                    }

                    time += dt;
                }


                out_tof = time;
                return pos; // Returns final physical kilometer impact location
            }
*/


            static float estimateToF_numerical (float range_km,
                                                float burnout_alt_km,
                                                float burnout_speed_kms,
                                                float loft_rad
                                               )
            {
                const float dt = 1.0f;          // 1 s steps are fine
                const float max_time = 2500.0f; // 40 min safety

                float r = Globe::earthRadiusKm + burnout_alt_km;
                float vr = burnout_speed_kms * std::sin (loft_rad);
                float vt = burnout_speed_kms * std::cos (loft_rad);
                float theta = 0.0f;
                float t = 180.0f;               // start after boost

                float target_theta = range_km / Globe::earthRadiusKm;

                while (t < max_time)
                {
                    float acc_r = vt*vt / r - Globe::earthMu / (r*r);
                    vr += acc_r * dt;
                    r  += vr * dt;

                    if (r < Globe::earthRadiusKm + 1.0f)
                    {
                        break; // hit ground
                    }

                    float dtheta = (vt / r) * dt;
                    theta += dtheta;
                    vt = (vt * (r - vr*dt)) / r; // crude angular momentum conservation

                    t += dt;

                    if (theta >= target_theta)
                    {
                        return t;
                    }
                }

                return t;
            }


            static QVector3D calculateDirection (const QVector3D& sourcePosKm,
                                                 const QVector3D& targetPosKm,
                                                 DataObjects::RangeRow launchParms,
                                                 int stageIdx
                                                )
            {
                // Initial velocity setup vector: Look straight at the target and pitch up
                QVector3D up = glslcompat::safeNormalize (sourcePosKm);
                QVector3D downrange = (targetPosKm - sourcePosKm);
                QVector3D launchVectorDirection;
                const float loft = launchParms.loft[stageIdx]; // 1 = pure up, 0 = pure downrange; tune via config later

                if (downrange.lengthSquared() < SimCore::kMinDownrangeLenSq)
                {
                    // Launch site ≈ target direction: pick any tangent
                    downrange = glslcompat::cross (up, QVector3D (0, 1, 0));

                    if (downrange.lengthSquared() < SimCore::kMinDownrangeLenSq)
                    {
                        downrange = glslcompat::cross (up, QVector3D (1, 0, 0));
                    }
                }

                downrange = glslcompat::safeNormalize (downrange);

                launchVectorDirection = glslcompat::safeNormalize (up * loft + downrange * (1.0f - loft));

                return launchVectorDirection;
            }


            static float calculateGCRange (const QVector3D launchPadKm, const QVector3D targetKm)
            {
                using namespace glslcompat;

                //std::cout << "Physics::calculateGCRange" << std::endl;
                float range_km = 0.0f;
                QVector3D r1 = launchPadKm * Globe::earthRadiusKm;
                QVector3D r2 = targetKm * Globe::earthRadiusKm;
                float len1 = r1.length();
                float len2 = r2.length();

                if (len1 > 1.0f && len2 > 1.0f)
                {
                    // Central angle (radians) between the two position vectors
                    float cos_psi = dot (r1, r2) / (len1 * len2);
                    cos_psi = std::clamp (cos_psi, -1.0f, 1.0f);
                    float psi = std::acos (cos_psi);

                    // Surface (great-circle) distance
                    range_km = psi * Globe::earthRadiusKm;
                }

                return range_km;
            }
 

            /**
            * Calculates the exact heading and parameters to hit a rotating target point.
            * Solves the flight path by predicting the Earth's rotation under the missile.
            */
            static Objects::GuidedMissile* generateICBMLaunchParameters (const QVector3D& launchPadKm,
                                                                         const QVector3D& targetKm,
                                                                         int missileType, 
                                                                         DataObjects::GpuEntityData& out_entity
                                                                        )
            {
                std::cout << "Physics::generateICBMLaunchParameters" << std::endl;
                Objects::GuidedMissile* guidedMissile;

                // TODO: Replace with cheap Lambert function
                float estimatedToF = 1500.0f; // Initial guess for Perth -> Honolulu flight time (~25 mins)

                DataObjects::MissileCatalog* catalog = ::Config::getInstance().missileCatalog;
                DataObjects::MissileType* missile = catalog->find (missileType);

                float initialMass = missile->initalMass_kg;       // Minuteman III initial mass
                float burnTime = missile->stages[5].burn_s;       // Initial stage boost time

                float massFlowRate = missile->stages[5].flow_kgs; // Initial stage flow rate
                float warheadMass = missile->payload_kg;          // Max after 3 stages expended
                float tankMass = missile->stages[5].tank_kg;      // Initial empty tank mass
                float numStages = static_cast<float> (missile->stages.size()-1);       // Number of boost stages
                float numMIRVs = missile->mirvs;                  // Number of MIRVs
                float bus = missile->stages[0].thrust_N;          // Bus thrust
                ECEFInterceptSolution sol = solveECEFIntercept (launchPadKm, targetKm, 0.25f, 8); // TODO: Change to a default loft const

                //float range_km = calculateGCRange (launchPadKm, targetKm);
                float range_km = sol.inertial_range_km;
                DataObjects::RangeRow launchParms = catalog->interpolate (*missile, range_km);

                sol = solveECEFIntercept (launchPadKm, targetKm, launchParms.loft[0], 8);
                range_km = sol.inertial_range_km;
                launchParms = catalog->interpolate (*missile, range_km);

                float thrustN = missile->stages[5].thrust_N;   // Initial Thrust in Newtons

                std::cout << std::fixed   << std::setprecision (10)
                          << "  Range:    "  << range_km    << std::endl
                          << "  Launch:  ("  << launchPadKm.x()
                          << ", "            << launchPadKm.y()
                          << ", "            << launchPadKm.z()
                          << ")"             << std::endl
                          << "  Solution: (" << sol.intercept_pos_ecef.x()
                          << ", "            << sol.intercept_pos_ecef.y()
                          << ", "            << sol.intercept_pos_ecef.z()
                          << ")"             << std::endl
                          << "  Loft:    ("  << launchParms.loft[0]
                          << ", "            << launchParms.loft[1]
                          << ", "            << launchParms.loft[2]
                          << ")"             << std::endl    << std::endl;

                QVector3D launchVectorDirection = calculateDirection (launchPadKm, sol.intercept_pos_ecef, launchParms, 0);
                float steer = launchParms.steer[0]; // Initial steer (loft)

                // Pack variables into the structural metadata configuration array layout
                out_entity.position = QVector4D (launchPadKm, Globe::globeRadius);

                // Initial thrust acceleration scalar value used inside state 10 execution loops
                out_entity.metadata.setX (burnTime);                            // Initial burn time
                out_entity.metadata.setY (thrustN);                             // Store km/s^2 
                out_entity.metadata.setZ (DataObjects::STATE_LAUNCH_THRUST);    // Set state to STATE_LAUNCH_THRUST
                out_entity.metadata.setW (DataObjects::TYPE_INCOMING_THREAT);   // Set type identifier to TYPE_TACTICAL_MISSILE
                out_entity.metadata2.setX (static_cast<float> (missileType));   // Set the real-world type of the missile
                
                out_entity.tactical.setX (burnTime);                             // Remaining burn time
                out_entity.tactical.setY (::Config::getInstance().MAX_ICBM_SPD); // Structural maximum safety speed cap (k/s)
                out_entity.tactical.setZ (initialMass);
                
                // Assign the computed vector to guide the initial thrust direction
                out_entity.velocity = QVector4D (launchVectorDirection, 0.1f);
                out_entity.guidance1 = QVector4D (sol.intercept_pos_ecef, numStages);        // Save target position coordinates
                out_entity.guidance2 = QVector4D (warheadMass, tankMass, massFlowRate, numMIRVs);
                out_entity.guidance3 = QVector4D (steer, bus, 1.0f, DataObjects::MSL_STAGE_CONTINUE);

                guidedMissile = new Objects::GuidedMissile (out_entity, launchParms);

                return guidedMissile;
            }

            /**
            * Computes the derivative dS/dt using the layout constraints of GpuEntityData.
            * This extracts the 3D vectors out of the 4D SSBO packing parameters.
            */
            static QVector3D evaluateAcceleration (const QVector3D& pos, const QVector3D& vel,
                                                   float mass, float thrustForceN, const QVector3D& thrustDir
                                                  )
            {
                float r_mag = glslcompat::max (pos.length(), 1.0f);

                // 1. Central Gravity (km/s^2)
                QVector3D acc = pos * (-Globe::earthMu / (r_mag * r_mag * r_mag));

                // 2. Earth Rotational Frame Forces (Coriolis & Centrifugal around Y-axis)
                QVector3D omegaVec (0.0f, Globe::EARTH_ROTATION_SPEED, 0.0f);
                QVector3D coriolis = glslcompat::cross (omegaVec, vel) * -2.0f;
                QVector3D centrifugal = -glslcompat::cross (omegaVec, glslcompat::cross (omegaVec, pos));
                acc += coriolis + centrifugal;

                // 3. Aerodynamic Drag
                float alt_km = r_mag - Globe::earthRadiusKm;

                if (alt_km > 0.0f && alt_km < 1000.0f && mass > 0.0f)
                {
                    float rho = getAtmosphericDensity (alt_km);
                    float v_mag = vel.length();

                    if (rho > 0.0f && v_mag > 0.0f)
                    {
                        float area = 1.5f; 
                        float Cd = 1.2f;
                        // Scale multiplier 1000.0 adjusts kg/m^3 density into km/s acceleration math units
                        float drag_scalar = -0.5f * (rho * 1000.0f) * Cd * area / mass * v_mag;
                        acc += vel * drag_scalar;
                    }
                }
                
                // 4. Mass-Depleted Propulsive Acceleration (Converts Newtons directly to km/s^2)
                if (thrustForceN > 0.0f && mass > 0.0f)
                {
                    float thrustKms2 = thrustForceN / (mass * 1000.0f);
                    acc += thrustDir * thrustKms2;
                }
                
                return acc;
            }

            /**
             * Performs an inline RK4 physics step tracking directly inside the GpuEntityData buffer.
             * Automatically leaves meta-elements (.w flags, type definitions, scales) unmodified.
             */
            DataObjects::GpuEntityData rk4StepGpuEntity (const DataObjects::GpuEntityData& entity, float dt, float Cd, float area);

            // Helper to get Earth's active rotation axis based on your tilt model
            QVector3D getEarthRotationAxis();

            // Predicts where a ground point moves over a flight duration (Time of Flight)
            QVector3D getTargetPositionAtTime (const QVector3D& initialTargetPosPhysics, float timeOfFlight);

            /**
             * Calculates the required initial velocity vector (in m/s physics space) 
             * to send an ICBM from a launch pad to a target on a rotating globe.
             */
            QVector3D computeICBMLaunchVector (const QVector3D& launchPadMeters, const QVector3D& targetMeters, 
                                               float mass, float Cd, float area, float estimatedToF);


            // Rotate a position vector around the +Y (North) axis by angle theta (radians)
            // Right-handed OpenGL system: +Y = North, +X = East (0 lon), +Z = 90W (-90 lon)
            static QVector3D rotateAroundNorthY (const QVector3D& p, float theta_rad) 
            {
                float c = (std::cos (theta_rad));
                float s = (std::sin (theta_rad));

                return {p.x() * c + p.z() * s,
                        p.y(),
                        -p.x() * s + p.z() * c
                       };
            }
    };
}// namespace Globe

#endif // PHYSICS_HXX
