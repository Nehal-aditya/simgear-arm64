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

#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/scene/util/parse_color.hxx>
#include <simgear/props/props.hxx>

#include "CanvasPangoText.hxx"
#include "PangoRendererCanvas.hxx"
#include "PangoFontMapOSG.hxx"

namespace Pango {
	std::map<PangoRenderPart, std::string> EnumMapRendererPart = {
		{PANGO_RENDER_PART_FOREGROUND, "foreground"},
		{PANGO_RENDER_PART_BACKGROUND, "background"},
		{PANGO_RENDER_PART_UNDERLINE, "underline"},
		{PANGO_RENDER_PART_STRIKETHROUGH, "strikethrough"},
		{PANGO_RENDER_PART_OVERLINE, "overline"},
	};
	std::string enumToString(PangoRenderPart part) {
		std::map<PangoRenderPart, std::string>::iterator it = EnumMapRendererPart.find(part);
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
		): Element(canvas, node, parent_style, parent), _glyphs(new osg::Geode()), _bg(new osg::Geode()) {
			staticInit();
			_scene_group->addChild(_bg);
			_scene_group->addChild(_glyphs);

			_context = pango_context_new();
			PangoFontMapOSG* fmap = PangoFontMapOSG::instance();
			pango_context_set_font_map(_context, (PangoFontMap*)fmap->_fontmap);
			//PangoFontMap* fmap = pango_ft2_font_map_new();
			//pango_context_set_font_map(_context, fmap);

			_layout = pango_layout_new(_context);
			_renderer = std::make_shared<PangoRendererCanvas>(this, _layout);
			setForegroundColor("#000f");
			setBackgroundColor("#0000");
			setFontDescription("LiberationSans Normal Normal 14px");

			/*_geom = new osg::Geometry;
			_geom->setUseDisplayList(false);

			osg::StateSet *stateSet = _geom->getOrCreateStateSet();
			stateSet->setTextureAttributeAndModes(0, _texture.get());
			stateSet->setDataVariance(osg::Object::DYNAMIC);

			osg::Image* image = new osg::Image;
			// default to RGBA
			image->allocateImage(100, 100, 1, GL_RGBA, GL_UNSIGNED_BYTE);
			image->setInternalTextureFormat(GL_RGBA);
			image->setDataVariance(osg::Object::DYNAMIC);
			_texture->setImage(image);

			// allocate arrays for the image
			_vertices = new osg::Vec3Array(4);
			_vertices->setDataVariance(osg::Object::DYNAMIC);
			_geom->setVertexArray(_vertices);

			_texCoords = new osg::Vec2Array(4);
			_texCoords->setDataVariance(osg::Object::DYNAMIC);
			_geom->setTexCoordArray(0, _texCoords, osg::Array::BIND_PER_VERTEX);

			_colors = new osg::Vec4Array(1);
			_colors->setDataVariance(osg::Object::DYNAMIC);
			_colors->front().set(0, 100, 250, 250);
			_geom->setColorArray(_colors, osg::Array::BIND_PER_PRIMITIVE_SET);

			_prim = new osg::DrawArrays(osg::PrimitiveSet::QUADS);
			_prim->set(osg::PrimitiveSet::QUADS, 0, 4);
			_prim->setDataVariance(osg::Object::DYNAMIC);
			_geom->addPrimitiveSet(_prim);
			setDrawable(_geom);*/

			setupStyle();
		}

		PangoText::~PangoText() {
			_scene_group->removeChild(_bg);
			_scene_group->removeChild(_glyphs);
			g_object_unref(_layout);
			g_object_unref(_context);
		}

		void PangoText::updateImpl(double dt) {
			Element::updateImpl(dt);
		}

		void PangoText::staticInit() {
			if (isInit<PangoText>()) {
				return;
			}
			addStyle("foreground", "color", &PangoText::setForegroundColor);
			addStyle("background", "color", &PangoText::setBackgroundColor);
			addStyle("markup", "", &PangoText::setMarkup);
			addStyle("text", "", &PangoText::setText);
			addStyle("font", "", &PangoText::setFontDescription);
		}

		void PangoText::setText(const std::string& text) {
			pango_layout_set_attributes(_layout, nullptr);
			pango_layout_set_text(_layout, text.c_str(), text.size());
			_renderer->draw_layout(_layout);
		}

		bool PangoText::setColor(PangoRenderPart part, const std::string& colorString) {
			PangoColor* color = new PangoColor;
			short unsigned int alpha = 0;
			SG_LOG(SG_GUI, SG_ALERT, "PangoText::setColor part=" << Pango::enumToString(part) << " colorString=" << colorString);
			if (!pango_color_parse_with_alpha(color, &alpha, colorString.c_str())) {
				SG_LOG(
					SG_GUI, SG_WARN,
					"Canvas::PangoText::setColor(" << Pango::enumToString(part) << "): failed parsing color specification '" << colorString << "'"
				);
				return false;
			} else {
				_renderer->set_color(part, color, alpha);
				return true;
			}
		}

		void PangoText::setForegroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_FOREGROUND, colorString);
		}

		void PangoText::setBackgroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_BACKGROUND, colorString);
		}

		void PangoText::setMarkup(const std::string& markup) {
			pango_layout_set_markup(_layout, markup.c_str(), markup.size());
			_renderer->draw_layout(_layout);
		}

		void PangoText::setFontDescription(const std::string& descString) {
			PangoFontDescription* desc = pango_font_description_from_string(descString.c_str());
			if (!desc) {
				SG_LOG(
					SG_GENERAL, SG_ALERT,
					"CanvasPangoText::setFontDescription: failed to parse font description '" << descString << "'"
				);
				return;
			}
			pango_context_set_font_description(_context, desc);
			_renderer->draw_layout(_layout);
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

