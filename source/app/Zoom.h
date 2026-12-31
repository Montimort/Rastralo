#pragma once

/// @brief How large the pages appear. The program remembers it.
struct Zoom
{
    /// @brief What the size depends on.
    enum class Mode
    {
        Percent,   ///< A fixed percentage, see #percent.
        PageWidth, ///< The width of the page fits into the window.
        WholePage  ///< The whole page fits into the window.
    };

    static constexpr int kMin = 50;  ///< The smallest percentage to choose.
    static constexpr int kMax = 300; ///< The largest percentage to choose.

    Mode mode = Mode::PageWidth; ///< What the size depends on.
    int percent = 100;           ///< Of the size on paper; only used for Mode::Percent.

    /// @brief Reads the zoom from the configuration of the user.
    /// @return The zoom, or the default if none was saved.
    static Zoom load();

    /// @brief Stores the zoom in the configuration of the user.
    void save() const;
};
