/*
 * SPDX-FileName: newcloud.hxx
 * SPDX-FileComment: Volumetric 3D cloud
 * SPDX-FileCopyrightText: Copyright (C) 2025 Stuart Buchanan
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#ifndef _NEWCLOUD_HXX
#define _NEWCLOUD_HXX

#include <simgear/compiler.h>
#include <string>
#include <vector>
#include <osg/Fog>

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

        float _minWidth;
        float _maxWidth;
        float _minHeight;
        float _maxHeight;
              
        float _bottomDensity;
        float _topDensity;

        float _bottomType;
        float _topType;

        // Cloud data
        osg::ref_ptr<osg::Image> getDetailedCloudVoxelData();
        osg::ref_ptr<osg::Image> getRoughCloudVoxelData();
    
private:


        // RNG seed for this cloud
        mt* seed;

        osg::ref_ptr<osg::Image> _detailedCloudVoxelData;
        osg::ref_ptr<osg::Image> _roughCloudVoxelData;

        osg::ref_ptr<osg::Image> generateCloudVoxelData(bool detailed);

};

#endif // _NEWCLOUD_HXX
