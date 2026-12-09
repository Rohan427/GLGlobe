#pragma once

#ifndef UTILITY_HXX
#define UTILITY_HXX

#include "Globe.hxx"
#include <random>
#include <QtMath>
#include <QVector3D>
#include <QString>
#include <QDateTime>
#include <QImageReader>
#include <QtMath>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <ace/Thread_Mutex.h>
#include <ace/Guard_T.h>
#include <ace/Log_Msg.h>
#include <atomic>

inline std::atomic<bool> g_shutdownRequested;
inline std::atomic<int>  g_lastSignal;

// Forward declare the proxy function inside the namespace
namespace SimCore
{
    // Globe radius is O(1). Epsilons are dimensionless relative to that scale.

    // Pad / loft: initial speed so normalize(vel) is safe on first boost frames
    // without adding visible motion (≪ typical maxSpeed ~ 1e-3).
    constexpr float kPadSpeed = 1.0e-4f;

    // Two positions treated as the same launch/target (reject self-launch).
    constexpr float kSamePointDistSq = 1.0e-8f;   // (length)^2

    // Tangential component too small to normalize (launch nearly radial toward target).
    constexpr float kMinDownrangeLenSq = 1.0e-12f; // (length)^2

    // Surface spawn: avoid immediate length(pos) <= globeRadius impact.
    constexpr float kSurfaceRadiusScale = 1.002f;

    // tiny value to avoid divide by 0
    constexpr float epsilon = 1e-6f;

    void routeLogToGui (int level, const QString& msg);
}

#define SIM_LOG(level, msg) \
do { \
    QString qmsg = QString(msg); \
    SimCore::routeLogToGui (level, qmsg); \
    ACE_DEBUG ((level, ACE_TEXT("[%T][%M][TID:%t] %s\n"), qmsg.toUtf8().constData())); \
} while (0)

namespace SimCore
{
    class Utility
    {
        public:
            static QVector3D latLonToXYZ (float m_liveOffset, float lat, float lon, float radius)
            {
                float latRad = qDegreesToRadians (lat);
                float lonRad = qDegreesToRadians (lon + m_liveOffset);

                // Matches the North Pole logic: 
                // At lat=90, sin(90)=1, so y = radius. 
                // At lat=0 (equator), sin(0)=0, so y = 0.
                float x = radius * cos (latRad) * sin (lonRad);
                float y = radius * sin (latRad);
                float z = radius * cos (latRad) * cos (lonRad);

                return QVector3D (x, y, z);
            }


            // For Satellites (Radians - faster for 20,000+ objects)
            static QVector3D latLonToXYZRad (float m_liveOffset, float latRad, float lonRad, float radius)
            {
                // Apply your -90 degree offset (converted to radians)
                float offsetRad = qDegreesToRadians (m_liveOffset);
                float adjustedLon = lonRad + offsetRad;

                return QVector3D (radius * cos (latRad) * sin (adjustedLon),
                                  radius * sin (latRad),
                                  radius * cos (latRad) * cos (adjustedLon)
                                 );
            }


            // Cube with normals X, Y, Z, U, V, NX, NY, NZ (8 floats per vertex)
            static float* createNormalCube()
            {
                static float cubeNormalData[] =
                {
                    // Front face
                    -1.0f, -1.0f,  1.0f, 0.0f, 0.0f, 0,0,1,    1.0f, -1.0f,  1.0f, 1.0f, 0.0f, 0,0,1,   1.0f,  1.0f,  1.0f, 1.0f, 1.0f, 0,0,1,
                    -1.0f, -1.0f,  1.0f, 0.0f, 0.0f, 0,0,1,    1.0f,  1.0f,  1.0f, 1.0f, 1.0f, 0,0,1,   -1.0f,  1.0f,  1.0f, 0.0f, 1.0f, 0,0,1,

                    // Back face
                    -1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 0,0,-1,   -1.0f,  1.0f, -1.0f, 1.0f, 1.0f, 0,0,-1,    1.0f,  1.0f, -1.0f, 0.0f, 1.0f, 0,0,-1,
                    -1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 0,0,-1,    1.0f,  1.0f, -1.0f, 0.0f, 1.0f, 0,0,-1,    1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0,0,-1,

                    // Top face
                    -1.0f,  1.0f, -1.0f, 0.0f, 1.0f, 0,1,0,   -1.0f,  1.0f,  1.0f, 0.0f, 0.0f, 0,1,0,    1.0f,  1.0f,  1.0f, 1.0f, 0.0f, 0,1,0,
                    -1.0f,  1.0f, -1.0f, 0.0f, 1.0f, 0,1,0,    1.0f,  1.0f,  1.0f, 1.0f, 0.0f, 0,1,0,    1.0f,  1.0f, -1.0f, 1.0f, 1.0f, 0,1,0,

                    // Bottom face
                    -1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 0,-1,0,    1.0f, -1.0f, -1.0f, 0.0f, 1.0f, 0,-1,0,    1.0f, -1.0f,  1.0f, 0.0f, 0.0f, 0,-1,0,
                    -1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 0,-1,0,    1.0f, -1.0f,  1.0f, 0.0f, 0.0f, 0,-1,0,   -1.0f, -1.0f,  1.0f, 1.0f, 0.0f, 0,-1,0,

                    // Right face
                    1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 1,0,0,     1.0f,  1.0f, -1.0f, 1.0f, 1.0f, 1,0,0,    1.0f,  1.0f,  1.0f, 0.0f, 1.0f, 1,0,0,
                    1.0f, -1.0f, -1.0f, 1.0f, 0.0f, 1,0,0,     1.0f,  1.0f,  1.0f, 0.0f, 1.0f, 1,0,0,    1.0f, -1.0f,  1.0f, 0.0f, 0.0f, 1,0,0,

                    // Left face
                    -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1,0,0,   -1.0f, -1.0f,  1.0f, 1.0f, 0.0f, -1,0,0,   -1.0f,  1.0f,  1.0f, 1.0f, 1.0f, -1,0,0,
                    -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1,0,0,   -1.0f,  1.0f,  1.0f, 1.0f, 1.0f, -1,0,0,   -1.0f,  1.0f, -1.0f, 0.0f, 1.0f, -1,0,0
                };

                return cubeNormalData;
            }


            // X, Y, Z, U, V
            static float* createCube()
            {
                static float cubeData[] =
                {
                    // Front face
                    -1.0f, -1.0f,  1.0f, 0.0f, 0.0f,  1.0f, -1.0f,  1.0f, 1.0f, 0.0f,  1.0f,  1.0f,  1.0f, 1.0f, 1.0f,
                    -1.0f, -1.0f,  1.0f, 0.0f, 0.0f,  1.0f,  1.0f,  1.0f, 1.0f, 1.0f, -1.0f,  1.0f,  1.0f, 0.0f, 1.0f,

                    // Back face
                    -1.0f, -1.0f, -1.0f, 1.0f, 0.0f, -1.0f,  1.0f, -1.0f, 1.0f, 1.0f,  1.0f,  1.0f, -1.0f, 0.0f, 1.0f,
                    -1.0f, -1.0f, -1.0f, 1.0f, 0.0f,  1.0f,  1.0f, -1.0f, 0.0f, 1.0f,  1.0f, -1.0f, -1.0f, 0.0f, 0.0f,

                    // Top face
                    -1.0f,  1.0f, -1.0f, 0.0f, 1.0f, -1.0f,  1.0f,  1.0f, 0.0f, 0.0f,  1.0f,  1.0f,  1.0f, 1.0f, 0.0f,
                    -1.0f,  1.0f, -1.0f, 0.0f, 1.0f,  1.0f,  1.0f,  1.0f, 1.0f, 0.0f,  1.0f,  1.0f, -1.0f, 1.0f, 1.0f,

                    // Bottom face
                    -1.0f, -1.0f, -1.0f, 1.0f, 1.0f,  1.0f, -1.0f, -1.0f, 0.0f, 1.0f,  1.0f, -1.0f,  1.0f, 0.0f, 0.0f,
                    -1.0f, -1.0f, -1.0f, 1.0f, 1.0f,  1.0f, -1.0f,  1.0f, 0.0f, 0.0f, -1.0f, -1.0f,  1.0f, 1.0f, 0.0f,

                    // Right face
                    1.0f, -1.0f, -1.0f, 1.0f, 0.0f,  1.0f,  1.0f, -1.0f, 1.0f, 1.0f,  1.0f,  1.0f,  1.0f, 0.0f, 1.0f,
                    1.0f, -1.0f, -1.0f, 1.0f, 0.0f,  1.0f,  1.0f,  1.0f, 0.0f, 1.0f,  1.0f, -1.0f,  1.0f, 0.0f, 0.0f,

                    // Left face
                    -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1.0f, -1.0f,  1.0f, 1.0f, 0.0f, -1.0f,  1.0f,  1.0f, 1.0f, 1.0f,
                    -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, -1.0f,  1.0f,  1.0f, 1.0f, 1.0f, -1.0f,  1.0f, -1.0f, 0.0f, 1.0f
                };

                return cubeData;
            }


            // Plane X, Y, U, V
            static float* createLargePlane()
            {
                static float data[] =
                { 
                    -1.0, -1.0, 0.0,  0.0, 0.0,
                    1.0, -1.0, 0.0,  1.0, 0.0,
                    1.0,  1.0, 0.0,  1.0, 1.0,
                    -1.0,  1.0, 0.0,  0.0, 1.0 
                };

                return data;
            }


            // Square Geometry (X, Y, U, V)
            static float* createPlane()
            {
                static float data[] = {
                    -0.5, -0.5,  0, 0, 
                    0.5,  -0.5,  1, 0, 
                    0.5,   0.5,  1, 1,
                    -0.5,  0.5,  0, 1
                };

                return data;
            }


            // To test compute shader in pipeline
            static GLuint createDynamicTexture (int w, int h)
            {
                GLuint id;
                glGenTextures (1, &id);
                glBindTexture (GL_TEXTURE_2D, id);

                // REQUIRED for compute shaders: Allocate immutable storage
                // We use GL_RGBA8 to match the image2D layout in the shader
                glTexStorage2D (GL_TEXTURE_2D, 1, GL_RGBA8, w, h);

                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                return id;
            }


            static GLuint createSimpleTexture (int w, int h)
            {
                GLuint id;
                glGenTextures (1, &id);
                glBindTexture (GL_TEXTURE_2D, id);

                std::vector<unsigned char> px (w * h * 4);

                for (int i=0; i<w*h; ++i)
                {
                    int x = i % w, y = i / w;
                    unsigned char c = ((x/32 + y/32) % 2 == 0) ? 255 : 100;
                    px[i*4]=c; px[i*4+1]=0; px[i*4+2]=255-c; px[i*4+3]=255;
                }

                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                return id;
            }


            static GLuint loadTexture (std::array<int, 2>& mapSize, const QString& filePath, const int type = 1)
            {
                if (type < 1)
                {
                    SIM_LOG (LM_CRITICAL, "Invalid texture type");
                    return 0;
                }

                if (filePath == nullptr)
                {
                    SIM_LOG (LM_CRITICAL, "Empty or null texture file path");
                }

                QImageReader reader (filePath);
                
                // Bypass the default 128MB limit for an 8k texture
                reader.setAllocationLimit (1024); 

                if (!reader.canRead())
                {
                    SIM_LOG (LM_CRITICAL, QString ("Cannot read image: %1").arg (reader.errorString()));
                    return 0;
                }

                if (type == 1)
                {
                    // Optional: Downscale during load to stay within ROCm memory stability limits
                    //if (reader.size().width() > 8192)
                    {
                        reader.setScaledSize (QSize (mapSize[0], mapSize[1]));
                    }
                }

                QImage img = reader.read();

                if (img.isNull())
                {
                    SIM_LOG (LM_CRITICAL, QString ("Load failed: %1").arg (reader.errorString().toStdString().c_str()));
                    return 0;
                }
                else
                {
                    SIM_LOG (LM_INFO, QString ("Reading texture file %1").arg (filePath));
                }

                if (type == 1)
                {
                    // Convert to RGBA8888 for GL_RGBA8 compatibility
                    // Use flipped() to move the origin from top-left to bottom-left for OpenGL
                    img = img.convertToFormat (QImage::Format_RGBA8888).flipped (Qt::Horizontal);
                }
                else if (type == 2)
                {
                    img = img.convertToFormat (QImage::Format_RGBA8888);
                }

                GLuint textureID;
                glGenTextures (1, &textureID);
                glBindTexture (GL_TEXTURE_2D, textureID);

                if (type == 1)
                {
                    // Texture parameters for the globe
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                }
                else if (type == 2)
                {
                    // SDF Font Specifics: LINEAR filtering is mandatory for smooth scaling.
                    // We disable Mipmaps for SDF fonts to keep the distance field edges sharp.
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                }

                // Upload to the RX 7800XT
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, 
                              img.width(), img.height(), 0, 
                              GL_RGBA, GL_UNSIGNED_BYTE, img.constBits());

                glGenerateMipmap (GL_TEXTURE_2D);

                return textureID;
            }


            static bool loadTextureFiles (std::array<int, 2>& mapSize)
            {
                for (int i = 0; i < Globe::TextureList.size(); i++)
                {
                    std::map<std::string, QString> texture = Globe::TextureList.at (i);

                    if (texture.empty())
                    {
                        SIM_LOG (LM_CRITICAL, "No map found");
                        return false;
                    }

                    for (const auto& pair : Globe::TextureList.at (i))
                    {
                        // Indexes start at 0, but types start at 1
                        GLuint textureID = loadTexture (mapSize, pair.second, i+1);
                        
                        if (textureID > 0)
                        {
                            Globe::textureMap.insert ({pair.first, textureID});
                        }
                        else
                        {
                            SIM_LOG (LM_CRITICAL, "Fatal error: Texure ID is 0"); 
                            return false;
                        }
                    }
                }

                return true;
            }


            // Thread-safe range randomizer for floating-point values
            static float randomFloat (float min, float max)
            {
                // thread_local ensures each of the 32 worker threads initializes 
                // this engine exactly once on its own core, running 100% lock-free
                static thread_local std::random_device rd;
                static thread_local std::mt19937 generator (rd());
                
                std::uniform_real_distribution<float> distribution (min, max);
                return distribution (generator);
            }


            // Thread-safe range randomizer for standard integer allocations
            static int randomInt (int min, int max)
            {
                static thread_local std::random_device rd;
                static thread_local std::mt19937 generator (rd());
                
                std::uniform_int_distribution<int> distribution (min, max);
                return distribution (generator);
            }


            // High-precision spherical directional unit vector generator
            static QVector3D randomSphericalVector()
            {
                // Uniformly distribute angles across a true 3D spherical shell
                float theta = randomFloat (0.0f, 2.0f * M_PI);
                float phi   = acos (randomFloat (-1.0f, 1.0f));

                return QVector3D (sin (phi) * cos (theta),
                                  sin (phi) * sin (theta),
                                  cos (phi)
                                 );
            }


            /*
            
            */
            static bool initLaunchTables (QString launchTable, QString guidanceTable, DataObjects::MissileCatalog* missileCat)
            {
                bool result = true;

                if (missileCat == nullptr)
                {
                    SIM_LOG (LM_ERROR, "Missile Catalog NULL");

                    return false;
                }

                SIM_LOG (LM_INFO, QString ("Opening Launch Table file: %1").arg (launchTable));

                // Verify file existence and readability before instantiating QFile
                if (!QFileInfo::exists (launchTable))
                {
                    SIM_LOG (LM_ERROR, QString ("CRITICAL: %1 not found")
                             .arg (launchTable)
                            );

                    return false;
                }

                SIM_LOG (LM_INFO, QString ("Opening Launch Table file: %1").arg (guidanceTable));

                if (!QFileInfo::exists (guidanceTable))
                {
                    SIM_LOG (LM_ERROR, QString ("CRITICAL: %1 not found")
                             .arg (guidanceTable)
                            );

                    return false;
                }

                // Safe instantiation
                QFile missileFile (launchTable);
                QFile guidanceFile (guidanceTable);

                if (!missileFile.open (QIODevice::ReadOnly | QIODevice::Text))
                {
                    SIM_LOG (LM_ERROR, QString ("ERROR: Could not open %1. Reason: %2")
                             .arg (launchTable)
                             .arg (missileFile.errorString())
                            );

                    return false;
                }

                if (!guidanceFile.open (QIODevice::ReadOnly | QIODevice::Text))
                {
                    SIM_LOG (LM_ERROR, QString ("ERROR: Could not open %1. Reason: %2")
                             .arg (guidanceTable)
                             .arg (guidanceFile.errorString())
                            );

                    return false;
                }

                SIM_LOG (LM_INFO, "Successfully opened " + launchTable);

                QTextStream missileIn (&missileFile);
                QTextStream guidanceIn (&guidanceFile);

                // Skip header line
                if (!missileIn.atEnd())
                {
                    missileIn.readLine();
                }

                SIM_LOG (LM_INFO, "Parsing missiles from " + launchTable);

                int mType = 0;
                int missilelineNumber = 0;
                int guidanceLineNumber = 0; 
                DataObjects::MissileType newMissile;

                QStringList fields;
                QStringList missileTypeString;

                QString endToken;
                QString currentToken;
                QString line;

                while (!missileIn.atEnd())
                {
                    line = missileIn.readLine().remove ('"');

                    // Trim and Ignore blank lines
                    if (!line.trimmed().isEmpty())
                    {
                        // Skip comment lines
                        if (!line.startsWith ('#'))
                        {
                            // Every line begins with a missile type string
                            if (line.startsWith ('I') || line.startsWith ('G'))
                            {
                                fields = line.split (","); // Use ';' if the CSV uses semicolons
                                missileTypeString = fields[0].trimmed().split (":");

                                // Create new missile struct
                                newMissile = DataObjects::MissileType();
                                
                                // Set missile type
                                if (missileTypeString[0] == "ICBM")
                                {
                                    if (missileTypeString[1] == "LGM_30G")
                                    {
                                        newMissile.type = static_cast<int> (DataObjects::ICBM_Type::LGM_30G);
                                        newMissile.name = missileTypeString[1];
                                        mType = static_cast<int> (DataObjects::ICBM_Type::LGM_30G);
                                    }

                                    endToken = "ICBM_END";
                                    currentToken = "ICBM";
                                }
                                else if (missileTypeString[0] == "GBI")
                                {
                                    endToken = "GBI_END";
                                    currentToken = "GBI";
                                }
                                else
                                {
                                    SIM_LOG (LM_ERROR, QString ("Error parsing line %1 in file %2")
                                             .arg (missilelineNumber)
                                             .arg (launchTable)
                                            );

                                    missileFile.close();
                                    guidanceFile.close();
                                    return false;
                                }

                                while (currentToken != endToken)
                                {
#if DEBUG
                                    SIM_LOG (LM_INFO, QString ("  Parsing new missile"));
#endif
                                    // Skip comment lines
                                    if (!line.startsWith ('#'))
                                    {
#if DEBUG
                                        SIM_LOG (LM_INFO, QString ("    Parsing missile entries %1, %2")
                                                                   .arg (missilelineNumber)
                                                                   .arg (fields.size())
                                                );
#endif
                                        // First line should begin with "maxMass" after the missile type, and have a size of 5
                                        if (fields.size() == 5 || !fields[1].isEmpty())
                                        {
#if DEBUG
                                            SIM_LOG (LM_INFO, QString ("    Parsing missile data %1").arg (missilelineNumber));
#endif
                                            newMissile.initalMass_kg = fields[1].toFloat();
                                            newMissile.maxAlt_km = fields[2].toFloat();
                                            newMissile.maxSpd_kms = fields[3].toFloat();
                                            newMissile.payload_kg = fields[4].toFloat();
#if DEBUG
                                            SIM_LOG (LM_INFO,
                                                     QString ("    New Missile %1:\n %2\n %3\n %4\n %5\n %6\n")
                                                     .arg (newMissile.name)
                                                     .arg (newMissile.type)
                                                     .arg (newMissile.initalMass_kg)
                                                     .arg (newMissile.maxAlt_km)
                                                     .arg (newMissile.maxSpd_kms)
                                                     .arg (newMissile.payload_kg)
                                                    );
#endif
                                        }
                                        //Remaining lines should have a null "maxMass" and size of 13
                                        else if (fields.size() == 14 || fields[1].isEmpty())
                                        {
#if DEBUG
                                            SIM_LOG (LM_INFO, QString ("    Parsing range entries %1").arg (missilelineNumber));
#endif
                                            DataObjects::RangeRow range;
                                            range.range_km = fields[5].toFloat();
                                            range.burnScale = fields[6].toFloat();
                                            range.loft[0] = fields[7].toFloat();
                                            range.loft[1] = fields[8].toFloat();
                                            range.loft[2] = fields[9].toFloat();
                                            range.steer[0] = fields[10].toFloat();
                                            range.steer[1] = fields[11].toFloat();
                                            range.steer[2] = fields[12].toFloat();
                                            newMissile.mirvs = fields[13].toFloat();

                                            newMissile.rangeTable.push_back (range);

                                            int index = newMissile.rangeTable.size() - 1;

#if DEBUG
                                            SIM_LOG (LM_INFO, QString ("    Range table %1:\n    RG %2\n    BS %3\n    L1 %4\n    L2 %5\n    L3 %6\n    S1 %7\n    S2 %8\n    S3 %9")
                                                                       .arg (newMissile.rangeTable.at (index).range_km)
                                                                       .arg (newMissile.rangeTable.at (index).burnScale)
                                                                       .arg (newMissile.rangeTable.at (index).loft[0])
                                                                       .arg (newMissile.rangeTable.at (index).loft[1])
                                                                       .arg (newMissile.rangeTable.at (index).loft[2])
                                                                       .arg (newMissile.rangeTable.at (index).steer[0])
                                                                       .arg (newMissile.rangeTable.at (index).steer[1])
                                                                       .arg (newMissile.rangeTable.at (index).steer[2])
                                                                       .arg (newMissile.rangeTable.size())
                                                    );
#endif
                                        }
                                        else
                                        {
                                            SIM_LOG (LM_ERROR,
                                                     QString ("Error parsing line %1 in file %2, maxMass field null")
                                                              .arg (missilelineNumber)
                                                              .arg (launchTable)
                                                    );

                                            missileFile.close();
                                            guidanceFile.close();
                                            return false;
                                        }
                                    }
                                    //else
                                    //{
                                    //    SIM_LOG (LM_INFO, QString ("    Line %1 is a comment").arg (missilelineNumber));
                                    //}

                                    line = missileIn.readLine().remove ('"');
                                    missilelineNumber++;
                                    fields = line.split (",");
                                    missileTypeString = fields[0].trimmed().split (":");
                                    currentToken = missileTypeString[0];
                                } // END WHILE: while (currentToken != endToken)

                                missileCat->addMissileType (newMissile);

                                size_t index = missileCat->getNumMissiles() - 1;

#if DEBUG
                                SIM_LOG (LM_INFO, QString ("    Cat type:\n    %1:\n    %2\n    %3\n    %4\n    %5\n    %^")
                                         .arg (missileCat->getMissile (index)->type)
                                         .arg (missileCat->getMissile (index)->name)
                                         .arg (missileCat->getMissile (index)->initalMass_kg)
                                         .arg (missileCat->getMissile (index)->maxAlt_km)
                                         .arg (missileCat->getMissile (index)->maxSpd_kms)
                                         .arg (missileCat->getMissile (index)->payload_kg)
                                        );

                                SIM_LOG (LM_INFO, QString ("    Cat table %1:\n    %2\n    %3\n    %4\n    %5\n    %6\n    %7\n    %8")
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).range_km)
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).burnScale)
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).loft[0])
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).loft[1])
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).loft[2])
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).steer[0])
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).steer[1])
                                         .arg (missileCat->getMissile (index)->rangeTable.at (0).steer[2])
                                        );
#endif
                            }
                            else
                            {
#if DEBUG
                                SIM_LOG (LM_ERROR, QString ("Invalid line start at line %1").arg (missilelineNumber));
#endif
                            }
                        } // END IF: if (!line.startsWith ('#'))
                        else
                        {
#if DEBUG
                            SIM_LOG (LM_ERROR, QString ("  Line %1 is a comment").arg (missilelineNumber));
#endif
                            missilelineNumber++;
                        }
                        // Contiune to next line
                    } // END IF-ELSE: if (!line.trimmed().isEmpty())
                    else
                    {
#if DEBUG
                        SIM_LOG (LM_ERROR, QString ("  Line %1 is blank").arg (missilelineNumber));
#endif
                        missilelineNumber++;
                    }
                    // Continue to next line
                } // END WHILE: while (!missileIn.atEnd())

                missileFile.close();

                missileCat->rebuildIndex();



                SIM_LOG (LM_INFO, "Parsing stages from " + guidanceTable);

                endToken = "";
                DataObjects::MissileType* missilePtr;                

                while (!guidanceIn.atEnd())
                {
#if DEBUG
                    SIM_LOG (LM_INFO, QString ("  Reading range entry %1").arg (guidanceLineNumber));
#endif
                    line = guidanceIn.readLine().remove ('"');
                    guidanceLineNumber++;

                    // Trim and Ignore blank lines
                    if (!line.trimmed().isEmpty())
                    {
#if DEBUG
                        SIM_LOG (LM_INFO, QString ("    Parsing range entry %1").arg (guidanceLineNumber));
#endif
                        // Skip comment lines
                        if (!line.startsWith ('#'))
                        {
                            // Every line begins with a missile type string
                            if (line.startsWith ('I') || line.startsWith ('G'))
                            {
                                fields = line.split (","); // Use ';' if your CSV uses semicolons
                                missileTypeString = fields[0].trimmed().split (":");

                                // Check if we hit the end of the missile definition
                                currentToken = missileTypeString[0];

                                if (currentToken != endToken)
                                {
                                    // Set missile type
                                    if (missileTypeString[0] == "ICBM")
                                    {
                                        if (missileTypeString[1] == "LGM_30G")
                                        {
                                            if (missilePtr == nullptr || missilePtr->type != static_cast<int> (DataObjects::ICBM_Type::LGM_30G))
                                            {
                                                SIM_LOG (LM_INFO, QString ("    Search for missile %1").arg (static_cast<int> (DataObjects::ICBM_Type::LGM_30G)));
                                                missilePtr = missileCat->find (static_cast<int> (DataObjects::ICBM_Type::LGM_30G));
                                            }
                                        }

                                        endToken = "ICBM_END";
                                        currentToken = "ICBM";
                                    }
                                    else if (missileTypeString[0] == "GBI")
                                    {
                                        if (missileTypeString[1] == "THAAD")
                                        {
                                            if (missilePtr == nullptr || missilePtr->type != static_cast<int> (DataObjects::GBI_TYPE::THAAD))
                                            {
                                                missilePtr = missileCat->find (static_cast<int> (DataObjects::GBI_TYPE::THAAD));
                                            }
                                        }

                                        endToken = "GBI_END";
                                        currentToken = "GBI";
                                    }
                                    else
                                    {
                                        SIM_LOG (LM_ERROR, QString ("  Error parsing line %1 in file %2:\n    %3")
                                                 .arg (guidanceLineNumber)
                                                 .arg (guidanceTable)
                                                 .arg (line)
                                                );

                                        guidanceFile.close();
                                        return false;
                                    }
                                    
                                    if (missilePtr != nullptr)
                                    {
                                        // Parse fields and add to stage vector
                                        // All non-comment lines should begin with index number after the missile type, and have a size of 5
#if DEBUG
                                        SIM_LOG (LM_INFO, QString ("    Parsing fields on line %1:\n    %3")
                                                 .arg (guidanceLineNumber)
                                                 .arg (line)
                                                );
#endif
                                        if (fields.size() == 6 || !fields[1].isEmpty())
                                        {
                                            bool ok;
                                            int index = fields[1].toInt (&ok);
#if DDEBUG
                                            SIM_LOG (LM_INFO, QString ("    Filling Stages"));
#endif
                                            if (ok)
                                            {
                                                missilePtr->stages[index].thrust_N = fields[2].toFloat();
                                                missilePtr->stages[index].burn_s = fields[3].toFloat();
                                                missilePtr->stages[index].tank_kg = fields[4].toFloat();
                                                missilePtr->stages[index].flow_kgs = fields[5].toFloat();
                                            }
                                            else
                                            {
                                                SIM_LOG (LM_ERROR,
                                                         QString ("  Error parsing line %1 in file %2, stage index invalid")
                                                         .arg (guidanceLineNumber)
                                                         .arg (launchTable)
                                                        );

                                                guidanceFile.close();
                                                return false;
                                            }
                                        }
                                        else
                                        {
                                            SIM_LOG (LM_ERROR,
                                                     QString ("  Error parsing line %1 in file %2, stage field null")
                                                     .arg (guidanceLineNumber)
                                                     .arg (launchTable)
                                                    );

                                            guidanceFile.close();
                                            return false;
                                        }
                                    }
                                    else
                                    {
                                        SIM_LOG (LM_ERROR,
                                                 QString ("Missile not found")
                                                 .arg (guidanceLineNumber)
                                                 .arg (launchTable)
                                                );

                                        guidanceFile.close();
                                        return false;
                                    }
                                }
                                else
                                {
                                    endToken = "";
                                } // END IF-ELSE: if ((endToken != "") && (currentToken != endToken))
                            }
                            else
                            {
                                SIM_LOG (LM_ERROR, QString ("  Invalid line start at line %1").arg (guidanceLineNumber));
                            }
                        } 
                        //else
                        //{
                        //    SIM_LOG (LM_INFO, QString ("    Line %1 is a comment").arg (guidanceLineNumber));
                        //} // END IF-ELSE: if (!line.startsWith ('#'))
                        // Contiune to next line
                    } // END IF-ELSE: if (!line.trimmed().isEmpty())
                    // Continue to next line
                } // END WHILE: while (!missileIn.atEnd())

                SIM_LOG (LM_INFO, QString ("Loaded %1 missiles.").arg (missileCat->getNumMissiles()));

                guidanceFile.close();

                return true;
            }
    };
} // namspace Utility

#endif // UTILITY_HXX
