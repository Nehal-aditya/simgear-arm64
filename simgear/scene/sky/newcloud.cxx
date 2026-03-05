// Voxel cloud class
// SPDX-FileCopyrightText: 2025 Stuart Buchanan (stuart13@gmail.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef HAVE_CONFIG_H
#  include <simgear_config.h>
#endif

#include <osgDB/ReadFile>
#include <osgDB/FileUtils>
#include <osgUtil/PerlinNoise>

#include <simgear/compiler.h>

#include <simgear/misc/sg_path.hxx>
#include <simgear/props/props.hxx>
#include <simgear/scene/util/SGReaderWriterOptions.hxx>
#include <simgear/scene/util/SGImageUtils.hxx>
#include <3rdparty/thinks_fmm/fast_marching_method.hpp>

#include "newcloud.hxx"

using namespace simgear;
using namespace osg;
using namespace std;

namespace fmm = thinks::fast_marching_method;

SGVoxelCloud* SGVoxelCloud::buildCloud(const string name, const SGPropertyNode *cld_def, mt* s, const simgear::SGReaderWriterOptions *options) {

    simgear::PropertyList detailedTextures = cld_def->getChildren("voxel-texture");

    if (detailedTextures.size() > 0) {
        // If any textures are defined, then we'll assume it's a texture-based cloud
        return new SGVoxelTextureCloud(name, cld_def, s, options);
    }

    if (cld_def->getFloatValue("coverage", 0.0) > 0.0) {
        // Some coverage value indicates that this is Layer definition
        return new SGVoxelLayerCloud(name, cld_def, s, cld_def->getFloatValue("coverage-norm", 0.5), cld_def->getFloatValue("thickness-m", 400.0));
    }

    // Fall back to texture based cloud - default property values will ensures something is generated.
    return new SGVoxelTextureCloud(name, cld_def, s, options);
}

SGVoxelTextureCloud::SGVoxelTextureCloud(const string name, const SGPropertyNode *cld_def, mt* s, const simgear::SGReaderWriterOptions *options) :
    _name(name),
    _seed(s),
    _options(options)
{
    _reflectX = mt_rand(_seed) > 0.5;
    _reflectY = mt_rand(_seed) > 0.5;

    simgear::PropertyList detailedTextures = cld_def->getChildren("voxel-texture");

    const unsigned int cloudListSize = (unsigned int) detailedTextures.size();
    if (cloudListSize == 0) {
        _voxelTextureFile = "Textures/Sky/cu.medium.voxels.png";
        SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Unable to find voxel-texture for cloud definition " << _name << " " << cld_def->getPath());        
    } else {
        const unsigned int idx = mt_rand32(_seed) % cloudListSize;
        _voxelTextureFile = detailedTextures[idx]->getStringValue();
        SG_LOG(SG_ENVIRONMENT, SG_DEBUG, "Selected " << _voxelTextureFile << " for cloud definition " << _name << " " << cld_def->getPath());
    }
}

SGVoxelTextureCloud::~SGVoxelTextureCloud() {
}

void SGVoxelTextureCloud::copySubImage(const osg::Image* srcImage, int src_s, int src_t, int width, int height,
                 osg::Image* destImage, int dest_s, int dest_t) const
{
    for(int row = 0; row<height; ++row)
    {
        const unsigned char* srcData = srcImage->data(src_s, src_t+row, 0);
        unsigned char* destData = destImage->data(dest_s, dest_t+row, 0);
        memcpy(destData, srcData, (width*destImage->getPixelSizeInBits())/8);
    }
}

const osg::ref_ptr<osg::Image> SGVoxelTextureCloud::getDetailedCloud() const {
    {
        const std::lock_guard<std::shared_mutex> lock_shared(SGVoxelTextureCloud::_voxelImageCacheMutex); // Share lock the mutex for this scope    
        if (SGVoxelTextureCloud::_detailedVoxelImageCache.contains(_voxelTextureFile)) return SGVoxelTextureCloud::_detailedVoxelImageCache[_voxelTextureFile];
    }

    osg::ref_ptr<osg::Image> voxelImage2D = osgDB::readRefImageFile(_voxelTextureFile, _options);    

    if (voxelImage2D == nullptr) {
        SG_LOG(SG_ALL, SG_ALERT, "Unable to load cloud voxel image file " << _voxelTextureFile);
        return nullptr;
    }

    osg::ref_ptr<osg::Image> img = generateCloud(voxelImage2D);

    {
        const std::lock_guard<std::shared_mutex> lock(SGVoxelTextureCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
        SG_LOG(SG_ENVIRONMENT, SG_DEBUG, "Adding cloud voxel image file to cache " << _voxelTextureFile << " " << SGVoxelTextureCloud::_detailedVoxelImageCache.size());
        auto [it, inserted] = SGVoxelTextureCloud::_detailedVoxelImageCache.try_emplace(_voxelTextureFile, img);

        if (!inserted) {
            // Another thread beat us to it — use their result and discard ours
            return it->second;
        }        
    }

    return img;
}

const osg::ref_ptr<osg::Image> SGVoxelTextureCloud::getRoughCloud() const {

    osg::ref_ptr<osg::Image> detailedImage = nullptr;

    {
        const std::lock_guard<std::shared_mutex> lock_shared(SGVoxelTextureCloud::_voxelImageCacheMutex); // Share lock the mutex for this scope    

        // Return the cached rough voxel image if available.
        if (SGVoxelTextureCloud::_roughVoxelImageCache.contains(_voxelTextureFile)) return SGVoxelTextureCloud::_roughVoxelImageCache.at(_voxelTextureFile);

        // Otherwise check if we already have the detailed one.
        if (SGVoxelTextureCloud::_detailedVoxelImageCache.contains(_voxelTextureFile)) detailedImage = SGVoxelTextureCloud::_detailedVoxelImageCache.at(_voxelTextureFile);
    }

    if (detailedImage == nullptr) {
        // No detailed image either, so read it
        osg::ref_ptr<osg::Image> voxelImage2D = osgDB::readRefImageFile(_voxelTextureFile, _options);        

        if (voxelImage2D == nullptr) {
            SG_LOG(SG_ALL, SG_ALERT, "Unable to load cloud voxel image file " << _voxelTextureFile);
            return nullptr;
        }

        // And generate and push into cache
        detailedImage = generateCloud(voxelImage2D);
        {
            const std::lock_guard<std::shared_mutex> lock(SGVoxelTextureCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
            SGVoxelTextureCloud::_detailedVoxelImageCache[_voxelTextureFile] = detailedImage;
        }
    }

    // Now scale to the required dimensions
    osg::ref_ptr<osg::Image> roughImage = ImageUtils::cloneImage(detailedImage);
    roughImage->scaleImage(detailedImage->s() / _roughVoxelScale, detailedImage->t() / _roughVoxelScale, detailedImage->r() / _roughVoxelScale);

    {
        // Put into the cache for the future
        const std::lock_guard<std::shared_mutex> lock(SGVoxelTextureCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
        auto [it, inserted] = SGVoxelTextureCloud::_roughVoxelImageCache.try_emplace(_voxelTextureFile, roughImage);

        if (!inserted) {
            // Another thread beat us to it — use their result and discard ours
            return it->second;
        }        
    }

    return roughImage;
}


osg::ref_ptr<osg::Image> SGVoxelTextureCloud::generateCloud(osg::ref_ptr<osg::Image> voxelImage2D) const {    
    osg::ref_ptr<osg::Image> voxelImage = new osg::Image;
    int size = voxelImage2D->t();
    int depth = voxelImage2D->s() / voxelImage2D->t();

    // For our dimension profile below to work, we need a voxel space that has 0 values on all the borders.
    // To ensure this, we pad the 3D voxel image by one voxel on each border.
    voxelImage->allocateImage(size +2, size+2, depth+2, voxelImage2D->getPixelFormat(), voxelImage2D->getDataType());
    for (int i = 0; i < voxelImage->s(); ++i) {
        for (int j = 0; j < voxelImage->t(); ++j) {
            for (int k = 0; k < voxelImage->r(); ++k) {
                voxelImage->setColor(osg::Vec4f(0.0f,0.0f,0.0f,0.0f), i,j,k);
            }
        }
    }

    for (int i = 0; i < depth; ++i) {
        osg::ref_ptr<osg::Image> subimage = new osg::Image;
        subimage->allocateImage(size, size, 1,
                                voxelImage2D->getPixelFormat(), voxelImage2D->getDataType());
        copySubImage(voxelImage2D, size * i, 0, size, size, subimage.get(), 0, 0);

        // Copy into the _voxelImage offset by 1 in each dimension which builds the required border.
        voxelImage->copySubImage(1, 1, i+1, subimage.get());
    }

    voxelImage->setInternalTextureFormat(voxelImage2D->getInternalTextureFormat());
    voxelImage->setName(voxelImage2D->getName());

    // Now generate the dimensional profile in the r channel by generating an SDF
    vector<std::array<int, 3>> cloudBoundaryIndices;
    vector<float> cloudBoundaryDistances;

    for (int i = 0; i < voxelImage->s(); ++i) {
        for (int j = 0; j < voxelImage->t(); ++j) {
            for (int k = 0; k < voxelImage->r(); ++k) {

                if (voxelImage->getColor(i,j,k).b() == 0.0f) {
                    cloudBoundaryIndices.push_back(std::array<int, 3>{{i, j, k}});
                    cloudBoundaryDistances.push_back(0.0f);
                }
            }
        }
    }

    try {
        // The aim of the dimension profile is to provide a positive gradient towards the centre of the cloud.
        // It's not critical that this goes right to the centre.
        auto gridSize = std::array<size_t, 3>{{(size_t) voxelImage->s(), (size_t) voxelImage->t(), (size_t)  voxelImage->r()}};
        auto sdf = fmm::SignedArrivalTime(
            gridSize,
            cloudBoundaryIndices,
            cloudBoundaryDistances,
            fmm::DistanceSolver<float, 3>(1.0));

        // The SDF is now calculated, so write it back to the voxel data.
        // The Voxel layout is as follows
        // 0 .r - Dimension.  This is a positive gradient with 1.0 at the center of the cloud, and 0.0 at the edge
        // 1 .g - Type.  From wispy (0.0) to billowy (1.0)
        // 2 .b - Density.  0.0 is no cloud density, 1.0 is fully opaque density.  Use this to determine if there is any cloud at this location.
        // 3 .a - Signed Distance Field in UV space.  The maximum radius sphere centered on this point that doesn't contain any cloud density.  
        //        Used for adaptive ray marching.  Negative values represent areas inside the cloud.

        std::size_t idx = 0;
        for (auto k = 0; k < voxelImage->r(); ++k) {
            for (auto j = 0; j < voxelImage->t(); ++j) {
                for (auto i = 0; i < voxelImage->s(); ++i) {

                    // ffm values are < 0.0f as we are inside the boundary, and are the number of voxels to the edge of the cloud.
                    // We want a gradient where 0.0 is at the edge and 1.0 is in the centre, with approximately 3 voxels of distance from
                    // the edge to what we will consider the center.
                    float s = 0.3f * sdf[idx++];
                    float distance = std::min(abs(s), 1.0f);

                    //std::cout << std::setw(6) << std::fixed << std::setprecision(4) << s << " ";
                    osg::Vec4f c = voxelImage->getColor(i,j,k);      
                    if (c[2] > 0.0f) {
                        // Write out the dimension profile from the calculation
                        c[0] = distance;
                        c[3] = -1.0f;  // -ve SDF inside clouds
                        voxelImage->setColor(c, i,j,k);
                    }
                }
                //std::cout << "\n";
            }
            //std::cout << "\n\n";
        }  
    }  
    catch (const std::exception& e) {
        // The fmm may throw exceptions if it is unable to generate an SDF.  Given that 
        // our data has a random element, this is insufficient reason to terminate FlightGear,
        // so we will simply log this.
        SG_LOG(SG_ENVIRONMENT, SG_DEV_ALERT, "Cloud Fast Marching Method to generate dimension field  for voxel texture " << voxelImage->getName() << " and threw exception: '" << e.what() << "'. Ignoring.  Cloud rendering will be impacted");
    } 

    return voxelImage;
}

// Place a set of cloudVoxels within a particular voxelField
int SGVoxelTextureCloud::addCloudToVoxelField(osg::ref_ptr<osg::Image> voxelField, osg::ref_ptr<osg::Image> cloudVoxels, float voxelSize, osg::Vec3f p) const {

    const float SDFMin = 1.0f / (float) voxelField->s();
    const float halfWidthM = 0.5f * voxelSize * (float) voxelField->s();

    // Determine where to place the origin in the voxel space.
    int x = (int) ((p.x() + halfWidthM) / voxelSize) - cloudVoxels->s() / 2;
    int y = (int) ((p.y() + halfWidthM) / voxelSize)- cloudVoxels->t() / 2;
    int z = (int) (p.z() / voxelSize);

    SG_LOG(SG_ENVIRONMENT, SG_DEBUG, "Cloud " << cloudVoxels->getName() << " : " << cloudVoxels->s() << "x" << cloudVoxels->t() << "x" << cloudVoxels->r() << " - " << "," << z);    

    for (int k = 0; k < cloudVoxels->r(); ++k) {
        for (int j = 0; j < cloudVoxels->t(); ++j) {
            for (int i = 0; i < cloudVoxels->s(); ++i) {
                int px = i + x;
                int py = j + y;
                int pz = k + z;

                if (px < 0 || py < 0 || pz < 0) continue;
                if (px > voxelField->s() - 1 || py > voxelField->t() - 1 || pz > voxelField->r() - 1) continue;

                // Produce variant clouds by optionally reflecting the cloud in the X and/or Y axis.  For simplicity we can just
                // do this with a simple coordinate transformation.
                int ii = _reflectX ? cloudVoxels->s() - i - 1 : i;
                int jj = _reflectY ? cloudVoxels->t() - j - 1 : j;

                const osg::Vec4f cloudV = cloudVoxels->getColor(ii, jj, k);
                if (cloudV[2] > 0.0f) {
                    const osg::Vec4f currentV = voxelField->getColor(px, py, pz);
                    // When merging with the existing voxel data we want to take the 
                    // maximum Dimension, maximum Type, maximum density and minimum SDF (as the SDF in clouds is negative).
                    const osg::Vec4f newV = osg::Vec4f(std::max(cloudV[0], currentV[0]),
                                                    std::max(cloudV[1], currentV[1]),
                                                    std::max(cloudV[2], currentV[2]),
                                                    -SDFMin);
                    voxelField->setColor(newV, px, py, pz);
                }
            }
        }
    }

    return z + cloudVoxels->r() -1;
}

int SGVoxelTextureCloud::addCloudToDetailedVoxelField(osg::ref_ptr<osg::Image> voxelField, float voxelSize, osg::Vec3f p) const { return addCloudToVoxelField(voxelField, getDetailedCloud(), voxelSize, p); }
int SGVoxelTextureCloud::addCloudToRoughVoxelField(osg::ref_ptr<osg::Image> voxelField, float voxelSize, osg::Vec3f p) const { return addCloudToVoxelField(voxelField, getRoughCloud(), voxelSize, p); }


SGVoxelLayerCloud::SGVoxelLayerCloud(string name, const SGPropertyNode *cld_def, mt* s, float coverage, float thicknessM) :
    _name(name),
    _seed(s),
    _coverage(coverage),
    _thicknessM(thicknessM)
{
    _minDensity = cld_def->getFloatValue("min-density-norm", 0.5);
    _maxDensity = cld_def->getFloatValue("max-density-norm", 0.5);
    _minType    = cld_def->getFloatValue("min-type-norm", 0.5);
    _maxType    = cld_def->getFloatValue("max-type-norm", 0.5);

    _perlinNoiseFrequency  = cld_def->getIntValue("perlin-noise-frequency", 4);
    _perlinAlpha = cld_def->getFloatValue("perlin-alpha", 0.7);
    _perlinBeta = cld_def->getFloatValue("perlin-beta", 2.5);
    _perlinN = cld_def->getIntValue("perlin-n", 4);;
}

SGVoxelLayerCloud::~SGVoxelLayerCloud() {
}

int SGVoxelLayerCloud::addCloudToDetailedVoxelField(osg::ref_ptr<osg::Image> voxelField, float voxelSize, osg::Vec3f p) const { return addCloudToVoxelField(voxelField, voxelSize, p); }
int SGVoxelLayerCloud::addCloudToRoughVoxelField(osg::ref_ptr<osg::Image> voxelField, float voxelSize, osg::Vec3f p) const { return addCloudToVoxelField(voxelField, voxelSize, p); }

int SGVoxelLayerCloud::addCloudToVoxelField(osg::ref_ptr<osg::Image> voxelField, float voxelSize, osg::Vec3f p) const {

    const float SDFMin = 1.0f / (float) voxelField->s();

    // Generate a cloud layer covering the entire voxel field
    float cloudTopM    = (p.z() + _thicknessM);
    float cloudBaseM   =  p.z();
    
    int cloudBaseIdx   = (int) std::floor(cloudBaseM / voxelSize);
    int cloudTopIdx    = (int) std::ceil(cloudTopM / voxelSize);

    // Ensure we are generating some clouds
    cloudTopIdx = std::max(cloudTopIdx, cloudBaseIdx + 1);

    float cloudCenterM = float(cloudTopIdx + cloudBaseIdx) * 0.5f * voxelSize;

    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Layer base in meters " << cloudBaseM << "m, center " << cloudCenterM << "m top " << cloudTopM);
    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Layer base in voxels " << cloudBaseIdx << ", center " << (cloudCenterM / voxelSize) << " top " << cloudTopIdx);

    // Generate some perlin noise 
    osgUtil::PerlinNoise perlinNoise = osgUtil::PerlinNoise();
    perlinNoise.SetNoiseFrequency(_perlinNoiseFrequency);

    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Generating Cloud layer for " << _name << " of depth " << (cloudTopIdx - cloudBaseIdx) << " with Perlin noise parameters freq: " << _perlinNoiseFrequency << " alpha:" << _perlinAlpha << " beta:" << _perlinBeta << " n:" << _perlinN);

    // For the Dimension generation via FMM below
    vector<std::array<int, 3>> cloudBoundaryIndices;
    vector<float> cloudBoundaryDistances;

    for (int k = cloudBaseIdx; k < cloudTopIdx + 1; ++k) {
        for (int j = 0; j < voxelField->t(); ++j) {
            for (int i = 0; i < voxelField->s(); ++i) {

                double x = (double) i / (double) voxelField->s();
                double y = (double) j / (double) voxelField->t();

                // Minimal variation in z axis to minimizing different layers of voxels occluding the clear space.
                // Recall that coverage is effectively a 2D view of the sky rather than a distributed density across a
                // 3D space.
                double z = 0.1 * ((double) k) / (double) voxelField->r(); 
                float coverage = (float) perlinNoise.PerlinNoise3D(x, y, z, _perlinAlpha, _perlinBeta, _perlinN);

                // Perlin noise is in range [-1.0, 1.0], whereas we want range [0.0, 1.0]
                coverage = 0.5 * (coverage + 1.0);

                if (coverage < _coverage) {
                    // The Voxel layout is as follows
                    // 0 .r - Dimension.  This is a positive gradient with 1.0 at the center of the cloud, and 0.0 at the edge.  This is calculated later
                    // 1 .g - Type.  From wispy (0.0) to billowy (1.0)
                    // 2 .b - Density.  0.0 is no cloud density, 1.0 is fully opaque density.  Use this to determine if there is any cloud at this location.
                    // 3 .a - Signed Distance Field in UV space.  The maximum radius sphere centered on this point that doesn't contain any cloud density.  
                    //        Used for adaptive ray marching.  Negative values represent areas inside the cloud.
                    float type = _minType + (1.0 - coverage) * (_maxType - _minType);
                    float density = _minDensity + (1.0 - coverage) * (_maxDensity - _minDensity);
                    const osg::Vec4f currentV = voxelField->getColor(i, j, k);

                    // When merging with the existing voxel data we want to take the 
                    // maximum Type, maximum density and minimum SDF (as the SDF in clouds is negative).
                    const osg::Vec4f newV = osg::Vec4f(0.0f,
                                                    std::max(type, currentV[1]),
                                                    std::max(density, currentV[2]),
                                                    -SDFMin);
                    voxelField->setColor(newV, i, j, k);
                } else {
                    // Not cloud density from this layer, so set the known values for the dimension field
                    // generation below.  In future we may have to handle mixtures of layers and texture-voxel clouds                    
                    // Offset by 1 to allow generation of a clear border below
                    cloudBoundaryIndices.push_back(std::array<int, 3>{{i+1, j+1, k+1}});
                    cloudBoundaryDistances.push_back(0.0f);
                }
            }
        }
    }

    // Generate a clear border for the FFM to generate an SDF.  Rather than do the complete voxel space,
    // we can restrict it to the vertical layers just around the cloud.  Note that the indexes here are
    // offset by one compared with the voxelField.
    for (int k = cloudBaseIdx; k < cloudTopIdx + 3; ++k) {
        for (int j = 0; j < voxelField->t() + 2; ++j) {
            for (int i = 0; i < voxelField->s() + 2; ++i) {
                if ((i==0) || (j==0) || (k == cloudBaseIdx) || 
                    (i == voxelField->s() +1) || (j == voxelField->t() +1) || (k == cloudTopIdx +2)) {
                    cloudBoundaryIndices.push_back(std::array<int, 3>{{i, j, k}});
                    cloudBoundaryDistances.push_back(0.0f);
                }
            }
        }
    }
    
    try {
        // The aim of the dimension profile is to provide a positive gradient towards the centre of the cloud.
        // It's not critical that this goes right to the centre.
        auto gridSize = std::array<size_t, 3>{{(size_t) voxelField->s() + 2, (size_t) voxelField->t() + 2, (size_t)  voxelField->r() + 2}};
        auto sdf = fmm::SignedArrivalTime(
            gridSize,
            cloudBoundaryIndices,
            cloudBoundaryDistances,
            fmm::DistanceSolver<float, 3>(1.0));

        // Now write it back to the field.  
        std::size_t idx = 0;
        for (auto k = 0; k < voxelField->r() + 2; ++k) {
            for (auto j = 0; j < voxelField->t() + 2; ++j) {
                for (auto i = 0; i < voxelField->s() + 2; ++i) {
                    // ffm values are < 0.0f as we are inside the boundary, and are the number of voxels to the edge of the cloud.
                    // We want a gradient where 0.0 is at the edge and 1.0 is in the centre.
                    float s = 0.5f * sdf[idx++];
                    float distance = std::min(abs(s), 1.0f);

                    // Ignore the extra boundary we generated earlier
                    if ((i > 1) && (j > 1) && (k > cloudBaseIdx + 1) && (i < voxelField->s() +1) && (j < voxelField->t() +1) && (k < cloudTopIdx +2)) {
                        osg::Vec4f c = voxelField->getColor(i-1, j-1, k-1);      
                        if (c[2] > 0.0f) {
                            // Write out the dimension profile from the calculation
                            c[0] = std::max(distance, c[0]);
                            voxelField->setColor(c, i-1, j-1, k-1);
                        }
                    }
                }
            }
        }
    }  
    catch (const std::exception& e) {
        // The fmm may throw exceptions if it is unable to generate an SDF.  Given that 
        // our data has a random element, this is insufficient reason to terminate FlightGear,
        // so we will simply log this.
        SG_LOG(SG_ENVIRONMENT, SG_DEV_ALERT, "Cloud Fast Marching Method to generate dimension field threw exception: '" << e.what() << "'. Ignoring.  Cloud rendering will be impacted");
    } 

    return cloudTopIdx;
}