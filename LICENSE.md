# ARK — Licensing Policy

Copyright © 2025–2026 Befaco, Tesseract Modular and the ARK contributors.

The licensors of this project are **Befaco** and **Tesseract Modular**.

We believe that hardware and software should be available for people to study, learn from, repair, modify, and experiment with.

For this reason, we are making the schematics and source code of this project publicly available. We want users to be able to understand how the instrument works, repair their own units, create modifications, develop alternative firmware, and build their own versions for personal, educational, or community use.

At the same time, we do not want our work to be used as the basis for commercial products or for the commercial manufacture and sale of copies of the instrument.

Because of this non-commercial condition, our own code is **source-available**, not "open source" in the sense of the Open Source Initiative definition. The third-party components it includes keep their own open-source licenses (see [Third-party software](#third-party-software)).

## Summary

| What | Where | License |
|---|---|---|
| Firmware written by us | `src/`, `include/` (except the parts listed in `THIRD_PARTY_LICENSES.md`), our own files and changes in `lib/` | [PolyForm Noncommercial 1.0.0](LICENSES/PolyForm-Noncommercial-1.0.0.md) |
| Web tools and scripts written by us | `web/`, `scripts/` (except the third-party libraries in `web/`) | [PolyForm Noncommercial 1.0.0](LICENSES/PolyForm-Noncommercial-1.0.0.md) |
| Documentation, manual, screenshots | published separately | [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt) |
| Hardware schematics | `docs/hardware/` | [CC BY-NC-SA 4.0](LICENSES/CC-BY-NC-SA-4.0.txt) |
| Third-party code (Teensy Audio Library, Mutable Instruments Plaits, etc.) | see `THIRD_PARTY_LICENSES.md` | its original license (mostly MIT) |
| Name "ARK", "Befaco", "Tesseract" logos and artwork | — | not licensed, see [Name and branding](#name-and-branding) |

If a file carries its own license header, that header applies to that file.

## Hardware

We publish the **schematics** of the ARK under the **Creative Commons Attribution-NonCommercial-ShareAlike 4.0 International (CC BY-NC-SA 4.0)** license.

The production files (PCB layouts, Gerber files, bill of materials, mechanical and CAD files, and panel artwork) are not published and are not covered by this license.

This means that you are free to:

- study and learn from the schematics;
- use them to repair and maintain existing units;
- modify the circuits and experiment with them;
- use individual circuit blocks or ideas in your own non-commercial projects;
- build your own non-commercial version based on them;
- share modifications and derivative designs, provided they remain non-commercial, credit the original authors, and are released under the same license.

Commercial manufacture, sale, or distribution of the instrument, PCBs, panels, kits, or hardware substantially derived from the schematics is not permitted without explicit permission from the authors.

## Software and firmware

The firmware and tools written by us are released under the **PolyForm Noncommercial License 1.0.0**. The full text is in [`LICENSES/PolyForm-Noncommercial-1.0.0.md`](LICENSES/PolyForm-Noncommercial-1.0.0.md).

We chose a license made for software (rather than a Creative Commons license, which is not designed for code) because it is clear about compiling, running and distributing programs, and it includes a patent license.

You are free to:

- read and study the source code;
- compile it and run it on your own ARK, or on hardware you built yourself;
- modify it, fix bugs, add features, and write alternative firmware based on it;
- share your modified versions, in source or compiled form, for non-commercial use;
- use it in schools, universities, workshops, research, non-profit organizations, and public institutions.

When you share the code or a firmware built from it, you must include the license terms (or their URL) and the line starting with `Required Notice:` at the end of the license file, and keep the third-party notices of `THIRD_PARTY_LICENSES.md`.

Not allowed without permission from the authors:

- selling the firmware, or firmware derived from it;
- shipping it, or code derived from it, in a commercial product or a commercially sold unit;
- using it to provide a paid product or service.

Charging only to recover the cost of a firmware update done for a friend or at a community workshop is fine; building a business on it is not.

### Official firmware

The compiled firmware that we distribute for the ARK (the `.hex` files and the web updater) may be installed and used freely by anyone who owns an ARK, including for commercial music production, live performance, and teaching. The non-commercial condition applies to the code, not to the music you make with the instrument.

Installing alternative or modified firmware is allowed and encouraged. We cannot offer support for units running firmware that is not ours, and problems caused by such firmware are not covered by the warranty. You can always go back to the official firmware with the web updater.

## Third-party software

This project contains code originating from third-party projects, including the Teensy Audio Library and core (PJRC), DSP algorithms by Emilie Gillet from Mutable Instruments Plaits, and libraries used by the web tools.

Each of those components remains under its original license and keeps its copyright notices. Nothing in our licensing terms is intended to remove, restrict, or modify the rights granted by those licenses: you may use those parts under their own terms, including commercially where their license allows it. Our non-commercial condition applies only to the code we wrote and to our changes.

A list of third-party components, authors, copyright notices, and licenses is in `THIRD_PARTY_LICENSES.md`, published with the source code.

## Documentation

The documentation, the manual, and the screenshots are released under **CC BY-NC-SA 4.0**. You may translate, adapt, and share them non-commercially under the same license, crediting the original authors.

## Name and branding

The names "ARK" and "Befaco", the logos, the panel artwork, and other branding are not covered by the hardware, software, or documentation licenses.

You are free to study, modify, and build upon the technical design, but you may not present a modified or independently built unit, or modified firmware, as an official product of the original authors. Please give modified versions a name that makes clear they are not the official ARK.

## Contributions

Contributions are welcome. By submitting a contribution (a pull request, a patch, or code sent to us), you agree to the terms in [`CONTRIBUTING.md`](CONTRIBUTING.md): your contribution is published under the same licenses as the rest of the project, and you allow Befaco and Tesseract Modular to also use it in the official ARK firmware and products.

## No warranty

The software, firmware, designs, and documentation are provided "as is", without any warranty, and the authors are not liable for any damage arising from their use, as far as the law allows. This does not affect the warranty of units bought from Befaco or its distributors.

## Why non-commercial?

We are publishing this project because we want knowledge and technology to be accessible to the community.

We want people to be able to understand how the instrument works, repair it years from now, experiment with the circuits, develop new firmware, and build their own units.

The non-commercial restriction exists specifically to prevent someone from taking the published design or code, manufacturing copies at scale, and selling them as a commercial product without contributing to or obtaining permission from the original project.

## Want to make a commercial product?

We are not opposed to commercial projects — we simply want to have a conversation about them first.

If you are interested in using this project to create a commercial product, manufacture the hardware, sell firmware, or distribute any of it commercially, please write to us at info@befaco.org. We are happy to discuss it, and we can probably work out a friendly agreement that makes sense for everyone involved.

We would much rather see the project used in a respectful and collaborative way than prevent interesting commercial ideas from happening.
