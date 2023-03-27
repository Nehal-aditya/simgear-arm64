///@file
/// A text on the Canvas, with markup support through Pango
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

#include <string>
#include <memory>
#include <algorithm>

#include <osg/Vec2>
#include <osg/StateSet>

#include <pango/pangoft2.h>
#include <pangomm/init.h>

#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/scene/util/parse_color.hxx>
#include <simgear/props/props.hxx>

#include "CanvasPangoText.hxx"
#include "PangoRendererCanvas.hxx"

namespace Pango {
	std::map<RenderPart, std::string> EnumMapRendererPart = {
		{RenderPart::RENDER_PART_FOREGROUND, "foreground"},
		{RenderPart::RENDER_PART_BACKGROUND, "background"},
		{RenderPart::RENDER_PART_UNDERLINE, "underline"},
		{RenderPart::RENDER_PART_STRIKETHROUGH, "strikethrough"},
		{RenderPart::RENDER_PART_OVERLINE, "overline"},
	};
	std::string enumToString(RenderPart part) {
		std::map<RenderPart, std::string>::iterator it = EnumMapRendererPart.find(part);
		if (it != EnumMapRendererPart.end()) {
			return it->second;
		} else {
			return "";
		}
	}
}

namespace simgear {
	namespace canvas {
		const std::string PangoText::TYPE_NAME = "pangotext";

		PangoText::PangoText(
			const CanvasWeakPtr& canvas,
			const SGPropertyNode_ptr& node,
			const Style& parent_style,
			ElementWeakPtr parent
		): Element(canvas, node, parent_style, parent), _texture(new osg::Texture2D()) {
			staticInit();
			/*_context = Glib::wrap(pango_context_new());
			PangoFontMap* fmap = PANGO_FONT_MAP(g_object_new(PANGO_TYPE_FONT_MAP, NULL));
			_context->set_font_map(Glib::wrap(fmap));*/
			PangoFontMap* fmap = pango_ft2_font_map_new();
			_context = Glib::wrap(fmap)->create_context();
			_layout = Pango::Layout::create(_context);
			_renderer = std::make_shared<PangoRendererCanvas>(this, _layout);

			_geom = new osg::Geometry;
			_geom->setUseDisplayList(false);

			osg::StateSet *stateSet = _geom->getOrCreateStateSet();
			stateSet->setTextureAttributeAndModes(0, _texture.get());
			stateSet->setDataVariance(osg::Object::STATIC);

			osg::Image* image = new osg::Image;
			// default to RGBA
			image->allocateImage(100, 100, 1, GL_RGBA, GL_UNSIGNED_BYTE);
			image->setInternalTextureFormat(GL_RGBA);
			image->setDataVariance(osg::Object::DYNAMIC);
			_texture->setImage(image);

			// allocate arrays for the image
			_vertices = new osg::Vec3Array(4);
			_vertices->setDataVariance(osg::Object::DYNAMIC);
			(*_vertices)[0].set(0, 0, 0);
			(*_vertices)[1].set(100, 0, 0);
			(*_vertices)[2].set(100, 100, 0);
			(*_vertices)[3].set(0, 100, 0);
			_geom->setVertexArray(_vertices);

			_texCoords = new osg::Vec2Array(4);
			_texCoords->setDataVariance(osg::Object::DYNAMIC);
			(*_texCoords)[0].set(0, 0);
			(*_texCoords)[1].set(1, 0);
			(*_texCoords)[2].set(1, 1);
			(*_texCoords)[3].set(0, 1);
			_geom->setTexCoordArray(0, _texCoords, osg::Array::BIND_PER_VERTEX);

			_colors = new osg::Vec4Array(1);
			_colors->setDataVariance(osg::Object::DYNAMIC);
			_colors->front().set(0, 100, 250, 250);
			_geom->setColorArray(_colors, osg::Array::BIND_OVERALL);

			_prim = new osg::DrawArrays(osg::PrimitiveSet::QUADS);
			_prim->set(osg::PrimitiveSet::QUADS, 0, 4);
			_prim->setDataVariance(osg::Object::DYNAMIC);
			_geom->addPrimitiveSet(_prim);
			setDrawable(_geom);

			setupStyle();
		}
		PangoText::~PangoText() {}

		void PangoText::updateImpl(double dt) {
			Element::updateImpl(dt);
		}

		void PangoText::staticInit() {
			if (isInit<PangoText>()) {
				return;
			}
			Pango::init();
			addStyle("foreground", "color", &PangoText::setForegroundColor);
			addStyle("background", "color", &PangoText::setBackgroundColor);
			addStyle("markup", "", &PangoText::setMarkup);
			addStyle("text", "", &PangoText::setText);
		}

		void PangoText::setText(const std::string& text) {
			_layout->set_text(text);
			_renderer->draw_layout(_layout);
		}

		bool PangoText::setColor(Pango::RenderPart part, const std::string& colorString) {
			Pango::Color color;
			if (!color.parse(colorString)) {
				SG_LOG(
					SG_GUI, SG_WARN,
					"CanvasPangoText::setColor(" << Pango::enumToString(part) << "): failed parsing color specification '" << colorString << "'"
				);
				return false;
			} else {
				_renderer->_renderer->set_color(part, color);
				return true;
			}
		}

		void PangoText::setForegroundColor(const std::string& colorString) {
			setColor(Pango::RenderPart::RENDER_PART_FOREGROUND, colorString);
		}

		void PangoText::setBackgroundColor(const std::string& colorString) {
			setColor(Pango::RenderPart::RENDER_PART_BACKGROUND, colorString);
		}

		void PangoText::setMarkup(const std::string& markup) {
			_layout->set_markup(markup);
			_renderer->draw_layout(_layout);
		}

		void PangoText::setFontDescription(const std::string& descString) {
			
		}
		void PangoText::setAlignment(const std::string& align_string) {}

		int PangoText::heightForWidth(int w) const { return 0; }
		int PangoText::maxWidth() const { return 0; }

		/// Number of text lines.
		size_t PangoText::lineCount() const { return 0; }
		/// Number of characters in @a line.
		size_t PangoText::lineLength(size_t line) const { return 0; }

		/**
		* @brief map a pixel location to a line,char position
		* Rounding is applied to make this work 'as expected' for
		* clicking on text, i.e clicks closer to the right edge
		* return the character to the right.
		*/
		osg::Vec2i PangoText::getNearestCursor(const osg::Vec2& pos) const { return {}; }

		/**
		* @brief Map line,char location to the top-left of the
		* glyph's box.
		* 
		* @param line 
		* @param character 
		* @return osg::Vec2 : top-left of the glyph box in pixels
		*/
		osg::Vec2 PangoText::getCursorPos(size_t line, size_t character) const { return {}; }

		osg::StateSet* PangoText::getOrCreateStateSet() {
			if (!_scene_group.valid()) {
				return nullptr;
			}
			// Only check for StateSet on Transform, as the text stateset is shared
			// between all text instances using the same font (texture).
			return _scene_group->getOrCreateStateSet();
		}
	} // namespace canvas
} // namespace simgear

