/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QObject>
#include <QString>
#include <QSettings>

/*
 * Application settings, backed by QSettings.
 *
 * Deliberately a plain C++ class rather than the QML-facing wrapper in src/:
 * widgets do not need Q_INVOKABLE marshalling, so this reads and writes typed
 * values directly.
 *
 * Key layout is kept identical to the QML build so an existing config keeps
 * working after the port.
 */
class Settings : public QObject
{
    Q_OBJECT

public:
    struct Appearance {
        QString colorScheme = QStringLiteral("Solarized");
        QString fontFamily;                 // resolved at startup if empty
        double  fontSize = 13.0;            // 0.5pt steps
        bool    blinkingCursor = true;
        bool    boldIntense = true;
        bool    italic = true;
        bool    antialias = true;
        /*
         * Draw box-drawing and block characters as vectors rather than taking
         * them from the font. Defaults to true because that is the library
         * default too; exposed as a setting because a font with good
         * box-drawing glyphs may be preferable.
         */
        bool    drawLineChars = true;
        int     lineSpacing = 0;                // extra pixels between rows
        QString tabLayout = QStringLiteral("thumbnails"); // |standard
        /* The sidebar's cards turned sideways: a small thumbnail with the
         * title and details beside it (docs/compact-sidebar.md). */
        bool    sidebarCompact = true;
        /* The sidebar's cards under a header per group: "" (none),
         * "session", "host" or "kind". */
        QString sidebarGroupBy = QStringLiteral("host");

        /*
         * Terminal background opacity, 0.3..1.0. Revives the QML build's
         * appearance/opacity key, which the widgets API can serve after all
         * (setTerminalOpacity). Clamped so the text can never vanish entirely.
         */
        double  opacity = 1.0;

        /*
         * The least contrast (WCAG's ratio) a scheme's text and colours get
         * against its background: 1 is the scheme as it is (off), else 3 or
         * 4.5. A colour below it is made lighter or darker, keeping its hue.
         */
        double  minimumContrast = 3.0;

        /*
         * Cursor glyph: 0 = block, 1 = underline, 2 = I-beam. Stored as an int
         * rather than the Konsole enum so Settings stays free of terminal
         * headers; TerminalWidget maps it onto KeyboardCursorShape.
         */
        int     cursorShape = 0;

        /*
         * Empty space painted around the terminal grid, in pixels. Konsole's
         * "margin"; handy to let the terminal breathe inside its window.
         */
        int     terminalMargin = 4;

        /*
         * Enable bidirectional text rendering (Konsole's "bidi"). Needed for
         * correctly mixed RTL/LTR text; harmless to pure-LTR sessions.
         */
        bool    bidi = true;

        /* Tiled panes drawn as cards, a rounded panel with a small title
         * strip, as floating panes are (TerminalWidget). */
        bool    paneCards = true;

        /* The focused pane's frame (tiled or floating) a brighter edge like
         * the others', not the accent colour. */
        bool    quietFocus = true;

        /* While a program on the alternate screen (an editor, say) paints
         * the window's edge in a background of its own, the margin around
         * the grid, and a card's panel, take that colour. */
        bool    paddingFollowsApp = true;

        /* The gap between split panes, in pixels, and round the outside of
         * the panes while they're framed (split, or a tmux or Rex tab). */
        int     paneGap = 8;
    };

    struct Scrolling {
        int scrollback = 5000;

        /*
         * Scrollbar position: none | left | right (QTermWidget::ScrollBar-
         * Position). Right matches the long-standing default for this codebase;
         * left is convenient in the thumbnail layout. Stored as a string so the
         * config file stays human-readable.
         */
        QString scrollbarPosition = QStringLiteral("right");

        /*
         * Warn once when flow control (XON/XOFF) stops the display updating;
         * otherwise a Ctrl-S "freeze" looks like a hung terminal.
         */
        bool    flowControlWarning = true;

        /*
         * Watch a terminal for output arriving (activity) or stopping
         * (silence) and surface it on the tab. Off by default -- the kind of
         * noise that helps for long builds hurts in an interactive shell.
         */
        bool    monitorActivity = false;

        /*
         * Report when a terminal produces no output for silenceTimeout
         * seconds. Handy as a "build finished" cue.
         */
        bool    monitorSilence = false;
        int     silenceTimeout = 10;    // seconds

        /*
         * Before closing the window or quitting, ask for confirmation if any
         * terminal is running a foreground program -- an editor, a build, an
         * ssh session -- since quitting kills it. Off only for users who find
         * the prompt intrusive; a prompt is the safe default.
         */
        bool    confirmCloseWithRunningProcesses = true;

        /*
         * A desktop notification when a program in a tab not being looked
         * at says (OSC 7501) it needs you, has finished or has failed.
         */
        bool    notifyProgramStatus = true;

        /*
         * A tab whose program is waiting on the user (blocked): tinted in the
         * status colour, and moved to the front of the tabs until it's
         * answered, then back where it was.
         */
        bool    tintBlockedTabs = true;
        bool    floatBlockedTabs = true;

        /*
         * Reopen the workspaces and tabs that were open at quit: their
         * layouts, directories and names, and tmux sessions on this machine
         * that are still running.
         */
        bool    restoreSession = true;
        /*
         * With it, start again the programs in local tabs that said how
         * (OSC 7577: Claude Code through its hook) and that a trust rule
         * trusts (resumerules.h). Never as root.
         */
        bool    resumePrograms = true;

        /*
         * Paste handling (QTermWidget's own options). A paste of several
         * lines asks first (the library doesn't); trailing newlines are kept. These are input behaviour rather
         * than scrolling, but live here because they are applied with the rest
         * of this struct by TerminalWidget::applyScrolling(); their keys are
         * under input/.
         */
        bool    confirmMultilinePaste = true;
        bool    trimPastedTrailingNewlines = false;
    };

    explicit Settings(QObject *parent = nullptr);

    const Appearance &appearance() const { return m_appearance; }
    const Scrolling  &scrolling() const { return m_scrolling; }

    void setColorScheme(const QString &v);
    void setFontFamily(const QString &v);
    void setFontSize(double v);
    void setBlinkingCursor(bool v);
    void setBoldIntense(bool v);
    void setItalic(bool v);
    void setAntialias(bool v);
    void setDrawLineChars(bool v);
    void setLineSpacing(int v);
    void setTabLayout(const QString &v);
    void setSidebarCompact(bool v);
    void setSidebarGroupBy(const QString &v);
    void setOpacity(double v);
    void setMinimumContrast(double v);
    void setCursorShape(int v);
    void setTerminalMargin(int v);
    void setBidi(bool v);
    void setPaneCards(bool v);
    void setQuietFocus(bool v);
    void setPaddingFollowsApp(bool v);
    void setPaneGap(int v);
    void setScrollback(int v);
    void setScrollbarPosition(const QString &v);
    void setFlowControlWarning(bool v);
    void setConfirmCloseWithRunningProcesses(bool v);
    void setRestoreSession(bool v);
    void setResumePrograms(bool v);
    void setMonitorActivity(bool v);
    void setNotifyProgramStatus(bool v);
    void setTintBlockedTabs(bool v);
    void setFloatBlockedTabs(bool v);
    void setMonitorSilence(bool v);
    void setSilenceTimeout(int v);
    void setConfirmMultilinePaste(bool v);
    void setTrimPastedTrailingNewlines(bool v);

    /*
     * Point the running session at a throwaway copy of a scheme, while keeping
     * `realScheme` as the persisted choice.
     *
     * qtermwidget caches schemes by basename and cannot reload the same name,
     * so an in-place edit has to be applied through a freshly-named copy. That
     * copy is valid only for this process, so the config keeps the real name
     * and finaliseLiveSchemes() puts it back before the next write.
     */
    void setLiveScheme(const QString &realScheme, const QString &livePath);

    /* Is this path the live stand-in currently in force? */
    bool isLiveScheme(const QString &path) const
    {
        return !m_liveSchemePath.isEmpty() && path == m_liveSchemePath;
    }

    /* The real scheme name the live stand-in is standing in for. */
    QString liveSchemeRealName() const { return m_liveSchemeRealName; }

    /*
     * Swap the in-memory colour scheme back to the real name and drop the live
     * mapping. A no-op when nothing was overridden.
     */
    void finaliseLiveSchemes();

    /* Delete live copies belonging to this session, leaving the real schemes. */
    static void removeLiveSchemeFiles();

    void saveWindowGeometry(const QByteArray &geometry, const QByteArray &state);
    QByteArray windowGeometry() const;
    QByteArray windowState() const;
    /*
     * A Lua file of this client's own scripts for Rex servers, sent with
     * client.set_script whenever a Rex session attaches (and again when this
     * changes): key handlers, rex.bind('ctrl+n', function(ctx, key) … end).
     * Empty: none. Setting the same path again sends the file again.
     */
    QString rexScriptsFile() const { return m_rexScriptsFile; }
    void setRexScriptsFile(const QString &path);
    /* The thumbnail sidebar's width in pixels; 0 when never set. */
    int sidebarWidth() const;
    void setSidebarWidth(int pixels);

signals:
    void appearanceChanged();
    void scrollingChanged();
    /*
     * Emitted when any monitor* setting changes. Kept separate from
     * scrollingChanged because it drives setMonitor*() calls, not history
     * sizing.
     */
    void monitoringChanged();
    void rexChanged();

private:
    void load();

    QSettings m_settings;
    Appearance m_appearance;
    Scrolling m_scrolling;
    QString m_rexScriptsFile;

    /*
     * Live scheme override for this process, set by setLiveScheme(): the
     * throwaway file the terminals are actually using, and the real scheme it
     * stands in for. Empty livePath means "no override".
     */
    QString m_liveSchemePath;
    QString m_liveSchemeRealName;
};
