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
**CT series** and **MR series** choose how many series of each are selected: the best one, the
best of each exam, the best 2 or 3 (the best of each exam first), or all useful series. The default
is the best CT and the best MR of each exam. Useful series are original series, not reformats, MIPs,
overview images or the CT of a PET/CT, with thin enough slices, fine enough pixels and enough
coverage: for CT at most 3 mm between slices, 1.2 mm pixels and 120 mm coverage, and for MR 6 mm,
2 mm and 100 mm. If no CT or MR series meets this, the others are used. The best PET of each exam
is always selected, with the CT of its exam. The PET follows that CT, which is registered by its
liver like the other volumes, also when it shares the frame of reference of the main CT, and a
deformable registration deforms the PET too.
Check the selection, select more series if you want, and press **Import** in the Import widget.
With **Fully automated** checked, the selected series are imported as soon as all are read, and
the registration and segmentation follow without waiting for the user.

With **Segment after import** checked, the Segmentation tab first runs the checked
segmentation filters on the best CT and the best MR. Stopping the segmentation stops the import's
registration too.

The choices on the Import and Registration tabs are remembered.

**Registration** then registers the imported volumes to the best CT by their livers. First the
liver is segmented in the volumes where it is still missing. Then:

* **None** - the volumes keep the position from DICOM.
* **Rigid** - the surface of each segmented liver is registered rigidly to
  the liver surface of the best CT (ICP). This is independent of the modality, and fast once the
  livers are segmented. The orientation from DICOM is trusted: the liver is first moved without
  rotation, from the DICOM position or from the centre of the liver, whichever fits best. A
  rotation of at most 5 degrees is then added if it makes the livers fit better, so a liver that
  is only partly in a scan is not tilted.
* **Rigid + deformable** - after the surface registration, Elastix registers
  each volume deformably (B-spline) inside masks made from the segmented livers, grown by 10 mm,
  starting from the surface registration. This adds a deformed copy of each registered volume,
  named like the volume with "nl" at the end. The parameter file is p_Liver_BSpline.txt in the
  Elastix configuration folder. This option needs
  Elastix, installed or set in the Elastix registration widget. A new deformable registration of a
  volume replaces its previous deformed copy. With **Deform segmentations** checked on the
  Registration tab, the segmented structures of each volume are deformed too, and added under the
  deformed copy. This takes a few extra seconds per volume: Transformix writes the deformation on a
  3 mm grid, and each mesh point is moved by it, so the segmentation is not run again. The result
on the Registration tab then shows the mean distance between the deformed liver and the liver of
the fixed volume. The
  temporary files of the registration (masks, deformation fields and result images) are removed.

Each MR series is registered by itself, as liver MR series are often acquired in different
breath-holds. A CT exam is registered by its top volume, and its other series follow it, as the
series of a CT exam share the DICOM frame of reference. The CT of a PET/CT exam is registered by
itself, and its PET follows it. The deformed copy of the PET is placed under the deformed copy of
its CT.


\addindex liver_registration_widget

Liver Registration Widget {#org_custusx_liver_registration_widget}
===========================================================
Registers liver volumes to a fixed volume by their segmented livers, also after the import, for
instance to run a deformable registration after a rigid one when the livers still don't match.
Select the fixed volume, check the volumes to register, choose the registration and press
**Register**. The liver is segmented first in the volumes where it is missing. The registration
options are the same as on the Import tab. A short result for each volume is shown below: the mean
distance between the liver surfaces before and after the surface registration, and for the
deformable registration how far Elastix moved the liver rigidly and the name of the deformed copy.
The Liver widget shows the Registration and Segmentation tabs while they are working. A progress
bar shows how many volumes are registered, and moves continuously while Elastix runs.

If you use Elastix in your work, please cite:

* S. Klein, M. Staring, K. Murphy, M.A. Viergever, J.P.W. Pluim, "elastix: a toolbox for intensity
  based medical image registration", IEEE Transactions on Medical Imaging, vol. 29, no. 1,
  pp. 196-205, January 2010. https://doi.org/10.1109/TMI.2009.2035616
* D.P. Shamonin, E.E. Bron, B.P.F. Lelieveldt, M. Smits, S. Klein, M. Staring, "Fast Parallel Image
  Registration on CPU and GPU for Diagnostic Classification of Alzheimer's Disease", Frontiers in
  Neuroinformatics, vol. 7, no. 50, pp. 1-15, January 2014. https://doi.org/10.3389/fninf.2013.00050

The output of the segmentation scripts is written to the log at debug level only. If a script
fails, the end of its error output is shown with the error.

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

The segmentation uses TotalSegmentator. If you use it in your work, please cite
https://pubs.rsna.org/doi/10.1148/ryai.230024 (J. Wasserthal et al., "TotalSegmentator: Robust
Segmentation of 104 Anatomic Structures in CT Images", Radiology: Artificial Intelligence, 2023).

\addindex liver_visibility_widget

Liver Visibility Widget {#org_custusx_liver_visibility_widget}
===========================================================
Shows and hides the volumes of the liver exam and their segmentations. Each
volume is listed with the structures segmented in it. A checked item is shown in
at least one view group. Check a structure to show it in the view groups that
show its volume, and a volume to show it in the active view group, the group of
the last clicked view. Uncheck an item to hide it in all view groups.

**Side by side** shows each volume with its segmentations in its own view
group: the main CT, the one the others are registered to, in the first view group
with 2D views, the next volume in the next, and so on, centered in the views. View groups with only 3D views show the
liver, pancreas and lesions of the first volume. With **Choose layout** checked,
it first switches to a layout for the number of volumes: 3D ACS x2 for two
volumes, ACS x3 for three and ACS x4 for four or more. Select
volumes in the list (Ctrl or Shift and click) to show those. With nothing
selected, it shows the CT that the other volumes are registered to, and the
volumes that are not series of the same CT exam, like the MR series and the PET.
A PET is shown on top of the CT it follows, usually the CT of its PET/CT exam, in
the same view group, and not in a view group of its own. The Shown in column lists
the view groups that show each item.

When an import or a registration on the Registration tab is finished, the
Visibility tab opens and shows the fixed volume and the registered volumes side
by side, with the deformed copies after a deformable registration.

The liver segments are grouped under Liver segments, which shows or hides all of
them. **Data names** shows the names of the data in the views, the same as Show
Data Text in the preferences.

**Show all** shows the selected volumes, or the same volumes as Side by side,
with their segmentations in the active view group. **Hide all** hides all of them in all view groups.

A volume with a deformed copy from a deformable registration can be switched
between **Original** and **Deformed** in the Version column. The volume and the
segmentations that are shown are then replaced by the other version, in all the
view groups that show them. **Show deformed copies** switches all volumes at once.

\addtogroup cx_user_doc_group_filter

* \ref org_custusx_liver
