#pragma once

#include "../engine/missions.h"
#include "widgets.h"
#include <QDialog>
#include <string>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QGroupBox;
class QLabel;
class QLineEdit;

namespace mantis::app {
    //! form for a single mission
    class mission_dialog : public QDialog {
      public:
        /**
         * @param manager must outlive the dialog. Changed once the user accepts
         * @param name the mission to edit, empty for a new one
         * @param copy start with a copy of the mission called name, instead of editing it
         */
        mission_dialog(engine::mission_manager& manager, const std::string& name, bool copy = false,
                       QWidget* parent = nullptr);

        /**
         * @brief what is in the form
         * @throw mantis::runtime_error if a field isn't a number, or not a list of channels
         */
        [[nodiscard]] engine::mission get_mission() const;
        //! fill the form
        void set_mission(const engine::mission& mission);

        //! save it and close, or show what is wrong with it
        void accept() override;

      private:
        //! fields that both directions have
        struct direction_fields {
            QGroupBox* box; // checked if the mission uses this direction
            QFormLayout* form;
            QLineEdit* channels;
            QLineEdit* freq;
            QLineEdit* rate;
            QLineEdit* gain;
        };
        //! create the fields of a direction, not checked
        static direction_fields make_fields(const QString& title);
        //! read the common fields into rx_options or tx_options
        template <typename Options> static void read(const direction_fields& fields, Options& options);
        //! the opposite of read
        template <typename Options> static void write(const direction_fields& fields, const Options& options);
        //! fill the list of SDRs, and select one
        void refresh_sdrs(const std::string& selected);

        engine::mission_manager& manager;
        std::string old_name; // empty for a new one

        QLineEdit* name;
        QComboBox* sdr;
        direction_fields rx;
        file_field* rx_file;
        QCheckBox* has_limit; // whether to stop at a size
        QLineEdit* limit;     // bytes, of all files together
        direction_fields tx;
        QComboBox* tx_source; // file or CW
        file_field* tx_file;
        QCheckBox* repeat;
        QLabel* error; // why it couldn't be saved
    };
} // namespace mantis::app
