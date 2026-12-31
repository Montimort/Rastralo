/// @file
/// @brief The start of the program.

#include "app/MainFrame.h"
#include "app/OldSettings.h"

#include <wx/app.h>
#include <wx/cmdline.h>
#include <wx/config.h>

/// @brief The program itself: opens the main window.
class RastraloApp : public wxApp
{
public:
    /// @brief Names the program, and with it the settings, whatever its file is called.
    RastraloApp() { SetAppName("Rastralo"); }

    /// @brief Tells wxWidgets that a file may follow the name of the program.
    /// @param parser The command line of the program.
    void OnInitCmdLine(wxCmdLineParser& parser) override
    {
        wxApp::OnInitCmdLine(parser);
        parser.AddParam("MusicXML file to open", wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL);
    }

    /// @brief Keeps the file from the command line, if there is one.
    /// @param parser The command line of the program.
    /// @return False to end the program at once.
    bool OnCmdLineParsed(wxCmdLineParser& parser) override
    {
        if (!wxApp::OnCmdLineParsed(parser))
            return false;
        if (parser.GetParamCount() > 0)
            m_path = parser.GetParam(0);
        return true;
    }

    /// @brief Called by wxWidgets when the program starts.
    /// @return False to end the program at once.
    bool OnInit() override
    {
        // This reads the command line, so it comes before m_path is used.
        if (!wxApp::OnInit())
            return false;

        // Before anything reads the settings.
        wxConfig old("Partitura");
        takeOverOldSettings(old, *wxConfigBase::Get());

        auto* frame = new MainFrame;
        frame->Show();
        // After Show(), so that messages have a window to belong to. A score that would be lost
        // otherwise is more important than the file.
        if (!frame->offerBackups() && !m_path.empty())
            frame->openFile(m_path);
        return true;
    }

private:
    wxString m_path; ///< File named on the command line, empty if there was none.
};

wxIMPLEMENT_APP(RastraloApp);
