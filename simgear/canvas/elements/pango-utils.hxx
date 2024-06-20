#ifndef SIMGEAR_CANVAS_PANGO_UTILS_HXX
#define SIMGEAR_CANVAS_PANGO_UTILS_HXX

#include <string>
#include <map>

#include <pango/pango.h>

namespace Pango {
	static const std::map<PangoRenderPart, std::string> EnumMapRendererPart = {
		{PANGO_RENDER_PART_FOREGROUND, "foreground"},
		{PANGO_RENDER_PART_BACKGROUND, "background"},
		{PANGO_RENDER_PART_UNDERLINE, "underline"},
		{PANGO_RENDER_PART_STRIKETHROUGH, "strikethrough"},
		{PANGO_RENDER_PART_OVERLINE, "overline"},
	};
	std::string enumToString(PangoRenderPart part);
	
	typedef struct Point {
		double x, y;
	} Point;

	Point* to_device(const PangoMatrix* matrix, double x, double y);
}

#endif
