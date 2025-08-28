// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2010 James Turner <james@flightgear.com>

#include "simgear/props/props.hxx"
#include "simgear_config.h"

#include "propertyObject.hxx"

#include <simgear/structure/exception.hxx>

namespace simgear
{

SGPropertyNode* static_defaultRoot = NULL;

void PropertyObjectBase::setDefaultRoot(SGPropertyNode* aRoot)
{
  static_defaultRoot = aRoot;
}

PropertyObjectBase::PropertyObjectBase() = default;

PropertyObjectBase::PropertyObjectBase(const PropertyObjectBase& other) : _path(other._path),
                                                                          _prop(other._prop)
{

}

PropertyObjectBase::PropertyObjectBase(const std::string& aChild) : _path(aChild)
{
}

PropertyObjectBase::PropertyObjectBase(SGPropertyNode* aNode, const std::string& aChild) : _path(aChild),
                                                                                           _prop(aNode)
{

}

SGPropertyNode_ptr PropertyObjectBase::node(bool aCreate) const
{
    if (_path.empty()) { // already resolved
        return _prop;
    }

    SGPropertyNode_ptr r = _prop.valid() ? _prop.get() : static_defaultRoot;
    auto prop = r->getNode(_path, aCreate);

    if (prop) {
        // resolve worked, we will cache from now on, so clear _path and cache prop
        _path.clear();
        _prop = prop;
    }

  return prop;
}

SGPropertyNode_ptr PropertyObjectBase::getOrThrow() const
{
    auto n = node(false);
    if (!n) {
        std::string path;
        if (_prop) {
            path = _prop->getPath();
            if (!_path.empty()) {
                path += '/';
            }
        }

        if (!_path.empty()) {
            path += _path;
        }

        throw sg_exception("PropertyObjectBase::getOrThrow: Unknown property:" + path);
    }

  return n;
}

} // namespace simgear
