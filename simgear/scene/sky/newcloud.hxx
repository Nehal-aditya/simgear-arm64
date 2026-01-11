// Voxel cloud class
// SPDX-FileCopyrightText: 2025 Stuart Buchanan (stuart13@gmail.com)
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef _NEWCLOUD_HXX
#define _NEWCLOUD_HXX

#include <simgear/compiler.h>
#include <string>
#include <vector>
#include <osg/Image>

#include <simgear/math/sg_random.hxx>
#include <simgear/scene/material/Effect.hxx>
#include <simgear/scene/material/EffectGeode.hxx>

using std::string;
using std::vector;

/**
 * 3D cloud class.
 */
class SGNewCloud final {

public:
        SGNewCloud(const SGPropertyNode *cld_def, mt* s, const simgear::SGReaderWriterOptions *options);

        ~SGNewCloud();  // non-virtual intentional

        // Generate a Cloud
        const osg::ref_ptr<osg::Image> getDetailedCloud();
        const osg::ref_ptr<osg::Image> getRoughCloud();
        void addCloudToDetailedVoxelField(osg::ref_ptr<osg::Image> voxelField, int x, int y, int z);
        void addCloudToRoughVoxelField(osg::ref_ptr<osg::Image> voxelField, int x, int y, int z);
        string getVoxelTextureFile() { return _voxelTextureFile; }
        bool reflectX() { return _reflectX; }
        bool reflectY() { return _reflectY; }

        // Manage the cache
        inline static void setRoughVoxelScale(size_t scale) { 
                if (scale != _roughVoxelScale) _roughVoxelImageCache.clear();
                _roughVoxelScale = scale;
        };

private:
        string _voxelTextureFile;
        // RNG seed for this cloud
        mt* _seed;
        const simgear::SGReaderWriterOptions* _options;
        bool _reflectX;
        bool _reflectY;
        
        osg::ref_ptr<osg::Image> generateCloud(osg::ref_ptr<osg::Image> voxelImage2D);
        void copySubImage(const osg::Image* srcImage, int src_s, int src_t, int width, int height, osg::Image* destImage, int dest_s, int dest_t);

        void addCloudToVoxelField(osg::ref_ptr<osg::Image> voxelField, osg::ref_ptr<osg::Image> cloudVoxels, int x, int y, int z);
        
        inline static std::shared_mutex _voxelImageCacheMutex;
        typedef std::unordered_map<std::string, osg::ref_ptr<osg::Image> > ImageCache;
        inline static ImageCache _detailedVoxelImageCache;
        inline static ImageCache _roughVoxelImageCache;
        inline static size_t _roughVoxelScale;

};



#endif // _NEWCLOUD_HXX
