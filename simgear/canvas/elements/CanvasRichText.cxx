// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief A text on the Canvas, with markup support through Pango
 */

#include <algorithm>
#include <cstddef>
#include <osg/BoundingBox>
#include <string>

#include <osg/Array>
#include <osg/BlendFunc>
#include <osg/PrimitiveSet>
#include <osg/State>
#include <osg/StateAttribute>
#include <osg/StateSet>
#include <osg/Uniform>
#include <osgText/Glyph>

#include <glib.h>
#include <pango/pango-context.h>
#include <pango/pango-font.h>
#include <pango/pango-layout.h>
#include <pango/pango-renderer.h>
#include <pango/pango-types.h>

#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/props/props.hxx>
#include <simgear/scene/util/LoadShader.hxx>
#include <simgear/scene/util/SGProgram.hxx>
#include <simgear/scene/util/parse_color.hxx>
#include <vector>

#include "CanvasRichText.hxx"
#include "pango/FontMap.hxx"
#include "pango/Renderer.hxx"
#include "pango/pango-utils.hxx"

namespace simgear {
namespace canvas {
RichTextDrawable::RichTextDrawable(RichText* element)
{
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
    _boundingBox = {0, 0, 0, 0, 0, 0};

    createStateSet();
}

osg::ref_ptr<osg::StateSet> RichTextDrawable::createStateSet()
{
    osg::ref_ptr<osg::StateSet> stateSet = getOrCreateStateSet();
    stateSet->setRenderingHint(osg::StateSet::TRANSPARENT_BIN);
    stateSet->setDataVariance(osg::Object::DYNAMIC);
    stateSet->setAttributeAndModes(
        new osg::BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA),
        osg::StateAttribute::ON);
    stateSet->setMode(GL_BLEND, osg::StateAttribute::ON);
    stateSet->setMode(GL_CULL_FACE, osg::StateAttribute::OFF);

    stateSet->addUniform(new osg::Uniform("glyphTexture", 0));
    stateSet->addUniform(_uSelectionColor);

    auto program = new SGProgram;
    auto vs = new osg::Shader(osg::Shader::VERTEX);
    if (simgear::loadShaderFromDataFile(vs, "Shaders/Canvas/richtext.vert")) {
        program->addShader(vs);
    } else {
        SG_LOG(SG_GL, SG_ALERT, "canvas::RichText: Failed to load vertex shader");
    }
    auto fs = new osg::Shader(osg::Shader::FRAGMENT);
    if (simgear::loadShaderFromDataFile(fs, "Shaders/Canvas/richtext.frag")) {
        program->addShader(fs);
    } else {
        SG_LOG(SG_GL, SG_ALERT, "canvas::RichText: Failed to load fragment shader");
    }
    stateSet->setAttributeAndModes(program);

    return stateSet;
}

osg::BoundingBox RichTextDrawable::computeBoundingBox() const
{
    _boundingBox = {0, 0, 0, 0, 0, 0};
    for (osg::Vec3 v : *_vertices) {
        _boundingBox.expandBy(v);
    }
    _boundingBox.xMin() += _element->padding();
    _boundingBox.yMin() += _element->padding();
    _boundingBox.xMax() += _element->padding();
    _boundingBox.yMax() += _element->padding();
    return _boundingBox;
}

void RichTextDrawable::addGlyph(float left, float bottom, float right, float top, const osg::Vec2& lltex, const osg::Vec2& trtex)
{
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

void RichTextDrawable::addTrapezoid(/*PangoRenderPart*/ int part, osg::ref_ptr<osg::Vec3Array> vertices, const osg::Vec4& color)
{
    unsigned int startIndex = _vertices->size();
    for (int i = 0; i < 6; i++) {
        _vertices->push_back((*vertices)[i]);
        _normals->push_back({(float)part, 0, 0});
        _texcoords->push_back({0, 0});
        _decoIndices->push_back(startIndex + i);
        _colors->push_back(color);
    }
}

void RichTextDrawable::addBackground(float left, float bottom, float right, float top, const osg::Vec4& bgcolor)
{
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

void RichTextDrawable::beginGlyphString(osgText::GlyphTexture* texture, const osg::Vec4& color)
{
    _curGlyphString = std::make_shared<GlyphString>(texture, color);
}

void RichTextDrawable::endGlyphString()
{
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
    dirtyBound();
    addPrimitiveSet(_curGlyphString->bgindices);
    addPrimitiveSet(_curGlyphString->indices);
    _curGlyphString = nullptr;
}

void RichTextDrawable::clear()
{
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
    dirtyBound();
}

void RichTextDrawable::setSelection(int startGlyph, int endGlyph)
{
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

void RichTextDrawable::setSelectionColor(const osg::Vec4& color)
{
    _uSelectionColor->set(color);
}

void RichTextDrawable::clearSelection()
{
    for (int startIndex : _glyphStartVertexIndices) {
        for (int v = 0; v < 8; v++) {
            (*_normals)[startIndex + v].y() = 0;
        }
    }
}

void RichTextDrawable::drawImplementation(osg::RenderInfo& ri) const
{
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
    for (auto g : _glyphStrings) {
        state.applyTextureAttribute(0, g->texture);
        g->bgindices->draw(state, false);
        g->indices->draw(state, false);
    }
    _decoIndices->draw(state, false);
}

const std::string RichText::TYPE_NAME = "richtext";
class RichText::RichTextPrivate {
    public:
        std::shared_ptr<pango::Renderer> _renderer;
        PangoContext* _context;
        PangoLayout* _layout;
        PangoRectangle* _rect = nullptr;

        ~RichTextPrivate() {
            g_object_unref(_layout);
            g_object_unref(_context);
            delete _rect;
        }
};

RichText::RichText(
    const CanvasWeakPtr& canvas,
    const SGPropertyNode_ptr& node,
    const Style& parent_style,
    ElementWeakPtr parent) : Element(canvas, node, parent_style, parent)
{
    staticInit();
    _d = std::make_unique<RichTextPrivate>();
    _textDrawable = new RichTextDrawable(this);
    setDrawable(_textDrawable);

    _d->_context = pango_context_new();
    pango::FontMap* fmap = pango::FontMap::instance();
    pango_context_set_font_map(_d->_context, fmap->gobj());

    _d->_layout = pango_layout_new(_d->_context);
    _d->_renderer = std::make_shared<pango::Renderer>(this, _d->_layout);
    setFontDescription("LiberationSans Normal Normal 14px");
    setForegroundColor("#000f");
    setBackgroundColor("#0000");
    setLineColor("#000f");
    setSelectionColor("#58ff");
}

RichText::~RichText()
{
}

void RichText::updateImpl(double dt)
{
    Element::updateImpl(dt);
    if (_dirty) {
        redraw();
        _dirty = false;
    }
}

void RichText::redraw()
{
    _textDrawable->clear();
    updateOffset();
    _d->_renderer->drawLayout(_d->_layout);
    _textDrawable->setSelection(byteIndexToCharIndex(_selection.first), byteIndexToCharIndex(_selection.second));
    _d->_rect = nullptr;
}

void RichText::staticInit()
{
    if (isInit<RichText>()) {
        return;
    }
    addStyle("foreground-color", "color", &RichText::setForegroundColor);
    addStyle("background-color", "color", &RichText::setBackgroundColor);
    addStyle("line-color", "color", &RichText::setLineColor);
    addStyle("selection-color", "color", &RichText::setSelectionColor);
    addStyle("markup", "", &RichText::setMarkup);
    addStyle("text", "", &RichText::setText);
    addStyle("font", "", &RichText::setFontDescription);
    addStyle("max-width", "numeric", &RichText::setMaxWidth);
    addStyle("max-height", "numeric", &RichText::setMaxHeight);
    addStyle("alignment", "", &RichText::setAlignment);
    addStyle("padding", "numeric", &RichText::setPadding);
    addStyle("line-spacing", "numeric", &RichText::setLineSpacing);
}

void RichText::setText(const std::string& text)
{
    if (_ignoreStyleCallbacks) {
        return;
    }
    _ignoreStyleCallbacks = true;
    _node->setStringValue("text", text);
    _node->setStringValue("markup", text);
    _ignoreStyleCallbacks = false;
    pango_layout_set_attributes(_d->_layout, nullptr);
    pango_layout_set_text(_d->_layout, text.c_str(), text.size());
    _markup = text;
    _text = text;
    _dirty = true;
}

bool RichText::setColor(/*PangoRenderPart*/ int part, const std::string& colorString)
{
    osg::Vec4f color;
    if (!simgear::parseColor(colorString, color)) {
        SG_LOG(
            SG_GUI, SG_WARN,
            "Canvas::RichText::setColor(" << pango::enumToString((PangoRenderPart)part) << "): failed parsing color specification '" << colorString << "'");
        return false;
    }
    _d->_renderer->setColor((PangoRenderPart)part, color);
    _dirty = true;

    return true;
}

void RichText::setForegroundColor(const std::string& colorString)
{
    setColor(PANGO_RENDER_PART_FOREGROUND, colorString);
    setLineColor(colorString);
}

void RichText::setBackgroundColor(const std::string& colorString)
{
    setColor(PANGO_RENDER_PART_BACKGROUND, colorString);
}

void RichText::setLineColor(const std::string& colorString)
{
    setColor(PANGO_RENDER_PART_OVERLINE, colorString);
    setColor(PANGO_RENDER_PART_STRIKETHROUGH, colorString);
    setColor(PANGO_RENDER_PART_UNDERLINE, colorString);
}

void RichText::setSelectionColor(const std::string& colorString)
{
    osg::Vec4f color;
    if (!simgear::parseColor(colorString, color)) {
        SG_LOG(
            SG_GUI, SG_WARN,
            "Canvas::RichText::setSelectionColor(): failed parsing color specification '" << colorString << "'");
    }
    _textDrawable->setSelectionColor(color);
    _dirty = true;
}

void RichText::setMarkup(const std::string& markup)
{
    if (_ignoreStyleCallbacks) {
        return;
    }
    _ignoreStyleCallbacks = true;
    _node->setStringValue("text", "");
    _ignoreStyleCallbacks = false;
    pango_layout_set_attributes(_d->_layout, nullptr);
    pango_layout_set_markup(_d->_layout, markup.c_str(), markup.size());
    _text = pango_layout_get_text(_d->_layout);
    _markup = markup;
    _dirty = true;
}

void RichText::setFontDescription(const std::string& descString)
{
    PangoFontDescription* desc = pango_font_description_from_string(descString.c_str());
    if (!desc) {
        SG_LOG(
            SG_GENERAL, SG_WARN,
            "CanvasRichText::setFontDescription: failed to parse font description '" << descString << "'");
        return;
    }
    pango_context_set_font_description(_d->_context, desc);
    _dirty = true;
}

void RichText::setAlignment(const std::string& align_string)
{
    Alignment hAlign;
    PangoAlignment pangoAlign;
    Alignment vAlign;
    size_t hyphenPos = align_string.find("-");
    if (hyphenPos == std::string::npos) {
        SG_LOG(SG_GUI, SG_WARN, "canvas::RichText::setAlignment: invalid alignment string '" << align_string << "'");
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
        SG_LOG(SG_GUI, SG_WARN, "canvas::RichText::setAlignment: unknown horizontal alignment '" << hAlignStr << "'");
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
        SG_LOG(SG_GUI, SG_WARN, "canvas::RichText::setAlignment: unknown vertical alignment '" << vAlignStr << "'");
    }

    _alignment = hAlign + vAlign;

    pango_layout_set_alignment(_d->_layout, pangoAlign);
    _dirty = true;
}

void RichText::setMaxWidth(int maxWidth)
{
    pango_layout_set_width(_d->_layout, maxWidth * PANGO_SCALE);
    _dirty = true;
}

void RichText::setMaxHeight(int maxHeight)
{
    pango_layout_set_height(_d->_layout, maxHeight * PANGO_SCALE);
    _dirty = true;
}

void RichText::setLineSpacing(float spacing)
{
    pango_layout_set_line_spacing(_d->_layout, spacing);
    _dirty = true;
}

void RichText::setPadding(int padding)
{
    _padding = std::max(0, padding);
    _dirty = true;
}

int RichText::heightForWidth(int w)
{
    int oldWidth = pango_layout_get_width(_d->_layout);
    int oldHeight = pango_layout_get_height(_d->_layout);
    pango_layout_set_width(_d->_layout, w);
    pango_layout_set_height(_d->_layout, -1);
    _d->_renderer->drawLayout(_d->_layout);

    int retval = height();
    pango_layout_set_width(_d->_layout, oldWidth);
    pango_layout_set_height(_d->_layout, oldHeight);
    _d->_renderer->drawLayout(_d->_layout);
    return retval + _padding * 2;
}

int RichText::widthForHeight(int h)
{
    int oldWidth = pango_layout_get_width(_d->_layout);
    int oldHeight = pango_layout_get_height(_d->_layout);
    pango_layout_set_width(_d->_layout, -1);
    pango_layout_set_height(_d->_layout, h);
    _d->_renderer->drawLayout(_d->_layout);

    int retval = width();
    pango_layout_set_width(_d->_layout, oldWidth);
    pango_layout_set_height(_d->_layout, oldHeight);
    _d->_renderer->drawLayout(_d->_layout);
    return retval + _padding * 2;
}

int RichText::width()
{
    if (!_d->_rect) {
        _d->_rect = new PangoRectangle;
        pango_layout_get_pixel_extents(_d->_layout, nullptr, _d->_rect);
    }
    return _d->_rect->width + _padding * 2;
}
int RichText::height()
{
    if (!_d->_rect) {
        _d->_rect = new PangoRectangle;
        pango_layout_get_pixel_extents(_d->_layout, nullptr, _d->_rect);
    }
    return _d->_rect->height + _padding * 2;
}

// Number of text lines.
size_t RichText::lineCount() const
{
    return pango_layout_get_line_count(_d->_layout);
}
// Number of characters in @a line.
size_t RichText::lineLength(size_t lineIndex) const
{
    PangoLayoutLine* line = pango_layout_get_line_readonly(_d->_layout, lineIndex);
    if (line) {
        return g_utf8_strlen(_text.c_str() + line->start_index, line->length);
    }
    return -1;
}

float RichText::lineSpacing() const
{
    return pango_layout_get_line_spacing(_d->_layout);
}

std::string RichText::selectedText() const
{
    if (_selection.first < 0 or _selection.second < 0) {
        return "";
    }
    int start = std::min(_selection.first, _selection.second);
    int end = std::max(_selection.first, _selection.second);
    return _text.substr(start, end - start);
}

void RichText::setSelection(int startByteIndex, int endByteIndex)
{
    _selection = {startByteIndex, endByteIndex};
    _dirty = true;
}
void RichText::clearSelection()
{
    _selection = {-1, -1};
    _dirty = true;
}

int RichText::posToByteIndex(const osg::Vec2& pos) const
{
    int i;
    int trailing;
    const char* text = _text.c_str();
    pango_layout_xy_to_index(_d->_layout, (pos.x() - _padding) * PANGO_SCALE, (pos.y() - _padding) * PANGO_SCALE, &i, &trailing);
    while (trailing--) {
        i = g_utf8_next_char(text + i) - text;
    }
    return i;
}

const SGRectf& RichText::cursorRect() const
{
    return _cursorRect;
}

void RichText::moveCursorToPosition(const osg::Vec2& pos)
{
    _cursorByteIndex = posToByteIndex(pos);
    moveCursorToByteIndex(_cursorByteIndex);
}

void RichText::moveCursorToByteIndex(int index)
{
    index = std::clamp(index, 0, (int)_text.size());
    _cursorRect = byteIndexToCursorRect(index);
    _cursorByteIndex = index;
}

void RichText::moveCursor(int direction)
{
    if (
        (direction == -1 && _cursorByteIndex <= 0) or
        (direction == 1 && _cursorByteIndex >= (int)_text.size())) {
        return;
    }

    int newIndex = _cursorByteIndex;
    int newTrailing;
    const char* text = _text.c_str();
    while (direction != 0) {
        if (direction > 0) {
            pango_layout_move_cursor_visually(_d->_layout, true, newIndex, 0, 1, &newIndex, &newTrailing);
            direction--;
        } else {
            pango_layout_move_cursor_visually(_d->_layout, true, newIndex, 0, -1, &newIndex, &newTrailing);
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

void RichText::insertAtCursor(const std::string& s)
{
    _text.insert(_cursorByteIndex, s);
    setText(_text);
    moveCursorToByteIndex(_cursorByteIndex + s.size());
}

void RichText::removeAtCursor(int beforeOrAfter)
{
    int before, after, t;
    if (beforeOrAfter > 0) {
        before = _cursorByteIndex;
        pango_layout_move_cursor_visually(_d->_layout, true, before, 0, 1, &after, &t);
    } else {
        after = _cursorByteIndex;
        pango_layout_move_cursor_visually(_d->_layout, true, after, 0, -1, &before, &t);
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

void RichText::removeSelection()
{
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
SGRectf RichText::posToCursorRect(const osg::Vec2& pos) const
{
    int i = posToByteIndex(pos);
    return byteIndexToCursorRect(i);
}

SGRectf RichText::byteIndexToCursorRect(int i) const
{
    PangoRectangle rect;
    pango_layout_get_caret_pos(_d->_layout, i, &rect, nullptr);

    SGRectf box;
    box.setX((float)rect.x / PANGO_SCALE + _padding);
    box.setY((float)rect.y / PANGO_SCALE + _padding);
    box.setWidth((float)rect.width / PANGO_SCALE);
    box.setHeight((float)rect.height / PANGO_SCALE);

    return box;
}

void RichText::updateOffset()
{
    if (pango_layout_get_line_count(_d->_layout) == 0) {
        _offset.x() = 0;
        _offset.y() = 0;
        return;
    }

    // force creation of _d->_rect
    width();

    int lineHeight;
    pango_layout_line_get_height(pango_layout_get_line_readonly(_d->_layout, 0), &lineHeight);
    lineHeight /= PANGO_SCALE;

    if (_alignment & Alignment::Left) {
        _offset.x() = -_d->_rect->x + _padding;
    } else if (_alignment & Alignment::HCenter) {
        _offset.x() = -_d->_rect->x - _d->_rect->width * 0.5;
    } else if (_alignment & Alignment::Right) {
        _offset.x() = -_d->_rect->x - _d->_rect->width - _padding;
    }

    if (_alignment & Alignment::Top) {
        _offset.y() = -_d->_rect->y + _padding;
    } else if (_alignment & Alignment::VCenter) {
        _offset.y() = _d->_rect->y - lineHeight * 0.5;
    } else if (_alignment & Alignment::Baseline) {
        _offset.y() = _d->_rect->y - pango_layout_get_baseline(_d->_layout) / (float)PANGO_SCALE;
    } else if (_alignment & Alignment::Bottom) {
        _offset.y() = _d->_rect->y - lineHeight - _padding;
    }
}

int RichText::byteIndexToCharIndex(const int byteIndex) const
{
    if (byteIndex < 0) {
        return -1;
    }
    return g_utf8_pointer_to_offset(_text.c_str(), _text.c_str() + byteIndex);
}

osg::StateSet* RichText::getOrCreateStateSet()
{
    if (!_scene_group.valid()) {
        return nullptr;
    }
    // Only check for StateSet on Transform, as the text stateset is shared
    // between all text instances using the same font (texture).
    return _scene_group->getOrCreateStateSet();
}
} // namespace canvas
} // namespace simgear
