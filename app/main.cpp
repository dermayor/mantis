/**
 * @file
 * @brief mantis-app: a desktop app that saves missions, and runs several of them at once. Everything besides the ui is
 * in engine/
 */
#include "main_window.h"
#include "theme.h"
#include "widgets.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QMessageBox>
#include <cstdlib>
#include <exception>
#include <memory>

int main(int argc, char** argv) {
    QApplication qt(argc, argv);
    QApplication::setApplicationName("Mantis");
    using mantis::app::to_qt;
    mantis::app::apply_theme(mantis::app::load_dark_mode());

    const auto path = mantis::engine::get_missions_path();
    // two apps would overwrite the changes of each other. The lock of one that crashed is ignored
    QDir().mkpath(QFileInfo(to_qt(path)).absolutePath());
    QLockFile lock(to_qt(path) + ".lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QMessageBox::critical(nullptr, "Mantis",
                              lock.error() == QLockFile::LockFailedError
                                  ? "Mantis is already running"
                                  : "Can't write to the folder of " + to_qt(path));
        return EXIT_FAILURE;
    }

    std::unique_ptr<mantis::engine::mission_manager> manager;
    try {
        manager = std::make_unique<mantis::engine::mission_manager>(path);
    } catch (const std::exception& e) {
        QMessageBox::critical(
            nullptr, "Mantis",
            to_qt(e.what()) + "\n\nThe file was left as it is. Fix it, or move it away to start over.");
        return EXIT_FAILURE;
    }

    mantis::app::main_window window(*manager);
    window.show();
    return QApplication::exec(); // the manager stops all missions when it is destroyed, whichever way we got here
}
