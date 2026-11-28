/*
 * test-appbackground — the margin around the grid follows a full-screen
 * program's background (TerminalDisplay::setPaddingFollowsApp): on the
 * alternate screen, the background its last full-screen clear filled with;
 * after a clear in the default background, the one most cells had within
 * half a second (a program painting its own, cell by cell); with no clear
 * seen, the one most cells have; never on the shell's screen. Prints each
 * failure; exits 1 if any.
 *
 * Run: ./build/test-appbackground (offscreen)
 *      ./build/test-appbackground FILE: feeds a recording (`script`'s, say)
 *      and prints the colour the margin takes.
 */

#include "qtermwidget.h"
#include "TerminalDisplay.h"

#include <QApplication>
#include <QFile>
#include <QTextStream>
#include <QTimer>

namespace {

int failures = 0;

void check(bool ok, const char *what, int line)
{
    if (!ok) {
        QTextStream(stderr) << "FAIL line " << line << ": " << what << "\n";
        ++failures;
    }
}
#define CHECK(x) check(static_cast<bool>(x), #x, __LINE__)

const QColor kBlue(0x12, 0x34, 0x56);

void settle(int ms = 150)
{
    // The emulator hands output to the display on a timer.
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

struct Term
{
    explicit Term(QSize size = QSize(400, 300))
    {
        w.setMargin(12);
        w.resize(size);
        w.setScrollBarPosition(QTermWidget::NoScrollBar);
        w.startTerminalTeletype();
        w.show();
        d = w.findChild<Konsole::TerminalDisplay *>();
        d->setPaddingFollowsApp(true);
        settle();
    }
    void feed(const QByteArray &b)
    {
        w.feedData(b);
        settle();
    }
    // A pixel in the margin, left of the grid half way down.
    QColor margin()
    {
        return d->grab().toImage().pixelColor(4, d->height() / 2);
    }
    QTermWidget w;
    Konsole::TerminalDisplay *d = nullptr;
};

// An editor: its background over the whole screen (erase takes the current
// background), a statusline of another colour on the last row.
const QColor kGreen(0, 160, 0);

// A diff's insert lines, full width, over `rows` rows from the top.
QByteArray diff(int rows)
{
    QByteArray b = "\033[H\033[48;2;0;160;0m";
    for (int i = 0; i < rows; ++i)
        b += "+ added\033[K\r\n";
    return b + "\033[0m";
}

const QByteArray kEditor = "\033[?1049h\033[48;2;18;52;86m\033[2J\033[H"
                           "text\033[999;1H\033[48;2;200;0;0mstatus\033[K\033[48;2;18;52;86m";

}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? "offscreen" : qgetenv("QT_QPA_PLATFORM"));
    QApplication app(argc, argv);

    if (argc > 1) {
        QFile f(QString::fromLocal8Bit(argv[1]));
        if (!f.open(QIODevice::ReadOnly))
            return 2;
        Term t(QSize(800, 450));
        t.feed(f.readAll());
        const QColor c = t.d->appBackground();
        QTextStream(stdout) << (c.isValid() ? c.name() : QStringLiteral("none (the scheme's)")) << "\n";
        return 0;
    }

    {
        Term t;
        const QColor scheme = t.d->palette().window().color();
        CHECK(!t.d->appBackground().isValid());
        t.feed(kEditor);
        CHECK(t.d->appBackground() == kBlue);   // the statusline is the minority
        CHECK(t.margin() == kBlue);
        // Back to the shell: the scheme's background again.
        t.feed("\033[0m\033[?1049l");
        CHECK(!t.d->appBackground().isValid());
        CHECK(t.margin() == scheme);
        // The same colours on the shell's screen don't count.
        t.feed("\033[48;2;18;52;86m\033[2J");
        CHECK(!t.d->appBackground().isValid());
        t.feed("\033[0m\033[2J");
    }
    {
        // Mostly the scheme's background with an editor's theme in the
        // middle only: nothing to follow.
        Term t;
        t.feed("\033[?1049h\033[2J\033[5;5H\033[48;2;18;52;86mmiddle\033[0m");
        CHECK(!t.d->appBackground().isValid());
    }
    {
        // Short and wide, a tab bar on top and a statusline below: they're
        // most of the edge, but not of the window.
        Term t(QSize(900, 150));   // 6 lines
        t.feed(kEditor + "\033[H\033[48;2;200;0;0mtabs\033[K\033[48;2;18;52;86m");
        CHECK(t.d->appBackground() == kBlue);
    }
    {
        // Claude Code: the alternate screen, cleared in the default
        // background; a diff's insert lines later, over nearly all of it
        // and staying while it asks, don't colour the margin.
        Term t;   // 300 px: 17 or so lines
        t.feed("\033[?1049h\033[H");
        settle(600);
        t.feed(diff(200));
        CHECK(!t.d->appBackground().isValid());
        // An explicit clear in the default background, the same.
        t.feed("\033[0m\033[2J");
        settle(600);
        t.feed(diff(200));
        CHECK(!t.d->appBackground().isValid());
        CHECK(t.margin() == t.d->palette().window().color());
    }
    {
        // An editor's clear in its own background lasts while a diff of
        // green passes over most of the screen.
        Term t;
        t.feed(kEditor + diff(200) + "\033[48;2;18;52;86m");
        CHECK(t.d->appBackground() == kBlue);
        // Clearing from the top left (CSI H CSI J) is a clear too.
        t.feed("\033[48;2;0;160;0m\033[H\033[J");
        CHECK(t.d->appBackground() == kGreen);
        // From further down, it isn't.
        t.feed("\033[48;2;18;52;86m\033[3;1H\033[J");
        CHECK(t.d->appBackground() == kGreen);
    }
    {
        // No clear seen (?47h switches without one): most cells decide.
        Term t;
        t.feed("\033[?47h" + diff(200));
        CHECK(t.d->appBackground() == kGreen);
    }
    {
        // Leaving the alternate screen forgets its clear: back on it with no
        // clear, most cells decide again.
        Term t;
        t.feed(kEditor);
        CHECK(t.d->appBackground() == kBlue);
        t.feed("\033[0m\033[?1049l\033[?47h" + diff(200));
        CHECK(t.d->appBackground() == kGreen);
    }
    {
        // micro (tcell): clears in the default background, then paints its
        // own over every cell, in the same output.
        QByteArray micro = "\033[?1049h\033[H\033[2J\033[1;1H\033[38;2;248;248;242;48;2;18;52;86m";
        for (int i = 0; i < 200; ++i)
            micro += "\033[" + QByteArray::number(i + 1) + ";1H" + QByteArray(200, ' ');
        micro += "\033[0m";
        Term t;
        t.feed(micro);
        CHECK(t.d->appBackground() == kBlue);
        // A diff over it later doesn't change it.
        settle(600);
        t.feed(diff(200));
        CHECK(t.d->appBackground() == kBlue);
        // Its next clear and paint do.
        t.feed(QByteArray(micro).replace("18;52;86", "0;160;0"));
        CHECK(t.d->appBackground() == kGreen);
    }
    {
        // A redraw from a snapshot or capture (a Rex or tmux pane opened on
        // an editor already running): it clears in the default background
        // first, which isn't the editor's; its cells decide.
        QByteArray painted = "\033[?1049h\033[H\033[2J\033[48;2;18;52;86m";
        for (int i = 0; i < 200; ++i)
            painted += "text\033[K\r\n";
        painted += "\033[0m";
        Term t;
        t.w.feedRedraw(painted);
        settle();
        CHECK(t.d->appBackground() == kBlue);
        // With no clear of the program's seen, what most cells have now:
        // the editor's own redraw in green is followed.
        settle(600);
        t.feed(diff(200));
        CHECK(t.d->appBackground() == kGreen);
        // Fed as the program's own output, its clear counts: what it painted
        // then stays, whatever passes over later.
        Term u;
        u.feed(painted);
        CHECK(u.d->appBackground() == kBlue);
        settle(600);
        u.feed(diff(200));
        CHECK(u.d->appBackground() == kBlue);
    }
    {
        // Off: never.
        Term t;
        t.d->setPaddingFollowsApp(false);
        t.feed(kEditor);
        CHECK(!t.d->appBackground().isValid());
        // And on again, at once.
        t.d->setPaddingFollowsApp(true);
        CHECK(t.d->appBackground() == kBlue);
    }

    if (failures == 0)
        QTextStream(stdout) << "test-appbackground: all passed\n";
    return failures ? 1 : 0;
}
