///@file
/// Subclass of Pango::Font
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
#include <pango/pango-coverage.h>
#include <pango/pango-font.h>
#include <pango/pango-engine.h>
#include <harfbuzz/hb.h>
#include <harfbuzz/hb-ot.h>

#include <simgear/debug/logstream.hxx>
#include <simgear/canvas/Canvas.hxx>
#include <simgear/canvas/CanvasSystemAdapter.hxx>
#include <simgear/misc/ResourceManager.hxx>
#include "PangoFontMapOSG.hxx"
#include "simgear/canvas/elements/pango-utils.hxx"
#include "PangoFontOSG.hxx"

PangoFontMetrics* pango_font_metrics_new() {
	PangoFontMetrics* metrics = g_slice_new0(PangoFontMetrics);
	metrics->ref_count = 1;

	return metrics;
}

G_DEFINE_TYPE(FontOSG, font_osg, PANGO_TYPE_FONT);
#define TYPE_FONT_OSG (font_osg_get_type())
#define FONT_OSG(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), TYPE_FONT_OSG, FontOSG))
#define IS_FONT_OSG(object) (G_TYPE_CHECK_INSTANCE_TYPE((object), TYPE_FONT_OSG))
#define FONT_OSG_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST ((klass), TYPE_FONT_OSG, FontOSGClass))
#define IS_FONT_OSG_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((klass), TYPE_FONT_OSG))
#define FONT_OSG_GET_CLASS(obj) (G_TYPE_INSTANCE_GET_CLASS ((obj), TYPE_FONT_OSG, FontOSGClass))

void font_osg_init(FontOSG* font) {
}

void font_osg_finalize(GObject* object) {
	FontOSG *font = FONT_OSG(object);
	pango_font_description_free(font->desc);
	PANGO_FONT_CLASS(font_osg_parent_class)->parent_class.finalize(object);
}

void font_osg_class_init(FontOSGClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = font_osg_finalize;
	PangoFontClass *font_class = PANGO_FONT_CLASS (klass);
	font_class->get_metrics = &PangoFontOSG::c_get_metrics;
	font_class->get_glyph_extents = &PangoFontOSG::c_get_glyph_extents;
	font_class->get_font_map = &PangoFontOSG::c_get_font_map;
	font_class->get_features = &PangoFontOSG::c_get_features;
	font_class->get_coverage = &PangoFontOSG::c_get_coverage;
	font_class->describe_absolute = &PangoFontOSG::c_describe_absolute;
	font_class->describe = &PangoFontOSG::c_describe_absolute;
	font_class->create_hb_font = &PangoFontOSG::c_create_hb_font;
}

std::map<std::string, PangoFontOSG*> PangoFontOSG::_fontMap;

PangoFontOSG* PangoFontOSG::getFont(PangoFont* font) {
	FontOSG* fontOsg = FONT_OSG(font);
	std::string desc = std::string(pango_font_description_to_string(fontOsg->desc));
	return getFont(desc);
}

PangoFontOSG* PangoFontOSG::getFont(const std::string& desc) {
	if (_fontMap.find(desc) != _fontMap.end()) {
		return _fontMap[desc];
	} else {
		return nullptr;
	}
}

PangoFontOSG::PangoFontOSG(PangoFontMapOSG* fontmap, const PangoFontDescription *desc) {
	_coverage = pango_coverage_new();
	_pangoFont = nullptr;
	_pangoFontDesc = pango_font_description_copy(desc);
	_descStr = std::string(pango_font_description_to_string(desc));
	_fontMap[_descStr] = this;
	_size = Pango::getFontSize(desc);

	_path = fontmap->path_for_description(desc);
	if (_path.empty()) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: unknown font '" << _descStr << "'");
		return;
	}

	SGPath absPath = simgear::ResourceManager::instance()->findPath("Fonts/" + _path);
	if (absPath.isNull()) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: failed to find font file 'Fonts/" << _path << "' !");
		_absPath = simgear::ResourceManager::instance()->findPath("Fonts/LiberationFonts/LiberationSans-Regular.ttf").utf8Str();
	} else {
		_absPath = absPath.utf8Str();
	}

	_osgFont = simgear::canvas::Canvas::getSystemAdapter()->getFont(_path);
	if (!_osgFont) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: OSG failed to load font from " << _path);
	} else {
		_osgFont->setTextureSizeHint(2048, 2048);
	}

	hb_blob_t* blob = hb_blob_create_from_file(_absPath.c_str());
	if (blob == hb_blob_get_empty()) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: hb_blob_create_from_file() failed to load font file '" << _absPath << "' !");
	}
	hb_face_t* face = hb_face_create(blob, 0);
	hb_blob_destroy(blob);
	_hbFont = hb_font_create(face);
	hb_face_destroy(face);
	hb_font_set_scale(_hbFont, _size * PANGO_SCALE, _size * PANGO_SCALE);
	hb_font_set_ptem(_hbFont, _size);

	for (int i = 0; i < 0xFFFF; i++) {
		hb_codepoint_t glyph;
		if (hb_font_get_nominal_glyph(_hbFont, i, &glyph)) {
			_glyphUnicodeMap[glyph] = i;
			pango_coverage_set(_coverage, i, PANGO_COVERAGE_EXACT);
		} else {
			pango_coverage_set(_coverage, i, PANGO_COVERAGE_NONE);
		}
	}
}

PangoFontOSG::~PangoFontOSG() {
	g_object_unref(_pangoFont);
	_fontMap.erase(_descStr);
	hb_font_destroy(_hbFont);
}

PangoFontMap* PangoFontOSG::get_font_map() {
	return PANGO_FONT_MAP(PangoFontMapOSG::instance()->gobj());
}

PangoFontDescription* PangoFontOSG::describe_absolute() {
	return pango_font_description_copy(_pangoFontDesc);
}

PangoCoverage* PangoFontOSG::get_coverage(PangoLanguage* language) {
	return pango_coverage_copy(_coverage);
}

PangoFontMetrics* PangoFontOSG::get_metrics(PangoLanguage* language) {
	if (!valid()) {
		return nullptr;
	}

	PangoFontMetrics* metrics = pango_font_metrics_new();

	hb_font_extents_t extents;
	hb_font_get_extents_for_direction(_hbFont, HB_DIRECTION_LTR, &extents);

	metrics->descent = -extents.descender;
	metrics->ascent = extents.ascender;
	metrics->height = extents.ascender - extents.descender + extents.line_gap;

	hb_position_t position;

	if (hb_ot_metrics_get_position(_hbFont, HB_OT_METRICS_TAG_UNDERLINE_SIZE, &position) && position != 0) {
		metrics->underline_thickness = position;
	} else {
		metrics->underline_thickness = PANGO_SCALE;
	}
	if (hb_ot_metrics_get_position(_hbFont, HB_OT_METRICS_TAG_UNDERLINE_OFFSET, &position) && position != 0) {
		metrics->underline_position = position;
	} else {
		metrics->underline_position = -metrics->descent - PANGO_SCALE;
	}
	if (hb_ot_metrics_get_position(_hbFont, HB_OT_METRICS_TAG_STRIKEOUT_SIZE, &position) && position != 0) {
		metrics->strikethrough_thickness = position;
	} else {
		metrics->strikethrough_thickness = PANGO_SCALE;
	}
	if (hb_ot_metrics_get_position(_hbFont, HB_OT_METRICS_TAG_STRIKEOUT_OFFSET, &position) && position != 0) {
		metrics->strikethrough_position = position;
	} else {
		metrics->strikethrough_position = metrics->ascent / 2;
	}
	return metrics;
}

void PangoFontOSG::get_glyph_extents(PangoGlyph pangoGlyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect) {
	if (!valid()) {
		return;
	}

	if (pangoGlyph == PANGO_GLYPH_EMPTY) {
		if (ink_rect) {
			ink_rect->x = 0;
			ink_rect->width = 0;
			ink_rect->y = 0;
			ink_rect->height = 0;
		}
		if (logical_rect) {
			logical_rect->x = 0;
			logical_rect->width = 0;
			logical_rect->y = 0;
			logical_rect->height = 0;
		}
	} else {
		hb_glyph_extents_t extents;
		hb_font_extents_t font_extents;

		if (!hb_font_get_glyph_extents(_hbFont, pangoGlyph, &extents)) {
			SG_LOG(
				SG_GENERAL, SG_DEBUG,
				"PangoFontOSG::get_glyph_extents: hb_font_get_glyph_extents() failed for char " << utfCodeForGlyph(pangoGlyph)
			);
			return;
		}
		hb_font_get_extents_for_direction(_hbFont, HB_DIRECTION_LTR, &font_extents);

		osgText::Glyph* glyph = _osgFont->getGlyph({_size, _size}, utfCodeForGlyph(pangoGlyph));

		if (glyph) {
			if (ink_rect) {
				// We need to use OSG's glyph width here because the sizes we get from HarfBuzz are a little bit smaller than
				// the actual size of the OSG glyph, which leads to characters like i and l being almost invisble with small fonts.

				// HB version:
				/*
				ink_rect->x = extents.x_bearing;
				ink_rect->width = extents.width;
				*/
				ink_rect->x = glyph->getHorizontalBearing().x() * _size * PANGO_SCALE;
				ink_rect->width = glyph->getWidth() * _size * PANGO_SCALE;
				ink_rect->y = -extents.y_bearing;
				ink_rect->height = -extents.height;
			}

			if (logical_rect) {
				// We need to use OSG's glyph width here because the sizes we get from HarfBuzz are a little bit smaller than
				// the actual size of the OSG glyph, which leads to characters like i and l being almost invisble with small fonts.

				// HB version:
				/* hb_position_t x, y;
				hb_font_get_glyph_advance_for_direction(_hbFont, pangoGlyph, HB_DIRECTION_LTR, &x, &y);
				logical_rect->x = 0;
				logical_rect->width = x;
				*/
				logical_rect->x = 0;
				logical_rect->width = glyph->getWidth() * _size * PANGO_SCALE;
				logical_rect->y = -font_extents.ascender;
				logical_rect->height = font_extents.ascender - font_extents.descender;
			}
		}
	}
}

void PangoFontOSG::get_features(hb_feature_t* features, guint len, guint* num_features) {
	if (!valid()) {
		*num_features = 0;
		return;
	}
	// TODO: find a way to extract font features through HarfBuzz
	*num_features = 0;
}

hb_font_t* PangoFontOSG::create_hb_font() {
	if (!valid()) {
		return nullptr;
	}
	//hb_font_reference(_hbFont);
	return hb_font_create_sub_font(_hbFont);
}

unsigned short PangoFontOSG::utfCodeForGlyph(PangoGlyph glyph) {
	auto it =_glyphUnicodeMap.find(glyph);
	if (it !=_glyphUnicodeMap.end()) {
		return it->second;
	} else {
		return 0;
	}
}

PangoFont* PangoFontOSG::gobj() {
	if (_pangoFont) {
		g_object_unref(_pangoFont);
	}
	_pangoFont = FONT_OSG(g_object_new(TYPE_FONT_OSG, NULL));
	_pangoFont->desc = pango_font_description_copy(_pangoFontDesc);
	g_object_ref(_pangoFont);
	return PANGO_FONT(_pangoFont);
}

