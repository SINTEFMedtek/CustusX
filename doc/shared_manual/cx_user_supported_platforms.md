Supported Platforms {#supported_platforms}
===================
**The supported platforms for CustusX are Ubuntu 20.04, 22.04, 24.04, and Windows**

All platforms have been tested with NVidia GPUs. Other GPUs may also work.

Installers for all supported platforms can be downloaded from the
[releases page](https://gitlab.sintef.no/custusx/CustusX/-/releases).
Ubuntu is the primary development and test platform and is built and tested continuously in CI.

| Name         | Description
| ------------ | -----------------------------
| Ubuntu 20.04 | Installer available again (CustusX#78), for computers that can't be upgraded yet. Built and tested in CI. TotalSegmentator needs Python 3.10 or newer, so it can't be installed on 20.04
| Ubuntu 22.04 | Supported platform
| Ubuntu 24.04 | Supported platform
| Windows      | Supported platform — installer available on the releases page

Windows builds are not part of the continuous integration pipeline and have not been
as thoroughly tested and verified as the Ubuntu builds. The open-source Windows
installer uses IGSTK for tracking. See the developer documentation for build instructions.
