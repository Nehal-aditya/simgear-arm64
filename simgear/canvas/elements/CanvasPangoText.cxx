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

#include <algorithm>
#include <string>

#include <osg/BlendFunc>
#include <osg/PrimitiveSet>
#include <osg/State>
#include <osg/StateAttribute>
#include <osg/Uniform>
#include <osgText/Glyph>
#include <osg/Array>
#include <osg/StateSet>

#include <glib.h>
#include <pango/pango-renderer.h>
#include <pango/pango-context.h>
#include <pango/pango-font.h>
#include <pango/pango-layout.h>
#include <pango/pango-types.h>

#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/scene/util/parse_color.hxx>
#include <simgear/props/props.hxx>
#include <simgear/misc/strutils.hxx>
#include <simgear/scene/util/LoadShader.hxx>
#include <simgear/scene/util/SGProgram.hxx>
#include <vector>

#include "CanvasPangoText.hxx"
#include "pangotext/PangoRendererCanvas.hxx"
#include "pangotext/PangoFontMapOSG.hxx"
#include "pangotext/pango-utils.hxx"
#include "simgear/math/SGRect.hxx"

namespace simgear {
	namespace canvas {
		PangoTextDrawable::PangoTextDrawable(PangoText* element) {
			_element = element;

			_vertices = new osg::Vec3Array(osg::Array::BIND_PER_VERTEX);
			_texcoords = new osg::Vec2Array(osg::Array::BIND_PER_VERTEX);
			_colors = new osg::Vec4Array(osg::Array::BIND_PER_VERTEX);
			_normals = new osg::Vec3Array(osg::Array::BIND_PER_VERTEX);
			_decoIndices = new osg::DrawElementsUInt(GL_TRIANGLES);
			addPrimitiveSet(_decoIndices);

			setVertexArray(_vertices);
			setTexCoordArray(0, _texcoords);
			setColorArray(_colors);
			setNormalArray(_normals);
			setUseDisplayList(false);
			setDataVariance(osg::Object::DYNAMIC);

			_uSelectionColor = new osg::Uniform(osg::Uniform::FLOAT_VEC4, "selectionColor");

			createStateSet();
		}

		osg::ref_ptr<osg::StateSet> PangoTextDrawable::createStateSet() {
			osg::ref_ptr<osg::StateSet> stateSet = getOrCreateStateSet();
			stateSet->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
			stateSet->setDataVariance(osg::Object::DYNAMIC);
			stateSet->setAttributeAndModes(
				new osg::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA),
				osg::StateAttribute::ON
			);
			stateSet->setMode(GL_BLEND, osg::StateAttribute::ON);
			stateSet->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);
			
			stateSet->addUniform(new osg::Uniform("glyphTexture", 0));
			stateSet->addUniform(_uSelectionColor);
			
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

		void PangoTextDrawable::addGlyph(float left, float bottom, float right, float top, const osg::Vec2& lltex, const osg::Vec2& trtex) {
			if (!_curGlyphString) {
				return;
			}
			unsigned int startIndex = _vertices->size();
			_vertices->push_back({left, bottom, 0});
			_vertices->push_back({left, top, 0});
			_vertices->push_back({right, top, 0});
			_vertices->push_back({right, bottom, 0});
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
			_glyphStartVertexIndices.push_back(startIndex);
			for (int i = 0; i < 4; i++) {
				_colors->push_back(_curGlyphString->color);
				_normals->push_back({PANGO_RENDER_PART_FOREGROUND, 0, 0});
			}
		}

		void PangoTextDrawable::addTrapezoid(PangoRenderPart part, osg::ref_ptr<osg::Vec3Array> vertices, const osg::Vec4& color) {
			unsigned int startIndex = _vertices->size();
			for (int i = 0; i < 6; i++) {
				_vertices->push_back((*vertices)[i]);
				_normals->push_back({(float)part, 0, 0});
				_texcoords->push_back({0, 0});
				_decoIndices->push_back(startIndex + i);
				_colors->push_back(color);
			}
		}

		void PangoTextDrawable::addBackground(float left, float bottom, float right, float top, const osg::Vec4& bgcolor) {
			if (!_curGlyphString) {
				return;
			}
			unsigned int startIndex = _vertices->size();
			_vertices->push_back({left, bottom, 0});
			_vertices->push_back({left, top, 0});
			_vertices->push_back({right, top, 0});
			_vertices->push_back({right, bottom, 0});
			_texcoords->push_back({0, 0});
			_texcoords->push_back({0, 0});
			_texcoords->push_back({0, 0});
			_texcoords->push_back({0, 0});
			_curGlyphString->bgindices->push_back(startIndex + 0);
			_curGlyphString->bgindices->push_back(startIndex + 1);
			_curGlyphString->bgindices->push_back(startIndex + 2);
			_curGlyphString->bgindices->push_back(startIndex + 0);
			_curGlyphString->bgindices->push_back(startIndex + 2);
			_curGlyphString->bgindices->push_back(startIndex + 3);
			for (int i = 0; i < 4; i++) {
				_colors->push_back(bgcolor);
				_normals->push_back({PANGO_RENDER_PART_BACKGROUND, 0, 0});
			}
		}

		void PangoTextDrawable::beginGlyphString(osgText::GlyphTexture* texture, const osg::Vec4& color) {
			_curGlyphString = std::make_shared<GlyphString>(texture, color);
		}
		
		void PangoTextDrawable::endGlyphString() {
			if (!_curGlyphString) {
				return;
			}
			_glyphStrings.push_back(_curGlyphString);
			_normals->dirty();
			_vertices->dirty();
			_texcoords->dirty();
			_decoIndices->dirty();
			_colors->dirty();
			_curGlyphString->bgindices->dirty();
			_curGlyphString->indices->dirty();
			addPrimitiveSet(_curGlyphString->bgindices);
			addPrimitiveSet(_curGlyphString->indices);
			_curGlyphString = nullptr;
		}

		void PangoTextDrawable::clear() {
			removePrimitiveSet(0, getNumPrimitiveSets());
			_glyphStrings.clear();
			_normals->clear();
			_vertices->clear();
			_texcoords->clear();
			_colors->clear();
			_decoIndices->clear();
			_glyphStartVertexIndices.clear();
			_normals->dirty();
			_vertices->dirty();
			_texcoords->dirty();
			_decoIndices->dirty();
			_colors->dirty();
		}

		void PangoTextDrawable::setSelection(int startGlyph, int endGlyph) {
			if (startGlyph < 0 && endGlyph < 0) {
				clearSelection();
				return;
			}
			if (startGlyph > endGlyph) {
				std::swap(startGlyph, endGlyph);
			}
			startGlyph = std::clamp(startGlyph, 0, (int)_glyphStartVertexIndices.size());
			endGlyph = std::clamp(endGlyph, 0, (int)_glyphStartVertexIndices.size());
			for (int i = startGlyph; i < endGlyph; i++) {
				for (int v = 0; v < 8; v++) {
					(*_normals)[_glyphStartVertexIndices[i] + v].y() = 1;
				}
			}
		}

		void PangoTextDrawable::setSelectionColor(const osg::Vec4& color) {
			_uSelectionColor->set(color);
		}

		void PangoTextDrawable::clearSelection() {
			for (int startIndex: _glyphStartVertexIndices) {
				for (int v = 0; v < 8; v++) {
					(*_normals)[startIndex + v].y() = 0;
				}
			}
		}

		void PangoTextDrawable::drawImplementation(osg::RenderInfo& ri) const {
			if (_glyphStrings.size() == 0) {
				return;
			}
			osg::State& state = *ri.getState();
			// Ensure vertex arrays / VBOs are bound
			drawVertexArraysImplementation(ri);

			// Draw each homogeneous glyph string
			// They are not equivalent to PangoGlyphString's, while both our glyph string and PangoGlyphString
			// have the same font, color, etc. for all their glyphs, not all glyphs of the font might fit onto
			// the same texture, thus there can be multiple osgText::GlyphTextures for one PangoGlyphString.
			// We create a GlyphString for every GlyphTexture.
			for (auto g: _glyphStrings) {
				state.applyTextureAttribute(0, g->texture);
				g->bgindices->draw(state, false);
				g->indices->draw(state, false);
			}
			_decoIndices->draw(state, false);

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
			setLineColor("#000f");
			setSelectionColor("#58ff");
		}

		PangoText::~PangoText() {
			g_object_unref(_layout);
			g_object_unref(_context);
		}

		void PangoText::updateImpl(double dt) {
			Element::updateImpl(dt);
			if (_dirty) {
				redraw();
				_dirty = false;
			}
		}

		void PangoText::redraw() {
			_textDrawable->clear();
			updateOffset();
			_renderer->draw_layout(_layout);
			_textDrawable->setSelection(byteIndexToCharIndex(_selection.first), byteIndexToCharIndex(_selection.second));
		}

		void PangoText::staticInit() {
			if (isInit<PangoText>()) {
				return;
			}
			addStyle("foreground-color", "color", &PangoText::setForegroundColor);
			addStyle("background-color", "color", &PangoText::setBackgroundColor);
			addStyle("line-color", "color", &PangoText::setLineColor);
			addStyle("selection-color", "color", &PangoText::setSelectionColor);
			addStyle("markup", "", &PangoText::setMarkup);
			addStyle("text", "", &PangoText::setText);
			addStyle("font", "", &PangoText::setFontDescription);
			addStyle("max-width", "numeric", &PangoText::setMaxWidth);
			addStyle("max-height", "numeric", &PangoText::setMaxHeight);
			addStyle("alignment", "", &PangoText::setAlignment);
			addStyle("line-spacing", "numeric", &PangoText::setLineSpacing);
		}

		void PangoText::setText(const std::string& text) {
			if (_ignoreStyleCallbacks) {
				return;
			}
			_ignoreStyleCallbacks = true;
			_node->setStringValue("text", text);
			_node->setStringValue("markup", text);
			_ignoreStyleCallbacks = false;
			pango_layout_set_attributes(_layout, nullptr);
			pango_layout_set_text(_layout, text.c_str(), text.size());
			_markup = text;
			_text = text;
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
			}
			_renderer->set_color(part, color);
			_dirty = true;
			return true;
		}

		void PangoText::setForegroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_FOREGROUND, colorString);
			setLineColor(colorString);
		}

		void PangoText::setBackgroundColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_BACKGROUND, colorString);
		}

		void PangoText::setLineColor(const std::string& colorString) {
			setColor(PANGO_RENDER_PART_OVERLINE, colorString);
			setColor(PANGO_RENDER_PART_STRIKETHROUGH, colorString);
			setColor(PANGO_RENDER_PART_UNDERLINE, colorString);
		}

		void PangoText::setSelectionColor(const std::string& colorString) {
			osg::Vec4f color;
			if (!simgear::parseColor(colorString, color)) {
				SG_LOG(
					SG_GUI, SG_WARN,
					"Canvas::PangoText::setSelectionColor(): failed parsing color specification '" << colorString << "'"
				);
			}
			_textDrawable->setSelectionColor(color);
			_dirty = true;
		}

		void PangoText::setMarkup(const std::string& markup) {
			if (_ignoreStyleCallbacks) {
				return;
			}
			_ignoreStyleCallbacks = true;
			_node->setStringValue("text", "");
			_ignoreStyleCallbacks = false;
			pango_layout_set_attributes(_layout, nullptr);
			pango_layout_set_markup(_layout, markup.c_str(), markup.size());
			_text = pango_layout_get_text(_layout);
			_markup = markup;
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
			_dirty = true;
		}

		void PangoText::setMaxWidth(int maxWidth) {
			pango_layout_set_width(_layout, maxWidth * PANGO_SCALE);
			_dirty = true;
		}

		void PangoText::setMaxHeight(int maxHeight) {
			pango_layout_set_height(_layout, maxHeight * PANGO_SCALE);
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
				return g_utf8_strlen(_text.c_str() + line->start_index, line->length);
			}
			return -1;
		}

		float PangoText::lineSpacing() const {
			return pango_layout_get_line_spacing(_layout);
		}

		std::string PangoText::selectedText() const {
			if (_selection.first < 0 or _selection.second < 0) {
				return "";
			}
			int start = std::min(_selection.first, _selection.second);
			int end = std::max(_selection.first, _selection.second);
			return _text.substr(start, end - start);
		}

		void PangoText::setSelection(int startByteIndex, int endByteIndex) {
			_selection = {startByteIndex, endByteIndex};
			_dirty = true;
		}
		void PangoText::clearSelection() {
			_selection = {-1, -1};
			_dirty = true;
		}

		int PangoText::posToByteIndex(const osg::Vec2& pos) const {
			int i;
			int trailing;
			const char* text = _text.c_str();
			pango_layout_xy_to_index(_layout, pos.x() * PANGO_SCALE, pos.y() * PANGO_SCALE, &i, &trailing);
			while (trailing--) {
				i = g_utf8_next_char(text + i) - text;
			}
			return i;
		}

		const SGRectf& PangoText::cursorRect() const {
			return _cursorRect;
		}

		void PangoText::moveCursorToPosition(const osg::Vec2& pos) {
			_cursorByteIndex = posToByteIndex(pos);
			moveCursorToByteIndex(_cursorByteIndex);
		}
		
		void PangoText::moveCursorToByteIndex(int index) {
			index = std::clamp(index, 0, (int)_text.size());
			_cursorRect = byteIndexToCursorRect(index);
			_cursorByteIndex = index;
		}

		void PangoText::moveCursor(int direction) {
			if (
				(direction == -1 && _cursorByteIndex <= 0) or
				(direction == 1 && _cursorByteIndex >= (int)_text.size())
			) {
				return;
			}

			int newIndex = _cursorByteIndex;
			int newTrailing;
			const char* text = _text.c_str();
			while (direction != 0) {
				if (direction > 0) {
					pango_layout_move_cursor_visually(_layout, true, newIndex, 0, 1, &newIndex, &newTrailing);
					direction--;
				} else {
					pango_layout_move_cursor_visually(_layout, true, newIndex, 0, -1, &newIndex, &newTrailing);
					direction++;
				}
				while (newTrailing--) {
					newIndex = g_utf8_next_char(text + newIndex) - text;
				}
				_cursorByteIndex = newIndex;
			}
			_cursorRect = byteIndexToCursorRect(_cursorByteIndex);
			_cursorTrailing = newTrailing;
		}
		
		void PangoText::insertAtCursor(const std::string& s) {
			_text.insert(_cursorByteIndex, s);
			setText(_text);
			moveCursorToByteIndex(_cursorByteIndex + s.size());
		}

		void PangoText::removeAtCursor(int beforeOrAfter) {
			int before, after, t;
			if (beforeOrAfter > 0) {
				before = _cursorByteIndex;
				pango_layout_move_cursor_visually(_layout, true, before, 0, 1, &after, &t);
			} else {
				after = _cursorByteIndex;
				pango_layout_move_cursor_visually(_layout, true, after, 0, -1, &before, &t);
			}
			after += t;
			if (before < 0 or after > (int)_text.size()) {
				return;
			}
			std::string first = _text.substr(0, before);
			std::string second = _text.substr(after);
			setText(first + second);
			moveCursorToByteIndex(before);
		}

		void PangoText::removeSelection() {
			if (_selection.first < 0 or _selection.second < 0) {
				return;
			}
			int start = std::min(_selection.first, _selection.second);
			int end = std::max(_selection.first, _selection.second);
			start = std::clamp(start, 0, (int)_text.size());
			end = std::clamp(end, 0, (int)_text.size());
			std::string first = _text.substr(0, start);
			std::string second = _text.substr(end);
			setText(first + second);
			moveCursorToByteIndex(start);
			_selection = {-1, -1};
		}
		
		/**
		* @brief map a pixel location to the closest possible cursor location in this text
		* @param pos Pixel location of e.g. a mouse click, to find the closest cursor location (i.e. character boundary) for
		* @return cursor rectangle. If width is nonzero, the cursor is slanted due to being inside text with an italic font.
		*/
		SGRectf PangoText::posToCursorRect(const osg::Vec2& pos) const {
			int i = posToByteIndex(pos);
			return byteIndexToCursorRect(i);
		}

		SGRectf PangoText::byteIndexToCursorRect(int i) const {
			PangoRectangle rect;
			pango_layout_get_caret_pos(_layout, i, &rect, nullptr);

			SGRectf box;
			box.setX((float)rect.x / PANGO_SCALE);
			box.setY((float)rect.y / PANGO_SCALE);
			box.setWidth((float)rect.width / PANGO_SCALE);
			box.setHeight((float)rect.height / PANGO_SCALE);

			return box;
		}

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

		int PangoText::byteIndexToCharIndex(const int byteIndex) const {
			if (byteIndex < 0) {
				return -1;
			}
			return g_utf8_pointer_to_offset(_text.c_str(), _text.c_str() + byteIndex);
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

