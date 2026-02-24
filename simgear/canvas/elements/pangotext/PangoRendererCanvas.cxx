///@file
/// Subclass of Pango::Renderer, which renders text onto a canvas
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

#include <glib-object.h>
#include <osg/Array>
#include <pango/pango-font.h>
#include <pango/pango-layout.h>
#include <pango/pango-context.h>
#include <pango/pango-renderer.h>

#include <osgText/Glyph>

#include <simgear/debug/logstream.hxx>
#include <simgear/scene/util/LoadShader.hxx>
#include <simgear/scene/util/SGProgram.hxx>

#include "PangoRendererCanvas.hxx"
#include "PangoFontOSG.hxx"
#include "pango-utils.hxx"

G_DEFINE_TYPE(Renderer, renderer, PANGO_TYPE_RENDERER);
#define TYPE_RENDERER (renderer_get_type())
#define RENDERER(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), TYPE_RENDERER, Renderer))
static GObjectClass* _pangoClass = 0;

void renderer_finalize(GObject* object) {
	// Renderer* priv = RENDERER(object);
	G_OBJECT_CLASS(_pangoClass)->finalize(object);
}

void renderer_init(Renderer* priv) {
}

void renderer_class_init(RendererClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = renderer_finalize;
	PangoRendererClass* renderer_class = PANGO_RENDERER_CLASS(klass);
	_pangoClass = static_cast<GObjectClass*>(g_type_class_peek_parent(klass));
	renderer_class->begin = &PangoRendererCanvas::c_begin;
	renderer_class->draw_glyphs = &PangoRendererCanvas::c_draw_glyphs;
	renderer_class->draw_trapezoid = &PangoRendererCanvas::c_draw_trapezoid;
}

std::map<PangoRenderer*, PangoRendererCanvas*> PangoRendererCanvas::_rendererMap;


// Helper to be able to print osg::Vec4i through SG_LOG
std::ostream& operator<<(std::ostream& os, const osg::Vec4f& v) {
	os << "[" << v.r() << ", " << v.g() << ", " << v.b() << ", " << v.a() << "]";
	return os;
}

PangoRendererCanvas* PangoRendererCanvas::getRenderer(PangoRenderer* renderer) {
	if (_rendererMap.count(renderer)) {
		return _rendererMap[renderer];
	} else {
		return nullptr;
	}
}

PangoRendererCanvas::PangoRendererCanvas(simgear::canvas::PangoText* el, PangoLayout* layout):
	_el(el)
{
	_renderer = PANGO_RENDERER(static_cast<Renderer*>(g_object_new(TYPE_RENDERER, 0)));
	_rendererMap[_renderer] = this;
}
PangoRendererCanvas::~PangoRendererCanvas() {
	_rendererMap.erase(_renderer);
	g_object_unref(_renderer);
}

void PangoRendererCanvas::set_color(PangoRenderPart renderPart, osg::Vec4f color) {
	_colorMap[renderPart] = color;
}

osg::Vec4f PangoRendererCanvas::get_color(PangoRenderPart renderPart) {
	PangoColor* color = pango_renderer_get_color(_renderer, renderPart);
	float alpha = pango_renderer_get_alpha(_renderer, renderPart);

	// If no color is specified in the currently rendered layout's markup, pango_renderer_get_color returns null
	// We then use the global color set through PangoText::setForegroundColor / setBackgroundColor
	if (color) {
		return {
			(float)color->red / 65535,
			(float)color->green / 65535,
			(float)color->blue / 65535,
			alpha > 0 ? alpha / 65535 : _colorMap[renderPart].a()
		};
	} else {
		return _colorMap[renderPart];
	}
}

void PangoRendererCanvas::begin() {
	// Text is being redrawn, get rid of all the old stuff.
	_el->updateOffset();
	_el->getTextDrawable()->clear();
}

// Draws a span of glyphs that share the same style (font, color, etc.) and are on the same line
void PangoRendererCanvas::draw_glyphs(PangoFont* pangoFont, PangoGlyphString* glyphs, int x, int y) {
	if (!pangoFont) {
		SG_LOG(SG_GUI, SG_DEV_WARN, "PangoRendererCanvas::draw_glyphs got null font !");
		return;
	}
	PangoFontOSG* font = PangoFontOSG::getFont(pangoFont);
	if (!font) {
		// in theory this should never happen
		SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyphs: failed to map Pango font to OSG font object");
	}
	if (!font->valid()) {
		// Something went wrong during loading of the font file, can't draw anything
		SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyphs: invalid font");
		return;
	}
	int x_position = 0;
	int fontSize = font->size();
	PangoRectangle overall_rect;
	pango_layout_line_get_extents(_renderer->priv->line, NULL, &overall_rect);

	auto fgcolor = get_color(PANGO_RENDER_PART_FOREGROUND);

	osgText::GlyphTexture* currentFontTexture = nullptr;
	
	for (int i = 0; i < glyphs->num_glyphs; i++) {
		PangoGlyphInfo *gi = &glyphs->glyphs[i];
		Pango::Point p = Pango::to_device(
			pango_renderer_get_matrix(_renderer),
			x + x_position + gi->geometry.x_offset,
			y + gi->geometry.y_offset
		);
		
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
			font->get_glyph_extents(gi->glyph, glyph_extents, nullptr);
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

			left += _el->_offset.x();
			right += _el->_offset.x();
			top += _el->_offset.y();
			bottom += _el->_offset.y();

			mintc.x() -= fHorizTCMargin;
			mintc.y() -= fVertTCMargin;
			maxtc.x() += fHorizTCMargin;
			maxtc.y() += fVertTCMargin;

			_el->getTextDrawable()->addGlyph(left, bottom, right, top, mintc, maxtc);
			draw_rectangle(
				PANGO_RENDER_PART_BACKGROUND,
				x + x_position, y + overall_rect.y,
				gi->geometry.width, overall_rect.height
			);
		}
		x_position += gi->geometry.width;
	}
	_el->getTextDrawable()->endGlyphString();
}

void PangoRendererCanvas::draw_rectangle(PangoRenderPart part, double x, double y, double width, double height) {
	osg::Vec4f color = get_color(part);
	x /= PANGO_SCALE;
	y /= PANGO_SCALE;
	width /= PANGO_SCALE;
	height /= PANGO_SCALE;

	float xOff = _el->_offset.x();
	float yOff = _el->_offset.y();

	float left = xOff + x;
	float bottom = yOff + y;
	float right = xOff + x + width;
	float top = yOff + y + height;

	_el->getTextDrawable()->addBackground(left, bottom, right, top, color);
}

// Draws a trapezoid. Used by Pango to draw strikethrough, underline and overline
void PangoRendererCanvas::draw_trapezoid(PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22) {
	SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_trapezoid part=" << part << " y1" << y1 << " x11 " << x11 << " y2 " << y2 << " x22 " << x22);
	// We handle background ourselves, so ignore Pango's background drawing calls
	if (part == PANGO_RENDER_PART_BACKGROUND) {
		return;
	}
	osg::Vec4f color = get_color(part);

	float xOff = _el->_offset.x();
	float yOff = _el->_offset.y();
	
	osg::ref_ptr<osg::Vec3Array> vertices = new osg::Vec3Array(6);
	(*vertices)[0].set(x11 + xOff, y1 + yOff, 0);
	(*vertices)[1].set(x12 + xOff, y2 + yOff, 0);
	(*vertices)[2].set(x21 + xOff, y1 + yOff, 0);
	(*vertices)[3].set(x12 + xOff, y2 + yOff, 0);
	(*vertices)[4].set(x22 + xOff, y2 + yOff, 0);
	(*vertices)[5].set(x21 + xOff, y1 + yOff, 0);

	_el->getTextDrawable()->addTrapezoid(part, vertices, color);
}

