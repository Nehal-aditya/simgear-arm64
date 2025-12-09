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
#include <pango/pango-layout.h>
#include <pango/pango-context.h>
#include <pango/pango-renderer.h>

#include <osgText/Font>
#include <osgText/Glyph>

#include <simgear/debug/logstream.hxx>
#include <simgear/misc/ResourceManager.hxx>
#include <simgear/scene/util/LoadShader.hxx>
#include <simgear/scene/util/parse_color.hxx>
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

void PangoRendererCanvas::set_color(PangoRenderPart renderPart, PangoColor* color, short unsigned int alpha) {
	_colorMap[renderPart] = {color->red / 65535 * 255, color->green / 65535 * 255, color->blue / 65535 * 255, alpha / 65535 * 255};
	SG_LOG(
		SG_GUI, SG_ALERT,
		"PangoRendererCanvas::setColor(" << Pango::enumToString(renderPart) << "): (red=" <<
		_colorMap[renderPart].r() << ", green=" << _colorMap[renderPart].g() << ", blue=" <<
		_colorMap[renderPart].b() << ", alpha=" << _colorMap[renderPart].a() << ")"
	);
}

osg::Vec4i PangoRendererCanvas::get_color(PangoRenderPart renderPart) {
	PangoColor* color = pango_renderer_get_color(_renderer, renderPart);
	short unsigned int alpha = pango_renderer_get_alpha(_renderer, renderPart) / 65535 * 255;
	if (color) {
		return {
			color->red / 65535 * 255,
			color->green / 65535 * 255,
			color->blue / 65535 * 255,
			alpha > 0 ? alpha : _colorMap[renderPart].a()
		};
	} else {
		return _colorMap[renderPart];
	}
}

void PangoRendererCanvas::begin() {
	_glyphs_drawn = 0;
	_el->_glyphs->removeChildren(0, _el->_glyphs->getNumChildren());
	_el->_bg->removeChildren(0, _el->_bg->getNumChildren());
}

void PangoRendererCanvas::draw_glyphs(PangoFont* font, PangoGlyphString* glyphs, int x, int y) {
	SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyphs called");
	if (!font) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_glyph got null font !");
		return;
	}
	int x_position = 0;

	PangoRectangle overall_rect;
	pango_layout_line_get_extents(_renderer->priv->line, NULL, &overall_rect);
	
	for (int i = 0; i < glyphs->num_glyphs; i++) {
		PangoGlyphInfo *gi = &glyphs->glyphs[i];
		Pango::Point* p = Pango::to_device(
			pango_renderer_get_matrix(_renderer),
			x + x_position + gi->geometry.x_offset,
			y + gi->geometry.y_offset
		);
		
		if (!_renderer->priv->color_set[PANGO_RENDER_PART_BACKGROUND]) {
			pango_renderer_draw_rectangle(
				_renderer, PANGO_RENDER_PART_BACKGROUND,
				x + x_position, y + overall_rect.y,
				gi->geometry.width, overall_rect.height
			);
		}

		draw_glyph(font, gi->glyph, p->x, p->y);

		x_position += gi->geometry.width;
	}
}

std::ostream& operator<<(std::ostream& os, const osg::Vec4i& v) {
	os << "[" << v.r() << ", " << v.g() << ", " << v.b() << ", " << v.a() << "]";
	return os;
}

void PangoRendererCanvas::draw_glyph(PangoFont* pangoFont, PangoGlyph glyph, int x, int y) {
	PangoFontDescription* desc = pango_font_describe_with_absolute_size(pangoFont);
	PangoFontOSG* font = PangoFontOSG::getFont(pangoFont);
	
	osg::Vec4i color = get_color(PANGO_RENDER_PART_FOREGROUND);
	
	PangoRectangle* glyph_extents = new PangoRectangle;
	font->get_glyph_extents(glyph, glyph_extents, nullptr);
	float width = glyph_extents->width / PANGO_SCALE;
	float height = glyph_extents->height / PANGO_SCALE;
	float x_offset = glyph_extents->x / PANGO_SCALE;
	float y_offset = glyph_extents->y / PANGO_SCALE;
	// Lower left glyph corner
	float x1 = x + x_offset;
	float y1 = y + y_offset;
	// Upper right glyph corner
	float x2 = x + x_offset + width;
	float y2 = y + y_offset + height;
	SG_LOG(
		SG_GUI, SG_ALERT,
		"PangoRendererCanvas::draw_glyph called, with font " << desc->family_name << ", glyph " << glyph <<
		", x " << x << ", y " << y << ", w " << width << ", h "<< height <<
		", x_offset " << x_offset << ", y_offset " << y_offset <<
		", color " << color
	);

	//if (color.a() > 0) {
		osgText::Glyph* glyphImage = font->_osgFont->getGlyph(font->getResolution(), glyph + 29);
		osg::Texture2D* glyphTexture = new osg::Texture2D(glyphImage);

		osg::Geometry* geom = new osg::Geometry;
		geom->setUseVertexBufferObjects(true);

		osg::Vec3Array* vertices = new osg::Vec3Array(6);
		vertices->setDataVariance(osg::Object::DYNAMIC);
		(*vertices)[0].set(x1, y1, 0);
		(*vertices)[1].set(x1, y2, 0);
		(*vertices)[2].set(x2, y1, 0);
		(*vertices)[3].set(x1, y2, 0);
		(*vertices)[4].set(x2, y2, 0);
		(*vertices)[5].set(x2, y1, 0);
		geom->setVertexArray(vertices);

 		osg::Vec2Array* texCoords = new osg::Vec2Array(6);
		texCoords->setDataVariance(osg::Object::DYNAMIC);
		(*texCoords)[0].set(0, 1);
		(*texCoords)[1].set(0, 0);
		(*texCoords)[2].set(1, 0);
		(*texCoords)[3].set(0, 0);
		(*texCoords)[4].set(1, 0);
		(*texCoords)[5].set(1, 1);
		geom->setTexCoordArray(0, texCoords, osg::Array::BIND_PER_VERTEX);

 		osg::Vec4Array* colors = new osg::Vec4Array(1);
		colors->setDataVariance(osg::Object::DYNAMIC);
		//colors->front().set(color.r(), color.g(), color.b(), 1);
		colors->front().set(0, 0, 0, 255);
		geom->setColorArray(colors, osg::Array::BIND_OVERALL);

		osg::DrawArrays* prim = new osg::DrawArrays(osg::PrimitiveSet::TRIANGLES, 0, 6);
		prim->setDataVariance(osg::Object::DYNAMIC);
		geom->addPrimitiveSet(prim);

		osg::ref_ptr<osg::StateSet> stateSet = new osg::StateSet;
		//stateSet->setDefineList(defineList);
		// Cache it
		//statesets.push_back(stateSet.get());

		stateSet->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
		stateSet->setTextureAttributeAndModes(0, glyphTexture);
		stateSet->setDataVariance(osg::Object::DYNAMIC);
		stateSet->setMode(GL_BLEND, osg::StateAttribute::ON);

		stateSet->addUniform(new osg::Uniform("glyphTexture", 0));

		auto program = new SGProgram;
		auto vs = new osg::Shader(osg::Shader::VERTEX);
		if (simgear::loadShaderFromDataFile(vs, "Shaders/Canvas/pangotext.vert")) {
			program->addShader(vs);
		} else {
			SG_LOG(SG_GL, SG_ALERT, "canvas::PangoText: Failed to load vertex shader");
		}
		auto fs = new osg::Shader(osg::Shader::FRAGMENT);
		if (simgear::loadShaderFromDataFile(fs, "Shaders/Canvas/pangotext.frag")) {
			program->addShader(fs);
		} else {
			SG_LOG(SG_GL, SG_ALERT, "canvas::PangoText: Failed to load fragment shader");
		}
		stateSet->setAttributeAndModes(program);

		geom->setStateSet(stateSet.release());

		_el->_glyphs->addDrawable(geom);
	//}

	_glyphs_drawn++;
}

void PangoRendererCanvas::draw_trapezoid(PangoRenderPart part, double y1, double x11, double x21, double y2, double x12, double x22) {
	osg::Vec4i color = get_color(part);
	SG_LOG(
		SG_GUI, SG_ALERT, "PangoRendererCanvas::draw_trapezoid called, color " << color <<
		" y1 " << y1 << " x11 " << x11 << " x12 " << x12 << " y2 " << y2 << " x21 " << x21 << " x22 " << x22
	);
	if (color.a() > 0) {
		osg::Geometry* geom = new osg::Geometry;
		geom->setDataVariance(osg::Object::DYNAMIC);
		geom->setUseVertexBufferObjects(true);

		osg::Vec3Array* vertices = new osg::Vec3Array(6);
		vertices->setDataVariance(osg::Object::DYNAMIC);
		(*vertices)[0].set(x11, y1, 0);
		(*vertices)[1].set(x12, y2, 0);
		(*vertices)[2].set(x21, y1, 0);
		(*vertices)[3].set(x12, y2, 0);
		(*vertices)[4].set(x22, y2, 0);
		(*vertices)[5].set(x21, y1, 0);
		geom->setVertexArray(vertices);

		osg::Vec4Array* colors = new osg::Vec4Array(1);
		colors->setDataVariance(osg::Object::DYNAMIC);
		colors->front().set(color.r(), color.g(), color.b(), 255);
		geom->setColorArray(colors, osg::Array::BIND_OVERALL);

		osg::DrawArrays* prim = new osg::DrawArrays(osg::PrimitiveSet::TRIANGLES, 0, 6);
		prim->setDataVariance(osg::Object::DYNAMIC);
		geom->addPrimitiveSet(prim);

		osg::ref_ptr<osg::StateSet> stateSet = new osg::StateSet;
		//stateSet->setDefineList(defineList);
		// Cache it
		//statesets.push_back(stateSet.get());

		stateSet->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
		stateSet->setMode(GL_BLEND, osg::StateAttribute::ON);

		//stateSet->addUniform(new osg::Uniform("glyphTexture", 0));

		auto program = new SGProgram;
		auto vs = new osg::Shader(osg::Shader::VERTEX);
		if (simgear::loadShaderFromDataFile(vs, "Shaders/Canvas/pangotext.vert")) {
			program->addShader(vs);
		} else {
			SG_LOG(SG_GL, SG_ALERT, "canvas::PangoText: Failed to load vertex shader");
		}
		auto fs = new osg::Shader(osg::Shader::FRAGMENT);
		if (simgear::loadShaderFromDataFile(fs, "Shaders/Canvas/pangotext.frag")) {
			program->addShader(fs);
		} else {
			SG_LOG(SG_GL, SG_ALERT, "canvas::PangoText: Failed to load fragment shader");
		}
		stateSet->setAttributeAndModes(program);

		geom->setStateSet(stateSet.release());


		//_el->_bg->addDrawable(geom);
	}
}

