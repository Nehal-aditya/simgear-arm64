// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

/**
 * @file
 * @brief Various utility functions for interfacing with Pango
 */

#include <map>

#include "pango-utils.hxx"
#include <pango/pango-font.h>

namespace simgear::canvas::pango {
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

std::string enumToString(PangoRenderPart part)
{
    auto it = EnumMapRendererPart.find(part);
    if (it != EnumMapRendererPart.end()) {
        return it->second;
    } else {
        return "";
    }
}
std::string enumToString(PangoWeight weight)
{
    auto it = EnumMapWeight.find(weight);
    if (it != EnumMapWeight.end()) {
        return it->second;
    } else {
        return "";
    }
}
std::string enumToString(PangoStyle style)
{
    auto it = EnumMapStyle.find(style);
    if (it != EnumMapStyle.end()) {
        return it->second;
    } else {
        return "";
    }
}

Point to_device(const PangoMatrix* matrix, double x, double y)
{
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

unsigned int getFontSize(const PangoFontDescription* desc)
{
    if (pango_font_description_get_size_is_absolute(desc)) {
        return pango_font_description_get_size(desc) / PANGO_SCALE;
    } else {
        return pango_font_description_get_size(desc);
    }
}
} // namespace simgear::canvas::pango
