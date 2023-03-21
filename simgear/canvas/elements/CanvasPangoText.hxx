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

#include <map>
#include <string>
#include <memory>

#include <osg/Array>
#include <osg/Geometry>
#include <osg/ref_ptr>
#include <osg/Vec2>
#include <osg/Vec3>
#include <osg/Vec4>

#include <glibmm/class.h>
#include <glibmm/object.h>
#include <pangomm/context.h>
#include <pangomm/layout.h>
#include <pangomm/renderer.h>
#include <pangomm/private/renderer_p.h>

#include "CanvasElement.hxx"

namespace simgear {
	namespace canvas {
		class PangoText;

		class PangoRendererCanvas;
		class PANGOMM_API PangoRendererCanvas_Class: public Pango::Renderer_Class {
			public:
				using CppObjectType = PangoRendererCanvas;
				friend class PangoRendererCanvas;
		};
		class PangoRendererCanvas: public Pango::Renderer {
			public:
				using CppClassType = PangoRendererCanvas_Class;
				PangoRendererCanvas(PangoText* el, Glib::RefPtr<Pango::Context> ctx);

			private:
				PangoText* _el;
				static CppClassType pangorenderercanvas_class_;
		};

		class PangoText: public Element {
			public:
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

				void setText(const std::string& text);
				void setMarkup(const std::string& markup);
				void setForegroundColor(const std::string& colorString);
				void setBackgroundColor(const std::string& colorString);
				void setFontDescription(const std::string& name);
				void setAlignment(const std::string& align_string);

				int heightForWidth(int w) const;
				int maxWidth() const;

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
				bool setColor(Pango::RenderPart part, const std::string& colorString);
				virtual osg::StateSet* getOrCreateStateSet();
			
			private:
				osg::ref_ptr<osg::Geometry>  _geom;
				osg::ref_ptr<osg::DrawArrays>_prim;
				osg::ref_ptr<osg::Vec3Array> _vertices;
				osg::ref_ptr<osg::Vec2Array> _texCoords;
				osg::ref_ptr<osg::Vec4Array> _colors;
				osg::ref_ptr<osg::Texture2D> _texture;
				std::shared_ptr<PangoRendererCanvas> _renderer;
				Glib::RefPtr<Pango::Context> _context;
				Glib::RefPtr<Pango::Layout> _layout;
		};
	} // namespace canvas
} // namespace simgear

#endif /* CANVAS_PANGOTEXT_HXX_ */
