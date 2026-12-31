#include "app/AppIcon.h"

#include "AppIconSvg.h" // created by CMake

#include <wx/icon.h>
#include <wx/image.h>

wxIconBundle appIcon()
{
    wxIconBundle icons;
    for (const int size : {16, 20, 24, 32, 40, 48, 64, 128, 256})
    {
        wxIcon icon;
        // By way of an image, as the bitmap would be marked as one for screens with a high
        // resolution, and shown smaller.
        const wxSize pixels(size, size);
        icon.CopyFromBitmap(wxBitmap(appPicture(pixels).GetBitmap(pixels).ConvertToImage()));
        icons.AddIcon(icon);
    }
    return icons;
}

wxBitmapBundle appPicture(const wxSize& size)
{
    return wxBitmapBundle::FromSVG(kAppIconSvg, size);
}
