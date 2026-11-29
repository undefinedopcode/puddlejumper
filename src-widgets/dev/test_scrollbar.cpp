/*
 * test-scrollbar — a local terminal's scroll bar shows only when there's
 * history to scroll to: not on a fresh screen, not on the alternate screen
 * (a full-screen program's), and not when placed nowhere. Showing it never
 * changes the number of columns. Prints each failure; exits 1 if any.
 *
 * Run: ./build/test-scrollbar (offscreen)
 */

#include "qtermwidget.h"
#include "TerminalDisplay.h"

#include <QApplication>
#include <QScrollBar>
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

void settle(int ms = 150)
{
    // The emulator hands output to the display on a timer.
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

QByteArray lines(int n)
{
    QByteArray b;
    for (int i = 0; i < n; ++i)
        b += "line " + QByteArray::number(i) + "\r\n";
    return b;
}

}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? "offscreen" : qgetenv("QT_QPA_PLATFORM"));
    QApplication app(argc, argv);

    QTermWidget w;
    w.resize(500, 300);
    w.setScrollBarPosition(QTermWidget::ScrollBarRight);
    w.startTerminalTeletype();
    w.show();
    settle();
    w.clear(); // whatever the shell said first, history included
    settle();
    auto *d = w.findChild<Konsole::TerminalDisplay *>();
    auto *bar = d->findChild<QScrollBar *>();
    const auto shown = [&] { return bar->isVisibleTo(d); };
    const int columns = d->columns();
    CHECK(d->hasScrollBar());

    // A fresh screen: nothing to scroll to.
    CHECK(!shown());
    w.feedData(lines(3));
    settle();
    CHECK(!shown());

    // Lines have left the screen: it shows, and the grid keeps its width.
    w.feedData(lines(100));
    settle();
    CHECK(shown());
    CHECK(d->columns() == columns);

    // A full-screen program on the alternate screen: none, then back.
    w.feedData("\033[?1049h\033[H\033[2J");
    settle();
    CHECK(!shown());
    CHECK(d->columns() == columns);
    w.feedData(lines(100)); // the alternate screen keeps no history
    settle();
    CHECK(!shown());
    w.feedData("\033[?1049l");
    settle();
    CHECK(shown());

    // Placed nowhere: never, and its width is given to the grid.
    w.setScrollBarPosition(QTermWidget::NoScrollBar);
    settle();
    CHECK(!d->hasScrollBar());
    CHECK(!shown());
    CHECK(d->columns() >= columns);
    w.setScrollBarPosition(QTermWidget::ScrollBarLeft);
    settle();
    CHECK(shown());
    CHECK(d->columns() == columns);

    // A fresh terminal placed on the left: hidden until there's history.
    QTermWidget v;
    v.resize(500, 300);
    v.setScrollBarPosition(QTermWidget::ScrollBarLeft);
    v.startTerminalTeletype();
    v.show();
    settle();
    v.clear();
    settle();
    auto *vd = v.findChild<Konsole::TerminalDisplay *>();
    CHECK(!vd->findChild<QScrollBar *>()->isVisibleTo(vd));

    if (failures == 0)
        QTextStream(stdout) << "test-scrollbar: all passed\n";
    return failures ? 1 : 0;
}
