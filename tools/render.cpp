// Offline test renderer for the SE-02 engine (not part of the plugin).
// usage: se02_render patch.PRM out.wav [mode]
//   mode: riff (default) | sweep | selfosc | env
#include "../Source/engine/Engine.h"
#include "../Source/engine/PrmFile.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>
#include <string>
#include <cstring>
#include <cstdlib>

using namespace se02;

static void writeWav (const char* path, const std::vector<float>& d, int sr)
{
    FILE* f = std::fopen (path, "wb");
    if (! f) return;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const uint32_t bytes = (uint32_t) d.size() * 2;
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (1); w32 ((uint32_t) sr); w32 ((uint32_t) sr * 2); w16 (2); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (bytes);
    for (float x : d)
    {
        float c = x < -1 ? -1 : (x > 1 ? 1 : x);
        int16_t s = (int16_t) (c * 32767.0f);
        std::fwrite (&s, 2, 1, f);
    }
    std::fclose (f);
}

int main (int argc, char** argv)
{
    if (argc < 3) { std::printf ("usage: %s patch.PRM out.wav [riff|sweep|selfosc|env]\n", argv[0]); return 1; }
    const int sr = 48000;
    {
        auto& c = calib();
        struct { const char* n; float* v; } t[] = {
            { "CAL_CUTOFF_MIN", &c.cutoffMinHz }, { "CAL_INV", &c.invOffset }, { "CAL_FBGAIN", &c.fbGain }, { "CAL_ECURVE", &c.emphCurve }, { "CAL_CUTOFF_BASE", &c.cutoffBaseHz }, { "CAL_SPAN", &c.cutoffSpanOct },
            { "CAL_CONTOUR", &c.contourOct }, { "CAL_KEYREF", &c.keytrackRef }, { "CAL_EMPH", &c.emphMax },
            { "CAL_BASSCOMP", &c.bassComp }, { "CAL_HPF", &c.outHpfHz }, { "CAL_DRIVE", &c.mixDrive },
            { "CAL_DECAY", &c.decayScale }, { "CAL_VCA", &c.vcaDrive }, { "CAL_ATTACK", &c.attackScale } };
        for (auto& x : t) if (const char* v = std::getenv (x.n)) *x.v = (float) std::atof (v);
    }
    Engine e;
    std::string mode = argc > 3 ? argv[3] : "riff";

    if (std::strcmp (argv[1], "-") != 0)
    {
        std::ifstream in (argv[1], std::ios::binary);
        std::stringstream ss; ss << in.rdbuf();
        Patch p;
        if (! parsePrm (ss.str(), p)) { std::printf ("bad prm\n"); return 1; }
        for (auto& kv : p.values) e.setParam (kv.first, (float) kv.second);
        std::printf ("patch: %s (%zu params)\n", p.name.c_str(), p.values.size());
    }
    // extra overrides: KEY=VALUE
    for (int a = 4; a < argc; ++a)
    {
        std::string s = argv[a];
        auto eq = s.find ('=');
        if (eq == std::string::npos) continue;
        int idx = paramIndexForKey (s.substr (0, eq));
        if (idx >= 0) e.setParam (idx, (float) std::atof (s.substr (eq + 1).c_str()));
    }
    e.prepare (sr, 512);

    std::vector<float> outBuf;
    auto run = [&] (double seconds) {
        int n = (int) (seconds * sr);
        std::vector<float> b ((size_t) n);
        for (int i = 0; i < n; i += 256)
            e.process (b.data() + i, std::min (256, n - i));
        outBuf.insert (outBuf.end(), b.begin(), b.end());
    };

    if (mode == "riff")
    {
        const int notes[] = { 36, 36, 48, 36, 39, 36, 43, 41, 36, 36, 48, 36, 46, 43, 41, 39 };
        for (int rep = 0; rep < 2; ++rep)
            for (int nn : notes)
            {
                e.noteOn (nn, 0.9f);
                run (0.16);
                e.noteOff (nn);
                run (0.09);
            }
        e.noteOn (48, 0.9f); run (1.2); e.noteOff (48); run (1.5);
    }
    else if (mode == "lead")
    {
        const int notes[] = { 60, 63, 67, 70, 72, 70, 67, 63 };
        for (int nn : notes) { e.noteOn (nn, 0.9f); run (0.45); e.noteOff (nn); run (0.05); }
        e.noteOn (60, 0.9f); run (2.0); e.noteOff (60); run (2.0);
    }
    else if (mode == "sweep")
    {
        e.noteOn (36, 1.0f);
        for (int i = 0; i <= 255; ++i) { e.setParam (P_FLT_CUTOFF, (float) i); run (0.02); }
        e.noteOff (36); run (0.5);
    }
    else if (mode == "selfosc")
    {
        e.setParam (P_FLT_EMPHASIS, 255);
        e.setParam (P_MIX_OSC1, 0);
        e.noteOn (60, 1.0f);
        for (int i = 0; i <= 255; i += 1) { e.setParam (P_FLT_CUTOFF, (float) i); run (0.02); }
        e.noteOff (60); run (0.3);
    }
    else if (mode == "list")
    {
        // stdin lines: onset_seconds duration_seconds midi_note
        struct Ev { double t, d; int n; };
        std::vector<Ev> evs; double t, d; int nn;
        while (std::scanf ("%lf %lf %d", &t, &d, &nn) == 3) evs.push_back ({ t, d, nn });
        double now = 0; size_t i = 0;
        std::vector<std::pair<double,int>> offs;
        const double end = evs.empty() ? 1.0 : evs.back().t + evs.back().d + 1.5;
        const double blk = 64.0 / sr;
        while (now < end)
        {
            while (i < evs.size() && evs[i].t <= now) { e.noteOn (evs[i].n, 0.9f); offs.push_back ({ evs[i].t + evs[i].d, evs[i].n }); ++i; }
            for (auto it = offs.begin(); it != offs.end();) { if (it->first <= now) { e.noteOff (it->second); it = offs.erase (it); } else ++it; }
            run (blk); now += blk;
        }
    }
    else if (mode == "env")
    {
        e.noteOn (48, 1.0f); run (1.0); e.noteOff (48); run (1.0);
    }
    writeWav (argv[2], outBuf, sr);
    float pk = 0; double rms = 0;
    for (float x : outBuf) { pk = std::max (pk, std::fabs (x)); rms += x * x; }
    std::printf ("wrote %s  %.2fs  peak %.3f  rms %.4f\n", argv[2], outBuf.size() / (double) sr, pk, std::sqrt (rms / outBuf.size()));
    return 0;
}
