#pragma once

#include <wx/bmpbndl.h>
#include <wx/iconbndl.h>

/// @brief Draws the icon of the program, from icons/rastralo.svg.
/// @return The icon in all sizes that windows and task bars usually need.
wxIconBundle appIcon();

/// @brief Draws the same icon as a picture for a window, sharp on every screen.
/// @param size Its size.
/// @return The picture.
wxBitmapBundle appPicture(const wxSize& size);
