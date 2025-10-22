// a layer of 3d clouds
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

#include <osg/Texture2D>
#include <osg/PositionAttitudeTransform>
#include <osg/Vec4f>
#include <osg/BoundingBox>

#include <simgear/compiler.h>

#include <simgear/math/sg_random.hxx>
#include <simgear/math/sg_geodesy.hxx>
#include <simgear/scene/util/SGReaderWriterOptions.hxx>
#include <simgear/scene/util/SGSceneUserData.hxx>

#include <algorithm>
#include <vector>
#include <iostream>
#include <tuple>

using namespace std;

using std::vector;

//#include <simgear/environment/visual_enviro.hxx>
#include <simgear/scene/util/RenderConstants.hxx>
#include <simgear/scene/util/SGUpdateVisitor.hxx>
#include "sky.hxx"
#include "newcloud.hxx"
#include "cloudfield.hxx"

using namespace simgear;

double SGCloudField::timer_dt = 0.0;
float SGCloudField::_view_distance = 200000.0;
int cloudcount = 0;

SGVec3f SGCloudField::view_vec, SGCloudField::view_X, SGCloudField::view_Y;


// Reposition the cloud layer at the specified origin and orientation
bool SGCloudField::reposition( const SGVec3f& p, const SGVec3f& up, double lon, double lat,
        		       double dt, int asl, float speed, float direction ) {

    // Render the clouds in order from farthest away layer to nearest one.
    field_root->getStateSet()->setRenderBinDetails(CLOUDS_BIN, "DepthSortedBin");
    return true;
}

SGCloudField::SGCloudField() :
        field_root(new osg::Group),
        field_transform(new osg::PositionAttitudeTransform),
        altitude_transform(new osg::PositionAttitudeTransform)
{
    old_pos = osg::Vec3f(0.0f, 0.0f, 0.0f);
    old_pos_accumulated = osg::Vec3f(0.0f, 0.0f, 0.0f);
    field_root->addChild(field_transform.get());
    field_root->setName("3D Cloud field root");
    osg::StateSet *rootSet = field_root->getOrCreateStateSet();
    rootSet->setRenderBinDetails(CLOUDS_BIN, "DepthSortedBin");

    field_transform->addChild(altitude_transform.get());
    placed_root = new osg::Group();
    altitude_transform->addChild(placed_root);
    cloudcount = 0;
}

SGCloudField::~SGCloudField() {
}

void SGCloudField::clear(void) {
    _cloudPlacementMap.clear();
}

void SGCloudField::applyVisAndLoDRange(void)
{
    buildField(_center);
    // More?
}


bool SGCloudField::addCloud(SGNewCloud cloud, int index, float lon, float lat, float alt) {
  return addCloud(cloud, index, lon, lat, alt, 0.0f, 0.0f);
}

bool SGCloudField::addCloud(SGNewCloud cloud, int index, float lon, float lat, float alt, float x, float y) {
    SGGeod loc = SGGeod::fromDegFt(lon, lat, alt);
    addCloud(cloud, index, loc, x, y);
    return true;
}

bool SGCloudField::removeCloud(int index)
{
    if (_cloudPlacementMap.erase(index) > 0) {
        _fieldDirty = true;
        return true;
    } else {
        return false;
    }
}

bool SGCloudField::addCloud(SGNewCloud cloud, int index, SGGeod loc, float x, float y) {

    // If this cloud index already exists, don't replace it.
    if (_cloudPlacementMap.contains(index)) return false;

    float alt = loc.getElevationFt();
    // Determine any shift by x/y
    if ((x != 0.0f) || (y != 0.0f)) {
        double crs = 90.0 - SG_RADIANS_TO_DEGREES * atan2(y, x);
        double dst = sqrt(x*x + y*y);
        double endcrs;

        SGGeod base_pos = SGGeod::fromGeodFt(loc, 0.0f);
        SGGeodesy::direct(base_pos, crs, dst, loc, endcrs);
    }

    // The direct call provides the position at 0 alt, so adjust as required.
    loc.setElevationFt(alt);

    // Work out where this cloud should go in OSG coordinates.
    SGVec3<double> cart;
    SGGeodesy::SGGeodToCart(loc, cart);
    osg::Vec3f pos = toOsg(cart);
    CloudPlacement cl = std::make_tuple(cloud, pos);
    _cloudPlacementMap.insert({index, cl});
    _fieldDirty = true;

    return true;
}

// Build the cloud field centered on a given location.
void SGCloudField::buildField(const SGGeod center) {

    // Save off the centered location, which will be used in transforms.
    // We will determine the altitude later, so make sure it's 0 for
    // the various coversions between ECF and local coordinates.
    _center = center;
    _center.setElevationM(0);

    SGVec3<double> fieldcenter;
    SGGeodesy::SGGeodToCart(SGGeod::fromDegFt(_center.getLongitudeDeg(), _center.getLatitudeDeg(), 0.0f), fieldcenter);

    // Convert to the scenegraph orientation where we just rotate around
    // the y axis 180 degrees.
    osg::Quat orient = toOsg(SGQuatd::fromLonLatDeg(_center.getLongitudeDeg(), _center.getLatitudeDeg()) * SGQuatd::fromRealImag(0, SGVec3d(0, 1, 0)));
    const osg::Quat backOrient = orient.inverse();
    osg::Vec3f centerPos = toOsg(fieldcenter);
    field_transform->setPosition(centerPos);
    field_transform->setAttitude(orient);

    if (_cloudPlacementMap.empty()) {
        // Nothing to generate.
        _roughVoxelData = new osg::Image();
        _detailedVoxelData = new osg::Image();
        return;
    }


    std::vector<CloudPlacement> roughFieldList;
    std::vector<CloudPlacement> detailedFieldList;
    float minAlt = 90000.0;
    float maxAlt = -90000.0;

    for (const auto& [key, value] : _cloudPlacementMap) {
        const CloudPlacement cl = value;

        const SGNewCloud c = std::get<0>(cl);
        osg::Vec3f p = std::get<1>(cl) - centerPos;
        // Transform to local coordinates
        p = backOrient * p;

        // Now check if any part is within the X/Y bounds for each of the voxelMaps.
        if ((p.x() - c._maxWidth < ROUGH_FIELD_WIDTH_M / 2) && (p.y() - c._maxWidth < ROUGH_FIELD_WIDTH_M / 2)) {
            // We're within the ROUGH map.  Collect the minimum and max altitudes to determine the required depth of the voxel maps.
            minAlt = std::min(minAlt, p.z());
            maxAlt = std::max(maxAlt, p.z() + c._maxHeight);
            // Local coordinate cloud placement
            CloudPlacement localCloud = std::make_tuple(c, p);
            if ((p.x() - c._maxWidth < DETAILED_FIELD_WIDTH_M / 2) && (p.y() - c._maxWidth < DETAILED_FIELD_WIDTH_M / 2)) {
                detailedFieldList.push_back(localCloud);
            } else {
                roughFieldList.push_back(localCloud);
            }
        }
    }

    if (roughFieldList.empty() && detailedFieldList.empty()) {
        // Nothing to display, so clean up and return early.
        _roughVoxelData = new osg::Image();
        _detailedVoxelData = new osg::Image();
        return;
    }

    // We now now the elevation for the bottom of the layer.
    altitude_transform->setPosition(osg::Vec3d(0,0,minAlt));

    // Determine the heigh of the layer.
    _roughVoxelMapHeight = (unsigned int) std::ceil( (maxAlt - minAlt) / (float) ROUGH_VOXEL_SIZE_M );
    _detailedVoxelMapHeight = (unsigned int) std::ceil( (maxAlt - minAlt) / (float) DETAILED_VOXEL_SIZE_M );

    // We now have an idea of both the size of the voxel map required, and the set of clouds that need to be included.
    // Now generate the voxelMaps suitable for these bounds.  Note that the voxel map is symmetrical on X

    _roughVoxelData = new osg::Image();
    _roughVoxelData->allocateImage(ROUGH_FIELD_WIDTH, ROUGH_FIELD_WIDTH, _roughVoxelMapHeight, GL_RGB, GL_UNSIGNED_BYTE);

    for (unsigned int k = 0; k < _roughVoxelMapHeight; ++k) {
        for (unsigned int j = 0; j < ROUGH_FIELD_WIDTH; ++j) {
            for (unsigned int i = 0; i < ROUGH_FIELD_WIDTH; ++i) {
                _roughVoxelData->setColor(osg::Vec4f(0.0f,0.0f,0.0f,0.0f), i,j,k);
            }
        }
    }

    _detailedVoxelData = new osg::Image();
    _detailedVoxelData->allocateImage(DETAILED_FIELD_WIDTH, DETAILED_FIELD_WIDTH, _detailedVoxelMapHeight, GL_RGB, GL_UNSIGNED_BYTE);

    for (unsigned int k = 0; k < _detailedVoxelMapHeight; ++k) {
        for (unsigned int j = 0; j < DETAILED_FIELD_WIDTH; ++j) {
            for (unsigned int i = 0; i < DETAILED_FIELD_WIDTH; ++i) {
                _detailedVoxelData->setColor(osg::Vec4f(0.0f,0.0f,0.0f,0.0f), i,j,k);
            }
        }
    }

    // Now write the cloud data
    for (CloudPlacement cp : detailedFieldList) {
        // Find the location in the voxel map to write the data.
        SGNewCloud c = std::get<0>(cp);
        osg::Vec3f p = std::get<1>(cp);

        osg::ref_ptr<osg::Image> cloudData = c.getDetailedCloudVoxelData();

        unsigned int baseVoxelX = std::round(p.x() / DETAILED_VOXEL_SIZE_M) - cloudData->s() / 2;
        unsigned int baseVoxelY = std::round(p.y() / DETAILED_VOXEL_SIZE_M) - cloudData->t() / 2;
        unsigned int baseVoxelZ = std::round((p.z() - minAlt) / DETAILED_VOXEL_SIZE_M);

        for (int k = 0; k < cloudData->r(); ++k) {
            for (int j = 0; j < cloudData->t(); ++j) {
                for (int i = 0; i < cloudData->s(); ++i) {
                    _detailedVoxelData->setColor(cloudData->getColor(i,j,k), baseVoxelX + i, baseVoxelY + j, baseVoxelZ + k);
                }
            }
        }

        // Now write to the ROUGH map as well to cover edge cases.

        cloudData = c.getRoughCloudVoxelData();

        baseVoxelX = std::round(p.x() / ROUGH_VOXEL_SIZE_M) - cloudData->s() / 2;
        baseVoxelY = std::round(p.y() / ROUGH_VOXEL_SIZE_M) - cloudData->t() / 2;
        baseVoxelZ = std::round((p.z() - minAlt) / ROUGH_VOXEL_SIZE_M);

        for (int k = 0; k < cloudData->r(); ++k) {
            for (int j = 0; j < cloudData->t(); ++j) {
                for (int i = 0; i < cloudData->s(); ++i) {
                    _roughVoxelData->setColor(cloudData->getColor(i,j,k), baseVoxelX + i, baseVoxelY + j, baseVoxelZ + k);
                }
            }
        }
    }

    // Now create the box for the cloud field.
    osg::Vec3Array* v = new osg::Vec3Array;
    osg::Vec2Array* t = new osg::Vec2Array;

    v->reserve(24);
    t->reserve(24);

    float r = ROUGH_FIELD_WIDTH_M / 2.0;
    float h = _roughVoxelMapHeight * ROUGH_VOXEL_SIZE_M;

    // Front face
    v->push_back( osg::Vec3( r, -r, 0) ); // bottom right
    v->push_back( osg::Vec3( r,  r, 0) ); // bottom left
    v->push_back( osg::Vec3( r,  r, h  ) ); // top left

    v->push_back( osg::Vec3( r,  r, h) ); // top left
    v->push_back( osg::Vec3( r, -r, h) ); // top right
    v->push_back( osg::Vec3( r, -r, 0) ); // bottom right

    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2( 0.0, 1.0) ); // top left

    t->push_back( osg::Vec2( 0.0, 1.0) ); // top left
    t->push_back( osg::Vec2( 1.0, 1.0) ); // top right
    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom right

    // Left face
    v->push_back( osg::Vec3( -r, -r, 0.0) ); // bottom right
    v->push_back( osg::Vec3(  r, -r, 0.0) ); // bottom left
    v->push_back( osg::Vec3(  r, -r, h) ); // top left

    v->push_back( osg::Vec3(  r, -r, h) ); // top left
    v->push_back( osg::Vec3( -r, -r, h) ); // top right
    v->push_back( osg::Vec3( -r, -r, 0.0) ); // bottom right

    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2( 1.0, 1.0) ); // top left

    t->push_back( osg::Vec2( 1.0, 1.0) ); // top left
    t->push_back( osg::Vec2( 0.0, 1.0) ); // top right
    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom right

    // Back face
    v->push_back( osg::Vec3( -r,  r, 0.0) ); // bottom right
    v->push_back( osg::Vec3( -r, -r, 0.0) ); // bottom left
    v->push_back( osg::Vec3( -r, -r, h) ); // top left

    v->push_back( osg::Vec3( -r, -r, h) ); // top left
    v->push_back( osg::Vec3( -r,  r, h) ); // top right
    v->push_back( osg::Vec3( -r,  r, 0.0) ); // bottom right

    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2( 0.0, 1.0 ) ); // top left

    t->push_back( osg::Vec2( 0.0, 1.0 ) ); // top left
    t->push_back( osg::Vec2( 1.0, 1.0 ) ); // top right
    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom right

    // Right face
    v->push_back( osg::Vec3(  r, r, 0.0) ); // bottom right
    v->push_back( osg::Vec3( -r, r, 0.0) ); // bottom left
    v->push_back( osg::Vec3( -r, r, h) ); // top left

    v->push_back( osg::Vec3( -r, r, 1.0) ); // top left
    v->push_back( osg::Vec3(  r, r, 1.0) ); // top right
    v->push_back( osg::Vec3(  r, r, 0.0) ); // bottom right

    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2( 1.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2( 1.0, 1.0 ) ); // top left

    t->push_back( osg::Vec2( 1.0, 1.0 ) ); // top left
    t->push_back( osg::Vec2( 0.0, 1.0 ) ); // top right
    t->push_back( osg::Vec2( 0.0, 0.0) ); // bottom right

    // Top face
    v->push_back( osg::Vec3(  r, -r, h) ); // bottom right
    v->push_back( osg::Vec3(  r,  r, h) ); // bottom left
    v->push_back( osg::Vec3( -r,  r, h) ); // top left

    v->push_back( osg::Vec3( -r,  r, h) ); // top left
    v->push_back( osg::Vec3( -r, -r, h) ); // top right
    v->push_back( osg::Vec3(  r, -r, h) ); // bottom right

    t->push_back( osg::Vec2( -1.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2(  0.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2(  0.0, 1.0) ); // top left

    t->push_back( osg::Vec2(  0.0, 1.0) ); // top left
    t->push_back( osg::Vec2( -1.0, 1.0) ); // top right
    t->push_back( osg::Vec2( -1.0, 0.0) ); // bottom right

    // Bottom face
    v->push_back( osg::Vec3(  r, -r, -h) ); // bottom right
    v->push_back( osg::Vec3(  r,  r, -h) ); // bottom left
    v->push_back( osg::Vec3( -r,  r, -h) ); // top left

    v->push_back( osg::Vec3( -r,  r, -h) ); // top left
    v->push_back( osg::Vec3( -r, -r, -h) ); // top right
    v->push_back( osg::Vec3(  r, -r, -h) ); // bottom right

    t->push_back( osg::Vec2( -1.0, 0.0) ); // bottom right
    t->push_back( osg::Vec2(  0.0, 0.0) ); // bottom left
    t->push_back( osg::Vec2(  0.0, 1.0) ); // top left

    t->push_back( osg::Vec2(  0.0, 1.0) ); // top left
    t->push_back( osg::Vec2( -1.0, 1.0) ); // top right
    t->push_back( osg::Vec2( -1.0, 0.0) ); // bottom right

    osg::Geometry* geom = new osg::Geometry;
    static int buildingCounter = 0;
    geom->setName("CloudGeometry_" + std::to_string(buildingCounter++));
    geom->setVertexArray(v);
    geom->setTexCoordArray(0, t, osg::Array::BIND_PER_VERTEX);
    //geom->setNormalArray(n, Array::BIND_PER_VERTEX);
    //geom->setColorArray(c, Array::BIND_PER_VERTEX);
    geom->setUseDisplayList( false );
    geom->setUseVertexBufferObjects( true );

    geom->addPrimitiveSet(new osg::DrawArrays(GL_TRIANGLES, 0, 24, 0));

    EffectGeode* geode = new EffectGeode;
    geode->addDrawable(geom);

    SGPropertyNode_ptr effectProp = new SGPropertyNode();
    makeChild(effectProp.ptr(), "inherits-from")->setStringValue("Effects/volumetric_cloud");
    osg::ref_ptr<Effect> cloudEffect = makeEffect(effectProp, true, simgear::SGReaderWriterOptions::copyOrCreate(nullptr));
    geode->setEffect(cloudEffect.get());



                                                                                 



/*

    if (old_pos == osg::Vec3f(0.0f, 0.0f, 0.0f)) {
        // First setup.
        SGVec3<double> fieldcenter;
        SGGeodesy::SGGeodToCart(SGGeod::fromDegFt(loc.getLongitudeDeg(), loc.getLatitudeDeg(), 0.0f), fieldcenter);
        // Convert to the scenegraph orientation where we just rotate around
        // the y axis 180 degrees.
        osg::Quat orient = toOsg(SGQuatd::fromLonLatDeg(loc.getLongitudeDeg(), loc.getLatitudeDeg()) * SGQuatd::fromRealImag(0, SGVec3d(0, 1, 0)));

        osg::Vec3f osg_pos = toOsg(fieldcenter);

        field_transform->setPosition(osg_pos);
        field_transform->setAttitude(orient);
        old_pos = osg_pos;
        old_pos_accumulated = osg_pos;
    } else if (auto_reposition) {
        SGVec3<double> fieldcenter;
        SGGeodesy::SGGeodToCart(SGGeod::fromDegFt(loc.getLongitudeDeg(), loc.getLatitudeDeg(), 0.0f), fieldcenter);
        osg::Quat orient = toOsg(SGQuatd::fromLonLatDeg(loc.getLongitudeDeg(), loc.getLatitudeDeg()) * SGQuatd::fromRealImag(0, SGVec3d(0, 1, 0)));
        osg::Vec3f osg_pos = toOsg(fieldcenter);
        if ((old_pos_accumulated - osg_pos).length() > fieldSize*2.0) { // FIXME Use a distance of the planet's ~1 degree of great circle arc in this check.
            // Big movement accumulated - reposition existing clouds centered to current location.
            // Prevents clouds from tilting when too far from the old position.
            osg::Vec3d ftp = field_transform->getPosition();
            osg::Quat fta =  field_transform->getAttitude();
            field_transform->setPosition(osg_pos);
            field_transform->setAttitude(orient);
            old_pos = osg_pos;
            old_pos_accumulated = osg_pos;
            for(CloudHash::const_iterator itr = cloud_hash.begin(), end = cloud_hash.end();
                itr != end;
                ++itr) {
                 osg::ref_ptr<osg::PositionAttitudeTransform> pat = itr->second;
                 if (pat == 0) {
                    continue;
                 }
                 removeCloudFromTree(pat);
                 SGGeod p = SGGeod::fromCart(toSG(ftp + fta * pat->getPosition()));
                 addCloudToTree(pat, p, 0.0, 0.0);
            }
        }
    }

    // Convert position to cloud-coordinates
    pos = pos - field_transform->getPosition();
    pos = field_transform->getAttitude().inverse() * pos;

    // We have a two level dynamic quad tree which the cloud will be added
    // to. If there are no appropriate nodes in the quad tree, they are
    // created as required.
    bool found = false;
    osg::ref_ptr<osg::LOD> lodnode1;
    osg::ref_ptr<osg::LOD> lodnode;
    osg::ref_ptr<osgSim::Impostor> impostornode;

    for (unsigned int i = 0; (!found) && (i < placed_root->getNumChildren()); i++) {
        lodnode1 = (osg::LOD*) placed_root->getChild(i);
        if ((lodnode1->getCenter() - pos).length2() < lod1_range*lod1_range) {
          // New cloud is within RADIUS_LEVEL_1 of the center of the LOD node.
          found = true;
        }
    }

    if (!found) {
        if (use_impostors) {
          impostornode = new osgSim::Impostor();
          impostornode->setImpostorThreshold(impostor_distance);
          //impostornode->setImpostorThresholdToBound();
          //impostornode->setCenter(pos);
          placed_root->addChild(impostornode.get());
          lodnode1 = (osg::ref_ptr<osg::LOD>) impostornode;
        } else {
          lodnode1 = new osg::LOD();
          placed_root->addChild(lodnode1.get());
        }
        impostorcount++;
    }

    // Now check if there is a second level LOD node at an appropriate distance
    found = false;

    for (unsigned int j = 0; (!found) && (j < lodnode1->getNumChildren()); j++) {
        lodnode = (osg::LOD*) lodnode1->getChild(j);
        if ((lodnode->getCenter() - pos).length2() < lod2_range*lod2_range) {
            // We've found the right leaf LOD node
            found = true;
        }
    }

    if (!found) {
        // No suitable leaf node was found, so we need to add one.
        lodnode = new osg::LOD();
        lodnode1->addChild(lodnode, 0.0f, lod1_range + lod2_range + view_distance + MAX_CLOUD_DEPTH);
        lodcount++;
    }

    transform->setPosition(pos);
    lodnode->addChild(transform.get(), 0.0f, view_distance + MAX_CLOUD_DEPTH);
    cloudcount++;
    SG_LOG(SG_ENVIRONMENT, SG_DEBUG, "Impostors: " << impostorcount <<
                                     " LoD: " << lodcount <<
                                     " Clouds: " << cloudcount);

*/
    field_root->dirtyBound();
}

bool SGCloudField::repositionCloud(int identifier, float lon, float lat, float alt) {
    return repositionCloud(identifier, lon, lat, alt, 0.0f, 0.0f);
}

bool SGCloudField::repositionCloud(int identifier, float lon, float lat, float alt, float x, float y) {
    //osg::ref_ptr<osg::PositionAttitudeTransform> transform = cloud_hash[identifier];

    //if (transform == NULL) return false;

    //removeCloudFromTree(transform);
    //addCloudToTree(transform, lon, lat, alt, x, y);
    return true;
    }

bool SGCloudField::isDefined3D(void) {
    return (! _cloudPlacementMap.empty());
}

