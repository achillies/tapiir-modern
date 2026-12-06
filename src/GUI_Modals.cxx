#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <algorithm>
#include "imgui.h"
#include "GUI.hxx"
#include "FileIO.hxx"

void ComputeIR(AppState& app) {
    if (!app.irMtd) {
        app.irMtd = new MTD<float, short>(2048, 2, 6);
    }
    for (int j = 0; j < 8; j++) {
        for (int i = 0; i < 9; i++) {
            app.irMtd->SetGain(j, i, mtd->GetGain(j, i));
        }
    }
    for (int i = 0; i < 6; i++) {
        app.irMtd->delaylen[i] = mtd->delaylen[i];
        if (app.irMtd->delaylen[i] > 256) {
            app.irMtd->delaylen[i] = 1;
            app.irMtd->SetGain(i, app.irMtd->OverallID(), 0);
        }
    }
    memset(app.irOutBuffer, 0, sizeof(app.irOutBuffer));
    app.irOutBuffer[0] = 32767;
    app.irMtd->Apply(app.irOutBuffer, 512);
}

void DrawIRModal(AppState& app) {
    if (app.showIRModal) {
        ImGui::OpenPopup("Impulse Response");
        app.showIRModal = false;
    }
    ImGui::SetNextWindowSize(ImVec2(580, 460), ImGuiCond_FirstUseEver);
    if (ImGui::BeginPopupModal("Impulse Response", nullptr, ImGuiWindowFlags_NoScrollbar)) {
        if (ImGui::Button("Recalculate IR")) ComputeIR(app);
        ImGui::SameLine();
        ImGui::TextDisabled("First 512 samples impulse response (Left / Right)");
        ImGui::Separator();

        ImVec2 pos = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - 36);
        ImDrawList* draw = ImGui::GetWindowDrawList();

        draw->AddRectFilled(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(18, 20, 24, 255), 4.0f);
        draw->AddRect(pos, ImVec2(pos.x + sz.x, pos.y + sz.y), IM_COL32(60, 68, 80, 255), 4.0f);

        float ycL = pos.y + sz.y * 0.25f;
        float ycR = pos.y + sz.y * 0.75f;
        float scaleY = (sz.y * 0.22f) / 32768.0f;

        draw->AddLine(ImVec2(pos.x, ycL), ImVec2(pos.x + sz.x, ycL), IM_COL32(55, 62, 72, 255));
        draw->AddLine(ImVec2(pos.x, ycR), ImVec2(pos.x + sz.x, ycR), IM_COL32(55, 62, 72, 255));

        for (int i = 0; i < 512; i++) {
            float x = pos.x + (float(i) / 512.0f) * sz.x;
            float valL = app.irOutBuffer[i * 2] * scaleY;
            float valR = app.irOutBuffer[i * 2 + 1] * scaleY;
            draw->AddLine(ImVec2(x, ycL), ImVec2(x, ycL - valL), IM_COL32(56, 200, 240, 255), 1.5f);
            draw->AddLine(ImVec2(x, ycR), ImVec2(x, ycR - valR), IM_COL32(245, 165, 55, 255), 1.5f);
        }

        draw->AddText(ImVec2(pos.x + 8, pos.y + 6), IM_COL32(56, 200, 240, 255), "LEFT CHANNEL");
        draw->AddText(ImVec2(pos.x + 8, pos.y + sz.y * 0.5f + 6), IM_COL32(245, 165, 55, 255), "RIGHT CHANNEL");

        ImGui::Dummy(sz);
        if (ImGui::Button("Close", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void DrawDiagramModal(AppState& app) {
    if (app.showDiagramModal) {
        ImGui::OpenPopup("Signal Flow Diagram");
        app.showDiagramModal = false;
    }
    ImGui::SetNextWindowSize(ImVec2(640, 340), ImGuiCond_FirstUseEver);
    if (ImGui::BeginPopupModal("Signal Flow Diagram", nullptr)) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImVec2 sz = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - 36);
        ImDrawList* d = ImGui::GetWindowDrawList();

        d->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), IM_COL32(20, 22, 27, 255), 4.0f);

        float midY = p.y + sz.y * 0.5f;
        d->AddRectFilled(ImVec2(p.x + 25, midY - 40), ImVec2(p.x + 115, midY + 40), IM_COL32(38, 70, 90, 255), 5.0f);
        d->AddText(ImVec2(p.x + 42, midY - 14), IM_COL32(255, 255, 255, 255), "STEREO\nINPUT");

        float busX = p.x + 190;
        d->AddLine(ImVec2(p.x + 115, midY), ImVec2(busX, midY), IM_COL32(100, 210, 240, 255), 2.0f);
        d->AddLine(ImVec2(busX, p.y + 30), ImVec2(busX, p.y + sz.y - 30), IM_COL32(100, 210, 240, 255), 3.0f);
        d->AddText(ImVec2(busX - 35, p.y + 10), IM_COL32(100, 210, 240, 255), "8x9 MIX MATRIX");

        for (int i = 0; i < 6; i++) {
            float ty = p.y + 35 + i * ((sz.y - 70) / 5.0f);
            d->AddLine(ImVec2(busX, ty), ImVec2(p.x + 270, ty), IM_COL32(180, 180, 190, 255), 1.5f);
            d->AddRectFilled(ImVec2(p.x + 270, ty - 13), ImVec2(p.x + 390, ty + 13), IM_COL32(65, 52, 34, 255), 4.0f);
            d->AddRect(ImVec2(p.x + 270, ty - 13), ImVec2(p.x + 390, ty + 13), IM_COL32(245, 165, 55, 255), 4.0f);
            char buf[32];
            snprintf(buf, sizeof(buf), "Tap %d (%u smp)", i + 1, mtd->delaylen[i]);
            d->AddText(ImVec2(p.x + 278, ty - 7), IM_COL32(255, 230, 190, 255), buf);

            float fbX = p.x + 425 + i * 6;
            d->AddLine(ImVec2(p.x + 390, ty), ImVec2(fbX, ty), IM_COL32(245, 165, 55, 180), 1.5f);
            d->AddLine(ImVec2(fbX, ty), ImVec2(fbX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 180), 1.5f);
            d->AddLine(ImVec2(fbX, p.y + sz.y - 18 - i * 2), ImVec2(busX, p.y + sz.y - 18 - i * 2), IM_COL32(245, 165, 55, 180), 1.5f);
        }

        d->AddLine(ImVec2(busX, midY), ImVec2(p.x + 500, midY), IM_COL32(100, 210, 240, 255), 2.0f);
        d->AddRectFilled(ImVec2(p.x + 500, midY - 40), ImVec2(p.x + 600, midY + 40), IM_COL32(38, 90, 65, 255), 5.0f);
        d->AddText(ImVec2(p.x + 522, midY - 14), IM_COL32(255, 255, 255, 255), "STEREO\nOUTPUT");

        ImGui::Dummy(sz);
        if (ImGui::Button("Close", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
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
