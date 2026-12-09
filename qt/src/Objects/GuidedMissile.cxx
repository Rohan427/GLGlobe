#include "GuidedMissile.hxx"
#include "Config.hxx"
#include "Physics.hxx"

namespace Objects
{
    GuidedMissile::GuidedMissile (int id, size_t ssboIndex, const QVector3D& origin, const QVector3D& target)
    {
        params.m_stage = DataObjects::MSL_STAGE_LAUNCH;
        params.m_currentPos = origin;
        params.m_targetPos = target;
        params.m_ssboIndex = ssboIndex;
        params.m_id = id;
        m_trail.assign (static_cast<size_t> (Globe::m_trailCapacity), QVector3D());
        QVector3D dir = (target - origin).normalized();
        float speed = ::Config::getInstance().MAX_ICBM_SPD * ::Config::getInstance().DEFAULT_RADIUS;
        params.m_velocity = QVector4D (dir * speed, speed);
        m_trailHead = 0;
        m_trailCount = 0;
        params.loftIdx = 0;
    }


    GuidedMissile::GuidedMissile (int id, size_t ssboIndex, const DataObjects::GpuEntityData& missileData)
    {
        params.m_id  = id;
        params.m_ssboIndex = ssboIndex;
        params.m_currentPos = QVector3D (missileData.position.x(), missileData.position.y(), missileData.position.z());
        params.m_targetPos = QVector3D (missileData.guidance1.x(), missileData.guidance1.y(), missileData.guidance1.z());
        params.m_stage = static_cast<int> (missileData.guidance1.w());
        m_trail.assign (static_cast<size_t> (Globe::m_trailCapacity), QVector3D());
        QVector3D dir = (params.m_targetPos - params.m_currentPos).normalized();
        float speed = missileData.velocity.w() * ::Config::getInstance().DEFAULT_RADIUS;
        updateVelocity (missileData.velocity);
        m_trailHead = 0;
        m_trailCount = 0;
        params.loftIdx = 0;

        setMissileRef (static_cast<int> (missileData.metadata2.w()));
    }


    GuidedMissile::GuidedMissile (const DataObjects::GpuEntityData& missileData, DataObjects::RangeRow launchParms)
    {
        params.m_currentPos = QVector3D (missileData.position.x(), missileData.position.y(), missileData.position.z());
        params.m_targetPos = QVector3D (missileData.guidance1.x(), missileData.guidance1.y(), missileData.guidance1.z());
        params.m_stage = static_cast<int> (missileData.guidance1.w());
        m_trail.assign (static_cast<size_t> (Globe::m_trailCapacity), QVector3D());
        QVector3D dir = (params.m_targetPos - params.m_currentPos).normalized();
        float speed = missileData.velocity.w() * ::Config::getInstance().DEFAULT_RADIUS;
        updateVelocity (missileData.velocity);
        m_trailHead = 0;
        m_trailCount = 0;
        params.loftIdx = 0;

        setMissileRef (static_cast<int> (missileData.metadata2.x()));
        setLaunchParamRef (launchParms);

        // Set Bus data now
        params.m_axialBurnS =  params.missileRef->stages[static_cast<int> (DataObjects::MSL_STAGE_BUS)].burn_s;
        params.m_axialThrustN = params.missileRef->stages[static_cast<int> (DataObjects::MSL_STAGE_BUS)].thrust_N;
        params.m_attBurnS = params.missileRef->stages[static_cast<int> (DataObjects::MSL_STAGE_BUS)].burn_s;
        params.m_attThrustN = params.missileRef->stages[static_cast<int> (DataObjects::MSL_STAGE_BUS)].thrust_N;
    }


    void GuidedMissile::setMissileIDs (int id, size_t ssboIndex)
    {
        params.m_id  = id;
        params.m_ssboIndex = ssboIndex;
    }


    void GuidedMissile::setMissileRef (int missileTypeID)
    {
        params.missileRef = ::Config::getInstance().missileCatalog->find (missileTypeID);
    }


    void GuidedMissile::setLaunchParamRef (DataObjects::RangeRow launchParms)
    {
        params.launchParamRef = launchParms;
    }


    void GuidedMissile::updateVelocity (QVector4D velVector)
    {
        QVector3D dir (velVector.x(), velVector.y(), velVector.z());
        float speed = velVector.w();  // already * glScaleFactor
        params.m_velocity = velVector; // QVector4D (dir * speed, speed);
    }


    bool GuidedMissile::updateMissileFromGPU (DataObjects::GpuEntityData& missileData, float currentTimeF)
    {
        std::cout << "GuidedMissile::updateMissileFromGPU" << std::endl;

        float velocityIn = missileData.velocity.w();

        bool result = false;

        params.m_currentPos = QVector3D (missileData.position.x(), missileData.position.y(), missileData.position.z());
        params.m_targetPos = QVector3D (missileData.guidance1.x(), missileData.guidance1.y(), missileData.guidance1.z());
        updateVelocity (missileData.velocity);

        // Check stage. GPU only works with float, so convert
        if (missileData.tactical.x() == 0.0f &&                        // Has boost time expired?
//            missileData.metadata.y() == 0.0f &&                      // Has Thrust been reset?
            missileData.guidance1.w() != DataObjects::STATE_BALLISTIC  // Are we ballistic?
           ) 
        {
            if (missileData.guidance1.w() == DataObjects::MSL_STAGE_LAUNCH)
            {
                std::cout << "=====================> LAUNCH 5 <=======================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_LAUNCH);
                params.loftIdx = 0;

                missileData.metadata.setX (params.missileRef->stages[params.m_stage].burn_s);    // Initial boost ti me
                missileData.tactical.setX (params.missileRef->stages[params.m_stage].burn_s);    // Remaining boost time
            }
            else if (missileData.guidance1.w() == DataObjects::MSL_STAGE_1)
            {
                std::cout << "=====================> STAGE 1 <=======================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_1);
                params.loftIdx = 0;

                missileData.metadata.setX (params.missileRef->stages[params.m_stage].burn_s);    // Initial boost time
                missileData.tactical.setX (params.missileRef->stages[params.m_stage].burn_s);    // Remaining boost time
            }
            else if (missileData.guidance1.w() == DataObjects::MSL_STAGE_2)
            {
                std::cout << "=====================> STAGE 2 <=======================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_2);
                params.loftIdx = 1;

                missileData.metadata.setX (params.missileRef->stages[params.m_stage].burn_s);    // Initial boost time
                missileData.tactical.setX (params.missileRef->stages[params.m_stage].burn_s);    // Remaining boost time
            }
            else if (missileData.guidance1.w() == DataObjects::MSL_STAGE_3)
            {
                std::cout << "=====================> STAGE 3 <=======================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_3);
                params.loftIdx = 2;

                // Adjust stage burn time. Long ranges use a factor of 1.0f, shorter are <1.0f > 0.0f
                float adjBurn_s = params.missileRef->stages[params.m_stage].burn_s * params.launchParamRef.burnScale;

                missileData.metadata.setX (adjBurn_s);    // Initial boost time
                missileData.tactical.setX (adjBurn_s);    // Remaining boost time
            }
            else if (missileData.guidance1.w() == DataObjects::MSL_STAGE_BUS)
            {
                std::cout << "=======================> BUS  <========================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_BUS);
                params.loftIdx = 1;

                missileData.metadata.setX (params.m_axialBurnS);    // Initial boost time
                missileData.metadata.setY (params.missileRef->stages[params.m_stage].thrust_N);    // Bus axial thrust N
                missileData.guidance3.setY (params.missileRef->stages[params.m_stage].thrust_N);   // Not uesed?
                missileData.guidance3.setZ (params.missileRef->stages[params.m_stage-1].thrust_N); // Not used?
                missileData.guidance3.setX (SimCore::epsilon);                       // No steer for Bus (avoid x/0)
                missileData.guidance4.setX (1.0f);                                   // Bus always burns at 100% for att
                missileData.tactical.setW (missileData.guidance2.x());               // Set new mass to the warhead mass
            }
            else
            { // TODO: What to actually do here since we added a Bus?
                std::cout << "===================> BALLISTIC 1 <=====================\n" << std::endl;
                params.m_stage = static_cast<int> (DataObjects::MSL_STAGE_BUS2);
                params.loftIdx = 2;
            }

            // Stage verified, now add any extra settings as needed
            if (params.m_stage < static_cast<int> (DataObjects::MSL_STAGE_END) && 
                params.m_stage > static_cast<int> (DataObjects::MSL_STAGE_BUS)
               )
            {
#ifdef DEBUG
                std::cout << "=====================> SETTING NEW STAGE "
                          << params.m_stage
                          << " PARAMETERS <======================="
                          << std::endl;
#endif
                // Initial liftoff check
                if (params.m_stage != static_cast<int> (DataObjects::MSL_STAGE_LAUNCH))
                {
                    // All boost stages need to calculate new loft for new stage
                    if (params.m_stage > static_cast<int> (DataObjects::MSL_STAGE_BUS))
                    {
                        missileData.guidance4.setX (params.launchParamRef.loft[params.loftIdx]);
                    }
                    // Else don't change the direction/velocity, we are ballistic or in Bus
                }
                // Here at liftoff stage, go straight up
                else
                {
                    missileData.velocity = QVector4D (params.m_currentPos.normalized(), 0.5f);
                }

                missileData.metadata.setY (params.missileRef->stages[params.m_stage].thrust_N);  // Thrust
                missileData.guidance2.setY (params.missileRef->stages[params.m_stage].tank_kg);  // Tank mass
                missileData.guidance2.setZ (params.missileRef->stages[params.m_stage].flow_kgs); // Flow rate
                missileData.guidance3.setX (params.launchParamRef.steer[params.loftIdx]);        // Stage steer
                missileData.guidance3.setY (0.0f); // stages[m_stage][0]);                       // Bus att thrust

                result = true;
            }
            // Final orbit and re-entry guidance before MIRV ejection
            else if (params.m_stage == static_cast<int> (DataObjects::MSL_STAGE_BUS))
            {
                result = trim (missileData, currentTimeF);
            }
        }
        else
        {
#ifdef DEBUG
            std::cout << "---- NO STAGE CHANGE ----\n" << std::endl;
#endif

            if (params.m_stage == static_cast<int> (DataObjects::MSL_STAGE_BUS))
            {
                result = trim (missileData, currentTimeF);

//#ifdef DEBUG
                //QVector3D up = m_currentPos.normalized();
                //QVector3D velDir = QVector3D (m_velocity.x(), m_velocity.y(), m_velocity.z()).normalized();
                //float fpa = qRadiansToDegrees (asin (QVector3D::dotProduct (velDir, up)));

                //std::cout << std::fixed << std::setprecision (5)
                          //<< "\n=======================================================\n"
                          //<<   "======================> DEBUG <========================\n"
                          //<<   "=======================================================\n"
                          //<<   "    FPA at burnout: " << fpa << " deg, alt: " << missileData.debug2.w() << std::endl;
//#endif
            }
        }

#ifdef DEBUG
        std::cout << "MISSILE " << params.m_id << " PARAMETERS: " << std::endl;
        std::cout << std::fixed       << std::setprecision (10)
                  << "  Stage:      " << params.m_stage << std::endl
                  << "  Stage Flag: " << missileData.guidance3.w() << std::endl
                  << "  Loft        " << params.loftIdx << ": " 
                  << "("              << params.launchParamRef.loft[0]
                  << ", "             << params.launchParamRef.loft[1]
                  << ", "             << params.launchParamRef.loft[2]
                  << ")"              << std::endl
                  << "  Steer:      " << missileData.guidance3.x() << std::endl
                  << "  Boost:      " << missileData.metadata.y() << std::endl
                  << "  Boost t:    " << missileData.tactical.x() << std::endl
                  //<< "  Vel In:     " << velocityIn << std::endl
                  << "  Vel (kps):  " << missileData.velocity.w() << std::endl
                  << "  Vel Dir:   (" << params.m_velocity.x()
                  << ", "             << params.m_velocity.y()
                  << ", "             << params.m_velocity.z()
                  << ")"              << std::endl
                  << "  Pos:       (" << params.m_currentPos.x()
                  << ", "             << params.m_currentPos.y()
                  << ", "             << params.m_currentPos.z()
                  << ")"              << std::endl
                  << "  Target:    (" << params.m_targetPos.x()
                  << ", "             << params.m_targetPos.y()
                  << ", "             << params.m_targetPos.z()
                  << ")"              << std::endl
                  << "  State:      " << missileData.metadata.z() << std::endl << std::endl;
#endif
        return result;
    }


    bool GuidedMissile::trim (DataObjects::GpuEntityData& missileData, float currentTimeF)
    {
        std::cout << "GuidedMissile::trim() ";

        bool result = false;
        float dt = currentTimeF - missileData.metadata2.w();

        QVector3D guidanceDir = QVector3D (missileData.velocity.x(),
                                           missileData.velocity.y(),
                                           missileData.velocity.z()
                                          );

        //if (dt <= 0.0f)
        //{
        //    std::cout << "No time delta" << std::endl;
        //    return true;
        //}

        std::cout << "Calculating Bus" << std::endl;

        result = true;

        float maxStep = MAX_TURN_RATE * dt;;
        QVector3D delta = QVector3D (0.0f, 0.0f, 0.0f);

        QVector3D velocity = (QVector3D (params.m_velocity.x(), params.m_velocity.y(), params.m_velocity.z())).normalized();
        QVector3D predictedImpact = Globe::Physics::predictImpact (params.m_currentPos, velocity, params, missileData);
        float missDistance = (predictedImpact - params.m_targetPos).length() * Globe::earthRadiusKm;
        QVector3D toTarget = (params.m_targetPos - params.m_currentPos).normalized();
        float alongTrackError = QVector3D::dotProduct (predictedImpact - params.m_targetPos, toTarget) * Globe::earthRadiusKm;
        bool fire = (missDistance > CEP) &&            // still outside the box
//                    (alongTrackError < 0.0f) &&        // and short, not long
                    (missileData.metadata.x() > 0.0f); // and burn time remaining

        QVector3D desired = toTarget;
        QVector3D current = QVector3D (guidanceDir.x(),
                                       guidanceDir.y(),
                                       guidanceDir.z()
                                      );
//        guidanceDir.normalize();

        // Burn axial only while short and time remains
        if (fire)
        {
            //if (missileData.tactical.x() == 0.0f)
            {
                std::cout << "--------------------------------------------------------------------------------------> FIRE BUS" << std::endl;

                // Get the difference between actual target and current target
                delta = (toTarget - current).normalized();

                // How sharp should we turn?
                if (delta.length() > maxStep)
                {
                    delta *= maxStep / delta.length();
                }

                // Adjust toward the actual target
                guidanceDir = (current + delta).normalized();

                // Make sure we don't exceed max burn limit and only use short bursts
                if (missileData.tactical.x() <= 0.0f)
                {
                    if (missileData.metadata.x() >= MAX_BUS_SEC)
                    {
                        // Reduce the max burn time by how much we're going to use this pass
                        params.m_axialBurnS = params.m_axialBurnS - MAX_BUS_SEC;
                        missileData.metadata.setX (params.m_axialBurnS);
                        missileData.tactical.setX (MAX_BUS_SEC);
                    }
                    // We have less than MAX_BUS_SEC left so use all we have left
                    else
                    {
                        missileData.tactical.setX (missileData.metadata.x());
                        missileData.metadata.setX (0.0f);
                    }
                }
                // Bus is still burning so leave thrust time alone

                missileData.velocity = QVector4D (QVector3D (guidanceDir.x(),
                                                             guidanceDir.y(),
                                                             guidanceDir.z()
                                                            ), missileData.velocity.w()
                                                 );
            }
        }
        // Turn off Bus if it's on. Mitigates overshoot
        //else
        //{
        //    std::cout << "BUS DISABLED <-----------------------------------------------------------------------------------" << std::endl;
        //    m_axialBurnS = (m_axialBurnS + missileData.tactical.x());
        //    missileData.metadata.setX (m_axialBurnS);
        //    missileData.tactical.setX (0.0f);
        //}

        std::cout << std::fixed << std::setprecision (10)
                  << "  missDist:    " << missDistance << std::endl
                  << "  longTrkErr:  " << alongTrackError << std::endl
                  << "  deltaTime:   " << dt << std::endl
                  << "  maxStep:     " << maxStep << std::endl
                  << "  Predicted:  (" << predictedImpact.x()
                  << ", "              << predictedImpact.y()
                  << ", "              << predictedImpact.z()
                  << ")"               << std::endl
                  << "  delta       (" << delta.x()
                  << ", "              << delta.y()
                  << ", "              << delta.z()
                  << ")"               << std::endl
                  << "  toTarget:   (" << toTarget.x()
                  << ", "              << toTarget.y()
                  << ", "              << toTarget.z()
                  << ")"               << std::endl
                  << "  current:    (" << current.x()
                  << ", "              << current.y()
                  << ", "              << current.z()
                  << ")"               << std::endl
                  << "  guidanceDir (" << missileData.velocity.x()
                  << ", "              << missileData.velocity.y()
                  << ", "              << missileData.velocity.z()
                  << ")"               << std::endl
                  << "  Thrust:      " << missileData.metadata.y() << std::endl
                  << "  Max Boost t: " << params.m_axialBurnS << std::endl
                  << "  Boost t:     " << missileData.tactical.x() << std::endl
                  << "  Vel (kps):   " << missileData.velocity.w() << std::endl
                  << "  Pos:        (" << params.m_currentPos.x()
                  << ", "              << params.m_currentPos.y()
                  << ", "              << params.m_currentPos.z()
                  << ")"               << std::endl
                  << "  Target:     (" << params.m_targetPos.x()
                  << ", "              << params.m_targetPos.y()
                  << ", "              << params.m_targetPos.z()
                  << ")"               << std::endl
                  << "  State:       " << missileData.metadata.z() << std::endl << std::endl;

        return result;
    }


    QVector3D GuidedMissile::calcDirection (const QVector3D& startPosKm, const QVector3D& targetKm, float loft)
    {
        QVector3D dynamicTarget = targetKm;

        float distToCenter = startPosKm.length();
        
        // Initial velocity setup vector: Look straight at the target and pitch up
        QVector3D up = startPosKm.normalized();
        QVector3D toTarget  = targetKm - startPosKm;
        QVector3D downrange = toTarget - up * QVector3D::dotProduct (toTarget, up);
        QVector3D launchVectorDirection;

        if (downrange.lengthSquared() < SimCore::kMinDownrangeLenSq)
        {
            // Launch site ≈ target direction: pick any tangent
            downrange = QVector3D::crossProduct (up, QVector3D (0, 1, 0));

            if (downrange.lengthSquared() < SimCore::kMinDownrangeLenSq)
            {
                downrange = QVector3D::crossProduct (up, QVector3D (1, 0, 0));
            }
        }
        else
        {
            downrange.normalize();
        }

        launchVectorDirection = (up * loft + downrange * (1.0f - loft)).normalized();
        
        return launchVectorDirection;
    }


    void GuidedMissile::updatePhysics (DataObjects::GpuEntityData missileData, float deltaTimeSec, bool detected)
    {
        if (missileData.metadata.w() == DataObjects::TYPE_DEAD_SLOT)
        {
            deactivate();
            return;
        }

        if (!params.m_active)
        {
            return;
        }

        QVector3D pos (missileData.position.x(), missileData.position.y(), missileData.position.z());

        m_trailTimer += deltaTimeSec;

        // Update trail at a controlled rate (visual only)
        if (m_trailTimer >= ::Config::getInstance().SENS_UPDATE_RATE)
        {
//            if (detected)
            {
                addTrailPoint (pos);
            }

            m_trailTimer = 0.0f;
        }

        // Impact detection
        if (params.m_currentPos.distanceToPoint (params.m_targetPos) < 0.01f)
        {
            deactivate();
        }
    }


    bool GuidedMissile::isInsideSensorVolume (const QVector3D& currentPos,
                                              bool filterEnabled,
                                              const QVector3D& filterCenter,
                                              float filterRadius
                                             )
    {
        if (!filterEnabled)
        {
            return false;   // or false if “no filter → no trails”
        }

        // SAFETY: near origin / core
        if (currentPos.length() < 0.01f)
        {
            return false;
        }

        // A. Horizontal max sensor range
        //if (QVector3D::dotProduct (currentPos - filterCenter, currentPos - filterCenter) > filterRadius * filterRadius)
        if (currentPos.distanceToPoint (filterCenter) > filterRadius)
        {
            return false;
        // (or currentPos.distanceToPoint (filterCenter) > filterRadius)
        }

        // B. Horizon plane: object must be on the outward side of the tangent plane at filterCenter
        const QVector3D toObject = currentPos - filterCenter;
        const QVector3D planeNormal = filterCenter.normalized();  // “up” at sensor

        if (QVector3D::dotProduct (toObject, planeNormal) < -0.0005f)
        {
            std::cout << "--------------------> Missile " << params.m_id << " Below sensor plane <--------------------" << std::endl;
            return false;
        }

        if (!params.m_detected)
        {
            std::cout << "--------------------> Missile " << params.m_id << " Detected <--------------------" << std::endl;
            params.m_detected = true;
        }

        return true;
    }

    void GuidedMissile::addTrailPoint (const QVector3D& pos)
    {
        ACE_GUARD (ACE_Thread_Mutex, mon, m_trailLock);

        if (!params.m_active)
        {
            return;
        }

        m_trail[m_trailHead] = pos;
        m_trailHead = (m_trailHead + 1) % Globe::m_trailCapacity;

        if (m_trailCount < Globe::m_trailCapacity)
        {
            m_trailCount++;
        }
    }

    const QVector3D& GuidedMissile::getTrailPoint (int i) const
    {
        ACE_GUARD_RETURN (ACE_Thread_Mutex, mon, m_trailLock, params.m_currentPos);

        if (m_trailCount == 0 || i < 0 || i >= static_cast<int> (m_trailCount) || Globe::m_trailCapacity <= 0)
        {
            return params.m_currentPos;   // fallback
        }

        return m_trail[i];
    }

    void GuidedMissile::deactivate()
    {
        ACE_GUARD (ACE_Thread_Mutex, mon, m_trailLock);

        params.m_active = false;
        m_trailCount = 0;
        m_trailHead = 0;
    }
} // namespace Objects
