/**
 * @file sandbox.h
 * @ingroup lab
 * @brief Interfaz polimórfica `IStructureSandbox` y utilidades compartidas de rasterizado, colores y parseo.
 */

#ifndef __LAB_SANDBOX_H__
#define __LAB_SANDBOX_H__

#include "types.h"
#include "../utilities/ansi_metrics.h"
#include "../utilities/ansi_style.h"
#include "../utilities/clipped_graph_renderer.h"
#include "../utilities/layouts.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

namespace aedav_lab {

inline std::string colorThemeName(ColorTheme theme) {
    switch (theme) {
        case ColorTheme::Semantic: return "Semántico";
        case ColorTheme::Modular:  return "Modular";
        case ColorTheme::Plain:    return "Plano";
    }
    return "Semántico";
}

inline std::string lineStyleName(ConsoleLineStyle style) {
    switch (style) {
        case ConsoleLineStyle::Rounded:       return "Rounded";
        case ConsoleLineStyle::Sharp:         return "Sharp";
        case ConsoleLineStyle::DivisionSlash: return "Slash";
        case ConsoleLineStyle::Ascii:         return "Ascii";
    }
    return "Rounded";
}

inline ConsoleLineStyle nextLineStyle(ConsoleLineStyle style) {
    switch (style) {
        case ConsoleLineStyle::Rounded:       return ConsoleLineStyle::Sharp;
        case ConsoleLineStyle::Sharp:         return ConsoleLineStyle::DivisionSlash;
        case ConsoleLineStyle::DivisionSlash: return ConsoleLineStyle::Ascii;
        case ConsoleLineStyle::Ascii:         return ConsoleLineStyle::Rounded;
    }
    return ConsoleLineStyle::Rounded;
}

inline ColorTheme nextColorTheme(ColorTheme theme) {
    switch (theme) {
        case ColorTheme::Semantic: return ColorTheme::Modular;
        case ColorTheme::Modular:  return ColorTheme::Plain;
        case ColorTheme::Plain:    return ColorTheme::Semantic;
    }
    return ColorTheme::Semantic;
}

inline std::string toLowerCopy(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

inline std::string trimCopy(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    size_t e = s.size();
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

inline std::vector<std::string> tokenizeCommand(const std::string& raw) {
    std::vector<std::string> tokens;
    size_t i = 0;
    while (i < raw.size()) {
        while (i < raw.size() && std::isspace(static_cast<unsigned char>(raw[i]))) ++i;
        if (i >= raw.size()) break;
        std::string tok;
        char q = raw[i];
        if (q == '"' || q == '\'') {
            ++i;
            while (i < raw.size() && raw[i] != q) {
                if (raw[i] == '\\' && i + 1 < raw.size()) ++i;
                tok.push_back(raw[i++]);
            }
            if (i < raw.size() && raw[i] == q) ++i;
        } else {
            while (i < raw.size() && !std::isspace(static_cast<unsigned char>(raw[i]))) {
                tok.push_back(raw[i++]);
            }
        }
        tokens.push_back(std::move(tok));
    }
    return tokens;
}

inline bool parseTX(const std::string& s, TX& out) {
    try {
        size_t pos = 0;
        long long v = std::stoll(s, &pos);
        if (pos != s.size()) return false;
        out = static_cast<TX>(v);
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parseDouble(const std::string& s, double& out) {
    try {
        size_t pos = 0;
        double v = std::stod(s, &pos);
        if (pos != s.size()) return false;
        out = v;
        return true;
    } catch (...) {
        return false;
    }
}

inline std::string modularColorText(const std::string& text, long long seed) {
    static const Color palette[] = {
        Color::BrightRed, Color::BrightGreen, Color::BrightYellow, Color::BrightBlue,
        Color::BrightMagenta, Color::BrightCyan, Color::Cyan, Color::Green
    };
    constexpr long long N = static_cast<long long>(sizeof(palette) / sizeof(palette[0]));
    long long idx = ((seed * 5 + 3) % N + N) % N;
    return styled(text).add(palette[idx]).bold().str();
}

inline std::string modularColorStr(const std::string& text) {
    long long h = 0;
    for (unsigned char c : text) h = h * 31 + c;
    return modularColorText(text, h);
}

inline std::vector<std::string> renderGraphToViewport(const VisualGraph& graph,
                                                      ConsoleLineStyle style,
                                                      TX view_w, TX view_h,
                                                      TX scroll_x, TX scroll_y,
                                                      TX& out_gw, TX& out_gh,
                                                      const std::string& empty_msg = "(Estructura vacía)") {
    if (graph.nodes.empty()) {
        out_gw = static_cast<TX>(visible_length(empty_msg));
        out_gh = 1;
        std::vector<std::string> lines(static_cast<size_t>(std::max<TX>(1, view_h)), "");
        lines[0] = styled(empty_msg).dim().italic().str();
        return lines;
    }
    out_gw = std::max<TX>(1, graph.width);
    out_gh = std::max<TX>(1, graph.height);
    std::ostringstream dummy;
    ClippedGraphRenderer renderer(dummy, view_w, view_h, scroll_x, scroll_y, 0, 0, false, style);
    return renderer.renderToLines(graph);
}

template <typename Container, typename Layout>
inline VisualGraph captureVisualGraph(const Container& container, Layout&& layout) {
    struct GraphCapture {
        VisualGraph out;
        VisualGraph render(const VisualGraph& vg) {
            out = vg;
            return vg;
        }
    } cap;
    container.draw(std::forward<Layout>(layout), cap);
    return cap.out;
}

inline std::vector<std::string> clipLinesToViewport(const std::vector<std::string>& raw_lines,
                                                    TX view_w, TX view_h,
                                                    TX scroll_x, TX scroll_y,
                                                    TX& out_gw, TX& out_gh) {
    out_gh = static_cast<TX>(raw_lines.size());
    out_gw = 1;
    for (const auto& l : raw_lines) {
        out_gw = std::max(out_gw, static_cast<TX>(visible_length(l)));
    }
    std::vector<std::string> out(static_cast<size_t>(std::max<TX>(1, view_h)), "");
    for (TX r = 0; r < view_h; ++r) {
        TX src_r = scroll_y + r;
        if (src_r >= 0 && static_cast<size_t>(src_r) < raw_lines.size()) {
            const std::string& src = raw_lines[static_cast<size_t>(src_r)];
            if (scroll_x <= 0) {
                out[static_cast<size_t>(r)] = Ansi::fitWidth(src, static_cast<size_t>(view_w));
            } else {
                std::string plain = Ansi::stripAnsi(src);
                std::string sliced = Ansi::utf8Slice(plain, static_cast<size_t>(scroll_x),
                                                     static_cast<size_t>(scroll_x + view_w));
                out[static_cast<size_t>(r)] = Ansi::fitWidth(sliced, static_cast<size_t>(view_w));
            }
        }
    }
    return out;
}

inline std::filesystem::path ensureLabDataDir() {
    std::filesystem::path dir = std::filesystem::path("output") / "lab";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

class IStructureSandbox {
public:
    virtual ~IStructureSandbox() = default;

    virtual StructureId id() const = 0;
    virtual std::string name() const = 0;
    virtual std::string subtitle() const = 0;
    virtual std::string mixinsSummary() const = 0;
    virtual bool isReadOnly() const { return false; }

    virtual const std::vector<ViewModeSpec>& views() const = 0;
    virtual const std::vector<ActionSpec>& actions() const = 0;

    virtual std::vector<std::string> renderCanvas(TX view_idx,
                                                  ColorTheme theme,
                                                  ConsoleLineStyle style,
                                                  TX view_w, TX view_h,
                                                  TX scroll_x, TX scroll_y,
                                                  TX& out_graph_w,
                                                  TX& out_graph_h) const = 0;

    virtual std::vector<std::string> inspectorLines() const = 0;

    virtual bool executeCommand(const std::string& raw_cmd,
                                std::string& out_banner,
                                bool* out_request_vtk = nullptr) = 0;

    virtual bool undo(std::string& out_banner) = 0;
    virtual bool redo(std::string& out_banner) = 0;
    virtual bool canUndo() const = 0;
    virtual bool canRedo() const = 0;

    virtual void launchInteractiveVtk() {}
};

template <typename Snapshot>
class SnapshotHistory {
    static constexpr size_t kMaxSteps = 64;
    std::vector<Snapshot> m_undo;
    std::vector<Snapshot> m_redo;

public:
    void clear() {
        m_undo.clear();
        m_redo.clear();
    }

    void push(Snapshot before) {
        if (m_undo.size() >= kMaxSteps) m_undo.erase(m_undo.begin());
        m_undo.push_back(std::move(before));
        m_redo.clear();
    }

    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

    bool popUndo(Snapshot current, Snapshot& out_prev) {
        if (m_undo.empty()) return false;
        m_redo.push_back(std::move(current));
        out_prev = std::move(m_undo.back());
        m_undo.pop_back();
        return true;
    }

    bool popRedo(Snapshot current, Snapshot& out_next) {
        if (m_redo.empty()) return false;
        m_undo.push_back(std::move(current));
        out_next = std::move(m_redo.back());
        m_redo.pop_back();
        return true;
    }
};

} // namespace aedav_lab

#endif // __LAB_SANDBOX_H__
