/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QColor>
#include <QPalette>
#include <QString>
#include <QVector>

/*
 * One Konsole/qtermwidget colour scheme, held in memory.
 *
 * qtermwidget's own Konsole::ColorScheme is read-only from the outside (its
 * write path is compiled out upstream), and it keeps its table private, so the
 * editor cannot use it to model a scheme. This is a plain value type instead:
 * load a file, hand it to the editor, write it back.
 *
 * There are 20 roles, not 18. The Intense variants cover Foreground and
 * Background too, not just the eight ANSI colours — a scheme that omits those
 * two falls back to black for bold text, which is easy to miss.
 */
struct ColorSchemeFile
{
    /*
     * Role order, fixed by the format. These are the exact section names the
     * parser looks for: getting one wrong silently yields black.
     */
    enum Role {
        Foreground = 0,
        Background,
        Color0, Color1, Color2, Color3, Color4, Color5, Color6, Color7,
        ForegroundIntense, BackgroundIntense,
        Color0Intense, Color1Intense, Color2Intense, Color3Intense,
        Color4Intense, Color5Intense, Color6Intense, Color7Intense,
        RoleCount
    };

    /* File section name for a role, e.g. "Color3Intense". */
    static const char *roleKey(int role);
    /* Human label for a role, e.g. "Bright blue". */
    static QString roleLabel(int role);

    /* The role a terminal uses for its cursor, as a hint to the editor. */
    static constexpr int CursorRole = Foreground;

    QString name;
    QString description;
    QVector<QColor> colors = QVector<QColor>(RoleCount, QColor(Qt::black));

    /*
     * Read a .colorscheme file. Returns false if it does not exist or does not
     * parse. Colours missing from the file keep their previous value, so
     * loading into a pre-seeded object only overwrites what the file defines.
     */
    bool load(const QString &path);

    /*
     * Read a .colorscheme's text into this scheme (as load() does, without
     * the name). Returns how many colours it set; `found`, if given, says
     * which roles the text had.
     */
    int parse(const QString &text, QVector<bool> *found = nullptr);

    /* The .colorscheme text save() writes. */
    QString toText() const;

    /*
     * Write a .colorscheme file.
     *
     * Deliberately hand-written rather than QSettings: a comma-separated value
     * is written by QSettings as Color="1,2,3", and qtermwidget's parser only
     * accepts the unquoted form, so every colour would silently load as black.
     */
    bool save(const QString &path) const;

    /*
     * Write a copy of this scheme under a unique throwaway name and return its
     * path, so the terminal can be pointed at it.
     *
     * Needed because qtermwidget keys schemes by file basename and cannot
     * reload one it has already cached: loadColorScheme() deletes the freshly
     * parsed scheme when the name is known, and findColorScheme() keeps
     * returning the stale instance. So an in-place edit of an existing scheme
     * would leave the terminal showing the OLD colours until restart. Applying
     * this freshly-named copy makes the new colours take effect immediately.
     *
     * The caller owns the file and should remove it once it has been loaded.
     */
    QString saveLiveCopy() const;

    /* Remove a file created by saveLiveCopy(). Safe to call on any path. */
    static void removeLiveCopy(const QString &path);

    /* Built-in palette (Konsole's default table), used to seed a new scheme. */
    static ColorSchemeFile defaultScheme();

    /*
     * Directory user-created schemes live in:
     *   ~/.local/share/puddlejumper/color-schemes
     * Created on demand. Registered with qtermwidget at startup.
     */
    static QString userSchemeDir();
    /* Full path a scheme with this name would be saved to. */
    static QString userSchemePath(const QString &name);
    /* Every .colorscheme file in the user dir, by base name. */
    static QStringList userSchemeNames();

    /*
     * Every scheme name the app should offer: qtermwidget's own list plus the
     * user's saved schemes, de-duplicated and sorted.
     *
     * Use this instead of QTermWidget::availableColorSchemes(). That list is
     * cached on first call, so a scheme saved during this run is missing from
     * it -- which silently leaves custom schemes out of any dropdown built from
     * it.
     */
    static QStringList allSchemeNames();

    /*
     * Locate an existing scheme by name anywhere qtermwidget looks (the system
     * dir and the user dir), for use as the seed of a copy. Empty if unknown.
     */
    static QString findSchemeFile(const QString &name);

    /* What to call a scheme in lists: its file's description ("Rosé Pine
     * Dawn" for RosePineDawn), else its name. */
    static QString displayName(const QString &name);

    /* A name no scheme has yet (any case): `name`, else "name 2", "name 3"… */
    static QString unusedName(const QString &name);

    /*
     * Is this scheme one of the user's own (i.e. a file in userSchemeDir)?
     *
     * Matters because "edit a copy" exists to protect schemes the user does not
     * own. Their own schemes are edited in place: making them re-save under
     * "X copy" every time they tweak a colour is just friction.
     */
    static bool isUserScheme(const QString &name);

    /*
     * qtermwidget's bundled scheme directory, e.g.
     * /usr/share/qtermwidget6/color-schemes. Empty if not found.
     */
    static QString systemSchemeDir();

    /*
     * "System": not a file but a scheme made from the desktop's palette (its
     * base, text and accent colours), made again when the desktop's colours
     * change. Its eight colours and their bright variants keep their hues
     * but are made light or dark enough to read on its background: at least
     * 4.5:1 for the colours, 3:1 for the bright ones and the grey (bright
     * black on a dark background, white on a light one).
     */
    static QString systemName();
    static ColorSchemeFile systemScheme(const QPalette &palette);
    /* The System scheme for the application's palette now, as a file a
     * terminal can load (named by its colours, so a change is a new name:
     * qtermwidget never reloads one it has seen). findSchemeFile("System")
     * returns this. */
    static QString systemSchemeFile();

    /* WCAG's contrast ratio of two colours, 1 to 21. */
    static double contrast(const QColor &a, const QColor &b);

    /*
     * Minimum contrast (Settings' minimumContrast): this scheme with each
     * colour that reads below `ratio` against the background made lighter
     * (on a dark background) or darker (on a light one), its hue kept, until
     * it does. The text, its bold form and the six colours with their bright
     * forms, and bright black (the grey of comments); black on a dark
     * background and white on a light one are left, as programs fill bars
     * with them. A ratio of 1 or less changes nothing.
     */
    ColorSchemeFile withMinimumContrast(double ratio) const;

    /*
     * The scheme file a terminal should load for `path` at `ratio`: `path`
     * itself when nothing falls short, else a copy in the cache with the
     * colours lifted, named by its colours (qtermwidget never reloads a
     * name it has seen). Only its Color= lines differ from the original, so
     * what ColorSchemeFile doesn't model (Bold=, random hues) is kept.
     */
    static QString minimumContrastFile(const QString &path, double ratio);
    /* Remove the copies minimumContrastFile() made, at startup. */
    static void removeContrastFiles();
};

/*
 * A colour scheme from another terminal's file, to import as one of the
 * user's own: a Ghostty theme (`background = #282828`, `palette = 1=#cc241d`,
 * as in Ghostty's themes folders) or a Konsole .colorscheme (the format
 * qtermwidget reads; its own keys, Bold= and the like, are kept).
 */
struct ColorSchemeImport
{
    enum Format { None, Ghostty, Konsole };

    Format format = None;
    QString name;            // suggested: the file's name
    ColorSchemeFile scheme;  // its colours, for a preview
    QString text;            // the .colorscheme to save
    QStringList notes;       // what didn't come across, or was filled in
    QString error;           // why there's nothing to import; empty if there is

    /* Read a file, either format (a Konsole one has [sections]). */
    static ColorSchemeImport read(const QString &path);
    static ColorSchemeImport fromGhostty(const QString &text, const QString &name);
    static ColorSchemeImport fromKonsole(const QString &text, const QString &name);

    /*
     * Save it as the user's scheme `as`: its path, or empty with *error
     * saying why (a name that's taken or can't be a file's).
     */
    QString save(const QString &as, QString *error = nullptr) const;
};
