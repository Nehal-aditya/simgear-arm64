# SPDX-License-Identifier: GPL-2.0-or-later
# SPDX-FileCopyrightText: 2012 Thomas Geymayer <tomgey@gmail.com>

include (SimGearComponent)

set(HEADERS
  CanvasElement.hxx
  CanvasGroup.hxx
  CanvasImage.hxx
  CanvasMap.hxx
  CanvasPath.hxx
  CanvasRichText.hxx
  CanvasText.hxx
)

set(SOURCES
  CanvasElement.cxx
  CanvasGroup.cxx
  CanvasImage.cxx
  CanvasMap.cxx
  CanvasPath.cxx
  CanvasRichText.cxx
  CanvasText.cxx
)
add_subdirectory(pango)

simgear_scene_component(canvas-elements canvas/elements "${SOURCES}" "${HEADERS}")

add_boost_test(canvas_element
  SOURCES canvas_element_test.cpp
  LIBRARIES SimGearScene
)
