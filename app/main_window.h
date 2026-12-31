#pragma once

#include "../engine/missions.h"
#include "theme.h"
#include <QMainWindow>
#include <chrono>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

class QAction;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QProgressBar;
class QTableWidget;

namespace mantis::app {
    //! settings and progress of one direction of a mission
    class direction_view : public QWidget {
      public:
        explicit direction_view(const QString& title, QWidget* parent = nullptr);

        //! show what a mission does in this direction. stats is nullopt if it didn't run yet
        void show_part(const QString& settings, const std::optional<engine::part_stats>& stats, bool active,
                       double seconds);

      private:
        QLabel* settings;
        QLabel* counters;
        QProgressBar* level;    // dBFS
        QProgressBar* progress; // hidden unless there is an end
    };

    /**
     * @brief the only window of mantis-app: a table of all missions, details of the current one, and a log.
     *
     * Missions run on threads of their own, a timer polls how they are doing. Everything else is on the ui thread.
     */
    class main_window : public QMainWindow {
      public:
        //! asks the user a yes or no question. title, text
        using question = std::function<bool(const QString&, const QString&)>;

        //! tells the user something that they have to confirm. title, text
        using notice = std::function<void(const QString&, const QString&)>;

        //! @param manager must outlive the window
        explicit main_window(engine::mission_manager& manager);
        ~main_window() override;
        main_window(const main_window&) = delete;
        main_window& operator=(const main_window&) = delete;

        //! replace the message boxes which ask something, for tests
        void set_question(question new_question) { this->ask = std::move(new_question); }

        //! replace the message boxes which only tell something, for tests
        void set_notice(notice new_notice) { this->tell = std::move(new_notice); }

        //! select missions by name, those that don't exist are ignored. The last one is shown
        void select(const std::vector<std::string>& names);

        /**
         * @brief start missions, after asking once whether existing files may be overwritten. If not, none of them
         * starts
         *
         * Those that already run are left alone, and named in a single notice once the others were started.
         */
        void start(const std::vector<std::string>& names);
        //! F5
        void start_selected() { this->start(this->get_selected()); }
        //! same as start for all missions, also those that conflict: the log says why one of them didn't start
        void start_all();
        //! F6. Doesn't wait for them to end, the table shows once they did
        void stop_selected();
        //! update everything that changes while missions run, called by the timer
        void refresh();
        //! change the colors of the whole app
        void set_dark_mode(bool dark);
        //! show the missions of the manager, after one was added, changed or removed
        void rebuild();

      protected:
        //! missions stop along with the app, so ask first if any is running
        void closeEvent(QCloseEvent* event) override;

      private:
        //! columns of the table
        enum column { NAME, SDR, CHANNELS, STATE, BUTTON, COLUMN_COUNT };

        //! when samples of a mission last moved, to notice when it is stuck
        struct movement {
            uint64_t samples = 0;
            std::chrono::steady_clock::time_point last;
        };

        //! fill the toolbar, and set the keys
        void make_actions();
        //! the button in a row of the table, which either starts or stops the mission
        QPushButton* make_button(const std::string& name);
        //! make it show what it does now
        static void update_button(QPushButton& button, engine::stream_stats::state current);
        //! names of all selected missions, in no particular order
        [[nodiscard]] std::vector<std::string> get_selected() const;
        //! name of the mission whose details are shown, empty if there is none
        [[nodiscard]] std::string get_current() const;
        //! open the form for a mission, see mission_dialog for the parameters
        void edit(const std::string& name, bool copy);
        //! asks first. The files of the missions are kept
        void remove_selected();
        //! add a line to the log. Not thread safe, see pending_log
        void add_log(const QString& text, const std::optional<QColor>& color = {});
        //! show the settings and progress of the current mission below the table
        void show_details();
        //! text for the state column, and its color
        std::pair<QString, mission_light> describe_state(const std::string& name, const engine::stream_stats& stats);
        //! only enable what can be done with the selected missions
        void update_actions();

        engine::mission_manager& manager;
        question ask; // message boxes, unless a test replaced them
        notice tell;

        QAction* edit_action = nullptr;
        QAction* copy_action = nullptr;
        QAction* remove_action = nullptr;
        QAction* start_action = nullptr;
        QAction* stop_action = nullptr;
        QAction* start_all_action = nullptr;
        QAction* stop_all_action = nullptr;
        QLabel* banner; // says that nothing is real
        QTableWidget* table;
        QLabel* title; // of the details: mission, SDR, and dead channels
        direction_view* rx;
        direction_view* tx;
        QPlainTextEdit* log; // what happened since the app was opened, isn't saved

        std::map<std::string, movement> movements; // of running missions

        std::mutex log_lock; // guards pending_log
        std::vector<std::pair<QString, bool>>
            pending_log; // printed by mantis from any thread, and whether it's an error
    };
} // namespace mantis::app
