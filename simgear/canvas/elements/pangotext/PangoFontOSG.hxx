// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of PangoFont
 */

#ifndef PANGO_FONT_OSG_HXX
#define PANGO_FONT_OSG_HXX

#include <map>

#include <pango/pango-font.h>

#include <osgText/Font>

#include <simgear/canvas/canvas_fwd.hxx>
#include "PangoFontMapOSG.hxx"

class PangoFontOSG {
	public:
		PangoFontOSG(PangoFontMapOSG* fontmap, const PangoFontDescription *desc);
		~PangoFontOSG();
		static PangoFontOSG* getFont(PangoFont* font);
		static PangoFontOSG* getFont(const std::string& desc);
		PangoFontMetrics* getMetrics(PangoLanguage* language);
		void getGlyphExtents(PangoGlyph glyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect);
		PangoFontMap* getFontMap();
		void getFeatures(hb_feature_t* features, guint len, guint* num_features);
		PangoCoverage* getCoverage(PangoLanguage* language);
		PangoFontDescription* describeAbsolute();
		hb_font_t* createHbFont();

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
		PangoFont* _pangoFont = nullptr;
		PangoFontDescription* _pangoFontDesc;
		std::string _descStr;
		std::string _path;
		std::string _absPath;
		static std::map<std::string, PangoFontOSG*> _fontMap;
		int _size;
		PangoCoverage* _coverage;
};

#endif // PANGO_FONT_MAP_OSG_HXX
