#include "../app/main_window.h"
#include "../app/mission_dialog.h"
#include "../app/sdr_dialog.h"
#include "../app/theme.h"
#include "../app/widgets.h"
#include "test_utils.h"
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QLabel>
#include <QSettings>
#include <QTableWidget>
#include <QTest>
#include <algorithm>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/mantis.h>

using namespace mantis;
using namespace mantis::app;

//! wait up to 5 seconds while the ui keeps running. returns whether the condition was met
template <typename Condition> static bool run_until(Condition condition) { return QTest::qWaitFor(condition, 5000); }

static engine::virtual_sdr make_sdr(const temp_dir& dir) {
    return {.name = "loop", .type = "b200", .tx_channels = 2, .rx_channels = 2, .filename = dir / "sdr.fc32"};
}

static engine::mission make_mission(const temp_dir& dir, const std::string& name) {
    engine::mission mission{.name = name, .sdr = "loop", .rx = {}, .tx = {}};
    mission.rx = {
        .channels = {0}, .freq = 2.4e9, .gain = -3, .filename = dir / (name + ".fc32"), .max_bytes = 20'000'000};
    return mission;
}

//! what the state column says about a mission
static std::string get_state(const main_window& window, const std::string& name) {
    const auto* table = window.findChild<QTableWidget*>();
    for (int row = 0; row < table->rowCount(); row++) {
        if (table->item(row, 0)->text().toStdString() == name) {
            return table->item(row, 3)->text().toStdString();
        }
    }
    return "missing";
}

//! save a picture for a person to look at, if MANTIS_SCREENSHOTS is the folder to put it in
static void take_picture(QWidget& widget, const std::string& name) {
    if (const char* dir = std::getenv("MANTIS_SCREENSHOTS"); dir != nullptr) {
        widget.show();
        QTest::qWait(300);
        CHECK(widget.grab().save(to_qt(std::string(dir) + "/" + name + ".png")));
    }
}

TEST_CASE("app dialogs keep everything about a mission") {
    temp_dir dir;
    use_virtual(dir);
    engine::mission_manager manager(dir / "missions.json");

    sdr_dialog new_sdr(manager, "");
    new_sdr.accept(); // incomplete, so nothing happens
    CHECK(manager.get_sdrs().empty());
    new_sdr.set_sdr(make_sdr(dir));
    CHECK(new_sdr.get_sdr() == [&]() {
        auto expected = make_sdr(dir);
        expected.port = new_sdr.get_sdr().port; // not used by files
        return expected;
    }());
    take_picture(new_sdr, "sdr");
    new_sdr.accept();
    REQUIRE(manager.get_sdrs().size() == 1);

    const engine::virtual_sdr socket{.name = "socket", .host = "10.0.0.1", .port = 1234, .udp = true};
    sdr_dialog socket_dialog(manager, "");
    socket_dialog.set_sdr(socket);
    CHECK(socket_dialog.get_sdr() == socket);

    auto mission = make_mission(dir, "a");
    mission.tx = {
        .channels = {1, 0}, .freq = 433.92e6, .rate = 2e6, .gain = 5.5, .filename = dir / "b", .repeat = true};
    mission_dialog dialog(manager, "");
    dialog.accept(); // has no name or file yet
    CHECK(manager.get_missions().empty());
    dialog.set_mission(mission);
    take_picture(dialog, "mission");
    dialog.accept();
    REQUIRE(manager.get_missions().size() == 1);
    const auto text = engine::dump_missions({.sdrs = {}, .missions = {mission}});
    CHECK(engine::dump_missions({.sdrs = {}, .missions = manager.get_missions()}) == text);

    mission_dialog copy(manager, "a", true);
    copy.accept();
    REQUIRE(manager.get_missions().size() == 2);
    CHECK(manager.get_missions()[1].name == "a copy");

    // turning the limit off, and cw instead of a file
    mission.rx->max_bytes.reset();
    mission.tx->cw = true;
    mission_dialog edit(manager, "a");
    edit.set_mission(mission);
    edit.accept();
    CHECK_FALSE(manager.find_mission("a")->rx->max_bytes.has_value());
    CHECK(manager.find_mission("a")->tx->cw);
}

TEST_CASE("app runs missions") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0.fc32", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1.fc32", std::string(8000, 'a'));
    engine::mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir));
    auto mission = make_mission(dir, "record");
    mission.rx->channels = {0, 1};
    mission.tx = {.channels = {0}, .rate = 1e6, .filename = "", .cw = true};
    manager.set_mission("", mission);
    auto conflicting = make_mission(dir, "conflict");
    manager.set_mission("", conflicting);
    write_file(dir / "record_ch0.fc32", "old");

    main_window window(manager);
    int questions = 0;
    bool answer = false;
    window.set_question([&](const QString&, const QString&) {
        questions++;
        return answer;
    });
    CHECK(get_state(window, "record") == "stopped");

    window.select({"record"});
    window.start_selected(); // would overwrite a file, and we say no
    CHECK(questions == 1);
    CHECK_FALSE(manager.is_any_active());
    CHECK(read_file(dir / "record_ch0.fc32") == "old");

    answer = true;
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "record").starts_with("RUNNING (VIRTUAL)"); }));
    REQUIRE(run_until([&]() { return manager.get_stats("record").rx->samples > 100000; }));
    window.refresh();
    bool shows_dead = false;
    for (const auto* label : window.findChildren<QLabel*>()) {
        shows_dead |= label->text().contains("TX 1 is dead");
    }
    CHECK(shows_dead);

    window.select({"conflict"});
    window.start_selected();
    CHECK_FALSE(manager.is_active("conflict"));
    window.select({"record"});
    take_picture(window, "main");

    // quitting asks, and can be cancelled
    answer = false;
    QCloseEvent close;
    QApplication::sendEvent(&window, &close);
    CHECK_FALSE(close.isAccepted());
    CHECK(manager.is_active("record"));

    window.stop_selected();
    REQUIRE(run_until([&]() { return get_state(window, "record").starts_with("stopped  00:00:"); }));
    window.select({"conflict"});
    window.start_selected();
    REQUIRE(run_until([&]() { return manager.is_active("conflict"); }));
    answer = true;
    QCloseEvent quit;
    QApplication::sendEvent(&window, &quit);
    CHECK(quit.isAccepted());
    CHECK(run_until([&]() { return !manager.is_any_active(); }));
}

TEST_CASE("app shows how missions end") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0.fc32", std::string(8000, 'a'));
    engine::mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir));
    auto done = make_mission(dir, "done");
    done.rx->max_bytes = 8000;
    manager.set_mission("", done);
    auto failing = make_mission(dir, "failing");
    failing.rx->filename = dir / "missing/file";
    manager.set_mission("", failing);

    main_window window(manager);
    window.select({"done"});
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "done").starts_with("finished"); }));
    window.select({"failing"});
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "failing").starts_with("failed: "); }));
}

//! how well text can be read, 1 to 21. 4.5 is what the accessibility guidelines ask for
static double get_contrast(const QColor& a, const QColor& b) {
    const auto luminance = [](const QColor& color) {
        const auto linear = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
        return 0.2126 * linear(color.redF()) + 0.7152 * linear(color.greenF()) + 0.0722 * linear(color.blueF());
    };
    const auto [low, high] = std::minmax({luminance(a), luminance(b)});
    return (high + 0.05) / (low + 0.05);
}

TEST_CASE("app dark mode") {
    temp_dir dir;
    use_virtual(dir);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, to_qt(dir / "settings"));
    engine::mission_manager manager(dir / "missions.json");
    manager.set_sdr("", make_sdr(dir));
    manager.set_mission("", make_mission(dir, "a"));
    apply_theme(load_dark_mode());
    CHECK_FALSE(load_dark_mode()); // there is no desktop to take it from

    const auto find_action = [](const main_window& window) {
        for (auto* action : window.findChildren<QAction*>()) {
            if (action->text() == "Dark mode") {
                return action;
            }
        }
        throw std::runtime_error("no dark mode");
    };
    main_window window(manager);
    auto* action = find_action(window);
    for (const bool dark : {true, false, true}) {
        action->trigger();
        CHECK(action->isChecked() == dark);
        CHECK(load_dark_mode() == dark);
        const auto palette = QApplication::palette();
        CHECK((palette.color(QPalette::Window).lightness() < 128) == dark);
        for (const auto role : {QPalette::Window, QPalette::Base}) {
            const auto background = palette.color(role);
            for (const auto& text :
                 {palette.color(QPalette::WindowText), virtual_color(), error_color(), good_color()}) {
                INFO(text.name().toStdString() << " on " << background.name().toStdString());
                CHECK(get_contrast(text, background) >= 4.5);
            }
        }
        CHECK(window.findChild<QTableWidget*>()->item(0, 1)->foreground().color() == virtual_color());
    }
    CHECK(find_action(main_window(manager))->isChecked()); // remembered
    take_picture(window, "dark");
}

TEST_CASE("app paths and numbers") {
    CHECK(to_absolute("").empty());
    CHECK(to_absolute(" /a/./b ") == "/a/b");
    CHECK(to_absolute("~/x") == std::string(std::getenv("HOME")) + "/x");
    CHECK(to_absolute("x").starts_with("/"));
    CHECK(to_number("-3.5", "") == -3.5);
    CHECK(to_number("2.4G", "") == 2.4e9);
    CHECK_THROWS_AS(to_number("abc", "Gain"), mantis::runtime_error);
}

int main(int argc, char** argv) {
    setenv("QT_QPA_PLATFORM", "offscreen", 0); // there may be no screen
    QApplication qt(argc, argv);
    return Catch::Session().run(argc, argv);
}
