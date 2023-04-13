///@file
/// Subclass of Pango::FontMap to load fonts from FGData, aircraft and addons through OSG
//
// Copyright (C) 2023  TheFGFSEagle <thefgfseagle@gmail.com>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301, USA

#include <set>

#include <glib-object.h>
#include <pango/pango-fontmap.h>

#include <simgear/props/props.hxx>
#include <simgear/props/props_io.hxx>
#include <simgear/misc/ResourceManager.hxx>
#include <simgear/debug/ErrorReportingCallback.hxx>
#include "PangoFontMapOSG.hxx"

G_DEFINE_TYPE(FontMapOSG, font_map_osg, PANGO_TYPE_FONT_MAP);
#define TYPE_FONT_MAP_OSG (font_map_osg_get_type())
#define FONT_MAP_OSG(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), TYPE_FONT_MAP_OSG, FontMapOSG))
#define IS_FONT_MAP_OSG(object) (G_TYPE_CHECK_INSTANCE_TYPE((object), TYPE_FONT_MAP_OSG))

static GObjectClass* _pangoClass = 0;

void font_map_osg_init(FontMapOSG* priv) {
}

void font_map_osg_finalize(GObject* object) {
	// FontMap* priv = FONT_MAP(object);
	G_OBJECT_CLASS(_pangoClass)->finalize(object);
}

void font_map_osg_class_init(FontMapOSGClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = font_map_osg_finalize;
	PangoFontMapClass* font_map_class = PANGO_FONT_MAP_CLASS(klass);
	_pangoClass = static_cast<GObjectClass*>(g_type_class_peek_parent(klass));
	font_map_class->list_families = &PangoFontMapOSG::c_list_families;
	font_map_class->load_font = &PangoFontMapOSG::c_load_font;
}

std::map<PangoFontMap*, PangoFontMapOSG*> PangoFontMapOSG::_fontmapMap;

PangoFontMapOSG* PangoFontMapOSG::getFontMap(PangoFontMap* fontmap) {
	if (_fontmapMap.count(fontmap)) {
		return _fontmapMap[fontmap];
	} else {
		return nullptr;
	}
}

PangoFontMapOSG::PangoFontMapOSG() {
	_fontmap = PANGO_FONT_MAP(static_cast<FontMapOSG*>(g_object_new(PANGO_TYPE_FONT_MAP, 0)));
	_fontmapMap[_fontmap] = this;
}

PangoFontMapOSG::~PangoFontMapOSG() {
	_fontmapMap.erase(_fontmap);
}

PangoFont* PangoFontMapOSG::load_font(PangoContext* context, const PangoFontDescription* desc) {
	return nullptr;
}

void PangoFontMapOSG::list_families(PangoFontFamily*** families, int* n_families) {
	const SGPath fontmapXMLPath = simgear::ResourceManager::instance()->findPath("Fonts/fontmap.xml");
	if (fontmapXMLPath.isNull()) {
		simgear::reportFailure(
			simgear::LoadFailure::NotFound,
			simgear::ErrorCode::LoadingTexture,
			"PangoFontMapOSG couldn't find fontmap file 'Fonts/fontmap.xml'"
		);
		return;
	}

	SGPropertyNode* fontmapXML = new SGPropertyNode();
	readProperties(fontmapXMLPath, fontmapXML);
	if (!fontmapXML) {
		SG_LOG(SG_IO, SG_ALERT, "Failed loading fontmap from '" << fontmapXMLPath.utf8Str() << "'");
		return;
	}

	simgear::PropertyList fonts = fontmapXML->getChildren("font");
	std::set<std::string> familyNames;
	for (simgear::PropertyList::iterator it = fonts.begin(); it != fonts.end(); it++) {
		familyNames.insert((*it)->getStringValue("family", ""));
	}
	SG_LOG(SG_GENERAL, SG_ALERT, "families " << (*familyNames.begin()));
}


