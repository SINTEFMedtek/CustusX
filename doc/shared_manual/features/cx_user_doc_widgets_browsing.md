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

Lists the tools, data, coordinate spaces and view groups in one tree. The data are sorted by type
(images, streams, meshes, metrics) and then by name. Select an item to show its properties next to the
tree. When the widget is taller than it is wide, the properties are shown below the tree instead.
Coordinate spaces and groups show a short description.

The columns V0, V1, ... show whether an item is visible in that view group. The active view group
is shown in bold. Several items can be selected at once with Ctrl or Shift.

Shortcuts for showing and hiding the selected items:

- **Double-click** an item to show/hide it in the active view group.
- **Space** shows/hides the selected items in the active view group.
- **A number key** shows/hides the selected items in the view group with that number.

If some of the selected items are hidden, the shortcut shows all of them. Otherwise it hides them.

Right-click for a menu with:

- **Undo**: undo the last show/hide, Set parent or Delete. **Ctrl+Z** does the same while the tree has
  focus. Undo only works until the patient is closed.
- **Show in view group N** for each view group.
- **Set parent**: connect the selected data to another data, so they move together in registrations.
  Data that would create a loop are not offered. A parent that no longer exists is shown as
  *missing* in the parent frame selector, and as its own coordinate space in the tree.
- **Delete...**: remove the selected data from the patient, after a confirmation.

The gear button above the tree opens the Browser settings: group the items by type or by coordinate
space, choose which item types are listed, and which columns are shown.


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
