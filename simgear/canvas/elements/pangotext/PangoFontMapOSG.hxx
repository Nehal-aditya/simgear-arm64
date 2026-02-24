// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::FontMap to load fonts from FGData, aircraft and addons through OSG
 */

#ifndef PANGO_FONT_MAP_OSG_HXX
#define PANGO_FONT_MAP_OSG_HXX

#include <string>
#include <map>

#include <pango/pango-context.h>
#include <pango/pango-font.h>
#include <pango/pango-fontmap.h>

#include <osgText/Font>

//#include "PangoFontOSG.hxx"
class PangoFontOSG;

struct FontMapOSG {
	PangoFontMap parent_instance;
};
//! Another internal-use-only struct for interfacing with Pango. Ignore this.
struct FontMapOSGClass {
	PangoFontMapClass class_instance;
};

class PangoFontMapOSG {
	public:
		static PangoFontMapOSG* instance() {
			static PangoFontMapOSG* _instance = new PangoFontMapOSG();
			return _instance;
		};
		PangoFontMapOSG(PangoFontMapOSG const&) = delete;
		void operator=(PangoFontMapOSG const&) = delete;

		~PangoFontMapOSG();

		static void c_list_families(PangoFontMap* fontmap, PangoFontFamily*** families, int* n_families) {
			PangoFontMapOSG* fontmapOSG = instance();
			if (!fontmapOSG) {
				return;
			}
			fontmapOSG->list_families(families, n_families);
		};
		static PangoFont* c_load_font(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc) {
			PangoFontMapOSG* fontmapOSG = instance();
			if (!fontmapOSG) {
				return nullptr;
			}
			return fontmapOSG->load_font(context, desc);
		};
		static PangoFontset* c_load_fontset(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc, PangoLanguage* language) {
			PangoFontMapOSG* fontmapOSG = instance();
			if (!fontmapOSG) {
				return nullptr;
			}
			return fontmapOSG->load_fontset(context, desc, language);
		};

		PangoFont* load_font(PangoContext* context, const PangoFontDescription* desc);
		PangoFontset* load_fontset(PangoContext* context, const PangoFontDescription* desc, PangoLanguage* language);
		void list_families(PangoFontFamily*** families, int* n_families);

		std::string path_for_description(const PangoFontDescription* desc);

		PangoFontMap* gobj() {
			return _fontmap;
		}

	private:
		PangoFontMap* _fontmap;
		PangoFontMapOSG();
		std::map<std::string, PangoFontOSG*> _fontCache;
};

#endif // PANGO_FONT_MAP_OSG_HXX
