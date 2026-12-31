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

        [[nodiscard]] engine::virtual_sdr get_sdr() const;
        void set_sdr(const engine::virtual_sdr& sdr);

        //! save it and close, or show what is wrong with it
        void accept() override;

      private:
        engine::mission_manager& manager;
        std::string old_name;

        QLineEdit* name;
        QComboBox* type;
        QSpinBox* rx_channels;
        QSpinBox* tx_channels;
        QRadioButton* use_file;
        QRadioButton* use_socket;
        file_field* file;
        QLineEdit* host;
        QSpinBox* port;
        QComboBox* protocol;
        QLabel* error;
    };

    //! list of all SDRs, for adding, changing and removing them
    class sdr_list_dialog : public QDialog {
      public:
        //! @param manager must outlive the dialog. Every change is applied to it immediately
        explicit sdr_list_dialog(engine::mission_manager& manager, QWidget* parent = nullptr);

      private:
        void refresh();
        //! name of the selected SDR, empty if there is none
        [[nodiscard]] std::string get_selected() const;
        void edit(const std::string& sdr);
        void remove(const std::string& sdr);

        engine::mission_manager& manager;
        QListWidget* list;
        QPushButton* edit_button;
        QPushButton* remove_button;
        QLabel* error;
    };
} // namespace mantis::app
