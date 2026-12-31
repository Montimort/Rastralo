#include "app/HeadingDialog.h"

#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

HeadingDialog::HeadingDialog(wxWindow* parent, const Heading& heading)
    : wxDialog(parent, wxID_ANY, "Title and Text", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    auto* grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(12));
    grid->AddGrowableCol(1);
    grid->AddGrowableRow(3);
    const auto addField = [&](const wxString& label, const std::string& value, long style) {
        auto* field = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(value), wxDefaultPosition,
                                     FromDIP(wxSize(320, style ? 80 : -1)), style);
        grid->Add(new wxStaticText(this, wxID_ANY, label), 0,
                  style ? int(wxTOP) : int(wxALIGN_CENTRE_VERTICAL), FromDIP(6));
        grid->Add(field, 1, wxEXPAND);
        return field;
    };
    m_title = addField("Title:", heading.title, 0);
    m_subtitle = addField("Subtitle:", heading.subtitle, 0);
    m_composer = addField("Composer (right):", heading.composer, 0);
    m_text = addField("Other text (left):", heading.text, wxTE_MULTILINE);

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(grid, 1, wxEXPAND | wxALL, FromDIP(14));
    column->Add(CreateButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(column);
    m_title->SetFocus();
}

Heading HeadingDialog::heading() const
{
    const auto text = [](const wxTextCtrl* field) {
        return field->GetValue().Trim(true).Trim(false).utf8_string();
    };
    return {text(m_title), text(m_subtitle), text(m_composer), text(m_text)};
}
