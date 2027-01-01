#pragma once

/**
 * @file
 * @brief small things that several windows of mantis-app use
 */
#include <QColor>
#include <QString>
#include <QWidget>
#include <optional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;

namespace mantis::app {
    //! set the text color of a widget
    void set_text_color(QWidget* widget, const QColor& color);

    //! text of an exception, or of anything else that mantis returns
    QString to_qt(const std::string& text);

    /**
     * @brief path as it should be saved. The app may be started from anywhere, so relative paths would lead somewhere
     * else each time
     * @return absolute path with ~/ replaced by the home directory, or empty if path is
     */
    std::string to_absolute(const QString& path);

    /**
     * @brief parse a number with an optional k/M/G suffix, which may be negative
     * @param name of the field, for the error
     * @throw mantis::runtime_error if it isn't a number
     */
    double to_number(const QString& text, const QString& name);

    //! text field for a path, with a button that opens a file dialog
    class file_field : public QWidget {
      public:
        //! which files can be chosen
        enum class kind { EXISTING, ANY };

        explicit file_field(kind kind, QWidget* parent = nullptr);

        //! see to_absolute
        [[nodiscard]] std::string get_path() const;
        void set_path(const std::string& path);

      private:
        QLineEdit* edit;
    };
} // namespace mantis::app
