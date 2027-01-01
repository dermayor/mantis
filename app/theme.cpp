#include "theme.h"
#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPolygonF>
#include <QSettings>
#include <QStyleFactory>
#include <utility>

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

        //! draw a shape in the color of button text, and dimmed for disabled buttons
        QIcon draw_icon(const QPolygonF& shape) { // in a square of 64
            QIcon icon;
            for (const auto& [mode, group] :
                 {std::pair{QIcon::Normal, QPalette::Active}, {QIcon::Disabled, QPalette::Disabled}}) {
                QPixmap pixmap(64, 64); // scaled down when drawn, so that it's sharp on every screen
                pixmap.fill(Qt::transparent);
                QPainter painter(&pixmap);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QApplication::palette().color(group, QPalette::ButtonText));
                painter.drawPolygon(shape);
                painter.end();
                icon.addPixmap(pixmap, mode);
            }
            return icon;
        }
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
    QColor idle_color() { return is_dark ? 0xfacc15 : 0x854d0e; }

    QColor get_text_color(mission_light light) {
        switch (light) {
        case mission_light::RUNNING:
            return good_color();
        case mission_light::FAILED:
            return error_color();
        case mission_light::IDLE:
            break;
        }
        return idle_color();
    }

    QIcon get_dot(mission_light light) {
        const QColor color = light == mission_light::RUNNING  ? 0x22c55e
                             : light == mission_light::FAILED ? 0xef4444
                                                              : 0xeab308;
        constexpr int SIZE = 64; // scaled down when drawn, so that it's sharp on every screen
        QIcon icon;
        for (const auto mode : {QIcon::Normal, QIcon::Selected}) { // without the second one, Qt tints it blue
            QPixmap pixmap(SIZE, SIZE);
            pixmap.fill(Qt::transparent);
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(mode == QIcon::Selected ? QPen(Qt::white, 6) : QPen(Qt::NoPen));
            painter.setBrush(color);
            painter.drawEllipse(QRect(0, 0, SIZE, SIZE).adjusted(10, 10, -10, -10));
            painter.end();
            icon.addPixmap(pixmap, mode);
        }
        return icon;
    }

    QIcon get_start_icon() { return draw_icon(QPolygonF({{16, 8}, {56, 32}, {16, 56}})); }
    QIcon get_stop_icon() { return draw_icon(QPolygonF({{12, 12}, {52, 12}, {52, 52}, {12, 52}})); }
} // namespace mantis::app
