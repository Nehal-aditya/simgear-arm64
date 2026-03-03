# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

set(HEADERS
        Font.hxx
        FontMap.hxx
        Renderer.hxx
        pango-utils.hxx
)

set(SOURCES
        Font.cxx
        FontMap.cxx
        Renderer.cxx
        pango-utils.cxx
)

simgear_scene_component(canvas-elements-pango canvas/elements/pango "${SOURCES}" "${HEADERS}")
