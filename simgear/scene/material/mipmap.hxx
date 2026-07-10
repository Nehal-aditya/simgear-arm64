// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2010 Frederic Bouvier

#pragma once

#include <tuple>

#include <simgear/props/propsfwd.hxx>
#include <simgear/scene/SGSceneFwd.hxx>

namespace simgear {

namespace effect {
    enum MipMapFunction {
        AUTOMATIC,
        AVERAGE,
        SUM,
        PRODUCT,
        MIN,
        MAX
    };
    enum ImageInternalFormat {
        Unspecified,
        Normalized,
    };

typedef std::tuple<MipMapFunction, MipMapFunction, MipMapFunction, MipMapFunction> MipMapTuple;

MipMapTuple makeMipMapTuple(Effect* effect, const SGPropertyNode* props,
                      const SGReaderWriterOptions* options);
osg::Image* computeMipmap( osg::Image* image, MipMapTuple attrs );
} // namespace effect

} // namespace simgear
