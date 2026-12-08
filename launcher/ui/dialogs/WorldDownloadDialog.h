#pragma once
#include <QDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTextBrowser>
#include <QComboBox>
#include <QLabel>
#include "BaseInstance.h"
#include "ui/pages/BasePage.h"
#include "ui/pages/BasePageProvider.h"

struct WorldVersionItem {
    QString label;
    QString downloadUrl;
};

struct WorldEntry {
    QString title;
    QString author;
    QString verifiedBy;
    QString mcVersion;
    QString category;
    QStringList tags;
    QString summary;
    QString description;
    QString pageUrl;
    QString videoUrl;
    QString iconUrl;
    QList<WorldVersionItem> versions;
};

class WorldSourcePage : public QWidget, public BasePage {
    Q_OBJECT
public:
    enum class SourceType { CurseForge, PlanetMinecraft, MinecraftMaps, Discord, Speedrunning, Draftout };
    explicit WorldSourcePage(SourceType type, BaseInstance* instance, QWidget* parent = nullptr);
    QString displayName() const override;
    QIcon icon() const override;
    QString id() const override;
    bool apply() override { return true; }
private slots:
    void onNewSearch();
    void onLoadMore();
    void onSelectionChanged();
    void onInstallClicked();
private:
    void loadCustomJson(const QString& url);
    void searchCurseForge(const QString& query, int offset);
    void searchPlanetMinecraft(const QString& query);
    void searchMinecraftMaps(const QString& query);
    void fetchIcon(int row, const QString& url);
    void installLocalZip(const QString& zipPath, const QString& worldFolderName);
    void installZipUrl(const QString& url, const QString& worldFolderName);
    SourceType m_type;
    BaseInstance* m_instance;
    QLineEdit* m_searchEdit;
    QComboBox* m_categoryBox;
    QComboBox* m_sortBox;
    QListWidget* m_listWidget;
    QPushButton* m_loadMoreBtn;
    QTextBrowser* m_descBrowser;
    QComboBox* m_versionBox;
    QPushButton* m_installBtn;
    QLabel* m_statusLabel;
    QList<WorldEntry> m_entries;
    int m_cfOffset = 0;
};

class WorldDownloadDialog : public QDialog, public BasePageProvider {
    Q_OBJECT
public:
    explicit WorldDownloadDialog(BaseInstance* instance, QWidget* parent = nullptr);
    QList<BasePage*> getPages() override;
    QString dialogTitle() override { return tr("Download Worlds"); }
private:
    BaseInstance* m_instance;
};
