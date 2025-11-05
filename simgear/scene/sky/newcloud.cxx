// 3D cloud class
//
// Written by Harald JOHNSEN, started April 2005.
//
// Copyright (C) 2005  Harald JOHNSEN - hjohnsen@evc.net
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License as
// published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
//
//

#ifdef HAVE_CONFIG_H
#  include <simgear_config.h>
#endif


#include <simgear/compiler.h>

#include <simgear/props/props.hxx>

#include <algorithm>
#include <osg/Image>

#include "cloudfield.hxx"
#include "newcloud.hxx"
#include "CloudShaderGeometry.hxx"

using namespace simgear;
using namespace osg;
using namespace std;


SGNewCloud::SGNewCloud(const SGPropertyNode *cld_def, mt* s)
{
    // Set up the RNG with the passed in seed. This allows us to make the RNG repeatable
    // if required.
    seed = s;

    _minWidth = 2000.0;
    _maxWidth = 10000.0;

    _minHeight = 1000.0;
    _maxHeight = 2000.0;
  
    /*
    _minWidth = cld_def->getFloatValue("min-cloud-width-m", 5000.0);
    _maxWidth = cld_def->getFloatValue("max-cloud-width-m", _minWidth*2);
    _minHeight = cld_def->getFloatValue("min-cloud-height-m", 1000.0);
    _maxHeight = cld_def->getFloatValue("max-cloud-height-m", _minHeight*2);
    */

    _bottomDensity = cld_def->getFloatValue("bottom-density", 1.0);
    _topDensity = cld_def->getFloatValue("top-density", 1.0);

    _bottomType =  cld_def->getFloatValue("bottom-type", 0.5);
    _topType = cld_def->getFloatValue("top-type", 1.0);   
}

SGNewCloud::~SGNewCloud() {
}

osg::ref_ptr<osg::Image> SGNewCloud::getDetailedCloudVoxelData() {
    if (! _detailedCloudVoxelData) _detailedCloudVoxelData = generateCloudVoxelData(true);   
    return _detailedCloudVoxelData;
}

osg::ref_ptr<osg::Image> SGNewCloud::getRoughCloudVoxelData() {
    if (! _roughCloudVoxelData) _roughCloudVoxelData = generateCloudVoxelData(false);   
    return _roughCloudVoxelData;
}

osg::ref_ptr<osg::Image> SGNewCloud::generateCloudVoxelData(bool detailed) {    

    // Determine how big this specific cloud instance is in voxel units.
    unsigned int length, width, height, resolution;

    if (detailed) {
        length = (unsigned int) (_minWidth + mt_rand(seed) * (_maxWidth - _minWidth)) / SGCloudField::DETAILED_VOXEL_SIZE_M;
        width =  (unsigned int) (_minWidth + mt_rand(seed) * (_maxWidth - _minWidth)) / SGCloudField::DETAILED_VOXEL_SIZE_M;
        height = (unsigned int) (_minHeight + mt_rand(seed) * (_maxHeight - _minHeight)) / SGCloudField::DETAILED_VOXEL_SIZE_M;
        resolution = min(SGCloudField::DETAILED_FIELD_WIDTH, SGCloudField::DETAILED_FIELD_HEIGHT);
    } else {
        length = (unsigned int) (_minWidth + mt_rand(seed) * (_maxWidth - _minWidth)) / SGCloudField::ROUGH_VOXEL_SIZE_M;
        width =  (unsigned int) (_minWidth + mt_rand(seed) * (_maxWidth - _minWidth)) / SGCloudField::ROUGH_VOXEL_SIZE_M;
        height = (unsigned int) (_minHeight + mt_rand(seed) * (_maxHeight - _minHeight)) / SGCloudField::ROUGH_VOXEL_SIZE_M;
        resolution = min(SGCloudField::ROUGH_FIELD_WIDTH, SGCloudField::ROUGH_FIELD_HEIGHT);
    }

    osg::ref_ptr<osg::Image> voxelData = new osg::Image();
    //SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Generating cloud of size " << length << " " << width << " " << height << " voxels.");
    voxelData->allocateImage(length, width, height, GL_RGBA, GL_FLOAT);

    const float sz = dist(SGVec3f(length, width, height), SGVec3f(0.0,0.0,0.0));
    const int min_dim = min(height, min(width, length));

    // Assign the data based on the property values.  This should really be consistent between the detailed and rough in some way.
    for (unsigned int k = 0; k < height; ++k) {
        for (unsigned int j = 0; j < width; ++j) {
            for (unsigned int i = 0; i < length; ++i) {
                voxelData->setColor(osg::Vec4f(0.0f,0.0f,0.0f,0.0f), i,j,k);

                // Some placehold random erosion around the edges.  We check each dimension separately so there
                // is increased chance that the corners are eroded.
                if (((i == 0) || (i == width-1)) && mt_rand(seed) < 0.4) continue;
                if (((j == 0) || (j == length-1)) && mt_rand(seed) < 0.4) continue;

                // R - Dimension  1.0 = center of cloud, 0.0 - outside of cloud
                // G - Type - 0.0 = wispy, 1.0 = billowy
                // B - Density - 0.0 - no density, 1.0 - full density
                // A - Signed Distance Field (SDF) to the nearest edge.  Negative values as we are inside the cloud.
                float x = std::abs((float) i - (((float) length) / 2.0)) / (((float) length) / 2.0);
                float y = std::abs((float) j - (((float) width) / 2.0)) / (((float) width) / 2.0);
                float z = std::abs((float) k - (((float) height) / 2.0)) / (((float) height) / 2.0);
                float min_dst = - (float) (min_dim - min(i, min(j, k))) / resolution;

                float dimension = 1.0 - dist(SGVec3f(x,y,z), SGVec3f(0.0,0.0,0.0)) / sz;
                float type = (_topType - _bottomType) * (float) k / (float) height + _bottomType;
                float density = (_topDensity - _bottomDensity) * (float) k / (float) height  + _bottomDensity;
                voxelData->setColor(osg::Vec4f(dimension, type, density, min_dst), i,j,k);
                //SG_LOG(SG_ENVIRONMENT, SG_ALERT, "  Generating cloud voxel" << i << " " << j << " " << k << " : " << dimension << " " << type << " " << density);
            }
        }
    }

    return voxelData;
}

