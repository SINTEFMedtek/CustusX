Browsing Widgets {#browsing_widgets}
===========================================================

[TOC]

\addindex frame_tree_widget
Frame Tree Widget {#browsing_widgets_frame_tree}
===========================================================

Lets you look at the frame dependencies between different data.



\addindex BrowserWidget
Browser Widget {#browsing_widgets_browser}
===========================================================

Lists the tools, data, coordinate spaces and view groups in one tree. Select an item to show its
properties next to the tree. When the widget is taller than it is wide, the properties are shown
below the tree instead.

The columns V0, V1, ... show whether an item is visible in that view group. The active view group
is shown in bold. Several items can be selected at once with Ctrl or Shift.

Shortcuts for showing and hiding the selected items:

- **Double-click** an item to show/hide it in the active view group.
- **Space** shows/hides the selected items in the active view group.
- **A number key** shows/hides the selected items in the view group with that number.
- **Right-click** for a menu with the same choices for each view group.

If some of the selected items are hidden, the shortcut shows all of them. Otherwise it hides them.

The right-click menu also sets how the items are grouped (by type, or by coordinate space),
which item types are listed, and which columns are shown. The same settings are found in the
toolbar that opens with the small button at the top of the widget.


\addindex registration_history_widget
Registration History Widget {#browsing_widgets_registration_history}
===========================================================

Use the registration history to rewind the system to previous time. When history is rewinded, 
all registrations performed after the active time is ignored by the system.

> **NB:** While a previous time is active, *no new registrations or adding of data* should be performed. 
> This will lead to undefined behaviour!



\addindex plugin_framework_widget
Plugin Framework Widget {#browsing_widgets_plugin_framework}
===========================================================

Lists all plugins and gives the option to install/start/stop/investigate them.
> Use the fast forward button to start the plugin and activate it directly.
