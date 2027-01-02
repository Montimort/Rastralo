#include "app/VolumesDialog.h"

#include <wx/button.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>

#include <algorithm>
#include <utility>

VolumesDialog::VolumesDialog(wxWindow* parent, std::vector<VoiceEntry> entries, int current)
    : wxDialog(parent, wxID_ANY, "Volumes", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
      m_entries(std::move(entries))
{
    auto* list = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    list->SetScrollRate(0, FromDIP(10));
    auto* grid = new wxFlexGridSizer(3, FromDIP(6), FromDIP(12));
    grid->AddGrowableCol(1);
    for (std::size_t v = 0; v < m_entries.size(); ++v)
    {
        const VoiceEntry& entry = m_entries[v];
        wxString name = wxString::Format("Voice %zu", v + 1);
        if (!entry.name.empty())
            name += ": " + wxString::FromUTF8(entry.name);
        if (!entry.isShown)
            name += " (hidden)";
        auto* label = new wxStaticText(list, wxID_ANY, "", wxDefaultPosition,
                                       FromDIP(wxSize(200, -1)), wxST_ELLIPSIZE_END);
        label->SetLabelText(name); // a name may contain "&"
        auto* slider = new wxSlider(list, wxID_ANY, entry.volume, 0, kFullVolume,
                                    wxDefaultPosition, FromDIP(wxSize(220, -1)));
        slider->SetToolTip("Volume of this voice when the score is played");
        auto* percent = new wxStaticText(list, wxID_ANY, "100 %", wxDefaultPosition, wxDefaultSize,
                                         wxST_NO_AUTORESIZE);
        percent->SetMinSize(percent->GetBestSize());
        percent->SetLabel(wxString::Format("%d %%", entry.volume));
        slider->Bind(wxEVT_SLIDER, [this, percent, v](wxCommandEvent& event) {
            m_entries[v].volume = event.GetInt();
            percent->SetLabel(wxString::Format("%d %%", event.GetInt()));
            if (onChanged)
                onChanged();
        });
        // The mouse wheel scrolls the list, instead of changing a volume on the way.
        slider->Bind(wxEVT_MOUSEWHEEL,
                     [list](wxMouseEvent& event) { list->ProcessWindowEvent(event); });
        grid->Add(label, 0, wxALIGN_CENTRE_VERTICAL);
        grid->Add(slider, 0, wxEXPAND);
        grid->Add(percent, 0, wxALIGN_CENTRE_VERTICAL);
        if (static_cast<int>(v) == current)
            slider->SetFocus();
    }
    auto* border = new wxBoxSizer(wxVERTICAL);
    border->Add(grid, 0, wxEXPAND | wxALL, FromDIP(14));
    list->SetSizer(border);
    // Many voices are scrolled.
    const wxSize wanted = border->GetMinSize();
    list->SetMinSize(wxSize(wanted.x + FromDIP(16), std::min(wanted.y, FromDIP(420))));

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(list, 1, wxEXPAND);
    column->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(column);
}
