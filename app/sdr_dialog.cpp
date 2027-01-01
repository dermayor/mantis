#include "sdr_dialog.h"
#include "theme.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <exception>

namespace mantis::app {
    namespace {
        constexpr int DEFAULT_PORT = 7777;

        QSpinBox* make_spin_box(int min, int max, int value) {
            auto* box = new QSpinBox;
            box->setRange(min, max);
            box->setValue(value);
            return box;
        }

        QLabel* make_error_label() {
            auto* label = new QLabel;
            label->setWordWrap(true);
            set_text_color(label, error_color());
            return label;
        }
    } // namespace

    sdr_dialog::sdr_dialog(engine::mission_manager& _manager, std::string _name, QWidget* parent)
        : QDialog(parent), manager(_manager), old_name(std::move(_name)), name(new QLineEdit), type(new QComboBox),
          rx_channels(make_spin_box(0, 64, 1)), tx_channels(make_spin_box(0, 64, 1)),
          use_file(new QRadioButton("File")), use_socket(new QRadioButton("Socket")),
          file(new file_field(file_field::kind::ANY)), host(new QLineEdit), port(make_spin_box(1, 65535, DEFAULT_PORT)),
          protocol(new QComboBox), error(make_error_label()) {
        this->setWindowTitle(this->old_name.empty() ? "New virtual SDR" : "Edit virtual SDR");
        this->type->addItem("Independent channels", "virtual");
        this->type->addItem("Like a B200 series", "b200");
        this->type->setToolTip("A B200 can only use two channels of the same direction together, in one mission");
        this->protocol->addItems({"TCP", "UDP"});

        auto* title = new QLabel("VIRTUAL: samples go through a file or a socket, not a radio");
        set_text_color(title, virtual_color());
        auto* note =
            new QLabel("RX reads the file over and over, TX overwrites it. With several channels each one has a "
                       "file of its own, i.e. name_rx_channel_0.fc32.");
        note->setWordWrap(true);

        auto* source = new QHBoxLayout;
        source->addWidget(this->use_file);
        source->addWidget(this->use_socket);
        source->addStretch();

        auto* form = new QFormLayout;
        form->addRow("Name", this->name);
        form->addRow("Behaves", this->type);
        form->addRow("RX channels", this->rx_channels);
        form->addRow("TX channels", this->tx_channels);
        form->addRow("Samples", source);
        form->addRow("File", this->file);
        form->addRow("", note);
        form->addRow("Address", this->host);
        form->addRow("Port", this->port);
        form->addRow("Protocol", this->protocol);
        this->port->setToolTip(
            "TX connects to it and RX listens on it. With several channels the number of the channel "
            "is added to it");

        connect(this->use_file, &QRadioButton::toggled, this, [=, this](bool is_file) {
            form->setRowVisible(this->file, is_file);
            form->setRowVisible(note, is_file);
            form->setRowVisible(this->host, !is_file);
            form->setRowVisible(this->port, !is_file);
            form->setRowVisible(this->protocol, !is_file);
        });

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        auto* layout = new QVBoxLayout(this);
        layout->addWidget(title);
        layout->addLayout(form);
        layout->addWidget(this->error);
        layout->addStretch();
        layout->addWidget(buttons);

        this->use_file->setChecked(true);
        this->host->setText("127.0.0.1");
        if (const auto* sdr = this->manager.find_sdr(this->old_name); sdr != nullptr) {
            this->set_sdr(*sdr);
        }
        this->resize(520, this->sizeHint().height());
    }

    engine::virtual_sdr sdr_dialog::get_sdr() const {
        engine::virtual_sdr sdr{.name = this->name->text().trimmed().toStdString(),
                                .type = this->type->currentData().toString().toStdString(),
                                .tx_channels = this->tx_channels->value(),
                                .rx_channels = this->rx_channels->value(),
                                .port = this->port->value(),
                                .udp = this->protocol->currentIndex() == 1};
        sdr.host = this->host->text().trimmed().toStdString();
        if (this->use_file->isChecked()) {
            sdr.filename = this->file->get_path();
            if (sdr.filename.empty()) {
                sdr.port = 0; // not a socket either, so that it isn't silently turned into one
            }
        }
        return sdr;
    }

    void sdr_dialog::set_sdr(const engine::virtual_sdr& sdr) {
        this->name->setText(to_qt(sdr.name));
        this->type->setCurrentIndex(this->type->findData(to_qt(sdr.type)));
        this->tx_channels->setValue(sdr.tx_channels);
        this->rx_channels->setValue(sdr.rx_channels);
        const bool is_file = !sdr.filename.empty();
        (is_file ? this->use_file : this->use_socket)->setChecked(true);
        this->file->set_path(sdr.filename);
        if (!is_file) {
            this->host->setText(to_qt(sdr.host));
            this->port->setValue(sdr.port);
            this->protocol->setCurrentIndex(sdr.udp ? 1 : 0);
        }
    }

    void sdr_dialog::accept() {
        try {
            this->manager.set_sdr(this->old_name, this->get_sdr());
        } catch (const std::exception& e) {
            this->error->setText(to_qt(e.what()));
            return;
        }
        QDialog::accept();
    }

    sdr_list_dialog::sdr_list_dialog(engine::mission_manager& _manager, QWidget* parent)
        : QDialog(parent), manager(_manager), list(new QListWidget), edit_button(new QPushButton("Edit...")),
          remove_button(new QPushButton("Remove")), error(make_error_label()) {
        this->setWindowTitle("SDRs");
        auto* add = new QPushButton("New...");
        auto* close = new QPushButton("Close");
        auto* buttons = new QHBoxLayout;
        buttons->addWidget(add);
        buttons->addWidget(this->edit_button);
        buttons->addWidget(this->remove_button);
        buttons->addStretch();
        buttons->addWidget(close);
        auto* layout = new QVBoxLayout(this);
        layout->addWidget(this->list);
        layout->addWidget(this->error);
        layout->addLayout(buttons);

        connect(add, &QPushButton::clicked, this, [this]() { this->edit(""); });
        connect(this->edit_button, &QPushButton::clicked, this, [this]() { this->edit(this->get_selected()); });
        connect(this->list, &QListWidget::itemDoubleClicked, this, [this]() { this->edit(this->get_selected()); });
        connect(this->remove_button, &QPushButton::clicked, this, [this]() { this->remove(this->get_selected()); });
        connect(close, &QPushButton::clicked, this, &QDialog::accept);
        connect(this->list, &QListWidget::itemSelectionChanged, this, [this]() {
            const bool selected = !this->list->selectedItems().isEmpty();
            this->edit_button->setEnabled(selected);
            this->remove_button->setEnabled(selected);
        });
        this->refresh();
        this->resize(520, 300);
    }

    void sdr_list_dialog::refresh() {
        this->list->clear();
        for (const auto& sdr : this->manager.get_sdrs()) {
            const auto where = sdr.filename.empty()
                                   ? (sdr.udp ? "udp " : "tcp ") + sdr.host + ":" + std::to_string(sdr.port)
                                   : sdr.filename;
            auto* item = new QListWidgetItem(QString("VIRTUAL  %1   %2 RX, %3 TX%4   %5")
                                                 .arg(to_qt(sdr.name))
                                                 .arg(sdr.rx_channels)
                                                 .arg(sdr.tx_channels)
                                                 .arg(sdr.type == "b200" ? ", like a B200" : "", to_qt(where)));
            item->setData(Qt::UserRole, to_qt(sdr.name));
            item->setForeground(virtual_color());
            this->list->addItem(item);
        }
        this->edit_button->setEnabled(false);
        this->remove_button->setEnabled(false);
        this->error->clear();
    }

    std::string sdr_list_dialog::get_selected() const {
        const auto items = this->list->selectedItems();
        return items.isEmpty() ? "" : items.front()->data(Qt::UserRole).toString().toStdString();
    }

    void sdr_list_dialog::edit(const std::string& sdr) {
        if (sdr_dialog(this->manager, sdr, this).exec() == QDialog::Accepted) {
            this->refresh();
        }
    }

    void sdr_list_dialog::remove(const std::string& sdr) {
        try {
            this->manager.remove_sdr(sdr);
            this->refresh();
        } catch (const std::exception& e) {
            this->error->setText(to_qt(e.what()));
        }
    }
} // namespace mantis::app
