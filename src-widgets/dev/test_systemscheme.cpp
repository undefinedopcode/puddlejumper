/*
 * test-systemscheme — the System colour scheme (ColorSchemeFile::
 * systemScheme()): made from a palette's base, text and accent, every
 * colour readable on its background, light and dark desktops alike, and a
 * new file when the desktop's colours change. Also minimum contrast
 * (withMinimumContrast(), minimumContrastFile()) on every bundled scheme,
 * and the bundled light schemes readable as they are. Prints each failure;
 * exits 1 if there was any.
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

    if (failures == 0)
        QTextStream(stdout) << "test-systemscheme: all passed\n";
    return failures ? 1 : 0;
}
