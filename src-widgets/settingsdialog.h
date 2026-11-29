/*
 * puddlejumper — Qt Widgets port.
 *
 * Distributed under the terms of the GNU General Public License v2 or later.
 */

#pragma once

#include <QDialog>
#include <QList>

class Settings;
class ProfileStore;
class QListWidget;
class QStackedWidget;
class QComboBox;
class SchemeGallery;
class QFormLayout;
class QSlider;
class QSpinBox;
class QDoubleSpinBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QToolButton;
class QGroupBox;
class ServerStore;
class QVBoxLayout;

/*
 * Sectioned modal settings dialog.
 *
 * Every page is built the same way: titled groups, each a form whose label
 * column is the same width on every page, so fields don't shift sideways when
 * switching sections. Checkboxes sit in the field column like any other
 * control, and hints sit under the control they explain.
 *
 * Edits are applied live through Settings / ProfileStore (which emit and
 * persist), so the dialog itself holds no state that can drift from what the
 * terminals show. The Profiles page is the exception: a half-typed profile
 * name should not be written to disk on every keystroke, so it edits a working
 * copy and commits on field change / selection change.
 */
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    /* `servers`: the saved servers, for a Servers page (none without). */
    SettingsDialog(Settings &settings, ProfileStore &profiles,
                   QWidget *parent = nullptr, ServerStore *servers = nullptr);

    enum Section { Appearance = 0, Colours, Terminal, Window, Profiles, Servers };

    /* Open on a specific page. */
    void showSection(Section section);

private:
    QWidget *buildAppearancePage();
    QWidget *buildColoursPage();
    QWidget *buildTerminalPage();
    QWidget *buildWindowPage();
    QWidget *buildProfilesPage();
    QWidget *buildServersPage();
    void syncFromSettings();

    /* Servers page plumbing, as for profiles: the form edits the selected
     * entry and commits on field change. */
    void rebuildServerList(const QString &selectId = QString());
    void loadServerIntoForm(const QString &id);
    void commitServerForm();
    void updateServerFields();

    /*
     * Add a titled group to a page and return its form. Forms made here get
     * their label column aligned across all pages once every page is built.
     */
    QFormLayout *addGroup(QVBoxLayout *page, const QString &title);
    void alignFormLabels();

    /* Profiles page plumbing. */
    void rebuildProfileList(const QString &selectId = QString());
    void loadProfileIntoForm(const QString &id);
    void commitProfileForm();
    QString currentProfileId() const;
    void setProfileFormEnabled(bool on);

    /*
     * Open the colour scheme editor seeded from the current scheme, then make
     * the saved scheme selectable and active.
     */
    void editColorScheme();
    /* Import a theme file (Ghostty's or Konsole's) as one of the user's schemes. */
    void importColorScheme(const QString &path);

    /*
     * Rebuild the scheme combo from qtermwidget's list.
     *
     * Needed because availableColorSchemes() caches on first call: a scheme
     * saved during this run is NOT returned by it, so the combo has to be told
     * about new names explicitly.
     */
    void reloadSchemeBox(const QString &selectName = QString());

    /*
     * Repopulate the profile form's colour-scheme combo, keeping the current
     * selection.
     *
     * Separate from reloadSchemeBox() because that one drives the global
     * setting; this one must not, or refreshing the list would apply a scheme
     * as a side effect.
     */
    void reloadProfileSchemeBox(const QString &selectName = QString());

    Settings &m_settings;
    ProfileStore &m_profiles;
    ServerStore *m_servers = nullptr;

    // Servers page.
    QListWidget *m_serverList = nullptr;
    QLabel *m_serverEmpty = nullptr;
    QGroupBox *m_serverFormBox = nullptr;
    QFormLayout *m_serverForm = nullptr;
    QComboBox *m_serverKind = nullptr;
    QLineEdit *m_serverName = nullptr;
    QLineEdit *m_serverAddress = nullptr;
    QLabel *m_serverHint = nullptr;
    QLineEdit *m_serverSession = nullptr;
    QLineEdit *m_serverUser = nullptr;
    QCheckBox *m_serverReducedColour = nullptr;
    QCheckBox *m_serverAdaptive = nullptr;
    QLineEdit *m_serverSignIn = nullptr;
    QLineEdit *m_serverCertLogin = nullptr;
    QToolButton *m_serverRemove = nullptr;
    QToolButton *m_serverUp = nullptr;
    QToolButton *m_serverDown = nullptr;
    bool m_loadingServer = false;
    QListWidget *m_sections = nullptr;
    QLabel *m_pageTitle = nullptr;
    QStackedWidget *m_pages = nullptr;
    QList<QFormLayout *> m_forms;

    // Appearance.
    SchemeGallery *m_schemeBox = nullptr;
    QToolButton *m_editSchemeBtn = nullptr;
    QToolButton *m_importSchemeBtn = nullptr;
    QComboBox *m_minimumContrastBox = nullptr;
    QSlider *m_opacitySlider = nullptr;
    QLabel *m_opacityLabel = nullptr;
    QComboBox *m_fontBox = nullptr;
    QDoubleSpinBox *m_fontSizeBox = nullptr;
    QSpinBox *m_lineSpacingBox = nullptr;
    QSpinBox *m_marginBox = nullptr;
    QCheckBox *m_boldBox = nullptr;
    QCheckBox *m_italicBox = nullptr;
    QCheckBox *m_antialiasBox = nullptr;
    QCheckBox *m_lineCharsBox = nullptr;
    QCheckBox *m_bidiBox = nullptr;
    QCheckBox *m_paneCardsBox = nullptr;
    QCheckBox *m_quietFocusBox = nullptr;
    QCheckBox *m_paddingFollowsAppBox = nullptr;
    QSpinBox *m_paneGapBox = nullptr;

    // Terminal.
    QComboBox *m_cursorShapeBox = nullptr;
    QCheckBox *m_blinkBox = nullptr;
    QSpinBox *m_scrollbackBox = nullptr;
    QComboBox *m_scrollbarPosBox = nullptr;
    QCheckBox *m_pasteConfirmBox = nullptr;
    QCheckBox *m_pasteTrimBox = nullptr;
    QLineEdit *m_rexScriptsEdit = nullptr;
    QCheckBox *m_flowControlWarnBox = nullptr;

    // Tabs & Window.
    QComboBox *m_tabLayoutBox = nullptr;
    QCheckBox *m_sidebarCompactBox = nullptr;
    QComboBox *m_sidebarGroupBox = nullptr;
    QCheckBox *m_monitorActivityBox = nullptr;
    QCheckBox *m_notifyProgramStatusBox = nullptr;
    QCheckBox *m_tintBlockedTabsBox = nullptr;
    QCheckBox *m_floatBlockedTabsBox = nullptr;
    QCheckBox *m_monitorSilenceBox = nullptr;
    QSpinBox *m_silenceTimeoutBox = nullptr;
    QCheckBox *m_confirmCloseBox = nullptr;
    QCheckBox *m_restoreSessionBox = nullptr;
    QCheckBox *m_resumeProgramsBox = nullptr;

    // Profiles page.
    QListWidget *m_profileList = nullptr;
    QLineEdit *m_profileName = nullptr;
    QCheckBox *m_profileDefaultBox = nullptr;
    QComboBox *m_profileScheme = nullptr;
    QComboBox *m_profileFont = nullptr;
    QDoubleSpinBox *m_profileFontSize = nullptr;
    QLineEdit *m_profileShell = nullptr;
    QLineEdit *m_profileShellArgs = nullptr;
    QLineEdit *m_profileWorkDir = nullptr;
    QToolButton *m_profileAdd = nullptr;
    QToolButton *m_profileDuplicate = nullptr;
    QToolButton *m_profileDelete = nullptr;
    QGroupBox *m_profileFormBox = nullptr;
    /*
     * Suppresses the "commit on edit" handlers while the form is being filled
     * programmatically; without it, loading a profile would write it straight
     * back and could stomp a field mid-load.
     */
    bool m_loadingProfile = false;
};
