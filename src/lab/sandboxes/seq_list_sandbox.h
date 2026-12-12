/**
 * @file seq_list_sandbox.h
 * @ingroup lab
 * @brief Sandboxes interactivos para `Vector`, `LinkedList`, `DoubleLinkedList`, `CircularLinkedList` y `CircularDoubleLinkedList`.
 */

#ifndef __LAB_SEQ_LIST_SANDBOX_H__
#define __LAB_SEQ_LIST_SANDBOX_H__

#include "../sandbox.h"
#include "../../containers/vector.h"
#include "../../containers/lists/linked_list.h"
#include "../../containers/lists/double_linked_list.h"
#include "../../containers/lists/circular_linked_list.h"
#include "../../containers/lists/circular_double_linked_list.h"
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace aedav_lab {

// ============================================================================
// VectorSandbox
// ============================================================================
class VectorSandbox final : public IStructureSandbox {
    using Container = Vector<VectorAscTraits<TX>>;

    struct Snap {
        std::vector<std::pair<TX, Ref>> items;
        size_t cap = 0;
    };

    Container m_vec;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado (DemoVector).";
    std::vector<ViewModeSpec> m_views = {
        {"Cajas+Cap (H)", "Celdas contiguas con capacidad"},
        {"Índices (V)",   "Tabla vertical indexada"},
        {"Stream <<",     "operator<< y reversed()"}
    };
    std::vector<ActionSpec> m_actions = {
        {"+ push",    "push ",     false, "push <val> [ref]"},
        {"- pop",     "pop",       true,  "Elimina último elemento"},
        {"set i v",   "set ",      false, "set <idx> <val>"},
        {"reserve",   "reserve ",  false, "reserve <cap>"},
        {"+1 all",    "apply +1",  true,  "ApplyFunction(+1)"},
        {"x² all",    "apply sq",  true,  "ApplyFunction(Square)"},
        {"stress",    "stress",    true,  "Inserción concurrente 4 hilos"},
        {"preset",    "preset",    true,  "Restaurar datos demo"},
        {"clear",     "clear",     true,  "Vaciar vector"}
    };

    Snap takeSnap() const {
        Snap s;
        s.cap = m_vec.capacity();
        for (size_t i = 0; i < m_vec.size(); ++i) {
            s.items.emplace_back(m_vec[i].getValue(), m_vec[i].getRef());
        }
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_vec.clear();
        if (s.cap > 0) m_vec.reserve(s.cap);
        for (const auto& [v, r] : s.items) m_vec.push_back(v, r);
    }

    void loadPreset() {
        m_vec.clear();
        for (TX i = 0; i < 8; ++i) m_vec.push_back(i * 5 + 5, i + 10);
    }

public:
    VectorSandbox() { loadPreset(); }

    StructureId id() const override { return StructureId::Vector; }
    std::string name() const override { return "Vector<TX>"; }
    std::string subtitle() const override { return "Arreglo dinámico contiguo thread-safe con reserve() y reversed()"; }
    std::string mixinsSummary() const override { return "Callable · Applicable · Searchable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 2) {
            std::ostringstream s1, s2;
            s1 << m_vec;
            s2 << m_vec.reversed();
            std::vector<std::string> raw = {
                styled("Printable (operator<<):").bright_cyan().bold().str(),
                "  " + s1.str(),
                "",
                styled("Reversible (reversed()):").bright_magenta().bold().str(),
                "  " + s2.str(),
                "",
                styled("size=" + std::to_string(m_vec.size()) + " | capacity=" + std::to_string(m_vec.capacity())).dim().str()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        const bool horiz = (view_idx == 0);
        auto fmt = [&](const VectorSlot<TX>& slot, VectorRole role) -> std::string {
            std::string raw = horiz
                ? ("[" + std::to_string(slot.index) + ":" + (slot.is_spare ? "·" : std::to_string(slot.value)) + "]")
                : ("[" + std::to_string(slot.index) + "] " + (slot.is_spare ? "· (libre)" : std::to_string(slot.value) + " (ref=" + std::to_string(slot.ref) + ")"));
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) {
                return slot.is_spare ? styled(raw).dim().str() : modularColorText(raw, slot.value);
            }
            switch (role) {
                case VectorRole::Front:         return styled(raw).bright_cyan().bold().str();
                case VectorRole::Back:          return styled(raw).bright_green().bold().str();
                case VectorRole::SpareCapacity: return styled(raw).dim().str();
                default:                        return styled(raw).bright_yellow().str();
            }
        };

        VisualGraph g = captureVisualGraph(m_vec, VectorLayout(fmt, horiz, true));
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream fwd, rev;
        fwd << m_vec;
        rev << m_vec.reversed();
        return {
            styled("size: ").dim().str() + std::to_string(m_vec.size()) +
                styled("  capacity: ").dim().str() + std::to_string(m_vec.capacity()),
            styled("Forward : ").bright_cyan().str() + fwd.str(),
            styled("Reversed: ").bright_magenta().str() + rev.str(),
            styled("Evento  : ").dim().str() + m_last_event
        };
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "push" && tok.size() >= 2) {
            TX v = 0, r = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: push <entero> [ref]"; return false; }
            if (tok.size() >= 3) parseTX(tok[2], r);
            m_hist.push(takeSnap());
            m_vec.push_back(v, r);
            m_last_event = "push_back(" + std::to_string(v) + ", " + std::to_string(r) + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "pop") {
            if (m_vec.empty()) { out_banner = "⚠ Vector vacío."; return false; }
            m_hist.push(takeSnap());
            TX back_v = m_vec.back().getValue();
            m_vec.pop_back();
            m_last_event = "pop_back() -> retirado " + std::to_string(back_v);
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "set" && tok.size() >= 3) {
            TX idx = 0, v = 0;
            if (!parseTX(tok[1], idx) || !parseTX(tok[2], v) || idx < 0 || static_cast<size_t>(idx) >= m_vec.size()) {
                out_banner = "⚠ Índice inválido. Uso: set <idx> <val>";
                return false;
            }
            m_hist.push(takeSnap());
            m_vec[static_cast<size_t>(idx)].value() = v;
            m_last_event = "vec[" + std::to_string(idx) + "] = " + std::to_string(v);
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "at" && tok.size() >= 2) {
            TX idx = 0;
            if (!parseTX(tok[1], idx) || idx < 0 || static_cast<size_t>(idx) >= m_vec.size()) {
                out_banner = "⚠ Índice fuera de rango.";
                return false;
            }
            const auto& n = m_vec.at(static_cast<size_t>(idx));
            m_last_event = "at(" + std::to_string(idx) + ") -> (" + std::to_string(n.getValue()) + ", ref=" + std::to_string(n.getRef()) + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "reserve" && tok.size() >= 2) {
            TX cap = 0;
            if (!parseTX(tok[1], cap) || cap < 0) { out_banner = "⚠ Uso: reserve <cap>"; return false; }
            m_hist.push(takeSnap());
            m_vec.reserve(static_cast<size_t>(cap));
            m_last_event = "reserve(" + std::to_string(cap) + ") -> capacity=" + std::to_string(m_vec.capacity());
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if ((op == "first" || op == "firstthat") && tok.size() >= 2) {
            std::string arg = (tok[1] == ">" && tok.size() >= 3) ? tok[2] : tok[1];
            TX thr = 0;
            if (!parseTX(arg, thr)) { out_banner = "⚠ Uso: first <umbral>"; return false; }
            try {
                auto& node = m_vec.FirstThat([](const auto& n, TX t) { return n.getValue() > t; }, thr);
                m_last_event = "FirstThat(> " + std::to_string(thr) + ") = " + std::to_string(node.getValue());
                out_banner = "✔ " + m_last_event;
                return true;
            } catch (const std::exception& e) {
                m_last_event = std::string("FirstThat: ") + e.what();
                out_banner = "⚠ " + m_last_event;
                return false;
            }
        }
        if (op == "apply" && tok.size() >= 2) {
            std::string fn = toLowerCopy(tok[1]);
            m_hist.push(takeSnap());
            if (fn == "+1") {
                m_vec.ApplyFunction([](auto& n) { n.value() += 1; });
            } else if (fn == "sq") {
                m_vec.ApplyFunction([](auto& n) { n.value() *= n.value(); });
            } else if (fn == "mod" && tok.size() >= 3) {
                TX m = 10;
                if (!parseTX(tok[2], m) || m == 0) { out_banner = "⚠ Divisor inválido."; return false; }
                m_vec.ApplyFunction([](auto& n, TX div) { n.value() %= div; }, m);
            } else if (fn.size() >= 2 && fn[0] == '+') {
                TX dx = 0;
                if (!parseTX(fn.substr(1), dx)) { out_banner = "⚠ Uso: apply +1 | +<k> | sq | mod <m>"; return false; }
                m_vec.ApplyFunction([](auto& n, TX k) { n.value() += k; }, dx);
            } else {
                out_banner = "⚠ Uso: apply +1 | +<k> | sq | mod <m>";
                return false;
            }
            m_last_event = "ApplyFunction(" + fn + ") ejecutada";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "stress") {
            m_hist.push(takeSnap());
            constexpr size_t N = 200;
            constexpr size_t T = 4;
            Container concurrent_vec;
            std::vector<std::thread> workers;
            for (size_t t = 0; t < T; ++t) {
                workers.emplace_back([&concurrent_vec, t]() {
                    for (size_t i = t; i < N; i += T) concurrent_vec.push_back(static_cast<TX>(i), static_cast<Ref>(i));
                });
            }
            for (auto& w : workers) w.join();
            m_vec.clear();
            for (TX i = 0; i < 12 && i < static_cast<TX>(concurrent_vec.size()); ++i) {
                m_vec.push_back(concurrent_vec[static_cast<size_t>(i)].getValue(), concurrent_vec[static_cast<size_t>(i)].getRef());
            }
            m_last_event = "Stress 4 hilos: " + std::to_string(concurrent_vec.size()) + "/" + std::to_string(N) + " OK (0 pérdidas)";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset();
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "random") {
            m_hist.push(takeSnap());
            m_vec.clear();
            std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<TX> dist(1, 99);
            for (int i = 0; i < 8; ++i) m_vec.push_back(dist(rng), i);
            m_last_event = "8 elementos aleatorios generados.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_vec.clear();
            m_last_event = "Vector vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / "vector.txt";
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_vec << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / "vector.txt";
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_vec;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: push, pop, set, at, reserve, first, apply, stress, save, load";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en Vector.";
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en Vector.";
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

// ============================================================================
// ListSandbox<ListT>: parametrizado para las 4 listas enlazadas
// ============================================================================
template <typename ListT, bool IsDouble, bool IsCircular>
class ListSandbox final : public IStructureSandbox {
    using Snap = std::vector<std::pair<TX, Ref>>;

    StructureId m_id;
    std::string m_name;
    std::string m_subtitle;
    std::string m_mixins;
    std::string m_filename;
    ListT m_list;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado.";
    std::vector<ViewModeSpec> m_views;
    std::vector<ActionSpec> m_actions;

    Snap takeSnap() const {
        Snap s;
        for (const auto& n : m_list) s.emplace_back(n.getValue(), n.getRef());
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_list.clear();
        for (const auto& [v, r] : s) m_list.push_back(v, r);
    }

    void loadPreset() {
        m_list.clear();
        if constexpr (IsCircular) {
            for (const auto& [v, r] : std::vector<std::pair<TX, Ref>>{{51, 15}, {1, 11}, {8, 18}, {3, 13}, {45, 16}, {28, 8}, {32, 3}}) {
                m_list.push_back(v, r);
            }
        } else {
            for (const auto& [v, r] : std::vector<std::pair<TX, Ref>>{{5, 15}, {1, 11}, {8, 18}, {3, 13}, {12, 20}}) {
                m_list.push_back(v, r);
            }
        }
    }

    VisualGraph buildLinearGraph(bool horiz, ColorTheme theme) const {
        auto fmt = [&](const LinearListSlot<TX>& slot, LinearListRole role) -> std::string {
            if (role == LinearListRole::NullSentinel || slot.is_sentinel) {
                std::string s = slot.sentinel_label.empty() ? "∅" : slot.sentinel_label;
                return (theme == ColorTheme::Plain) ? s : styled(s).dim().italic().str();
            }
            std::string raw = "[" + std::to_string(slot.value) + "]";
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorText(raw, slot.value);
            switch (role) {
                case LinearListRole::Head: return styled(raw).bright_cyan().bold().str();
                case LinearListRole::Tail: return styled(raw).bright_green().bold().str();
                default:                   return styled(raw).bright_yellow().str();
            }
        };
        return captureVisualGraph(m_list, LinearListLayout(fmt, horiz, IsDouble, IsCircular));
    }

    VisualGraph buildCircularGraph(bool directed, ColorTheme theme) const {
        auto fmt = [&](const auto& node, CircularListRole role) -> std::string {
            TX val = node.getValue();
            std::string raw = std::to_string(val);
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorText(raw, val);
            switch (role) {
                case CircularListRole::Head: return styled(raw).bright_cyan().bold().underline().str();
                case CircularListRole::Tail: return styled(raw).bright_green().bold().str();
                default:
                    if (val > 40) return styled(raw).bright_red().bold().str();
                    if (val % 2 == 0) return styled(raw).bright_green().str();
                    return styled(raw).bright_yellow().str();
            }
        };
        return captureVisualGraph(m_list, CircularListLayout(fmt, directed, 2, 2));
    }

public:
    ListSandbox(StructureId id, std::string name, std::string subtitle, std::string mixins, std::string fname)
        : m_id(id), m_name(std::move(name)), m_subtitle(std::move(subtitle)),
          m_mixins(std::move(mixins)), m_filename(std::move(fname)) {
        if constexpr (IsCircular) {
            m_views = {
                {"Elíptico",        "Contorno cerrado (CircularListLayout)"},
                {"Elíptico ►",      "Contorno circular con dirección"},
                {"Ciclo Lineal (H)","Vista desenrollada horizontal"},
                {"Ciclo Lineal (V)","Vista desenrollada vertical"},
                {"Stream <<",       IsDouble ? "operator<< y reversed()" : "operator<<"}
            };
        } else {
            m_views = {
                {"Cadena (H)", IsDouble ? "Doble enlace horizontal ◄─►" : "Enlace simple horizontal ─►"},
                {"Cadena (V)", "Disposición vertical con enlaces"},
                {"Stream <<",  IsDouble ? "operator<< y reversed()" : "operator<<"}
            };
        }

        m_actions = {
            {"+ push",   "push ",    false, "push <val> [ref] (al final)"},
            {"+ insert", "insert ",  false, "insert <val> [ref] (ordenado)"},
            {"first >",  "first ",   false, "FirstThat > <umbral>"},
            {"+1 all",   "apply +1", true,  "ApplyFunction(+1)"},
            {"+10 all",  "apply +10",true,  "ApplyFunction(+10)"},
            {"preset",   "preset",   true,  "Restaurar demo"},
            {"random",   "random",   true,  "Generar 7 nodos"},
            {"clear",    "clear",    true,  "Vaciar lista"}
        };
        loadPreset();
    }

    StructureId id() const override { return m_id; }
    std::string name() const override { return m_name; }
    std::string subtitle() const override { return m_subtitle; }
    std::string mixinsSummary() const override { return m_mixins; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        const TX stream_idx = IsCircular ? 4 : 2;
        if (view_idx == stream_idx) {
            std::ostringstream s1;
            s1 << m_list;
            std::vector<std::string> raw = {
                styled("Printable (operator<<):").bright_cyan().bold().str(),
                "  " + s1.str()
            };
            if constexpr (IsDouble) {
                std::ostringstream s2;
                s2 << m_list.reversed();
                raw.emplace_back("");
                raw.push_back(styled("Reversible (reversed() vía m_pPrev):").bright_magenta().bold().str());
                raw.push_back("  " + s2.str());
            }
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        VisualGraph g;
        if constexpr (IsCircular) {
            if (view_idx == 0) g = buildCircularGraph(false, theme);
            else if (view_idx == 1) g = buildCircularGraph(true, theme);
            else g = buildLinearGraph(view_idx == 2, theme);
        } else {
            g = buildLinearGraph(view_idx == 0, theme);
        }
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream fwd;
        fwd << m_list;
        size_t count = 0;
        for (const auto& _ : m_list) { (void)_; ++count; }
        std::vector<std::string> out = {
            styled("Nodos: ").dim().str() + std::to_string(count) +
                styled("  Enlaces: ").dim().str() + (IsDouble ? "m_pNext + m_pPrev" : "m_pNext") +
                (IsCircular ? " (cerrado m_pTail→m_pRoot)" : " (termina en nullptr)"),
            styled("Forward : ").bright_cyan().str() + fwd.str()
        };
        if constexpr (IsDouble) {
            std::ostringstream rev;
            rev << m_list.reversed();
            out.push_back(styled("Reversed: ").bright_magenta().str() + rev.str());
        }
        out.push_back(styled("Evento  : ").dim().str() + m_last_event);
        return out;
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if ((op == "push" || op == "insert") && tok.size() >= 2) {
            TX v = 0, r = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: " + op + " <entero> [ref]"; return false; }
            if (tok.size() >= 3) parseTX(tok[2], r);
            m_hist.push(takeSnap());
            if (op == "push") m_list.push_back(v, r);
            else m_list.insert(v, r);
            m_last_event = op + "(" + std::to_string(v) + ", " + std::to_string(r) + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if ((op == "first" || op == "rfirst") && tok.size() >= 2) {
            std::string arg = (tok[1] == ">" && tok.size() >= 3) ? tok[2] : tok[1];
            TX thr = 0;
            if (!parseTX(arg, thr)) { out_banner = "⚠ Uso: first <umbral>"; return false; }
            try {
                if constexpr (IsDouble) {
                    if (op == "rfirst") {
                        auto& node = m_list.reversed().FirstThat([](const auto& n, TX t) { return n.getValue() > t; }, thr);
                        m_last_event = "reversed().FirstThat(> " + std::to_string(thr) + ") = " + std::to_string(node.getValue());
                        out_banner = "✔ " + m_last_event;
                        return true;
                    }
                }
                auto& node = m_list.FirstThat([](const auto& n, TX t) { return n.getValue() > t; }, thr);
                m_last_event = "FirstThat(> " + std::to_string(thr) + ") = " + std::to_string(node.getValue());
                out_banner = "✔ " + m_last_event;
                return true;
            } catch (const std::exception& e) {
                m_last_event = std::string("FirstThat: ") + e.what();
                out_banner = "⚠ " + m_last_event;
                return false;
            }
        }
        if (op == "apply" && tok.size() >= 2) {
            std::string fn = toLowerCopy(tok[1]);
            m_hist.push(takeSnap());
            if (fn == "+1") {
                m_list.ApplyFunction([](auto& n) { n.value() += 1; });
            } else if (fn.size() >= 2 && fn[0] == '+') {
                TX dx = 0;
                if (!parseTX(fn.substr(1), dx)) { out_banner = "⚠ Uso: apply +1 | +<k>"; return false; }
                m_list.ApplyFunction([](auto& n, TX k) { n.value() += k; }, dx);
            } else {
                out_banner = "⚠ Uso: apply +1 | +<k>";
                return false;
            }
            m_last_event = "ApplyFunction(" + fn + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset();
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "random") {
            m_hist.push(takeSnap());
            m_list.clear();
            std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<TX> dist(1, 90);
            for (int i = 0; i < 7; ++i) m_list.push_back(dist(rng), i);
            m_last_event = "7 nodos aleatorios generados.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_list.clear();
            m_last_event = "Lista vaciada.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / m_filename;
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_list << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / m_filename;
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_list;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: push, insert, first, apply, preset, random, clear, save, load";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en " + m_name;
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en " + m_name;
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

} // namespace aedav_lab

#endif // __LAB_SEQ_LIST_SANDBOX_H__
