// SE-02 .PRM patch file reader / writer
// Developed by byte.
//
// Format (plain ASCII, CRLF):   KEY(value);
//   NAME1(16 chars, space padded);  NAME2();  COM_BENDRANGE(2); ...
#pragma once
#include "Params.h"
#include <string>
#include <map>
#include <sstream>
#include <cstdlib>
#include <cctype>

namespace se02
{
struct Patch
{
    std::string name = "INIT";
    std::map<int, int> values;   // ParamIndex -> raw value (only keys present in file)
};

inline int paramIndexForKey (const std::string& key)
{
    for (int i = 0; i < P_COUNT; ++i)
        if (key == paramDef (i).id) return i;
    return -1;
}

inline std::string trimRight (std::string s)
{
    while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\0')) s.pop_back();
    return s;
}

inline bool parsePrm (const std::string& text, Patch& out)
{
    out = Patch {};
    size_t pos = 0;
    int found = 0;
    while (pos < text.size())
    {
        const size_t open = text.find ('(', pos);
        if (open == std::string::npos) break;
        const size_t close = text.find (')', open);
        if (close == std::string::npos) break;
        // key = token before '(' on this line
        size_t ks = text.rfind ('\n', open);
        ks = (ks == std::string::npos) ? 0 : ks + 1;
        std::string key = text.substr (ks, open - ks);
        while (! key.empty() && std::isspace ((unsigned char) key.front())) key.erase (key.begin());
        while (! key.empty() && std::isspace ((unsigned char) key.back())) key.pop_back();
        const std::string val = text.substr (open + 1, close - open - 1);
        pos = close + 1;

        if (key == "NAME1") { out.name = trimRight (val); continue; }
        if (key == "NAME2") continue;
        const int idx = paramIndexForKey (key);
        if (idx < 0) continue;
        const auto& d = paramDef (idx);
        int v = std::atoi (val.c_str());
        if (v < d.minV) v = d.minV;
        if (v > d.maxV) v = d.maxV;
        out.values[idx] = v;
        ++found;
    }
    return found > 0;
}

inline std::string writePrm (const Patch& p)
{
    std::ostringstream o;
    std::string nm = p.name.substr (0, 16);
    nm.resize (16, ' ');
    o << "NAME1(" << nm << ");\r\n" << "NAME2();\r\n";
    for (int i = 0; i < P_COUNT; ++i)
    {
        if (! storedInPrm (i)) continue;
        auto it = p.values.find (i);
        const int v = it != p.values.end() ? it->second : paramDef (i).defV;
        o << paramDef (i).id << "(" << v << ");\r\n";
    }
    return o.str();
}

} // namespace se02
