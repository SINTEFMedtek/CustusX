# CustusX release notes — v26.12

_Changes since v26.09_

NDI tracking (Aurora and Polaris) is now part of CustusX, and CustusX is released for Ubuntu 20.04 again.

## New Features

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#55](https://gitlab.sintef.no/custusx/custusx/-/issues/55) | NDI tracking in CustusX | NDI tracking (Aurora and Polaris) is now part of CustusX. It tracks at the full frame rate (Polaris at 60 Hz), handles tools added or removed while tracking, shows an orange tool status when a position may be inaccurate, warns about a Polaris sphere hidden from the start, and doesn't connect to a device that another application uses. The Ubuntu install script sets up USB access to NDI devices ([CustusX#61](https://gitlab.sintef.no/custusx/custusx/-/issues/61)). |
| [CustusX#55](https://gitlab.sintef.no/custusx/custusx/-/issues/55) | Tracking Test widget | A new Tracking Test widget (Window, Debugging) records tool positions to a CSV file and compares tracking systems, with its own user manual page. The Laboratory profile has an Aurora tool configuration (LabAuroraTools). |
| [CustusX#65](https://gitlab.sintef.no/custusx/custusx/-/issues/65) | Timestamps closer to acquisition | Tracking positions and video frames are timestamped closer to the time they were acquired, instead of when they reached CustusX. NDI and IGSTK use the device's frame counter, and OpenIGTLink follows the sender's clock. |
| [CustusX#67](https://gitlab.sintef.no/custusx/custusx/-/issues/67) | OpenIGTLink tool status | OpenIGTLink tools show inaccurate positions in orange and are hidden at once when they are missing, as NDI tools. A missing reference also hides the tools positioned relative to it. |
| [CustusS#715](https://gitlab.sintef.no/custusx/custuss/-/issues/715) | US Reconstruction tabs | The US Reconstruction widget has tabs, with outputs and settings from plugins. The recording selector and the outputs are disabled while a reconstruction runs. |
| [CustusS#714](https://gitlab.sintef.no/custusx/custuss/-/issues/714) | Reconstruct in one run | The Reconstruct tab of US Reconstruction creates the 3D US volume, the angio volume and the angio mesh of a recording in one run, and lists the created data with show, color and delete buttons. The angio mesh uses the new Angio mesh threshold setting. |
| [CustusS#711](https://gitlab.sintef.no/custusx/custuss/-/issues/711) | Flip images L/R | US images can be flipped laterally before reconstruction ("Flip images L/R"). The option is off for a new recording and isn't saved. |
| [CustusS#712](https://gitlab.sintef.no/custusx/custuss/-/issues/712) | Reconstruction lag and position filter | The reconstruction can estimate and apply the time lag between tracking and video, and optionally save the processed positions next to the recording (`.tp.corr`, `.tts.corr`). The position filter can be Off, Moving average or Holt. The Select data dialog starts in the US_Acq folder of the active patient. |
| [CustusX#70](https://gitlab.sintef.no/custusx/custusx/-/issues/70) | Data added without a patient | CustusX warns when data is stored without a patient, offers to save it as a patient when quitting, and New Patient keeps the data. |
| [CustusX#66](https://gitlab.sintef.no/custusx/custusx/-/issues/66) | Self-contained US acquisitions | US acquisitions also save the probe calibration, the tool ids and the patient registration, so they can be used without the patient they were recorded in. |
| [CustusX#69](https://gitlab.sintef.no/custusx/custusx/-/issues/69) | Partial US recordings | A US recording that can't be saved completely is saved as a partial recording that can still be loaded. |
| [CustusX#62](https://gitlab.sintef.no/custusx/custusx/-/issues/62) | Help widget | The help button toggles the help widget, and the help follows the active widget. |
| [CustusX#73](https://gitlab.sintef.no/custusx/custusx/-/issues/73) | OpenIGTLink video at 45 fps | OpenIGTLink video at 45 fps is no longer reduced to about 18 fps: received images are kept until CustusX reads them, instead of being replaced while the views render. |
| [CustusX#54](https://gitlab.sintef.no/custusx/custusx/-/issues/54) | No ITK dependency | CustusX is built without ITK. The threshold, dilation, connected threshold, smoothing and centerline filters and the centerline registration use VTK and Eigen instead. Results can differ slightly: smoothing is not identical, dilation of a non-binary image gives a 0/1 image, connected threshold reports an error for a seed outside the image, and registered positions differ by up to 0.03 mm. |
| [CustusX#74](https://gitlab.sintef.no/custusx/custusx/-/issues/74) | Browser | The Browser in Patient Data replaces several widgets, also in the Window menu and the workflow steps. It shows one tree of the coordinate spaces with the data, tools and view groups, with check boxes to show data in each view group, a short right-click menu with Set parent, Delete and Undo, settings behind a gear button, and the properties below the tree, including clippers, metric tools and camera navigation. Ctrl+B moves the focus to the list. Data shown in an empty view group is centered and fitted, while showing more data keeps the tool where it is. Data registered together is listed under "Registered together", with the id of its frame. A clipper in use can be turned off from the Browser. A stream is green in the Browser only while its frames arrive, not just while streaming is on. |
| [CustusX#76](https://gitlab.sintef.no/custusx/custusx/-/issues/76) | DICOM import | DICOM series are read in the background and appear in a sortable list while they are read, with a resizable preview of all slices and progress in the status bar. The recommended series (thin slices, fine pixels, full coverage) are selected, several folders give one parent hierarchy, series in the same frame of reference share a parent, and the Type column shows the modality (CT, MR, PET, US). Image types such as PET and MR T1/T2/FLAIR come from DICOM. Image files that aren't DICOM, like .mhd and .nii, keep the parent chosen in the import widget. Cancel stops the import, and nothing read is imported. The file dialog lists mounted USB drives. The temporary DICOM database is always deleted, also after a crash. |
| [CustusX#76](https://gitlab.sintef.no/custusx/custusx/-/issues/76) | Elastix starts from the lungs | An Elastix registration of two chest CTs, e.g. a whole-body PET CT and a thorax CT, can start by matching their lungs, so CTs that are far apart are registered correctly. If the lung match is unclear, the registration starts from the volume centers, and the log says why. |
| [CustusS#714](https://gitlab.sintef.no/custusx/custuss/-/issues/714) | Mesh parts | A new Parts tab in the mesh properties keeps or removes the connected part of a mesh at a point, clicked on the mesh in the 3D view or at the tool tip. The result is a copy that replaces the mesh in the views, so several parts can be removed one after the other. |
| [CustusS#716](https://gitlab.sintef.no/custusx/custuss/-/issues/716) | Doppler in 8 bit recordings | With 8 bit acquisition data, a US recording is saved in color when the video has colors (e.g. Doppler) inside the probe sector when the recording starts. The log warns when colors appear later in a grayscale recording. |
| [CustusX#78](https://gitlab.sintef.no/custusx/custusx/-/issues/78) | Probe calibration to the array center | A US probe can be calibrated relative to the center of the transducer array instead of the sector origin (`<probe_reference>arrayCenter</probe_reference>` in the tool file), so that the calibration holds when the sector width changes, as on BK scanners. The scanner can send the array center and the radius of the array face as OpenIGTLink metadata, and the sector of steered lines then follows the curved array face. US acquisitions store the reference: CustusX versions from before this release ignore it, and reconstruct such an acquisition about the depth start off along the probe, without an error. |
| [Fraxinus#51](https://gitlab.sintef.no/custusx/fraxinus/-/issues/51) | Endoscopy camera style | A new Endoscopy camera style follows the tool with a 110 degree view angle, and shows the 3D view as a bronchoscope does: through a fisheye lens, lit from the camera with a light that fades with distance ([Fraxinus#56](https://gitlab.sintef.no/custusx/fraxinus/-/issues/56)), and with wet-looking surfaces. Its button replaces Unicam in the camera style toolbar, now called Camera Style; Unicam can still be set in the Browser. |

## Bugfixes

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#30](https://gitlab.sintef.no/custusx/custusx/-/issues/30) | Tracking on Ubuntu 24.04 | Tracking hardware (NDI) now works in the open-source CustusX build on Ubuntu 24.04. |
| [CustusX#72](https://gitlab.sintef.no/custusx/custusx/-/issues/72) | Manual registration freeze and history | Manual image registration could freeze CustusX, and added a registration and saved the patient for every small change. It now adds one registration each time the widget is used, and saves the patient after a short pause. |
| [CustusX#65](https://gitlab.sintef.no/custusx/custusx/-/issues/65) | 2D video stream | A video stream is shown on top of a volume in a 2D view again, and also after the video connection is restarted. Showing the probe image in 2D views uses less CPU. |
| [CustusX#71](https://gitlab.sintef.no/custusx/custusx/-/issues/71) | Holes in color US streams | Color pixels in a US stream are no longer shown as transparent or black in 2D views. |
| [CustusX#60](https://gitlab.sintef.no/custusx/custusx/-/issues/60) | Airway branch tree | Small spurs and loose fragments in an airway centerline no longer become extra branches and generations. Branch numbers and generations can therefore differ from earlier versions for the same patient. |
| [CustusX#58](https://gitlab.sintef.no/custusx/custusx/-/issues/58) | Script filter crash | A script filter (e.g. TotalSegmentator) no longer crashes when its Python environment has to be created. |
| [CustusX#63](https://gitlab.sintef.no/custusx/custusx/-/issues/63) | DICOM import table | The last row of the import series table is no longer hidden behind the horizontal scrollbar. |
| [CustusX#48](https://gitlab.sintef.no/custusx/custusx/-/issues/48) | File dialogs | File dialogs open on macOS again, e.g. Select data in US Reconstruction. On Linux and Windows, Load Patient and Load from template use the native file dialog again, as the other file dialogs do. |
| [CustusX#37](https://gitlab.sintef.no/custusx/custusx/-/issues/37) | OpenIGTLink disconnect hang | Stopping an OpenIGTLink connection no longer hangs CustusX. |
| [CustusX#52](https://gitlab.sintef.no/custusx/custusx/-/issues/52) | Tracking hardware at shutdown | Tracking hardware is stopped properly when CustusX shuts down. |
| [CustusX#74](https://gitlab.sintef.no/custusx/custusx/-/issues/74) | Stopped video stream | The last frame of a stopped video stream, also a playback, is no longer shown as if the stream were live, and a frame arriving just after the stop no longer gives a "frozen scanner" warning. |
| [CustusX#74](https://gitlab.sintef.no/custusx/custusx/-/issues/74) | Clip tab | The Clip tab of a volume clips the active volume only when Use Clipper is checked, and no longer moves the clipping to a newly imported or reconstructed volume. A closed Clip tab no longer leaves its volume clipped, and turning Use Clipper off follows the active volume again. A volume that is deleted, or belongs to the previous patient, is no longer clipped or shown as "(in use)" by a clipper, and a removed clipper stops clipping. |
| [CustusX#77](https://gitlab.sintef.no/custusx/custusx/-/issues/77) | OpenIGTLink without a server | Starting OpenIGTLink tracking and video when no server is running no longer crashes CustusX, and a workflow step no longer waits 5 s for each connection. A warning tells when a request for another server shares the existing connection. |
| [CustusX#46](https://gitlab.sintef.no/custusx/custusx/-/issues/46) | Old manually downloaded tarball used | The installers are published under a name with the version, so the install script no longer uses an older `CustusX` tarball that the browser kept in the download folder. Scripts that download the installer must use the new name. |
| [CustusX#69](https://gitlab.sintef.no/custusx/custusx/-/issues/69) | Crash when saving a US recording | Saving a US recording no longer crashes when the file manager plugin isn't loaded. |
| [CustusS#714](https://gitlab.sintef.no/custusx/custuss/-/issues/714) | Reconstruction added to another patient | A US reconstruction that is still running when another patient is loaded is no longer added to that patient. |
| [Fraxinus#50](https://gitlab.sintef.no/custusx/fraxinus/-/issues/50) | Tool configuration not accepted | CustusX warns when no tracking system accepts the tool configuration, e.g. one for a tracking system that isn't in the build, instead of never starting tracking without a message. |

## Changed

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#74](https://gitlab.sintef.no/custusx/custusx/-/issues/74) | Patient Data | Patient Data shows Import and the Browser, and the Browser is its selected tab. Export Data is no longer in Patient Data. |
| [CustusS#716](https://gitlab.sintef.no/custusx/custuss/-/issues/716) | Tinted gray is not angio | Angio reconstruction no longer takes ultrasound gray values with a tint as color. A pixel is angio when its color channels differ by more than the new US reconstruction setting Angio color difference (default 0.12, about 30 of 255). Lower it if faint Doppler colors are missing from angio volumes. |
| [CustusS#716](https://gitlab.sintef.no/custusx/custuss/-/issues/716) | Sphere metric radius | The radius of a sphere metric can be set up to 100 mm, not only 50 mm. |
| [CustusX#76](https://gitlab.sintef.no/custusx/custusx/-/issues/76) | Liver plugin moved | The liver plugin is no longer part of CustusX. It is developed further as a closed plugin used by CustusS. |
| [Fraxinus#56](https://gitlab.sintef.no/custusx/fraxinus/-/issues/56) | No IGSTK | The installers no longer include IGSTK. NDI Polaris and Aurora are tracked with the NDI tracking in CustusX. |
| [CustusX#78](https://gitlab.sintef.no/custusx/custusx/-/issues/78) | Ubuntu 20.04 again | CustusX is built, tested and released for Ubuntu 20.04 again, for computers that can't be upgraded yet. TotalSegmentator can't be installed on Ubuntu 20.04, as it needs Python 3.10 or newer. |
| [Fraxinus#49](https://gitlab.sintef.no/custusx/fraxinus/-/issues/49) | Airway radius in the centerline | The smoothed centerline made by the Airways from centerline filter has the airway radius of each point, in mm, as a Radius array that is saved and exported with it. |

## Known Issues

| Key | Summary | Release Note |
|---|---|---|
| [CustusX#42](https://gitlab.sintef.no/custusx/custusx/-/issues/42) | Windows testing coverage | The Windows build has not been as thoroughly tested and verified as the Ubuntu builds. Ubuntu remains the primary, best-tested platform. |

<details>
<summary>Internal changes not included above (CI/build/tooling)</summary>

- CustusX#51 — The Ubuntu 20.04 CI jobs were disabled and the rest moved to Ubuntu 24.04 (Ubuntu 20.04 came back with CustusX#78)
- CustusX#52 — More reliable CI tests: help tests independent of the Doxygen version, plain numbers for test times in the JUnit report, and icons without unsupported ICC profiles
- CustusX#50 — External-lib cache cleanup no longer fails on the old combined packages, and an existing clone fetches a newly pinned tag
- CustusX#55 — The NDI tracking plugin moved into the CustusX repository, and the build scripts replace a nested clone of a plugin that moved into a repository
- CustusX#68 — The version string is in a generated source file, so a new commit no longer rebuilds most of CustusX
- CustusX#8 — RouteToTarget tests, and the RouteToTarget filter no longer creates its own MetricManager
- CustusS#437 — Boost smart pointers and function wrappers replaced with the std ones
- CustusS#715 — Pinned third-party files, such as ONNX Runtime, are mirrored in CustusX's package registry; plugins can add US reconstruction outputs and settings tabs, and exclude installed libraries from the package fixup
- CustusX#75 — The release notes draft is kept up to date in the branch of each change
- Fraxinus#56 — No IGSTK in the CI builds, and each application has its own CustusX checkout and build folder in CI

</details>
