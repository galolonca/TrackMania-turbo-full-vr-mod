.686
.model flat, C
OPTION CASEMAP:NONE

EXTERN g_realD3D11Procs:DWORD
EXTERN ResolveRealD3D11Proc:PROC

.CODE

D3D11_ThunkSlowDispatch PROC
    push ecx
    push edx
    push eax
    call ResolveRealD3D11Proc
    add esp, 4
    pop edx
    pop ecx

    test eax, eax
    jz short thunk_fail
    jmp eax
thunk_fail:
    mov eax, 80004005h
    ret
D3D11_ThunkSlowDispatch ENDP

DEFINE_THUNK MACRO name, idx
Fwd_&name PROC
    mov eax, DWORD PTR [g_realD3D11Procs + (idx * 4)]
    test eax, eax
    jz short @F
    jmp eax
@@:
    mov eax, idx
    jmp D3D11_ThunkSlowDispatch
Fwd_&name ENDP
ENDM

DEFINE_THUNK D3D11CreateDeviceForD3D12, 0
DEFINE_THUNK D3DKMTCloseAdapter, 1
DEFINE_THUNK D3DKMTDestroyAllocation, 2
DEFINE_THUNK D3DKMTDestroyContext, 3
DEFINE_THUNK D3DKMTDestroyDevice, 4
DEFINE_THUNK D3DKMTDestroySynchronizationObject, 5
DEFINE_THUNK D3DKMTPresent, 6
DEFINE_THUNK D3DKMTQueryAdapterInfo, 7
DEFINE_THUNK D3DKMTSetDisplayPrivateDriverFormat, 8
DEFINE_THUNK D3DKMTSignalSynchronizationObject, 9
DEFINE_THUNK D3DKMTUnlock, 10
DEFINE_THUNK D3DKMTWaitForSynchronizationObject, 11
DEFINE_THUNK EnableFeatureLevelUpgrade, 12
DEFINE_THUNK OpenAdapter10, 13
DEFINE_THUNK OpenAdapter10_2, 14
DEFINE_THUNK CreateDirect3D11DeviceFromDXGIDevice, 15
DEFINE_THUNK CreateDirect3D11SurfaceFromDXGISurface, 16
DEFINE_THUNK D3D11CoreCreateDevice, 17
DEFINE_THUNK D3D11CoreCreateLayeredDevice, 18
DEFINE_THUNK D3D11CoreGetLayeredDeviceSize, 19
DEFINE_THUNK D3D11CoreRegisterLayers, 20
DEFINE_THUNK D3D11On12CreateDevice, 21
DEFINE_THUNK D3DKMTCreateAllocation, 22
DEFINE_THUNK D3DKMTCreateContext, 23
DEFINE_THUNK D3DKMTCreateDevice, 24
DEFINE_THUNK D3DKMTCreateSynchronizationObject, 25
DEFINE_THUNK D3DKMTEscape, 26
DEFINE_THUNK D3DKMTGetContextSchedulingPriority, 27
DEFINE_THUNK D3DKMTGetDeviceState, 28
DEFINE_THUNK D3DKMTGetDisplayModeList, 29
DEFINE_THUNK D3DKMTGetMultisampleMethodList, 30
DEFINE_THUNK D3DKMTGetRuntimeData, 31
DEFINE_THUNK D3DKMTGetSharedPrimaryHandle, 32
DEFINE_THUNK D3DKMTLock, 33
DEFINE_THUNK D3DKMTOpenAdapterFromHdc, 34
DEFINE_THUNK D3DKMTOpenResource, 35
DEFINE_THUNK D3DKMTQueryAllocationResidency, 36
DEFINE_THUNK D3DKMTQueryResourceInfo, 37
DEFINE_THUNK D3DKMTRender, 38
DEFINE_THUNK D3DKMTSetAllocationPriority, 39
DEFINE_THUNK D3DKMTSetContextSchedulingPriority, 40
DEFINE_THUNK D3DKMTSetDisplayMode, 41
DEFINE_THUNK D3DKMTSetGammaRamp, 42
DEFINE_THUNK D3DKMTSetVidPnSourceOwner, 43
DEFINE_THUNK D3DKMTWaitForVerticalBlankEvent, 44
DEFINE_THUNK D3DPerformance_BeginEvent, 45
DEFINE_THUNK D3DPerformance_EndEvent, 46
DEFINE_THUNK D3DPerformance_GetStatus, 47
DEFINE_THUNK D3DPerformance_SetMarker, 48

END
