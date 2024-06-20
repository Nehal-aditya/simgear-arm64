#include "pango-utils.hxx"

namespace Pango {
	std::string enumToString(PangoRenderPart part) {
		auto it = EnumMapRendererPart.find(part);
		if (it != EnumMapRendererPart.end()) {
			return it->second;
		} else {
			return "";
		}
	}

	Point* to_device(const PangoMatrix* matrix, double x, double y) {
		Point* result = new Point;
		if (matrix) {
			result->x = (x * matrix->xx + y * matrix->xy) / PANGO_SCALE + matrix->x0;
			result->y = (x * matrix->yx + y * matrix->yy) / PANGO_SCALE + matrix->y0;
		} else {
			result->x = x / PANGO_SCALE;
			result->y = y / PANGO_SCALE;
		}
		return result;
	}
}

