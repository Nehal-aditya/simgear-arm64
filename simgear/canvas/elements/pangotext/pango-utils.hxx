// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Various utility functions for interfacing with Pango
 */

 #ifndef SIMGEAR_CANVAS_PANGO_UTILS_HXX
#define SIMGEAR_CANVAS_PANGO_UTILS_HXX

#include <pango/pango-font.h>
#include <string>
#include <map>

#include <pango/pango.h>

#define PANGO_N_RENDER_PARTS 5


namespace Pango {
	static const std::map<PangoRenderPart, std::string> EnumMapRendererPart = {
		{PANGO_RENDER_PART_FOREGROUND, "foreground"},
		{PANGO_RENDER_PART_BACKGROUND, "background"},
		{PANGO_RENDER_PART_UNDERLINE, "underline"},
		{PANGO_RENDER_PART_STRIKETHROUGH, "strikethrough"},
		{PANGO_RENDER_PART_OVERLINE, "overline"},
	};
	static const std::map<PangoWeight, std::string> EnumMapWeight = {
		{PANGO_WEIGHT_THIN, "Thin"},
		{PANGO_WEIGHT_LIGHT, "Light"},
		{PANGO_WEIGHT_NORMAL, "Normal"},
		{PANGO_WEIGHT_MEDIUM, "Medium"},
		{PANGO_WEIGHT_BOLD, "Bold"},
	};
	static const std::map<PangoStyle, std::string> EnumMapStyle = {
		{PANGO_STYLE_NORMAL, "Normal"},
		{PANGO_STYLE_ITALIC, "Italic"},
	};
	std::string enumToString(PangoRenderPart part);
	std::string enumToString(PangoWeight weight);
	std::string enumToString(PangoStyle style);

	typedef struct Point {
		double x, y;
	} Point;

	Point to_device(const PangoMatrix* matrix, double x, double y);

	// pango_font_description_get_size can return the font size in points or pixels.
	// This function is a wrapper that converts points to pixels if necessary
	// and therefore always returns the font size in pixels.
	unsigned int getFontSize(const PangoFontDescription* desc);

}

// this might break if the Pango implementation changes (e.g. if they add a render part)
// For some reason, this is needed in a custom renderer, but is private in the pango library
// BEGIN copy from pangorendererprivate.h
typedef struct _LineState LineState;
struct _PangoRendererPrivate {
	PangoColor color[PANGO_N_RENDER_PARTS];
	gboolean color_set[PANGO_N_RENDER_PARTS];
	guint16 alpha[PANGO_N_RENDER_PARTS];

	PangoLayoutLine *line;
	LineState *line_state;
	PangoOverline overline;
};
// END copy

#endif
