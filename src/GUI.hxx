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
        float l = std::fabs(mtd->GetGain(outL, id));
        float r = std::fabs(mtd->GetGain(outR, id));
        float sum = l + r;
        if (sum < 0.0001f) return 0.0f; // Center if muted
        return std::clamp((r - l) / sum, -1.0f, 1.0f);
    }

    void SetPanToMTD(int id, float pan) {
        int outL = mtd->ChannelID(0);
        int outR = mtd->ChannelID(1);
        float curL = mtd->GetGain(outL, id);
        float curR = mtd->GetGain(outR, id);

        float level = std::max(std::fabs(curL), std::fabs(curR));
        if (level < 0.0001f) level = 0.70f;

        float sign = (std::fabs(curR) > std::fabs(curL))
            ? (curR < 0.0f ? -1.0f : 1.0f)
            : (curL < 0.0f ? -1.0f : 1.0f);

        float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * 0.78539816f; // pi / 4
        mtd->SetGain(outL, id, sign * level * std::cos(angle));
        mtd->SetGain(outR, id, sign * level * std::sin(angle));
    }
};

struct AppState {
    TapUIState taps[6];
    std::string currentFile;
    char fileInputBuf[512] = "untitled.mtd";
    std::filesystem::path launchDir = std::filesystem::current_path();
    std::filesystem::path currentDir = std::filesystem::current_path();
    std::vector<std::string> dirSubFolders;
    std::vector<std::string> dirMtdFiles;

    bool showIRModal = false;
    bool showDiagramModal = false;
    bool showFileModal = false;
    bool fileModalIsSave = false;
    std::string statusMsg = "Ready";

    short irOutBuffer[1024] = {0};
    MTD<float, short>* irMtd = nullptr;
    GLuint tapirTex = 0;

    void RefreshAllFromMTD() {
        for (int i = 0; i < 6; i++) taps[i].PullFromMTD(i);
    }
};

void ScanDirectory(AppState& app);
void DrawIRModal(AppState& app);
void DrawDiagramModal(AppState& app);
void DrawFileModal(AppState& app);
void ComputeIR(AppState& app);
GLuint CreateOriginalTapirTexture();

#endif
