#include "app/Zoom.h"

#include <wx/config.h>

#include <algorithm>

Zoom Zoom::load()
{
    const wxConfigBase* config = wxConfigBase::Get();
    Zoom zoom;
    const wxString mode = config->Read("Zoom/Mode", "PageWidth");
    if (mode == "Percent")
        zoom.mode = Mode::Percent;
    else if (mode == "WholePage")
        zoom.mode = Mode::WholePage;
    zoom.percent = static_cast<int>(
        std::clamp(config->ReadLong("Zoom/Percent", zoom.percent), long{kMin}, long{kMax}));
    return zoom;
}

void Zoom::save() const
{
    // Written to disk when the program ends.
    wxConfigBase* config = wxConfigBase::Get();
    config->Write("Zoom/Mode", mode == Mode::Percent     ? "Percent"
                               : mode == Mode::WholePage ? "WholePage"
                                                         : "PageWidth");
    config->Write("Zoom/Percent", static_cast<long>(percent));
}
