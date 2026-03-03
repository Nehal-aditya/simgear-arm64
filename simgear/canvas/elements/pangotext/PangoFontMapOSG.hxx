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

#include <simgear/misc/sg_path.hxx>
#include <simgear/misc/sg_dir.hxx>

namespace simgear {
	namespace canvas {
		namespace pango {
			class PangoFontOSG;

			class PangoFontMapOSG {
				public:
					class FontData {
						public:
							std::string family;
							PangoWeight weight;
							PangoStyle style;
							SGPath path;
					};

					static PangoFontMapOSG* instance() {
						static PangoFontMapOSG* _instance = new PangoFontMapOSG();
						return _instance;
					};
					PangoFontMapOSG(PangoFontMapOSG const&) = delete;
					void operator=(PangoFontMapOSG const&) = delete;

					~PangoFontMapOSG();

					void addFont(const SGPath& fontFile);
					void scanPathForFontFiles(const simgear::Dir& dir);
					void rescan();

					PangoFont* loadFont(PangoContext* context, const PangoFontDescription* desc);
					void listFamilies(PangoFontFamily*** families, int* n_families) const;

					const SGPath& pathForDescription(const PangoFontDescription* desc) const;

					PangoFontMap* gobj() const {
						return _fontmap;
					}
				
				private:
					PangoFontMap* _fontmap;
					PangoFontMapOSG();
					std::map< std::string, std::shared_ptr<PangoFontOSG> > _fontCache;
					std::vector<FontData> _fontRegistry;
			};
		}
	}
}

#endif // PANGO_FONT_MAP_OSG_HXX
