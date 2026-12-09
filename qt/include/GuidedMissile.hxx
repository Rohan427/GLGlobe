#pragma once

#ifndef GUIDEDMISSILE_HXX
#define GUIDEDMISSILE_HXX

#include "BaseEntity.hxx"
#include <QVector3D>
#include <QVector4D>
#include <array>

enum class TargetMode
{
    AVOID_SATELLITES,
    ANTI_SATELLITE_STRIKE
};

namespace Objects
{
    class GuidedMissile : public SimCore::BaseEntity
    {
        Q_OBJECT

        public:
            mutable ACE_Thread_Mutex m_trailLock;

            struct MissileParams
            {
                int loftIdx;
                int m_id;
                float m_axialThrustN;
                float m_attThrustN;
                float m_axialBurnS;
                float m_attBurnS;
                DataObjects::MissileType* missileRef;
                DataObjects::RangeRow launchParamRef;
                size_t m_ssboIndex;
                QVector3D m_currentPos;
                QVector3D m_targetPos;
                QVector4D m_velocity;
                bool m_active = true;
                TargetMode m_mode = TargetMode::ANTI_SATELLITE_STRIKE;
                bool m_detected = false;
                int m_stage;
            };

            // CEP of an ICBM in km (to be consistent with all other math). Can be made a config value later if desired
            static constexpr float CEP = 200.0f; //Measured in km
            static constexpr float MAX_TURN_RATE = 0.0872665; // 0.0523599; // Max turn rate in rad/sec. 0.0174533 = 1 deg/sec
            static constexpr float MAX_BUS_SEC = 10.0f;

            GuidedMissile (int id, size_t ssboIndex, const QVector3D& origin, const QVector3D& target);
            GuidedMissile (int id, size_t ssboIndex, const DataObjects::GpuEntityData& missileData);
            GuidedMissile (const DataObjects::GpuEntityData& missileData, DataObjects::RangeRow launchParms);

            virtual ~GuidedMissile() = default;
            virtual void updatePhysics (DataObjects::GpuEntityData missileData, float deltaTimeSec, bool detected) override;
            void updateVelocity (QVector4D velVector);
            bool isInsideSensorVolume (const QVector3D& currentPos,
                                       bool filterEnabled,
                                       const QVector3D& filterCenter,
                                       float filterRadius
                                      );

            const QVector3D& getTrailPoint (int i) const;
            void deactivate();
            void addTrailPoint (const QVector3D& pos);
            bool updateMissileFromGPU (DataObjects::GpuEntityData& missileData, float currentTimeF);
            QVector3D calcDirection (const QVector3D& startPosKm, const QVector3D& targetKm, float loft);

            virtual QVector3D getPosition() const override
            {
                return params.m_currentPos;
            }

            virtual QString getLabel() const override
            {
                return QString ("MSL-%1").arg (params.m_id);
            }

            // Missile-specific
            int getId() const
            {
                return params.m_id;
            }

            bool isActive() const
            {
                return params.m_active;
            }

            size_t getSsboIndex() const
            {
                return params.m_ssboIndex; 
            }

            void setTargetMode (TargetMode mode)
            {
                params.m_mode = mode;
            }

            TargetMode getTargetMode() const
            {
                return params.m_mode;
            }

            size_t getTrailCount() const
            { 
                return m_trailCount;
            }

            MissileParams* getParamsRef()
            {
                return &params;
            }

            void setMissileIDs (int id, size_t ssboIndex);

        private:
            MissileParams params;

            //int loftIdx;
            //int m_id;
            //float m_axialThrustN;
            //float m_attThrustN;
            //float m_axialBurnS;
            //float m_attBurnS;
            //DataObjects::MissileType* missileRef;
            //DataObjects::RangeRow launchParamRef;
            //size_t m_ssboIndex;
            //QVector3D m_currentPos;
            //QVector3D m_targetPos;
            //QVector4D m_velocity;
            //bool m_active = true;
            //TargetMode m_mode = TargetMode::ANTI_SATELLITE_STRIKE;
            //bool m_detected = false;
            //int m_stage;

            // Cheap trail history (visual only)
            std::vector<QVector3D> m_trail{};
            size_t m_trailHead = 0;
            size_t m_trailCount = 0;
            float m_trailTimer = 0.0f;        // for controlling update rate

            void setMissileRef (int missileTypeID);

            void setLaunchParamRef (DataObjects::RangeRow launchParms);

            void trim (float dt, float& remainingAxialTime,
                       const QVector3D& pos, const QVector3D& vel,
                       const QVector3D& targetECEF
                      );

            bool trim (DataObjects::GpuEntityData& missileData, float currentTimeF);
    };
} // namespace Objects

#endif // GUIDEDMISSILE_HXX
