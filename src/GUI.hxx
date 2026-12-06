#ifndef __TAPIIR_IMGUI_HXX__
#define __TAPIIR_IMGUI_HXX__

#include <string>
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
