// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Various utility functions for interfacing with Pango
 */

#include "pango-utils.hxx"
#include <pango/pango-font.h>

namespace Pango {
	std::string enumToString(PangoRenderPart part) {
		auto it = EnumMapRendererPart.find(part);
		if (it != EnumMapRendererPart.end()) {
			return it->second;
		} else {
			return "";
		}
	}
	std::string enumToString(PangoWeight weight) {
		auto it = EnumMapWeight.find(weight);
		if (it != EnumMapWeight.end()) {
			return it->second;
		} else {
			return "";
		}
	}
	std::string enumToString(PangoStyle style) {
		auto it = EnumMapStyle.find(style);
		if (it != EnumMapStyle.end()) {
			return it->second;
		} else {
			return "";
		}
	}

	Point to_device(const PangoMatrix* matrix, double x, double y) {
		Point result;
		if (matrix) {
			result.x = (x * matrix->xx + y * matrix->xy) / PANGO_SCALE + matrix->x0;
			result.y = (x * matrix->yx + y * matrix->yy) / PANGO_SCALE + matrix->y0;
		} else {
			result.x = x / PANGO_SCALE;
			result.y = y / PANGO_SCALE;
		}
		return result;
	}

	unsigned int getFontSize(const PangoFontDescription* desc) {
		if (pango_font_description_get_size_is_absolute(desc)) {
			return pango_font_description_get_size(desc) / PANGO_SCALE;
		} else {
			return pango_font_description_get_size(desc);
		}
	}
}
