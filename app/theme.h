#pragma once

/**
 * @file
 * @brief dark and light mode of mantis-app, and the colors that have a meaning. Only for the ui thread
 */
#include <QColor>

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
    QColor error_color();
    QColor good_color();
} // namespace mantis::app
