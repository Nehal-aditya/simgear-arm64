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

#include <osg/BlendFunc>
#include <osg/BufferObject>
#include <osg/PrimitiveSet>
#include <osg/State>
#include <osg/Uniform>
#include <osgText/Glyph>
#include <pango/pango-renderer.h>
#include <string>

#include <osg/Array>
#include <osg/StateSet>

#include <pango/pango-context.h>
#include <pango/pango-font.h>
#include <pango/pango-layout.h>
#include <pango/pango-types.h>

#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/scene/util/parse_color.hxx>
#include <simgear/props/props.hxx>
#include <simgear/scene/util/LoadShader.hxx>
#include <simgear/scene/util/SGProgram.hxx>

#include "CanvasPangoText.hxx"
#include "pangotext/PangoRendererCanvas.hxx"
#include "pangotext/PangoFontMapOSG.hxx"
#include "pangotext/pango-utils.hxx"

namespace simgear {
	namespace canvas {
		PangoTextDrawable::PangoTextDrawable(PangoText* element) {
			_element = element;

			_vertices = new osg::Vec3Array(osg::Array::BIND_PER_VERTEX);
			_texcoords = new osg::Vec2Array(osg::Array::BIND_PER_VERTEX);
			_bgColors = new osg::Vec4Array(osg::Array::BIND_PER_VERTEX);
			_bgIndices = new osg::DrawElementsUInt(GL_TRIANGLES);

			setVertexArray(_vertices);
			setTexCoordArray(0, _texcoords);
			setUseDisplayList(false);
			
			_uRenderPart = new osg::Uniform("uRenderPart", 0);
			createStateSet();
		}

		osg::ref_ptr<osg::StateSet> PangoTextDrawable::createStateSet() {
			osg::ref_ptr<osg::StateSet> stateSet = getOrCreateStateSet();
			stateSet->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
			stateSet->setDataVariance(osg::Object::DYNAMIC);
			auto blend = new osg::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
			stateSet->setAttributeAndModes(blend, osg::StateAttribute::ON);
			stateSet->setMode(GL_BLEND, osg::StateAttribute::ON);
			stateSet->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
			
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

			return stateSet;
		}

		void PangoTextDrawable::addGlyph(const osg::Vec2& llvert, const osg::Vec2& trvert, const osg::Vec2& lltex, const osg::Vec2& trtex) {
			unsigned int startIndex = _vertices->size();
			_vertices->reserve(startIndex + 4);
			_texcoords->reserve(startIndex + 4);
			_curGlyphString->indices->reserve(_curGlyphString->indices->size() + 6);
			_vertices->push_back({llvert.x(), llvert.y(), 0});
			_vertices->push_back({llvert.x(), trvert.y(), 0});
			_vertices->push_back({trvert.x(), trvert.y(), 0});
			_vertices->push_back({trvert.x(), llvert.y(), 0});
			_texcoords->push_back({lltex.x(), lltex.y()});
			_texcoords->push_back({lltex.x(), trtex.y()});
			_texcoords->push_back({trtex.x(), trtex.y()});
			_texcoords->push_back({trtex.x(), lltex.y()});
			_curGlyphString->indices->push_back(startIndex + 0);
			_curGlyphString->indices->push_back(startIndex + 1);
			_curGlyphString->indices->push_back(startIndex + 2);
			_curGlyphString->indices->push_back(startIndex + 0);
			_curGlyphString->indices->push_back(startIndex + 2);
			_curGlyphString->indices->push_back(startIndex + 3);
			_curGlyphString->indices->dirty();
			for (int i = 0; i < 6; i++) {
				_bgColors->push_back({0, 0, 0, 0});
			}
		}

		void PangoTextDrawable::addBackground(osg::ref_ptr<osg::Vec3Array> vertices, const osg::Vec4& bgcolor) {
			unsigned int startIndex = _vertices->size();
			_vertices->reserve(startIndex + 6);
			_texcoords->reserve(startIndex + 6);
			_bgIndices->reserve(startIndex + 6);
			for (int i = 0; i < 6; i++) {
				_vertices->push_back((*vertices)[i]);
				_texcoords->push_back({0, 0});
				_bgIndices->push_back(startIndex + i);
				_bgColors->push_back(bgcolor);
			}
			_vertices->dirty();
			_bgIndices->dirty();
			_bgColors->dirty();
		}

		void PangoTextDrawable::beginGlyphString(osgText::GlyphTexture* texture, const osg::Vec4& fgcolor, const osg::Vec4& bgcolor) {
			_curGlyphString = std::make_shared<GlyphString>(texture, fgcolor, bgcolor);
		}
		
		void PangoTextDrawable::endGlyphString() {
			if (!_curGlyphString) {
				return;
			}
			_glyphStrings.push_back(_curGlyphString);
			dirtyBound();
			dirtyDisplayList();
			dirtyGLObjects();
			_vertices->dirty();
			_texcoords->dirty();
			addPrimitiveSet(_curGlyphString->indices);
			_curGlyphString->indices->dirty();
			_curGlyphString = nullptr;
		}

		void PangoTextDrawable::clear() {
			removePrimitiveSet(0, getNumPrimitiveSets());
			_glyphStrings.clear();
			_vertices->clear();
			_texcoords->clear();
			dirtyBound();
			dirtyDisplayList();
			dirtyGLObjects();
			_vertices->dirty();
			_texcoords->dirty();
		}

		void PangoTextDrawable::redraw() {
			clear();
			_element->redraw();
		}

		void PangoTextDrawable::drawImplementation(osg::RenderInfo& ri) const {
			osg::State& state = *ri.getState();
			// Ensure vertex arrays / VBOs are bound
			drawVertexArraysImplementation(ri);

    			// the shader draws both foreground and background and expects glyph geometry
			// when this is set to PANGO_RENDER_PART_FOREGROUND
			_uRenderPart->set(PANGO_RENDER_PART_FOREGROUND);

			// Draw each homogeneous glyph string
			// They are not equivalent to PangoGlyphString's, while both our glyph string and PangoGlyphString
			// have the same font, color, etc. for all their glyphs, not all glyphs of the font might fit onto
			// the same texture, thus there can be multiple osgText::GlyphTextures for one PangoGlyphString.
			// We create a GlyphString for every GlyphTexture.
			for (auto g : _glyphStrings) {
				state.applyTextureAttribute(0, g->texture);

				//state.Color(g->bgcolor.r(), g->bgcolor.g(), g->bgcolor.b(), g->bgcolor.a());
				//state.Color(0, 0, 1, 1);
				//g->bgIndices->draw(state, false);
				
				state.Color(g->fgcolor.r(), g->fgcolor.g(), g->fgcolor.b(), g->fgcolor.a());
				g->indices->draw(state, false);
			}
			_bgIndices->draw(state, false);
		}

		const std::string PangoText::TYPE_NAME = "pangotext";

		PangoText::PangoText(
			const CanvasWeakPtr& canvas,
			const SGPropertyNode_ptr& node,
			const Style& parent_style,
			ElementWeakPtr parent
		): Element(canvas, node, parent_style, parent) {
			staticInit();
			_textDrawable = new PangoTextDrawable(this);
			setDrawable(_textDrawable);

			_context = pango_context_new();
			PangoFontMapOSG* fmap = PangoFontMapOSG::instance();
			pango_context_set_font_map(_context, fmap->gobj());

			_layout = pango_layout_new(_context);
			_renderer = std::make_shared<PangoRendererCanvas>(this, _layout);
			setFontDescription("LiberationSans Normal Normal 14px");
			setForegroundColor("#000f");
			setBackgroundColor("#0000");
		}

		PangoText::~PangoText() {
			g_object_unref(_layout);
			g_object_unref(_context);
		}

		void PangoText::updateImpl(double dt) {
			Element::updateImpl(dt);
			//if (_dirty) {
				_renderer->draw_layout(_layout);
				//_dirty = false;
			//}
		}

		void PangoText::redraw() {
			_renderer->draw_layout(_layout);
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
			addStyle("max-width", "numeric", &PangoText::setMaxWidth);
			addStyle("max-height", "numeric", &PangoText::setMaxHeight);
			addStyle("alignment", "", &PangoText::setAlignment);
			addStyle("line-spacing", "numeric", &PangoText::setLineSpacing);
		}

		void PangoText::setText(const std::string& text) {
			pango_layout_set_attributes(_layout, nullptr);
			pango_layout_set_text(_layout, text.c_str(), text.size());
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		bool PangoText::setColor(PangoRenderPart part, const std::string& colorString) {
			osg::Vec4f color;
			if (!simgear::parseColor(colorString, color)) {
				SG_LOG(
					SG_GUI, SG_WARN,
					"Canvas::PangoText::setColor(" << Pango::enumToString(part) << "): failed parsing color specification '" << colorString << "'"
				);
				return false;
			} else {
				_renderer->set_color(part, color);
				return true;
			}
			_dirty = true;
		}

		void PangoText::setForegroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_FOREGROUND, colorString);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setBackgroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_BACKGROUND, colorString);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setMarkup(const std::string& markup) {
			pango_layout_set_attributes(_layout, nullptr);
			pango_layout_set_markup(_layout, markup.c_str(), markup.size());
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setFontDescription(const std::string& descString) {
			PangoFontDescription* desc = pango_font_description_from_string(descString.c_str());
			if (!desc) {
				SG_LOG(
					SG_GENERAL, SG_WARN,
					"CanvasPangoText::setFontDescription: failed to parse font description '" << descString << "'"
				);
				return;
			}
			pango_context_set_font_description(_context, desc);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setAlignment(const std::string& align_string) {
			Alignment hAlign;
			PangoAlignment pangoAlign;
			Alignment vAlign;
			size_t hyphenPos = align_string.find("-");
			if (hyphenPos == std::string::npos) {
				SG_LOG(SG_GUI, SG_WARN, "canvas::PangoText::setAlignment: invalid alignment string '" << align_string << "'");
				return;
			}
			const std::string hAlignStr = align_string.substr(0, hyphenPos);
			const std::string vAlignStr = align_string.substr(hyphenPos + 1);

			if (hAlignStr == "left") {
				hAlign = Alignment::Left;
				pangoAlign = PANGO_ALIGN_LEFT;
			} else if (hAlignStr == "center") {
				hAlign = Alignment::HCenter;
				pangoAlign = PANGO_ALIGN_CENTER;
			} else if (hAlignStr == "right") {
				hAlign = Alignment::Right;
				pangoAlign = PANGO_ALIGN_RIGHT;
			} else {
				hAlign = Alignment::Left;
				pangoAlign = PANGO_ALIGN_RIGHT;
				SG_LOG(SG_GUI, SG_WARN, "canvas::PangoText::setAlignment: unknown horizontal alignment '" << hAlignStr << "'");
			}
			if (vAlignStr == "top") {
				vAlign = Alignment::Top;
			} else if (vAlignStr == "center") {
				vAlign = Alignment::VCenter;
			} else if (vAlignStr == "baseline") {
				vAlign = Alignment::Baseline;
			} else if (vAlignStr == "bottom") {
				vAlign = Alignment::Bottom;
			} else {
				vAlign = Alignment::Baseline;
				SG_LOG(SG_GUI, SG_WARN, "canvas::PangoText::setAlignment: unknown vertical alignment '" << vAlignStr << "'");
			}

			_alignment = hAlign + vAlign;

			pango_layout_set_alignment(_layout, pangoAlign);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setMaxWidth(int maxWidth) {
			pango_layout_set_width(_layout, maxWidth * PANGO_SCALE);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setMaxHeight(int maxHeight) {
			pango_layout_set_height(_layout, maxHeight * PANGO_SCALE);
			//_renderer->draw_layout(_layout);
			_dirty = true;
		}

		void PangoText::setLineSpacing(float spacing) {
			pango_layout_set_line_spacing(_layout, spacing);
			_dirty = true;
		}

		int PangoText::heightForWidth(int w)  {
			int oldWidth = pango_layout_get_width(_layout);
			int oldHeight = pango_layout_get_height(_layout);
			pango_layout_set_width(_layout, w);
			pango_layout_set_height(_layout, -1);
			_renderer->draw_layout(_layout);

			int retval = height();
			pango_layout_set_width(_layout, oldWidth);
			pango_layout_set_height(_layout, oldHeight);
			_renderer->draw_layout(_layout);
			return retval;
		}

		int PangoText::widthForHeight(int h) {
			int oldWidth = pango_layout_get_width(_layout);
			int oldHeight = pango_layout_get_height(_layout);
			pango_layout_set_width(_layout, -1);
			pango_layout_set_height(_layout, h);
			_renderer->draw_layout(_layout);
			
			int retval = width();
			pango_layout_set_width(_layout, oldWidth);
			pango_layout_set_height(_layout, oldHeight);
			_renderer->draw_layout(_layout);
			return retval;
		}

		int PangoText::width() const {
			PangoRectangle rect;
			pango_layout_get_pixel_extents(_layout, nullptr, &rect);
			return rect.width;
		}
		int PangoText::height() const {
			PangoRectangle rect;
			pango_layout_get_pixel_extents(_layout, nullptr, &rect);
			return rect.height;
		}

		// Number of text lines.
		size_t PangoText::lineCount() const {
			return pango_layout_get_line_count(_layout);
		}
		// Number of characters in @a line.
		size_t PangoText::lineLength(size_t lineIndex) const {
			PangoLayoutLine *line = pango_layout_get_line_readonly(_layout, lineIndex);
			if (line) {
				const char *text = pango_layout_get_text(_layout);
				return g_utf8_strlen(text + line->start_index, line->length);
			}
			return -1;
		}

		float PangoText::lineSpacing() const {
			return pango_layout_get_line_spacing(_layout);
		}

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

		void PangoText::updateOffset() {
			if (pango_layout_get_line_count(_layout) == 0) {
				_offset.x() = 0;
				_offset.y() = 0;
				return;
			}
			PangoRectangle rect;
			pango_layout_get_pixel_extents(_layout, nullptr, &rect);
			
			int lineHeight;
			pango_layout_line_get_height(pango_layout_get_line_readonly(_layout, 0), &lineHeight);
			lineHeight /= PANGO_SCALE;

			if (_alignment & Alignment::Left) {
				_offset.x() = -rect.x;
			} else if (_alignment & Alignment::HCenter) {
				_offset.x() = -rect.x - rect.width * 0.5;
			} else if (_alignment & Alignment::Right) {
				_offset.x() = -rect.x - rect.width;
			}

			if (_alignment & Alignment::Top) {
				_offset.y() = -rect.y;
			} else if (_alignment & Alignment::VCenter) {
				_offset.y() = -rect.y - lineHeight * 0.5;
			} else if (_alignment & Alignment::Baseline) {
				_offset.y() = -rect.y - pango_layout_get_baseline(_layout) / (float)PANGO_SCALE;
			} else if (_alignment & Alignment::Bottom) {
				_offset.y() = -rect.y - lineHeight;
			}
		}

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

