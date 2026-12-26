# BeamFG changelog

## v1.0.0-beta — initial public release

- Integrated Off / 2x and a separate counter switch into the native Graphics menu.
- Restored three-binding scene capture and removed the experimental GPU coverage fallback.
- Kept the BASE / GEN display independent of the invisible ImGui submission.
- Preserved the UTF-8 upgrade installer, backup paths and existing settings keys.

## Repository maintenance after v1.0.0-beta

- Separated BeamFG source, installer and UI from the archived FrameGenNG dependencies.
- Added the changelog and corrected documentation links in newly built packages.
- Replaced the upstream publishing workflow with BeamFG build verification.

## Roadmap

- Collect reproducible reports from other GPUs.
- Check capture ordering across game updates and display modes.
- Evaluate Vulkan separately using a Vulkan frame capture and compatible AMD runtime.
