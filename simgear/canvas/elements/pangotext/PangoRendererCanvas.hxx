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

#ifndef PANGO_RENDERER_CANVAS_HXX
#define PANGO_RENDERER_CANVAS_HXX

#include "simgear/canvas/elements/pangotext/PangoFontOSG.hxx"
#include <glib-object.h>
#include <pango/pango-context.h>
#include <pango/pango-layout.h>
#include <pango/pango-renderer.h>

#include <simgear/canvas/elements/CanvasPangoText.hxx>

struct Renderer {
	PangoRenderer parent_instance;
};
//! Another internal-use-only struct for interfacing with Pango. Ignore this.
struct RendererClass {
	PangoRendererClass class_instance;
};
typedef struct _PangoFontDescription {
	char *family_name;

	PangoStyle style;
	PangoVariant variant;
	PangoWeight weight;
	PangoStretch stretch;
	PangoGravity gravity;

	guint16 mask;
	guint static_family : 1;
	guint size_is_absolute : 1;

	int size;
} PangoFontDescription;

namespace simgear {
	namespace canvas {
		class PangoText;
	}
}

class PangoRendererCanvas {
	public:
		friend class simgear::canvas::PangoText;
		PangoRendererCanvas(simgear::canvas::PangoText* el, PangoLayout* layout);
		~PangoRendererCanvas();

		static void c_draw_glyphs(PangoRenderer* renderer, PangoFont* font, PangoGlyphString* glyphstring, int x, int y) {
			PangoRendererCanvas* rendererCanvas = getRenderer(renderer);
			if (!rendererCanvas) {
				return;
			}
			rendererCanvas->draw_glyphs(font, glyphstring, x, y);
		};
		static void c_begin(PangoRenderer* renderer) {
			PangoRendererCanvas* rendererCanvas = getRenderer(renderer);
			if (!rendererCanvas) {
				return;
			}
			rendererCanvas->begin();
		}
		static void c_draw_trapezoid(PangoRenderer* renderer, PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22) {
			PangoRendererCanvas* rendererCanvas = getRenderer(renderer);
			if (!rendererCanvas) {
				return;
			}
			rendererCanvas->draw_trapezoid(part, y1, x11, x21, y2, x12, x22);
		}

		void begin();
		//void draw_shaped_glyphs(Pango::GlyphString& glyphstring, Pango::AttrShape& attr, int x, int y);
		void draw_layout(PangoLayout* layout) {
			pango_renderer_draw_layout(_renderer, layout, 0, 0);
		}
		void draw_glyphs(PangoFont* pangoFont, PangoGlyphString* glyphstring, int x, int y);
		void draw_glyph(PangoFontOSG* font, PangoGlyph glyph, int x, int y);
		void draw_rectangle(PangoRenderPart part, double x, double y, double width, double height);
		void draw_trapezoid(PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22);
		static PangoRendererCanvas* getRenderer(PangoRenderer* renderer);

		osg::Vec4f get_color(PangoRenderPart renderPart);
		void set_color(PangoRenderPart renderPart, osg::Vec4f color);
	private:
		std::map<PangoRenderPart, osg::Vec4f> _colorMap;
		static std::map<PangoRenderer*, PangoRendererCanvas*> _rendererMap;
		simgear::canvas::PangoText* _el;
		PangoRenderer* _renderer;
};
		
#endif
