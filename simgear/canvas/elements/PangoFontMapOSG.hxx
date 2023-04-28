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
		static PangoFontMapOSG* getFontMap(PangoFontMap*);

		static void c_list_families(PangoFontMap* fontmap, PangoFontFamily*** families, int* n_families) {
			PangoFontMapOSG* fontmapOSG = getFontMap(fontmap);
			if (!fontmapOSG) {
				return;
			}
			fontmapOSG->list_families(families, n_families);
		};
		static PangoFont* c_load_font(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc) {
			PangoFontMapOSG* fontmapOSG = getFontMap(fontmap);
			if (!fontmapOSG) {
				return nullptr;
			}
			return fontmapOSG->load_font(context, desc);
		};
		static PangoFontset* c_load_fontset(PangoFontMap* fontmap, PangoContext* context, const PangoFontDescription* desc, PangoLanguage* language) {
			PangoFontMapOSG* fontmapOSG = getFontMap(fontmap);
			if (!fontmapOSG) {
				return nullptr;
			}
			return fontmapOSG->load_fontset(context, desc, language);
		};

		PangoFont* load_font(PangoContext* context, const PangoFontDescription* desc);
		PangoFontset* load_fontset(PangoContext* context, const PangoFontDescription* desc, PangoLanguage* language);
		void list_families(PangoFontFamily*** families, int* n_families);

		std::string path_for_description(const PangoFontDescription* desc);

		PangoFontMap* _fontmap;
	private:
		PangoFontMapOSG();

		static std::map<PangoFontMap*, PangoFontMapOSG*> _fontmapMap;
		std::map<std::string, PangoFontOSG*> _fontCache;
};

#endif // PANGO_FONT_MAP_OSG_HXX
