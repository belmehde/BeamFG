#pragma once
#include <d3d12.h>
extern "C" void BeamInstall(ID3D12GraphicsCommandList*);
extern "C" void BeamArm(void* feature);
extern "C" bool BeamConsume(void* resource);
extern "C" void BeamConfigureSource(void*);
extern "C" bool BeamNeed(void*,void*);
extern "C" bool BeamRestore(void*,void*,ID3D12Resource*);
extern "C" void BeamCounter(UINT);
extern "C" void BeamMeterFolder(const wchar_t*);
