/* Windows port: Copyright (C) 2026 Ayoub Assouar
   SPDX-License-Identifier: GPL-2.0-only */
/* DirectX 12 video backend for id Software's linuxdoom-1.10.
   The game renders 320x200 8-bit; we apply the palette, upload it as a
   texture and draw a 4:3 letterboxed quad with nearest-neighbor sampling. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "doomstat.h"
#include "i_system.h"
#include "i_video.h"
#include "v_video.h"
#include "m_argv.h"
#include "d_main.h"
#include "i_window.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef COBJMACROS
#define COBJMACROS
#endif
#ifndef CINTERFACE
#define CINTERFACE
#endif
/* rpcndr.h (pulled in by d3d12.h) also typedefs "boolean"; rename it out of
   the way of DOOM's enum boolean from doomtype.h, which is already included. */
#define boolean doom_win32_boolean
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#undef boolean

#define FRAME_COUNT 2
#define CHECKHR(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) I_Error("D3D12 error 0x%08lx at line %d", (unsigned long)hr_, __LINE__); } while (0)

static ID3D12Device *device;
static ID3D12CommandQueue *queue;
static IDXGISwapChain3 *swapchain;
static ID3D12DescriptorHeap *rtvHeap;
static ID3D12DescriptorHeap *srvHeap;
static ID3D12Resource *renderTargets[FRAME_COUNT];
static ID3D12CommandAllocator *alloc[FRAME_COUNT];
static ID3D12GraphicsCommandList *cmd;
static ID3D12Fence *fence;
static HANDLE fenceEvent;
static UINT64 fenceValue;
static UINT64 frameFence[FRAME_COUNT];
static UINT frameIndex;
static UINT rtvDescSize;
static ID3D12RootSignature *rootSig;
static ID3D12PipelineState *pso;
static ID3D12Resource *texture;
static ID3D12Resource *uploadBuf;
static UINT8 *uploadPtr;
static D3D12_VIEWPORT viewport;
static D3D12_RECT scissor;

static uint32_t palette32[256];
static int ready;
static unsigned long frames;
static int winw = 960, winh = 720;

static const char *shader_src =
"struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD; };\n"
"VSOut VSMain(uint vid : SV_VertexID) {\n"
"  float2 p = float2((vid & 1) * 4.0 - 1.0, (vid & 2) * 2.0 - 1.0);\n"
"  VSOut o; o.pos = float4(p, 0, 1); o.uv = float2((vid & 1) * 2.0, 1.0 - (vid & 2));\n"
"  return o;\n"
"}\n"
"Texture2D tex0 : register(t0);\n"
"SamplerState samp0 : register(s0);\n"
"float4 PSMain(VSOut i) : SV_Target { return tex0.Sample(samp0, i.uv); }\n";

static void wait_gpu(void)
{
    UINT64 v = ++fenceValue;
    CHECKHR(ID3D12CommandQueue_Signal(queue, fence, v));
    if (ID3D12Fence_GetCompletedValue(fence) < v) {
        CHECKHR(ID3D12Fence_SetEventOnCompletion(fence, v, fenceEvent));
        WaitForSingleObject(fenceEvent, INFINITE);
    }
}

static void wait_frame(UINT idx)
{
    UINT64 v = frameFence[idx];
    if (v && ID3D12Fence_GetCompletedValue(fence) < v) {
        CHECKHR(ID3D12Fence_SetEventOnCompletion(fence, v, fenceEvent));
        WaitForSingleObject(fenceEvent, INFINITE);
    }
}

static void create_rtv(void)
{
    D3D12_CPU_DESCRIPTOR_HANDLE rtv;
    UINT i;
    ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtvHeap, &rtv);
    for (i = 0; i < FRAME_COUNT; i++) {
        CHECKHR(IDXGISwapChain3_GetBuffer(swapchain, i, &IID_ID3D12Resource, (void **)&renderTargets[i]));
        ID3D12Device_CreateRenderTargetView(device, renderTargets[i], NULL, rtv);
        rtv.ptr += rtvDescSize;
    }
}

static void release_rtv(void)
{
    UINT i;
    for (i = 0; i < FRAME_COUNT; i++) {
        if (renderTargets[i]) { ID3D12Resource_Release(renderTargets[i]); renderTargets[i] = NULL; }
    }
}

static void make_viewport(void)
{
    int w, h, x, y;
    win_size(&winw, &winh);
    w = winw; h = w * 3 / 4;
    if (h > winh) { h = winh; w = h * 4 / 3; }
    x = (winw - w) / 2;
    y = (winh - h) / 2;
    viewport.TopLeftX = (float)x;
    viewport.TopLeftY = (float)y;
    viewport.Width = (float)w;
    viewport.Height = (float)h;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    scissor.left = 0; scissor.top = 0; scissor.right = winw; scissor.bottom = winh;
}

static void resize_swapchain(void)
{
    wait_gpu();
    release_rtv();
    CHECKHR(IDXGISwapChain3_ResizeBuffers(swapchain, FRAME_COUNT, 0, 0, DXGI_FORMAT_UNKNOWN, 0));
    frameIndex = IDXGISwapChain3_GetCurrentBackBufferIndex(swapchain);
    create_rtv();
    make_viewport();
    win_resized = 0;
}

static void init_d3d12(void)
{
    HWND hwnd = NULL;
    IDXGIFactory4 *factory = NULL;
    ID3DBlob *vs = NULL, *ps = NULL, *err = NULL;
    HRESULT hr;
    D3D12_COMMAND_QUEUE_DESC qd = {0};
    DXGI_SWAP_CHAIN_DESC1 sd = {0};
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0};
    D3D12_ROOT_PARAMETER rp = {0};
    D3D12_DESCRIPTOR_RANGE range = {0};
    D3D12_STATIC_SAMPLER_DESC samp = {0};
    D3D12_ROOT_SIGNATURE_DESC rsd = {0};
    ID3DBlob *sig = NULL;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {0};
    D3D12_HEAP_PROPERTIES heap = {0};
    D3D12_RESOURCE_DESC rd = {0};
    D3D12_SHADER_RESOURCE_VIEW_DESC srvd = {0};

    win_surface((void **)&hwnd);
    CHECKHR(CreateDXGIFactory1(&IID_IDXGIFactory4, (void **)&factory));

    hr = D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&device);
    if (FAILED(hr)) {
        IDXGIAdapter *warp = NULL;
        CHECKHR(IDXGIFactory4_EnumWarpAdapter(factory, &IID_IDXGIAdapter, (void **)&warp));
        CHECKHR(D3D12CreateDevice((IUnknown *)warp, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&device));
        IDXGIAdapter_Release(warp);
        printf("I_InitGraphics: DX12 WARP adapter\n");
    } else {
        printf("I_InitGraphics: DX12 hardware device\n");
    }

    qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    CHECKHR(ID3D12Device_CreateCommandQueue(device, &qd, &IID_ID3D12CommandQueue, (void **)&queue));

    win_size(&winw, &winh);
    sd.BufferCount = FRAME_COUNT;
    sd.Width = winw; sd.Height = winh;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.SampleDesc.Count = 1;
    {
        IDXGISwapChain1 *sc1 = NULL;
        CHECKHR(IDXGIFactory4_CreateSwapChainForHwnd(factory, (IUnknown *)queue, hwnd, &sd, NULL, NULL, &sc1));
        CHECKHR(IDXGISwapChain1_QueryInterface(sc1, &IID_IDXGISwapChain3, (void **)&swapchain));
        IDXGISwapChain1_Release(sc1);
    }
    IDXGIFactory4_MakeWindowAssociation(factory, hwnd, DXGI_MWA_NO_ALT_ENTER);
    IDXGIFactory4_Release(factory);
    frameIndex = IDXGISwapChain3_GetCurrentBackBufferIndex(swapchain);

    hd.NumDescriptors = FRAME_COUNT;
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    CHECKHR(ID3D12Device_CreateDescriptorHeap(device, &hd, &IID_ID3D12DescriptorHeap, (void **)&rtvHeap));
    rtvDescSize = ID3D12Device_GetDescriptorHandleIncrementSize(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    hd.NumDescriptors = 1;
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    CHECKHR(ID3D12Device_CreateDescriptorHeap(device, &hd, &IID_ID3D12DescriptorHeap, (void **)&srvHeap));
    create_rtv();

    { UINT i; for (i = 0; i < FRAME_COUNT; i++)
        CHECKHR(ID3D12Device_CreateCommandAllocator(device, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&alloc[i])); }

    /* Root signature: one descriptor table (SRV t0) + one static sampler */
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    rp.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    rp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rp.DescriptorTable.NumDescriptorRanges = 1;
    rp.DescriptorTable.pDescriptorRanges = &range;
    samp.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    samp.ShaderRegister = 0;
    samp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    rsd.NumParameters = 1; rsd.pParameters = &rp;
    rsd.NumStaticSamplers = 1; rsd.pStaticSamplers = &samp;
    rsd.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    CHECKHR(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err));
    CHECKHR(ID3D12Device_CreateRootSignature(device, 0, ID3D10Blob_GetBufferPointer(sig), ID3D10Blob_GetBufferSize(sig), &IID_ID3D12RootSignature, (void **)&rootSig));
    ID3D10Blob_Release(sig);

    hr = D3DCompile(shader_src, strlen(shader_src), "doom.hlsl", NULL, NULL, "VSMain", "vs_5_0", 0, 0, &vs, &err);
    if (FAILED(hr)) { if (err) { I_Error("VS compile: %s", (char*)ID3D10Blob_GetBufferPointer(err)); } I_Error("VS compile failed"); }
    hr = D3DCompile(shader_src, strlen(shader_src), "doom.hlsl", NULL, NULL, "PSMain", "ps_5_0", 0, 0, &ps, &err);
    if (FAILED(hr)) { if (err) { I_Error("PS compile: %s", (char*)ID3D10Blob_GetBufferPointer(err)); } I_Error("PS compile failed"); }

    pd.pRootSignature = rootSig;
    pd.VS.pShaderBytecode = ID3D10Blob_GetBufferPointer(vs); pd.VS.BytecodeLength = ID3D10Blob_GetBufferSize(vs);
    pd.PS.pShaderBytecode = ID3D10Blob_GetBufferPointer(ps); pd.PS.BytecodeLength = ID3D10Blob_GetBufferSize(ps);
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pd.SampleMask = UINT_MAX;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1;
    pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
    pd.SampleDesc.Count = 1;
    CHECKHR(ID3D12Device_CreateGraphicsPipelineState(device, &pd, &IID_ID3D12PipelineState, (void **)&pso));
    ID3D10Blob_Release(vs); ID3D10Blob_Release(ps);

    CHECKHR(ID3D12Device_CreateCommandList(device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc[0], pso, &IID_ID3D12GraphicsCommandList, (void **)&cmd));
    CHECKHR(ID3D12GraphicsCommandList_Close(cmd));

    /* Texture: 320x200 RGBA, default heap */
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    rd.Width = SCREENWIDTH; rd.Height = SCREENHEIGHT; rd.DepthOrArraySize = 1;
    rd.MipLevels = 1; rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    CHECKHR(ID3D12Device_CreateCommittedResource(device, &heap, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void **)&texture));

    /* Upload buffer (row-pitch aligned to 256) */
    {
        UINT64 uploadSize = ((SCREENWIDTH * 4 + 255) & ~255) * SCREENHEIGHT;
        D3D12_HEAP_PROPERTIES uheap = {0};
        D3D12_RESOURCE_DESC brd = {0};
        uheap.Type = D3D12_HEAP_TYPE_UPLOAD;
        brd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        brd.Width = uploadSize; brd.Height = 1; brd.DepthOrArraySize = 1;
        brd.MipLevels = 1; brd.SampleDesc.Count = 1; brd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        CHECKHR(ID3D12Device_CreateCommittedResource(device, &uheap, D3D12_HEAP_FLAG_NONE, &brd, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void **)&uploadBuf));
        { D3D12_RANGE rr = {0, 0}; CHECKHR(ID3D12Resource_Map(uploadBuf, 0, &rr, (void **)&uploadPtr)); }
    }

    srvd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    srvd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MipLevels = 1;
    {
        D3D12_CPU_DESCRIPTOR_HANDLE srv;
        ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(srvHeap, &srv);
        ID3D12Device_CreateShaderResourceView(device, texture, &srvd, srv);
    }

    CHECKHR(ID3D12Device_CreateFence(device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&fence));
    fenceEvent = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!fenceEvent) I_Error("CreateEvent failed");

    make_viewport();
}
static void upload_frame(const uint32_t *src)
{
    /* Copy 320x200 RGBA into the upload buffer with 256-byte row pitch */
    UINT rowPitch = (SCREENWIDTH * 4 + 255) & ~255;
    int y;
    for (y = 0; y < SCREENHEIGHT; y++)
        memcpy(uploadPtr + y * rowPitch, src + y * SCREENWIDTH, SCREENWIDTH * 4);
}

static void present_frame(void)
{
    D3D12_RESOURCE_BARRIER bar = {0};
    D3D12_TEXTURE_COPY_LOCATION dst = {0}, src = {0};
    D3D12_CPU_DESCRIPTOR_HANDLE rtv;
    ID3D12DescriptorHeap *heaps[] = { srvHeap };
    UINT rowPitch = (SCREENWIDTH * 4 + 255) & ~255;
    HRESULT hr;

    if (win_resized) resize_swapchain();
    wait_frame(frameIndex);
    CHECKHR(ID3D12CommandAllocator_Reset(alloc[frameIndex]));
    CHECKHR(ID3D12GraphicsCommandList_Reset(cmd, alloc[frameIndex], pso));

    /* upload -> texture */
    bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition.pResource = texture;
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    ID3D12GraphicsCommandList_ResourceBarrier(cmd, 1, &bar);

    dst.pResource = texture; dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; dst.SubresourceIndex = 0;
    src.pResource = uploadBuf; src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint.Offset = 0;
    src.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    src.PlacedFootprint.Footprint.Width = SCREENWIDTH;
    src.PlacedFootprint.Footprint.Height = SCREENHEIGHT;
    src.PlacedFootprint.Footprint.Depth = 1;
    src.PlacedFootprint.Footprint.RowPitch = rowPitch;
    ID3D12GraphicsCommandList_CopyTextureRegion(cmd, &dst, 0, 0, 0, &src, NULL);

    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    ID3D12GraphicsCommandList_ResourceBarrier(cmd, 1, &bar);

    /* backbuffer -> render target */
    bar.Transition.pResource = renderTargets[frameIndex];
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    ID3D12GraphicsCommandList_ResourceBarrier(cmd, 1, &bar);

    ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtvHeap, &rtv);
    rtv.ptr += frameIndex * rtvDescSize;
    {
        float clear[4] = {0,0,0,1};
        ID3D12GraphicsCommandList_ClearRenderTargetView(cmd, rtv, clear, 0, NULL);
    }
    ID3D12GraphicsCommandList_OMSetRenderTargets(cmd, 1, &rtv, FALSE, NULL);
    ID3D12GraphicsCommandList_SetDescriptorHeaps(cmd, 1, heaps);
    ID3D12GraphicsCommandList_SetGraphicsRootSignature(cmd, rootSig);
    {
        D3D12_GPU_DESCRIPTOR_HANDLE srv;
        ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(srvHeap, &srv);
        ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(cmd, 0, srv);
    }
    ID3D12GraphicsCommandList_RSSetViewports(cmd, 1, &viewport);
    ID3D12GraphicsCommandList_RSSetScissorRects(cmd, 1, &scissor);
    ID3D12GraphicsCommandList_IASetPrimitiveTopology(cmd, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D12GraphicsCommandList_DrawInstanced(cmd, 3, 1, 0, 0);

    bar.Transition.pResource = renderTargets[frameIndex];
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    ID3D12GraphicsCommandList_ResourceBarrier(cmd, 1, &bar);

    CHECKHR(ID3D12GraphicsCommandList_Close(cmd));
    { ID3D12CommandList *lists[] = { (ID3D12CommandList *)cmd }; ID3D12CommandQueue_ExecuteCommandLists(queue, 1, lists); }

    hr = IDXGISwapChain3_Present(swapchain, 1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) I_Error("D3D12 device lost");
    {
        UINT64 v = ++fenceValue;
        CHECKHR(ID3D12CommandQueue_Signal(queue, fence, v));
        frameFence[frameIndex] = v;
        frameIndex = IDXGISwapChain3_GetCurrentBackBufferIndex(swapchain);
    }
    frames++;
}

void I_InitGraphics(void)
{
    static char title[64];
    int i;
    if (ready) return;
    if (!win_open(winw, winh)) I_Error("cannot create window");
    init_d3d12();
    if (M_CheckParm("-fullscreen")) win_toggle_fullscreen();
    for (i = 0; i < 256; i++) palette32[i] = 0xFF000000u;
    sprintf(title, "DOOM (doom-windows-native, DX12)");
    ready = 1;
}

void I_ShutdownGraphics(void)
{
    UINT i;
    if (!ready) return;
    ready = 0;
    wait_gpu();
    printf("I_ShutdownGraphics: %lu frames presented\n", frames);
    if (uploadBuf) { D3D12_RANGE rr = {0,0}; ID3D12Resource_Unmap(uploadBuf, 0, &rr); ID3D12Resource_Release(uploadBuf); }
    if (texture) ID3D12Resource_Release(texture);
    if (pso) ID3D12PipelineState_Release(pso);
    if (rootSig) ID3D12RootSignature_Release(rootSig);
    for (i = 0; i < FRAME_COUNT; i++) if (alloc[i]) ID3D12CommandAllocator_Release(alloc[i]);
    if (cmd) ID3D12GraphicsCommandList_Release(cmd);
    release_rtv();
    if (srvHeap) ID3D12DescriptorHeap_Release(srvHeap);
    if (rtvHeap) ID3D12DescriptorHeap_Release(rtvHeap);
    if (swapchain) IDXGISwapChain3_Release(swapchain);
    if (queue) ID3D12CommandQueue_Release(queue);
    if (fence) ID3D12Fence_Release(fence);
    if (fenceEvent) CloseHandle(fenceEvent);
    if (device) ID3D12Device_Release(device);
    win_close();
}

void I_SetPalette(byte *pal)
{
    int i;
    for (i = 0; i < 256; i++) {
        uint32_t r = gammatable[usegamma][*pal++];
        uint32_t g = gammatable[usegamma][*pal++];
        uint32_t b = gammatable[usegamma][*pal++];
        palette32[i] = 0xFF000000u | (b << 16) | (g << 8) | r; /* DXGI BGRA */
    }
}

void I_FinishUpdate(void)
{
    static uint32_t frame[SCREENWIDTH * SCREENHEIGHT];
    int i;
    if (!ready) return;
    win_pump();
    for (i = 0; i < SCREENWIDTH * SCREENHEIGHT; i++)
        frame[i] = palette32[screens[0][i]];
    upload_frame(frame);
    present_frame();
}

void I_StartFrame(void) {}
void I_StartTic(void) { if (ready) win_pump(); }
void I_UpdateNoBlit(void) {}
void I_ReadScreen(byte *scr) { memcpy(scr, screens[0], SCREENWIDTH * SCREENHEIGHT); }
