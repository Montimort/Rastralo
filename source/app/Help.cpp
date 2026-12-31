#include "app/Help.h"

#include "app/DataFile.h"

#include <wx/config.h>
#include <wx/filename.h>
#include <wx/filesys.h>
#include <wx/frame.h>
#include <wx/fs_arc.h>
#include <wx/html/helpctrl.h>
#include <wx/msgdlg.h>

namespace
{
constexpr const char* kSettings = "Help"; ///< Where the window keeps its size.
} // namespace

Help::Help() = default;
Help::~Help()
{
    // Closing the window saves its size; the controller alone would only destroy it.
    if (wxFrame* frame = m_controller ? m_controller->GetFrameParameters() : nullptr)
        frame->Close(true);
}

void Help::show(wxWindow* parent)
{
    bool isFirstTime = false;
    if (!m_controller)
    {
        const wxFileName book(dataPath("help.htb"));
        if (!book.FileExists())
        {
            wxMessageBox("The help is missing. It should be here:\n" + book.GetFullPath(),
                         "Rastralo", wxOK | wxICON_ERROR, parent);
            return;
        }
        if (!wxFileSystem::HasHandlerForPath("help.zip#zip:index.html"))
            wxFileSystem::AddHandler(new wxArchiveFSHandler);

        // Without "merge", the contents would only show the book at first, and not its pages.
        // With it, the .hhp file must not have a default topic: wxWidgets would try to select the
        // hidden entry of the book.
        auto controller = std::make_unique<wxHtmlHelpController>(
            wxHF_TOOLBAR | wxHF_CONTENTS | wxHF_INDEX | wxHF_SEARCH | wxHF_PRINT
            | wxHF_MERGE_BOOKS);
        controller->SetTitleFormat("%s - Rastralo Help"); // with the title of the page
        isFirstTime = !wxConfigBase::Get()->HasGroup(kSettings);
        controller->UseConfig(wxConfigBase::Get(), kSettings);
        if (!controller->AddBook(book))
            return; // wxWidgets has logged the reason
        m_controller = std::move(controller);
    }
    m_controller->Display("index.html");
    if (isFirstTime) // later, it has the size that the user has left
        if (wxFrame* frame = m_controller->GetFrameParameters())
            frame->SetSize(frame->FromDIP(wxSize(960, 700)));
}
