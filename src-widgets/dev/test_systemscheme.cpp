/*
 * test-systemscheme — the System colour scheme (ColorSchemeFile::
 * systemScheme()): made from a palette's base, text and accent, every
 * colour readable on its background, light and dark desktops alike, and a
 * new file when the desktop's colours change. Also minimum contrast
 * (withMinimumContrast(), minimumContrastFile()) on every bundled scheme,
 * and the bundled light schemes readable as they are. And importing
 * (ColorSchemeImport): Ghostty themes, Konsole schemes, bad files, saving.
 * Prints each failure; exits 1 if there was any.
 *
 * Run: ./build/test-systemscheme
 */

#include "colorscheme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTextStream>

namespace {

int failures = 0;

void check(bool ok, const QString &what)
{
    if (!ok) {
        QTextStream(stderr) << "FAIL " << what << "\n";
        ++failures;
    }
}

QPalette palette(const char *base, const char *text, const char *accent)
{
    QPalette p;
    p.setColor(QPalette::Base, QColor(base));
    p.setColor(QPalette::Text, QColor(text));
    p.setColor(QPalette::Accent, QColor(accent));
    p.setColor(QPalette::Highlight, QColor(accent));
    return p;
}

using S = ColorSchemeFile;

void readable(const char *name, const QPalette &p)
{
    const S s = S::systemScheme(p);
    const QColor bg = s.colors[S::Background];
    const auto ratio = [&](int role) { return S::contrast(s.colors[role], bg); };
    const auto at = [&](int role, double want) {
        check(ratio(role) >= want - 0.01, QStringLiteral("%1: %2 %3 on %4 is %5:1, want %6")
                                              .arg(QLatin1String(name), S::roleLabel(role), s.colors[role].name(),
                                                   bg.name()).arg(ratio(role), 0, 'f', 2).arg(want));
    };
    check(bg == p.color(QPalette::Base), QStringLiteral("%1: the background is the palette's base").arg(QLatin1String(name)));
    at(S::Foreground, 7.0);
    for (int r = S::Color1; r <= S::Color6; ++r)
        at(r, 4.5);
    for (int r = S::Color1Intense; r <= S::Color6Intense; ++r)
        at(r, 3.0);
    const bool dark = QColor(p.color(QPalette::Base)).lightnessF() < QColor(p.color(QPalette::Text)).lightnessF();
    at(dark ? S::Color0Intense : S::Color7, 3.0);   // the grey
    at(dark ? S::Color7 : S::Color0, 7.0);          // the text-like one
    at(dark ? S::Color0 : S::Color7Intense, 1.4);   // a shade off the background
    // The six colours told apart: no two alike.
    for (int a = S::Color1; a <= S::Color6; ++a)
        for (int b = a + 1; b <= S::Color6; ++b) {
            const QColor x = s.colors[a], y = s.colors[b];
            const int d = qAbs(x.red() - y.red()) + qAbs(x.green() - y.green()) + qAbs(x.blue() - y.blue());
            check(d > 60, QStringLiteral("%1: %2 %3 and %4 %5 look alike").arg(QLatin1String(name), S::roleLabel(a),
                                                                               x.name(), S::roleLabel(b), y.name()));
        }
}

}

// The roles minimum contrast looks after, on this background.
QVector<int> liftedRoles(const S &s)
{
    const bool dark = s.colors[S::Background].lightnessF() < s.colors[S::Foreground].lightnessF();
    QVector<int> roles = {S::Foreground, S::ForegroundIntense, S::Color0Intense};
    for (int i = 1; i <= 6; ++i)
        roles << S::Color0 + i << S::Color0Intense + i;
    roles << (dark ? S::Color7 : S::Color0);
    if (dark)
        roles << S::Color7Intense;
    return roles;
}

void minimumContrast()
{
    const QString dir = S::systemSchemeDir();
    const QStringList files = QDir(dir).entryList({QStringLiteral("*.colorscheme")}, QDir::Files);
    check(files.size() >= 34, QStringLiteral("%1 bundled schemes").arg(files.size()));
    for (const QString &file : files) {
        S s = S::defaultScheme();
        check(s.load(dir + QLatin1Char('/') + file), QStringLiteral("%1 loads").arg(file));
        const QColor bg = s.colors[S::Background];
        check(s.withMinimumContrast(1.0).colors == s.colors, QStringLiteral("%1: off changes nothing").arg(file));
        for (double ratio : {3.0, 4.5}) {
            const S lifted = s.withMinimumContrast(ratio);
            for (int role = 0; role < S::RoleCount; ++role) {
                const QColor was = s.colors[role], now = lifted.colors[role];
                const QString what = QStringLiteral("%1 at %2: %3 %4 -> %5").arg(file).arg(ratio)
                                         .arg(S::roleLabel(role), was.name(), now.name());
                if (!liftedRoles(s).contains(role) || S::contrast(was, bg) >= ratio) {
                    check(now == was, what + QStringLiteral(" changed"));
                    continue;
                }
                check(S::contrast(now, bg) >= ratio - 0.01, what + QStringLiteral(" is %1:1").arg(S::contrast(now, bg)));
                // The hue kept, for a colour that has one.
                if (was.hslSaturationF() > 0.3 && now.hslSaturationF() > 0.3) {
                    const double d = std::fabs(was.hslHueF() - now.hslHueF()) * 360;
                    check(std::min(d, 360 - d) < 25, what + QStringLiteral(" changed hue"));
                }
            }
        }
    }

    // The light schemes read as they are: colours 4.5:1, bright ones 3:1.
    for (const char *name : {"BlackOnWhite", "BlackOnLightYellow", "BlackOnRandomLight"}) {
        S s = S::defaultScheme();
        s.load(S::findSchemeFile(QLatin1String(name)));
        for (int i = 1; i <= 6; ++i) {
            check(S::contrast(s.colors[S::Color0 + i], s.colors[S::Background]) >= 4.5,
                  QStringLiteral("%1: %2").arg(QLatin1String(name), S::roleLabel(S::Color0 + i)));
            check(S::contrast(s.colors[S::Color0Intense + i], s.colors[S::Background]) >= 3.0,
                  QStringLiteral("%1: %2").arg(QLatin1String(name), S::roleLabel(S::Color0Intense + i)));
        }
    }
    for (const char *name : {"CatppuccinMocha", "CatppuccinMacchiato", "CatppuccinFrappe", "CatppuccinLatte",
                             "GruvboxDark", "GruvboxLight", "TokyoNight", "TokyoNightDay", "Dracula", "OneDark",
                             "OneLight", "RosePine", "RosePineDawn", "Kanagawa", "EverforestDark",
                             "EverforestLight", "GitHubDark", "GitHubLight", "SelenizedDark", "SelenizedLight"})
        check(S::allSchemeNames().contains(QLatin1String(name)), QStringLiteral("%1 offered").arg(QLatin1String(name)));

    // The file: the original's other lines kept (Nord's Bold=true), the
    // lifted colours in it, the same one each time; the scheme itself when
    // nothing falls short or it's off.
    const QString nord = S::findSchemeFile(QStringLiteral("Nord"));
    const QString file = S::minimumContrastFile(nord, 3.0);
    check(file != nord && file.contains(QLatin1String("_contrast_")), QStringLiteral("Nord at 3:1 is a copy: %1").arg(file));
    check(S::minimumContrastFile(nord, 3.0) == file, QStringLiteral("the same copy again"));
    QFile f(file);
    check(f.open(QIODevice::ReadOnly) && f.readAll().contains("Bold=true"), QStringLiteral("the copy keeps Bold=true"));
    S nordScheme = S::defaultScheme(), loaded = S::defaultScheme();
    nordScheme.load(nord);
    loaded.load(file);
    check(loaded.colors == nordScheme.withMinimumContrast(3.0).colors, QStringLiteral("the copy has the lifted colours"));
    check(S::minimumContrastFile(nord, 1.0) == nord, QStringLiteral("off: the scheme itself"));
    const QString falcon = S::findSchemeFile(QStringLiteral("Dracula"));
    check(S::minimumContrastFile(falcon, 3.0) == falcon, QStringLiteral("Dracula already reads at 3:1: itself"));
    S::removeContrastFiles();
    check(!QFile::exists(file), QStringLiteral("removeContrastFiles removes it"));
}

// seoul256-dark, a Ghostty theme (as Ghostty's themes folder has it).
const char *kSeoul =
    "background = #3a3a3a\nforeground = #d0d0d0\nselection-background = #005f5f\n"
    "selection-foreground = #d0d0d0\ncursor-color = #d0d0d0\ncursor-text = #3a3a3a\n"
    "palette = 0=#4e4e4e\npalette = 1=#d68787\npalette = 2=#5f865f\npalette = 3=#d8af5f\n"
    "palette = 4=#85add4\npalette = 5=#d7afaf\npalette = 6=#87afaf\npalette = 7=#d0d0d0\n"
    "palette = 8=#626262\npalette = 9=#d75f87\npalette = 10=#87af87\npalette = 11=#ffd787\n"
    "palette = 12=#add4fb\npalette = 13=#ffafaf\npalette = 14=#87d7d7\npalette = 15=#e4e4e4\n";

void importing()
{
    using I = ColorSchemeImport;
    // Ghostty: every colour where it belongs; bold in the text colour; what
    // doesn't come across said.
    {
        const I g = I::fromGhostty(QString::fromLatin1(kSeoul), QStringLiteral("seoul256-dark"));
        check(g.format == I::Ghostty && g.error.isEmpty(), QStringLiteral("seoul256: a Ghostty theme: %1").arg(g.error));
        const char *want[] = {"#4e4e4e", "#d68787", "#5f865f", "#d8af5f", "#85add4", "#d7afaf", "#87afaf", "#d0d0d0",
                              "#626262", "#d75f87", "#87af87", "#ffd787", "#add4fb", "#ffafaf", "#87d7d7", "#e4e4e4"};
        for (int i = 0; i < 16; ++i) {
            const int role = i < 8 ? S::Color0 + i : S::Color0Intense + i - 8;
            check(g.scheme.colors[role] == QColor(QLatin1String(want[i])),
                  QStringLiteral("seoul256: palette %1 is %2, want %3").arg(i).arg(g.scheme.colors[role].name(), QLatin1String(want[i])));
        }
        check(g.scheme.colors[S::Background] == QColor(0x3a3a3a) && g.scheme.colors[S::BackgroundIntense] == QColor(0x3a3a3a),
              QStringLiteral("seoul256: background"));
        check(g.scheme.colors[S::Foreground] == QColor(0xd0d0d0) && g.scheme.colors[S::ForegroundIntense] == QColor(0xd0d0d0),
              QStringLiteral("seoul256: text, bold in it too"));
        const QString notes = g.notes.join(QLatin1Char('|'));
        check(notes.contains(QLatin1String("cursor-color")) && notes.contains(QLatin1String("selection-background"))
                  && !notes.contains(QLatin1String("doesn't set")),
              QStringLiteral("seoul256 notes: %1").arg(notes));
        S round;
        round.parse(g.text);
        check(round.colors == g.scheme.colors, QStringLiteral("seoul256: the text to save has its colours"));
    }
    // Ghostty's other spellings, and what's skipped.
    {
        const I g = I::fromGhostty(QStringLiteral("# a comment\n\nbackground = 101010\nforeground = Dark Slate Gray\n"
                                                  "palette = 1 = #f00\npalette = 20=#123456\npalette = 2=nope\n"
                                                  "font-size = 12\nbold-color = #ffffff\n"),
                                   QStringLiteral("odd"));
        check(g.error.isEmpty(), QStringLiteral("odd: imports: %1").arg(g.error));
        check(g.scheme.colors[S::Background] == QColor(0x101010), QStringLiteral("odd: bare hex"));
        check(g.scheme.colors[S::Foreground] == QColor(QStringLiteral("darkslategray")), QStringLiteral("odd: an X11 name with spaces"));
        check(g.scheme.colors[S::Color1] == QColor(0xff0000), QStringLiteral("odd: #rgb, spaces round ="));
        check(g.scheme.colors[S::ForegroundIntense] == QColor(0xffffff), QStringLiteral("odd: bold-color"));
        const QString notes = g.notes.join(QLatin1Char('|'));
        check(notes.contains(QLatin1String("above 15")) && notes.contains(QLatin1String("nope"))
                  && notes.contains(QLatin1String("other setting")) && notes.contains(QLatin1String("doesn't set")),
              QStringLiteral("odd notes: %1").arg(notes));
    }
    // Not a theme: an error, nothing to save.
    for (const char *junk : {"", "hello world\n", "font-family = Hack\n", "background = notacolour\n"}) {
        const I g = I::fromGhostty(QLatin1String(junk), QStringLiteral("junk"));
        check(g.format == I::None && !g.error.isEmpty(), QStringLiteral("junk %1: an error").arg(QLatin1String(junk).trimmed()));
        QString why;
        check(g.save(QStringLiteral("junk"), &why).isEmpty() && !why.isEmpty(), QStringLiteral("junk: not saved"));
    }

    // Konsole: its own text kept (Bold=true); a partial one gets its bold
    // colours, and says what it lacks.
    {
        QFile f(S::findSchemeFile(QStringLiteral("Nord")));
        f.open(QIODevice::ReadOnly);
        const QString nord = QString::fromUtf8(f.readAll());
        const I k = I::fromKonsole(nord, QStringLiteral("MyNord"));
        check(k.format == I::Konsole && k.text == nord && k.notes.isEmpty(), QStringLiteral("Nord as Konsole: kept as it is: %1").arg(k.notes.join(QLatin1Char('|'))));
        S nordScheme = S::defaultScheme();
        nordScheme.parse(nord);
        check(k.scheme.colors == nordScheme.colors, QStringLiteral("Nord as Konsole: its colours"));

        const I p = I::fromKonsole(QStringLiteral("[Background]\nColor=0,0,0\n\n[Foreground]\nColor=200,200,200\nBold=true\n"),
                                   QStringLiteral("partial"));
        check(p.error.isEmpty() && p.scheme.colors[S::ForegroundIntense] == QColor(200, 200, 200)
                  && p.scheme.colors[S::BackgroundIntense] == QColor(0, 0, 0),
              QStringLiteral("partial: bold colours are the text's and background's"));
        S again = S::defaultScheme();
        QVector<bool> found;
        again.parse(p.text, &found);
        check(found[S::ForegroundIntense] && found[S::BackgroundIntense] && p.text.contains(QLatin1String("Bold=true")),
              QStringLiteral("partial: its text has them, and keeps Bold=true"));
        const QString notes = p.notes.join(QLatin1Char('|'));
        check(notes.contains(S::roleLabel(S::ForegroundIntense)) && notes.contains(S::roleLabel(S::Color4)),
              QStringLiteral("partial notes: %1").arg(notes));
        const I none = I::fromKonsole(QStringLiteral("[General]\nDescription=x\n"), QStringLiteral("x"));
        check(none.format == I::None && !none.error.isEmpty(), QStringLiteral("a Konsole file with no colours: an error"));
    }

    // Files: the format told by [sections]; unreadable and huge ones refused.
    {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/pj-import-test");
        QDir().mkpath(dir);
        auto write = [&](const QString &name, const QByteArray &data) {
            QFile f(dir + QLatin1Char('/') + name);
            f.open(QIODevice::WriteOnly | QIODevice::Truncate);
            f.write(data);
            return f.fileName();
        };
        const I g = I::read(write(QStringLiteral("seoul256-dark"), kSeoul));
        check(g.format == I::Ghostty && g.name == QLatin1String("seoul256-dark"), QStringLiteral("read: a Ghostty file, named by it"));
        const I k = I::read(S::findSchemeFile(QStringLiteral("Dracula")));
        check(k.format == I::Konsole && k.name == QLatin1String("Dracula"), QStringLiteral("read: a .colorscheme is Konsole's"));
        check(!I::read(dir + QStringLiteral("/missing")).error.isEmpty(), QStringLiteral("read: a missing file"));
        check(!I::read(write(QStringLiteral("huge"), QByteArray(300 * 1024, 'x'))).error.isEmpty(), QStringLiteral("read: a huge file"));

        // Saving: a name no scheme has, as one of the user's.
        QString why;
        check(g.save(QStringLiteral("Nord"), &why).isEmpty() && why.contains(QLatin1String("already")), QStringLiteral("save: a taken name: %1").arg(why));
        check(g.save(QStringLiteral("nord"), &why).isEmpty(), QStringLiteral("save: taken in any case"));
        check(g.save(QStringLiteral("a/b"), &why).isEmpty() && g.save(QStringLiteral("_x"), &why).isEmpty()
                  && g.save(QStringLiteral(" "), &why).isEmpty(),
              QStringLiteral("save: names that can't be a file's"));
        check(S::unusedName(QStringLiteral("Nord")) == QLatin1String("Nord 2"), QStringLiteral("unusedName: Nord 2"));
        const QString saved = g.save(QStringLiteral("seoul256-dark"), &why);
        check(!saved.isEmpty() && S::isUserScheme(QStringLiteral("seoul256-dark")), QStringLiteral("save: saved: %1 %2").arg(saved, why));
        S loaded = S::defaultScheme();
        check(loaded.load(saved) && loaded.colors == g.scheme.colors && loaded.description == QLatin1String("seoul256-dark"),
              QStringLiteral("save: it loads with its colours and name"));
        check(S::allSchemeNames().contains(QStringLiteral("seoul256-dark")) && S::unusedName(QStringLiteral("seoul256-dark")) == QLatin1String("seoul256-dark 2"),
              QStringLiteral("save: offered, and the next import's name moves on"));
        const QString mine = k.save(QStringLiteral("My Dracula"), &why);
        QFile mf(mine);
        const QString text = mf.open(QIODevice::ReadOnly) ? QString::fromUtf8(mf.readAll()) : QString();
        check(text.contains(QLatin1String("Description=My Dracula")) && text.count(QLatin1String("Description=")) == 1
                  && text.contains(QLatin1String("Colours from dracula/ghostty")),
              QStringLiteral("save: a Konsole scheme as it was, its description its new name"));
        QFile::remove(saved);
        QFile::remove(mine);
        QDir(dir).removeRecursively();
    }
}

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);

    readable("Breeze dark", palette("#141618", "#fcfcfc", "#3daee9"));
    readable("Breeze light", palette("#ffffff", "#232629", "#3daee9"));
    readable("pure black", palette("#000000", "#ffffff", "#ff0000"));
    readable("Darcula", palette("#2b2b2b", "#a9b7c6", "#4a88c7"));
    readable("Solarized light", palette("#fdf6e3", "#657b83", "#268bd2"));
    readable("low-contrast text", palette("#2b2b2b", "#555555", "#00aa66"));

    // The nearest colour leans towards the accent: a purple accent's blue
    // is more purple (more red in it) than a cyan accent's.
    {
        const QColor towardPurple = S::systemScheme(palette("#141618", "#fcfcfc", "#7a5cff")).colors[S::Color4];
        const QColor towardCyan = S::systemScheme(palette("#141618", "#fcfcfc", "#3daee9")).colors[S::Color4];
        check(towardPurple.red() > towardCyan.red(),
              QStringLiteral("the blue leans to the accent: %1 (purple), %2 (cyan)").arg(towardPurple.name(), towardCyan.name()));
    }

    // The file: the same for the same colours, new for new ones; and the
    // scheme lists offer System first.
    QApplication::setPalette(palette("#141618", "#fcfcfc", "#3daee9"));
    const QString a = S::systemSchemeFile();
    check(!a.isEmpty() && a == S::systemSchemeFile(), QStringLiteral("the same file for the same colours: %1").arg(a));
    check(S::findSchemeFile(S::systemName()) == a, QStringLiteral("findSchemeFile(System) is it"));
    S loaded;
    bool same = loaded.load(a);
    const S made = S::systemScheme(QApplication::palette());
    for (int r = 0; r < S::RoleCount; ++r)
        same = same && loaded.colors[r].name() == made.colors[r].name();
    check(same, QStringLiteral("the file has the colours"));
    QApplication::setPalette(palette("#ffffff", "#232629", "#3daee9"));
    const QString b = S::systemSchemeFile();
    check(!b.isEmpty() && b != a, QStringLiteral("a new file for new colours: %1").arg(b));
    check(!QFile::exists(a), QStringLiteral("the old file goes"));
    check(S::allSchemeNames().value(0) == S::systemName(), QStringLiteral("System first in the list"));
    QFile::remove(b);

    minimumContrast();
    importing();

    if (failures == 0)
        QTextStream(stdout) << "test-systemscheme: all passed\n";
    return failures ? 1 : 0;
}
