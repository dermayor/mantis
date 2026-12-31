#pragma once

/**
 * @file
 * @brief dark and light mode of mantis-app, and the colors that have a meaning. Only for the ui thread
 */
#include <QColor>
#include <QIcon>

namespace mantis::app {
    /**
     * @brief whether to use dark mode: what the user chose last, otherwise the same as the desktop
     * @note call it before apply_theme, which replaces the colors of the desktop
     */
    bool load_dark_mode();

    //! remember the choice of the user, in ~/.config/mantis/mantis-app.conf
    void save_dark_mode(bool dark);

    //! change the colors of the whole app. Colors from the functions below have to be set again afterwards
    void apply_theme(bool dark);

    //! everything virtual has this color, as in mantis-tui. These depend on the theme, so that they stay readable
    QColor virtual_color();
    //! for text about anything that went wrong
    QColor error_color();
    //! for text about what runs
    QColor good_color();
    //! for text about what doesn't run, without anything being wrong
    QColor idle_color();

    //! what the state of a mission means, at a glance
    enum class mission_light {
        RUNNING, // green
        IDLE,    // yellow: never started, stopped by the user, or everything was sent
        FAILED   // red: ended by an error, or because the files are full
    };

    //! color for the text of a state, depends on the theme as well
    QColor get_text_color(mission_light light);

    /**
     * @brief a dot in a bright color, the same in both themes
     * @note the text of a selected row is white, so that only the dot shows its color there. It has a white ring for
     * that
     */
    QIcon get_dot(mission_light light);

    //! a triangle to start, or a square to stop, in the color of button text. Get them again after changing the theme
    QIcon get_start_icon();
    QIcon get_stop_icon();
} // namespace mantis::app
