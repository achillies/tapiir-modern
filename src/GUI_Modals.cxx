#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include "imgui.h"
#include "GUI.hxx"
#include "FileIO.hxx"
#include <vector>
#include <cmath>

void ComputeIR(AppState& app) {
    // 1. Find longest active delay across all 6 taps
    unsigned int maxDelay = 256;
    for (int i = 0; i < 6; i++) {
        if (mtd->delaylen[i] > maxDelay) {
            maxDelay = mtd->delaylen[i];
        }
    }
    // Cap at 5 seconds (240,000 samples @ 48kHz) so UI stays instant
    maxDelay = std::min(maxDelay, 240000u);

    // Simulate 3x the longest tap so feedback repeats are visible
    unsigned int simSamples = std::max(512u, maxDelay * 3);
    int step = std::max(1, (int)(simSamples / 512));
    int totalFrames = 512 * step;

    // Power-of-2 ring buffer strictly larger than maxDelay
    int reqBufSize = 2048;
    while (reqBufSize <= (int)maxDelay) reqBufSize <<= 1;

    delete app.irMtd;
    app.irMtd = new MTD<float, short>(reqBufSize, 2, 6);
    app.irMtd->SetFilterCutoffs(mtd->GetHPCutoff(), mtd->GetLPCutoff());

    // Copy 8x9 gain matrix
    for (int j = 0; j < 8; j++) {
        for (int i = 0; i < 9; i++) {
            app.irMtd->SetGain(j, i, mtd->GetGain(j, i));
        }
    }
    // Copy tap lengths
    for (int i = 0; i < 6; i++) {
        app.irMtd->delaylen[i] = std::min((unsigned int)(reqBufSize - 1), (unsigned int)mtd->delaylen[i]);
    }

    // Run a single dry impulse (Left & Right) through the offline engine
    std::vector<short> tempBuf(totalFrames * 2, 0);
    tempBuf[0] = 32767;
    tempBuf[1] = 32767;
    app.irMtd->Apply(tempBuf.data(), totalFrames);

    // Peak-hold downsample into 512 display bins
    memset(app.irOutBuffer, 0, sizeof(app.irOutBuffer));
    for (int i = 0; i < 512; i++) {
        short peakL = 0, peakR = 0;
        for (int k = 0; k < step; k++) {
            int idx = (i * step + k) * 2;
            if (std::abs(tempBuf[idx]) > std::abs(peakL)) peakL = tempBuf[idx];
            if (std::abs(tempBuf[idx + 1]) > std::abs(peakR)) peakR = tempBuf[idx + 1];
        }
        app.irOutBuffer[i * 2]     = peakL;
        app.irOutBuffer[i * 2 + 1] = peakR;
    }
}

void DrawIRWindow(AppState& app) {
    if (!app.showIRWindow) return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                             ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);

    if (ImGui::Begin("Impulse Response (Live)", nullptr, flags)) {
        // Only recompute IR when any gain, delay length, or filter cutoff changed
        static float prevGains[8][9] = {};
        static delaylength_t prevDelays[6] = {};
        static float prevHP = -1.0f, prevLP = -1.0f;

        bool dirty = (prevHP != mtd->GetHPCutoff()) || (prevLP != mtd->GetLPCutoff());
        for (int i = 0; i < 6 && !dirty; i++) {
            if (prevDelays[i] != mtd->delaylen[i]) dirty = true;
        }
        for (int j = 0; j < 8 && !dirty; j++) {
            for (int i = 0; i < 9; i++) {
                if (prevGains[j][i] != mtd->GetGain(j, i)) { dirty = true; break; }
            }
        }

        if (dirty) {
            ComputeIR(app);
            prevHP = mtd->GetHPCutoff();
            prevLP = mtd->GetLPCutoff();
            for (int i = 0; i < 6; i++) prevDelays[i] = mtd->delaylen[i];
            for (int j = 0; j < 8; j++)
                for (int i = 0; i < 9; i++) prevGains[j][i] = mtd->GetGain(j, i);
        }

        // Match exact frame span simulated in ComputeIR
        unsigned int maxDelay = 256;
        for (int i = 0; i < 6; i++) maxDelay = std::max(maxDelay, (unsigned int)mtd->delaylen[i]);
        maxDelay = std::min(maxDelay, 240000u);
        unsigned int simSamples = std::max(512u, maxDelay * 3);
        int step = std::max(1, (int)(simSamples / 512));
        int totalFrames = 512 * step;
        float windowMs = (totalFrames / 48000.0f) * 1000.0f;

        ImGui::Text("Window: %.1f ms (%d samples)", windowMs, totalFrames);
        ImGui::SameLine();
        ImGui::TextDisabled("(Live stereo IR — Cyan: Left, Amber: Right)");
        ImGui::Separator();

        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImGui::GetContentRegionAvail();
        if (sz.x >= 40.0f && sz.y >= 40.0f) {
            ImDrawList* draw = ImGui::GetWindowDrawList();

            // Background & outer border
            draw->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(18, 20, 24, 255), 4.0f);
            draw->AddRect(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(60, 68, 80, 255), 4.0f);

            // Layout margins: left margin for dB labels, bottom margin for time labels
            float padLeft = 48.0f;
            float padRight = 14.0f;
            float padBottom = 22.0f;
            float plotX0 = pos.x + padLeft;
            float plotX1 = std::max(plotX0 + 10.0f, pos.x + sz.x - padRight);
            float plotW = plotX1 - plotX0;
            float plotH = std::max(20.0f, sz.y - padBottom);

            float ycL = pos.y + plotH * 0.25f;
            float ycR = pos.y + plotH * 0.75f;
            float halfLaneH = plotH * 0.21f;
            float scaleY = halfLaneH / 32768.0f;

            // Channel divider line
            float midSplitY = pos.y + plotH * 0.5f;
            draw->AddLine(ImVec2(pos.x, midSplitY), ImVec2(pos.x + sz.x, midSplitY), IM_COL32(45, 52, 62, 255), 1.0f);

            // --- 1. Vertical Time Gridlines ---
            float stepMs = 100.0f;
            if (windowMs <= 50.0f)        stepMs = 5.0f;
            else if (windowMs <= 150.0f)  stepMs = 10.0f;
            else if (windowMs <= 400.0f)  stepMs = 25.0f;
            else if (windowMs <= 800.0f)  stepMs = 50.0f;
            else if (windowMs <= 2000.0f) stepMs = 100.0f;
            else if (windowMs <= 5000.0f) stepMs = 250.0f;
            else                          stepMs = 1000.0f;

            ImU32 colTimeGrid = IM_COL32(255, 255, 255, 18);
            ImU32 colAxisText = IM_COL32(150, 160, 175, 210);

            for (float tMs = 0.0f; tMs <= windowMs + 0.001f; tMs += stepMs) {
                float normX = (windowMs > 0.0f) ? (tMs / windowMs) : 0.0f;
                float x = plotX0 + normX * plotW;
                if (x > plotX1 + 1.0f) break;

                draw->AddLine(ImVec2(x, pos.y + 4.0f), ImVec2(x, pos.y + plotH), colTimeGrid, 1.0f);

                char timeBuf[24];
                if (windowMs >= 2000.0f && stepMs >= 250.0f) {
                    std::snprintf(timeBuf, sizeof(timeBuf), "%.2fs", tMs / 1000.0f);
                } else {
                    std::snprintf(timeBuf, sizeof(timeBuf), "%.0fms", tMs);
                }
                draw->AddText(ImVec2(x - 12.0f, pos.y + plotH + 4.0f), colAxisText, timeBuf);
            }

            // --- 2. Horizontal dB Gridlines (Left & Right Channels) ---
            const float dbLevels[] = { 0.0f, -6.0f, -12.0f, -24.0f };
            ImU32 colDbMajor = IM_COL32(255, 255, 255, 28);
            ImU32 colDbMinor = IM_COL32(255, 255, 255, 13);

            // Center 0-amplitude baselines (-inf dB)
            draw->AddLine(ImVec2(plotX0, ycL), ImVec2(plotX1, ycL), IM_COL32(75, 85, 100, 255), 1.0f);
            draw->AddLine(ImVec2(plotX0, ycR), ImVec2(plotX1, ycR), IM_COL32(75, 85, 100, 255), 1.0f);
            draw->AddText(ImVec2(pos.x + 8.0f, ycL - 7.0f), colAxisText, "-inf");
            draw->AddText(ImVec2(pos.x + 8.0f, ycR - 7.0f), colAxisText, "-inf");

            for (float db : dbLevels) {
                float lin = std::pow(10.0f, db / 20.0f);
                float dy = lin * halfLaneH;
                ImU32 lineCol = (db == 0.0f || db == -6.0f) ? colDbMajor : colDbMinor;

                // Left channel +/- lines
                draw->AddLine(ImVec2(plotX0, ycL - dy), ImVec2(plotX1, ycL - dy), lineCol, 1.0f);
                draw->AddLine(ImVec2(plotX0, ycL + dy), ImVec2(plotX1, ycL + dy), lineCol, 1.0f);

                // Right channel +/- lines
                draw->AddLine(ImVec2(plotX0, ycR - dy), ImVec2(plotX1, ycR - dy), lineCol, 1.0f);
                draw->AddLine(ImVec2(plotX0, ycR + dy), ImVec2(plotX1, ycR + dy), lineCol, 1.0f);

                // Label upper dB markers (skip -24dB text to avoid crowding near -inf)
                if (db >= -12.0f) {
                    char dbBuf[16];
                    std::snprintf(dbBuf, sizeof(dbBuf), "%.0fdB", db);
                    draw->AddText(ImVec2(pos.x + 8.0f, ycL - dy - 7.0f), colAxisText, dbBuf);
                    draw->AddText(ImVec2(pos.x + 8.0f, ycR - dy - 7.0f), colAxisText, dbBuf);
                }
            }

            // --- 3. Stereo Impulse Peaks ---
            bool hasEchoes = false;
            for (int i = 0; i < 512; i++) {
                float x = plotX0 + (float(i) / 511.0f) * plotW;
                short sL = app.irOutBuffer[i * 2];
                short sR = app.irOutBuffer[i * 2 + 1];
                if (i > 0 && (std::abs(sL) > 50 || std::abs(sR) > 50)) hasEchoes = true;

                if (sL != 0) {
                    float valL = sL * scaleY;
                    draw->AddLine(ImVec2(x, ycL), ImVec2(x, ycL - valL), IM_COL32(56, 200, 240, 255), 2.0f);
                    draw->AddCircleFilled(ImVec2(x, ycL - valL), 2.5f, IM_COL32(140, 235, 255, 255));
                }
                if (sR != 0) {
                    float valR = sR * scaleY;
                    draw->AddLine(ImVec2(x, ycR), ImVec2(x, ycR - valR), IM_COL32(245, 165, 55, 255), 2.0f);
                    draw->AddCircleFilled(ImVec2(x, ycR - valR), 2.5f, IM_COL32(255, 215, 130, 255));
                }
            }

            // Channel headers
            draw->AddText(ImVec2(plotX0 + 8.0f, pos.y + 6.0f), IM_COL32(56, 200, 240, 255), "LEFT CHANNEL");
            draw->AddText(ImVec2(plotX0 + 8.0f, midSplitY + 6.0f), IM_COL32(245, 165, 55, 255), "RIGHT CHANNEL");

            // --- 4. Interactive Hover Crosshair & Time/dB Readout ---
            ImVec2 mouse = ImGui::GetMousePos();
            if (ImGui::IsWindowHovered() && mouse.x >= plotX0 && mouse.x <= plotX1 &&
                mouse.y >= pos.y && mouse.y <= pos.y + plotH) {
                float normX = (mouse.x - plotX0) / plotW;
                int bin = std::clamp((int)std::round(normX * 511.0f), 0, 511);
                float snapX = plotX0 + (float(bin) / 511.0f) * plotW;

                draw->AddLine(ImVec2(snapX, pos.y + 4.0f), ImVec2(snapX, pos.y + plotH),
                              IM_COL32(255, 255, 255, 110), 1.0f);

                float hoverMs = (float(bin) / 511.0f) * windowMs;
                int hoverSample = bin * step;
                float ampL = std::abs((float)app.irOutBuffer[bin * 2]) / 32768.0f;
                float ampR = std::abs((float)app.irOutBuffer[bin * 2 + 1]) / 32768.0f;
                float dbL = (ampL > 1e-5f) ? 20.0f * std::log10(ampL) : -100.0f;
                float dbR = (ampR > 1e-5f) ? 20.0f * std::log10(ampR) : -100.0f;

                ImGui::BeginTooltip();
                ImGui::Text("Time: %.1f ms (sample %d)", hoverMs, hoverSample);
                if (dbL <= -99.0f) ImGui::TextColored(ImVec4(0.22f, 0.78f, 0.94f, 1.0f), "L: -inf dB");
                else               ImGui::TextColored(ImVec4(0.22f, 0.78f, 0.94f, 1.0f), "L: %.1f dB (%.3f)", dbL, ampL);
                if (dbR <= -99.0f) ImGui::TextColored(ImVec4(0.96f, 0.65f, 0.22f, 1.0f), "R: -inf dB");
                else               ImGui::TextColored(ImVec4(0.96f, 0.65f, 0.22f, 1.0f), "R: %.1f dB (%.3f)", dbR, ampR);
                ImGui::EndTooltip();
            }

            if (!hasEchoes) {
                draw->AddText(ImVec2(plotX0 + plotW * 0.5f - 175.0f, midSplitY - 8.0f),
                IM_COL32(170, 175, 185, 255),
                "No delay echoes active (increase Tap Input/Output gains or click Ping-Pong)");
            }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
}

namespace {

struct SchematicLayout {
    ImVec2 origin;
    float W, H;
    float xInLabel, xRailL, xRailR, xFbBusBase;
    float xTapMixL, xTapMixR, xDelayL, xDelayR, xTapOutBus;
    float xOutMixL, xOutMixR, xOutEnd;
    float yInL, yInR, yBottomFb, topMargin, rowH;
    std::vector<float> vertRails;
};

SchematicLayout BuildSchematicLayout(ImVec2 origin, ImVec2 avail) {
    SchematicLayout L;
    L.origin     = origin;
    L.W          = std::max(avail.x, 1020.0f);
    L.H          = std::max(avail.y, 600.0f);
    L.xInLabel   = origin.x + 14.0f;
    L.xRailL     = origin.x + 92.0f;
    L.xRailR     = origin.x + 112.0f;
    L.xFbBusBase = origin.x + 138.0f;
    L.xTapMixL   = origin.x + 235.0f;
    L.xTapMixR   = origin.x + 395.0f;
    L.xDelayL    = origin.x + 415.0f;
    L.xDelayR    = origin.x + 585.0f;
    L.xTapOutBus = origin.x + 605.0f;
    L.xOutMixL   = origin.x + 690.0f;
    L.xOutMixR   = origin.x + 865.0f;
    L.xOutEnd    = origin.x + L.W - 18.0f;

    L.yInL       = origin.y + 22.0f;
    L.yInR       = origin.y + 42.0f;
    L.yBottomFb  = origin.y + L.H - 16.0f;
    L.topMargin  = origin.y + 62.0f;
    L.rowH       = (L.H - 96.0f) / 6.0f;

    L.vertRails = { L.xRailL, L.xRailR };
    for (int t = 0; t < 6; ++t) {
        L.vertRails.push_back(L.xFbBusBase + t * 12.0f);
        L.vertRails.push_back(L.xTapOutBus + t * 10.0f);
    }
    return L;
}

void DrawOperatorNode(ImDrawList* dl, ImVec2 c, float r, bool isMul, ImU32 stroke, ImU32 fill) {
    dl->AddCircleFilled(c, r, fill, 20);
    dl->AddCircle(c, r, stroke, 20, 1.4f);
    float d = r * 0.60f;
    if (isMul) {
        dl->AddLine({c.x - d, c.y - d}, {c.x + d, c.y + d}, stroke, 1.4f);
        dl->AddLine({c.x - d, c.y + d}, {c.x + d, c.y - d}, stroke, 1.4f);
    } else {
        dl->AddLine({c.x - d, c.y}, {c.x + d, c.y}, stroke, 1.4f);
        dl->AddLine({c.x, c.y - d}, {c.x, c.y + d}, stroke, 1.4f);
    }
}

void DrawDottedBox(ImDrawList* dl, ImVec2 pMin, ImVec2 pMax, ImU32 col) {
    const float step = 4.0f;
    for (float x = pMin.x; x < pMax.x; x += step * 2.0f) {
        dl->AddLine({x, pMin.y}, {std::min(x + step, pMax.x), pMin.y}, col, 1.0f);
        dl->AddLine({x, pMax.y}, {std::min(x + step, pMax.x), pMax.y}, col, 1.0f);
    }
    for (float y = pMin.y; y < pMax.y; y += step * 2.0f) {
        dl->AddLine({pMin.x, y}, {pMin.x, std::min(y + step, pMax.y)}, col, 1.0f);
        dl->AddLine({pMax.x, y}, {pMax.x, std::min(y + step, pMax.y)}, col, 1.0f);
    }
}

void DrawSchematicWire(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float jogX,
                       float gain, bool dimmed, bool bridgeArcs,
                       const std::vector<float>& vertRails) {
    float mag = std::fabs(gain);
    if (mag < 0.0001f) return;

    float thick = 1.1f + std::min(mag, 1.0f) * 2.1f;
    int alpha = dimmed ? 38 : 225;
    ImU32 col = (gain >= 0.0f) ? IM_COL32(56, 200, 240, alpha) : IM_COL32(245, 165, 55, alpha);

    dl->AddLine(p0, {jogX, p0.y}, col, thick);
    dl->AddLine({jogX, p0.y}, {jogX, p1.y}, col, thick);

    float x0 = std::min(jogX, p1.x);
    float x1 = std::max(jogX, p1.x);
    float curX = x0;
    const float arcR = 4.5f;

    if (bridgeArcs && !dimmed) {
        for (float rx : vertRails) {
            if (rx > curX + arcR + 1.5f && rx < x1 - arcR - 1.5f) {
                dl->AddLine({curX, p1.y}, {rx - arcR, p1.y}, col, thick);
                dl->PathArcTo({rx, p1.y}, arcR, 3.1415926f, 6.2831853f, 10);
                dl->PathStroke(col, 0, thick);
                curX = rx + arcR;
            }
        }
    }
    dl->AddLine({curX, p1.y}, {x1, p1.y}, col, thick);
}

void DrawInteractiveGainPopup(AppState& app, ImVec2 pos, int dstCh, int srcCh,
                              const char* label, bool isSavedMuteSlot, int tapIdx, bool isRight) {
    ImGui::SetCursorScreenPos({pos.x - 8.0f, pos.y - 8.0f});
    ImGui::PushID(dstCh * 64 + srcCh);
    bool clicked = ImGui::InvisibleButton("##gain_node", {16.0f, 16.0f});

    float curGain = isSavedMuteSlot
        ? (isRight ? app.taps[tapIdx].savedOutR : app.taps[tapIdx].savedOutL)
        : mtd->GetGain(dstCh, srcCh);

    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s: %+.2f\n(Click to edit)", label, curGain);
    if (clicked) ImGui::OpenPopup("NodeGainPopup");

    if (ImGui::BeginPopup("NodeGainPopup")) {
        ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "%s", label);
        float g = curGain;
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::SliderFloat("##val", &g, -1.0f, 1.0f, "%+.2f")) {
            if (isSavedMuteSlot) (isRight ? app.taps[tapIdx].savedOutR : app.taps[tapIdx].savedOutL) = g;
            else mtd->SetGain(dstCh, srcCh, g);
        }
        if (ImGui::Button("Zero (0.00)")) {
            if (isSavedMuteSlot) (isRight ? app.taps[tapIdx].savedOutR : app.taps[tapIdx].savedOutL) = 0.0f;
            else mtd->SetGain(dstCh, srcCh, 0.0f);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Invert (+/-)")) {
            float inv = -curGain;
            if (isSavedMuteSlot) (isRight ? app.taps[tapIdx].savedOutR : app.taps[tapIdx].savedOutL) = inv;
            else mtd->SetGain(dstCh, srcCh, inv);
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

void RenderCompactBusMode(AppState& app) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 sz = ImGui::GetContentRegionAvail();
    ImDrawList* d = ImGui::GetWindowDrawList();

    d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(20, 22, 27, 255), 4.0f);

    float sx = std::max(0.5f, sz.x / 640.0f);
    float midY = p.y + sz.y * 0.5f;

    d->AddRectFilled(ImVec2(p.x + 25 * sx, midY - 40), ImVec2(p.x + 115 * sx, midY + 40), IM_COL32(38, 70, 90, 255), 5.0f);
    d->AddText(ImVec2(p.x + 42 * sx, midY - 14), IM_COL32(255, 255, 255, 255), "STEREO\nINPUT");

    float busX = p.x + 185 * sx;
    d->AddLine(ImVec2(p.x + 115 * sx, midY), ImVec2(busX, midY), IM_COL32(100, 210, 240, 255), 2.0f);
    d->AddLine(ImVec2(busX, p.y + 30), ImVec2(busX, p.y + sz.y - 30), IM_COL32(100, 210, 240, 255), 3.0f);
    d->AddText(ImVec2(busX - 35, p.y + 10), IM_COL32(100, 210, 240, 255), "8x9 MIX MATRIX");

    int outL = mtd->ChannelID(0);
    int outR = mtd->ChannelID(1);
    float outMasterL = mtd->GetGain(outL, mtd->OverallID());
    float outMasterR = mtd->GetGain(outR, mtd->OverallID());

    float tapLeftX  = p.x + 245 * sx;
    float tapRightX = p.x + 415 * sx;
    float outBoxX   = p.x + 515 * sx;

    float dryL = std::fabs(mtd->GetGain(outL, mtd->ChannelID(0)) * outMasterL);
    float dryR = std::fabs(mtd->GetGain(outR, mtd->ChannelID(1)) * outMasterR);
    if (dryL > 0.01f) {
        d->AddLine(ImVec2(busX, midY - 12), ImVec2(outBoxX, midY - 22), IM_COL32(56, 200, 240, 140), 1.5f);
    }
    if (dryR > 0.01f) {
        d->AddLine(ImVec2(busX, midY + 12), ImVec2(outBoxX, midY + 22), IM_COL32(245, 165, 55, 140), 1.5f);
    }

    for (int i = 0; i < 6; i++) {
        float ty = p.y + 35 + i * ((sz.y - 70) / 5.0f);
        d->AddLine(ImVec2(busX, ty), ImVec2(tapLeftX, ty), IM_COL32(180, 180, 190, 255), 1.5f);

        float pan = app.taps[i].GetPanFromMTD(i);
        char panTag[12];
        if (std::fabs(pan) < 0.02f) snprintf(panTag, sizeof(panTag), "C");
        else if (pan < 0.0f) snprintf(panTag, sizeof(panTag), "L%.0f", -pan * 100.0f);
        else snprintf(panTag, sizeof(panTag), "R%.0f", pan * 100.0f);

        bool isSilenced = app.taps[i].hasSavedOut;
        ImU32 boxFill   = isSilenced ? IM_COL32(42, 38, 36, 255) : IM_COL32(65, 52, 34, 255);
        ImU32 boxBorder = isSilenced ? IM_COL32(130, 90, 85, 255) : IM_COL32(245, 165, 55, 255);

        d->AddRectFilled(ImVec2(tapLeftX, ty - 13), ImVec2(tapRightX, ty + 13), boxFill, 4.0f);
        d->AddRect(ImVec2(tapLeftX, ty - 13), ImVec2(tapRightX, ty + 13), boxBorder, 4.0f);

        char buf[56];
        snprintf(buf, sizeof(buf), "Tap %d (%u) [%s]%s", i + 1, mtd->delaylen[i], panTag, isSilenced ? " M" : "");
        d->AddText(ImVec2(tapLeftX + 7, ty - 7), IM_COL32(255, 230, 190, 255), buf);

        float fbX = tapRightX + (15 + i * 5) * sx;
        d->AddLine(ImVec2(tapRightX, ty), ImVec2(fbX, ty), IM_COL32(245, 165, 55, 150), 1.5f);
        d->AddLine(ImVec2(fbX, ty), ImVec2(fbX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 150), 1.5f);
        d->AddLine(ImVec2(fbX, p.y + sz.y - 18 - i * 2), ImVec2(busX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 150), 1.5f);

        float sendL = std::fabs(mtd->GetGain(outL, i) * outMasterL);
        float sendR = std::fabs(mtd->GetGain(outR, i) * outMasterR);
        if (sendL > 0.01f) {
            int alphaL = (int)std::clamp(sendL * 255.0f, 70.0f, 255.0f);
            d->AddLine(ImVec2(tapRightX, ty - 3), ImVec2(outBoxX, midY - 16), IM_COL32(56, 200, 240, alphaL), 1.5f + sendL * 1.5f);
        }
        if (sendR > 0.01f) {
            int alphaR = (int)std::clamp(sendR * 255.0f, 70.0f, 255.0f);
            d->AddLine(ImVec2(tapRightX, ty + 3), ImVec2(outBoxX, midY + 16), IM_COL32(245, 165, 55, alphaR), 1.5f + sendR * 1.5f);
        }
    }

    d->AddRectFilled(ImVec2(outBoxX, midY - 40), ImVec2(outBoxX + 100 * sx, midY + 40), IM_COL32(38, 90, 65, 255), 5.0f);
    d->AddText(ImVec2(outBoxX + 22 * sx, midY - 14), IM_COL32(255, 255, 255, 255), "STEREO\nOUTPUT");

    d->AddText(ImVec2(p.x + sz.x - 145, p.y + 10), IM_COL32(56, 200, 240, 255), "L Out");
    d->AddText(ImVec2(p.x + sz.x - 95, p.y + 10), IM_COL32(245, 165, 55, 255), "R Out");
}
int RenderSchematicTaps(ImDrawList* dl, const SchematicLayout& L, AppState& app, bool interactive) {
    auto& view = app.diagramView;
    int inL    = mtd->ChannelID(0);
    int inR    = mtd->ChannelID(1);
    int master = mtd->OverallID();
    int srcChannels[8]      = { inL, inR, 0, 1, 2, 3, 4, 5 };
    const char* srcNames[8] = { "Left In", "Right In", "Tap 1", "Tap 2", "Tap 3", "Tap 4", "Tap 5", "Tap 6" };

    bool filterActive = (mtd->GetHPCutoff() > 25.0f) || (mtd->GetLPCutoff() < 19500.0f);
    ImU32 colCyan  = IM_COL32(56, 200, 240, 235);
    ImU32 colAmber = IM_COL32(245, 165, 55, 235);
    ImU32 colText  = IM_COL32(225, 230, 240, 255);
    ImU32 colDim   = IM_COL32(115, 122, 135, 185);

    int nextHoveredTap = -1;
    for (int t = 0; t < 6; ++t) {
        float yTop = L.topMargin + t * L.rowH;
        float yBot = yTop + L.rowH - 8.0f;
        float yMid = (yTop + yBot) * 0.5f;

        bool isHovered = (view.hoveredTap == t);
        bool dimTap    = interactive && (view.hoveredTap != -1 && !isHovered);

        ImU32 boxCol = isHovered ? IM_COL32(110, 220, 255, 230) : IM_COL32(105, 118, 138, 180);
        dl->AddRectFilled({L.xTapMixL, yTop}, {L.xTapMixR, yBot}, IM_COL32(25, 29, 37, 210), 4.0f);
        DrawDottedBox(dl, {L.xTapMixL, yTop}, {L.xTapMixR, yBot}, boxCol);

        char mixLbl[32];
        snprintf(mixLbl, sizeof(mixLbl), "tap %d input mixer", t + 1);
        dl->AddText({L.xTapMixL + 6.0f, yTop + 2.0f}, colDim, mixLbl);

        ImVec2 sumPos  = { L.xTapMixR - 54.0f, yMid + 4.0f };
        ImVec2 gainPos = { L.xTapMixR - 20.0f, yMid + 4.0f };

        for (int s = 0; s < 8; ++s) {
            float g = mtd->GetGain(t, srcChannels[s]);
            bool active = std::fabs(g) >= 0.0001f;
            if (view.activeOnly && !active && !interactive) continue;

            float ny = yTop + 18.0f + (s * (yBot - yTop - 24.0f) / 7.0f);
            ImVec2 nodePos = { L.xTapMixL + 16.0f, ny };
            float srcX = (s == 0) ? L.xRailL : ((s == 1) ? L.xRailR : (L.xFbBusBase + (s - 2) * 12.0f));
            bool wireDim = dimTap && !(interactive && s >= 2 && view.hoveredTap == (s - 2));

            if (active) {
                DrawSchematicWire(dl, {srcX, ny}, {nodePos.x - 5.5f, ny}, srcX,
                                  g, wireDim, view.showBridgeArcs, L.vertRails);
                dl->AddLine({nodePos.x + 5.5f, ny}, {sumPos.x - 7.5f, sumPos.y},
                            (g >= 0.0f ? colCyan : colAmber), 1.2f);
            }
            DrawOperatorNode(dl, nodePos, 5.0f, true,
                             active ? (g >= 0.0f ? colCyan : colAmber) : colDim,
                             IM_COL32(20, 24, 30, 255));

            if (active && view.showGainLabels) {
                char buf[16];
                snprintf(buf, sizeof(buf), "%+.2f", g);
                dl->AddText({nodePos.x + 8.0f, ny - 6.0f}, colText, buf);
            }
            if (interactive) {
                char lbl[64];
                snprintf(lbl, sizeof(lbl), "%s -> Tap %d", srcNames[s], t + 1);
                DrawInteractiveGainPopup(app, nodePos, t, srcChannels[s], lbl, false, t, false);
            }
        }

        DrawOperatorNode(dl, sumPos, 7.5f, false, colText, IM_COL32(35, 42, 54, 255));
        dl->AddLine({sumPos.x + 7.5f, sumPos.y}, {gainPos.x - 7.5f, gainPos.y}, colText, 1.3f);
        DrawOperatorNode(dl, gainPos, 7.5f, true,
                         std::fabs(mtd->GetGain(t, master)) > 0.0001f ? colAmber : colDim,
                         IM_COL32(35, 42, 54, 255));
        if (interactive) {
            char mLbl[64];
            snprintf(mLbl, sizeof(mLbl), "Tap %d Master Input Gain", t + 1);
            DrawInteractiveGainPopup(app, gainPos, t, master, mLbl, false, t, false);
        }

        dl->AddLine({gainPos.x + 7.5f, gainPos.y}, {L.xDelayL, yMid + 4.0f}, colText, 1.4f);

        bool isSilenced = app.taps[t].hasSavedOut;
        dl->AddRectFilled({L.xDelayL, yTop + 4.0f}, {L.xDelayR, yBot - 4.0f},
                          isSilenced ? IM_COL32(45, 34, 34, 245) : IM_COL32(32, 38, 48, 245), 5.0f);
        dl->AddRect({L.xDelayL, yTop + 4.0f}, {L.xDelayR, yBot - 4.0f},
                    isHovered ? colCyan : (isSilenced ? IM_COL32(180, 75, 75, 230) : colAmber),
                    5.0f, 0, isHovered ? 1.8f : 1.2f);

        float pan = app.taps[t].GetPanFromMTD(t);
        char panTag[12], titleBuf[64], subBuf[64];
        if (std::fabs(pan) < 0.02f) snprintf(panTag, sizeof(panTag), "C");
        else if (pan < 0.0f)        snprintf(panTag, sizeof(panTag), "L%.0f", -pan * 100.0f);
        else                        snprintf(panTag, sizeof(panTag), "R%.0f", pan * 100.0f);

        snprintf(titleBuf, sizeof(titleBuf), "tap %d [z^-p] %.1fms", t + 1, (mtd->delaylen[t] * 1000.0f) / 48000.0f);
        snprintf(subBuf, sizeof(subBuf), "[%s] %u smp%s", panTag, mtd->delaylen[t], filterActive ? " | EQ" : "");
        dl->AddText({L.xDelayL + 7.0f, yTop + 8.0f}, colText, titleBuf);
        dl->AddText({L.xDelayL + 7.0f, yTop + 25.0f}, colDim, subBuf);

        if (interactive) {
            ImGui::SetCursorScreenPos({L.xDelayL, yTop + 4.0f});
            ImGui::PushID(100 + t);
            ImGui::InvisibleButton("##tap_hover", {L.xDelayR - L.xDelayL - 44.0f, yBot - yTop - 8.0f});
            if (ImGui::IsItemHovered()) nextHoveredTap = t;

            ImGui::SetCursorScreenPos({L.xDelayR - 42.0f, yTop + 8.0f});
            if (ImGui::SmallButton(app.taps[t].muted ? "M*" : "M")) {
                app.taps[t].muted = !app.taps[t].muted;
                app.ApplyMuteSoloState();
            }
            ImGui::SameLine(0.0f, 2.0f);
            if (ImGui::SmallButton(app.taps[t].soloed ? "S*" : "S")) {
                app.taps[t].soloed = !app.taps[t].soloed;
                app.ApplyMuteSoloState();
            }
            ImGui::PopID();
        }

        float xOutBus = L.xTapOutBus + t * 10.0f;
        float xFbBus  = L.xFbBusBase + t * 12.0f;
        float yFbLine = L.yBottomFb - t * 3.5f;
        ImU32 tapWireCol = isHovered ? colCyan : IM_COL32(165, 185, 210, dimTap ? 45 : 195);

        dl->AddLine({L.xDelayR, yMid + 4.0f}, {xOutBus, yMid + 4.0f}, tapWireCol, 1.5f);
        dl->AddLine({xOutBus, yMid + 4.0f}, {xOutBus, yFbLine}, tapWireCol, 1.3f);
        dl->AddLine({xOutBus, yFbLine}, {xFbBus, yFbLine}, tapWireCol, 1.3f);
        dl->AddLine({xFbBus, yFbLine}, {xFbBus, L.topMargin + 8.0f}, tapWireCol, 1.3f);
    }
    return nextHoveredTap;
}
void RenderSchematicOutputs(ImDrawList* dl, const SchematicLayout& L, AppState& app, bool interactive) {
    auto& view = app.diagramView;
    int outChans[2]          = { mtd->ChannelID(0), mtd->ChannelID(1) };
    int master               = mtd->OverallID();
    int srcChannels[8]       = { outChans[0], outChans[1], 0, 1, 2, 3, 4, 5 };
    const char* srcNames[8]  = { "Left In", "Right In", "Tap 1", "Tap 2", "Tap 3", "Tap 4", "Tap 5", "Tap 6" };
    const char* outNames[2]  = { "left output mixer", "right output mixer" };
    const char* outLabels[2] = { "left output", "right output" };

    ImU32 colCyan  = IM_COL32(56, 200, 240, 235);
    ImU32 colAmber = IM_COL32(245, 165, 55, 235);
    ImU32 colText  = IM_COL32(225, 230, 240, 255);
    ImU32 colDim   = IM_COL32(115, 122, 135, 185);

    for (int ch = 0; ch < 2; ++ch) {
        float yBoxTop = L.origin.y + 62.0f + ch * ((L.H - 92.0f) * 0.52f);
        float yBoxBot = yBoxTop + (L.H - 110.0f) * 0.46f;
        float yBoxMid = (yBoxTop + yBoxBot) * 0.5f;
        ImU32 chCol   = (ch == 0) ? colCyan : colAmber;

        dl->AddRectFilled({L.xOutMixL, yBoxTop}, {L.xOutMixR, yBoxBot}, IM_COL32(25, 29, 37, 220), 5.0f);
        DrawDottedBox(dl, {L.xOutMixL, yBoxTop}, {L.xOutMixR, yBoxBot}, chCol);
        dl->AddText({L.xOutMixL + 8.0f, yBoxTop + 4.0f}, chCol, outNames[ch]);

        ImVec2 outSumPos  = { L.xOutMixR - 58.0f, yBoxMid };
        ImVec2 outGainPos = { L.xOutMixR - 22.0f, yBoxMid };

        for (int s = 0; s < 8; ++s) {
            bool isTap       = (s >= 2);
            int tapIdx       = s - 2;
            bool isSavedMute = isTap && app.taps[tapIdx].hasSavedOut;

            float g = isSavedMute
                ? (ch == 0 ? app.taps[tapIdx].savedOutL : app.taps[tapIdx].savedOutR)
                : mtd->GetGain(outChans[ch], srcChannels[s]);

            bool active = std::fabs(g) >= 0.0001f;
            if (view.activeOnly && !active && !interactive) continue;

            float ny = yBoxTop + 24.0f + (s * (yBoxBot - yBoxTop - 32.0f) / 7.0f);
            ImVec2 nodePos = { L.xOutMixL + 20.0f, ny };
            float srcX     = (s == 0) ? L.xRailL : ((s == 1) ? L.xRailR : (L.xTapOutBus + tapIdx * 10.0f));
            bool wireDim   = interactive && (view.hoveredTap != -1 && (!isTap || view.hoveredTap != tapIdx));

            if (active) {
                DrawSchematicWire(dl, {srcX, ny}, {nodePos.x - 5.5f, ny}, srcX,
                                  g, wireDim, view.showBridgeArcs, L.vertRails);
                dl->AddLine({nodePos.x + 5.5f, ny}, {outSumPos.x - 8.0f, outSumPos.y},
                            (g >= 0.0f ? chCol : IM_COL32(255, 110, 90, 210)), 1.3f);
            }
            DrawOperatorNode(dl, nodePos, 5.5f, true, active ? chCol : colDim, IM_COL32(20, 24, 30, 255));

            if (active && view.showGainLabels) {
                char buf[16];
                snprintf(buf, sizeof(buf), "%+.2f", g);
                dl->AddText({nodePos.x + 10.0f, ny - 6.0f}, colText, buf);
            }
            if (interactive) {
                char lbl[64];
                snprintf(lbl, sizeof(lbl), "%s -> %s", srcNames[s], outLabels[ch]);
                DrawInteractiveGainPopup(app, nodePos, outChans[ch], srcChannels[s], lbl, isSavedMute, tapIdx, ch == 1);
            }
        }

        DrawOperatorNode(dl, outSumPos, 8.0f, false, chCol, IM_COL32(35, 42, 54, 255));
        dl->AddLine({outSumPos.x + 8.0f, yBoxMid}, {outGainPos.x - 8.0f, yBoxMid}, chCol, 1.5f);
        DrawOperatorNode(dl, outGainPos, 8.0f, true,
                         std::fabs(mtd->GetGain(outChans[ch], master)) > 0.0001f ? chCol : colDim,
                         IM_COL32(35, 42, 54, 255));
        if (interactive) {
            char mLbl[64];
            snprintf(mLbl, sizeof(mLbl), "%s Master Gain", outLabels[ch]);
            DrawInteractiveGainPopup(app, outGainPos, outChans[ch], master, mLbl, false, 0, ch == 1);
        }

        dl->AddLine({outGainPos.x + 8.0f, yBoxMid}, {L.xOutEnd, yBoxMid}, chCol, 2.0f);
        dl->AddText({L.xOutMixR + 10.0f, yBoxMid - 16.0f}, chCol, outLabels[ch]);
    }
}

} // namespace

void DrawDiagramWindow(AppState& app) {
    if (!app.showDiagramWindow) return;

    auto& view = app.diagramView;
    if (ImGui::Begin("Signal Flow Diagram (Live)", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
                // 1. View Mode Dropdown
        const char* modeNames[] = { "Compact Bus", "Classic Schematic", "Interactive Patch" };
        int currentMode = (int)view.mode;
        ImGui::SetNextItemWidth(155.0f);
        if (ImGui::Combo("##DiagramViewMode", &currentMode, modeNames, 3)) {
            view.mode = (DiagramMode)currentMode;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Switch Signal Flow Visualization Mode");
        }

        // 2. Quick Preset Switcher (< [Preset] >)
        ImGui::SameLine(0.0f, 10.0f);
        DrawPresetQuickCombo(app, 165.0f);

        // 3. Schematic Display Options Popup
        if (view.mode != DiagramMode::CompactBus) {
            ImGui::SameLine(0.0f, 10.0f);
            if (ImGui::Button("Options")) {
                ImGui::OpenPopup("DiagramOptionsPopup");
            }
            if (ImGui::BeginPopup("DiagramOptionsPopup")) {
                ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "Schematic Display");
                ImGui::Separator();
                ImGui::Checkbox("Active Routes Only (Hide 0.00)", &view.activeOnly);
                ImGui::Checkbox("Show Gain Labels (+/-)", &view.showGainLabels);
                ImGui::Checkbox("Classic Wire Bridge Arcs", &view.showBridgeArcs);
                ImGui::EndPopup();
            }
        }

        // 4. Right-Aligned Legend (auto-hides if window is resized narrow)
        const char* leg1 = "+Phase/L";
        const char* leg2 = "-Phase/R";
        const char* leg3 = "(x)Mul (+)Sum";
        float legW = ImGui::CalcTextSize(leg1).x + ImGui::CalcTextSize(leg2).x + ImGui::CalcTextSize(leg3).x + 24.0f;
        float rightEdge = ImGui::GetWindowContentRegionMax().x;

        if (rightEdge - legW > ImGui::GetItemRectMax().x + 16.0f) {
            ImGui::SameLine(rightEdge - legW);
            ImGui::TextColored(ImVec4(0.22f, 0.78f, 0.94f, 1.0f), "%s", leg1);
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::TextColored(ImVec4(0.96f, 0.65f, 0.22f, 1.0f), "%s", leg2);
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::TextDisabled("%s", leg3);
        }
        ImGui::Separator();

        if (view.mode == DiagramMode::CompactBus) {
            RenderCompactBusMode(app);
        } else {
            bool interactive = (view.mode == DiagramMode::InteractivePatch);
            ImGui::BeginChild("SchematicCanvas", {0, 0}, false, ImGuiWindowFlags_HorizontalScrollbar);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            SchematicLayout L = BuildSchematicLayout(ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail());

            dl->AddRectFilled(L.origin, {L.origin.x + L.W, L.origin.y + L.H}, IM_COL32(20, 22, 27, 255), 4.0f);

            ImU32 colCyan  = IM_COL32(56, 200, 240, 235);
            ImU32 colAmber = IM_COL32(245, 165, 55, 235);

            dl->AddText({L.xInLabel, L.yInL - 14.0f}, colCyan, "left input");
            dl->AddLine({L.xInLabel, L.yInL}, {L.xOutMixL + 22.0f, L.yInL}, colCyan, 1.6f);
            dl->AddLine({L.xRailL, L.yInL}, {L.xRailL, L.origin.y + L.H - 45.0f}, colCyan, 1.6f);

            dl->AddText({L.xInLabel, L.yInR - 14.0f}, colAmber, "right input");
            dl->AddLine({L.xInLabel, L.yInR}, {L.xOutMixL + 22.0f, L.yInR}, colAmber, 1.6f);
            dl->AddLine({L.xRailR, L.yInR}, {L.xRailR, L.origin.y + L.H - 35.0f}, colAmber, 1.6f);

            int nextHovered = RenderSchematicTaps(dl, L, app, interactive);
            if (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
                view.hoveredTap = nextHovered;
            }
            RenderSchematicOutputs(dl, L, app, interactive);

            ImGui::Dummy({L.W, L.H});
            ImGui::EndChild();
        }
    }
    ImGui::End();
}

void ScanDirectory(AppState& app) {
    namespace fs = std::filesystem;
    app.dirSubFolders.clear();
    app.dirMtdFiles.clear();

    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(app.currentDir, ec)) {
        std::string name = entry.path().filename().string();
        if (name.empty() || name[0] == '.') continue;
        if (entry.is_directory(ec)) {
            app.dirSubFolders.push_back(name);
        } else if (entry.is_regular_file(ec) && entry.path().extension() == ".mtd") {
            app.dirMtdFiles.push_back(name);
        }
    }
    std::sort(app.dirSubFolders.begin(), app.dirSubFolders.end());
    std::sort(app.dirMtdFiles.begin(), app.dirMtdFiles.end());
}

void DrawPresetQuickCombo(AppState& app, float comboWidth) {
    static bool scannedOnce = false;
    if (!scannedOnce) {
        ScanDirectory(app);
        // If current folder has no .mtd files, auto-check examples/ or system presets
        if (app.dirMtdFiles.empty()) {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::path candidates[] = {
                app.launchDir / "examples",
                app.launchDir.parent_path() / "examples",
                fs::path("/usr/local/share/tapiir")
            };
            for (const auto& dir : candidates) {
                if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
                    app.currentDir = fs::canonical(dir, ec);
                    ScanDirectory(app);
                    if (!app.dirMtdFiles.empty()) break;
                }
            }
        }
        scannedOnce = true;
    }

    // Find current preset index in app.dirMtdFiles
    int curIdx = -1;
    std::string curName = app.currentFile.empty()
        ? ""
        : std::filesystem::path(app.currentFile).filename().string();
    for (int i = 0; i < (int)app.dirMtdFiles.size(); ++i) {
        if (app.dirMtdFiles[i] == curName) {
            curIdx = i;
            break;
        }
    }

    auto loadByIndex = [&](int idx) {
        if (app.dirMtdFiles.empty()) return;
        int n = (int)app.dirMtdFiles.size();
        int wrapped = ((idx % n) + n) % n;
        const std::string& fname = app.dirMtdFiles[wrapped];
        std::string pathStr = (app.currentDir / fname).string();
        if (load_mtd((char*)pathStr.c_str()) == 0) {
            app.currentFile = pathStr;
            app.RefreshAllFromMTD();
            app.statusMsg = "Loaded: " + fname;
        } else {
            app.statusMsg = "Error loading: " + fname;
        }
    };

    ImGui::PushID("PresetQuickBar");
    ImGui::BeginDisabled(app.dirMtdFiles.empty());

    // Previous (<) button
    if (ImGui::Button("<", ImVec2(24, 0))) {
        loadByIndex(curIdx <= 0 ? (int)app.dirMtdFiles.size() - 1 : curIdx - 1);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Previous Preset");

    ImGui::SameLine(0, 4);

    // Dropdown Combo
    const char* preview = curName.empty() ? "Quick Preset..." : curName.c_str();
    ImGui::SetNextItemWidth(comboWidth);
    if (ImGui::BeginCombo("##PresetCombo", preview)) {
        if (ImGui::Selectable("[Refresh Folder]", false)) {
            ScanDirectory(app);
        }
        ImGui::Separator();

        for (int i = 0; i < (int)app.dirMtdFiles.size(); ++i) {
            bool isSelected = (i == curIdx);
            if (ImGui::Selectable(app.dirMtdFiles[i].c_str(), isSelected)) {
                loadByIndex(i);
            }
            if (isSelected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Quick-Load .mtd Preset (%zu available)", app.dirMtdFiles.size());
    }

    ImGui::SameLine(0, 4);

    // Next (>) button
    if (ImGui::Button(">", ImVec2(24, 0))) {
        loadByIndex(curIdx < 0 ? 0 : curIdx + 1);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Next Preset");

    ImGui::EndDisabled();
    ImGui::PopID();
}

void DrawFileModal(AppState& app) {
    namespace fs = std::filesystem;
    if (app.showFileModal) {
        ImGui::OpenPopup(app.fileModalIsSave ? "Save Preset (.mtd)" : "Load Preset (.mtd)");
        app.showFileModal = false;
    }
    ImGui::SetNextWindowSize(ImVec2(640, 410), ImGuiCond_FirstUseEver);
    if (ImGui::BeginPopupModal(app.fileModalIsSave ? "Save Preset (.mtd)" : "Load Preset (.mtd)", nullptr)) {
        if (ImGui::Button("Up (..)")) {
            if (app.currentDir.has_parent_path()) {
                app.currentDir = app.currentDir.parent_path();
                ScanDirectory(app);
            }
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", app.currentDir.string().c_str());
        ImGui::Separator();

        ImGui::BeginChild("QuickJump", ImVec2(165, 245), true);
        ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "Quick Jump");
        ImGui::Separator();

        auto jumpTo = [&](const char* label, const fs::path& target) {
            std::error_code ec;
            if (!target.empty() && fs::exists(target, ec) && fs::is_directory(target, ec)) {
                if (ImGui::Selectable(label, app.currentDir == target)) {
                    app.currentDir = fs::canonical(target, ec);
                    ScanDirectory(app);
                }
            }
        };

        const char* home = getenv("HOME");
        if (home) jumpTo("Home", fs::path(home));
        jumpTo("App Folder", app.launchDir);
        jumpTo("Examples (Local)", app.launchDir / "examples");
        jumpTo("Examples (Parent)", app.launchDir.parent_path() / "examples");
        jumpTo("System Presets", "/usr/local/share/tapiir");
        jumpTo("Root (/)", "/");
        ImGui::EndChild();

        ImGui::SameLine();

        ImGui::BeginChild("FileList", ImVec2(0, 245), true);
        if (app.currentDir.has_parent_path() && app.currentDir != app.currentDir.root_path()) {
            if (ImGui::Selectable("[DIR] ..", false)) {
                app.currentDir = app.currentDir.parent_path();
                ScanDirectory(app);
            }
        }
        for (const auto& folder : app.dirSubFolders) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.72f, 0.28f, 1.0f));
            std::string label = "[DIR] " + folder;
            if (ImGui::Selectable(label.c_str(), false)) {
                app.currentDir /= folder;
                ScanDirectory(app);
            }
            ImGui::PopStyleColor();
        }
        for (const auto& f : app.dirMtdFiles) {
            if (ImGui::Selectable(f.c_str(), f == app.fileInputBuf)) {
                strncpy(app.fileInputBuf, f.c_str(), sizeof(app.fileInputBuf) - 1);
            }
        }
        ImGui::EndChild();

        ImGui::InputText("Filename", app.fileInputBuf, sizeof(app.fileInputBuf));

        if (ImGui::Button(app.fileModalIsSave ? "Save" : "Load", ImVec2(110, 0))) {
            fs::path fullPath = fs::path(app.fileInputBuf).is_absolute()
                ? fs::path(app.fileInputBuf)
                : (app.currentDir / app.fileInputBuf);
            std::string pathStr = fullPath.string();

            if (app.fileModalIsSave) {
                if (save_mtd((char*)pathStr.c_str()) == 0) {
                    app.currentFile = pathStr;
                    app.statusMsg = "Saved: " + fullPath.filename().string();
                } else {
                    app.statusMsg = "Error saving file!";
                }
            } else {
                if (load_mtd((char*)pathStr.c_str()) == 0) {
                    app.currentFile = pathStr;
                    app.RefreshAllFromMTD();
                    app.statusMsg = "Loaded: " + fullPath.filename().string();
                } else {
                    app.statusMsg = "Invalid or missing .mtd file!";
                }
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

GLuint CreateOriginalTapirTexture() {
    static const char* rows[60] = {
        "                                                                                                    ",
        "                                                                                                    ",
        "                              #                                                                     ",
        "                         ## #\"\"%                                                                    ",
        "                        %\"\"#\"\"\"\"                                   '''''''                          ",
        "                        \"\"\"\"\"\"\"\"#                         '''''$$$$&&&&&&&&&$$$'                     ",
        "                        \"\"\"\"\"\"\"\"\"\"\"\"\"%%%%%%%%%%%%%%%#$$$$&&&&&&&&&&&&&&&&&&&&&&&$'                  ",
        "                       #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"'&&&&&&&&&&&&&&&&&&&&&&&&&&&&$'                ",
        "                     ####\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$               ",
        "                  ####\"\"%%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$'             ",
        "                 %\"\"#\"\"\"\"#\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%$&$'$$'''$$'''$$&&&&&&&&&&&&&&&&&$            ",
        "                 \"\"\"\"\"\"\"\"##########################!''''$$$&&&&&&&&&$$$'$$&&&&&&&&&&&&&&$'          ",
        "                #\"\"\"\"\"\"\"\"\"\"\"\"\"%%%%%%%%%%%%%%%#'$$$&&&&&&&&&&&&&&&&&&&&&&$'$&&&&&&&&&&&&&&'         ",
        "               #%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"'&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$$&&&&&&&&&&&&&'        ",
        "              #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&&&&&&&&&&&'       ",
        "             #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$'$&&&&&&&&&&&&'      ",
        "           #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&&&&&&&&&&'     ",
        "          #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&&&&&&&&&$     ",
        "         %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$&&&&&&&&&&&'    ",
        "        %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&&&&&&&$    ",
        "       %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&&&&&&&'   ",
        "      %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&'&&&&&&&&&'   ",
        "     #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$&&&&&&&'#   ",
        "    #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$$&&&$'%\"%   ",
        "    \"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&'%%%\"\"\"\"%   ",
        "   %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$#\"\"\"\"\"\"#   ",
        "  #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"!&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&!\"\"\"\"\"\"#   ",
        "  %\"\"\"\"\"\"\"\"\"%%%%####    #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&'%\"\"\"\"%    ",
        "  %\"\"%#%%##               %\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"'&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&'#%\"%%%#    ",
        "  ###                      #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"#&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&$'%\"%##        ",
        "                             #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&&&&&&&&&&&&&&&$!#%%%%%\"\"\"\"%          ",
        "                              #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"#&&&&&&&&&&&&&&&&&&&&$$$'!#%\"\"\"\"\"\"\"\"\"\"\"\"#          ",
        "                               #%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%$&&&&&&&&&&&&&&&&$#%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"#          ",
        "                                 #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"'&&&&&&&&&&&&&&&$%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%           ",
        "                                  #\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"#&&&&&&&&&&&&&&&#\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%%%#           ",
        "                                    %\"\"\"\"\"\"\"\"\"\"\"\"\"%&&&&&&&&&&&&&&&%\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"####\"#          ",
        "                                    #\"\"\"\"\"\"\"\"\"\"\"\"\"%&&&&&&&&&&&&&&&$\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%#\"\"\"\"\"\"          ",
        "                                     \"\"\"\"\"\"\"\"\"\"\"\"\"\"$&&&&&&&&&&&&&'\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"%#\"\"\"\"\"\"\"#         ",
        "                                     %\"\"\"\"\"\"\"\"\"\"\"\"#'&&&&&&&&&&&&&!\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"% %\"\"\"\"\"\"#         ",
        "                                     %\"\"\"\"\"\"\"\"\"\"\"\"#  '$$&&&&&&&&&#\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"% #\"\"\"\"\"\"#         ",
        "                                     %\"\"\"\"\"\"\"\"\"\"\"\"# #%%#!'$$$$&&$#\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"  \"\"\"\"\"%          ",
        "                                     #\"\"\"\"\"\"\"\"\"\"\"\"#  \"\"\"\"#        \"\"\"\"\"\"\"\"#\"\"\"\"\"\"\"# %\"\"\"\"#          ",
        "                                     #\"\"\"\"\"%\"\"\"\"\"\"#  %\"\"\"#       #\"\"\"\"\"\"\"##%\"\"\"\"\"\"\"#%\"\"\"\"           ",
        "                                     #\"\"\"\"\"#%\"\"\"\"\"%  %\"\"\"#       #\"\"\"\"\"\"%#\"#\"\"\"\"\"\"\"#%\"\"\"%           ",
        "                                      \"\"\"\"\"##\"\"\"\"\"%  %\"\"\"#       %\"\"\"\"\"\"#\"\"#%\"\"\"\"\"\"#%\"\"\"#           ",
        "                                      \"\"\"\"%##%\"\"\"\"%  %\"\"\"#       \"\"\"\"\"\"\"#\"# #\"\"\"\"\"\"#\"\"\"\"#           ",
        "                                      \"\"\"\"#%\"#\"\"\"\"% %\"\"\"\"#      #\"\"\"\"\"\"#%#   \"\"\"\"\"%#\"\"\"\"            ",
        "                                     #\"\"\"\"#\"\"#\"\"\"\"#%\"\"\"\"\"       %\"\"\"\"\"\"##    %\"\"\"\"#%\"\"\"%            ",
        "                                     %\"\"\"% ###%\"\"\"#%\"\"\"\"\"      #\"\"\"\"\"\"#%     %\"\"\"\"#\"\"\"\"#            ",
        "                                    #\"\"\"\"#    %\"\"\"##%%%%#     #\"\"\"\"\"\"##      %\"\"\"% ###              ",
        "                                    %\"\"\"\"#    %\"\"\"#           %\"\"\"\"\"\"#        %\"\"\"#                  ",
        "                                  #%\"\"\"\"\"     %\"\"\"#          #\"\"\"\"\"\"#        #\"\"\"\"#                  ",
        "                                 #\"\"\"\"\"\"#   #%\"\"\"\"#         #\"\"\"\"\"\"#        %\"\"\"\"\"                   ",
        "                                 #\"\"\"\"\"%   #\"\"\"\"\"\"        #\"\"\"\"\"\"\"%        #\"\"\"\"\"%                   ",
        "                                   ####    #\"\"\"\"\"\"        \"\"\"\"\"\"%         #\"\"\"\"\"#                   ",
        "                                            #%%%%#        ##%%%#           ####                     ",
        "                                                                                                    ",
        "                                                                                                    ",
        "                                                                                                    ",
        "                                                                                                    "
    };

    unsigned char rgba[60 * 100 * 4];
    for (int y = 0; y < 60; y++) {
        for (int x = 0; x < 100; x++) {
            char c = rows[y][x];
            unsigned char r = 0, g = 0, b = 0, a = 255;
            switch (c) {
                case ' ':  a = 0; break;                         // Transparent
                case '!':  r = 0x92; g = 0x92; b = 0x94; break;  // Mid-light gray
                case '"':  r = 0x18; g = 0x1C; b = 0x22; break;  // Deep dark coat
                case '#':  r = 0x63; g = 0x66; b = 0x6B; break;  // Medium slate
                case '$':  r = 0xD2; g = 0xD4; b = 0xD8; break;  // Light saddle
                case '%':  r = 0x36; g = 0x3A; b = 0x42; break;  // Charcoal shade
                case '&':  r = 0xF6; g = 0xF8; b = 0xFA; break;  // White saddle highlight
                case '\'': r = 0xB2; g = 0xB4; b = 0xB8; break;  // Soft gray edge
            }
            int idx = (y * 100 + x) * 4;
            rgba[idx + 0] = r;
            rgba[idx + 1] = g;
            rgba[idx + 2] = b;
            rgba[idx + 3] = a;
        }
    }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 100, 60, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return tex;
}
