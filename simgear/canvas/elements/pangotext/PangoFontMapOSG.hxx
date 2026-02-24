// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::FontMap to load fonts from FGData, aircraft and addons through OSG
 */

#ifndef PANGO_FONT_MAP_OSG_HXX
#define PANGO_FONT_MAP_OSG_HXX

#include <string>
#include <map>

#include <pango/pango-font.h>

#include <osgText/Font>

class PangoFontOSG;

class PangoFontMapOSG {
	public:
		static PangoFontMapOSG* instance() {
			static PangoFontMapOSG* _instance = new PangoFontMapOSG();
			return _instance;
		};
		PangoFontMapOSG(PangoFontMapOSG const&) = delete;
		void operator=(PangoFontMapOSG const&) = delete;

		~PangoFontMapOSG();

		void rescan();

		PangoFont* loadFont(PangoContext* context, const PangoFontDescription* desc);
		void listFamilies(PangoFontFamily*** families, int* n_families);

		std::string pathForDescription(const PangoFontDescription* desc);

		PangoFontMap* gobj() {
			return _fontmap;
		}

	private:
		PangoFontMap* _fontmap;
		PangoFontMapOSG();
		std::map< std::string, std::shared_ptr<PangoFontOSG> > _fontCache;
};

#endif // PANGO_FONT_MAP_OSG_HXX
