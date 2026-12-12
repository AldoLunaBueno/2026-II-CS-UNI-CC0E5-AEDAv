/**
 * @file tui.h
 * @ingroup lab
 * @brief Orquestador `LabTUI` del Laboratorio Interactivo AEDAv con raw termios, ratón SGR, SIGWINCH y soporte VTK.
 */

#ifndef __LAB_TUI_H__
#define __LAB_TUI_H__

#include "helpers/state.h"
#include "helpers/renderer.h"
#include "helpers/input.h"
#include "../utilities/gotoxy.h"
#include <cerrno>
#include <csignal>
#include <iostream>
#include <mutex>
#include <poll.h>
#include <termios.h>
#include <unistd.h>

namespace aedav_lab_sig {
inline volatile sig_atomic_t resized_flag = 0;
inline void on_sigwinch(int) { resized_flag = 1; }
} // namespace aedav_lab_sig

namespace aedav_lab {

inline constexpr const char* LAB_MOUSE_SGR_ON  = "\033[?1003l\033[?1000h\033[?1002h\033[?1006h";
inline constexpr const char* LAB_MOUSE_SGR_OFF = "\033[?1006l\033[?1003l\033[?1002l\033[?1000l";

class LabTUI {
    LabState m_st;

    static void enterAltScreen(std::ostream& os) {
        os << Ansi::ALT_SCREEN_ON << Ansi::AUTOWRAP_OFF << Ansi::CURSOR_HOME
           << Ansi::CURSOR_SAVE << Ansi::CURSOR_HIDE << LAB_MOUSE_SGR_ON << std::flush;
    }

    static void exitAltScreen(std::ostream& os) {
        os << LAB_MOUSE_SGR_OFF << Ansi::AUTOWRAP_ON
           << Ansi::CURSOR_SHOW << Ansi::ALT_SCREEN_OFF << std::flush;
    }

public:
    explicit LabTUI(std::ostream& os = std::cout) : m_st(os) {}

    LabState& state() { return m_st; }

    void renderAll(bool force_clear = false) {
        aedav_lab::renderAll(m_st, force_clear);
    }

    void runInteractive() {
        if (!isatty(STDIN_FILENO)) return;

        termios orig_term{};
        tcgetattr(STDIN_FILENO, &orig_term);
        termios raw_term = orig_term;
        raw_term.c_iflag &= static_cast<tcflag_t>(~IXON);
        raw_term.c_lflag &= static_cast<tcflag_t>(~(ICANON | ECHO | ISIG | IEXTEN));
        raw_term.c_cc[VMIN] = 1;
        raw_term.c_cc[VTIME] = 0;
        tcsetattr(STDIN_FILENO, TCSANOW, &raw_term);

        struct sigaction sa{}, old_sa{};
        sa.sa_handler = aedav_lab_sig::on_sigwinch;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGWINCH, &sa, &old_sa);
        aedav_lab_sig::resized_flag = 0;

        m_st.interactive_alt_screen = true;
        struct TermGuard {
            std::ostream& os; std::mutex& mtx; termios orig; struct sigaction prev_sa; bool& alt_flag;
            TermGuard(std::ostream& o, std::mutex& m, termios t, struct sigaction sa_prev, bool& flag)
                : os(o), mtx(m), orig(t), prev_sa(sa_prev), alt_flag(flag) {
                std::lock_guard<std::mutex> lk(mtx);
                enterAltScreen(os);
            }
            ~TermGuard() {
                alt_flag = false;
                sigaction(SIGWINCH, &prev_sa, nullptr);
                {
                    std::lock_guard<std::mutex> lk(mtx);
                    exitAltScreen(os);
                }
                tcsetattr(STDIN_FILENO, TCSANOW, &orig);
            }
        } guard{m_st.os, m_st.output_mtx, orig_term, old_sa, m_st.interactive_alt_screen};

        m_st.updateLayout();
        renderAll(true);

        bool running = true;
        while (running && !m_st.should_exit) {
            if (m_st.pending_vtk_launch) {
                m_st.pending_vtk_launch = false;
                {
                    std::lock_guard<std::mutex> lk(m_st.output_mtx);
                    exitAltScreen(m_st.os);
                }
                tcsetattr(STDIN_FILENO, TCSANOW, &orig_term);
                m_st.currentSandbox().launchInteractiveVtk();
                tcsetattr(STDIN_FILENO, TCSANOW, &raw_term);
                {
                    std::lock_guard<std::mutex> lk(m_st.output_mtx);
                    enterAltScreen(m_st.os);
                }
                renderAll(true);
                continue;
            }

            char ch = 0;
            if (m_st.has_pending_key) {
                ch = m_st.pending_key;
                m_st.has_pending_key = false;
            } else {
                ssize_t nread = ::read(STDIN_FILENO, &ch, 1);
                if (nread < 0) {
                    if (errno == EINTR && aedav_lab_sig::resized_flag) {
                        aedav_lab_sig::resized_flag = 0;
                        renderAll(true);
                    }
                    if (errno == EINTR) continue;
                    break;
                }
                if (nread == 0) break;
            }

            if (ch == Ansi::ESC) {
                bool need = aedav_lab::handleEscapeSequence(m_st);
                while (m_st.scroll_drag != ScrollDrag::None && !m_st.has_pending_key) {
                    struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
                    if (::poll(&pfd, 1, 0) <= 0 || !(pfd.revents & POLLIN)) break;
                    char nch = 0;
                    if (::read(STDIN_FILENO, &nch, 1) <= 0) break;
                    if (nch == Ansi::ESC) need |= aedav_lab::handleEscapeSequence(m_st);
                    else {
                        m_st.has_pending_key = true;
                        m_st.pending_key = nch;
                        break;
                    }
                }
                if (need && !m_st.should_exit) renderAll();
                continue;
            }

            running = aedav_lab::handleRegularKey(m_st, ch);
            if (running && !m_st.should_exit) renderAll();
        }
    }
};

} // namespace aedav_lab

#endif // __LAB_TUI_H__
