#pragma once

namespace lw {

enum class FitMode {
    Cover,
    Contain,
    Center,
};

struct NormalizedRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 1.0f;
    float h = 1.0f;
};

struct PixelRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

struct VideoRects {
    PixelRect src;
    PixelRect dest;
};

// Memory-conscious composition plan: render video into a buffer sized to the source (never
// larger than the desktop) and let DirectComposition place/scale that buffer on screen.
struct RenderPlan {
    int bufferWidth = 0;
    int bufferHeight = 0;
    PixelRect source;   // Crop drawn from the decoded video into the whole buffer.
    float scale = 1.0f; // Uniform DirectComposition scale.
    float offsetX = 0.0f;
    float offsetY = 0.0f;
};

// Returns the visible source crop and destination rectangle in output pixels.
NormalizedRect ComputeFitNorm(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode);
VideoRects ComputeVideoRects(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode);
RenderPlan ComputeRenderPlan(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode);

}  // namespace lw
