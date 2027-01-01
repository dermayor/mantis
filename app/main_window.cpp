#include "main_window.h"
#include "mission_dialog.h"
#include "sdr_dialog.h"
#include "theme.h"
#include "widgets.h"
#include <QAction>
#include <QCloseEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTime>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <algorithm>
#include <exception>
#include <mantis/detail/utilities/prints.h>
#include <ranges>

namespace mantis::app {
    namespace {
        using namespace std::chrono_literals;
        using state = engine::stream_stats::state;

        constexpr auto REFRESH_TIME = 100ms;
        constexpr auto STUCK_TIME = 1s; // without a sample
        constexpr int LOG_LINES = 1000;
        constexpr const char* STOPS = "stops"; // property of a button in the table: whether it stops or starts
        constexpr int LEVEL_FLOOR = -60;       // dBFS

        QString format_time(double seconds) {
            const auto total = static_cast<long long>(seconds);
            const auto two = [](long long value) { return QString("%1").arg(value, 2, 10, QChar('0')); };
            return two(total / 3600) + ":" + two(total / 60 % 60) + ":" + two(total % 60);
        }

        //! short, for values which change all the time
        QString with_unit(double value, const QString& unit) {
            for (const auto& [name, scale] : {std::pair{"T", 1e12}, {"G", 1e9}, {"M", 1e6}, {"k", 1e3}}) {
                if (value >= scale) {
                    return QString::number(value / scale, 'f', 1) + " " + name + unit;
                }
            }
            return QString::number(value, 'f', 0) + " " + unit;
        }

        QString join(const std::vector<size_t>& channels) {
            QStringList parts;
            for (const size_t channel : channels) {
                parts << QString::number(channel);
            }
            return parts.join(",");
        }

        double get_seconds(const engine::stream_stats& stats) {
            if (stats.current == state::IDLE) {
                return stats.seconds;
            }
            return stats.current == state::STARTING || stats.start == std::chrono::steady_clock::time_point{}
                       ? 0
                       : std::chrono::duration<double>(std::chrono::steady_clock::now() - stats.start).count();
        }

        //! i.e. "RX 0,1 + TX 0 (pipe)"
        QString describe_channels(const engine::mission& mission) {
            QStringList parts;
            size_t count = 0;
            if (mission.rx) {
                parts << "RX " + join(mission.rx->channels);
                count += mission.rx->channels.size();
            }
            if (mission.tx) {
                parts << "TX " + join(mission.tx->channels);
                count += mission.tx->channels.size();
            }
            return parts.join(" + ") + (count > 1 ? " (pipe)" : "");
        }

        template <typename Options> QString describe_radio(const Options& options) {
            return QString("Channels %1    Freq %2    Rate %3    Gain %4\n")
                .arg(join(options.channels), to_qt(engine::format_number(options.freq)),
                     to_qt(engine::format_number(options.rate)), to_qt(engine::format_number(options.gain)));
        }

        QString describe(const std::optional<engine::rx_options>& options) {
            if (!options) {
                return "";
            }
            return describe_radio(*options) + "To " + to_qt(options->filename) +
                   (options->max_bytes ? "    Max " + with_unit(static_cast<double>(*options->max_bytes), "B")
                                       : "    No size limit");
        }

        QString describe(const std::optional<engine::tx_options>& options) {
            if (!options) {
                return "";
            }
            return describe_radio(*options) +
                   (options->cw ? "CW" : "From " + to_qt(options->filename) + (options->repeat ? "    Repeats" : ""));
        }
    } // namespace

    direction_view::direction_view(const QString& title, QWidget* parent)
        : QWidget(parent), settings(new QLabel), counters(new QLabel), level(new QProgressBar),
          progress(new QProgressBar) {
        this->settings->setWordWrap(true);
        this->settings->setTextInteractionFlags(Qt::TextSelectableByMouse);
        this->level->setRange(LEVEL_FLOOR, 0);
        this->level->setFormat("");
        this->progress->setRange(0, 1000);

        auto* box = new QGroupBox(title);
        auto* box_layout = new QVBoxLayout(box);
        box_layout->addWidget(this->settings);
        box_layout->addWidget(this->level);
        box_layout->addWidget(this->counters);
        box_layout->addWidget(this->progress);
        box_layout->addStretch();
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(box);
    }

    void direction_view::show_part(const QString& new_settings, const std::optional<engine::part_stats>& stats,
                                   bool active, double seconds) {
        this->setVisible(!new_settings.isEmpty());
        this->settings->setText(new_settings);
        const auto part = stats.value_or(engine::part_stats{});
        const bool has_level = active && part.samples > 0 && !part.finished;
        this->level->setValue(has_level ? std::clamp(static_cast<int>(part.level), LEVEL_FLOOR, 0) : LEVEL_FLOOR);
        this->level->setFormat(has_level ? QString("%1 dBFS").arg(part.level, 0, 'f', 0) : QString(" "));

        QString text;
        if (stats) {
            text = with_unit(static_cast<double>(part.samples), "S") + "    " +
                   with_unit(static_cast<double>(part.bytes), "B") + "    " + format_time(seconds);
            if (part.rate > 0) {
                text += "    " + with_unit(part.rate, "Sps");
            }
            if (part.problems > 0) {
                text += QString("    %1 over/underflows").arg(part.problems);
            }
            if (part.finished) {
                text += "    finished";
            }
        }
        this->counters->setText(text);
        this->progress->setVisible(part.progress.has_value());
        this->progress->setValue(static_cast<int>(part.progress.value_or(0) * 1000));
    }

    main_window::main_window(engine::mission_manager& _manager)
        : manager(_manager), banner(new QLabel("VIRTUAL ONLY: samples go through files and sockets, no radio is used")),
          table(new QTableWidget(0, COLUMN_COUNT)), title(new QLabel), rx(new direction_view("Receive")),
          tx(new direction_view("Transmit")), log(new QPlainTextEdit) {
        this->setWindowTitle("Mantis (virtual SDRs only)");
        this->ask = [this](const QString& question_title, const QString& text) {
            // enter means no, as all of the questions are about losing something
            return QMessageBox::question(this, question_title, text, QMessageBox::Yes | QMessageBox::No,
                                         QMessageBox::No) == QMessageBox::Yes;
        };
        this->tell = [this](const QString& notice_title, const QString& text) {
            QMessageBox::information(this, notice_title, text);
        };

        this->table->setHorizontalHeaderLabels({"Mission", "SDR", "Channels", "State", ""});
        this->table->setSelectionBehavior(QAbstractItemView::SelectRows);
        this->table->setSelectionMode(QAbstractItemView::ExtendedSelection);
        this->table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        this->table->verticalHeader()->hide();
        this->table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        this->table->horizontalHeader()->setSectionResizeMode(STATE, QHeaderView::Stretch);
        this->table->horizontalHeader()->setSectionResizeMode(BUTTON, QHeaderView::Fixed);
        this->table->setColumnWidth(BUTTON, 48);
        this->table->setColumnWidth(NAME, 170);
        this->table->setColumnWidth(SDR, 180);
        this->table->setColumnWidth(CHANNELS, 160);
        connect(this->table, &QTableWidget::itemSelectionChanged, this, [this]() {
            this->update_actions();
            this->show_details();
        });
        connect(this->table, &QTableWidget::itemDoubleClicked, this, [this]() {
            if (this->edit_action->isEnabled()) {
                this->edit(this->get_current(), false);
            }
        });

        set_text_color(this->banner, virtual_color());
        this->title->setWordWrap(true);
        this->log->setReadOnly(true);
        this->log->setMaximumBlockCount(LOG_LINES);

        auto* directions = new QHBoxLayout;
        directions->addWidget(this->rx);
        directions->addWidget(this->tx);
        auto* details = new QWidget;
        auto* details_layout = new QVBoxLayout(details);
        details_layout->setContentsMargins(0, 0, 0, 0);
        details_layout->addWidget(this->title);
        details_layout->addLayout(directions);
        details_layout->addStretch();

        auto* splitter = new QSplitter(Qt::Vertical);
        splitter->addWidget(this->table);
        splitter->addWidget(details);
        splitter->addWidget(this->log);
        splitter->setSizes({260, 200, 110});
        auto* central = new QWidget;
        auto* layout = new QVBoxLayout(central);
        layout->addWidget(this->banner);
        layout->addWidget(splitter, 1);
        this->setCentralWidget(central);
        this->make_actions();

        utils::set_print_handler([this](utils::print_level level, const std::string& text) {
            std::lock_guard guard(this->log_lock);
            this->pending_log.emplace_back(to_qt(text), level == utils::print_level::ERROR);
        });
        auto* timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, &main_window::refresh);
        timer->start(REFRESH_TIME);
        this->rebuild();
        this->resize(960, 680);
    }

    main_window::~main_window() { utils::set_print_handler(nullptr); }

    void main_window::make_actions() {
        auto* bar = this->addToolBar("Missions");
        bar->setMovable(false);
        bar->setContextMenuPolicy(Qt::PreventContextMenu); // it would offer to hide the bar, with no way back
        const auto add = [&](const QString& text, const QKeySequence& key, auto func) {
            auto* action = bar->addAction(text);
            action->setShortcut(key);
            if (!key.isEmpty()) {
                action->setToolTip(text + " (" + key.toString(QKeySequence::NativeText) + ")");
            }
            connect(action, &QAction::triggered, this, func);
            return action;
        };
        add("New", QKeySequence::New, [this]() { this->edit("", false); });
        this->edit_action = add("Edit", {}, [this]() { this->edit(this->get_current(), false); });
        this->copy_action = add("Duplicate", {}, [this]() { this->edit(this->get_current(), true); });
        this->remove_action = add("Delete", QKeySequence::Delete, [this]() { this->remove_selected(); });
        bar->addSeparator();
        this->start_action = add("Start", Qt::Key_F5, [this]() { this->start_selected(); });
        this->stop_action = add("Stop", Qt::Key_F6, [this]() { this->stop_selected(); });
        for (auto* action : {this->start_action, this->stop_action}) { // each row has a button, so only keep the keys
            bar->removeAction(action);
            this->addAction(action);
        }
        this->start_all_action = add("Start all", {}, [this]() { this->start_all(); });
        this->stop_all_action = add("Stop all", {}, [this]() { this->manager.stop_all(); });
        bar->addSeparator();
        add("SDRs...", {}, [this]() {
            sdr_list_dialog(this->manager, this).exec();
            this->rebuild();
        });
        auto* dark = add("Dark mode", {}, [this](bool checked) {
            save_dark_mode(checked);
            this->set_dark_mode(checked);
        });
        dark->setCheckable(true);
        dark->setChecked(load_dark_mode());
    }

    void main_window::set_dark_mode(bool dark) {
        apply_theme(dark);
        set_text_color(this->banner, virtual_color());
        this->rebuild(); // the table has colors of its own. Lines that are already in the log keep theirs
    }

    QPushButton* main_window::make_button(const std::string& name) {
        auto* button = new QPushButton;
        button->setFocusPolicy(Qt::NoFocus); // so that the keys of the table keep working
        connect(button, &QPushButton::clicked, this, [this, name, button]() {
            // do what the button shows: a mission that ended just before the click must not start again
            if (button->property(STOPS).toBool()) {
                this->manager.stop(name);
                this->refresh();
            } else {
                this->start({name});
            }
        });
        return button;
    }

    void main_window::update_button(QPushButton& button, state current) {
        const bool stops = current != state::IDLE;
        button.setEnabled(current != state::STOPPING);
        if (const auto old = button.property(STOPS); old.isValid() && old.toBool() == stops) {
            return;
        }
        button.setProperty(STOPS, stops);
        button.setIcon(stops ? get_stop_icon() : get_start_icon());
        button.setToolTip(stops ? "Stop" : "Start");
        button.setAccessibleName(button.toolTip()); // for screen readers, as it has no text
    }

    void main_window::rebuild() {
        const auto selected = this->get_selected();
        const auto current = this->get_current();
        this->table->setRowCount(0);
        for (const auto& mission : this->manager.get_missions()) {
            const int row = this->table->rowCount();
            this->table->insertRow(row);
            for (int i = 0; i < COLUMN_COUNT; i++) {
                this->table->setItem(row, i, new QTableWidgetItem);
            }
            this->table->item(row, NAME)->setText(to_qt(mission.name));
            this->table->item(row, SDR)->setText("VIRTUAL  " + to_qt(mission.sdr));
            this->table->item(row, SDR)->setForeground(virtual_color());
            this->table->item(row, CHANNELS)->setText(describe_channels(mission));
            this->table->setCellWidget(row, BUTTON, this->make_button(mission.name));
        }
        auto names = selected;
        std::erase(names, current);
        names.push_back(current); // the last one is shown
        this->select(names);
        this->refresh();
        this->update_actions();
    }

    void main_window::select(const std::vector<std::string>& names) {
        this->table->clearSelection();
        for (const auto& name : names) {
            for (int row = 0; row < this->table->rowCount(); row++) {
                if (this->table->item(row, NAME)->text() == to_qt(name)) {
                    this->table->setCurrentCell(row, NAME, QItemSelectionModel::Select | QItemSelectionModel::Rows);
                }
            }
        }
    }

    std::vector<std::string> main_window::get_selected() const {
        std::vector<std::string> names;
        for (const auto& index : this->table->selectionModel()->selectedRows(NAME)) {
            names.push_back(index.data().toString().toStdString());
        }
        return names;
    }

    std::string main_window::get_current() const {
        const auto* item = this->table->item(this->table->currentRow(), NAME);
        return item != nullptr && item->isSelected() ? item->text().toStdString() : "";
    }

    void main_window::edit(const std::string& name, bool copy) {
        mission_dialog dialog(this->manager, name, copy, this);
        const bool accepted = dialog.exec() == QDialog::Accepted;
        this->rebuild(); // even if cancelled, as an SDR may have been added
        if (accepted) {
            this->select({dialog.get_mission().name});
        }
    }

    void main_window::remove_selected() {
        const auto names = this->get_selected();
        QStringList list;
        for (const auto& name : names) {
            list << to_qt(name);
        }
        if (names.empty() ||
            !this->ask("Delete", "Delete these missions? Their files are kept.\n\n" + list.join("\n"))) {
            return;
        }
        for (const auto& name : names) {
            try {
                this->manager.remove_mission(name);
            } catch (const std::exception& e) {
                this->add_log(to_qt(e.what()), error_color());
            }
        }
        this->rebuild();
    }

    void main_window::start_all() {
        std::vector<std::string> names;
        for (const auto& mission : this->manager.get_missions()) {
            names.push_back(mission.name);
        }
        this->start(names);
    }

    void main_window::start(const std::vector<std::string>& all_names) {
        std::vector<std::string> names;
        QStringList active;
        for (const auto& name : all_names) {
            const auto current = this->manager.get_stats(name).current;
            if (current == state::IDLE) {
                names.push_back(name);
            } else {
                active << "\"" + to_qt(name) + "\" is " +
                              (current == state::STOPPING ? "still stopping" : "already running");
            }
        }

        QStringList files;
        for (const auto& name : names) {
            for (const auto& file : this->manager.get_overwritten_files(name)) {
                files << to_qt(file);
            }
        }
        files.removeDuplicates();
        if (!files.isEmpty() &&
            !this->ask("Overwrite", "These files will be overwritten:\n\n" + files.join("\n") + "\n\nStart anyway?")) {
            return;
        }
        for (const auto& name : names) {
            try {
                this->manager.start(name);
                this->movements[name] = {.samples = 0, .last = std::chrono::steady_clock::now()};
                this->add_log("Started \"" + to_qt(name) + "\"");
            } catch (const std::exception& e) {
                this->add_log(to_qt(e.what()), error_color());
            }
        }
        this->refresh();
        if (!active.isEmpty()) {
            this->add_log(active.join(", "));
            this->tell("Already running", active.join("\n"));
        }
    }

    void main_window::stop_selected() {
        for (const auto& name : this->get_selected()) {
            this->manager.stop(name);
        }
    }

    std::pair<QString, mission_light> main_window::describe_state(const std::string& name,
                                                                  const engine::stream_stats& stats) {
        const auto samples = (stats.rx ? stats.rx->samples : 0) + (stats.tx ? stats.tx->samples : 0);
        const auto time = format_time(get_seconds(stats));
        switch (stats.current) {
        case state::STARTING:
            return {"OPENING THE SDR", mission_light::IDLE};
        case state::STOPPING:
            return {"STOPPING", mission_light::IDLE};
        case state::RUNNING: {
            auto& movement = this->movements[name];
            const auto now = std::chrono::steady_clock::now();
            if (movement.samples != samples) {
                movement = {.samples = samples, .last = now};
            }
            if (now - movement.last > STUCK_TIME) {
                return {"WAITING FOR DATA  " + time, mission_light::RUNNING};
            }
            return {"RUNNING (VIRTUAL)  " + time, mission_light::RUNNING};
        }
        case state::IDLE:
            break;
        }
        if (!stats.error.empty()) {
            return {"FAILED: " + to_qt(stats.error), mission_light::FAILED};
        }
        if (!stats.rx && !stats.tx) { // never ran
            return {"IDLE", mission_light::IDLE};
        }
        if (stats.rx &&
            stats.rx->finished) { // receiving only ends by itself at the limit, so later samples are missing
            return {"STOPPED: max size reached  " + time, mission_light::FAILED};
        }
        const bool finished = !stats.rx && stats.tx->finished;
        return {(finished ? "FINISHED  " : "STOPPED  ") + time, mission_light::IDLE};
    }

    void main_window::refresh() {
        std::vector<std::pair<QString, bool>> lines;
        {
            std::lock_guard guard(this->log_lock);
            lines.swap(this->pending_log);
        }
        for (const auto& [text, is_error] : lines) {
            this->add_log(text, is_error ? std::optional(error_color()) : std::nullopt);
        }

        for (int row = 0; row < this->table->rowCount(); row++) {
            const auto name = this->table->item(row, NAME)->text();
            const auto stats = this->manager.get_stats(name.toStdString());
            const auto [text, light] = this->describe_state(name.toStdString(), stats);
            auto* item = this->table->item(row, STATE);
            if (item->text() != text) { // setting it draws the row again
                item->setText(text);
                item->setToolTip(text);
                item->setForeground(get_text_color(light));
                item->setIcon(get_dot(light));
            }
            update_button(*static_cast<QPushButton*>(this->table->cellWidget(row, BUTTON)), stats.current);
            if (stats.current == state::IDLE && this->movements.erase(name.toStdString()) > 0) { // just ended
                this->add_log("\"" + name + "\" " + text,
                              light == mission_light::FAILED ? std::optional(error_color()) : std::nullopt);
            }
        }
        this->show_details();
        this->update_actions();
    }

    void main_window::show_details() {
        const auto name = this->get_current();
        const auto* mission = this->manager.find_mission(name);
        if (mission == nullptr) {
            this->title->setText(this->manager.get_missions().empty() ? "No missions yet, press New to add one"
                                                                      : "Select a mission");
            this->rx->hide();
            this->tx->hide();
            return;
        }
        const auto stats = this->manager.get_stats(name);
        const bool active = stats.current != state::IDLE;
        QString text = to_qt(name) + "  on VIRTUAL SDR " + to_qt(mission->sdr);
        QStringList dead;
        if (!stats.dead_rx.empty()) {
            dead << "RX " + join(stats.dead_rx);
        }
        if (!stats.dead_tx.empty()) {
            dead << "TX " + join(stats.dead_tx);
        }
        if (active && !dead.isEmpty()) {
            text += "\n" + dead.join(", ") + " is dead: this SDR can't run 3 channels, so the 4th is on but unusable";
        }
        this->title->setText(text);
        this->rx->show_part(describe(mission->rx), stats.rx, active, get_seconds(stats));
        this->tx->show_part(describe(mission->tx), stats.tx, active, get_seconds(stats));
    }

    void main_window::update_actions() {
        const auto selected = this->get_selected();
        const auto is_active = [&](const auto& name) { return this->manager.is_active(name); };
        const bool any_active = std::ranges::any_of(selected, is_active);
        this->edit_action->setEnabled(selected.size() == 1 && !any_active);
        this->copy_action->setEnabled(selected.size() == 1);
        this->remove_action->setEnabled(!selected.empty() && !any_active);
        this->start_action->setEnabled(!selected.empty()); // says so if it already runs
        this->stop_action->setEnabled(any_active);
        this->start_all_action->setEnabled(!this->manager.get_missions().empty());
        this->stop_all_action->setEnabled(this->manager.is_any_active());
    }

    void main_window::add_log(const QString& text, const std::optional<QColor>& color) {
        QString line = QTime::currentTime().toString("HH:mm:ss  ").toHtmlEscaped() + text.trimmed().toHtmlEscaped();
        line.replace("\n", "<br>");
        this->log->appendHtml(color ? "<span style='color:" + color->name() + "'>" + line + "</span>" : line);
    }

    void main_window::closeEvent(QCloseEvent* event) {
        if (this->manager.is_any_active() && !this->ask("Quit", "Missions are still running. Stop them and quit?")) {
            event->ignore();
            return;
        }
        this->manager.stop_all();
        event->accept();
    }
} // namespace mantis::app
