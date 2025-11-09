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
#include <osg/Texture3D>
#include <osg/PositionAttitudeTransform>
#include <osg/Vec4f>
#include <osg/BoundingBox>
#include <osgDB/ReadFile>


#include <simgear/compiler.h>

#include <simgear/math/sg_random.hxx>
#include <simgear/math/sg_geodesy.hxx>
#include <simgear/scene/util/SGReaderWriterOptions.hxx>
#include <simgear/scene/util/SGSceneUserData.hxx>
#include <simgear/scene/material/mipmap.hxx>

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

float SGCloudField::_view_distance = 200000.0;
int cloudcount = 0;

SGCloudField::SGCloudField() :
        _field_root(new osg::Group),
        _field_transform(new osg::PositionAttitudeTransform),
        _cloud_geode(new EffectGeode),
        _cloud_geom(new osg::Geometry)
{
    _field_root->addChild(_field_transform.get());
    _field_root->setName("3D Cloud field root");
    osg::StateSet *rootSet = _field_root->getOrCreateStateSet();
    rootSet->setRenderBinDetails(CLOUDS_BIN, "DepthSortedBin");
    cloudcount = 0;

    // Now create the box for the cloud field.
    float r = ROUGH_FIELD_WIDTH_M / 2.0;
    float h = FIELD_HEIGHT_M;

    osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(8);
    (*vertices)[0].set( -r, -r, 0.0f);
    (*vertices)[1].set(  r, -r, 0.0f);
    (*vertices)[2].set(  r, -r,  h);
    (*vertices)[3].set( -r, -r,  h);
    (*vertices)[4].set( -r,  r,  h);
    (*vertices)[5].set(  r,  r,  h);
    (*vertices)[6].set(  r,  r, 0.0f);
    (*vertices)[7].set( -r,  r, 0.0f);    

    osg::ref_ptr<osg::Vec3Array> texcoords = new osg::Vec3Array(8);
    (*texcoords)[0].set( 0.0f, 0.0f, 0.0f);
    (*texcoords)[1].set( 1.0f, 0.0f, 0.0f);
    (*texcoords)[2].set( 1.0f, 0.0f, 1.0f);
    (*texcoords)[3].set( 0.0f, 0.0f, 1.0f);
    (*texcoords)[4].set( 0.0f, 1.0f, 1.0f);
    (*texcoords)[5].set( 1.0f, 1.0f, 1.0f);
    (*texcoords)[6].set( 1.0f, 1.0f, 0.0f);
    (*texcoords)[7].set( 0.0f, 1.0f, 0.0f);    

    osg::ref_ptr<osg::DrawElementsUInt> indices = new osg::DrawElementsUInt(GL_TRIANGLES);
    // Front
    indices->push_back( 0 ); indices->push_back( 1 ); indices->push_back( 2 );
    indices->push_back( 3 ); indices->push_back( 0 ); indices->push_back( 2 );
    // Top
    indices->push_back( 3 ); indices->push_back( 4 ); indices->push_back( 2 );
    indices->push_back( 4 ); indices->push_back( 5 ); indices->push_back( 2 );
    // Back
    indices->push_back( 6 ); indices->push_back( 7 ); indices->push_back( 5 );
    indices->push_back( 4 ); indices->push_back( 7 ); indices->push_back( 5 );
    // left ---
    indices->push_back( 7 ); indices->push_back( 3 ); indices->push_back( 4 );
    indices->push_back( 0 ); indices->push_back( 7 ); indices->push_back( 3 );
    // right
    indices->push_back( 2 ); indices->push_back( 5 ); indices->push_back( 6 );
    indices->push_back( 1 ); indices->push_back( 2 ); indices->push_back( 6 );
    // Bottom
    indices->push_back( 0 ); indices->push_back( 7 ); indices->push_back( 1 );
    indices->push_back( 1 ); indices->push_back( 6 ); indices->push_back( 7 );

    
    _cloud_geom->setVertexArray(vertices);
    _cloud_geom->addPrimitiveSet(indices);
    _cloud_geom->setTexCoordArray(0, texcoords.get(), osg::Array::BIND_PER_VERTEX);

    static int cloudCounter = 0;
    _cloud_geom->setName("CloudGeometry_" + std::to_string(cloudCounter++));
    //geom->setNormalArray(n, Array::BIND_PER_VERTEX);
    //geom->setColorArray(c, Array::BIND_PER_VERTEX);
    _cloud_geom->setUseDisplayList( false );
    _cloud_geom->setUseVertexBufferObjects( true );

    _cloud_geode->addDrawable(_cloud_geom);

    SGPropertyNode_ptr effectProp = new SGPropertyNode();
    makeChild(effectProp.ptr(), "inherits-from")->setStringValue("Effects/volumetric-cloud");
    osg::ref_ptr<Effect> cloudEffect = makeEffect(effectProp, true, simgear::SGReaderWriterOptions::copyOrCreate(nullptr));
    _cloud_geode->setEffect(cloudEffect.get());
    _field_transform->addChild(_cloud_geode);

    _viewOriginVoxelUniform = new osg::Uniform("fg_viewOriginVoxelSpace", osg::Vec3f(0,0,0));
    auto ss = _cloud_geode->getOrCreateStateSet();
    ss->addUniform(_viewOriginVoxelUniform);
}

SGCloudField::~SGCloudField() {
}

void SGCloudField::clear(void) {
    _cloudPlacementMap.clear();
}

void SGCloudField::applyVisAndLoDRange(void)
{
    if (_fieldDirty) rebuildField();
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

// Reposition the cloud layer at the specified (view) origin and orientation
bool SGCloudField::reposition( const SGVec3f& p, const SGVec3f& up, double lon, double lat,
        		       double dt, int asl, float speed, float direction ) {

    if (!_fieldDirty && distSqr(p, _centerCart) > DETAILED_FIELD_WIDTH_M * DETAILED_FIELD_WIDTH_M / 16) {
        SG_LOG(SG_TERRAIN, SG_ALERT, "Viewpoint has moved by " << DETAILED_FIELD_WIDTH_M << "/4 : marking dirty");
        _fieldDirty = true;
    }

    _field_transform->setPosition(toOsg(p));
    const SGGeod geo = SGGeod::fromCart(SGVec3d(p));
    const osg::Quat orient = toOsg(SGQuatd::fromLonLat(geo) * SGQuatd::fromRealImag(0, SGVec3d(0, 1, 0)));
    _field_transform->setAttitude(orient);

    // Calculate the view original position in UV.

    // Find the delta compared with when the layer was last rebuilt
    const osg::Vec3f d = toOsg(p - _centerCart);

    // Convert to UV, taking into account that the cloud box UV is 0..1 and the center point is in the center the bottom face
    const osg::Vec3f uv = osg::Vec3f(d.x() / ROUGH_FIELD_WIDTH_M + 0.5, 
                                     d.y() / ROUGH_FIELD_WIDTH_M + 0.5, 
                                     d.z() / (ROUGH_FIELD_HEIGHT * ROUGH_VOXEL_SIZE_M));

    _viewOriginVoxelUniform->set(uv);

    _tick++;
    if (_tick > 1000) {
        if (_fieldDirty) {
            rebuildField();
        }
        _tick = 0;
    }

    return true;
}

// Build the cloud field centered on the current location.
void SGCloudField::rebuildField() {

    // Save off the current location, which will be used in transforms.
    // We will determine the altitude later, so make sure it's 0 for
    // the various coversions between ECF and local coordinates.
    osg::Vec3d centerPos = _field_transform->getPosition();
    SGVec3d p = toSG(centerPos);
    SGGeod geo = SGGeod::fromCart(p);
    _centerCart = SGVec3f(p);

    osg::Quat orient = toOsg(SGQuatd::fromLonLat(geo) * SGQuatd::fromRealImag(0, SGVec3d(0, 1, 0)));
    _field_transform->setAttitude(orient);

    // Convert to the scenegraph orientation where we just rotate around
    // the y axis 180 degrees.
    osg::Matrix matrix = makeZUpFrameRelative(geo);

    if (_cloudPlacementMap.empty()) {
        // Nothing to generate.
        _roughVoxelData = new osg::Image();
        _detailedVoxelData = new osg::Image();
        _fieldDirty = false;
        return;
    }

    std::vector<CloudPlacement> roughFieldList;
    std::vector<CloudPlacement> detailedFieldList;

    for (const auto& [key, value] : _cloudPlacementMap) {
        const CloudPlacement cl = value;

        const SGNewCloud c = std::get<0>(cl);
        osg::Vec3f p = std::get<1>(cl) - centerPos;
        // Transform to Z-up coordinates
        p = matrix * p;

        // Now check if any part is within the X/Y bounds for each of the voxelMaps.
        if ((abs(p.x()) - c._maxWidth < (float) ROUGH_FIELD_WIDTH_M / 2) && (abs(p.y()) - c._maxWidth < (float) ROUGH_FIELD_WIDTH_M / 2)) {
            // Local coordinate cloud placement
            CloudPlacement localCloud = std::make_tuple(c, p);
            if ((abs(p.x()) - c._maxWidth < (float) DETAILED_FIELD_WIDTH_M / 2) && (abs(p.y()) - c._maxWidth < (float) DETAILED_FIELD_WIDTH_M / 2)) {
                detailedFieldList.push_back(localCloud);
            } 
                
            roughFieldList.push_back(localCloud);
        }
    }

    if (roughFieldList.empty() && detailedFieldList.empty()) {
        // Nothing to display, so clean up and return early.
        _roughVoxelData = new osg::Image();
        _detailedVoxelData = new osg::Image();
        _fieldDirty = false;
        return;
    }

    // Determine the heigh of the layer.
    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Rebuilding Clouds. Total: " << roughFieldList.size() << ", detailed: " << detailedFieldList.size());
    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Rough Voxel Map Dimensions " << ROUGH_FIELD_WIDTH << " " << ROUGH_FIELD_WIDTH << " " << ROUGH_FIELD_HEIGHT);
    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Detailed Voxel Map Dimensions " << DETAILED_FIELD_WIDTH << " " << DETAILED_FIELD_WIDTH << " " << DETAILED_FIELD_HEIGHT);

    // We now have an idea of both the size of the voxel map required, and the set of clouds that need to be included.
    const float r = ROUGH_FIELD_WIDTH_M / 2.0;
    const float h = FIELD_HEIGHT_M;
    
    // Update the cloud box to the correct dimensions
    osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(8);
    (*vertices)[0].set( -r, -r, 0.0f);
    (*vertices)[1].set(  r, -r, 0.0f);
    (*vertices)[2].set(  r, -r,  h);
    (*vertices)[3].set( -r, -r,  h);
    (*vertices)[4].set( -r,  r,  h);
    (*vertices)[5].set(  r,  r,  h);
    (*vertices)[6].set(  r,  r, 0.0f);
    (*vertices)[7].set( -r,  r, 0.0f);    

    _cloud_geom->setVertexArray(vertices);

    // Now generate the voxelMaps suitable for these bounds.  Note that the voxel map is symmetrical on X
    _roughVoxelData = new osg::Image();
    _roughVoxelData->allocateImage(ROUGH_FIELD_WIDTH, ROUGH_FIELD_WIDTH, ROUGH_FIELD_HEIGHT, GL_RGBA, GL_FLOAT);

    // The alpha value is use for a Signed Distance Field, and indicates the maximum distance that can be travelled
    // before hitting something in UV coordinates.  We default to 1 pixel, but have to take into account that our
    // voxel space isn't a cube.  This makes it more conservative than it needs to be.
    const float roughSDFMin = 1.0 / (float) max(ROUGH_FIELD_HEIGHT, ROUGH_FIELD_WIDTH);

    // Texture origin
    for (unsigned int k = 0U; k < ROUGH_FIELD_HEIGHT; ++k) {
        for (unsigned int j = 0U; j < ROUGH_FIELD_WIDTH; ++j) {
            for (unsigned int i = 0U; i < ROUGH_FIELD_WIDTH; ++i) {
                _roughVoxelData->setColor(osg::Vec4f(0.0f,0.0f,0.0f,roughSDFMin), i,j,k);

                if ((k > ROUGH_FIELD_HEIGHT * 3 / 4) && (j < ROUGH_FIELD_WIDTH / 4) && (i < ROUGH_FIELD_WIDTH / 4)) {
                    // Test data
                    const SGVec3f cloudCentre = SGVec3f((float) ROUGH_FIELD_WIDTH / 8.0, 
                                                        (float) ROUGH_FIELD_WIDTH / 8.0, 
                                                        (float) ROUGH_FIELD_HEIGHT * 7.0 / 8.0);
                    float cloudDimension = 1.0 - dist(SGVec3f(i,j,k), cloudCentre) / (float) ROUGH_FIELD_WIDTH * 7.0 / 8.0;
                    float cloudType = 0.8;
                    float cloudDensity = 0.8;
                    _roughVoxelData->setColor(osg::Vec4f(cloudDimension,cloudType,cloudDensity,-roughSDFMin), i,j,k);
                }
            }
        }
    }

    _detailedVoxelData = new osg::Image();
    _detailedVoxelData->allocateImage(DETAILED_FIELD_WIDTH, DETAILED_FIELD_WIDTH, DETAILED_FIELD_HEIGHT, GL_RGBA, GL_FLOAT);

    // The alpha value is use for a Signed Distance Field, and indicates the maximum distance that can be travelled
    // before hitting something.  We default to 1 pixel.
    const float detailedSDFMin = 1.0 / (float) max(DETAILED_FIELD_HEIGHT, DETAILED_FIELD_WIDTH);

    for (unsigned int k = 0; k < DETAILED_FIELD_HEIGHT; ++k) {
        for (unsigned int j = 0; j < DETAILED_FIELD_WIDTH; ++j) {
            for (unsigned int i = 0; i < DETAILED_FIELD_WIDTH; ++i) {
                _detailedVoxelData->setColor(osg::Vec4f(0.0f,0.0f,0.0f,detailedSDFMin), i,j,k);
            }
        }
    }


    // Test data - a sparse cloud layer
    SGVec3f cloudCentre = SGVec3f(DETAILED_FIELD_WIDTH * 5 / 8, DETAILED_FIELD_WIDTH * 5 / 8, 59U);
    float cloudSize = dist(SGVec3f(DETAILED_FIELD_WIDTH/2,DETAILED_FIELD_WIDTH/2, 57U), cloudCentre);
    SG_LOG(SG_ENVIRONMENT, SG_ALERT, "Detailed test cloud " << cloudSize);
    for (unsigned int j = DETAILED_FIELD_WIDTH/2; j < DETAILED_FIELD_WIDTH * 3 / 4; ++j) {
        for (unsigned int i = DETAILED_FIELD_WIDTH/2; i < DETAILED_FIELD_WIDTH * 3 / 4; ++i) {
            for (unsigned int k = 57U; k < 62U; ++k) {
                float cloudDimension = 1.0 - dist(SGVec3f(i,j,k), cloudCentre) / cloudSize;
                _detailedVoxelData->setColor(osg::Vec4f(cloudDimension,0.5,0.5,-1.0), i,j,k);
            }
        }
    }

/*
    // Now write the cloud data
    for (CloudPlacement cp : detailedFieldList) {
        // Find the location in the voxel map to write the data.
        SGNewCloud c = std::get<0>(cp);
        osg::Vec3f p = std::get<1>(cp);

        osg::ref_ptr<osg::Image> cloudData = c.getDetailedCloudVoxelData();

        // Cloud locations have an origin in the bottom-center.  However our voxel space has an origin in the TOP left south corner.
        const int fieldOffset = DETAILED_FIELD_WIDTH / 2;
        const int baseVoxelX = std::round(p.x() / DETAILED_VOXEL_SIZE_M) + fieldOffset - cloudData->s() / 2;
        const int baseVoxelY = std::round(p.y() / DETAILED_VOXEL_SIZE_M) + fieldOffset - cloudData->t() / 2;
        const int baseVoxelZ = DETAILED_FIELD_HEIGHT - std::round(p.z() / DETAILED_VOXEL_SIZE_M) - 1;

        //SG_LOG(SG_TERRAIN, SG_ALERT, "Placing detailed cloud at " << baseVoxelX << " " << baseVoxelY << " " << baseVoxelZ );

        for (int k = 0; k < cloudData->r(); ++k) {
            for (int j = 0; j < cloudData->t(); ++j) {
                for (int i = 0; i < cloudData->s(); ++i) {
                    const int x = baseVoxelX + i;
                    const int y = baseVoxelY + j;
                    const int z = baseVoxelZ - k;

                    if ((x >= 0) && (y >= 0) && (z >= 0) && 
                        (x < _detailedVoxelData->s()) && 
                        (y < _detailedVoxelData->t()) && 
                        (z < (int) DETAILED_FIELD_HEIGHT)) {
                        // Within bounds of the detailed voxel map.
                        osg::Vec4f existingColor = _detailedVoxelData->getColor(x, y, z);
                        osg::Vec4f cloudColor = cloudData->getColor(i,j,k);
                        
                        if (cloudColor.x() > existingColor.x()) {
                            _detailedVoxelData->setColor(cloudColor, x, y, z);
                        }
                    }
                }
            }
        }
    }

    // Now write to the ROUGH map 
    for (CloudPlacement cp : roughFieldList) {
        // Find the location in the voxel map to write the data.
        SGNewCloud c = std::get<0>(cp);
        osg::Vec3f p = std::get<1>(cp);

        osg::ref_ptr<osg::Image> cloudData = c.getRoughCloudVoxelData();

        // Cloud locations have an origin in the bottom-center.  However our voxel space has an origin in the bottom left south corner.
        const int fieldOffset = ROUGH_FIELD_WIDTH / 2;

        // Cloud locations have an origin in the bottom-center.  However our voxel space has an origin in the TOP left south corner.
        const int baseVoxelX = std::round(p.x() / ROUGH_VOXEL_SIZE_M) + fieldOffset - cloudData->s() / 2;
        const int baseVoxelY = std::round(p.y() / ROUGH_VOXEL_SIZE_M) + fieldOffset - cloudData->t() / 2;
        const int baseVoxelZ = ROUGH_FIELD_HEIGHT - std::round(p.z() / ROUGH_VOXEL_SIZE_M) - 1;
        //SG_LOG(SG_TERRAIN, SG_ALERT, "Placing rough cloud at " << baseVoxelX << " " << baseVoxelY << " " << baseVoxelZ );

        for (int k = 0; k < cloudData->r(); ++k) {
            for (int j = 0; j < cloudData->t(); ++j) {
                for (int i = 0; i < cloudData->s(); ++i) {

                    const int x = baseVoxelX + i;
                    const int y = baseVoxelY + j;
                    const int z = baseVoxelZ - k;

                    if ((x >= 0) && (y >= 0) && (z >= 0) && 
                        (x < _roughVoxelData->s()) && 
                        (y < _roughVoxelData->t()) && 
                        (z < (int) ROUGH_FIELD_HEIGHT)) {
                        // Within bounds of the rough voxel map.
                        osg::Vec4f existingColor = _roughVoxelData->getColor(x, y, z);
                        osg::Vec4f cloudColor = cloudData->getColor(i,j,k);
                        if (cloudColor.x() > existingColor.x()) {
                            _roughVoxelData->setColor(cloudColor, x, y, z);
                        }
                    }
                }
            }
        }

        _roughVoxelData->setColor(osg::Vec4f(1.0,1.0,1.0,0.0), baseVoxelX, baseVoxelY, baseVoxelZ);
    }

*/    

    osg::ref_ptr<osg::Image> image = osgDB::readRefImageFile("Textures/Sky/cloudnoise.png", simgear::SGReaderWriterOptions::copyOrCreate(nullptr));    

    osg::ref_ptr<osg::Image> image3d = new osg::Image;
    int size = image->t();
    int depth = image->s() / image->t();


    image3d->allocateImage(size, size, depth,
                            image->getPixelFormat(), image->getDataType());

    for (int i = 0; i < depth; ++i) {
        osg::ref_ptr<osg::Image> subimage = new osg::Image;
        subimage->allocateImage(size, size, 1,
                                image->getPixelFormat(), image->getDataType());
        copySubImage(image, size * i, 0, size, size, subimage.get(), 0, 0);
        image3d->copySubImage(0, 0, i, subimage.get());
    }

    image3d->setInternalTextureFormat(image->getInternalTextureFormat());
    image3d = simgear::effect::computeMipmap(image3d.get(), simgear::effect::MipMapTuple( simgear::effect::MipMapFunction::AUTOMATIC, simgear::effect::MipMapFunction::AUTOMATIC, simgear::effect::MipMapFunction::AUTOMATIC, simgear::effect::MipMapFunction::AUTOMATIC ));
    
    
    osg::ref_ptr<osg::Texture3D> noiseTex = new osg::Texture3D;
    noiseTex->setImage(image3d.get());    
    //noiseTex->setImage(cloudnoise);
    noiseTex->setMaxAnisotropy(16.0f);
    noiseTex->setResizeNonPowerOfTwoHint(false);
    noiseTex->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR);
    noiseTex->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
    noiseTex->setWrap(osg::Texture::WRAP_R,osg::Texture::REPEAT);
    noiseTex->setWrap(osg::Texture::WRAP_S,osg::Texture::REPEAT);
    noiseTex->setWrap(osg::Texture::WRAP_T,osg::Texture::REPEAT);
    noiseTex->setTextureHeight(size);
    noiseTex->setTextureWidth(size);
    noiseTex->setTextureDepth(depth);

    osg::ref_ptr<osg::Texture3D> roughTexture  = new osg::Texture3D;
    roughTexture->setImage(_roughVoxelData);
    roughTexture->setMaxAnisotropy(16.0f);
    roughTexture->setResizeNonPowerOfTwoHint(false);
    roughTexture->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR);
    roughTexture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
    roughTexture->setWrap(osg::Texture::WRAP_S,osg::Texture::CLAMP_TO_EDGE);
    roughTexture->setWrap(osg::Texture::WRAP_T,osg::Texture::CLAMP_TO_EDGE);

    osg::ref_ptr<osg::Texture3D> detailedTexture  = new osg::Texture3D;
    detailedTexture->setImage(_detailedVoxelData);
    detailedTexture->setMaxAnisotropy(16.0f);
    detailedTexture->setResizeNonPowerOfTwoHint(false);
    detailedTexture->setFilter(osg::Texture::MIN_FILTER, osg::Texture::LINEAR);
    detailedTexture->setFilter(osg::Texture::MAG_FILTER, osg::Texture::LINEAR);
    detailedTexture->setWrap(osg::Texture::WRAP_S,osg::Texture::CLAMP_TO_EDGE);
    detailedTexture->setWrap(osg::Texture::WRAP_T,osg::Texture::CLAMP_TO_EDGE);

    auto ss = _cloud_geode->getOrCreateStateSet();
    ss->setTextureAttributeAndModes(0, roughTexture);
    ss->setTextureAttributeAndModes(1, detailedTexture);
    ss->setTextureAttributeAndModes(2, noiseTex);

    _field_root->dirtyBound();
    _fieldDirty = false;
}

bool SGCloudField::repositionCloud(int index, float lon, float lat, float alt) {
    return repositionCloud(index, lon, lat, alt, 0.0f, 0.0f);
}

bool SGCloudField::repositionCloud(int index, float lon, float lat, float alt, float x, float y) {

    if (_cloudPlacementMap.contains(index)) {
        CloudPlacement cp = _cloudPlacementMap.at(index);
        removeCloud(index);
        SGNewCloud c = std::get<0>(cp);
        addCloud(c, index, lon, lat, alt, x, y);
        return true;
    } else {
        return false;
    }
}

bool SGCloudField::isDefined3D(void) {
    return (! _cloudPlacementMap.empty());
}

osg::Vec4f SGCloudField::getRoughCloudColor(unsigned int i, unsigned int j, unsigned int k) {
    if ((i < ROUGH_FIELD_WIDTH) && (j < ROUGH_FIELD_WIDTH) && (k < ROUGH_FIELD_HEIGHT)) {
        return _roughVoxelData->getColor(i, j, k);
    } else {
        return osg::Vec4f(0,0,0,0);
    }
}

osg::Vec4f SGCloudField::getDetailedCloudColor(unsigned int i, unsigned int j, unsigned int k) {
    if ((i < DETAILED_FIELD_WIDTH) && (j < DETAILED_FIELD_WIDTH) && (k < DETAILED_FIELD_HEIGHT)) {
        return _detailedVoxelData->getColor(i, j, k);
    } else {
        return osg::Vec4f(0,0,0,0);
    }
}

void SGCloudField::copySubImage(const osg::Image* srcImage, int src_s, int src_t, int width, int height,
                 osg::Image* destImage, int dest_s, int dest_t)
{
    for(int row = 0; row<height; ++row)
    {
        const unsigned char* srcData = srcImage->data(src_s, src_t+row, 0);
        unsigned char* destData = destImage->data(dest_s, dest_t+row, 0);
        memcpy(destData, srcData, (width*destImage->getPixelSizeInBits())/8);
    }
}
