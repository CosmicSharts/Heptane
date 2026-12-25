#include "../lib/look.h"
#include "files.h"
#include <private/qgenericunixtheme_p.h>
#include <KSharedConfig>
#include <qpa/qplatformthemeplugin.h>
#include <qpa/qwindowsysteminterface.h>

class Theme : public QObject, public QGenericUnixTheme {
    Q_OBJECT
public:
    Theme() { QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/Look"), QStringLiteral("org.heptane.Look"), QStringLiteral("Changed"), this, SLOT(changed())); }
    Qt::ColorScheme colorScheme() const override { return colors.color(QPalette::Window).lightness() < 128 ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light; }
    QVariant themeHint(ThemeHint h) const override {
        switch (h) {
        case StyleNames: return QStringList{QStringLiteral("heptane"), QStringLiteral("fusion")};
        case SystemIconThemeName: return QStringLiteral("Heptane");
        case SystemIconFallbackThemeName: return QStringLiteral("hicolor");
        case DialogButtonBoxLayout: return int(QPlatformDialogHelper::WinLayout);
        case DialogButtonBoxButtonsHaveIcons:
        case ItemViewActivateItemOnSingleClick:
        case UseFullScreenForPopupMenu: return false;
        case KeyboardScheme: return int(WindowsKeyboardScheme);
        case ContextMenuOnMouseRelease:
        case MenuBarFocusOnAltPressRelease:
        case ShowDirectoriesFirst:
        case ShowIconsInMenus:
        case ShowShortcutsInContextMenus:
        case PreferFileIconFromTheme: return true;
        case MouseDoubleClickInterval: return 500;
        case WheelScrollLines: return 3;
        case ToolButtonStyle: return int(Qt::ToolButtonIconOnly);
        case ToolBarIconSize: return 16;
        case CursorFlashTime: return 1060;
        case PasswordMaskCharacter: return QChar(0x25cf);
        default: return QGenericUnixTheme::themeHint(h);
        }
    }
    const QFont *font(Font f) const override {
        static const QFont small = look::font(), mono(QStringLiteral("Consolas"), 10);
        return f == FixedFont ? &mono : &small;
    }
    const QPalette *palette(Palette type) const override {
        return type == SystemPalette ? &colors : nullptr;
    }
    bool usePlatformNativeDialog(DialogType t) const override { return t == FileDialog && Files::available(); }
    QPlatformDialogHelper *createPlatformDialogHelper(DialogType t) const override { return usePlatformNativeDialog(t) ? new Files : nullptr; }

private Q_SLOTS:
    void changed() {
        KSharedConfig::openConfig(QStringLiteral("heptanerc"))->reparseConfiguration();
        colors = look::palette();
        QWindowSystemInterface::handleThemeChange();
    }

private:
    QPalette colors = look::palette();
};

class Plugin : public QPlatformThemePlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QPlatformThemeFactoryInterface_iid FILE "theme.json")
public:
    QPlatformTheme *create(const QString &key, const QStringList &) override { return key.compare(QLatin1String("heptane"), Qt::CaseInsensitive) ? nullptr : new Theme; }
};

#include "theme.moc"
