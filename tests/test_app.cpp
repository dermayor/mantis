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
#include <QPushButton>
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

//! the color of the state column. Empty if the dot doesn't match its text, or is tinted in a selected row
static std::optional<mission_light> get_light(const main_window& window, const std::string& name) {
    const auto* table = window.findChild<QTableWidget*>();
    for (int row = 0; row < table->rowCount(); row++) {
        const auto* item = table->item(row, 3);
        if (table->item(row, 0)->text().toStdString() != name) {
            continue;
        }
        for (const auto light : {mission_light::RUNNING, mission_light::IDLE, mission_light::FAILED}) {
            const auto get_center = [](const QIcon& icon, QIcon::Mode mode) {
                return icon.pixmap(QSize(16, 16), mode).toImage().pixelColor(8, 8);
            };
            const auto dot = get_center(get_dot(light), QIcon::Normal);
            if (item->foreground().color() == get_text_color(light) && get_center(item->icon(), QIcon::Normal) == dot &&
                get_center(item->icon(), QIcon::Selected) == dot) {
                return light;
            }
        }
    }
    return {};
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
    CHECK(get_state(window, "record") == "IDLE");
    CHECK(get_light(window, "record") == mission_light::IDLE);

    window.select({"record"});
    window.start_selected(); // would overwrite a file, and we say no
    CHECK(questions == 1);
    CHECK_FALSE(manager.is_any_active());
    CHECK(read_file(dir / "record_ch0.fc32") == "old");

    answer = true;
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "record").starts_with("RUNNING (VIRTUAL)"); }));
    CHECK(get_light(window, "record") == mission_light::RUNNING);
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
    REQUIRE(run_until([&]() { return get_state(window, "record").starts_with("STOPPED  00:00:"); }));
    CHECK(get_light(window, "record") == mission_light::IDLE);

    // it wrote these files itself, but they are asked about as well. Once for all missions, and before writing anything
    const auto recorded = read_file(dir / "record_ch0.fc32");
    questions = 0;
    answer = false;
    window.select({"record", "conflict"});
    window.start_selected();
    CHECK(questions == 1);
    CHECK_FALSE(manager.is_any_active());
    CHECK(get_light(window, "record") == mission_light::IDLE);
    CHECK(read_file(dir / "record_ch0.fc32") == recorded);

    answer = true;
    window.select({"conflict"});
    window.start_selected();
    REQUIRE(run_until([&]() { return manager.is_active("conflict"); }));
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

    engine::mission sent{.name = "sent", .sdr = "loop", .rx = {}, .tx = {}};
    sent.tx = {.channels = {1}, .filename = dir / "to_send"};
    write_file(dir / "to_send", std::string(8000, 'a'));
    manager.set_mission("", sent);

    main_window window(manager);
    window.select({"done"});
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "done").starts_with("STOPPED: max size reached"); }));
    CHECK(get_light(window, "done") == mission_light::FAILED);
    window.select({"failing"});
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "failing").starts_with("FAILED: "); }));
    CHECK(get_light(window, "failing") == mission_light::FAILED);
    window.select({"sent"});
    window.start_selected();
    REQUIRE(run_until([&]() { return get_state(window, "sent").starts_with("FINISHED"); }));
    CHECK(get_light(window, "sent") == mission_light::IDLE);
}

//! the button in the row of a mission
static QPushButton& get_button(const main_window& window, const std::string& name) {
    const auto* table = window.findChild<QTableWidget*>();
    for (int row = 0; row < table->rowCount(); row++) {
        if (table->item(row, 0)->text().toStdString() == name) {
            return *dynamic_cast<QPushButton*>(table->cellWidget(row, 4));
        }
    }
    throw std::runtime_error("no such mission");
}

TEST_CASE("app buttons start and stop") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0.fc32", std::string(8000, 'a'));
    write_file(dir / "sdr_rx_channel_1.fc32", std::string(8000, 'a'));
    engine::mission_manager manager(dir / "missions.json");
    auto sdr = make_sdr(dir);
    sdr.type = "virtual"; // a b200 needs both channels in the same mission
    manager.set_sdr("", sdr);
    for (const size_t i : {0, 1}) {
        auto mission = make_mission(dir, i == 0 ? "a" : "b");
        mission.rx->channels = {i};
        mission.rx->max_bytes = {};
        manager.set_mission("", mission);
    }
    main_window window(manager);
    window.set_question([](const QString&, const QString&) { return true; });
    std::vector<std::string> notices;
    window.set_notice([&](const QString&, const QString& text) { notices.push_back(text.toStdString()); });
    const auto trigger = [&](const QString& text) {
        for (auto* action : window.findChildren<QAction*>()) {
            if (action->text() == text) {
                return action->trigger();
            }
        }
        FAIL("no such button");
    };
    const auto is_running = [&](const std::string& name) { return get_light(window, name) == mission_light::RUNNING; };

    const auto get_image = [&](const std::string& name) {
        return get_button(window, name).icon().pixmap(16).toImage();
    };
    const auto start_image = get_image("a");
    CHECK(get_button(window, "a").toolTip() == "Start");
    get_button(window, "a").click();
    REQUIRE(run_until([&]() { return is_running("a"); }));
    CHECK_FALSE(manager.is_active("b"));
    CHECK(notices.empty());
    CHECK(get_button(window, "a").toolTip() == "Stop");
    CHECK(get_button(window, "b").toolTip() == "Start");
    CHECK(get_image("a") != start_image);
    CHECK(get_image("b") == start_image);

    // starting it again only says so. A restart would begin at 0
    REQUIRE(run_until([&]() { return manager.get_stats("a").rx->samples > 100000; }));
    const auto start = manager.get_stats("a").start;
    window.select({"a"});
    window.start_selected(); // F5
    CHECK(notices == std::vector<std::string>{"\"a\" is already running"});
    CHECK(manager.get_stats("a").start == start);
    CHECK(manager.get_stats("a").rx->samples > 100000);

    trigger("Start all");
    CHECK(notices.size() == 2);
    CHECK(notices.back() == "\"a\" is already running");
    REQUIRE(run_until([&]() { return is_running("b"); }));
    CHECK(manager.get_stats("a").start == start);
    trigger("Start all"); // a single notice for both
    CHECK(notices.size() == 3);
    CHECK(notices.back() == "\"a\" is already running\n\"b\" is already running");

    get_button(window, "a").click();
    REQUIRE(run_until([&]() { return get_state(window, "a").starts_with("STOPPED"); }));
    CHECK(manager.is_active("b"));
    CHECK(get_button(window, "a").toolTip() == "Start");
    CHECK(get_button(window, "a").isEnabled());

    // it does what it shows, even if the mission ended and the window doesn't know yet
    manager.stop("b");
    REQUIRE(wait_until([&]() { return !manager.is_active("b"); }));
    get_button(window, "b").click();
    CHECK_FALSE(manager.is_active("b"));
    window.start_all();
    REQUIRE(run_until([&]() { return is_running("a") && is_running("b"); }));
    trigger("Stop all");
    REQUIRE(run_until([&]() { return get_state(window, "b").starts_with("STOPPED"); }));
}

TEST_CASE("app opens with the saved missions, all idle") {
    temp_dir dir;
    use_virtual(dir);
    write_file(dir / "sdr_rx_channel_0.fc32", std::string(8000, 'a'));
    {
        engine::mission_manager manager(dir / "missions.json");
        manager.set_sdr("", make_sdr(dir));
        manager.set_mission("", make_mission(dir, "running"));
        auto failing = make_mission(dir, "failing");
        failing.rx->channels = {1};
        failing.rx->filename = dir / "missing/file";
        manager.set_mission("", failing);
        main_window window(manager);
        window.set_question([](const QString&, const QString&) { return true; });
        window.select({"running", "failing"});
        window.start_selected();
        REQUIRE(run_until([&]() { return get_light(window, "running") == mission_light::RUNNING; }));
        REQUIRE(run_until([&]() { return get_light(window, "failing") == mission_light::FAILED; }));
        QCloseEvent quit;
        QApplication::sendEvent(&window, &quit);
        REQUIRE(quit.isAccepted());
    }

    engine::mission_manager manager(dir / "missions.json");
    main_window window(manager);
    for (const auto* name : {"running", "failing"}) {
        INFO(name);
        CHECK(get_state(window, name) == "IDLE");
        CHECK(get_light(window, name) == mission_light::IDLE);
        REQUIRE(manager.find_mission(name) != nullptr);
    }
    CHECK_FALSE(manager.is_any_active());
    CHECK(manager.find_mission("running")->rx->max_bytes == 20'000'000);
    CHECK(manager.find_mission("failing")->rx->channels == std::vector<size_t>{1});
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
                 {palette.color(QPalette::WindowText), virtual_color(), error_color(), good_color(), idle_color()}) {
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
