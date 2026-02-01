set(HEADERS
        PangoFontOSG.hxx
        PangoFontMapOSG.hxx
        PangoRendererCanvas.hxx
        pango-utils.hxx
)

set(SOURCES
        PangoFontOSG.cxx
        PangoFontMapOSG.cxx
        PangoRendererCanvas.cxx
        pango-utils.cxx
)

simgear_scene_component(canvas-elements-pangotext canvas/elements/pangotext "${SOURCES}" "${HEADERS}")
