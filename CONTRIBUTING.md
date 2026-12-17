# Contributing to the ARK

Thank you for wanting to improve the ARK. Bug fixes, new features, documentation and translations are all welcome.

## Licensing of contributions

By submitting a contribution to this project (a pull request, a patch, or code, text or images sent to us by any means), you agree that:

1. **You have the right to submit it.** The contribution is your own work, or you have permission to submit it, and it does not include code under a license incompatible with this project. If it includes third-party code, say so in the pull request and keep that code's copyright notice and license.
2. **It is published under the project's licenses.** Code is licensed under the PolyForm Noncommercial License 1.0.0, and documentation under CC BY-NC-SA 4.0, as described in [`LICENSE.md`](LICENSE.md).
3. **Befaco may also use it in the official ARK.** You grant Befaco and Tesseract Modular, the licensors of the ARK, a perpetual, worldwide, non-exclusive, royalty-free, irrevocable license to use, modify, distribute and sublicense your contribution, including in the official firmware and in commercial products, and to license it under other terms in the future.

You keep the copyright of your contribution and can use it in any other way you want. Your name stays in the project history, and we will credit significant contributions in the release notes.

Point 3 exists because Befaco makes and sells the ARK: without it, a contribution under a non-commercial license could not be included in the firmware that ships with the instrument.

## Before submitting

- Read `docs/desarrollo/politica.md` (development policy) and the relevant file in `docs/mapa/`.
- Build with `pio run -e teensy41` and say in the pull request whether the change was tested on an ARK or only compiles.
- Do not change what is stored (EEPROM, calibration, projects) or the numbers of the device and FX enums without discussing it first: there are units in use.
