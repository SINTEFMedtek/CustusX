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

Lists the patient's data, the tools, the view groups and a few tools for working with them in one tree:

- **Reference space** holds the data. Under each item, the data without children of their own come first, then the data with children, each sorted by type (images, streams, meshes, metrics) and then by name.
  Data with a parent frame are shown under their parent, so you see which data move together in
  registrations. A live stream is shown under its probe. A parent frame that no longer exists is shown
  as *Missing parent*. **Patient reference** holds the tracked tools.
- **View groups** has camera controls, and each view group has its own properties.
- **Metric tools** adds new metrics, and **Console** shows the log. **Clippers**, for managing the
  clippers, is hidden by default and can be turned on in the Browser settings.

The Browser replaces the Volume, Slice, Mesh, Stream and Tool Properties widgets, the Eraser,
Metrics, Navigation, Clipper, Console and Frame Tree widgets, so these are no longer listed in the Window menu.
The workflow steps that used them show the Browser instead. **Extra Console** is still in the Window
menu for a console that is always visible.

Select an item to show its properties next to the tree. When the widget is taller than it is wide, the
properties are shown below the tree instead. Images have an **Erase** tab under 3D.

The columns V0, V1, ... show whether an item is visible in that view group. The active view group
is shown in bold, and clicking a column header makes that view group active. Clicking in a view also
changes the active view group. Showing data in an empty view group fits the 3D view to it. The tool,
and with it the 2D views, stays where it is when it is inside the data shown in that view group, and
else moves to the center of that data. When the view group already shows data, the zoom and
position are kept.

Click the color square of a mesh or metric to change its color.

The color square of a tool shows its tracking status: green when it is tracked, orange when the
position may be inaccurate (for example outside the tracking volume), red when it is not visible and
gray when it is not initialized. Select the tool to see the reason.

The active data of each type, like the active image and the active mesh, are shown in bold. These are
the data the image and mesh properties work on. Select an item in the tree to make it active. Several items can be selected at once with Ctrl or Shift.

Shortcuts for showing and hiding the selected items:

- **Double-click** an item to show/hide it in the active view group.
- **Space** shows/hides the selected items in the active view group.
- **A number key** shows/hides the selected items in the view group with that number.

If some of the selected items are hidden, the shortcut shows all of them. Otherwise it hides them.

Press **Ctrl+B** anywhere in the application, for example after working in a view, to move the
keyboard focus back to the Browser.

Right-click for a menu with:

- **Undo**: undo the last show/hide, color change, Set parent or Delete. **Ctrl+Z** does the same while the tree has
  focus. Undo only works until the patient is closed, and only the last Delete can be undone.
- **Show in view group N** for each view group.
- **Set parent**: connect the selected data to another data, so they move together in registrations.
  Data that would create a loop are not offered. A parent that no longer exists is shown as
  *missing* in the parent frame selector, and as its own coordinate space in the tree.
- **Delete...**: remove the selected data from the patient, after a confirmation.

The gear button above the tree opens the Browser settings: choose which item types are listed,
which columns are shown, and whether the names of the data are shown in the views (the same as
Show Data Text in the preferences).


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
