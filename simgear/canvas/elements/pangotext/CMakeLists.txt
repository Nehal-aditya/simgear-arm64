set(HEADERS
        ${HEADERS}
        pangotext/PangoFontOSG.hxx
        pangotext/PangoFontMapOSG.hxx
        pangotext/PangoRendererCanvas.hxx
        pangotext/pango-utils.hxx
        PARENT_SCOPE
)

set(SOURCES
	${SOURCES}
        pangotext/PangoFontOSG.cxx
        pangotext/PangoFontMapOSG.cxx
        pangotext/PangoRendererCanvas.cxx
        pangotext/pango-utils.cxx
	PARENT_SCOPE
)
