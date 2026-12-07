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

    ImGui::SetNextWindowSize(ImVec2(620, 440), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Impulse Response (Live)", &app.showIRWindow, ImGuiWindowFlags_NoCollapse)) {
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

        unsigned int maxDelay = 256;
        for (int i = 0; i < 6; i++) maxDelay = std::max(maxDelay, (unsigned int)mtd->delaylen[i]);
        float windowMs = (std::min(maxDelay, 240000u) * 3.0f / 48000.0f) * 1000.0f;

        ImGui::Text("Window: %.1f ms", windowMs);
        ImGui::SameLine();
        ImGui::TextDisabled("(Live stereo IR — Cyan: Left, Amber: Right)");
        ImGui::Separator();

        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImGui::GetContentRegionAvail();
        ImDrawList* draw = ImGui::GetWindowDrawList();

        draw->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(18, 20, 24, 255), 4.0f);
        draw->AddRect(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(60, 68, 80, 255), 4.0f);

        float padX = 12.0f;
        float plotW = std::max(10.0f, sz.x - padX * 2.0f);
        float ycL = pos.y + sz.y * 0.25f;
        float ycR = pos.y + sz.y * 0.75f;
        float scaleY = (sz.y * 0.21f) / 32768.0f;

        draw->AddLine(ImVec2(pos.x + padX, ycL), ImVec2(pos.x + padX + plotW, ycL), IM_COL32(55, 62, 72, 255));
        draw->AddLine(ImVec2(pos.x + padX, ycR), ImVec2(pos.x + padX + plotW, ycR), IM_COL32(55, 62, 72, 255));

        bool hasEchoes = false;
        for (int i = 0; i < 512; i++) {
            float x = pos.x + padX + (float(i) / 511.0f) * plotW;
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

        draw->AddText(ImVec2(pos.x + 12, pos.y + 8), IM_COL32(56, 200, 240, 255), "LEFT CHANNEL");
        draw->AddText(ImVec2(pos.x + 12, pos.y + sz.y * 0.5f + 8), IM_COL32(245, 165, 55, 255), "RIGHT CHANNEL");

        if (!hasEchoes) {
            draw->AddText(ImVec2(pos.x + sz.x * 0.5f - 175, pos.y + sz.y * 0.5f - 8),
                          IM_COL32(170, 175, 185, 255),
                          "No delay echoes active (increase Tap Input/Output gains or click Ping-Pong)");
        }
    }
    ImGui::End();
}

void DrawDiagramWindow(AppState& app) {
    if (!app.showDiagramWindow) return;

    if (ImGui::Begin("Signal Flow Diagram (Live)", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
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

        // Dry through-lines from Mix Matrix to Stereo Output (if active)
        float dryL = std::fabs(mtd->GetGain(outL, mtd->ChannelID(0)) * outMasterL);
        float dryR = std::fabs(mtd->GetGain(outR, mtd->ChannelID(1)) * outMasterR);
        if (dryL > 0.01f) {
            d->AddLine(ImVec2(busX, midY - 12), ImVec2(outBoxX, midY - 22),
                       IM_COL32(56, 200, 240, 140), 1.5f);
        }
        if (dryR > 0.01f) {
            d->AddLine(ImVec2(busX, midY + 12), ImVec2(outBoxX, midY + 22),
                       IM_COL32(245, 165, 55, 140), 1.5f);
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

            // Feedback bus loop back to 8x9 Mix Matrix
            float fbX = tapRightX + (15 + i * 5) * sx;
            d->AddLine(ImVec2(tapRightX, ty), ImVec2(fbX, ty), IM_COL32(245, 165, 55, 150), 1.5f);
            d->AddLine(ImVec2(fbX, ty), ImVec2(fbX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 150), 1.5f);
            d->AddLine(ImVec2(fbX, p.y + sz.y - 18 - i * 2), ImVec2(busX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 150), 1.5f);

            // Direct Stereo Output sends (Cyan = Left Out, Amber = Right Out)
            float sendL = std::fabs(mtd->GetGain(outL, i) * outMasterL);
            float sendR = std::fabs(mtd->GetGain(outR, i) * outMasterR);
            if (sendL > 0.01f) {
                int alphaL = (int)std::clamp(sendL * 255.0f, 70.0f, 255.0f);
                d->AddLine(ImVec2(tapRightX, ty - 3), ImVec2(outBoxX, midY - 16),
                           IM_COL32(56, 200, 240, alphaL), 1.5f + sendL * 1.5f);
            }
            if (sendR > 0.01f) {
                int alphaR = (int)std::clamp(sendR * 255.0f, 70.0f, 255.0f);
                d->AddLine(ImVec2(tapRightX, ty + 3), ImVec2(outBoxX, midY + 16),
                           IM_COL32(245, 165, 55, alphaR), 1.5f + sendR * 1.5f);
            }
        }

        d->AddRectFilled(ImVec2(outBoxX, midY - 40), ImVec2(outBoxX + 100 * sx, midY + 40), IM_COL32(38, 90, 65, 255), 5.0f);
        d->AddText(ImVec2(outBoxX + 22 * sx, midY - 14), IM_COL32(255, 255, 255, 255), "STEREO\nOUTPUT");

        // Color legend in top-right corner
        d->AddText(ImVec2(p.x + sz.x - 145, p.y + 10), IM_COL32(56, 200, 240, 255), "L Out");
        d->AddText(ImVec2(p.x + sz.x - 95, p.y + 10), IM_COL32(245, 165, 55, 255), "R Out");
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
