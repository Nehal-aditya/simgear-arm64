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
	if (_fontMap.count(desc)) {
		return _fontMap[desc];
	} else {
		return nullptr;
	}
}

int num_glyph_alternates(osgText::Font* font, int code, osgText::FontResolution res) {
	int c = 0;
	if (code == '-') {
		if (font->getGlyph(res, 0x2010)) {
			c++;
		}
	} else if (code == 0x2010) {
		if (font ->getGlyph(res, '-')) {
			c++;
		}
	}
	return c;
}

PangoFontOSG::PangoFontOSG(PangoFontMapOSG* fontmap, const PangoFontDescription *desc) {
	_pangoFont = nullptr;
	_pangoFontDesc = pango_font_description_copy(desc);
	_descStr = std::string(pango_font_description_to_string(desc));
	_fontMap[_descStr] = this;
	_size = Pango::getFontSize(desc);
	_res = osgText::FontResolution(_size, _size);
	
	SG_LOG(SG_GENERAL, SG_ALERT, "PangoFontOSG: family=" << pango_font_description_get_family(desc) << " size=" << _size);

	_path = fontmap->path_for_description(desc);
	SGPath absPath = simgear::ResourceManager::instance()->findPath("Fonts/" + _path);
	if (absPath.isNull()) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: failed to find font file 'Fonts/" << _path << "' !");
		_absPath = "/media/admin/Toshiba-1TB/flightgear/fgdata-git/Fonts/LiberationFonts/LiberationSans-Regular.ttf";
	} else {
		_absPath = absPath.utf8Str();
	}

	_osgFont = simgear::canvas::Canvas::getSystemAdapter()->getFont(_path);
	if (!_osgFont) {
		SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: Failed to load font from " << _path);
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
	PangoCoverage* coverage = pango_coverage_new();
	if (!_osgFont) {
		return coverage;
	}
	for (int i = 0; i < 256 ; i++) {
		osgText::Glyph* glyph = _osgFont->getGlyph(_res, i + 29);
		if (glyph) {
			pango_coverage_set(coverage, i, PANGO_COVERAGE_EXACT);
		} else {
			int glyphAlternates = num_glyph_alternates(_osgFont, i, _res);
			if (glyphAlternates > 0) {
				pango_coverage_set(coverage, i, PANGO_COVERAGE_APPROXIMATE);
			} else {
				pango_coverage_set(coverage, i, PANGO_COVERAGE_NONE);
			}
		}
	}
	return coverage;
}

PangoFontMetrics* PangoFontOSG::get_metrics(PangoLanguage* language) {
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
			SG_LOG(SG_GENERAL, SG_ALERT, "PangoFontOSG::get_glyph_extents: hb_font_get_glyph_extents() failed for char " << (char)pangoGlyph);
		}
		hb_font_get_extents_for_direction(_hbFont, HB_DIRECTION_LTR, &font_extents);

		if (ink_rect) {
			ink_rect->x = extents.x_bearing;
			ink_rect->width = extents.width;
			ink_rect->y = -extents.y_bearing;
			ink_rect->height = -extents.height;
		}

		if (logical_rect) {
			hb_position_t x, y;
			hb_font_get_glyph_advance_for_direction(_hbFont, pangoGlyph, HB_DIRECTION_LTR, &x, &y);
			logical_rect->x = 0;
			logical_rect->width = x;
			logical_rect->y = -font_extents.ascender;
			logical_rect->height = font_extents.ascender - font_extents.descender;
		}
	}
}

void PangoFontOSG::get_features(hb_feature_t* features, guint len, guint* num_features) {
	*num_features = 0;
}

hb_font_t* PangoFontOSG::create_hb_font() {
	hb_font_reference(_hbFont);
	return _hbFont;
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

