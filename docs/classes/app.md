# mantis-app

`mantis::app` · [app](../../app) · the desktop app, Linux only. How to use it is in the [README](../../README.md#desktop-app)

| Class              | File                                               | Is                                                                   |
|--------------------|----------------------------------------------------|----------------------------------------------------------------------|
| `main_window`      | [main_window.h](../../app/main_window.h)           | the window: table of missions, details, log                          |
| `direction_view`   | main_window.h                                      | settings and progress of RX or TX, below the table                   |
| `mission_dialog`   | [mission_dialog.h](../../app/mission_dialog.h)     | form for a mission                                                   |
| `sdr_dialog`       | [sdr_dialog.h](../../app/sdr_dialog.h)             | form for a virtual SDR                                               |
| `sdr_list_dialog`  | sdr_dialog.h                                       | list of all SDRs, to add, change and remove them                     |
| `file_field`       | [widgets.h](../../app/widgets.h)                   | text field for a path, with a button                                 |
| `mission_light`    | [theme.h](../../app/theme.h)                       | enum: green, yellow or red                                           |

The app only draws and asks. Missions, files and streaming are the job of the [mission_manager](missions.md), which has no Qt in it. If you
are about to add logic to a window, it probably belongs there.

## Life

`main` creates the `mission_manager` first and the window second, as all windows and dialogs keep a reference to it. A lock file next to the
missions keeps a second app from starting, since they would overwrite each other's changes. Missions stop with the app, and it asks before it
quits while one runs.

## Threads

Everything in here runs on the UI thread. Missions run on threads of their own, and never call the window. Instead a timer calls
`refresh()` ten times per second, which asks the manager for the state of each one. So **don't start a mission and expect a result in
the next line**.

The one exception is the [print handler](utilities.md#prints), which any thread may call. It puts lines into `pending_log`, which has a lock, and
`refresh` moves them to the log.

## Dialogs

`accept()` passes the form to the manager. If that throws, the dialog stays open and shows the message. There are no checks of its own besides
turning text into numbers, so that the rules are only in one place. An empty name makes something new.

Paths are saved as absolute ones, as the app may be started from any folder.

## Colors

`apply_theme` changes the whole app. The functions of `theme.h` return colors with a meaning, such as `virtual_color()`, for the current theme.
They have to be set again after it changes, which `set_dark_mode` of the window does. `base_colors` has the two palettes.

## Testing

`set_question` and `set_notice` replace the message boxes, so that `test_app.cpp` can answer them without a screen. With
`MANTIS_SCREENSHOTS=<folder>` it saves pictures of the windows.

## See also

[missions](missions.md) · [stream](engine_stream.md) · [diagram](../architecture/README.md#desktop-app)
