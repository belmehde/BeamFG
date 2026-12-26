<div align="center">

<img src="docs/assets/beamfg-banner.svg" alt="BeamFG — Native frame generation for BeamNG.drive" width="840">

[![Build status](https://github.com/belmehde/BeamFG/actions/workflows/beamfg.yml/badge.svg?branch=beamfg-main)](https://github.com/belmehde/BeamFG/actions/workflows/beamfg.yml)
[![Release](https://img.shields.io/github/v/release/belmehde/BeamFG?include_prereleases&label=release&color=f28c38)](https://github.com/belmehde/BeamFG/releases)
[![Downloads](https://img.shields.io/github/downloads/belmehde/BeamFG/total?color=238636)](https://github.com/belmehde/BeamFG/releases)
[![License](https://img.shields.io/badge/license-GPLv3%2B-4479a1)](LICENSE)
[![Renderer](https://img.shields.io/badge/renderer-DirectX%2012-4479a1)](#compatibility)

**Native FSR 3.1 frame generation. No external configuration overlay.**

[![Download BeamFG](https://img.shields.io/badge/Download-BeamFG%20beta-f28c38?style=for-the-badge)](https://github.com/belmehde/BeamFG/releases)

[Installation](#install-and-use) · [Compatibility](#compatibility) · [Report a bug](https://github.com/belmehde/BeamFG/issues/new/choose) · [Changelog](CHANGELOG.md)

</div>

---

## About BeamFG

BeamFG is an independent fork of [FrameGenNG by ragnarok179](https://github.com/ragnarok179/FrameGenNG) that integrates AMD FSR 3.1 frame generation with the regular FSR 3 upscaler in BeamNG.drive on DirectX 12.

### Features

- **2× frame generation** — toggle interpolation directly in the game's Graphics menu.
- **HUD separation** — dedicated scene capture and UI composition for the DirectX 12 path.
- **Independent FPS counter** — optional BASE / GEN display with no external settings overlay.
- **Reversible installation** — installer and uninstaller with backups of recognized previous files.
- **Verified builds** — pinned runtime hashes and automated package generation.

> [!IMPORTANT]
> The public beta is experimental and tested on a GTX 1070 with DirectX 12, borderless mode and SDR. Vulkan, HDR, DLSS and XeSS are not supported in this release. Other GPUs are awaiting compatibility reports.

## Compatibility

| Configuration | Status |
| --- | --- |
| BeamNG.drive 0.41, GTX 1070, DX12 Borderless, SDR | Tested working |
| Other GPUs (Nvidia, Radeon, and Intel Arc) | Untested in this fork |
| HDR, DLSS and XeSS upscaling | Outside this build |
| Vulkan | Unsupported in public beta; in development |

## Install and use

Download the **[BeamFG-v1.0.0-beta.zip](https://github.com/belmehde/BeamFG/releases/download/v1.0.0-beta/BeamFG-v1.0.0-beta.zip)** from the release assets. GitHub's automatic source download and the archived upstream FrameGenNG manager are not BeamFG installers.

1. Run BeamNG once in DirectX 12 with the default user directory. Close the game and launcher.
2. Extract the `FrameGenNG-OptiFG` folder into the game directory next to `Bin64`. Run `Install.cmd` inside the extracted folder. Don't delete the folder.
3. Under **Options → Graphics**, select **FSR 3**, then **Frame Generation → 2x**. Select **Off** to disable frame gen.
4. Enable **Frame Gen FPS Counter** if desired. At 60 real and 60 additional generated callbacks per second the panel reads `BASE 60   GEN 120`. GEN is the combined callback rate. It does not measure monitor scanout. With FG off it reads zero.

The installer preserves the internal FrameGenNG names for upgrades. It archives recognized older files under OptiFG-backups in the game and user directories, including changes inside the dedicated mod directory. Back up personal modifications first. Do not mix DXGI wrappers. To remove BeamFG, close the game and run `Uninstall.cmd`. Previous versions stay archived.

## HUD and testing

v1.0.0-beta captures the scene three bindings before the learned final render-target binding. It restores that scene for interpolation and uses changed pixels from the composed image for the HUD. A zero-area ImGui draw keeps the UI pass active independently of counter visibility. If this pass is culled or reordered, ghosting or base-rate motion may return.

To report a problem, compare a steady camera pan with 2x enabled, the counter hidden, and FG off. Include the game build, GPU, driver, display mode and refresh rate. Remove personal paths and account details from attachments.

## Feedback and bug reports

Use the [issue chooser](https://github.com/belmehde/BeamFG/issues/new/choose) to report bugs, request features or ask for installation help. To share hardware test results, use the [GPU compatibility form](https://github.com/belmehde/BeamFG/issues/new?template=02-compatibility.yml). See the [compatibility tracker](docs/COMPATIBILITY.md) for recorded results.

## Credits and licensing

Modified 2026-12-26. FrameGenNG © 2026 [ragnarok179](https://github.com/ragnarok179/FrameGenNG). BeamFG is an independent community modification. See [NOTICE](NOTICE), [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md). FrameGenNG and BeamFG changes are GPL-3.0-or-later. [OptiScaler](https://github.com/optiscaler/OptiScaler) and AMD FidelityFX retain their respective licenses. See [runtime provenance](RUNTIMES.md) for the actual packaged hashes.

