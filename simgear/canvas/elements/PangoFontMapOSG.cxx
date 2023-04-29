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
#include <pango/pango-fontset-simple.h>
#include <pango/pangoft2.h>

#include <simgear/props/props.hxx>
#include <simgear/props/props_io.hxx>
#include <simgear/misc/ResourceManager.hxx>
#include "PangoFontMapOSG.hxx"
#include "PangoFontOSG.hxx"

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

PangoFont* load_font(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc) {
	return PangoFontMapOSG::c_load_font(fontmap, context, desc);
}
void list_families(PangoFontMap* fontmap, PangoFontFamily*** families, int* n_families) {
	PangoFontMapOSG::c_list_families(fontmap, families, n_families);
}

void font_map_osg_class_init(FontMapOSGClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = font_map_osg_finalize;
	PangoFontMapClass* font_map_class = PANGO_FONT_MAP_CLASS(klass);
	_pangoClass = static_cast<GObjectClass*>(g_type_class_peek_parent(klass));
	font_map_class->list_families = &PangoFontMapOSG::c_list_families;
	font_map_class->load_font = &load_font;
	//font_map_class->load_fontset = &PangoFontMapOSG::c_load_fontset;
	font_map_class->shape_engine_type = "PangoRendererCanvas";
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
	_fontmap = PANGO_FONT_MAP(static_cast<FontMapOSG*>(g_object_new(TYPE_FONT_MAP_OSG, 0)));
	_fontmapMap[_fontmap] = this;
}

PangoFontMapOSG::~PangoFontMapOSG() {
	_fontmapMap.erase(_fontmap);
}

PangoFont* PangoFontMapOSG::load_font(PangoContext* context, const PangoFontDescription* desc) {
	char* str = pango_font_description_to_string(desc);
	SG_LOG(SG_GENERAL, SG_ALERT, "PangoFontMapOSG::load_font family=" << str);
	g_free(str);
	if (!_fontCache.count(str)) {
		_fontCache[str] = new PangoFontOSG(this, desc);
	}
	PangoFont* ret = PANGO_FONT(_fontCache[str]->gobj());
	SG_LOG(SG_GENERAL, SG_ALERT, "PangoFontMapOSG::load_font ret = " << ret << " " << _fontCache[str]->gobj());
	return ret;
}

PangoFontset* PangoFontMapOSG::load_fontset(PangoContext* context, const PangoFontDescription* desc, PangoLanguage* language) {
	/*PangoFontsetSimple* fontset = pango_fontset_simple_new(language);
	PangoFontDescription* tmp_desc = pango_font_description_copy_static(desc);

	const char* family = pango_font_description_get_family(desc);
	char** families = g_strsplit(family ? family : "", ",", -1);

	for (int i = 0; families[i]; i++) {
		char **aliases;
		int n_aliases;
		PangoFont *font;

		pango_lookup_aliases (family, &aliases, &n_aliases);

		if (n_aliases) {
			for (j = 0; j < n_aliases; j++) {
				pango_font_description_set_family_static(desc, aliases[j]);
				font = pango_font_map_load_font(fontmap, context, desc);
				if (font) {
					pango_fontset_simple_append(fonts, font);
				}
			}
		} else {
			pango_font_description_set_family_static((PangoFontDescription*)desc, family);
			font = load_font(context, desc);
			if (font) {
				pango_fontset_simple_append(fontset, font);
			}
		}
	}
	g_strfreev (families);

	return PANGO_FONTSET(fontset);*/
        char *str = pango_font_description_to_string(desc);
        const char* lang = pango_language_to_string(language);
	SG_LOG(SG_GENERAL, SG_ALERT, "PangoFontMapOSG::load_fontset desc=" << str);
        g_free(str);
        auto fontset = pango_fontset_simple_new(language);
        pango_fontset_simple_append(fontset, load_font(context, desc));
        return PANGO_FONTSET(fontset);
}

std::string PangoFontMapOSG::path_for_description(const PangoFontDescription* desc) {
	/*const SGPath fontPath = simgear::ResourceManager::instance()->findPath("Fonts/Noto/NotoSans-Regular.ttf");
	if (fontPath.isNull()) {
		SG_LOG(SG_IO, SG_ALERT, "PangoFontMapOSG couldn't find fontmap file '" << fontPath.utf8Str());
		return "";
	}
	return fontPath.utf8Str();*/
	std::string family = pango_font_description_get_family(desc);
	PangoStyle style = pango_font_description_get_style(desc);
	PangoWeight weight = pango_font_description_get_weight(desc);
	std::string path = "LiberationFonts/" + family + "-";
	if (weight == PANGO_WEIGHT_BOLD) {
		path += "Bold";
	}
	if (style == PANGO_STYLE_ITALIC or style == PANGO_STYLE_OBLIQUE) {
		path += "Italic";
	} else if (weight == PANGO_WEIGHT_NORMAL and style == PANGO_STYLE_NORMAL) {
		path += "Regular";
	}
	path += ".ttf";
	return path;
}

void PangoFontMapOSG::list_families(PangoFontFamily*** families, int* n_families) {
	const SGPath fontmapXMLPath = simgear::ResourceManager::instance()->findPath("Fonts/fontmap.xml");
	if (fontmapXMLPath.isNull()) {
		SG_LOG(SG_IO, SG_ALERT, "PangoFontMapOSG couldn't find fontmap file 'Fonts/fontmap.xml'");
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
	*n_families = familyNames.size();
}


