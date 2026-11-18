# CustusX release notes — draft for the next release

_Changes since v26.09. The version (v26.11 or v26.12) is not decided yet: rename this file to `release_notes_vYY.MM.md` before the first release candidate is tagged ([CustusX#75](https://gitlab.sintef.no/custusx/custusx/-/issues/75))._

<!-- To check before the release:
- CustusX#72 and CustusX#73 were added before their branches were merged: remove their rows if they miss the release.
- CustusX#711/#712 in the commits are CustusS issues (CustusX issues are numbered far lower); check the links.
- CustusX#30: the NDI tracking plugin is now open source and built by default. Check tracking in the open-source build on Ubuntu 24.04, and remove the known issue if it works.
-->

## New Features

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#55](https://gitlab.sintef.no/custusx/custusx/-/issues/55) | NDI tracking in CustusX | NDI tracking (Aurora and Polaris) is now part of CustusX. It tracks at the full frame rate (Polaris at 60 Hz), handles tools added or removed while tracking, shows an orange tool status when a position may be inaccurate, warns about a Polaris sphere hidden from the start, and doesn't connect to a device that another application uses. The Ubuntu install script sets up USB access to NDI devices ([CustusX#61](https://gitlab.sintef.no/custusx/custusx/-/issues/61)). |
| [CustusX#55](https://gitlab.sintef.no/custusx/custusx/-/issues/55) | Tracking Test widget | A new Tracking Test widget (Window, Debugging) records tool positions to a CSV file and compares tracking systems, with its own user manual page. |
| [CustusX#65](https://gitlab.sintef.no/custusx/custusx/-/issues/65) | Timestamps closer to acquisition | Tracking positions and video frames are timestamped closer to the time they were acquired, instead of when they reached CustusX. NDI and IGSTK use the device's frame counter, and OpenIGTLink follows the sender's clock. |
| [CustusX#67](https://gitlab.sintef.no/custusx/custusx/-/issues/67) | OpenIGTLink tool status | OpenIGTLink tools show inaccurate positions in orange and are hidden at once when they are missing, as NDI tools. A missing reference also hides the tools positioned relative to it. |
| [CustusS#715](https://gitlab.sintef.no/custusx/custuss/-/issues/715) | US Reconstruction tabs | The US Reconstruction widget has tabs, with outputs and settings from plugins. The recording selector and the outputs are disabled while a reconstruction runs. |
| [CustusS#711](https://gitlab.sintef.no/custusx/custuss/-/issues/711) | Flip images L/R | US images can be flipped laterally before reconstruction ("Flip images L/R"). The option is off for a new recording and isn't saved. |
| [CustusS#712](https://gitlab.sintef.no/custusx/custuss/-/issues/712) | Reconstruction lag and position filter | The reconstruction can estimate and apply the time lag between tracking and video, and the position filter can be Off, Moving average or Holt. The Select data dialog starts in the US_Acq folder of the active patient. |
| [CustusX#70](https://gitlab.sintef.no/custusx/custusx/-/issues/70) | Data added without a patient | CustusX warns when data is stored without a patient, offers to save it as a patient when quitting, and New Patient keeps the data. |
| [CustusX#66](https://gitlab.sintef.no/custusx/custusx/-/issues/66) | Self-contained US acquisitions | US acquisitions also save the probe calibration, the tool ids and the patient registration, so they can be used without the patient they were recorded in. |
| [CustusX#69](https://gitlab.sintef.no/custusx/custusx/-/issues/69) | Partial US recordings | A US recording that can't be saved completely is saved as a partial recording that can still be loaded, and saving no longer crashes when the file manager plugin isn't loaded. |
| [CustusX#62](https://gitlab.sintef.no/custusx/custusx/-/issues/62) | Help widget | The help button toggles the help widget, and the help follows the active widget. |
| [CustusX#73](https://gitlab.sintef.no/custusx/custusx/-/issues/73) | OpenIGTLink video at 45 fps | OpenIGTLink video at 45 fps is no longer reduced to about 18 fps: received images are kept until CustusX reads them, instead of being replaced while the views render. |
| [CustusX#54](https://gitlab.sintef.no/custusx/custusx/-/issues/54) | No ITK dependency | CustusX is built without ITK. The threshold, dilation, connected threshold, smoothing and centerline filters and the centerline registration use VTK and Eigen instead. Results can differ slightly: smoothing is not identical, dilation of a non-binary image gives a 0/1 image, connected threshold reports an error for a seed outside the image, and registered positions differ by up to 0.03 mm. |

## Bugfixes

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#72](https://gitlab.sintef.no/custusx/custusx/-/issues/72) | Manual registration freeze and history | Manual image registration could freeze CustusX, and added a registration and saved the patient for every small change. It now adds one registration each time the widget is used, and saves the patient after a short pause. |
| [CustusX#65](https://gitlab.sintef.no/custusx/custusx/-/issues/65) | 2D video stream | A video stream is shown on top of a volume in a 2D view again, and also after the video connection is restarted. Showing the probe image in 2D views uses less CPU. |
| [CustusX#71](https://gitlab.sintef.no/custusx/custusx/-/issues/71) | Holes in color US streams | Color pixels in a US stream are no longer shown as transparent or black in 2D views. |
| [CustusX#60](https://gitlab.sintef.no/custusx/custusx/-/issues/60) | Airway branch tree | Small spurs and loose fragments in an airway centerline no longer become extra branches and generations. Branch numbers and generations can therefore differ from earlier versions for the same patient. |
| [CustusX#58](https://gitlab.sintef.no/custusx/custusx/-/issues/58) | Script filter crash | A script filter (e.g. TotalSegmentator) no longer crashes when its Python environment has to be created. |
| [CustusX#63](https://gitlab.sintef.no/custusx/custusx/-/issues/63) | DICOM import table | The last row of the import series table is no longer hidden behind the horizontal scrollbar. |
| [CustusS#711](https://gitlab.sintef.no/custusx/custuss/-/issues/711) | File dialogs on macOS | File dialogs open on macOS again, e.g. Select data in US Reconstruction. |
| [CustusX#37](https://gitlab.sintef.no/custusx/custusx/-/issues/37) | OpenIGTLink disconnect hang | Stopping an OpenIGTLink connection no longer hangs CustusX. |
| [CustusX#52](https://gitlab.sintef.no/custusx/custusx/-/issues/52) | Tracking hardware at shutdown | Tracking hardware is stopped properly when CustusX shuts down. |

## Changed

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#55](https://gitlab.sintef.no/custusx/custusx/-/issues/55) | SW Polaris tools removed | The SW reference frame, pointer and probe frames, and the tool configuration using them, are no longer shipped with CustusX. |

## Known Issues

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#30](https://gitlab.sintef.no/custusx/custusx/-/issues/30) | Tracking on Ubuntu 24.04 | Tracking hardware support is not available in the open-source CustusX build on Ubuntu 24.04. |
| [CustusX#42](https://gitlab.sintef.no/custusx/custusx/-/issues/42) | Windows testing coverage | The Windows build has not been as thoroughly tested and verified as the Ubuntu builds. Ubuntu remains the primary, best-tested platform. |
