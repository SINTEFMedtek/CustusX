Mesh Properties {#mesh_properties_heading}
===========================================================

[TOC]

\addindex active_mesh_widget
Mesh Properties {#mesh_properties}
===========================================================


\addindex mesh_info_widget
Info {#mesh_property_info}
-----------------------------------------------------------
Displays mesh information.

* Uid: Unique id for the mesh
* Name: Displayed name
* Parent Frame: Parent if connected in a frame tree. The mesh will keep its relative position to the parent when registrations are preformed.

The table contain info about various VTK parameters.

* Import Transform from Parent: Replace data transform with that of the parent data.
* Generate Normals: Generate surface normals and add to model. This usually gives a smoother appearance.


\addindex mesh_properties_widget
Properties {#mesh_property_properties}
-----------------------------------------------------------
Set visualization properties of the mesh.

Ambient, Diffuse, Specular and Specular Power can be used to change how the mesh responds to lighting.

### Transparent meshes {#mesh_property_transparent}
Backface and Frontface culling can be used for making transparent meshes work.
With backface culling on, only the outside walls are drawn. With frontface culling on, only the inside walls are drawn and navigation inside the mesh is possible.

Some GPUs supports depth peeling which sorts mesh elements by depth on each render. This can prevent some random cases of unwanted and weird 3D effects.
However, the render speed might be slow if the mesh contains many elements. It can be turned on in *Preferences -> Performance*.

\addindex mesh_texture_widget
Texture {#mesh_property_texture}
-----------------------------------------------------------
Set texture on the mesh by selecting a previously imported 2D image (File -> Import Data).

Texture shape controls the geometric shape of the texture.
This can only be selected from predefined shapes.

The texture is defined on a sheet ranging from 0 to 1 in two dimensions (x and y). Use *Position*
to position the texture on this sheet. *Scale* >1 shrinks the texture to be smaller than the sheet.
Use *Repeat* to paint only one texture or to repeat it over the available sheet.

The colours of the texture image are added on top of the colours of the mesh. The mesh colour should be
set to white to get the exact colours of the image.

Experimentation is needed to fit a texture to a mesh and it might not be possible to get a good fit for all meshes.


\addindex select_clippers_for_mesh_widget
Clippers {#mesh_property_clip}
-----------------------------------------------------------
Choose which clippers should be applied to the mesh. Use *Invert* to clip from the other side.

\addindex mesh_parts_widget
Parts {#mesh_property_parts}
-----------------------------------------------------------
Keep or remove a connected part of the mesh, e.g. one vessel tree, or a small piece of noise.

Turn on the **Point picker** button and click the part in the 3D view. With the point picker off, the tip
of the active tool is used, e.g. a tracked pointer. **Keep part** creates a copy of the mesh with
only that part, and **Remove part** creates a copy without it. The point must be within 10 mm of the
part. The copy gets the name of the mesh with "part", and the same position and properties as in the Properties tab (texture and
glyphs are not copied).
It is shown instead of the mesh in the views, and the mesh is kept. The copy becomes the selected
mesh, so several parts can be removed one after the other.

\addindex mesh_glyphs_widget
Glyphs {#mesh_property_glyph}
-----------------------------------------------------------
Glyph visualization.
(TBD.)
