#ifndef __TAPIIR_IMGUI_HXX__
#define __TAPIIR_IMGUI_HXX__

#include <string>
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <system_error>
#include <SDL_opengl.h>
#include "MTD.hxx"
#include "MTDdecl.hxx"
#include "globals.hxx"

struct TapUIState {
    char digits[9] = {'0','0','0','0','0','0','0','0', 0};
    int samples = 1;
    static constexpr int pointPos = 3;
    bool muted = false;
    bool soloed = false;
    float savedOutL = 0.0f;
    float savedOutR = 0.0f;
    bool hasSavedOut = false;

    void SyncFromSamples() {
        int s = std::max(1, samples);
        int t = usebpm
            ? int((double(s) * 256.0 * double(bpm)) / (48000.0 * 60.0))
            : int((double(s) * 100000.0 / 48000.0));

        int div = usebpm ? division2 : division1;
        if (div < 1) div = 1;

        char* ptr = digits + 8;
        *ptr = 0;
        int dec = 0;
        while (dec < 8 - pointPos) {
            ptr--;
            *ptr = '0' + (t % div);
            t /= div;
            dec++;
        }
        div = division1;
        while (dec < 8) {
            ptr--;
            *ptr = '0' + (t % div);
            t /= div;
            dec++;
        }
    }

    void CalcSamplesFromDigits() {
        int div = division1;
        unsigned int t = 0;
        for (int i = 0; i < 8; i++) {
            if (i == pointPos && usebpm) div = std::max(1, division2);
            t *= div;
            t += (digits[i] - '0');
        }
        unsigned int s = usebpm
            ? (unsigned int)((double(t) * 48000.0 * 60.0 / double(std::max(1, bpm))) / 256.0)
            : (unsigned int)((double(t) * 48000.0 / 100000.0));

        samples = std::max(1u, s);
    }

    void PullFromMTD(int id) {
        samples = std::max(1, (int)mtd->delaylen[id]);
        SyncFromSamples();
    }

    void PushToMTD(int id) {
        mtd->delaylen[id] = (delaylength_t)std::max(1, samples);
    }

    float GetPanFromMTD(int id) const {
        int outL = mtd->ChannelID(0);
        int outR = mtd->ChannelID(1);
        float l = std::fabs(hasSavedOut ? savedOutL : mtd->GetGain(outL, id));
        float r = std::fabs(hasSavedOut ? savedOutR : mtd->GetGain(outR, id));
        float sum = l + r;
        if (sum < 0.0001f) return 0.0f;
        return std::clamp((r - l) / sum, -1.0f, 1.0f);
    }

    void SetPanToMTD(int id, float pan) {
        int outL = mtd->ChannelID(0);
        int outR = mtd->ChannelID(1);
        float curL = hasSavedOut ? savedOutL : mtd->GetGain(outL, id);
        float curR = hasSavedOut ? savedOutR : mtd->GetGain(outR, id);

        float level = std::max(std::fabs(curL), std::fabs(curR));
        if (level < 0.0001f) level = 0.70f;

        float sign = (std::fabs(curR) > std::fabs(curL))
            ? (curR < 0.0f ? -1.0f : 1.0f)
            : (curL < 0.0f ? -1.0f : 1.0f);

        float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f;
        float newL = sign * level * std::cos(angle);
        float newR = sign * level * std::sin(angle);

        if (hasSavedOut) {
            savedOutL = newL;
            savedOutR = newR;
        } else {
            mtd->SetGain(outL, id, newL);
            mtd->SetGain(outR, id, newR);
        }
    }
};

enum class DiagramMode {
    CompactBus = 0,       // Mode 1: Original 8x9 Bus Matrix overview
    ClassicSchematic = 1, // Mode 2: 2002 Tapiir schematic (mixers, z^-p, bridge arcs)
    InteractivePatch = 2  // Mode 3: Full schematic + hover isolation & click-to-edit
};

struct DiagramViewState {
    DiagramMode mode     = DiagramMode::InteractivePatch;
    bool activeOnly      = true;  // Hide 0.00 gain connections
    bool showGainLabels  = false; // Show numeric gain values next to active nodes
    bool showBridgeArcs  = true;  // Draw classic semicircular wire-jump arcs
    int  hoveredTap      = -1;    // 0..5 = Tap 1..6, -1 = none
    bool windowNeedsSize = true;  // Resize window smoothly when switching modes
};

struct AppState {
    TapUIState taps[6];
    std::string currentFile;
    char fileInputBuf[512] = "untitled.mtd";
    std::filesystem::path launchDir = std::filesystem::current_path();
    std::filesystem::path currentDir = std::filesystem::current_path();
    std::vector<std::string> dirSubFolders;
    std::vector<std::string> dirMtdFiles;

    bool showIRWindow = false;
    bool showDiagramWindow = false;
    bool showFileModal = false;
    bool fileModalIsSave = false;
    std::string statusMsg = "Ready";

    short irOutBuffer[1024] = {0};
    MTD<float, short>* irMtd = nullptr;
    GLuint tapirTex = 0;
    DiagramViewState diagramView;

    void RefreshAllFromMTD() {
        for (int i = 0; i < 6; i++) {
            taps[i].muted = false;
            taps[i].soloed = false;
            taps[i].hasSavedOut = false;
            taps[i].PullFromMTD(i);
        }
    }

    void ApplyMuteSoloState() {
        int outL = mtd->ChannelID(0);
        int outR = mtd->ChannelID(1);

        bool anySolo = false;
        for (int i = 0; i < 6; i++) {
            if (taps[i].soloed) { anySolo = true; break; }
        }

        for (int i = 0; i < 6; i++) {
            bool shouldSilence = taps[i].muted || (anySolo && !taps[i].soloed);
            if (shouldSilence) {
                if (!taps[i].hasSavedOut) {
                    taps[i].savedOutL = mtd->GetGain(outL, i);
                    taps[i].savedOutR = mtd->GetGain(outR, i);
                    taps[i].hasSavedOut = true;
                }
                mtd->SetGain(outL, i, 0.0f);
                mtd->SetGain(outR, i, 0.0f);
            } else if (taps[i].hasSavedOut) {
                mtd->SetGain(outL, i, taps[i].savedOutL);
                mtd->SetGain(outR, i, taps[i].savedOutR);
                taps[i].hasSavedOut = false;
            }
        }
    }
};

void ScanDirectory(AppState& app);
void DrawPresetQuickCombo(AppState& app, float comboWidth = 175.0f);
void DrawIRWindow(AppState& app);
void DrawDiagramWindow(AppState& app);
void DrawFileModal(AppState& app);
void ComputeIR(AppState& app);
GLuint CreateOriginalTapirTexture();

#endif
