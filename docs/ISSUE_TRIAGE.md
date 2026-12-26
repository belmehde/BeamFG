# Issue triage

Use the [issue chooser](https://github.com/belmehde/BeamFG/issues/new/choose) to select bug, GPU compatibility, feature or installation support. Existing GitHub labels are assigned automatically by the forms: bug, help wanted, enhancement and question respectively.

Suggested additional labels for the maintainer to create in [Labels](https://github.com/belmehde/BeamFG/labels):

| Label | Color (hex) | Purpose |
| --- | --- | --- |
| renderer: DX12 | 2563eb | DirectX 12 |
| renderer: Vulkan | b91c1c | Experimental Vulkan path |
| HUD / UI | 9333ea | HUD or menu issues |
| frame generation | 15803d | FG activation or interpolation |
| performance | a16207 | FPS, latency or pacing |
| crash | dc2626 | Crash or freeze |
| installation | 0369a1 | Install, upgrade or removal |
| GPU compatibility | 0f766e | Hardware testing |
| needs testing | 737373 | Awaiting reproduction |
| needs logs | 9a3412 | Additional evidence needed |
| confirmed | 15803d | Reproduced issue |
| fixed | 15803d | Fix available |

Check duplicates, distinguish supported from unsupported configurations and record the affected version. Request logs only when useful, and remind reporters to redact personal data. Close fixed issues with a link to the relevant commit or release. Do not mark GPU reports as confirmed unless there is adequate evidence.
