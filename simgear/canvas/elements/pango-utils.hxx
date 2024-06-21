#ifndef SIMGEAR_CANVAS_PANGO_UTILS_HXX
#define SIMGEAR_CANVAS_PANGO_UTILS_HXX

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
	std::string enumToString(PangoRenderPart part);
	
	typedef struct Point {
		double x, y;
	} Point;

	Point* to_device(const PangoMatrix* matrix, double x, double y);

}

typedef struct _LineState LineState;
struct _PangoRendererPrivate {
	PangoColor color[PANGO_N_RENDER_PARTS];
	gboolean color_set[PANGO_N_RENDER_PARTS];
	guint16 alpha[PANGO_N_RENDER_PARTS];

	PangoLayoutLine *line;
	LineState *line_state;
	PangoOverline overline;
};

#endif
