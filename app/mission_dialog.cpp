#include "mission_dialog.h"
#include "sdr_dialog.h"
#include "theme.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>
#include <exception>
#include <mantis/detail/utilities/exceptions.h>

namespace mantis::app {
    namespace {
        constexpr double DEFAULT_LIMIT = 10e9; // bytes
    }

    mission_dialog::direction_fields mission_dialog::make_fields(const QString& title) {
        direction_fields fields{.box = new QGroupBox(title),
                                .form = new QFormLayout,
                                .channels = new QLineEdit,
                                .freq = new QLineEdit,
                                .rate = new QLineEdit,
                                .gain = new QLineEdit};
        fields.box->setCheckable(true);
        fields.box->setLayout(fields.form);
        fields.channels->setToolTip(
            "One channel, or several separated by commas. They are streamed together, as a pipe");
        fields.freq->setToolTip("Hz, may have a k, M or G suffix");
        fields.rate->setToolTip("Samples per second, may have a k, M or G suffix");
        fields.form->addRow("Channels", fields.channels);
        fields.form->addRow("Frequency", fields.freq);
        fields.form->addRow("Rate", fields.rate);
        fields.form->addRow("Gain", fields.gain);
        return fields;
    }

    mission_dialog::mission_dialog(engine::mission_manager& _manager, const std::string& _name, bool copy,
                                   QWidget* parent)
        : QDialog(parent), manager(_manager), old_name(copy ? "" : _name), name(new QLineEdit), sdr(new QComboBox),
          rx(make_fields("Receive")), rx_file(new file_field(file_field::kind::ANY)),
          has_limit(new QCheckBox("Stop after")), limit(new QLineEdit), tx(make_fields("Transmit")),
          tx_source(new QComboBox), tx_file(new file_field(file_field::kind::EXISTING)),
          repeat(new QCheckBox("Repeat until stopped")), error(new QLabel) {
        this->setWindowTitle(this->old_name.empty() ? "New mission" : "Edit mission");
        this->error->setWordWrap(true);
        set_text_color(this->error, error_color());

        auto* new_sdr = new QPushButton("New SDR...");
        auto* sdr_row = new QHBoxLayout;
        sdr_row->addWidget(this->sdr, 1);
        sdr_row->addWidget(new_sdr);
        auto* form = new QFormLayout;
        form->addRow("Name", this->name);
        form->addRow("SDR", sdr_row);

        auto* limit_row = new QHBoxLayout;
        limit_row->addWidget(this->has_limit);
        limit_row->addWidget(this->limit);
        limit_row->addWidget(new QLabel("bytes"));
        this->limit->setToolTip("Size of all files together, i.e. 500M or 10G");
        this->rx.form->addRow("Save to", this->rx_file);
        this->rx.form->addRow("Max size", limit_row);

        this->tx_source->addItems({"File", "CW (constant carrier)"});
        this->tx.form->addRow("Send", this->tx_source);
        this->tx.form->addRow("File", this->tx_file);
        this->tx.form->addRow("", this->repeat);

        auto* directions = new QHBoxLayout;
        directions->addWidget(this->rx.box);
        directions->addWidget(this->tx.box);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
        auto* layout = new QVBoxLayout(this);
        layout->addLayout(form);
        layout->addLayout(directions);
        layout->addWidget(this->error);
        layout->addWidget(buttons);

        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(this->has_limit, &QCheckBox::toggled, this->limit, &QWidget::setEnabled);
        connect(this->tx_source, &QComboBox::currentIndexChanged, this, [this](int index) {
            this->tx.form->setRowVisible(this->tx_file, index == 0);
            this->tx.form->setRowVisible(this->repeat, index == 0);
        });
        connect(new_sdr, &QPushButton::clicked, this, [this]() {
            if (sdr_dialog(this->manager, "", this).exec() == QDialog::Accepted) {
                this->refresh_sdrs(this->manager.get_sdrs().back().name); // new ones are added at the end
            }
        });

        engine::mission initial{.name = "", .sdr = "", .rx = engine::rx_options{}, .tx = {}};
        initial.rx->max_bytes = static_cast<uint64_t>(DEFAULT_LIMIT);
        if (const auto* existing = this->manager.find_mission(_name); existing != nullptr) {
            initial = *existing;
        } else if (!this->manager.get_sdrs().empty()) {
            initial.sdr = this->manager.get_sdrs().front().name;
        }
        if (copy) {
            initial.name += " copy";
        }
        this->set_mission(initial);
        this->resize(760, this->sizeHint().height());
    }

    void mission_dialog::refresh_sdrs(const std::string& selected) {
        this->sdr->clear();
        for (const auto& item : this->manager.get_sdrs()) {
            this->sdr->addItem("VIRTUAL  " + to_qt(item.name), to_qt(item.name));
            this->sdr->setItemData(this->sdr->count() - 1, virtual_color(), Qt::ForegroundRole);
        }
        this->sdr->setCurrentIndex(this->sdr->findData(to_qt(selected)));
        auto palette = this->sdr->palette(); // the closed box doesn't use the color of the item
        palette.setColor(QPalette::ButtonText, virtual_color());
        palette.setColor(QPalette::Text, virtual_color());
        this->sdr->setPalette(palette);
    }

    template <typename Options> void mission_dialog::read(const direction_fields& fields, Options& options) {
        const auto name = fields.box->title();
        const auto channels = engine::parse_channels(fields.channels->text().toStdString());
        if (!channels) {
            throw mantis::runtime_error(name.toStdString() + ": channels must be whole numbers, i.e. 0 or 0,1");
        }
        options.channels = *channels;
        options.freq = to_number(fields.freq->text(), name + ": frequency");
        options.rate = to_number(fields.rate->text(), name + ": rate");
        options.gain = to_number(fields.gain->text(), name + ": gain");
    }

    template <typename Options> void mission_dialog::write(const direction_fields& fields, const Options& options) {
        QStringList channels;
        for (const size_t channel : options.channels) {
            channels << QString::number(channel);
        }
        fields.channels->setText(channels.join(","));
        fields.freq->setText(to_qt(engine::format_number(options.freq)));
        fields.rate->setText(to_qt(engine::format_number(options.rate)));
        fields.gain->setText(to_qt(engine::format_number(options.gain)));
    }

    engine::mission mission_dialog::get_mission() const {
        engine::mission mission{.name = this->name->text().trimmed().toStdString(),
                                .sdr = this->sdr->currentData().toString().toStdString(),
                                .rx = {},
                                .tx = {}};
        if (this->rx.box->isChecked()) {
            auto& options = mission.rx.emplace();
            read(this->rx, options);
            options.filename = this->rx_file->get_path();
            if (this->has_limit->isChecked()) {
                const double bytes = to_number(this->limit->text(), "Receive: max size");
                if (bytes < 0 || bytes > 1e18) {
                    throw mantis::runtime_error("Receive: max size must be positive, i.e. 10G");
                }
                options.max_bytes = static_cast<uint64_t>(bytes);
            }
        }
        if (this->tx.box->isChecked()) {
            auto& options = mission.tx.emplace();
            read(this->tx, options);
            options.cw = this->tx_source->currentIndex() == 1;
            if (!options.cw) {
                options.filename = this->tx_file->get_path();
                options.repeat = this->repeat->isChecked();
            }
        }
        return mission;
    }

    void mission_dialog::set_mission(const engine::mission& mission) {
        this->name->setText(to_qt(mission.name));
        this->refresh_sdrs(mission.sdr);

        const auto rx_options = mission.rx.value_or(engine::rx_options{});
        write(this->rx, rx_options);
        this->rx_file->set_path(rx_options.filename);
        this->has_limit->setChecked(rx_options.max_bytes.has_value());
        this->limit->setEnabled(rx_options.max_bytes.has_value());
        this->limit->setText(
            to_qt(engine::format_number(static_cast<double>(rx_options.max_bytes.value_or(DEFAULT_LIMIT)))));
        this->rx.box->setChecked(mission.rx.has_value());

        const auto tx_options = mission.tx.value_or(engine::tx_options{});
        write(this->tx, tx_options);
        this->tx_source->setCurrentIndex(tx_options.cw ? 1 : 0);
        this->tx_file->set_path(tx_options.filename);
        this->repeat->setChecked(tx_options.repeat);
        this->tx.box->setChecked(mission.tx.has_value());
    }

    void mission_dialog::accept() {
        try {
            this->manager.set_mission(this->old_name, this->get_mission());
        } catch (const std::exception& e) {
            this->error->setText(to_qt(e.what()));
            return;
        }
        QDialog::accept();
    }
} // namespace mantis::app
