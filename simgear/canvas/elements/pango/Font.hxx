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

#include "FontMap.hxx"
#include <simgear/canvas/canvas_fwd.hxx>

namespace simgear {
namespace canvas {
namespace pango {
class Font
{
public:
    Font(FontMap* fontmap, const PangoFontDescription* desc);
    ~Font();
    static Font* getFont(PangoFont* font);
    static Font* getFont(const std::string& desc);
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
    bool valid()
    {
        return _osgFont && _hbFont;
    }

    PangoFont* gobj();
    simgear::canvas::FontPtr _osgFont;

private:
    hb_font_t* _hbFont;
    // Stores the mapping from glyph codes as used by Pango to unicode character codes
    std::map<PangoGlyph, unsigned short> _glyphUnicodeMap;
    PangoFont* _pangoFont = nullptr;
    PangoFontDescription* _pangoFontDesc;
    std::string _descStr;
    SGPath _path;
    static std::map<std::string, Font*> _fontMap;
    int _size;
    PangoCoverage* _coverage;
};
} // namespace pango
} // namespace canvas
} // namespace simgear

#endif // PANGO_FONT_MAP_OSG_HXX
