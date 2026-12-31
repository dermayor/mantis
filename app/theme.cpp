#include "theme.h"
#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>

namespace mantis::app {
    namespace {
        constexpr const char* DARK_KEY = "dark";

        bool is_dark = false;

        QSettings open_settings() { return {QSettings::UserScope, "mantis", "mantis-app"}; }

        //! the few colors that all others are derived from
        struct base_colors {
            QColor window, base, alternate, button, text, dim, highlight, link;
        };

        const base_colors LIGHT{.window = 0xf0f0f0,
                                .base = 0xffffff,
                                .alternate = 0xf7f7f7,
                                .button = 0xf0f0f0,
                                .text = 0x1a1a1a,
                                .dim = 0x9a9a9a,
                                .highlight = 0x2f6fb3,
                                .link = 0x1d4ed8};
        const base_colors DARK{.window = 0x2a2b2e,
                               .base = 0x1e1f22,
                               .alternate = 0x25262a,
                               .button = 0x36383c,
                               .text = 0xe6e6e6,
                               .dim = 0x7d7f85,
                               .highlight = 0x2f6fb3,
                               .link = 0x7fb2ff};
    } // namespace

    bool load_dark_mode() {
        const bool desktop = QApplication::palette().color(QPalette::Window).lightness() < 128;
        return open_settings().value(DARK_KEY, desktop).toBool();
    }

    void save_dark_mode(bool dark) { open_settings().setValue(DARK_KEY, dark); }

    void apply_theme(bool dark) {
        is_dark = dark;
        // the only style that is always there, and that uses all of the palette
        QApplication::setStyle(QStyleFactory::create("Fusion"));
        const auto& colors = dark ? DARK : LIGHT;
        QPalette palette(colors.button, colors.window); // also derives the colors of frames
        for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
            palette.setColor(role, colors.text);
            palette.setColor(QPalette::Disabled, role, colors.dim);
        }
        palette.setColor(QPalette::PlaceholderText, colors.dim);
        palette.setColor(QPalette::Base, colors.base);
        palette.setColor(QPalette::Disabled, QPalette::Base, colors.window);
        palette.setColor(QPalette::AlternateBase, colors.alternate);
        palette.setColor(QPalette::ToolTipBase, colors.base);
        palette.setColor(QPalette::Highlight, colors.highlight);
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::Link, colors.link);
        QApplication::setPalette(palette);
    }

    QColor virtual_color() { return is_dark ? 0xe879f9 : 0xa21caf; }
    QColor error_color() { return is_dark ? 0xf87171 : 0xb91c1c; }
    QColor good_color() { return is_dark ? 0x4ade80 : 0x166534; }
} // namespace mantis::app
