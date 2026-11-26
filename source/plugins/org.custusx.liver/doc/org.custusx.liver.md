Liver Surgery Preparation Plugin {#org_custusx_liver}
===================

The liver plugin provides widgets for importing a liver exam from DICOM,
running TotalSegmentator-based liver segmentation filters, and toggling the
resulting structures on and off in the 2D/3D views.

\addindex liver_import_widget

Liver Import Widget {#org_custusx_liver_import_widget}
===========================================================
Imports the CT and MR series of a liver exam from DICOM, from one or more folders
(**Import from folder...**) or from all connected USB sticks (**Import from USB**), and then
registers and segments them.

The series are read into the Import widget, where they are shown while they are read, with a
preview and the DICOM details. The best CT and the best MR of each exam (frame of reference)
are selected: original series, preferably of the abdomen and with contrast, and for MR
preferably T1. Derived series, like reformats and MIPs, and overview images are not selected.
Check the selection, select more series if you want, and press **Import** in the Import widget.

**Registration** registers each imported exam to the best CT, with Elastix:

* **No registration** - the volumes keep the position from DICOM.
* **Rigid** - a rigid registration with mutual information, which works for CT to CT, MR to CT
  and MR to MR.
* **Rigid and deformable** - a rigid registration followed by a B-spline registration. The
  deformable registration adds a deformed copy of each registered volume.

Series in the same exam share the DICOM frame of reference and are aligned already. Only the
top volume of each other exam is registered, and the other series of that exam follow it. The
registration is only available when Elastix is installed, or its executable is set in the Elastix
registration widget.

With **Run segmentation after import** checked, the Segmentation tab then starts the checked
segmentation filters with the best CT as Volume 1 and the best MR as Volume 2.

\addindex liver_segmentation_widget

Liver Segmentation Widget {#org_custusx_liver_segmentation_widget}
===========================================================
Select one or more of the liver segmentation filters (Liver and Pancreas,
Liver Vessels, Liver Lesions, Liver Segments) and run them against one or
two CT/MR volumes (Volume 1 is the active volume; Volume 2 is optional).
Liver Vessels has no MR-capable model, so it is silently skipped (with a
warning) for any MR volume selected.

Large volumes are automatically cropped to remove surrounding air/background.
A whole-body scan is additionally cropped to the torso/abdomen region (using
the lung bases as a landmark on CT, or the widest cross-section of the body
as a cheaper fallback) to remove the head and legs, which are irrelevant to
a liver filter - reducing the physical size TotalSegmentator has to process
is far more effective than lowering resolution, since TotalSegmentator
resamples its input to its own fixed internal resolution regardless. Only if
still large after that is the volume resampled to a lower resolution before
being sent to TotalSegmentator. This internal working copy is not shown in
volume selectors and is removed once the run finishes.

Advanced options (toggle with the icon below the filter list):

* **Fast** - uses TotalSegmentator's own low-resolution model. Faster and
  substantially lighter on memory, at the cost of coarser output.
  Recommended for whole-body volumes or memory-constrained machines.
* **TotalSegmentator memory limit** - caps how much memory the
  TotalSegmentator process itself is allowed to use before it is stopped.
  "Automatic" (0) sets this to 60% of the machine's own total physical RAM.

\addindex liver_visibility_widget

Liver Visibility Widget {#org_custusx_liver_visibility_widget}
===========================================================
Toggle visibility of segmented liver structures in the 2D/3D views, scoped
to one source image at a time (the active volume) - useful since running
segmentation against more than one volume can produce several sets of
structures sharing the same organ type. A structure's button is enabled
once that structure has been segmented for the currently selected source
image, and updates automatically as segmentations finish or the active
volume changes.

The "Show/hide in view group" selector controls which of the app's view
groups the show/hide buttons affect (defaulting to view group 0).

\addtogroup cx_user_doc_group_filter

* \ref org_custusx_liver
