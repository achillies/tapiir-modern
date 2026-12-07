#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <filesystem>
#include <vector>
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

void RegisterTapTempo(AppState& app) {
    static std::vector<Uint64> tapTimes;
    Uint64 now = SDL_GetTicks64();

    if (!tapTimes.empty() && (now - tapTimes.back()) > 2000) {
        tapTimes.clear();
    }

    tapTimes.push_back(now);
    if (tapTimes.size() > 5) {
        tapTimes.erase(tapTimes.begin());
    }

    if (tapTimes.size() >= 2) {
        double totalMs = double(tapTimes.back() - tapTimes.front());
        double avgMs = totalMs / double(tapTimes.size() - 1);
        if (avgMs > 1.0) {
            bpm = std::clamp((int)std::lround(60000.0 / avgMs), 20, 400);
            if (!usebpm) {
                usebpm = true;
            }
            for (int i = 0; i < 6; i++) {
                app.taps[i].CalcSamplesFromDigits();
                app.taps[i].PushToMTD(i);
            }
            app.statusMsg = "Tap Tempo: " + std::to_string(bpm) + " BPM";
        }
    } else {
        app.statusMsg = "Tap Tempo: keep tapping...";
    }
}

void ApplyPingPongMatrix(AppState& app, float feedback, float wetLevel, bool stereoInputSum) {
    int inL  = mtd->ChannelID(0);
    int inR  = mtd->ChannelID(1);
    int outL = mtd->ChannelID(0);
    int outR = mtd->ChannelID(1);
    int master = mtd->OverallID();

    for (int t = 0; t < 6; t++) {
        for (int g = 0; g < 8; g++) mtd->SetGain(t, g, 0.0f);
        mtd->SetGain(t, master, 1.0f);
        mtd->SetGain(outL, t, 0.0f);
        mtd->SetGain(outR, t, 0.0f);
    }

    mtd->SetGain(0, inL, 1.0f);
    if (stereoInputSum) mtd->SetGain(0, inR, 1.0f);

    for (int t = 0; t < 6; t++) {
        int prevTap = (t == 0) ? 5 : (t - 1);
        mtd->SetGain(t, prevTap, feedback);

        bool isLeft = (t % 2 == 0);
        mtd->SetGain(outL, t, isLeft ? wetLevel : 0.0f);
        mtd->SetGain(outR, t, isLeft ? 0.0f : wetLevel);
    }

    mtd->SetGain(outL, inL, 1.0f);
    mtd->SetGain(outR, inR, 1.0f);
    mtd->SetGain(outL, master, 1.0f);
    mtd->SetGain(outR, master, 1.0f);
    for (int t = 0; t < 6; t++) {
        app.taps[t].muted = false;
        app.taps[t].soloed = false;
        app.taps[t].hasSavedOut = false;
    }

    app.statusMsg = "Applied 6-Tap Stereo Ping-Pong";
}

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

void DrawTapPanel(const char* title, int tapID, TapUIState& state, AppState& app) {
    ImGui::BeginChild(title, ImVec2(245, 195), true);
    ImGui::TextColored(ImVec4(0.95f, 0.65f, 0.22f, 1.0f), "%s", title);
    ImGui::SameLine();
    ImGui::TextDisabled("(%.1f ms)", (state.samples / 48000.0f) * 1000.0f);

    ImGui::SameLine(ImGui::GetWindowWidth() - 56.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));

    bool wasMuted = state.muted;
    if (wasMuted) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.82f, 0.22f, 0.22f, 1.0f));
    if (ImGui::Button("M", ImVec2(20, 0))) {
        state.muted = !state.muted;
        app.ApplyMuteSoloState();
    }
    if (wasMuted) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Mute Tap %d Output", tapID + 1);

    ImGui::SameLine(0, 4);
    bool wasSoloed = state.soloed;
    if (wasSoloed) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.92f, 0.68f, 0.15f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.10f, 0.10f, 0.12f, 1.0f));
    }
    if (ImGui::Button("S", ImVec2(20, 0))) {
        state.soloed = !state.soloed;
        app.ApplyMuteSoloState();
    }
    if (wasSoloed) ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Solo Tap %d Output", tapID + 1);

    ImGui::PopStyleVar();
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

    ImGui::SetNextItemWidth(125.0f);
    if (ImGui::InputInt("##samples", &state.samples, 10, 480)) {
        state.samples = std::max(1, state.samples);
        state.SyncFromSamples();
        state.PushToMTD(tapID);
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Delay length in samples");

    ImGui::SameLine(0, 6);
    float pan = state.GetPanFromMTD(tapID);
    char panFmt[16];
    if (std::fabs(pan) < 0.02f) snprintf(panFmt, sizeof(panFmt), "C");
    else if (pan < 0.0f) snprintf(panFmt, sizeof(panFmt), "L%.0f", -pan * 100.0f);
    else snprintf(panFmt, sizeof(panFmt), "R%.0f", pan * 100.0f);

    ImGui::SetNextItemWidth(88.0f);
    if (ImGui::SliderFloat("##pan", &pan, -1.0f, 1.0f, panFmt)) {
        state.SetPanToMTD(tapID, pan);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Stereo Output Pan (Double-click to Center)");
        if (ImGui::IsMouseDoubleClicked(0)) state.SetPanToMTD(tapID, 0.0f);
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
    SDL_Window* irWindow = nullptr;
    ImGuiContext* irCtx = nullptr;
    SDL_Window* diagramWindow = nullptr;
    ImGuiContext* diagramCtx = nullptr;

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    SDL_GL_MakeCurrent(window, gl_context);
    SDL_GL_SetSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGuiContext* mainCtx = ImGui::CreateContext();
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
            if (irWindow && irCtx && event.window.windowID == SDL_GetWindowID(irWindow))
                ImGui::SetCurrentContext(irCtx);
            else if (diagramWindow && diagramCtx && event.window.windowID == SDL_GetWindowID(diagramWindow))
                ImGui::SetCurrentContext(diagramCtx);
            else
                ImGui::SetCurrentContext(mainCtx);

            ImGui_ImplSDL2_ProcessEvent(&event);

            if (event.type == SDL_QUIT) done = true;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE) {
                if (event.window.windowID == SDL_GetWindowID(window)) done = true;
                else if (irWindow && event.window.windowID == SDL_GetWindowID(irWindow)) app.showIRWindow = false;
                else if (diagramWindow && event.window.windowID == SDL_GetWindowID(diagramWindow)) app.showDiagramWindow = false;
            }
            if (event.type == SDL_KEYDOWN && !event.key.repeat &&
                event.key.keysym.sym == SDLK_t && !ImGui::GetIO().WantTextInput) {
                RegisterTapTempo(app);
            }
        }
        ImGui::SetCurrentContext(mainCtx);
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->WorkPos);
        ImGui::SetNextWindowSize(vp->WorkSize);
        ImGui::Begin("TapiirWorkspace", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoBringToFrontOnFocus);

                // 1. Compact File Menu + Quick Preset Switcher
        if (ImGui::Button("Presets")) {
            ImGui::OpenPopup("FileMenuPopup");
        }
        if (ImGui::BeginPopup("FileMenuPopup")) {
            if (ImGui::MenuItem("Load Preset...")) {
                ScanDirectory(app);
                app.fileModalIsSave = false;
                app.showFileModal = true;
            }
            if (ImGui::MenuItem("Reload Current", nullptr, false, !app.currentFile.empty())) {
                if (load_mtd((char*)app.currentFile.c_str()) == 0) {
                    app.RefreshAllFromMTD();
                    app.statusMsg = "Reloaded: " + std::filesystem::path(app.currentFile).filename().string();
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Save", nullptr, false, !app.currentFile.empty())) {
                save_mtd((char*)app.currentFile.c_str());
                app.statusMsg = "Saved: " + std::filesystem::path(app.currentFile).filename().string();
            }
            if (ImGui::MenuItem("Save As...")) {
                ScanDirectory(app);
                app.fileModalIsSave = true;
                app.showFileModal = true;
            }
            ImGui::EndPopup();
        }

        ImGui::SameLine(0, 14);
        DrawPresetQuickCombo(app, 175.0f);

        // 2. Tempo & Subdivision Group
        ImGui::SameLine(0, 14);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0, 14);

        if (ImGui::Checkbox("BPM", &usebpm)) {
            for (int i = 0; i < 6; i++) app.taps[i].SyncFromSamples();
        }
        ImGui::SameLine(0, 6);
        ImGui::BeginDisabled(!usebpm);
        ImGui::SetNextItemWidth(110);
        if (ImGui::InputInt("##bpm", &bpm, 1, 10)) {
            bpm = std::clamp(bpm, 20, 400);
            for (int i = 0; i < 6; i++) { app.taps[i].CalcSamplesFromDigits(); app.taps[i].PushToMTD(i); }
        }
        ImGui::SameLine(0, 6);
        ImGui::SetNextItemWidth(76);
        if (ImGui::InputInt("DIV", &division2, 1, 2)) {
            division2 = std::clamp(division2, 1, 32);
            for (int i = 0; i < 6; i++) { app.taps[i].CalcSamplesFromDigits(); app.taps[i].PushToMTD(i); }
        }
        ImGui::EndDisabled();

        ImGui::SameLine(0, 6);
        if (ImGui::Button("Tap")) {
            RegisterTapTempo(app);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Tap Tempo (or press 'T' key)");
        }

        // 3. Feedback Tape Filtering Group
        ImGui::SameLine(0, 14);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0, 14);

        static float hpHz = 20.0f;
        static float lpHz = 20000.0f;
        bool filterChanged = false;

        ImGui::TextDisabled("HPF");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(90);
        if (ImGui::SliderFloat("##hpf", &hpHz, 20.0f, 2000.0f, hpHz <= 25.0f ? "Off" : "%.0f Hz", ImGuiSliderFlags_Logarithmic)) {
            filterChanged = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Feedback High-Pass Filter (Double-click to bypass)");
            if (ImGui::IsMouseDoubleClicked(0)) { hpHz = 20.0f; filterChanged = true; }
        }

        ImGui::SameLine(0, 10);
        ImGui::TextDisabled("LPF");
        ImGui::SameLine(0, 4);
        ImGui::SetNextItemWidth(100);
        if (ImGui::SliderFloat("##lpf", &lpHz, 400.0f, 20000.0f, lpHz >= 19500.0f ? "Off" : "%.0f Hz", ImGuiSliderFlags_Logarithmic)) {
            filterChanged = true;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Feedback Low-Pass Damping (Double-click to bypass)");
            if (ImGui::IsMouseDoubleClicked(0)) { lpHz = 20000.0f; filterChanged = true; }
        }

        ImGui::SameLine(0, 6);
        if (ImGui::Button("Tape")) {
            if (lpHz < 19500.0f || hpHz > 25.0f) { hpHz = 20.0f; lpHz = 20000.0f; }
            else { hpHz = 140.0f; lpHz = 3800.0f; }
            filterChanged = true;
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Toggle Vintage Tape Echo Filtering (140 Hz – 3.8 kHz)");

        if (filterChanged) {
            mtd->SetFilterCutoffs(hpHz, lpHz);
        }

        // 4. Right-Aligned Status Readout (automatically hides if window is narrowed)
        float statusW = ImGui::CalcTextSize(app.statusMsg.c_str()).x;
        float rightEdge = ImGui::GetWindowContentRegionMax().x;
        if (rightEdge - statusW > ImGui::GetItemRectMax().x + 16.0f) {
            ImGui::SameLine(rightEdge - statusW);
            ImGui::TextDisabled("%s", app.statusMsg.c_str());
        }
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
                    DrawTapPanel(tapNames[row][col], tapIDs[row][col], app.taps[tapIDs[row][col]], app);
                }
            } else {
                DrawMixerPanel(mixerNames[3][0], mixerIDs[3][0]);
                ImGui::SameLine(0, 11);
                DrawAboutCard(app);
                ImGui::SameLine(0, 11);

                ImGui::BeginGroup();
                ImGui::Dummy(ImVec2(0, 46));
                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 8));

                if (ImGui::Button("Ping-Pong", ImVec2(88, 28))) {
                    ImGui::OpenPopup("PingPongPopup");
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Configure 6-Tap Stereo Ping-Pong Routing");
                }

                if (ImGui::Button("Show IR", ImVec2(88, 28))) {
                    app.showIRWindow = !app.showIRWindow;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("View Live Stereo Impulse Response");
                }

                if (ImGui::Button("Diagram", ImVec2(88, 28))) {
                    app.showDiagramWindow = !app.showDiagramWindow;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("View Signal Flow & Panning Diagram");
                }

                ImGui::PopStyleVar();

                if (ImGui::BeginPopup("PingPongPopup")) {
                    static float ppFeedback = 0.55f;
                    static float ppWet = 0.75f;
                    static bool ppSumStereo = true;

                    ImGui::TextColored(ImVec4(0.30f, 0.80f, 0.95f, 1.0f), "Stereo Ping-Pong Routing");
                    ImGui::Separator();
                    ImGui::SliderFloat("Cascade Feedback", &ppFeedback, 0.0f, 0.95f, "%.2f");
                    ImGui::SliderFloat("Tap Output Level", &ppWet, 0.0f, 1.0f, "%.2f");
                    ImGui::Checkbox("Sum L+R Input to Tap 1", &ppSumStereo);

                    if (ImGui::Button("Apply 6-Tap Bounce", ImVec2(180, 0))) {
                        ApplyPingPongMatrix(app, ppFeedback, ppWet, ppSumStereo);
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Center All Pans")) {
                        for (int i = 0; i < 6; i++) app.taps[i].SetPanToMTD(i, 0.0f);
                    }
                    ImGui::EndPopup();
                }
                ImGui::EndGroup();

                ImGui::SameLine(0, 11);
                DrawMixerPanel(mixerNames[3][1], mixerIDs[3][1]);
            }
        }
        DrawFileModal(app);

        ImGui::End();
        ImGui::Render();
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        glViewport(0, 0, (int)disp.x, (int)disp.y);
        glClearColor(0.08f, 0.09f, 0.11f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window);

        if (app.showIRWindow) {
            if (!irWindow) {
                irWindow = SDL_CreateWindow("TAPIIR - Live Stereo Impulse Response",
                    SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 640, 420,
                    SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
                SDL_GL_MakeCurrent(irWindow, gl_context);
                irCtx = ImGui::CreateContext(ImGui::GetIO().Fonts);
                ImGui::SetCurrentContext(irCtx);
                ApplyModernAudioStyle();
                ImGui_ImplSDL2_InitForOpenGL(irWindow, gl_context);
                ImGui_ImplOpenGL3_Init("#version 130");
            }
            SDL_GL_MakeCurrent(irWindow, gl_context);
            ImGui::SetCurrentContext(irCtx);
            int irW = 640, irH = 420;
            SDL_GetWindowSize(irWindow, &irW, &irH);

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2((float)irW, (float)irH));
            DrawIRWindow(app);

            ImGui::Render();
            glViewport(0, 0, irW, irH);
            glClearColor(0.08f, 0.09f, 0.11f, 1.00f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(irWindow);

            ImGui::SetCurrentContext(mainCtx);
            SDL_GL_MakeCurrent(window, gl_context);
        } else if (irWindow) {
            SDL_GL_MakeCurrent(irWindow, gl_context);
            ImGui::SetCurrentContext(irCtx);
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplSDL2_Shutdown();
            ImGui::DestroyContext(irCtx);
            irCtx = nullptr;
            SDL_DestroyWindow(irWindow);
            irWindow = nullptr;
            ImGui::SetCurrentContext(mainCtx);
            SDL_GL_MakeCurrent(window, gl_context);
        }

        if (app.showDiagramWindow) {
            if (!diagramWindow) {
                diagramWindow = SDL_CreateWindow("TAPIIR - Live Signal Flow Diagram",
                    SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1060, 680,
                    SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
                SDL_GL_MakeCurrent(diagramWindow, gl_context);
                diagramCtx = ImGui::CreateContext(ImGui::GetIO().Fonts);
                ImGui::SetCurrentContext(diagramCtx);
                ApplyModernAudioStyle();
                ImGui_ImplSDL2_InitForOpenGL(diagramWindow, gl_context);
                ImGui_ImplOpenGL3_Init("#version 130");
            }
            SDL_GL_MakeCurrent(diagramWindow, gl_context);
            ImGui::SetCurrentContext(diagramCtx);
            int dgW = 1060, dgH = 680;
            SDL_GetWindowSize(diagramWindow, &dgW, &dgH);

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();

            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2((float)dgW, (float)dgH));
            DrawDiagramWindow(app);

            ImGui::Render();
            glViewport(0, 0, dgW, dgH);
            glClearColor(0.08f, 0.09f, 0.11f, 1.00f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(diagramWindow);

            ImGui::SetCurrentContext(mainCtx);
            SDL_GL_MakeCurrent(window, gl_context);
        } else if (diagramWindow) {
            SDL_GL_MakeCurrent(diagramWindow, gl_context);
            ImGui::SetCurrentContext(diagramCtx);
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplSDL2_Shutdown();
            ImGui::DestroyContext(diagramCtx);
            diagramCtx = nullptr;
            SDL_DestroyWindow(diagramWindow);
            diagramWindow = nullptr;
            ImGui::SetCurrentContext(mainCtx);
            SDL_GL_MakeCurrent(window, gl_context);
        }
    }

    delete app.irMtd;
    if (irWindow) {
        SDL_GL_MakeCurrent(irWindow, gl_context);
        ImGui::SetCurrentContext(irCtx);
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(irCtx);
        SDL_DestroyWindow(irWindow);
    }
    if (diagramWindow) {
        SDL_GL_MakeCurrent(diagramWindow, gl_context);
        ImGui::SetCurrentContext(diagramCtx);
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext(diagramCtx);
        SDL_DestroyWindow(diagramWindow);
    }
    SDL_GL_MakeCurrent(window, gl_context);
    ImGui::SetCurrentContext(mainCtx);
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext(mainCtx);
    SDL_GL_DeleteContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
