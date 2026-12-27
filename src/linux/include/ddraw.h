/* DirectDraw 1's structures and method lists, as the game was built against them. */
#pragma once
#include <windows.h>
typedef struct IUnknown IUnknown; typedef struct IDirectDrawClipper IDirectDrawClipper;
typedef struct { DWORD dwColorSpaceLowValue, dwColorSpaceHighValue; } DDCOLORKEY;
typedef struct { DWORD dwCaps; } DDSCAPS;
typedef struct { DWORD dwSize, dwFlags, dwFourCC, dwRGBBitCount, dwRBitMask, dwGBitMask, dwBBitMask, dwRGBAlphaBitMask; } DDPIXELFORMAT;
typedef struct { DWORD dwSize, dwFlags, dwHeight, dwWidth; LONG lPitch; DWORD dwBackBufferCount, dwMipMapCount, dwAlphaBitDepth, dwReserved; LPVOID lpSurface;
    DDCOLORKEY ddckCKDestOverlay, ddckCKDestBlt, ddckCKSrcOverlay, ddckCKSrcBlt; DDPIXELFORMAT ddpfPixelFormat; DDSCAPS ddsCaps; } DDSURFACEDESC;
typedef struct { DWORD dwSize, r[19], dwFillColor; DDCOLORKEY dest, src; } DDBLTFX;
typedef struct { DWORD dwSize, dwCaps, dwCaps2, dwCKeyCaps, dwFXCaps, dwFXAlphaCaps, dwPalCaps, dwSVCaps, a[7], dwVidMemTotal, dwVidMemFree, b[16]; DDSCAPS ddsCaps; DWORD c[61]; } DDCAPS;
typedef struct DDBLTBATCH DDBLTBATCH; typedef struct DDOVERLAYFX DDOVERLAYFX;
_Static_assert(sizeof(DDSURFACEDESC) == 108 && sizeof(DDBLTFX) == 100 && sizeof(DDCAPS) == 380, "DirectDraw's sizes");
typedef struct { void* f[23]; } IDirectDrawVtbl; typedef struct { void* f[36]; } IDirectDrawSurfaceVtbl; typedef struct { void* f[7]; } IDirectDrawPaletteVtbl;
typedef struct { IDirectDrawVtbl* lpVtbl; } IDirectDraw; typedef struct { IDirectDrawSurfaceVtbl* lpVtbl; } IDirectDrawSurface; typedef struct { IDirectDrawPaletteVtbl* lpVtbl; } IDirectDrawPalette;
typedef HRESULT (CALLBACK *LPDDENUMMODESCALLBACK)(DDSURFACEDESC*, void*);
typedef HRESULT (CALLBACK *LPDDENUMSURFACESCALLBACK)(IDirectDrawSurface*, DDSURFACEDESC*, void*);
