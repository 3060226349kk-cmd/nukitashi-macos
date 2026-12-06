// audit_nukitashi_assets.cpp — Read-only static & offscreen ANGLE Metal pbuffer
// verification of NUKITASHI (v2.0.2) 8-volume PFS (pf8+pf6) chain, all 64
// PC/DX11/MB shaders, RFT3 gaiji bitmap font + mixed TTF/RFT TextSpan rendering,
// all 21 WMV3+WMAv2/WMAPro movies, all 11 Theora OGV + companion _m.ogv alpha
// masks, and BOWX/BOWG/BOWS v1003 saves.
// Never opens a window and never writes to the game or user save directories.

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include "audio/audio.h"
#include "config/ini.h"
#include "pack/pack_manager.h"
#include "render/compositor.h"
#include "render/layer_shader.h"
#include "render/rft_font.h"
#include "render/video_decoder.h"
#include "render/video_player.h"
#include "save/native_save.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#ifndef EGL_PLATFORM_ANGLE_ANGLE
#define EGL_PLATFORM_ANGLE_ANGLE 0x3202
#endif
#ifndef EGL_PLATFORM_ANGLE_TYPE_ANGLE
#define EGL_PLATFORM_ANGLE_TYPE_ANGLE 0x3203
#endif
#ifndef EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE
#define EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE 0x3489
#endif

namespace fs = std::filesystem;

namespace {

void Require(bool ok, const std::string &msg) {
    if (!ok) {
        std::cerr << "AUDIT FAIL: " << msg << "\n";
        std::exit(1);
    }
}

std::vector<uint8_t> ReadDiskFile(const fs::path &p) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    Require(bool(in), "open file " + p.string());
    const auto sz = static_cast<size_t>(in.tellg());
    std::vector<uint8_t> buf(sz);
    in.seekg(0);
    if (sz > 0) Require(bool(in.read(reinterpret_cast<char *>(buf.data()), sz)), "read " + p.string());
    return buf;
}

std::string NormPath(std::string s) {
    for (char &c : s) {
        if (c == '\\') c = '/';
        else c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

} // namespace

int main(int argc, char **argv) {
    const char *home_env = std::getenv("HOME");
    const std::string default_dir =
        (home_env && home_env[0]) ? (std::string(home_env) + "/Projects/Gal/NUKITASHI") : std::string();
    const std::string game_dir = (argc >= 2) ? argv[1] : default_dir;
    Require(!game_dir.empty(), "Usage: audit_nukitashi_assets <game_dir>");
    setenv("ANGLE_DEFAULT_PLATFORM", "metal", 1);

    // 1. Offscreen ANGLE Metal pbuffer context
    PFNEGLGETPLATFORMDISPLAYEXTPROC getPlatformDisplayEXT =
        reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
            eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay dpy = EGL_NO_DISPLAY;
    if (getPlatformDisplayEXT) {
        const EGLint attrs[] = {
            EGL_PLATFORM_ANGLE_TYPE_ANGLE,
            EGL_PLATFORM_ANGLE_TYPE_METAL_ANGLE,
            EGL_NONE
        };
        dpy = getPlatformDisplayEXT(EGL_PLATFORM_ANGLE_ANGLE,
                                    reinterpret_cast<void *>(EGL_DEFAULT_DISPLAY), attrs);
    }
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    Require(dpy != EGL_NO_DISPLAY && eglInitialize(dpy, nullptr, nullptr), "EGL init");
    eglBindAPI(EGL_OPENGL_ES_API);

    const EGLint cfgAttrs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };
    EGLConfig cfg = nullptr;
    EGLint ncfg = 0;
    Require(eglChooseConfig(dpy, cfgAttrs, &cfg, 1, &ncfg) && ncfg > 0, "eglChooseConfig");
    const EGLint pbAttrs[] = {EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pbAttrs);
    const EGLint ctxAttrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctxAttrs);
    Require(surf != EGL_NO_SURFACE && ctx != EGL_NO_CONTEXT &&
                eglMakeCurrent(dpy, surf, surf, ctx),
            "EGL pbuffer makeCurrent");

    const char *renderer = reinterpret_cast<const char *>(glGetString(GL_RENDERER));
    GLint max_tex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_tex);
    std::cout << "[Audit] GL_RENDERER = " << (renderer ? renderer : "null")
              << " | GL_MAX_TEXTURE_SIZE = " << max_tex << "\n";
    Require(renderer && std::strstr(renderer, "Metal") != nullptr,
            "ANGLE renderer must be Metal");
    Require(max_tex >= 8192, "GL_MAX_TEXTURE_SIZE >= 8192 for tall CGs");

    // 2. Open full 8-volume PFS chain (7 pf8 + 1 pf6 patch .021)
    artc::PackManager pm;
    Require(pm.OpenChain((fs::path(game_dir) / "NUKITASHI.pfs").string(), {}),
            "PackManager::OpenChain(NUKITASHI.pfs)");
    std::cout << "[Audit] PFS volumes = " << pm.Packs().size() << "\n";
    Require(pm.Packs().size() == 8,
            "Expected all 8 PFS volumes (.pfs + .000/.001/.002/.010/.011/.020/.021)");

    std::vector<uint8_t> ini_bytes;
    Require(pm.Read("system.ini", ini_bytes), "Read system.ini");
    artc::Ini ini;
    ini.Parse(std::string(ini_bytes.begin(), ini_bytes.end()));
    Require(ini.GetInt("WINDOWS", "WIDTH", 0) == 1600 &&
                ini.GetInt("WINDOWS", "HEIGHT", 0) == 900,
            "WINDOWS stage must be 1600x900");

    std::vector<uint8_t> tbl_bytes;
    Require(pm.Read("system/table/list_windows.tbl", tbl_bytes), "Read list_windows.tbl");
    const std::string tbl_str(tbl_bytes.begin(), tbl_bytes.end());
    Require(tbl_str.find("game_ver=\"2.0.2\"") != std::string::npos,
            "pf6 patch .021 list_windows.tbl (v2.0.2) must override base");

    // 3. Compile ALL PC / DX11 / Mobile HLSL & GLSL shaders on ANGLE Metal
    artc::LayerShaders shaders;
    std::set<std::string> shader_paths;
    for (const auto &pack : pm.Packs()) {
        for (const auto &entry : pack->Entries()) {
            const std::string norm = NormPath(entry.name);
            if (norm.rfind("system/shader/", 0) != 0) continue;
            if (norm.find(".hlsl") == std::string::npos &&
                norm.find(".glsl") == std::string::npos) continue;
            // Skip stray backup copy with spaces ("mul - コピー.hlsl") not referenced by scripts,
            // but still test every real pc/, pc/dx11/, and mb/ shader!
            if (norm.find(" - ") != std::string::npos) continue;
            shader_paths.insert(norm);
        }
    }
    size_t shader_ok = 0;
    std::vector<std::string> failed_shaders;
    for (const std::string &sp : shader_paths) {
        std::vector<uint8_t> code;
        Require(pm.Read(sp, code), "Read shader " + sp);
        const std::string src(code.begin(), code.end());
        if (shaders.Load(sp, src)) {
            ++shader_ok;
        } else {
            failed_shaders.push_back(sp);
            std::cerr << "[Audit] Shader failed to compile on ANGLE Metal: " << sp << "\n";
        }
    }
    std::cout << "[Audit] ANGLE Metal shaders compiled: " << shader_ok << "/" << shader_paths.size() << "\n";
    Require(!shader_paths.empty() && failed_shaders.empty(),
            "Every shader in NUKITASHI.pfs must compile on ANGLE Metal");
    shaders.ReleaseGl();

    // 4. Verify RFT3 gaiji_40.rft + mixed TTF/RFT TextSpan rendering on ANGLE Metal
    {
        int matched = 0;
        const std::string rft_path = artc::RftFont::ResolvePackPath(pm, "font/gaiji", 40, &matched);
        Require(!rft_path.empty() && matched == 40, "Resolve font/gaiji -> font/gaiji_40.rft");
        std::vector<uint8_t> rft_bytes;
        Require(pm.Read(rft_path, rft_bytes), "Read " + rft_path);
        artc::RftFont rft;
        Require(rft.Load(std::move(rft_bytes), matched), "RftFont::Load gaiji_40.rft");
        int decoded_glyphs = 0;
        for (uint32_t cp = '0'; cp <= '9'; ++cp) {
            std::vector<uint8_t> px;
            int gw = 0, gh = 0;
            bool is_rgba = false;
            Require(rft.DecodeGlyph(cp, px, gw, gh, is_rgba),
                    std::string("Decode gaiji glyph '") + static_cast<char>(cp) + "'");
            Require(gw > 0 && gh == 40, "gaiji glyph height == 40");
            ++decoded_glyphs;
        }
        std::cout << "[Audit] RFT3 gaiji_40.rft verified: " << decoded_glyphs << "/10 glyphs decoded.\n";

        artc::Compositor comp;
        comp.SetPackManager(&pm);
        comp.Init(1600, 900);
        Require(comp.LoadFont("font/ResourceHanRoundedCN-Medium.ttf"),
                "Load Chinese TTF font/ResourceHanRoundedCN-Medium.ttf");
        const std::string line = "测试外字1继续对话";
        const size_t pos = line.find('1');
        artc::TextSpan gaiji_span;
        gaiji_span.start = pos;
        gaiji_span.length = 1;
        gaiji_span.face = "font/gaiji";
        gaiji_span.size = 40.0f;
        gaiji_span.outline = 0;
        gaiji_span.shadow = 0;
        Require(comp.SetText("audit.mw", line, 32.0f, 0xFFFFFF, 1000.0f,
                             {{"outline", "2"}, {"outlinecolor", "000000"}}, {}, {gaiji_span}),
                "Compositor::SetText with mixed TTF + RFT3 gaiji span");
        int cw = 0, ch = 0;
        Require(comp.GetMessageLayerMetrics("audit.mw", cw, ch) && cw > 150 && cw < 600 && ch >= 32,
                "GetMessageLayerMetrics returns tight width (not wrapWidth 1000) and valid height");
        comp.Update(0.0);
        comp.Draw();

        // Also test paired OGV + _m.ogv alpha mask compositing via VideoPlayer
        artc::Audio silent_audio;
        auto main_ogv = std::make_shared<std::vector<uint8_t>>();
        auto mask_ogv = std::make_shared<std::vector<uint8_t>>();
        Require(pm.Read("image/anime/em_ap1.ogv", *main_ogv), "Read image/anime/em_ap1.ogv");
        Require(pm.Read("image/anime/em_ap1_m.ogv", *mask_ogv), "Read image/anime/em_ap1_m.ogv");
        artc::VideoPlayer vp(comp, silent_audio);
        Require(vp.Start(main_ogv, "audit.ani", true, false, 1000, 0.0, mask_ogv) && vp.HasMask(),
                "VideoPlayer paired _m.ogv alpha mask active");
        comp.Update(16.0);
        comp.Draw();
        vp.Stop();
        comp.Shutdown();
        std::cout << "[Audit] Mixed TTF+RFT3 text (tight=" << cw << "x" << ch
                  << ") & paired _m.ogv alpha render verified on ANGLE Metal.\n";
    }

    // 5. Verify ALL 21 movie/*.dat (wmv3 + wmav2/wmapro) and ALL 11 image/anime/*.ogv
    {
        size_t mov_count = 0;
        for (const auto &entry : fs::directory_iterator(fs::path(game_dir) / "movie")) {
            if (!entry.is_regular_file()) continue;
            const std::string fn = entry.path().filename().string();
            if (fn.size() < 4 || fn.substr(fn.size() - 4) != ".dat") continue;
            auto bytes = std::make_shared<std::vector<uint8_t>>(ReadDiskFile(entry.path()));
            artc::VideoDecoder dec;
            Require(dec.Open(bytes), "VideoDecoder::Open movie/" + fn);
            artc::VideoDecoder::Frame frame;
            Require(dec.Next(frame) && frame.width == 1600 && frame.height == 900,
                    "Decode 1600x900 first frame of movie/" + fn);
            auto aud = dec.OpenAudio(false);
            Require(aud != nullptr, "OpenAudio movie/" + fn);
            std::vector<int16_t> pcm(4096);
            Require(aud->ReadStereo(pcm.data(), 2048) > 0, "Decode audio PCM movie/" + fn);
            ++mov_count;
        }
        std::cout << "[Audit] All WMV3 + WMAv2/WMAPro movies decoded OK: " << mov_count << "\n";
        Require(mov_count == 21, "Expected all 21 movie/*.dat files");

        size_t ogv_count = 0;
        size_t ogv_total_frames = 0;
        std::set<std::string> seen_ogv;
        for (const auto &pack : pm.Packs()) {
            for (const auto &entry : pack->Entries()) {
                const std::string norm = NormPath(entry.name);
                if (norm.size() < 4 || norm.substr(norm.size() - 4) != ".ogv") continue;
                if (!seen_ogv.insert(norm).second) continue;
                auto bytes = std::make_shared<std::vector<uint8_t>>();
                Require(pm.Read(norm, *bytes), "Read " + norm);
                artc::VideoDecoder dec;
                Require(dec.Open(bytes), "VideoDecoder::Open " + norm);
                artc::VideoDecoder::Frame frame;
                size_t frames = 0;
                while (dec.Next(frame)) {
                    Require(frame.width == 1600 && frame.height == 900,
                            "Decode 1600x900 frame of " + norm);
                    ++frames;
                }
                Require(frames > 0, "Zero frames decoded from " + norm);
                ogv_total_frames += frames;
                ++ogv_count;
            }
        }
        std::cout << "[Audit] All Theora .ogv animations full-decoded OK: " << ogv_count
                  << " files (" << ogv_total_frames << " total frames)\n";
        Require(ogv_count == 11, "Expected all 11 image/anime/*.ogv files");
    }

    // 6. Verify BOWG / BOWX / BOWS v1003 saves in savedata/
    {
        const fs::path sdir = fs::path(game_dir) / "savedata";
        std::string err;
        artc::NativeGlobals globals;
        Require(artc::DecodeNativeGlobals(ReadDiskFile(sdir / "saveg.dat"), globals, err),
                "Decode BOWG saveg.dat: " + err);
        std::map<std::string, std::string> sys_map;
        Require(artc::DecodeNativeSystem(ReadDiskFile(sdir / "system.dat"), sys_map, err),
                "Decode BOWX system.dat: " + err);
        artc::NativeSave save1;
        Require(artc::DecodeNativeSave(ReadDiskFile(sdir / "save0001.dat"), save1, err),
                "Decode BOWS save0001.dat: " + err);
        std::cout << "[Audit] BOWG (" << globals.variables.size()
                  << " vars), BOWX (" << sys_map.size()
                  << " sysvars), BOWS save0001.dat verified OK.\n";
    }

    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(dpy, ctx);
    eglDestroySurface(dpy, surf);
    eglTerminate(dpy);
    std::cout << "[Audit] ALL NUKITASHI STATIC & OFFSCREEN METAL AUDITS PASSED.\n";
    return 0;
}
