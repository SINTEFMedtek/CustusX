Manual Image Transform Registration Method {#org_custusx_registration_method_manual_image_transform_top}
======================

\addindex org_custusx_registration_method_manual_image_transform
Manual Image Transform {#org_custusx_registration_method_manual_image_transform}
===========================================================

Direct setting of image position

Manipulate the image matrix rMd via a matrix
or xyz+angles. The writing of the matrix is handled
exactly like an image registration.

The data moves while you adjust the matrix, and the patient is saved when you have paused for one second. All changes are stored as one registration in the registration history when you leave the widget, e.g. by selecting another registration method.

The rMd matrix is the transform from data/image space to reference space.
