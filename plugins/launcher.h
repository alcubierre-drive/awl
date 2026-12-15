#pragma once

/**
 * The application launcher, in place of fuzzel: one of awl's popups
 * (awl_window.h) with the keyboard (:c:member:`~awl_host_t.window_set_key`), shown by the
 * launcher action (:c:func:`awl_launcher_toggle`). It lists the
 * applications of the .desktop files in $XDG_DATA_HOME/applications and
 * each of $XDG_DATA_DIRS' (the Desktop Entry Specification: the first file
 * of an id wins, Hidden ones mask the id, NoDisplay, OnlyShowIn/NotShowIn
 * and TryExec heeded), matched with fuzzy.h against Name, GenericName,
 * Keywords and the command's name, ranked with how often and how recently
 * each was launched ($XDG_STATE_HOME/awl/launcher), which alone orders them
 * for an empty query.
 *
 * Two threads, like the desktop file list (plugins_desktop_panel.c): an
 * index thread reads the directories (again on inotify's word, so opening
 * is instant), the launch counts, and the icons the main thread asks for
 * (looked up and decoded at the size shown), since the main thread never
 * touches the file system. The window and the matching are the main
 * thread's.
 *
 * A second mode, run (:c:enumerator:`AWL_LAUNCHER_RUN`, like dmenu_run): it lists the
 * executables in $PATH and the command lines run before
 * ($XDG_STATE_HOME/awl/run, the most used :c:enumerator:`MAX_HISTORY` of them), matched
 * and ranked the same way, and runs one with /bin/sh -c. Return runs the
 * chosen one (the query as typed if nothing matched), Shift+Return the
 * query as typed, Ctrl with either in the terminal; Tab puts the chosen one
 * into the query, to add arguments. The other mode's action switches over
 * while it is open, its own closes it.
 *
 * Two layouts (:c:enum:`awl_launcher_layout`, the launcher action's): a box with the query
 * above a list of results, or a strip over the bar with the results in a
 * row beside the query (like awesome's menubar), paged so that the chosen
 * one is shown. Another layout's action switches over while it is open,
 * the query kept.
 *
 * Keys: typing edits the query (BackSpace, Ctrl+W a word, Ctrl+U all of
 * it); Up/Down, Tab/Shift+Tab (but run's Tab), Ctrl+P/Ctrl+N and Page
 * Up/Down move, so do
 * Left/Right in the strip;
 * Return launches, Escape closes. Keys it doesn't take go to awl's
 * bindings, so the launcher's own closes it again. The pointer chooses,
 * clicks launch, the wheel scrolls; a press elsewhere closes it.
 *
 * All of its functions are the main thread's.
 */

#include "handles.h"

/** :c:func:`awl_launcher_toggle`'s modes: the applications, or $PATH and the
 * command lines run before; the launcher action's :c:member:`arg->i <Arg.i>`
 * is one of them or'd with an :c:enum:`awl_launcher_layout` */
enum awl_launcher_mode {
    /** the applications */
    AWL_LAUNCHER_APPS = 0,
    /** $PATH and the command lines run before */
    AWL_LAUNCHER_RUN = 1 << 0,
};
/** :c:func:`awl_launcher_toggle`'s layouts, bits of their own next to
 * :c:enum:`awl_launcher_mode`'s */
enum awl_launcher_layout {
    /** a box: the query above a list of results
     * (:c:member:`awl_plugin_config_t.launcher`'s rows, width, at, dy) */
    AWL_LAUNCHER_LIST = 0,
    /** a strip as high as the bar, the results beside the query in a row
     * (as awesome's menubar; the launcher's input_width, strip_at) */
    AWL_LAUNCHER_BAR = 1 << 1,
};

/** the launcher's state, and its index thread; NULL if out of memory,
 * which :c:func:`awl_launcher_toggle` takes as a no-op */
awl_launcher_t* awl_launcher_start( awl_plugin_data_t* p );
/** closes the launcher, stops its thread, frees la; returns nonzero if the
 * thread had to be left running */
int awl_launcher_stop( awl_launcher_t* la );
/** opens the launcher on the selected monitor in mode
 * (:c:enumerator:`AWL_LAUNCHER_APPS` or :c:enumerator:`AWL_LAUNCHER_RUN`)
 * and layout (:c:enumerator:`AWL_LAUNCHER_LIST` or
 * :c:enumerator:`AWL_LAUNCHER_BAR`); open in another mode or layout, it
 * switches to these, the query kept; open in these, it closes (the launcher
 * action) */
void awl_launcher_toggle( awl_launcher_t* la, int mode, int layout );
