#include "widgets.h"
#include "../engine/stream.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <mantis/detail/utilities/exceptions.h>

namespace mantis::app {
    void set_text_color(QWidget* widget, const QColor& color) {
        auto palette = widget->palette();
        palette.setColor(QPalette::WindowText, color);
        widget->setPalette(palette);
    }

    QString to_qt(const std::string& text) { return QString::fromStdString(text); }

    std::string to_absolute(const QString& path) {
        QString result = path.trimmed();
        if (result.isEmpty()) {
            return "";
        }
        if (result.startsWith("~/")) {
            result = QDir::homePath() + result.mid(1);
        }
        return QDir::cleanPath(QFileInfo(result).absoluteFilePath()).toStdString();
    }

    double to_number(const QString& text, const QString& name) {
        const auto trimmed = text.trimmed();
        const bool negative = trimmed.startsWith('-');
        const auto value = engine::parse_number(trimmed.mid(negative ? 1 : 0).toStdString());
        if (!value) {
            throw mantis::runtime_error(name.toStdString() + " must be a number, i.e. 2.4G");
        }
        return negative ? -*value : *value;
    }

    file_field::file_field(kind kind, QWidget* parent) : QWidget(parent), edit(new QLineEdit) {
        auto* button = new QPushButton("Browse...");
        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(this->edit);
        layout->addWidget(button);
        this->setFocusProxy(this->edit);

        connect(button, &QPushButton::clicked, this, [this, kind]() {
            const auto current = this->edit->text();
            const auto path = kind == kind::EXISTING
                                  ? QFileDialog::getOpenFileName(this, "Choose a file", current)
                                  // whether to overwrite it is asked when starting, as that is when it happens
                                  : QFileDialog::getSaveFileName(this, "Choose a file", current, {}, nullptr,
                                                                 QFileDialog::DontConfirmOverwrite);
            if (!path.isEmpty()) {
                this->edit->setText(path);
            }
        });
    }

    std::string file_field::get_path() const { return to_absolute(this->edit->text()); }

    void file_field::set_path(const std::string& path) { this->edit->setText(to_qt(path)); }
} // namespace mantis::app
