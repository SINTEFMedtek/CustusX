Tracking Setup {#cx_tracking_setup}
===================

[TOC]

NDI Setup {#cx_ndi_setup}
===================

CustusX tracks the NDI Polaris and Aurora tracking systems with its NDI plugin, which uses the NDI Combined API.
Install the NDI driver as described here:

\subpage install_ndi_driver .

The plugin finds a tracker on a USB serial port by itself. That page also lists the settings for other ports,
network devices and logging.


Tool File setup {#cx_tool_file}
-----------------------------------------------------------

Each tool needs an associated tool file. Prior to use, the tools must be configured in the `Preferences->Tool Configuration` panel.

A fex tool files are supplied with the application (Look in the `config/tool/Tools/Shared` folder). Use these as a starting point to creating your own.

Important content:

\verbatim
<tool>
  <type>type_of_tool</type>
  <id>unique_uid</id>
  <name>My pointing device</name>
  <clinical_app>Laboratory Laparoscopy</clinical_app>
  <geo_file>visual_representation.stl</geo_file>
  <pic_file>illustrating_image.png</pic_file>

  <sensor>
    <type>Polaris_or_Aurora</type>
    <rom_file>ROMfile.rom</rom_file>
  </sensor>

  <calibration>
    <cal_file>smt.cal</cal_file>
    <probe_reference>arrayCenter</probe_reference>
  </calibration>
</tool>
\endverbatim

- **type**: Identifies the type of tool. Must be one of {*reference*, *pointer*, *usprobe*}
- **id**: A unique id used throughout the application.
- **geo_file**: The file `visual_representation.stl` contains a 3D graphical representation of the tool, that will be shown in the 3D scene. The drawing is done in the Tool (t) [space](\ref coordinate_systems).
- **rom_file**: The NDI ROM file for the tool.
- **cal_file**: The file `smt.cal` contains the tool calibration [sMt](\ref coordinate_systems). The `smt.cal` file must contain 16 numbers representing the 4x4 affine matrix [sMt](\ref coordinate_systems). If no file is present, an identity matrix is assumed.
- **probe_reference**: Optional, for US probes: the point in the US image that the calibration is relative to, `sectorOrigin` (default) or `arrayCenter`. See \ref cx_us_probe_calibration_reference. CustusX versions from before CustusX#78 ignore it. 


Troubleshooting {#cx_tracking_setup_troubleshooting}
===================
If you encounter problems:

- Verify that the tracking device works outside of CustusX, using the supplier's native application (e.g. NDI Track)
- Read the error messages in the CustusX Console.
- Check the tool buttons in CustusX, lower right corner.
	- No buttons: Tools are not configured correctly. Check tool files.
	- Gray: Tools are configured correctly, but not connected to hardware.
	- Red: Tool is connected but not visible. Not necessarily a problem. Check that the tool is within the field of view of your hardware.
	- Green: Everything OK and tracking.

Accuracy {#cx_tracking_setup_accuracy}
===================

For a more detailed discussion, refer to (TBD: papers on custusx accuracy).

- Quality of Tool Calibration `sMt`.
- Damage to the tool. If the tool contains a pointing device, verify it is not bent since last calibration
- Accuracy of tracking hardware. Refer to supplier. Some hints:
	- NDI Aurora: Magnetic metal in the FOV, moving to the edge of FOV.
	- NDI Polaris: The spheres should in theory be brand new for every use (NDI recommendation). In practice (outside of the OR) you can reuse spheres, but the accuracy will then drop somewhat, but still be within 1-2mm. Make sure the spheres are not damaged. For example a missing part (or a drop of liquid) on the side might shift the center position by up to half the sphere diameter.
	- NDI Polaris: Position in FOV and orientation of the spheres. 

