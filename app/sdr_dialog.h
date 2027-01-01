#pragma once

#include "../engine/missions.h"
#include "widgets.h"
#include <QDialog>
#include <string>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSpinBox;

namespace mantis::app {
    //! form for a single virtual SDR
    class sdr_dialog : public QDialog {
      public:
        /**
         * @param manager must outlive the dialog. Changed once the user accepts
         * @param name the SDR to edit, empty for a new one
         */
        sdr_dialog(engine::mission_manager& manager, std::string name, QWidget* parent = nullptr);

        //! what is in the form. Not validated, the manager does that
        [[nodiscard]] engine::virtual_sdr get_sdr() const;
        //! fill the form
        void set_sdr(const engine::virtual_sdr& sdr);

        //! save it and close, or show what is wrong with it
        void accept() override;

      private:
        engine::mission_manager& manager;
        std::string old_name; // empty for a new one

        QLineEdit* name;
        QComboBox* type;
        QSpinBox* rx_channels;
        QSpinBox* tx_channels;
        QRadioButton* use_file; // what the SDR consists of, either a file or a socket
        QRadioButton* use_socket;
        file_field* file;
        QLineEdit* host;
        QSpinBox* port;
        QComboBox* protocol; // TCP or UDP
        QLabel* error;       // why it couldn't be saved
    };

    //! list of all SDRs, for adding, changing and removing them
    class sdr_list_dialog : public QDialog {
      public:
        //! @param manager must outlive the dialog. Every change is applied to it immediately
        explicit sdr_list_dialog(engine::mission_manager& manager, QWidget* parent = nullptr);

      private:
        //! show the SDRs of the manager
        void refresh();
        //! name of the selected SDR, empty if there is none
        [[nodiscard]] std::string get_selected() const;
        //! open the form for an SDR, or for a new one if the name is empty
        void edit(const std::string& sdr);
        //! shows an error instead if a mission uses it
        void remove(const std::string& sdr);

        engine::mission_manager& manager;
        QListWidget* list;
        QPushButton* edit_button;
        QPushButton* remove_button;
        QLabel* error;
    };
} // namespace mantis::app
