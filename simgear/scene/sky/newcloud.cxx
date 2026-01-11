// Voxel cloud class
// SPDX-FileCopyrightText: 2025 Stuart Buchanan (stuart13@gmail.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef HAVE_CONFIG_H
#  include <simgear_config.h>
#endif

#include <osgDB/ReadFile>
#include <osgDB/FileUtils>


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

SGNewCloud::SGNewCloud(const SGPropertyNode *cld_def, mt* s, const simgear::SGReaderWriterOptions *options) :
    _seed(s),
    _options(options)
{
    _reflectX = mt_rand(_seed) > 0.5;
    _reflectY = mt_rand(_seed) > 0.5;

    simgear::PropertyList detailedTextures = cld_def->getChildren("voxel-texture");

    const unsigned int cloudListSize = (unsigned int) detailedTextures.size();
    if (cloudListSize == 0) {
        _voxelTextureFile = "Textures/Sky/cu.medium.detailed.voxels.png";
        SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Unable to find voxel-texture for cloud definition " << cld_def->getPath());        
    } else {
        const unsigned int idx = mt_rand32(_seed) % cloudListSize;
        _voxelTextureFile = detailedTextures[idx]->getStringValue();
        SG_LOG(SG_ENVIRONMENT, SG_DEBUG, "Selected " << _voxelTextureFile << " for cloud definition " << cld_def->getPath());            
    }
}

SGNewCloud::~SGNewCloud() {
}

void SGNewCloud::copySubImage(const osg::Image* srcImage, int src_s, int src_t, int width, int height,
                 osg::Image* destImage, int dest_s, int dest_t)
{
    for(int row = 0; row<height; ++row)
    {
        const unsigned char* srcData = srcImage->data(src_s, src_t+row, 0);
        unsigned char* destData = destImage->data(dest_s, dest_t+row, 0);
        memcpy(destData, srcData, (width*destImage->getPixelSizeInBits())/8);
    }
}

const osg::ref_ptr<osg::Image> SGNewCloud::getDetailedCloud() {
    {
        const std::lock_guard<std::shared_mutex> lock_shared(SGNewCloud::_voxelImageCacheMutex); // Share lock the mutex for this scope    
        if (SGNewCloud::_detailedVoxelImageCache.contains(_voxelTextureFile)) return SGNewCloud::_detailedVoxelImageCache[_voxelTextureFile];
    }

    osg::ref_ptr<osg::Image> voxelImage2D = osgDB::readRefImageFile(_voxelTextureFile, _options);    

    if (voxelImage2D == nullptr) {
        SG_LOG(SG_ALL, SG_ALERT, "Unable to load cloud voxel image file " << _voxelTextureFile);
        return nullptr;
    }

    osg::ref_ptr<osg::Image> img = generateCloud(voxelImage2D);

    {
        const std::lock_guard<std::shared_mutex> lock(SGNewCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
        SGNewCloud::_detailedVoxelImageCache[_voxelTextureFile] = img;
        SG_LOG(SG_ALL, SG_DEBUG, "Adding cloud voxel image file to cache " << _voxelTextureFile << " " << SGNewCloud::_detailedVoxelImageCache.size());
    }

    return img;
}

const osg::ref_ptr<osg::Image> SGNewCloud::getRoughCloud() {

    osg::ref_ptr<osg::Image> detailedImage = nullptr;

    {
        const std::lock_guard<std::shared_mutex> lock_shared(SGNewCloud::_voxelImageCacheMutex); // Share lock the mutex for this scope    

        // Return the cached rough voxel image if available.
        if (SGNewCloud::_roughVoxelImageCache.contains(_voxelTextureFile)) return SGNewCloud::_roughVoxelImageCache.at(_voxelTextureFile);

        // Otherwise check if we already have the detailed one.
        if (SGNewCloud::_detailedVoxelImageCache.contains(_voxelTextureFile)) return detailedImage = SGNewCloud::_detailedVoxelImageCache.at(_voxelTextureFile);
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
            const std::lock_guard<std::shared_mutex> lock(SGNewCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
            SGNewCloud::_detailedVoxelImageCache[_voxelTextureFile] = detailedImage;
        }
    }

    // Now scale to the required dimensions
    osg::ref_ptr<osg::Image> roughImage = ImageUtils::cloneImage(detailedImage);
    roughImage->scaleImage(detailedImage->s() / _roughVoxelScale, detailedImage->t() / _roughVoxelScale, detailedImage->r() / _roughVoxelScale);

    {
        // Put into the cache for the future
        const std::lock_guard<std::shared_mutex> lock(SGNewCloud::_voxelImageCacheMutex); // Exclusive lock on the mutex for this scope
        SGNewCloud::_roughVoxelImageCache[_voxelTextureFile] = roughImage;
    }

    return roughImage;
}


osg::ref_ptr<osg::Image> SGNewCloud::generateCloud(osg::ref_ptr<osg::Image> voxelImage2D) {    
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

    auto gridSize = std::array<size_t, 3>{{(size_t) voxelImage->s(), (size_t) voxelImage->t(), (size_t)  voxelImage->r()}};

    // The aim of the dimension profile is to provide a positive gradient towards the centre of the cloud.
    // It's not critical that this goes right to the centre.
    auto gridSpacing = std::array<float, 3>{{1.0f, 1.0f, 1.0f}};
    auto uniformSpeed = 0.3f * float(std::min(voxelImage->s(), std::min(voxelImage->t(), voxelImage->r())));

    //auto gridSpacing = std::array<float, 3>{{1.0f / (float) voxelImage->s(), 1.0f / (float) voxelImage->t(), 1.0f / (float) voxelImage->r()}};
    //auto uniformSpeed = 0.25f;


    auto sdf = fmm::SignedArrivalTime(
        gridSize,
        cloudBoundaryIndices,
        cloudBoundaryDistances,
        fmm::UniformSpeedEikonalSolver<float, 3>(gridSpacing, uniformSpeed));

        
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

                // ffm values are < 0.0f as we are inside the boundary
                // and may have a distance > 1.0f.  So use the absolute value and normalize.
                float s = sdf[idx++];
                float distance = std::min(abs(s), 1.0f);
                //std::cout << std::setw(6) << std::fixed << std::setprecision(4) << s << " ";
                osg::Vec4f c = voxelImage->getColor(i,j,k);      
                if (c[2] > 0.0f) {
                    // Write out the dimension profile from the calculation
                    c[0] = distance*distance;
                    c[3] = -1.0f;  // -ve SDF inside clouds
                    voxelImage->setColor(c, i,j,k);
                }
            }
            //std::cout << "\n";
        }
        //std::cout << "\n\n";
    }  

    return voxelImage;
}

// Place a set of cloudVoxels within a particular voxelField
void SGNewCloud::addCloudToVoxelField(osg::ref_ptr<osg::Image> voxelField, osg::ref_ptr<osg::Image> cloudVoxels, int x, int y, int z) {

    const float SDFMin = 1.0f / (float) voxelField->s();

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
                int ii = reflectX() ? cloudVoxels->s() - i - 1 : i;
                int jj = reflectY() ? cloudVoxels->t() - j - 1 : j;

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
}

void SGNewCloud::addCloudToDetailedVoxelField(osg::ref_ptr<osg::Image> voxelField, int x, int y, int z) { addCloudToVoxelField(voxelField, getDetailedCloud(), x, y, z); }
void SGNewCloud::addCloudToRoughVoxelField(osg::ref_ptr<osg::Image> voxelField, int x, int y, int z) { addCloudToVoxelField(voxelField, getRoughCloud(), x, y, z); }
