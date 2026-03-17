// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::FontMap to load fonts from FGData, aircraft and addons through OSG
 */

#ifndef PANGO_FONT_MAP_OSG_HXX
#define PANGO_FONT_MAP_OSG_HXX

#include <map>
#include <string>

#include <pango/pango-font.h>

#include <simgear/misc/sg_dir.hxx>
#include <simgear/misc/sg_path.hxx>

namespace simgear {
namespace canvas {
namespace pango {
class Font;

class FontMap
{
public:
    class FontData
    {
    public:
        std::string family;
        PangoWeight weight;
        PangoStyle style;
        SGPath path;
    };

    static FontMap* instance()
    {
        static FontMap* _instance = new FontMap();
        return _instance;
    };
    FontMap(FontMap const&) = delete;
    void operator=(FontMap const&) = delete;

    ~FontMap();

    void addFont(const SGPath& fontFile);
    void scanPathForFontFiles(const simgear::Dir& dir);
    void rescan();

    PangoFont* loadFont(PangoContext* context, const PangoFontDescription* desc);
    void listFamilies(PangoFontFamily*** families, int* n_families) const;

    const SGPath& pathForDescription(const PangoFontDescription* desc) const;

    PangoFontMap* gobj() const
    {
        return _fontmap;
    }

private:
    PangoFontMap* _fontmap;
    FontMap();
    std::map<std::string, std::shared_ptr<Font>> _fontCache;
    std::vector<FontData> _fontRegistry;
};
} // namespace pango
} // namespace canvas
} // namespace simgear

#endif // PANGO_FONT_MAP_OSG_HXX
