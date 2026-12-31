#include "app/AboutDialog.h"

#include "AboutTexts.h" // created by CMake
#include "Version.h"    // created by CMake
#include "app/AppIcon.h"

#include <wx/button.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace
{
/// @brief Adds a tab with a long text, which can be scrolled and copied.
/// @param tabs  The tabs.
/// @param title Title of the new one.
/// @param text  The text, whose lines are already short enough.
void addText(wxNotebook* tabs, const wxString& title, const wxString& text)
{
    // GTK complains about the layout if the text is in the tab without a panel.
    auto* panel = new wxPanel(tabs);
    auto* view = new wxTextCtrl(panel, wxID_ANY, text, wxDefaultPosition, wxDefaultSize,
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP
                                    | wxBORDER_NONE);
    view->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
    view->SetInitialSize(view->GetSizeFromTextSize(view->GetTextExtent(wxString('m', 102)).x,
                                                   view->GetCharHeight() * 22));
    view->SetInsertionPoint(0);
    auto* margin = new wxBoxSizer(wxVERTICAL);
    margin->Add(view, 1, wxEXPAND | wxALL, panel->FromDIP(8));
    panel->SetSizer(margin);
    tabs->AddPage(panel, title);
}
} // namespace

AboutDialog::AboutDialog(wxWindow* parent)
    : wxDialog(parent, wxID_ANY, "About Rastralo", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    auto* name = new wxStaticText(this, wxID_ANY, "Rastralo");
    name->SetFont(name->GetFont().Bold().Scaled(1.6F));
    auto* about = new wxBoxSizer(wxVERTICAL);
    about->Add(name);
    about->Add(new wxStaticText(this, wxID_ANY, wxString("Version ") + kVersion), 0, wxTOP,
               FromDIP(4));
    about->Add(new wxStaticText(this, wxID_ANY, "Write, play and print sheet music"), 0, wxTOP,
               FromDIP(4));

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->Add(new wxStaticBitmap(this, wxID_ANY, appPicture(FromDIP(wxSize(64, 64)))), 0,
             wxALIGN_CENTRE_VERTICAL);
    top->Add(about, 0, wxALIGN_CENTRE_VERTICAL | wxLEFT, FromDIP(14));

    auto* tabs = new wxNotebook(this, wxID_ANY);
    addText(tabs, "Licence", wxString::FromUTF8(kLicence));
    addText(tabs, "Other components", wxString::FromUTF8(kOtherLicences));

    auto* close = new wxButton(this, wxID_CLOSE);
    SetAffirmativeId(wxID_CLOSE);
    SetEscapeId(wxID_CLOSE);

    auto* column = new wxBoxSizer(wxVERTICAL);
    column->Add(top, 0, wxALL, FromDIP(14));
    column->Add(tabs, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(14));
    column->Add(close, 0, wxALIGN_RIGHT | wxALL, FromDIP(14));
    SetSizerAndFit(column);
    SetMinSize(FromDIP(wxSize(360, 320))); // the texts can be scrolled
    close->SetDefault();
    close->SetFocus();
    CentreOnParent();
}
