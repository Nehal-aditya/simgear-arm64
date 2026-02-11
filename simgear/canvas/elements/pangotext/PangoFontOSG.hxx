///@file
/// Subclass of Pango::Font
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

#ifndef PANGO_FONT_OSG_HXX
#define PANGO_FONT_OSG_HXX

#include <map>

#include <pango/pango-font.h>
#include <pango/pango-fontmap.h>

#include <osgText/Font>

#include <simgear/canvas/canvas_fwd.hxx>
#include "PangoFontMapOSG.hxx"

PangoFontMetrics* pango_font_metrics_new();

struct FontOSG {
	PangoFont parent_instance;
	PangoFontDescription* desc;
};
//! Another internal-use-only struct for interfacing with Pango. Ignore this.
struct FontOSGClass {
	PangoFontClass parent_class;
};

PangoFontDescription* font_osg_describe_absolute(PangoFont* font);

class PangoFontOSG {
	public:
		PangoFontOSG(PangoFontMapOSG* fontmap, const PangoFontDescription *desc);
		~PangoFontOSG();
		static PangoFontOSG* getFont(PangoFont* font);
		static PangoFontOSG* getFont(const std::string& desc);

		static PangoFontMetrics* c_get_metrics(PangoFont* font, PangoLanguage* language) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return nullptr;
			}
			return instance->get_metrics(language);
		}
		static void c_get_glyph_extents(PangoFont* font, PangoGlyph glyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return;
			}
			instance->get_glyph_extents(glyph, ink_rect, logical_rect);
		}
		static PangoFontMap* c_get_font_map(PangoFont* font) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return nullptr;
			}
			return instance->get_font_map();
		}
		static void c_get_features(PangoFont* font, hb_feature_t* features, guint len, guint* num_features) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return;
			}
			instance->get_features(features, len, num_features);
		}
		static PangoCoverage* c_get_coverage(PangoFont* font, PangoLanguage* language) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return nullptr;
			}
			return instance->get_coverage(language);
		}
		static PangoFontDescription* c_describe_absolute(PangoFont* font) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return nullptr;
			}
			return instance->describe_absolute();
		}
		static hb_font_t* c_create_hb_font(PangoFont* font) {
			PangoFontOSG* instance = getFont(font);
			if (!instance) {
				return nullptr;
			}
			return instance->create_hb_font();
		}

		PangoFontMetrics* get_metrics(PangoLanguage* language);
		void get_glyph_extents(PangoGlyph glyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect);
		PangoFontMap* get_font_map();
		void get_features(hb_feature_t* features, guint len, guint* num_features);
		PangoCoverage* get_coverage(PangoLanguage* language);
		PangoFontDescription* describe_absolute();
		hb_font_t* create_hb_font();

		unsigned short utfCodeForGlyph(PangoGlyph glyph);
		int size() { return _size; };
		
		// If loading the font through both OSG and HarfBuzz was successful, the font is valid.
		bool valid() {
			return _osgFont && _hbFont;
		}

		PangoFont* gobj();
		simgear::canvas::FontPtr _osgFont;
		hb_font_t* _hbFont;
	private:
		// Stores the mapping from glyph codes as used by Pango to unicode character codes
		std::map<PangoGlyph, unsigned short> _glyphUnicodeMap;
		FontOSG* _pangoFont;
		PangoFontDescription* _pangoFontDesc;
		std::string _descStr;
		std::string _path;
		std::string _absPath;
		static std::map<std::string, PangoFontOSG*> _fontMap;
		int _size;
		PangoCoverage* _coverage;
};

#endif // PANGO_FONT_MAP_OSG_HXX
