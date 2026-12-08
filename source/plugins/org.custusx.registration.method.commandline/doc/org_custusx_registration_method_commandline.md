Registration Method Plugin: Commandline {#org_custusx_registration_method_commandline}
===================

\addindex org_custusx_registration_method_commandline_elastix_widget
Command Line Registration {#org_custusx_registration_method_commandline_widget}
========================

Select two datasets you want to register to each other, and a preset suitable for your images.

[Elastix](https://elastix.dev/) is normally used for the registration as an external application, although any program with the same input/output can be used.

Add parameter files to the folder config/elastix in order to show them to CustusX.

If a nonlinear registration is selected, CustusX will attempt to import the volume produced by ElastiX.

The registration starts with the centers of the two volumes moved together. Fraxinus registers a PET
CT to the thorax CT starting with their lungs matched instead: the lungs are found by their air in
both CTs, so this works also for a whole-body PET CT, and for scans with different table positions.
The lungs are not used when the match is unclear: when another position fits almost as well, or when
too little of the lungs is matched. The registration then starts with the volume centers, and the log
warns about it with the reason.

If you use Elastix in your work, please cite:

* S. Klein, M. Staring, K. Murphy, M.A. Viergever, J.P.W. Pluim, "elastix: a toolbox for intensity
  based medical image registration", IEEE Transactions on Medical Imaging, vol. 29, no. 1,
  pp. 196-205, January 2010. https://doi.org/10.1109/TMI.2009.2035616
* D.P. Shamonin, E.E. Bron, B.P.F. Lelieveldt, M. Smits, S. Klein, M. Staring, "Fast Parallel Image
  Registration on CPU and GPU for Diagnostic Classification of Alzheimer's Disease", Frontiers in
  Neuroinformatics, vol. 7, no. 50, pp. 1-15, January 2014. https://doi.org/10.3389/fninf.2013.00050

