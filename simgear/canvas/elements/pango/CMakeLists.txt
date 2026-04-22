# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2026 Frédéric Türpe <thefgfseagle@gmail.com>

set(HEADERS)

if (TARGET SimGearScene)
        target_sources(SimGearScene PRIVATE
                Font.cxx
                FontMap.cxx
                Renderer.cxx
                pango-utils.cxx
                ${HEADERS}
        )
        install(FILES ${HEADERS} DESTINATION include/simgear/canvas/elements/pango)
endif()
