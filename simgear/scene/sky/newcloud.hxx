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
        SGNewCloud(const SGPropertyNode *cld_def, mt* s);

        ~SGNewCloud();  // non-virtual intentional

        float _maxWidth;

        // Generate a Cloud
        osg::ref_ptr<osg::Image> getDetailedCloud(const simgear::SGReaderWriterOptions *options);
        osg::ref_ptr<osg::Image> getRoughCloud(const simgear::SGReaderWriterOptions *options, int scale);

private:
        string _detailedVoxelTextureFile;
        string _roughVoxelTextureFile;
        // RNG seed for this cloud
        mt* _seed;


        osg::ref_ptr<osg::Image> _detailedVoxelImage;
        osg::ref_ptr<osg::Image> _roughVoxelImage;

        osg::ref_ptr<osg::Image> generateCloud(osg::ref_ptr<osg::Image> voxelImage2D);
        void copySubImage(const osg::Image* srcImage, int src_s, int src_t, int width, int height, osg::Image* destImage, int dest_s, int dest_t);

        typedef std::unordered_map<std::string, osg::ref_ptr<osg::Image> > ImageCache;
        inline static ImageCache _voxelImageCache;
};



#endif // _NEWCLOUD_HXX
