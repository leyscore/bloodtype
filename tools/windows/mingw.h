// What mingw's d3d12.h says otherwise than Microsoft's: forced before `d3d12_win.c` by `tools/windows/build.sh`.
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#undef ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart
#undef ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart
#define ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(This, out) (This)->lpVtbl->GetCPUDescriptorHandleForHeapStart(This, out)
#define ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(This, out) (This)->lpVtbl->GetGPUDescriptorHandleForHeapStart(This, out)
