// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Subclass of PangoFont
 */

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
#include "pango-utils.hxx"
#include "PangoFontOSG.hxx"

namespace scpango = simgear::canvas::pango;

PangoFontMetrics* pango_font_metrics_new() {
	PangoFontMetrics* metrics = g_slice_new0(PangoFontMetrics);
	metrics->ref_count = 1;

	return metrics;
}

struct _PangoFontOSG {
	PangoFont parent_instance;
	PangoFontDescription* desc;
};
//! Another internal-use-only struct for interfacing with Pango. Ignore this.
struct _PangoFontOSGClass {
	PangoFontClass parent_class;
};


G_DEFINE_TYPE(_PangoFontOSG, pango_font_osg, PANGO_TYPE_FONT);
#define PANGO_TYPE_FONT_OSG (pango_font_osg_get_type())
#define PANGO_FONT_OSG(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), PANGO_TYPE_FONT_OSG, _PangoFontOSG))

static void pango_font_osg_init(_PangoFontOSG* font) {
}

static void pango_font_osg_finalize(GObject* object) {
	_PangoFontOSG *font = PANGO_FONT_OSG(object);
	pango_font_description_free(font->desc);
	PANGO_FONT_CLASS(pango_font_osg_parent_class)->parent_class.finalize(object);
}

static PangoFontMetrics* pango_font_osg_get_metrics(PangoFont* font, PangoLanguage* language) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return nullptr;
	}
	return instance->getMetrics(language);
}
static void pango_font_osg_get_glyph_extents(PangoFont* font, PangoGlyph glyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return;
	}
	instance->getGlyphExtents(glyph, ink_rect, logical_rect);
}
static PangoFontMap* pango_font_osg_get_font_map(PangoFont* font) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return nullptr;
	}
	return instance->getFontMap();
}
static void pango_font_osg_get_features(PangoFont* font, hb_feature_t* features, guint len, guint* num_features) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return;
	}
	instance->getFeatures(features, len, num_features);
}
static PangoCoverage* pango_font_osg_get_coverage(PangoFont* font, PangoLanguage* language) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return nullptr;
	}
	return instance->getCoverage(language);
}
static PangoFontDescription* pango_font_osg_describe_absolute(PangoFont* font) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return nullptr;
	}
	return instance->describeAbsolute();
}
static hb_font_t* pango_font_osg_create_hb_font(PangoFont* font) {
	scpango::PangoFontOSG* instance = scpango::PangoFontOSG::getFont(font);
	if (!instance) {
		return nullptr;
	}
	return instance->createHbFont();
}


void pango_font_osg_class_init(_PangoFontOSGClass* klass) {
	GObjectClass* object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = pango_font_osg_finalize;
	PangoFontClass *font_class = PANGO_FONT_CLASS (klass);
	font_class->get_metrics = &pango_font_osg_get_metrics;
	font_class->get_glyph_extents = &pango_font_osg_get_glyph_extents;
	font_class->get_font_map = &pango_font_osg_get_font_map;
	font_class->get_features = &pango_font_osg_get_features;
	font_class->get_coverage = &pango_font_osg_get_coverage;
	font_class->describe_absolute = &pango_font_osg_describe_absolute;
	font_class->describe = &pango_font_osg_describe_absolute;
	font_class->create_hb_font = &pango_font_osg_create_hb_font;
}

namespace simgear::canvas::pango {
	std::map<std::string, PangoFontOSG*> PangoFontOSG::_fontMap;

	PangoFontOSG* PangoFontOSG::getFont(PangoFont* font) {
		_PangoFontOSG* fontOsg = PANGO_FONT_OSG(font);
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
		_pangoFontDesc = pango_font_description_copy(desc);
		_descStr = std::string(pango_font_description_to_string(desc));
		_fontMap[_descStr] = this;
		_size = pango::getFontSize(desc);

		_path = fontmap->pathForDescription(desc);
		if (_path.isNull()) {
			SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: unknown font '" << _descStr << "'");
			_path = simgear::ResourceManager::instance()->findPath("Fonts/LiberationFonts/LiberationSans-Regular.ttf");
			return;
		}

		_osgFont = osgText::readFontFile(_path.utf8Str());;
		if (!_osgFont) {
			SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: OSG failed to load font from " << _path);
		} else {
			_osgFont->setTextureSizeHint(2048, 2048);
		}

		hb_blob_t* blob = hb_blob_create_from_file(_path.c_str());
		if (blob == hb_blob_get_empty()) {
			SG_LOG(SG_GUI, SG_ALERT, "PangoFontOSG: hb_blob_create_from_file() failed to load font file '" << _path << "' !");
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

	PangoFontMap* PangoFontOSG::getFontMap() {
		return PangoFontMapOSG::instance()->gobj();
	}

	PangoFontDescription* PangoFontOSG::describeAbsolute() {
		return pango_font_description_copy(_pangoFontDesc);
	}

	PangoCoverage* PangoFontOSG::getCoverage(PangoLanguage* language) {
		return pango_coverage_copy(_coverage);
	}

	PangoFontMetrics* PangoFontOSG::getMetrics(PangoLanguage* language) {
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

	void PangoFontOSG::getGlyphExtents(PangoGlyph pangoGlyph, PangoRectangle* ink_rect, PangoRectangle* logical_rect) {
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
					// the actual size of the OSG glyph, which leads to characters like i and l being almost invisible with small fonts.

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
					// the actual size of the OSG glyph, which leads to characters like i and l being almost invisible with small fonts.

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

	void PangoFontOSG::getFeatures(hb_feature_t* features, guint len, guint* num_features) {
		if (!valid()) {
			*num_features = 0;
			return;
		}
		// TODO: find a way to extract font features through HarfBuzz
		*num_features = 0;
	}

	hb_font_t* PangoFontOSG::createHbFont() {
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
		_PangoFontOSG* pangoFont = PANGO_FONT_OSG(g_object_new(PANGO_TYPE_FONT_OSG, NULL));
		pangoFont->desc = pango_font_description_copy(_pangoFontDesc);
		_pangoFont = PANGO_FONT(pangoFont);
		g_object_ref(_pangoFont);
		return _pangoFont;
	}
}
