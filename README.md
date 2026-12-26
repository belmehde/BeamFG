# BeamFG

**FSR 3.1 frame generation inside BeamNG.drive’s Graphics menu.** This unofficial fork of [FrameGenNG by ragnarok179](https://github.com/ragnarok179/FrameGenNG) brings 2× frame generation and an optional FPS counter to the game's regular FSR 3 upscaler on DirectX 12. No external settings overlay is required.

**v1.0.0-beta · Fix14 · Windows x64**  
[Build](#build-from-source) · [Install](#install-and-use) · [Compatibility](#compatibility) · [Changes](CHANGELOG.md)

## Compatibility

| Configuration | Status |
| --- | --- |
| BeamNG.drive 0.41, GTX 1070, DX12 Borderless, SDR | One player reported working 2× motion and clean HUD with Fix14 |
| Other GeForce GPUs including RTX 3050 Ti Laptop, Radeon and Intel Arc | Untested in this fork |
| Vulkan, HDR, DLSS and XeSS upscaling | Outside this build |

The HUD code expects an RGBA8 render target and a particular render order. Game updates and other graphics mods may change that order. Frame generation cannot fix slow physics or reduce simulation latency.

## Install and use

Use the generated **BeamFG-v1.0.0-beta.zip**. GitHub's automatic source download and the original FrameGenNG manager at the repository root are not BeamFG installers. If no packaged build is available, follow the build instructions below.

1. Run BeamNG once in DirectX 12 with the default user directory. Close the game and launcher.
2. Extract the complete `FrameGenNG-OptiFG` folder into the game directory next to `Bin64`. Run `Install.cmd` inside the extracted folder. Keep it for removal.
3. Launch with mods enabled. Under **Options → Graphics**, select **FSR 3**, then **Frame Generation → 2x**. Select **Off** to stop interpolation.
4. Enable **Frame Gen FPS Counter** if desired. At 60 real and 60 additional generated callbacks per second the panel reads `BASE 60   GEN 120`. GEN is the combined callback rate. It does not measure monitor scanout. With FG off it reads zero.

The installer preserves the internal FrameGenNG names for upgrades. It archives recognized older files under OptiFG-backups in the game and user directories, including changes inside the dedicated mod directory. Back up personal modifications first. Do not mix DXGI wrappers. To remove BeamFG, close the game and run `Uninstall.cmd`. Previous versions stay archived.

## Build from source

Use a fresh checkout of this branch on Linux x86-64 with Python 3.10+, GNU binutils and venv. Run from the repository root.

```sh
python3 -m venv .venv
.venv/bin/python -m pip install pefile==2024.8.26 ziglang==0.13.0
.venv/bin/python optifg/build.py .
```

The build verifies the original [FrameGenNG 1.07](https://github.com/ragnarok179/FrameGenNG/tree/51900f2dcf075b43e511ae5e065e999f48dc8eb4) payload already in this fork. It compiles the HUD module, links it into a local copy of the exact upstream renderer and checks the result against the Fix14 manifest. The game executable and AMD runtime DLLs are unchanged. Output goes to `dist/`. Move an existing output folder before rebuilding.

The fork changes live in [optifg](optifg). The original manager, release workflow and root VERSION belong to upstream. Use the BeamFG build script for this variant. The beta package omits the historical Fix4 recovery profile.

## HUD and testing

Fix14 captures the scene three bindings before the learned final render-target binding. It restores that scene for interpolation and uses changed pixels from the composed image for the HUD. A zero-area ImGui draw keeps the UI pass active independently of counter visibility. If this pass is culled or reordered, ghosting or base-rate motion may return.

To report a problem, compare a steady camera pan with 2x enabled, the counter hidden, and FG off. Include the game build, GPU, driver, display mode and refresh rate. Remove personal paths and account details from attachments.

## Credits and licensing

Modified 2026-12-26. FrameGenNG © 2026 [ragnarok179](https://github.com/ragnarok179/FrameGenNG). BeamFG is an independent community modification. See [NOTICE](NOTICE), [LICENSE](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md). FrameGenNG and BeamFG changes are GPL-3.0-or-later. [OptiScaler](https://github.com/optiscaler/OptiScaler) and AMD FidelityFX retain their respective licenses. See [runtime provenance](optifg/RUNTIMES.md) for the actual packaged hashes.
