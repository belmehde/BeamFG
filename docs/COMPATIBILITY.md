# BeamFG hardware compatibility

This table tracks **reported results**, not guaranteed hardware support. The public beta targets Windows x64, BeamNG.drive 0.41, DirectX 12, regular FSR 3 and SDR.

| GPU | BeamFG / BeamNG version | Renderer / mode | Driver | FPS off / on | Result |
| --- | --- | --- | --- | --- | --- |
| NVIDIA GeForce GTX 1070 | v1.0.0-beta / 0.41 | DX12, borderless, SDR | Not recorded | Not recorded | Maintainer-tested working |
| Other NVIDIA, AMD and Intel GPUs | — | — | — | — | Awaiting reports |

Vulkan is experimental and unsupported in the public beta. No compatibility or performance claims are made for untested hardware.

## Submit results

Open a [GPU compatibility report](https://github.com/belmehde/BeamFG/issues/new?template=02-compatibility.yml).

Use the same scene, camera path, settings and measurement tool for FG Off and 2x. Include the exact versions, GPU, driver, renderer, upscaler, resolution, refresh rate and HDR state. Note artifacts, HUD ghosting, stutter, crashes and whether hiding the FPS counter changes the result. The GEN readout is the combined callback rate, not measured monitor scanout. Do not report it as verified displayed FPS.

Only reproducible reports should be added to the table. Link the original issue for community reports; distinguish maintainer testing from community testing.
