// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief A text on the Canvas, with markup support through Pango
 */

#ifndef CANVAS_PANGOTEXT_HXX_
#define CANVAS_PANGOTEXT_HXX_

#include <memory>
#include <pango/pango-types.h>
#include <string>
#include <type_traits>

#include <osg/Array>
#include <osg/BoundingBox>
#include <osg/Geometry>
#include <osg/PrimitiveSet>
#include <osg/Uniform>
#include <osg/ref_ptr>
#include <osgText/Glyph>

#include <pango/pango-renderer.h>

#include "CanvasElement.hxx"
#include "pango/Renderer.hxx"

namespace simgear {
namespace canvas {
class RichText;
class RichTextDrawable : public osg::Geometry
{
public:
    friend class Renderer;
    RichTextDrawable(RichText* element);
    void addGlyph(float left, float bottom, float right, float top, const osg::Vec2& lltex, const osg::Vec2& trtex);
    void addTrapezoid(PangoRenderPart part, osg::ref_ptr<osg::Vec3Array> vertices, const osg::Vec4& color);
    void addBackground(float left, float bottom, float right, float top, const osg::Vec4& bgcolor);
    void beginGlyphString(osgText::GlyphTexture* texture, const osg::Vec4& color);
    void endGlyphString();
    void clear();

    void setSelection(int startGlyph, int endGlyph);
    void setSelectionColor(const osg::Vec4f& color);
    void clearSelection();

    osg::ref_ptr<osg::StateSet> createStateSet();
    virtual void drawImplementation(osg::RenderInfo& ri) const override;
    class GlyphString
    {
    public:
        GlyphString(osgText::GlyphTexture* tex, osg::Vec4 col)
        {
            texture = tex;
            color = col;
            indices = new osg::DrawElementsUInt(GL_TRIANGLES);
            bgindices = new osg::DrawElementsUInt(GL_TRIANGLES);
        }
        osgText::GlyphTexture* texture;
        osg::Vec4 color;
        osg::ref_ptr<osg::DrawElementsUInt> indices;
        osg::ref_ptr<osg::DrawElementsUInt> bgindices;
    };
    virtual osg::BoundingBox computeBoundingBox() const override;
    typedef std::shared_ptr<GlyphString> GlyphStringPtr;

    RichText* _element;
    osg::ref_ptr<osg::Vec3Array> _vertices;
    osg::ref_ptr<osg::Vec2Array> _texcoords;
    osg::ref_ptr<osg::Vec3Array> _normals;
    osg::ref_ptr<osg::Vec4Array> _colors;
    osg::ref_ptr<osg::DrawElementsUInt> _decoIndices;
    std::vector<GlyphStringPtr> _glyphStrings;
    GlyphStringPtr _curGlyphString;
    std::vector<int> _glyphStartVertexIndices;
    osg::ref_ptr<osg::Uniform> _uSelectionColor;
};

class RichText : public Element
{
public:
    friend pango::Renderer;

    enum class Alignment : int {
        Left = 0x01,
        HCenter = 0x02,
        Right = 0x04,
        Top = 0x10,
        VCenter = 0x20,
        Baseline = 0x40,
        Bottom = 0x80,
        Center = HCenter | VCenter,
    };

    friend Alignment operator+(Alignment left, Alignment right)
    {
        return static_cast<Alignment>(
            static_cast<std::underlying_type<Alignment>::type>(left) |
            static_cast<std::underlying_type<Alignment>::type>(right));
    }

    friend Alignment operator-(Alignment left, Alignment right)
    {
        return static_cast<Alignment>(
            static_cast<std::underlying_type<Alignment>::type>(left) &
            ~(static_cast<std::underlying_type<Alignment>::type>(right)));
    }

    friend bool operator&(Alignment left, Alignment right)
    {
        return static_cast<Alignment>(
                   static_cast<std::underlying_type<Alignment>::type>(left) &
                   static_cast<std::underlying_type<Alignment>::type>(right)) == right;
    }

    static const std::string TYPE_NAME;
    static void staticInit();

    RichText(
        const CanvasWeakPtr& canvas,
        const SGPropertyNode_ptr& node,
        const Style& parent_style,
        ElementWeakPtr parent = 0);
    ~RichText();

    void updateImpl(double dt);
    void redraw();

    void setText(const std::string& text);
    void setMarkup(const std::string& markup);
    void setForegroundColor(const std::string& colorString);
    void setBackgroundColor(const std::string& colorString);
    void setLineColor(const std::string& colorString);
    void setSelectionColor(const std::string& colorString);
    void setFontDescription(const std::string& name);
    void setAlignment(const std::string& align_string);
    void setMaxWidth(int maxWidth);
    void setMaxHeight(int maxHeight);
    void setLineSpacing(float spacing);
    void setPadding(int padding);
    void setSelection(int startByteIndex, int endByteIndex);
    void clearSelection();

    Alignment alignment() const { return _alignment; };
    std::string text() const { return _text; };
    std::string markup() const { return _markup; };
    int heightForWidth(int w);
    int widthForHeight(int h);
    int width();
    int height();
    float lineSpacing() const;
    int padding() const { return _padding; };
    const std::pair<int, int>& selection() const { return _selection; };
    std::string selectedText() const;

    /// Number of text lines.
    size_t lineCount() const;

    /// Number of characters in @a line.
    size_t lineLength(size_t line) const;

    const SGRectf& cursorRect() const;
    const int cursorByteIndex() const { return _cursorByteIndex; };
    void moveCursorToPosition(const osg::Vec2& pos);
    void moveCursorToByteIndex(int index);
    void moveCursor(int direction);
    void insertAtCursor(const std::string& s);
    void removeAtCursor(int beforeOrAfter);
    void removeSelection();

    /**
				* @brief map a pixel location to the closest possible cursor location in this text
				* @param pos Pixel location of e.g. a mouse click, to find the closest cursor location (i.e. character boundary) for
				* @return where the top end of the cursor line should be.
				*/
    SGRectf posToCursorRect(const osg::Vec2& pos) const;
    SGRectf byteIndexToCursorRect(int i) const;

    int posToByteIndex(const osg::Vec2& pos) const;
    int byteIndexToCharIndex(const int index) const;

protected:
    bool setColor(PangoRenderPart part, const std::string& colorString);
    // Recalculate offset of the text position for correct positioning with different alignments
    void updateOffset();
    virtual osg::StateSet* getOrCreateStateSet();
    RichTextDrawable* getTextDrawable() { return _textDrawable; };

private:
    osg::Vec2f _offset = {0, 0};
    Alignment _alignment = Alignment::Left + Alignment::Baseline;
    std::shared_ptr<pango::Renderer> _renderer;
    PangoContext* _context;
    PangoLayout* _layout;
    RichTextDrawable* _textDrawable;
    SGRectf _cursorRect;
    std::string _text = "";
    std::string _markup = "";
    int _cursorByteIndex = 0;
    int _cursorTrailing = 0;
    int _padding = 0;
    std::pair<int, int> _selection = {-1, -1};
    bool _dirty = false;
    bool _ignoreStyleCallbacks = false;
    PangoRectangle* _rect = nullptr;
};
} // namespace canvas
} // namespace simgear

#endif /* CANVAS_PANGOTEXT_HXX_ */
