// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::Renderer, which renders text onto a canvas
 */

#include <glib-object.h>
#include <osg/Array>
#include <pango/pango-layout.h>
#include <pango/pango-renderer.h>

#include <osgText/Glyph>

#include <simgear/debug/logstream.hxx>

#include "Font.hxx"
#include "Renderer.hxx"
#include "pango-utils.hxx"
#include <simgear/canvas/elements/CanvasRichText.hxx>

namespace scpango = simgear::canvas::pango;

typedef struct _LineState LineState;
struct _PangoRendererPrivate {
    PangoColor color[PANGO_N_RENDER_PARTS];
    gboolean color_set[PANGO_N_RENDER_PARTS];
    guint16 alpha[PANGO_N_RENDER_PARTS];

    PangoLayoutLine* line;
    LineState* line_state;
    PangoOverline overline;
};

struct _Renderer {
    PangoRenderer parent_instance;
};
struct _RendererClass {
    PangoRendererClass class_instance;
};

G_DEFINE_TYPE(_Renderer, pango_renderer_canvas, PANGO_TYPE_RENDERER);
#define PANGO_TYPE_RENDERER_CANVAS (pango_renderer_canvas_get_type())
#define PANGO_RENDERER_CANVAS(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), PANGO_TYPE_RENDERER_CANVAS, _Renderer))
static GObjectClass* _pangoClass = 0;

static void pango_renderer_canvas_finalize(GObject* object)
{
    G_OBJECT_CLASS(_pangoClass)->finalize(object);
}

static void pango_renderer_canvas_init(_Renderer* priv)
{
}

static void pango_renderer_canvas_draw_glyphs(PangoRenderer* renderer, PangoFont* font, PangoGlyphString* glyphstring, int x, int y)
{
    scpango::Renderer* rendererCanvas = scpango::Renderer::getRenderer(renderer);
    if (!rendererCanvas) {
        return;
    }
    rendererCanvas->drawGlyphs(font, glyphstring, x, y);
};
static void pango_renderer_canvas_begin(PangoRenderer* renderer)
{
    scpango::Renderer* rendererCanvas = scpango::Renderer::getRenderer(renderer);
    if (!rendererCanvas) {
        return;
    }
    rendererCanvas->begin();
}
static void pango_renderer_canvas_draw_trapezoid(PangoRenderer* renderer, PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22)
{
    scpango::Renderer* rendererCanvas = scpango::Renderer::getRenderer(renderer);
    if (!rendererCanvas) {
        return;
    }
    rendererCanvas->drawTrapezoid(part, y1, x11, x21, y2, x12, x22);
}


void pango_renderer_canvas_class_init(_RendererClass* klass)
{
    GObjectClass* object_class = G_OBJECT_CLASS(klass);
    object_class->finalize = pango_renderer_canvas_finalize;
    PangoRendererClass* renderer_class = PANGO_RENDERER_CLASS(klass);
    _pangoClass = static_cast<GObjectClass*>(g_type_class_peek_parent(klass));
    renderer_class->begin = &pango_renderer_canvas_begin;
    renderer_class->draw_glyphs = &pango_renderer_canvas_draw_glyphs;
    renderer_class->draw_trapezoid = &pango_renderer_canvas_draw_trapezoid;
}

namespace simgear::canvas::pango {

std::map<PangoRenderer*, Renderer*> Renderer::_rendererMap;

Renderer* Renderer::getRenderer(PangoRenderer* renderer)
{
    if (_rendererMap.count(renderer)) {
        return _rendererMap[renderer];
    } else {
        return nullptr;
    }
}

Renderer::Renderer(simgear::canvas::RichText* el, PangoLayout* layout) : _el(el)
{
    _renderer = PANGO_RENDERER(static_cast<_Renderer*>(g_object_new(PANGO_TYPE_RENDERER_CANVAS, 0)));
    _rendererMap[_renderer] = this;
}
Renderer::~Renderer()
{
    _rendererMap.erase(_renderer);
    g_object_unref(_renderer);
}

void Renderer::setColor(PangoRenderPart renderPart, osg::Vec4f color)
{
    _colorMap[renderPart] = color;
}

osg::Vec4f Renderer::getColor(PangoRenderPart renderPart)
{
    PangoColor* color = pango_renderer_get_color(_renderer, renderPart);
    float alpha = pango_renderer_get_alpha(_renderer, renderPart);

    // If no color is specified in the currently rendered layout's markup, pango_renderer_get_color returns null
    // We then use the global color set through RichText::setForegroundColor / setBackgroundColor
    if (color) {
        return {
            (float)color->red / 0xffff,
            (float)color->green / 0xffff,
            (float)color->blue / 0xffff,
            alpha > 0 ? alpha / 0xffff : _colorMap[renderPart].a()};
    } else {
        return _colorMap[renderPart];
    }
}

void Renderer::begin()
{
    // Text is being redrawn, get rid of all the old stuff.
    _el->updateOffset();
    _el->getTextDrawable()->clear();
}

// Draws a span of glyphs that share the same style (font, color, etc.) and are on the same line
void Renderer::drawGlyphs(PangoFont* pangoFont, PangoGlyphString* glyphs, int x, int y)
{
    if (!pangoFont) {
        SG_LOG(SG_GUI, SG_DEV_WARN, "Renderer::draw_glyphs got null font !");
        return;
    }
    Font* font = Font::getFont(pangoFont);
    if (!font) {
        // in theory this should never happen
        SG_LOG(SG_GUI, SG_ALERT, "Renderer::draw_glyphs: failed to map Pango font to OSG font object");
    }
    if (!font->valid()) {
        // Something went wrong during loading of the font file, can't draw anything
        SG_LOG(SG_GUI, SG_ALERT, "Renderer::draw_glyphs: invalid font");
        return;
    }
    int x_position = 0;
    int fontSize = font->size();
    PangoRectangle overall_rect;
    pango_layout_line_get_extents(_renderer->priv->line, NULL, &overall_rect);

    auto fgcolor = getColor(PANGO_RENDER_PART_FOREGROUND);

    osgText::GlyphTexture* currentFontTexture = nullptr;

    for (int i = 0; i < glyphs->num_glyphs; i++) {
        PangoGlyphInfo* gi = &glyphs->glyphs[i];
        scpango::Point p = scpango::to_device(
            pango_renderer_get_matrix(_renderer),
            x + x_position + gi->geometry.x_offset,
            y + gi->geometry.y_offset);

        {
            unsigned short charcode = font->utfCodeForGlyph(gi->glyph);
            auto osgGlyph = font->_osgFont->getGlyph({fontSize, fontSize}, charcode);
            auto glyphInfo = osgGlyph->getOrCreateTextureInfo(osgText::GREYSCALE);
            if (!glyphInfo || !glyphInfo->texture) {
                // not initialized yet apparently, continue with next glyph
                continue;
            }
            if (currentFontTexture != glyphInfo->texture) {
                _el->getTextDrawable()->endGlyphString();
                currentFontTexture = glyphInfo->texture;
                _el->getTextDrawable()->beginGlyphString(currentFontTexture, fgcolor);
            }

            PangoRectangle* glyph_extents = new PangoRectangle;
            font->getGlyphExtents(gi->glyph, glyph_extents, nullptr);
            float width = glyph_extents->width / (float)PANGO_SCALE;
            float height = glyph_extents->height / (float)PANGO_SCALE;
            float x_offset = glyph_extents->x / (float)PANGO_SCALE;
            float y_offset = glyph_extents->y / (float)PANGO_SCALE;
            // Upper left glyph corner
            float left = p.x + x_offset;
            float top = p.y + y_offset;
            // Lower right glyph corner
            float right = p.x + x_offset + width;
            float bottom = p.y + y_offset + height;
            osg::Vec2 mintc = glyphInfo->minTexCoord;
            osg::Vec2 maxtc = glyphInfo->maxTexCoord;
            osg::Vec2 vDiff = maxtc - mintc;
            float texelMargin = glyphInfo->texelMargin;

            float fHorizTCMargin = texelMargin / glyphInfo->texture->getTextureWidth();
            float fVertTCMargin = texelMargin / glyphInfo->texture->getTextureHeight();
            float fHorizQuadMargin = vDiff.x() == 0.0f ? 0.0f : width * fHorizTCMargin / vDiff.x();
            float fVertQuadMargin = vDiff.y() == 0.0f ? 0.0f : height * fVertTCMargin / vDiff.y();

            left -= fHorizQuadMargin;
            right += fHorizQuadMargin;
            bottom += fVertQuadMargin;
            top -= fVertQuadMargin;

            left += _el->offset().x();
            right += _el->offset().x();
            top += _el->offset().y();
            bottom += _el->offset().y();

            mintc.x() -= fHorizTCMargin;
            mintc.y() -= fVertTCMargin;
            maxtc.x() += fHorizTCMargin;
            maxtc.y() += fVertTCMargin;

            _el->getTextDrawable()->addGlyph(left, bottom, right, top, mintc, maxtc);
            drawRectangle(
                PANGO_RENDER_PART_BACKGROUND,
                x + x_position, y + overall_rect.y,
                gi->geometry.width, overall_rect.height);
        }
        x_position += gi->geometry.width;
    }
    _el->getTextDrawable()->endGlyphString();
}

void Renderer::drawRectangle(PangoRenderPart part, double x, double y, double width, double height)
{
    osg::Vec4f color = getColor(part);
    x /= PANGO_SCALE;
    y /= PANGO_SCALE;
    width /= PANGO_SCALE;
    height /= PANGO_SCALE;

    float xOff = _el->offset().x();
    float yOff = _el->offset().y();

    float left = xOff + x;
    float bottom = yOff + y;
    float right = xOff + x + width;
    float top = yOff + y + height;

    _el->getTextDrawable()->addBackground(left, bottom, right, top, color);
}

// Draws a trapezoid. Used by Pango to draw strikethrough, underline and overline
void Renderer::drawTrapezoid(PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22)
{
    // We handle background ourselves, so ignore Pango's background drawing calls
    if (part == PANGO_RENDER_PART_BACKGROUND) {
        return;
    }
    osg::Vec4f color = getColor(part);

    float xOff = _el->offset().x();
    float yOff = _el->offset().y();

    osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(6);
    (*vertices)[0].set(x11 + xOff, y1 + yOff, 0);
    (*vertices)[1].set(x12 + xOff, y2 + yOff, 0);
    (*vertices)[2].set(x21 + xOff, y1 + yOff, 0);
    (*vertices)[3].set(x12 + xOff, y2 + yOff, 0);
    (*vertices)[4].set(x22 + xOff, y2 + yOff, 0);
    (*vertices)[5].set(x21 + xOff, y1 + yOff, 0);

    _el->getTextDrawable()->addTrapezoid(part, vertices, color);
}
} // namespace simgear::canvas::pango
