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

#include <glibmm/object.h>
#include <pangomm/layout.h>
#include <pangomm/context.h>
#include <pangomm/renderer.h>
#include <pangomm/private/renderer_p.h>

#include <osgText/Font>
#include <osgText/Glyph>

#include <simgear/debug/logstream.hxx>
#include <simgear/misc/ResourceManager.hxx>

#include "PangoRendererCanvas.hxx"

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
	renderer_class->draw_glyphs = &PangoRendererCanvas::c_draw_glyphs;
	renderer_class->draw_trapezoid = &PangoRendererCanvas::c_draw_trapezoid;
}

namespace Pango {
	typedef struct Point {
		double x, y;
	} Point;

	Point* to_device(Pango::Matrix matrix, double x, double y) {
		Point* result = new Point;
		result->x = (x * matrix.xx + y * matrix.xy) / Pango::SCALE + matrix.x0;
		result->y = (x * matrix.yx + y * matrix.yy) / Pango::SCALE + matrix.y0;
		return result;
	}
}

std::map<PangoRenderer*, PangoRendererCanvas*> PangoRendererCanvas::_layoutRendererMap;

PangoRendererCanvas::PangoRendererCanvas(simgear::canvas::PangoText* el, Glib::RefPtr<Pango::Layout> layout):
	_el(el)
{
	_renderer = Glib::wrap(PANGO_RENDERER(static_cast<Renderer*>(g_object_new(TYPE_RENDERER, 0))));
	_layoutRendererMap[_renderer->gobj()] = this;
}
PangoRendererCanvas::~PangoRendererCanvas() {
	_layoutRendererMap.erase(_renderer->gobj());
}

void PangoRendererCanvas::draw_glyphs(const Glib::RefPtr<Pango::Font>& font, Pango::GlyphString glyphstring, int x, int y) {
	SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyphs called");
	int x_position = 0;
	std::vector<Pango::GlyphInfo> gi_v = glyphstring.get_glyphs();
	for (std::vector<Pango::GlyphInfo>::iterator it = gi_v.begin(); it != gi_v.end(); it++) {
		Pango::Point* p = Pango::to_device(
			_renderer->get_matrix(),
			x + x_position + it->get_geometry().get_x_offset(),
			y + it->get_geometry().get_y_offset()
		);
		draw_glyph(font, it->get_glyph(), p->x, p->y);
		x_position += it->get_geometry().get_width();
	}
}

void PangoRendererCanvas::draw_glyph(const Glib::RefPtr<Pango::Font>& font, Pango::Glyph glyph, int x, int y) {
	Pango::FontDescription desc = font->describe_with_absolute_size();
	SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyph called, with font " << desc.get_family() << ", x " << x << ", y " << y);
	const SGPath fontPath = simgear::ResourceManager::instance()->findPath("Fonts/Noto/NotoSans-Regular.ttf");
	osgText::Font* osgFont = osgText::readFontFile(fontPath.utf8Str());
	if (!osgFont) {
		SG_LOG(SG_GUI, SG_ALERT, "osgText::readFontFile failed reading font file '" << fontPath.utf8Str() << "'");
	}
	osgText::Glyph* osgGlyph = osgFont->getGlyph({12, 12}, glyph);
	
	osg::Image* elImage = _el->getTexture()->getImage();
	if (!elImage) {
		SG_LOG(SG_GUI, SG_ALERT, "Got invalid rendering image from CanvasPangoText");
	}
	Pango::Color color = _renderer->get_color(Pango::RenderPart::RENDER_PART_FOREGROUND);
	float alpha = _renderer->get_alpha(Pango::RenderPart::RENDER_PART_FOREGROUND) / 65535;
	for (int px = 0; px < osgGlyph->s(); px++) {
		for (int py = 0; py < osgGlyph->t(); py++) {
			osg::Vec4 osgColor = osgGlyph->getColor(x, y);
			osgColor[0] = color.get_red() / 65535.f;
			osgColor[1] = color.get_green() / 65535.f;
			osgColor[2] = color.get_blue() / 65535.f;
			osgColor[3] *= alpha;
			elImage->setColor(osgColor, x + px, y + py);
		}
	}
}

void PangoRendererCanvas::draw_trapezoid(Pango::RenderPart part, double y1, double x11, double x21, double y2, double x12, double x22) {
	SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_trapezoid called");
}

