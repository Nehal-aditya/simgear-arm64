// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::FontMap to load fonts from FGData, aircraft and addons through OSG
 */

#include <hb-ot.h>
#include <hb.h>
#include <pango/pango-font.h>
#include <set>

#include <glib-object.h>
#include <pango/pango-fontmap.h>

#include <simgear/debug/debug_types.h>
#include <simgear/misc/sg_dir.hxx>
#include <simgear/props/props.hxx>
#include <simgear/props/props_io.hxx>
#include <simgear/misc/ResourceManager.hxx>
#include "PangoFontMapOSG.hxx"
#include "PangoFontOSG.hxx"

namespace scpango = simgear::canvas::pango;

struct _PangoFontMapOSG {
	PangoFontMap parent_instance;
};
struct _PangoFontMapOSGClass {
	PangoFontMapClass class_instance;
};

G_DEFINE_TYPE(_PangoFontMapOSG, pango_font_map_osg, PANGO_TYPE_FONT_MAP);
#define PANGO_TYPE_FONT_MAP_OSG (pango_font_map_osg_get_type())
#define PANGO_FONT_MAP_OSG(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), PANGO_TYPE_FONT_MAP_OSG, _PangoFontMapOSG))
#define IS_PANGO_FONT_MAP_OSG(object) (G_TYPE_CHECK_INSTANCE_TYPE((object), PANGO_TYPE_FONT_MAP_OSG))

static GObjectClass* _pangoClass = 0;

static void pango_font_map_osg_init(_PangoFontMapOSG* priv) {
}

static void pango_font_map_osg_finalize(GObject* object) {
	G_OBJECT_CLASS(_pangoClass)->finalize(object);
}

static void pango_font_map_osg_list_families(PangoFontMap* fontmap, PangoFontFamily*** families, int* n_families) {
	scpango::PangoFontMapOSG* fontmapOSG = scpango::PangoFontMapOSG::instance();
	if (!fontmapOSG) {
		return;
	}
	fontmapOSG->listFamilies(families, n_families);
};
static PangoFont* pango_font_map_osg_load_font(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc) {
	scpango::PangoFontMapOSG* fontmapOSG = scpango::PangoFontMapOSG::instance();
	if (!fontmapOSG) {
		return nullptr;
	}
	return fontmapOSG->loadFont(context, desc);
};

static void pango_font_map_osg_class_init(_PangoFontMapOSGClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = pango_font_map_osg_finalize;
	PangoFontMapClass* font_map_class = PANGO_FONT_MAP_CLASS(klass);
	_pangoClass = static_cast<GObjectClass*>(g_type_class_peek_parent(klass));
	font_map_class->list_families = &pango_font_map_osg_list_families;
	font_map_class->load_font = &pango_font_map_osg_load_font;
	font_map_class->shape_engine_type = "PangoRendererCanvas";
}


namespace simgear::canvas::pango {
	PangoFontMapOSG::PangoFontMapOSG() {
		_fontmap = PANGO_FONT_MAP(static_cast<_PangoFontMapOSG*>(g_object_new(PANGO_TYPE_FONT_MAP_OSG, 0)));
		rescan();
	}

	PangoFontMapOSG::~PangoFontMapOSG() {
	}

	void PangoFontMapOSG::addFont(const SGPath& fontFile) {
		if (!fontFile.isFile()) {
			return;
		}

		hb_blob_t* blob = hb_blob_create_from_file(fontFile.c_str());
		if (blob == hb_blob_get_empty()) {
			SG_LOG(SG_GUI, SG_ALERT, "PangoFontMapOSG: hb_blob_create_from_file() failed to load font file '" << fontFile << "' !");
			return;
		}

		hb_face_t* face = hb_face_create(blob, 0);
		hb_font_t* font = hb_font_create(face);
		
		char rawname[128];
		unsigned int rawnameLen = 128;
		hb_ot_name_get_utf8(face, HB_OT_NAME_ID_FONT_FAMILY, HB_LANGUAGE_INVALID, &rawnameLen, rawname);
		std::string name = std::string(rawname, rawnameLen);
		float italic = hb_style_get_value(font, HB_STYLE_TAG_ITALIC);
		float weight = hb_style_get_value(font, HB_STYLE_TAG_WEIGHT);

		FontData data;
		data.path = fontFile;
		data.family = name;
		data.style = italic == 0 ? PANGO_STYLE_NORMAL : PANGO_STYLE_ITALIC;
		data.weight = weight == 1 ? PANGO_WEIGHT_BOLD : (PangoWeight)weight;
		_fontRegistry.push_back(data);

		SG_LOG(SG_GUI, SG_ALERT, data.path << " family " << data.family << " italic " << data.style << " weight " << data.weight);

		hb_face_destroy(face);
		hb_blob_destroy(blob);
		hb_font_destroy(font);
	}

	void PangoFontMapOSG::scanPathForFontFiles(const simgear::Dir& dir) {
		for (SGPath c: dir.children()) {
			if (c.isDir()) {
				scanPathForFontFiles(c);
			} else {
				if (c.lower_extension() == "ttf") {
					addFont(c);
				}
			}
		}
	}

	void PangoFontMapOSG::rescan() {
		auto basePaths = simgear::ResourceManager::instance()->basePaths();
		for (SGPath p: basePaths) {
			scanPathForFontFiles(p / "Fonts");
		}
	}

	PangoFont* PangoFontMapOSG::loadFont(PangoContext* context, const PangoFontDescription* desc) {
		char* str = pango_font_description_to_string(desc);
		if (!_fontCache.count(str)) {
			_fontCache[str] = std::make_shared<PangoFontOSG>(this, desc);
		}
		PangoFont* ret = _fontCache[str]->gobj();
		return ret;
	}

	const SGPath& PangoFontMapOSG::pathForDescription(const PangoFontDescription* desc) const {
		std::string family = pango_font_description_get_family(desc);
		PangoStyle style = pango_font_description_get_style(desc);
		PangoWeight weight = pango_font_description_get_weight(desc);
		for (const FontData& data: _fontRegistry) {
			if (data.family == family && data.style == style && data.weight == weight) {
				return data.path;
			}
		}
		return SGPath::nullPath();
	}

	void PangoFontMapOSG::listFamilies(PangoFontFamily*** families, int* n_families) const {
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
		*n_families = familyNames.size();
	}
}
