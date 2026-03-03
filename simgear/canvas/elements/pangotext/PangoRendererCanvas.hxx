// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of Pango::Renderer, which renders text onto a canvas
 */

#ifndef PANGO_RENDERER_CANVAS_HXX
#define PANGO_RENDERER_CANVAS_HXX

#include <pango/pango-layout.h>
#include <pango/pango-renderer.h>


namespace simgear::canvas {
	class PangoText;
}
namespace simgear::canvas::pango {
	class PangoRendererCanvas {
		public:
			friend class simgear::canvas::PangoText;
			PangoRendererCanvas(simgear::canvas::PangoText* el, PangoLayout* layout);
			~PangoRendererCanvas();

			void begin();
			//void draw_shaped_glyphs(Pango::GlyphString& glyphstring, Pango::AttrShape& attr, int x, int y);
			void drawLayout(PangoLayout* layout) {
				pango_renderer_draw_layout(_renderer, layout, 0, 0);
			}
			void drawGlyphs(PangoFont* pangoFont, PangoGlyphString* glyphstring, int x, int y);
			void drawRectangle(PangoRenderPart part, double x, double y, double width, double height);
			void drawTrapezoid(PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22);
			static PangoRendererCanvas* getRenderer(PangoRenderer* renderer);

			osg::Vec4f getColor(PangoRenderPart renderPart);
			void setColor(PangoRenderPart renderPart, osg::Vec4f color);
		private:
			std::map<PangoRenderPart, osg::Vec4f> _colorMap;
			static std::map<PangoRenderer*, PangoRendererCanvas*> _rendererMap;
			simgear::canvas::PangoText* _el;
			PangoRenderer* _renderer;
	};
}

#endif
