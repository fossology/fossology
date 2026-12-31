<!-- SPDX-FileCopyrightText: © Fossology contributors

     SPDX-License-Identifier: GPL-2.0-only
-->

## ScanCode Toolkit
ScanCode Toolkit is a very established license scanner. It is a simple python based command line scanner that runs on Windows, Linux, and Mac. It implements a number of different approaches and integrates these into one application for identifying and classifying license-relevant content in packages.

A wrapper has been used to wrap ScanCode around FOSSology.
The wrapper writes a JSON array of file results. The agent parses that array
before importing findings and reports an error if the wrapper output cannot be
parsed.

See Integrating scancode blog: https://fossology.github.io/gsoc/docs/2021/scancode/

Read more about ScanCode here: [scancode-toolkit.readthedocs.io](https://scancode-toolkit.readthedocs.io/en/latest/)

Check out the code at https://github.com/nexB/scancode-toolkit
