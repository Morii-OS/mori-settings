// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <array>

#include "ui/geometry.h"

namespace settings::tint {

using cutefish::ui::Color;

// The colour a sidebar pane's tile is drawn in, one hue per family.
//
// Each pane having its own tint is the point - it is how the list is read by shape alone - but
// the set had drifted into sixteen literals, six of them blues a screen cannot tell apart and
// the same grey written two ways. This is the whole set: a new pane chooses one of these hues
// rather than inventing a number, and a layout test holds every entry in the page list to it.
//
// These are artwork tints for the pane tiles, not the colour of a view: what the interface
// itself is coloured with comes from the theme's roles, and the user's accent is Highlight.
inline constexpr Color blue = Color::rgb(0x0067FF);
inline constexpr Color sky = Color::rgb(0x24A7FD);
inline constexpr Color indigo = Color::rgb(0x5E6AD2);
inline constexpr Color violet = Color::rgb(0x8585FC);
inline constexpr Color teal = Color::rgb(0x03B4CB);
inline constexpr Color sage = Color::rgb(0x34B4A7);
inline constexpr Color green = Color::rgb(0x2EC347);
inline constexpr Color orange = Color::rgb(0xFE8433);
inline constexpr Color amber = Color::rgb(0xDA7C43);
inline constexpr Color rose = Color::rgb(0xF16884);
inline constexpr Color grey = Color::rgb(0x999999);
inline constexpr Color graphite = Color::rgb(0x48484C);

inline constexpr std::array<Color, 12> all = {blue,  sky,    indigo, violet, teal,   sage,
                                              green, orange, amber,  rose,   grey,   graphite};

} // namespace settings::tint
