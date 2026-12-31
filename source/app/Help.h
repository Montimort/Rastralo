#pragma once

#include <memory>

class wxHtmlHelpController;
class wxWindow;

/// @brief The user help, in a window of its own that can stay open while working.
///
/// The pages are in the folder "help", and get packed into the file help.htb.
class Help
{
public:
    /// @brief Prepares the help without reading it yet.
    Help();

    /// @brief Closes the window of the help.
    ~Help();

    Help(const Help&) = delete;
    Help& operator=(const Help&) = delete;
    Help(Help&&) = delete;
    Help& operator=(Help&&) = delete;

    /// @brief Shows the first page, or a message if the help is missing.
    /// @param parent Window that the message belongs to.
    void show(wxWindow* parent);

private:
    std::unique_ptr<wxHtmlHelpController> m_controller; ///< Null until the help is needed.
};
