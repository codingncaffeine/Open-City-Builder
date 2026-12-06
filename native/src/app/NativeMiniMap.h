// The city view's corner minimap on the native application: NativeMiniMap.cpp.
#pragma once
#include <cstdint>

#include "gz/DrawContext.h"

namespace native {

void InstallMiniMapHost();   // replaces the generated stub host (after InstallStubHosts)

// The anti-aliased line of DrawLineAntialiased (Windows 0x00986670) on a locked 16- or 32-bit surface: clipped to the
// surface, then DrawLineAntialiasedNoClip (0x00985690). False when nothing is drawn. The minimap and the line chart use it.
bool DrawLineAntialiasedOnSurface(const gz::cGZBufferSurfaceDesc& surface, int x0, int y0, int x1, int y1,
                                  std::uint32_t colour);

}  // namespace native
