Import Overview {#import_overview}
===========================================================

\addindex import_widget
Import Widget {#import_widget}
===========================================================
Import is performed in 3 steps:
1. Add one or multiple files that are to be imported `<Ctrl+I>`.
2. Enter correct parameters for all files.
3. Press import button.

USB sticks and other removable drives that are mounted are listed on the left side of the file
dialog.

Selecting DICOM series
===========================================================
A DICOM folder often contains many series. All series are listed, and the **Import** check box
in each row decides which of them are imported.

* The largest series for each modality and frame of reference is selected automatically.
  Original series are preferred to derived series, like reformats and MIPs. Series with fewer
  than 10 slices, like localizer or overview images, are not selected.
  Hold the mouse over a row to see why it was selected or not.
* The **Type** column shows the modality of each image, like CT, MR, PET or US, and the data
  type of other data, like a mesh. Change the modality below the list.
* The **Details** column shows what the DICOM files tell about each series: derived or not, body
  part, contrast, CT reconstruction kernel, slice thickness and PET tracer. These details are saved
  with the patient. No information that identifies the patient is read.
* The image type is set from DICOM: PET for PET series, T1, T2 or FLAIR for MR series from their
  timing, and PET CT for a CT in the frame of reference of a PET. The thorax CT is chosen by the
  import actions used by Fraxinus, preferring a chest series and, within that exam, the series with
  the sharpest kernel, which is best for the airways.
* Automatic choices prefer useful series: for CT at most 3 mm between slices, pixels of at most
  1.2 mm and at least 120 mm covered across the slices, and for MR at most 6 mm, 2 mm and 100 mm.
  The Fraxinus thorax CT is chosen among the useful CT series, one per exam, so an exam with only
  thick slices or a short scan does not stop the automatic choice. When no series is useful, the
  choice is made among all series as before.
* Use the **Recommended**, **All** and **None** buttons to change the selection quickly.
* Click a row to see a preview of that series below the list, starting at the middle slice.
  Change slice with the slider, the mouse wheel over the image, or the left and right arrow keys
  in the list. Drag the line between the list and the preview to make the preview larger or
  smaller.
* Click a column heading to sort the series, and click it again to reverse the order.

The series of a DICOM folder are added to the list while they are read, so you can look at them
before all are read. A progress bar in the widget, and the Status column, show how far the reading
has come. **Import** and **Add more files...** are available again when all series are read.
**Cancel** stops the reading, and the series already read can still be imported. When nothing
is being read, **Cancel** removes all files from the import list. Drag the line below the list of
files and folders to make it smaller or larger.

The liver widget's Import tab reads DICOM folders into this widget with the best CT and the best
MR of each exam selected for the liver. The Details are shown also after the import, in the
volume information of each image.

The import actions used by Fraxinus open a dialog for choosing the thorax CT, and for a PET/CT exam
the PET and the CT of the PET/CT exam. All selected folders, or all USB sticks, are read into one
list, with a Folder column when there are several. The DICOM series are added to the list while they
are read, with a preview of the clicked series. When all are read, the best guess is marked among
the recommended series, so overview images and extra series don't stop this, unless you have
already marked series yourself. When the automatic choice succeeds and you have not marked series,
the dialog imports them and closes by itself, so the import is one click. Otherwise the dialog shows
what is marked, and which of these the patient already has. Click a column heading to sort the
list. **Cancel** stops the reading and imports nothing.

The series selected for import are connected, so they move together in registrations:

* Series that share a DICOM frame of reference, like the series of one exam, get the largest of
  them as parent. A CT is preferred, but a PET is placed under the CT of its PET/CT exam.
* Then the largest series of each modality is the parent of the other series of that modality,
  for example all CTs under one CT and all MRs under one MR.
* The largest CT, not counting the CT of a PET/CT exam, is the parent of the other modalities.
  Without a CT, the largest series is used. This top series gets the parent chosen in
  **Set parent**.
* The CT of a PET/CT exam is the CT in the frame of reference of the PET. When several CTs share
  it, it is the one with the slice count and coverage of the PET. When none shares it, it is the
  only CT with the slice count of the PET and the same coverage within 10 mm. So a high resolution
  CT is the top series, the PET CT is under it, and the PET is under the PET CT.
* The series selected in all the folders in the list form one hierarchy, so a CT in one folder
  can be the parent of the PET/CT exam in another folder.
* **Set parent** suggests data that is already in the patient. When you choose a parent in
  **Set parent** yourself, the series of that folder get their own hierarchy under it instead.
  A parent that would make the data its own child is removed after the import, with a warning.

Registering a series moves the series and the series under it, not its parent.

No patient information is imported. The image name comes from the series description. The
temporary DICOM database used while reading the files is deleted when the reading is finished or
canceled, and a database left behind after a crash is deleted when the application starts. The
DICOM import logs one warning for each series that had problems, with the series number and
description but without file paths, and one summary line. Series without images, like reports, are
only counted in the summary.

File Parameters
===========================================================
Anatomical coordinate system
* LPS - Used by CustusX and DICOM
* RAS - Used by NIfTI and ITK Snap (Make sure this is selscted when importing NIfTI files, or data from ITK Snap)

Import Parents transform
* Copies the transform from the parent object

Set parent
* Set a parent object. This will connect the two objects, so that they move together when performing operations like registrations.


Import file types {#import_file_types}
===========================================================

CustusX can import the following data types from file.

Image / volume data:
| Input datatype          | Allowed variants                            | Description                                        |
| ----------------------- | -----------------------------------------   | -------------------------------------------------- |
| DICOM                   | 8, 16, or 32 bit (signed or unsigned)       | http://dicom.nema.org/standard.html                |
| .mhd                    | VTK mhd reader (with some CX additions)     | https://itk.org/Wiki/ITK/MetaIO/Documentation      |
| .nii(.gz)               | VTK NIfTI reader                            | NIfTI file format                                  |
| .png                    | VTK png reader                              | 2D pictures                                        |


Polydata / Surface models:
| Input datatype          | Allowed variants                            | Description                                        |
| ----------------------- | -----------------------------               | -------------------------------------------------- |
| .stl                    | VTK stl reader                              |                                                    |
| .vtk                    | VTK vtk format                              | www.vtk.org/VTK/img/file-formats.pdf               |
| .vtp                    | VTK vtp format                              | www.vtk.org/VTK/img/file-formats.pdf               |


PointMetrics:
| Input datatype          | Allowed variants                            | Description                                        |
| ----------------------- | -----------------------------               | -------------------------------------------------- |
| .tag                    | VTK MNI tag point reader                    | MNI tag files.                                     |
