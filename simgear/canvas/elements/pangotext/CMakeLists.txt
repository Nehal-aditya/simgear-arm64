# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2012 Frédéric Türpe <thefgfseagle@gmail.com>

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
