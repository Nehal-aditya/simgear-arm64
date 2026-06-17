// SGSceneFeatures.cxx -- Configuration model for scene
//
// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2006 Mathias Froehlich

#ifndef SG_SCENE_FEATURES_HXX
#define SG_SCENE_FEATURES_HXX

#include <simgear/structure/SGReferenced.hxx>
#include <string>
#include <simgear/misc/sg_path.hxx>

namespace osg { class Texture; }

class SGSceneFeatures : public SGReferenced {
public:
    static SGSceneFeatures* instance();

    enum TextureCompression {
        DoNotUseCompression,
        UseARBCompression,
        UseDXT1Compression,
        UseDXT3Compression,
        UseDXT5Compression
    };

    int getMaxTextureSize() const { return _MaxTextureSize; }
    void setMaxTextureSize(const int maxTextureSize) { _MaxTextureSize = maxTextureSize; }

    SGPath getTextureCompressionPath() const { return _TextureCompressionPath; }
    void setTextureCompressionPath(const SGPath path) { _TextureCompressionPath = path; }

    bool getTextureCacheActive() const { return _TextureCacheActive; }
    void setTextureCacheActive(const bool val) { _TextureCacheActive = val; }

    bool getTextureCacheCompressionActive() const { return _TextureCacheCompressionActive; }
    void setTextureCacheCompressionActive(const bool val) { _TextureCacheCompressionActive = val; }

    bool getTextureCacheCompressionActiveTransparent() const { return _TextureCacheCompressionActiveTransparent; }
    void setTextureCacheCompressionActiveTransparent(const bool val) { _TextureCacheCompressionActiveTransparent = val; }

    void setTextureCompression(TextureCompression textureCompression) { _textureCompression = textureCompression; }
    TextureCompression getTextureCompression() const { return _textureCompression; }

    // modify the texture compression on the texture parameter
    void applyTextureCompression(osg::Texture* texture) const;

    bool getVPBActive() const { return _VPBActive; }
    void setVPBActive(const bool val) { _VPBActive = val; }

    float getVPBConstraintGap() const { return _VPBConstraintGap; }
    void  setVPBConstraintGap(const float val) { _VPBConstraintGap = val; }

    float getVPBSampleRatio() const { return _VPBSampleRatio; }
    void  setVPBSampleRatio(const float val) { _VPBSampleRatio = val; }

    float getVPBVerticalScale() const { return _VPBVerticalScale; }
    void  setVPBVerticalScale(const float val) { _VPBVerticalScale = val; }

    void setEnablePointSpriteLights(bool enable)
    {
        _pointSpriteLights = enable;
    }
    bool getEnablePointSpriteLights() const
    {
        return _pointSpriteLights;
    }
    bool getEnablePointSpriteLights(unsigned contextId) const
    {
        if (!_pointSpriteLights)
            return false;
        return getHavePointSprites(contextId);
    }

    void setEnableTriangleDirectionalLights(bool enable)
    {
        _triangleDirectionalLights = enable;
    }
    bool getEnableTriangleDirectionalLights() const
    {
        return _triangleDirectionalLights;
    }
    bool getEnableTriangleDirectionalLights(unsigned contextId) const
    {
        if (!_triangleDirectionalLights)
            return false;
        return getHaveTriangleDirectionals(contextId);
    }

    void setEnableDistanceAttenuationLights(bool enable)
    {
        _distanceAttenuationLights = enable;
    }
    bool getEnableDistanceAttenuationLights(unsigned contextId) const
    {
        if (!_distanceAttenuationLights)
            return false;
        return getHavePointParameters(contextId);
    }

    void setEnableShaderLights(bool enable)
    {
        _shaderLights = enable;
    }
    bool getEnableShaderLights(unsigned contextId) const
    {
        if (!_shaderLights)
            return false;
        return getHaveShaderPrograms(contextId);
    }

    void setTextureFilter(int max)
    {
        _textureFilter = max;
    }
    int getTextureFilter() const
    {
        return _textureFilter;
    }

protected:
    bool getHavePointSprites(unsigned contextId) const;
    bool getHaveTriangleDirectionals(unsigned contextId) const;
    bool getHaveFragmentPrograms(unsigned contextId) const;
    bool getHaveVertexPrograms(unsigned contextId) const;
    bool getHaveShaderPrograms(unsigned contextId) const;
    bool getHavePointParameters(unsigned contextId) const;

private:
    SGSceneFeatures();
    SGSceneFeatures(const SGSceneFeatures&);
    SGSceneFeatures& operator=(const SGSceneFeatures&);

    TextureCompression _textureCompression;
    int _MaxTextureSize;
    SGPath _TextureCompressionPath;
    bool _TextureCacheCompressionActive;
    bool _TextureCacheCompressionActiveTransparent;
    bool _TextureCacheActive;
    bool _shaderLights;
    bool _pointSpriteLights;
    bool _triangleDirectionalLights;
    bool _distanceAttenuationLights;
    int  _textureFilter;
    bool _VPBActive;
    float _VPBConstraintGap;
    float _VPBSampleRatio;
    float _VPBVerticalScale;
};

#endif
