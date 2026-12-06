#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <filesystem>

#include <SDL.h>
#include <SDL_opengl.h>

#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

#include "GUI.hxx"
#include "FileIO.hxx"

int division1 = 10;
int division2 = 4;
int bpm = 120;
bool usebpm = false;

namespace {

void ApplyModernAudioStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 6.0f;
    style.GrabRounding = 3.0f;
    style.FramePadding = ImVec2(6, 4);
    style.ItemSpacing = ImVec2(8, 6);
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]         = ImVec4(0.10f, 0.11f, 0.13f, 1.00f);
    c[ImGuiCol_ChildBg]          = ImVec4(0.14f, 0.15f, 0.18f, 1.00f);
    c[ImGuiCol_PopupBg]          = ImVec4(0.12f, 0.13f, 0.16f, 0.98f);
    c[ImGuiCol_Border]           = ImVec4(0.24f, 0.27f, 0.32f, 1.00f);
    c[ImGuiCol_FrameBg]          = ImVec4(0.18f, 0.20f, 0.24f, 1.00f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.24f, 0.27f, 0.33f, 1.00f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.28f, 0.32f, 0.40f, 1.00f);
    c[ImGuiCol_TitleBg]          = ImVec4(0.08f, 0.09f, 0.11f, 1.00f);
    c[ImGuiCol_TitleBgActive]    = ImVec4(0.12f, 0.14f, 0.18f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.20f, 0.23f, 0.28f, 1.00f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.26f, 0.31f, 0.38f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.18f, 0.55f, 0.72f, 1.00f);
    c[ImGuiCol_SliderGrab]       = ImVec4(0.22f, 0.72f, 0.88f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.35f, 0.84f, 0.98f, 1.00f);
    c[ImGuiCol_CheckMark]        = ImVec4(0.22f, 0.78f, 0.92f, 1.00f);
    c[ImGuiCol_Text]             = ImVec4(0.92f, 0.94f, 0.96f, 1.00f);
    c[ImGuiCol_TextDisabled]     = ImVec4(0.50f, 0.54f, 0.60f, 1.00f);
}

void DrawGainControl(const char* label, int mixerID, int gainID, bool isMaster = false) {
    ImGui::PushID(mixerID * 32 + gainID);
    float val = mtd->GetGain(mixerID, gainID);
    bool active = std::fabs(val) > 0.0001f;

    if (isMaster) ImGui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4(0.95f, 0.62f, 0.18f, 1.00f));
    else if (active) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.16f, 0.28f, 0.34f, 1.00f));

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(active ? ImVec4(0.45f, 0.88f, 1.0f, 1.0f) : ImVec4(0.65f, 0.68f, 0.73f, 1.0f), "%-6s", label);
    ImGui::SameLine();

    ImGui::SetNextItemWidth(115.0f);
    if (ImGui::SliderFloat("##gain", &val, -1.0f, 1.0f, "%+.2f")) mtd->SetGain(mixerID, gainID, val);
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) mtd->SetGain(mixerID, gainID, 0.0f);

    ImGui::SameLine(0, 4);
    if (ImGui::Button(val < 0.0f ? "-" : "+", ImVec2(22, 0))) mtd->SetGain(mixerID, gainID, -val);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Invert Phase (+/-)");

    if (isMaster || active) ImGui::PopStyleColor();
    ImGui::PopID();
}

void DrawMixerPanel(const char* title, int mixerID) {
    ImGui::BeginChild(title, ImVec2(395, 195), true);
    ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "%s", title);
    ImGui::Separator();

    const char* leftLabels[5]  = {"Left", "Tap 1", "Tap 2", "Tap 3", "Gain"};
    const char* rightLabels[4] = {"Right", "Tap 4", "Tap 5", "Tap 6"};
    int leftIDs[5]  = {mtd->ChannelID(0), 0, 1, 2, mtd->OverallID()};
    int rightIDs[4] = {mtd->ChannelID(1), 3, 4, 5};

    ImGui::Columns(2, nullptr, false);
    for (int r = 0; r < 5; r++) DrawGainControl(leftLabels[r], mixerID, leftIDs[r], r == 4);
    ImGui::NextColumn();
    for (int r = 0; r < 4; r++) DrawGainControl(rightLabels[r], mixerID, rightIDs[r], false);
    ImGui::Columns(1);
    ImGui::EndChild();
}
void DrawTapPanel(const char* title, int tapID, TapUIState& state) {
    ImGui::BeginChild(title, ImVec2(245, 195), true);
    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.22f, 1.0f), "%s", title);
    ImGui::SameLine();
    ImGui::TextDisabled("(%.1f ms)", (state.samples / 48000.0f) * 1000.0f);
    ImGui::Separator();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 4));
    for (int i = 0; i < 8; i++) {
        if (i == TapUIState::pointPos) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), ".");
            ImGui::SameLine();
        }
        ImGui::PushID(i);
        int maxDigit = (i == TapUIState::pointPos && usebpm) ? std::max(1, division2 - 1) : (division1 - 1);
        int digitVal = std::min(maxDigit, std::max(0, state.digits[i] - '0'));
        char digitStr[4];
        snprintf(digitStr, sizeof(digitStr), "%d", digitVal);

        if (ImGui::VSliderInt("##d", ImVec2(22, 92), &digitVal, 0, maxDigit, digitStr)) {
            bool ctrl = ImGui::GetIO().KeyCtrl;
            for (int k = 0; k < 8; k++) {
                if (ctrl && k != i) state.digits[k] = '0';
                else if (k == i) state.digits[k] = '0' + digitVal;
            }
            state.CalcSamplesFromDigits();
            state.PushToMTD(tapID);
        }
        if (i < 7) ImGui::SameLine();
        ImGui::PopID();
    }
    ImGui::PopStyleVar();

    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::InputInt("Samples", &state.samples, 10, 480)) {
        state.samples = std::max(1, state.samples);
        state.SyncFromSamples();
        state.PushToMTD(tapID);
    }
    ImGui::EndChild();
}

void DrawAboutCard(AppState& app) {
    ImGui::BeginChild("AboutCard", ImVec2(395, 195), true);
    ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "TAPIIR");
    ImGui::Separator();

    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 175.0f);
    if (app.tapirTex) {
        ImGui::Image((ImTextureID)(intptr_t)app.tapirTex, ImVec2(160, 96));
    }
    ImGui::TextDisabled("Multitap Delay");
    ImGui::TextDisabled("Real-Time Audio I/O");

    ImGui::NextColumn();
    ImGui::Text("Original Author:");
    ImGui::TextDisabled("Maarten de Boer");
    ImGui::TextDisabled("maarten@resorama.com");
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "UI Modernized by:");
    ImGui::Text("Doug Dymacek");
    ImGui::TextDisabled("achillies@achillies.com");
    ImGui::Columns(1);

    ImGui::EndChild();
}

} // namespace

void run_gui(void) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) return;

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_Window* window = SDL_CreateWindow("TAPIIR - Real-Time Multitap Delay",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1340, 880,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ApplyModernAudioStyle();
    {
        const char* fontPaths[] = {
            "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
            "/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
            "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
            "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
        };
        ImGuiIO& io = ImGui::GetIO();
        for (const char* p : fontPaths) {
            if (std::filesystem::exists(p)) {
                io.Fonts->AddFontFromFileTTF(p, 16.0f);
                break;
            }
        }
    }
    ImGui_ImplSDL2_InitForOpenGL(window, gl_context);
    ImGui_ImplOpenGL3_Init("#version 130");

    AppState app;
    app.RefreshAllFromMTD();
    app.tapirTex = CreateOriginalTapirTexture();

    bool done = false;
    while (!done) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            ImGui_ImplSDL2_ProcessEvent(&event);
            if (event.type == SDL_QUIT) done = true;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE &&
                event.window.windowID == SDL_GetWindowID(window)) done = true;
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("TapiirWorkspace", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);

        if (ImGui::Button("Load")) { ScanDirectory(app); app.fileModalIsSave = false; app.showFileModal = true; }
        ImGui::SameLine();
        if (ImGui::Button("Reload") && !app.currentFile.empty() && load_mtd((char*)app.currentFile.c_str()) == 0) {
            app.RefreshAllFromMTD(); app.statusMsg = "Reloaded: " + app.currentFile;
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            if (!app.currentFile.empty()) { save_mtd((char*)app.currentFile.c_str()); app.statusMsg = "Saved: " + app.currentFile; }
            else { ScanDirectory(app); app.fileModalIsSave = true; app.showFileModal = true; }
        }
        ImGui::SameLine();
        if (ImGui::Button("Save As...")) { ScanDirectory(app); app.fileModalIsSave = true; app.showFileModal = true; }

        ImGui::SameLine(0, 18);
        if (ImGui::Button("Show IR")) { ComputeIR(app); app.showIRModal = true; }
        ImGui::SameLine();
        if (ImGui::Button("Diagram")) app.showDiagramModal = true;

        ImGui::SameLine(0, 18);
        if (ImGui::Checkbox("BPM", &usebpm)) {
            for (int i = 0; i < 6; i++) app.taps[i].SyncFromSamples();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!usebpm);
        ImGui::SetNextItemWidth(95);
        if (ImGui::InputInt("##bpm", &bpm, 1, 10)) {
            bpm = std::clamp(bpm, 20, 400);
            for (int i = 0; i < 6; i++) { app.taps[i].CalcSamplesFromDigits(); app.taps[i].PushToMTD(i); }
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(85);
        if (ImGui::InputInt("DIV", &division2, 1, 2)) {
            division2 = std::clamp(division2, 1, 32);
            for (int i = 0; i < 6; i++) { app.taps[i].CalcSamplesFromDigits(); app.taps[i].PushToMTD(i); }
        }
        ImGui::EndDisabled();

        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 240);
        ImGui::TextDisabled("%s", app.statusMsg.c_str());
        ImGui::Separator();

        const char* mixerNames[4][2] = {{"Tap 1 Input Mixer", "Tap 4 Input Mixer"}, {"Tap 2 Input Mixer", "Tap 5 Input Mixer"}, {"Tap 3 Input Mixer", "Tap 6 Input Mixer"}, {"Left Output Mixer", "Right Output Mixer"}};
        int mixerIDs[4][2] = {{0, 3}, {1, 4}, {2, 5}, {mtd->ChannelID(0), mtd->ChannelID(1)}};
        const char* tapNames[3][2] = {{"Tap 1", "Tap 4"}, {"Tap 2", "Tap 5"}, {"Tap 3", "Tap 6"}};
        int tapIDs[3][2] = {{0, 3}, {1, 4}, {2, 5}};

        for (int row = 0; row < 4; row++) {
            if (row < 3) {
                for (int col = 0; col < 2; col++) {
                    if (col == 1) ImGui::SameLine(0, 14);
                    DrawMixerPanel(mixerNames[row][col], mixerIDs[row][col]);
                    ImGui::SameLine(0, 6);
                    DrawTapPanel(tapNames[row][col], tapIDs[row][col], app.taps[tapIDs[row][col]]);
                }
            } else {
                DrawMixerPanel(mixerNames[3][0], mixerIDs[3][0]);
                ImGui::SameLine(0, 56);
                DrawAboutCard(app);
                ImGui::SameLine(0, 56);
                DrawMixerPanel(mixerNames[3][1], mixerIDs[3][1]);
            }
        }

        DrawIRModal(app);
        DrawDiagramModal(app);
        DrawFileModal(app);

        ImGui::End();
        ImGui::Render();
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        glViewport(0, 0, (int)disp.x, (int)disp.y);
        glClearColor(0.08f, 0.09f, 0.11f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);
    }

    delete app.irMtd;
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
