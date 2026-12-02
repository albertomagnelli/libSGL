//
// Created by cabs on 02.12.2026.
//

#include "sgl/DefaultFont.hpp"

#include <sgl/sgl.hpp>
using namespace gl;
using namespace sgl;
int main() {
    auto start = GetTime();
    auto result = CreateWindow(1280,720,"Font Mesh",16);
    if (!result) {
        return EXIT_FAILURE;
    }
    const auto window = std::move(result.value());
    glEnable(GL_MULTISAMPLE);
    auto stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";
    start = GetTime();
    const Font   sdfFont = Font::LoadSdfFromMemory(GetDefaultFontData());
    stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";
    start = GetTime();
    const Font   msdfFont = Font::LoadMsdfFromMemory(GetDefaultFontData());
    stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";
    start = GetTime();
    const Font   bitmapSmall =
        Font::LoadBitmapFromMemory(GetDefaultFontData(), 15.0f);
    stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";
    start = GetTime();
    const Font   bitmapLarge =
        Font::LoadBitmapFromMemory(GetDefaultFontData(), 85.0f);
    stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";

    start = GetTime();
    auto   font3d = Font3d::FromMemory(GetDefaultFontData());
    stop = GetTime();
    SLOGI << "Duration: " << stop - start << " seconds";
    Batch2d batch;

    BeginBatch2d(&batch);
    DrawText(sdfFont, "Hallo SDF", {20,60}, 15.0f, Color{0,0,0,255});
    SetTextPixelSnap(true);
    DrawText(bitmapSmall, "Hallo Bitmap", {20,100}, 15.0f, Color{0,0,0,255});
    SetTextPixelSnap(false);
    DrawText(msdfFont, "Hallo MSDF", {20,140}, 15.0f, Color{0,0,0,255});

    DrawText(sdfFont, "Hallo SDF", {120,80}, 45.0f, Color{0,0,0,255});
    DrawText(bitmapLarge, "Hallo Bitmap", {120,140}, 45.0f, Color{0,0,0,255});
    DrawText(msdfFont, "Hallo MSDF", {120,200}, 45.0f, Color{0,0,0,255});

    DrawText(sdfFont, "Hallo SDF", {420,160}, 85.0f, Color{0,0,0,255});
    DrawText(bitmapLarge, "Hallo Bitmap", {420,300}, 85.0f, Color{0,0,0,255});
    DrawText(msdfFont, "Hallo MSDF", {620,440}, 85.0f, Color{0,0,0,255});

    EndBatch2d();


    glClearColor(0.4,0.6,0.8,1.0);
    while (!window->isCloseRequested()) {
        PollEvents();

        if (IsKeyDown(Key::Escape)) window->setCloseRequested(true);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginRender2d(&batch);
        EndRender2d();
        SwapBuffers();
    }
    return 0;
}