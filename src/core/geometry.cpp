#include "core/geometry.h"

#include <algorithm>
#include <cmath>

namespace lw {

NormalizedRect ComputeFitNorm(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode) {
    NormalizedRect out;
    if (videoWidth <= 0 || videoHeight <= 0 || targetWidth <= 0 || targetHeight <= 0) {
        return out;
    }

    const double videoAspect = static_cast<double>(videoWidth) / videoHeight;
    const double targetAspect = static_cast<double>(targetWidth) / targetHeight;

    if (mode == FitMode::Cover) {
        if (videoAspect > targetAspect) {
            // Video is wider than the screen: keep full height and crop sides.
            out.w = static_cast<float>(targetAspect / videoAspect);
            out.x = (1.0f - out.w) * 0.5f;
        } else {
            // Video is taller than the screen: keep full width and crop top/bottom.
            out.h = static_cast<float>(videoAspect / targetAspect);
            out.y = (1.0f - out.h) * 0.5f;
        }
        return out;
    }

    // Contain: letterbox or pillarbox inside the output.
    if (videoAspect > targetAspect) {
        out.h = static_cast<float>(targetAspect / videoAspect);
        out.y = (1.0f - out.h) * 0.5f;
    } else {
        out.w = static_cast<float>(videoAspect / targetAspect);
        out.x = (1.0f - out.w) * 0.5f;
    }
    return out;
}

VideoRects ComputeVideoRects(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode) {
    if (videoWidth <= 0 || videoHeight <= 0 || targetWidth <= 0 || targetHeight <= 0) {
        VideoRects safe;
        safe.src = {0, 0, std::max(videoWidth, 1), std::max(videoHeight, 1)};
        safe.dest = {0, 0, std::max(targetWidth, 1), std::max(targetHeight, 1)};
        return safe;
    }

    if (mode == FitMode::Center) {
        // Center: keep the video at its native pixel size. Crop equally from both sides when
        // it exceeds the screen; center it with black bars when it is smaller than the screen.
        const int visibleW = std::max(2, std::min(videoWidth, targetWidth) & ~1);
        const int visibleH = std::max(2, std::min(videoHeight, targetHeight) & ~1);
        VideoRects centered;
        centered.src.w = std::min(visibleW, videoWidth);
        centered.src.h = std::min(visibleH, videoHeight);
        centered.src.x = std::clamp(((videoWidth - centered.src.w) / 2) & ~1, 0, videoWidth - centered.src.w);
        centered.src.y = std::clamp(((videoHeight - centered.src.h) / 2) & ~1, 0, videoHeight - centered.src.h);
        centered.dest.w = std::min(centered.src.w, targetWidth);
        centered.dest.h = std::min(centered.src.h, targetHeight);
        centered.dest.x = std::max(0, (targetWidth - centered.dest.w) / 2);
        centered.dest.y = std::max(0, (targetHeight - centered.dest.h) / 2);
        return centered;
    }

    const NormalizedRect n = ComputeFitNorm(videoWidth, videoHeight, targetWidth, targetHeight, mode);
    VideoRects out;
    if (mode == FitMode::Cover) {
        // For cover, the normalized rectangle describes the visible part of the source.
        out.src.x = static_cast<int>(std::lround(n.x * videoWidth));
        out.src.y = static_cast<int>(std::lround(n.y * videoHeight));
        out.src.w = static_cast<int>(std::lround(n.w * videoWidth));
        out.src.h = static_cast<int>(std::lround(n.h * videoHeight));
        out.dest = {0, 0, targetWidth, targetHeight};
    } else {
        // For contain, the whole source is shown inside the normalized destination.
        out.src = {0, 0, videoWidth, videoHeight};
        out.dest.x = static_cast<int>(std::lround(n.x * targetWidth));
        out.dest.y = static_cast<int>(std::lround(n.y * targetHeight));
        out.dest.w = static_cast<int>(std::lround(n.w * targetWidth));
        out.dest.h = static_cast<int>(std::lround(n.h * targetHeight));
    }

    // Keep rectangles strictly inside their surfaces; even-sized source keeps NV12 chroma aligned.
    out.src.w = std::clamp(out.src.w, 2, videoWidth);
    out.src.h = std::clamp(out.src.h, 2, videoHeight);
    out.src.w &= ~1;
    out.src.h &= ~1;
    if (out.src.x + out.src.w > videoWidth) out.src.x = videoWidth - out.src.w;
    if (out.src.y + out.src.h > videoHeight) out.src.y = videoHeight - out.src.h;
    out.src.x = std::max(0, out.src.x & ~1);
    out.src.y = std::max(0, out.src.y & ~1);

    out.dest.w = std::clamp(out.dest.w, 1, targetWidth);
    out.dest.h = std::clamp(out.dest.h, 1, targetHeight);
    out.dest.x = std::clamp(out.dest.x, 0, targetWidth - out.dest.w);
    out.dest.y = std::clamp(out.dest.y, 0, targetHeight - out.dest.h);
    return out;
}

RenderPlan ComputeRenderPlan(int videoWidth, int videoHeight, int targetWidth, int targetHeight, FitMode mode) {
    RenderPlan plan;
    if (videoWidth <= 0 || videoHeight <= 0 || targetWidth <= 0 || targetHeight <= 0) {
        plan.bufferWidth = std::max(2, targetWidth & ~1);
        plan.bufferHeight = std::max(2, targetHeight & ~1);
        plan.source = {0, 0, std::max(videoWidth, 1), std::max(videoHeight, 1)};
        return plan;
    }

    if (mode == FitMode::Center) {
        // Native-pixel center mode: the buffer holds only the centered native-size visible crop.
        int bw = std::min(videoWidth, targetWidth);
        int bh = std::min(videoHeight, targetHeight);
        bw = (bw >= 2) ? (bw & ~1) : bw;
        bh = (bh >= 2) ? (bh & ~1) : bh;
        int sx = std::max(0, (videoWidth - bw) / 2) & ~1;
        int sy = std::max(0, (videoHeight - bh) / 2) & ~1;
        sx = std::min(sx, videoWidth - bw);
        sy = std::min(sy, videoHeight - bh);
        plan.bufferWidth = bw;
        plan.bufferHeight = bh;
        plan.source = {sx, sy, bw, bh};
        plan.scale = 1.0f;
        plan.offsetX = static_cast<float>((targetWidth - bw) / 2);
        plan.offsetY = static_cast<float>((targetHeight - bh) / 2);
        return plan;
    }

    // Cover/Contain keep the full decoded frame and cap the buffer at the largest even-aligned
    // size that fits the desktop without upscaling. DirectComposition performs the final scale.
    const double fit = std::min({1.0, static_cast<double>(targetWidth) / videoWidth,
                                 static_cast<double>(targetHeight) / videoHeight});
    const int maxBw = std::max(2, std::min(videoWidth, targetWidth) & ~1);
    const int maxBh = std::max(2, std::min(videoHeight, targetHeight) & ~1);
    int bw = static_cast<int>(std::floor(videoWidth * fit + 0.5));
    int bh = static_cast<int>(std::floor(videoHeight * fit + 0.5));
    bw = std::clamp(bw & ~1, 2, maxBw);
    bh = std::clamp(bh & ~1, 2, maxBh);

    const double coverScale = std::max(static_cast<double>(targetWidth) / bw, static_cast<double>(targetHeight) / bh);
    const double containScale = std::min(static_cast<double>(targetWidth) / bw, static_cast<double>(targetHeight) / bh);
    const double scale = (mode == FitMode::Cover) ? coverScale : containScale;
    plan.bufferWidth = bw;
    plan.bufferHeight = bh;
    plan.source = {0, 0, videoWidth, videoHeight};
    plan.scale = static_cast<float>(scale);
    plan.offsetX = static_cast<float>((targetWidth - bw * scale) * 0.5);
    plan.offsetY = static_cast<float>((targetHeight - bh * scale) * 0.5);
    return plan;
}

}  // namespace lw
