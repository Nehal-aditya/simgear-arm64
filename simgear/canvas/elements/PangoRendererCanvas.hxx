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

#include <glibmm/class.h>
#include <glibmm/object.h>
#include <pangomm/context.h>
#include <pangomm/layout.h>
#include <pangomm/renderer.h>
#include <pangomm/private/renderer_p.h>

#include "CanvasPangoText.hxx"

struct Renderer {
	PangoRenderer parent_instance;
};
//! Another internal-use-only struct for interfacing with Pango. Ignore this.
struct RendererClass {
	PangoRendererClass class_instance;
};

namespace simgear {
	namespace canvas {
		class PangoText;
	}
}

class PangoRendererCanvas {
	public:
		friend class simgear::canvas::PangoText;
		PangoRendererCanvas(simgear::canvas::PangoText* el, Glib::RefPtr<Pango::Layout> layout);
		~PangoRendererCanvas();

		static void c_draw_glyphs(PangoRenderer* renderer, PangoFont* font, PangoGlyphString* glyphstring, int x, int y) {
			PangoRendererCanvas* rendererCanvas = getRenderer(renderer);
			if (!rendererCanvas) {
				return;
			}
			rendererCanvas->draw_glyphs(Glib::wrap(font), Glib::wrap(glyphstring), x, y);
		};
		static void c_draw_trapezoid(PangoRenderer* renderer, PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22) {
			PangoRendererCanvas* rendererCanvas = getRenderer(renderer);
			if (!rendererCanvas) {
				return;
			}
			rendererCanvas->draw_trapezoid((Pango::RenderPart)part, y1, x11, x21, y2, x12, x22);
		}

		//void draw_shaped_glyphs(Pango::GlyphString& glyphstring, Pango::AttrShape& attr, int x, int y);
		void draw_layout(Glib::RefPtr<Pango::Layout> layout) {
			_renderer->draw_layout(layout, 0, 0);
		}
		void draw_glyphs(const Glib::RefPtr<Pango::Font>& font, Pango::GlyphString glyphstring, int x, int y);
		void draw_glyph(const Glib::RefPtr<Pango::Font>& font, Pango::Glyph glyph, int x, int y);
		void draw_trapezoid(Pango::RenderPart part, double y1, double x11, double x21, double y2, double x12, double x22);
		static PangoRendererCanvas* getRenderer(PangoRenderer* renderer) {
			if (_layoutRendererMap.count(renderer)) {
				return _layoutRendererMap[renderer];
			} else {
				return nullptr;
			}
		}
	private:
		static std::map<PangoRenderer*, PangoRendererCanvas*> _layoutRendererMap;
		simgear::canvas::PangoText* _el;
		Glib::RefPtr<Pango::Renderer> _renderer;
};
		
#endif
