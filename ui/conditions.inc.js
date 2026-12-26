    FrameGenNGDirectX12(values) {
      const api = String(SysInfo.videoAdapter.value || "").toLowerCase().replace(/[\s_-]/g, "")
      return ["dx12", "d3d12", "direct3d12", "directx12"].includes(api)
    },
    FrameGenNGNativeFSR3(values) {
      return values.GraphicAntialiasType === "fsr3"
    },
