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

#ifndef _CLOUDFIELD_HXX
#define _CLOUDFIELD_HXX

#include <simgear/compiler.h>
#include <vector>
#include <map>

#include <osgDB/ReaderWriter>

#include <osg/ref_ptr>
#include <osg/Array>
#include <osg/Geometry>
#include <osg/Group>
#include <osg/Switch>

namespace osg
{
        class StateSet;
        class Vec4f;
}

#include <simgear/math/SGMath.hxx>
#include <simgear/misc/sg_path.hxx>
#include <simgear/scene/material/EffectGeode.hxx>
#include <simgear/scene/sky/newcloud.hxx>
#include <simgear/structure/Singleton.hxx>

using std::vector;


namespace simgear
{
    class EffectGeode;
}

/**
 * A layer of 3D clouds, defined by lat/lon/alt.
 */
class SGCloudField {

private:

  typedef std::tuple<SGNewCloud, osg::Vec3f> CloudPlacement;

  typedef std::unordered_map<int, CloudPlacement> CloudPlacementMap;

  float Rnd(float);

  // this is a relative position only, with that we can move all clouds at once
  SGVec3f relative_position;

  osg::ref_ptr<osg::Group> _field_root;
  osg::ref_ptr<osg::PositionAttitudeTransform> _field_transform;
  osg::ref_ptr<osg::PositionAttitudeTransform> _altitude_transform;
  osg::ref_ptr<simgear::EffectGeode> _cloud_geode;
  osg::ref_ptr<osg::Geometry> _cloud_geom;


  // Height of the voxel maps
  unsigned int _roughVoxelMapHeight = 1;
  unsigned int _detailedVoxelMapHeight;
  osg::ref_ptr<osg::Image> _roughVoxelData;
  osg::ref_ptr<osg::Image> _detailedVoxelData;

  CloudPlacementMap _cloudPlacementMap;
  bool _fieldDirty;
  SGGeod _center;

  osg::Vec3f old_pos;
  osg::Vec3f old_pos_accumulated;

  void applyVisRangeAndCoverage(void);

public:

  // Voxel Size
  const static unsigned int DETAILED_VOXEL_SIZE_M = 50;
  const static unsigned int ROUGH_VOXEL_SIZE_M = 200;

  // Detailed field size in voxel units.  10km x 10km x 3000m
  const static unsigned int DETAILED_FIELD_WIDTH_M = 10000;
  //const static unsigned int DETAILED_FIELD_HEIGHT_M = 3000;
  constexpr static unsigned int DETAILED_FIELD_WIDTH = DETAILED_FIELD_WIDTH_M / DETAILED_VOXEL_SIZE_M;
  //constexpr static unsigned int DETAILED_FIELD_HEIGHT = DETAILED_FIELD_HEIGHT_M / DETAILED_VOXEL_SIZE_M;

  // Rough field size in voxel units. 100km x 100km x 3000m
  const static unsigned int ROUGH_FIELD_WIDTH_M = 100000;
  //const static unsigned int ROUGH_FIELD_HEIGHT_M = 3000;
  constexpr static unsigned int ROUGH_FIELD_WIDTH = ROUGH_FIELD_WIDTH_M / DETAILED_VOXEL_SIZE_M;
  //constexpr static unsigned int ROUGH_FIELD_HEIGHT = ROUGH_FIELD_HEIGHT_M / DETAILED_VOXEL_SIZE_M;

	SGCloudField();
	virtual ~SGCloudField();

	void clear(void);
	bool isDefined3D(void);

	// add one cloud, data is not copied, ownership given
	void addCloud( SGVec3f& pos, SGNewCloud cloud);

  /**
	 * Add a new cloud with a given index at a specific point defined by lon/lat and an x/y offset
	 */

  bool addCloud(SGNewCloud cloud, int index, float lon, float lat, float alt, float x, float y);
  bool addCloud(SGNewCloud cloud, int index, SGGeod loc, float x, float y);
  bool addCloud(SGNewCloud cloud, int index, float lon, float lat, float alt);
  bool addCloud(SGNewCloud cloud, int index, SGGeod loc);
  
	// Cloud handling functions.
  bool removeCloud(int index);
  bool repositionCloud(int index, float lon, float lat, float alt);
  bool repositionCloud(int index, float lon, float lat, float alt, float x, float y);

  void buildField(SGGeod center);

  /**
    * reposition the cloud layer at the specified origin and
    * orientation.
    * @param p position vector
    * @param up the local up vector
    * @param lon specifies a rotation about the Z axis
    * @param lat specifies a rotation about the new Y axis
    * @param dt the time elapsed since the last call
    * @param asl altitude of the layer
    * @param speed of cloud layer movement (due to wind)
    * @param direction of cloud layer movement (due to wind)
    */
  bool reposition( const SGVec3f& p, const SGVec3f& up,
            double lon, double lat, double dt, int asl, float speed, float direction);

  osg::Group* getNode() { return _field_root.get(); }

  // visibility distance for clouds in meters
  static float CloudVis;

  static SGVec3f view_vec, view_X, view_Y;

  static double timer_dt;
  static float fieldSize;
  static bool wrap;
  static float _view_distance;

  static bool getWrap(void) { return wrap; }
  static void setWrap(bool w) { wrap = w; }

  static float getVisRange(void) { return _view_distance; }
  static void setVisRange(float d) { _view_distance = d; }
  void applyVisAndLoDRange(void);
};

#endif // _CLOUDFIELD_HXX
