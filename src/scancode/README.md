<!-- SPDX-FileCopyrightText: © Fossology contributors

     SPDX-License-Identifier: GPL-2.0-only
-->

## ScanCode Toolkit
ScanCode Toolkit is a very established license scanner. It is a simple python based command line scanner that runs on Windows, Linux, and Mac. It implements a number of different approaches and integrates these into one application for identifying and classifying license-relevant content in packages.

A wrapper has been used to wrap ScanCode around FOSSology.

See Integrating scancode blog: https://fossology.github.io/gsoc/docs/2021/scancode/

Read more about ScanCode here: [scancode-toolkit.readthedocs.io](https://scancode-toolkit.readthedocs.io/en/latest/)

Check out the code at https://github.com/nexB/scancode-toolkit

## Copyright findings in reports

In an upload's **Conf** page, use **Copyright source (SPDX and CycloneDX)**
to select FOSSology, ScanCode, or both scanners. FOSSology remains the default.
The selected scanners must have completed successfully for that upload;
changing this setting does not schedule a scan. User-entered findings are
included regardless of the scanner selection, and identical findings are
listed once per file. Edits and deactivations are respected.

The source selection is saved with the upload's report configuration and
copied when reusing report settings. It applies to SPDX and CycloneDX exports.
