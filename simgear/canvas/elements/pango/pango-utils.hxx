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

#include <pango/pango.h>

#define PANGO_N_RENDER_PARTS 5

namespace simgear::canvas::pango {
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
} // namespace simgear::canvas::pango

#endif
