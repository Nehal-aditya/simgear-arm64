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

#ifndef CANVAS_PANGOTEXT_HXX_
#define CANVAS_PANGOTEXT_HXX_

#include <osg/PrimitiveSet>
#include <osg/Uniform>
#include <osg/ref_ptr>
#include <string>
#include <memory>

#include <osg/Array>
#include <osg/Geometry>
#include <osgText/Glyph>
#include <type_traits>

#include "CanvasElement.hxx"
#include <simgear/canvas/elements/pangotext/PangoRendererCanvas.hxx>

class PangoRendererCanvas;

namespace simgear {
	namespace canvas {
		class PangoText;
		class PangoTextDrawable: public osg::Geometry {
			public:
				friend class PangoRendererCanvas;
				PangoTextDrawable(PangoText* element);
				void addGlyph(const osg::Vec2& llvert, const osg::Vec2& trvert, const osg::Vec2& lltex, const osg::Vec2& trtex);
				void addBackground(osg::ref_ptr<osg::Vec3Array> vertices, const osg::Vec4& bgcolor);
				void beginGlyphString(osgText::GlyphTexture* texture, const osg::Vec4& fgcolor, const osg::Vec4& bgcolor);
				void endGlyphString();
				void clear();

				void redraw();
				osg::ref_ptr<osg::StateSet> createStateSet();
				virtual void drawImplementation(osg::RenderInfo& ri) const override;
			//private:
				class GlyphString {
					public:
						GlyphString(osgText::GlyphTexture* tex, osg::Vec4 fg, osg::Vec4 bg) {
							texture = tex;
							fgcolor = fg;
							bgcolor = bg;
							indices = new osg::DrawElementsUInt(GL_TRIANGLES);
						}
						osgText::GlyphTexture* texture;
						osg::Vec4 fgcolor;
						osg::Vec4 bgcolor;
						osg::ref_ptr<osg::DrawElementsUInt> indices;
				};
				typedef std::shared_ptr<GlyphString> GlyphStringPtr;

				PangoText* _element;
				osg::ref_ptr<osg::Vec3Array> _vertices;
				osg::ref_ptr<osg::Vec2Array> _texcoords;
				std::vector<GlyphStringPtr> _glyphStrings;
				GlyphStringPtr _curGlyphString;
				osg::ref_ptr<osg::Uniform> _uRenderPart;
				osg::ref_ptr<osg::DrawElementsUInt> _bgIndices;
				osg::ref_ptr<osg::Vec4Array> _bgColors;
		};

		class PangoText: public Element {
			public:
				friend PangoRendererCanvas;

				enum class Alignment: int {
					Left = 0x01,
					HCenter = 0x02,
					Right = 0x04,
					Top = 0x10,
					VCenter = 0x20,
					Baseline = 0x40,
					Bottom = 0x80,
					Center = HCenter | VCenter,
				};

				friend Alignment operator+(Alignment left, Alignment right) {
					return 
						static_cast<Alignment>(
							static_cast<std::underlying_type<Alignment>::type>(left) |
							static_cast<std::underlying_type<Alignment>::type>(right)
						);
				}

				friend Alignment operator-(Alignment left, Alignment right) {
					return 
						static_cast<Alignment>(
							static_cast<std::underlying_type<Alignment>::type>(left) &
							~(static_cast<std::underlying_type<Alignment>::type>(right))
						);
				}

				friend bool operator&(Alignment left, Alignment right) {
					return 
						static_cast<Alignment>(
							static_cast<std::underlying_type<Alignment>::type>(left) &
							static_cast<std::underlying_type<Alignment>::type>(right)
						) == right;
				}

				static const std::string TYPE_NAME;
				static void staticInit();

				PangoText(
					const CanvasWeakPtr& canvas,
					const SGPropertyNode_ptr& node,
					const Style& parent_style,
					ElementWeakPtr parent = 0
				);
				~PangoText();

				void updateImpl(double dt);
				void redraw();

				void setText(const std::string& text);
				void setMarkup(const std::string& markup);
				void setForegroundColor(const std::string& colorString);
				void setBackgroundColor(const std::string& colorString);
				void setFontDescription(const std::string& name);
				void setAlignment(const std::string& align_string);
				void setMaxWidth(int maxWidth);
				void setMaxHeight(int maxHeight);
				void setLineSpacing(float spacing);

				Alignment alignment() const { return _alignment; };
				int heightForWidth(int w);
				int widthForHeight(int h);
				int width() const;
				int height() const;
				float lineSpacing() const;

				/// Number of text lines.
				size_t lineCount() const;

				/// Number of characters in @a line.
				size_t lineLength(size_t line) const;

				/**
				* @brief map a pixel location to a line,char position
				* Rounding is applied to make this work 'as expected' for
				* clicking on text, i.e clicks closer to the right edge
				* return the character to the right.
				*/
				osg::Vec2i getNearestCursor(const osg::Vec2& pos) const;

				/**
				* @brief Map line,char location to the top-left of the
				* glyph's box.
				* 
				* @param line 
				* @param character 
				* @return osg::Vec2 : top-left of the glyph box in pixels
				*/
				osg::Vec2 getCursorPos(size_t line, size_t character) const;


			protected:
				bool setColor(PangoRenderPart part, const std::string& colorString);
				// Recalculate offset of the text position for correct positioning with different alignments
				void updateOffset();
				virtual osg::StateSet* getOrCreateStateSet();
				PangoTextDrawable* getTextDrawable() { return _textDrawable; };
			private:
				osg::Vec2f _offset;
				Alignment _alignment;
				std::shared_ptr<PangoRendererCanvas> _renderer;
				PangoContext* _context;
				PangoLayout* _layout;
				PangoTextDrawable* _textDrawable;
				bool _dirty = false;
		};
	} // namespace canvas
} // namespace simgear

#endif /* CANVAS_PANGOTEXT_HXX_ */
