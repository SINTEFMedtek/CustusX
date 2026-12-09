US Probe Definition {#cx_us_probe_definition}
===========================================================

[TOC]

Overview {#cx_us_probe_definition_overview}
===========================================================

The Ultrasound probe is defined as a special Tool with an attached Ultrasound video source and a sector definition. The following components form part of the probe definition in CustusX:

- A Tool defined as being of type `usprobe` in the \ref cx_tool_file.
- A streamer connection that receives the realtime image stream. 
- An entry in the \ref cx_probe_config_file defining the probe and its configurations.

Probe sector geometry {#cx_us_probe_geometry}
===========================================================

The probe sector geometry is defined by the following properties:

| Name            | Description
| --------------- |-----------------------------
| Type            | sector or linear.
| Origin          | Position of geometry origin in the US image (`origin_p`). By default the origin of the [tool space t](\ref coordinate_systems).
| Array Center    | Center of the transducer array in the US image (`arrayCenter_p`): the top of the sector on its center line, Depth Start from the origin. Received from the scanner (`ArrayCenter` OpenIGTLink metadata), or else computed from the origin and Depth Start. The origin of tool space t when the probe is calibrated to the array center, see \ref cx_us_probe_calibration_reference.
| Width           | Angle for sector, mm for linear.
| Array Radius    | Sector probes, optional: the radius of the curved array face, which passes through the Array Center. The lines start at the face and are Depth End − Depth Start long. Without it (or equal to Depth Start) the sector is the usual one, with arcs around the origin. Needed when the lines are steered to meet closer to the array, as on BK scanners above 100% sector width: the face is then not an arc around the origin. Received as `ArrayRadius` OpenIGTLink metadata.
| Depth Start/End | Defining the extent of the sector either radially from the origin (sector) or along the tool z axis (linear). For sector probes the Depth Start is zero, and nonzero for curvilinear probes.
| Clip Rectangle  | An additional constraint that can be added in the case that some parts of the sector is obfuscated by other information on the US scanner.
| Image properties| Height/width and spacing (i.e. pixel size) of the video image.
The two images show the probe definitions for linear and sector/curvilinear probes, respectively:

\image html cx_coordinate_systems/cx_coords_us_probe_linear.png "Linear US Probe"
\image html cx_coordinate_systems/cx_coords_us_probe_sector.png "Sector and Curvilinear US Probe"

Calibration reference point {#cx_us_probe_calibration_reference}
-----------------------------------------------------------
The probe calibration `sMt` is relative to the origin of tool space t, which is one of these points in the image:

- `sectorOrigin` (default): the sector origin. For linear probes it is also the center of the array.
- `arrayCenter`: the center of the transducer array, also for sector probes.

\image html cx_coordinate_systems/cx_coords_us_probe_sector_array_center.png "Sector probe calibrated to the array center"

Use `arrayCenter` for scanners where the sector origin moves when the sector width changes, such as BK with
its OpenIGTLink streamer: from 47 mm to 23 mm above the image between 80% and 180% width for the I14C5T, while the array
stays put. A calibration relative to the sector origin then only holds for the width it was made at.
Set it in the \ref cx_tool_file, next to the calibration file:

\verbatim
  <calibration>
    <cal_file>BK_I14C5T.cal</cal_file>
    <probe_reference>arrayCenter</probe_reference>
  </calibration>
\endverbatim

The probe definitions in US acquisitions store the point (`calibrationReference` and `arrayCenter_p`), so
reconstructions use the same one. `origin_p` is always the sector origin. CustusX versions from before
CustusX#78 ignore these attributes: they reconstruct such an acquisition about Depth Start off along the probe
axis, without an error. Use CustusX#78 or later for acquisitions made with `arrayCenter`.

The tool tip is at the array face: the origin of t space for `arrayCenter`, and Depth Start (or the received
array center) from it for `sectorOrigin`.

Without an array center from the scanner, the array center is computed as Depth Start below the origin. That
is right as long as the image starts at the array face, but a start depth set on the scanner then moves the
image and the tool tip along the probe. CustusX warns once when a probe calibrated to `arrayCenter` gets no
array center. Video grabber setups can give it in the \ref cx_probe_config_file.

To change an existing calibration from `sectorOrigin` to `arrayCenter`, move it by the Depth Start of the
sector width it was made at, along the tool z axis (`sMt_new = sMt_old * Translate(0, 0, depthStart)`), or
calibrate again. The probe model (`geo_file`) is drawn in tool space t too, so move it as well: by
`-depthStart` in z.

Probe Calibration Configuration File {#cx_probe_config_file}
-----------------------------------------------------------
The probe configurations are stored in the file `config/tool/ProbeCalibConfigs.xml`.

The configurations here are used when no other information is available, i.e. when the connection to the US scanner is through a video grabber with no transfer of probe information. Any probe information received from the scanner will override the file configuration. 

A configuration (`Config`) may also have the array center in pixels, `<ArrayCenter><Col>..</Col><Row>..</Row></ArrayCenter>`,
and the array radius in mm, `<ArrayRadius>..</ArrayRadius>` (see \ref cx_us_probe_geometry). Both are optional.

### Connection with Tool File

In order to connect the probe definition in the \ref cx_probe_config_file with the \ref cx_tool_file, these tags must correspond:

| tool file             | ProbeCalibConfigs.xml
| --------------------- |-----------------------------
| instrument/scannerid  | USScanner/Name
| instrument/id         | USScanner/USProbe/Name

Below are examples of corresponding files:

Tool File:
\verbatim
  <instrument>
    <type>usprobe</type>
    <id>L14-5</id>
    <scannerid>Ultrasonix</scannerid>
    ...
  </instrument>
\endverbatim

ProbeCalibConfigs.xml:
\verbatim
	<USScanner>
	    <Name>Ultrasonix</Name>
	    <USProbe>
	        <Name>L14-5</Name>
	        ...
	    </USProbe>
	</USScanner>
\endverbatim


Probe Spaces {#cx_us_probe_spaces}
===========================================================

\image html cx_coordinate_systems/cx_coords_us_probe_image.png "US probe and image coordinate systems"

This table extends the one in \ref coordinate_systems with probe-specific spaces. They relate the US video image to the Tool using the \ref cx_us_probe_geometry.

| Name              |  ID   | Description
| ----------------- | ----- |-----------------------------
| tool              |  t    | Space of the physical probe, relates the probe to the [rest of the system](\ref coordinate_systems_specific_spaces). Origin is defined at the probe sector apex, or at the center of the transducer array for a probe calibrated to it, see \ref cx_us_probe_calibration_reference.
| image lower left  |  u    | US video image. Origin lower-left corner, units mm.
| image upper left  |  v    | US video image. Origin upper-left corner, units mm.
| image pixel       |  p    | US video image. Origin upper-left corner, logical units (pixels).

