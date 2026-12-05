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

class WorldSourcePage : public QWidget, public BasePage {
    Q_OBJECT
public:
    enum class SourceType { Modrinth, CurseForge, PlanetMinecraft, Discord, Speedrunning, Draftout };
    explicit WorldSourcePage(SourceType type, BaseInstance* instance, QWidget* parent = nullptr);
    QString displayName() const override;
    QIcon icon() const override;
    QString id() const override;
    bool apply() override { return true; }
private slots:
    void onSearch();
    void onSelectionChanged();
    void onInstallClicked();
private:
    void loadCustomJson(const QString& url);
    void searchModrinth(const QString& query);
    void searchCurseForge(const QString& query);
    void installZipUrl(const QString& url, const QString& worldFolderName);
    SourceType m_type;
    BaseInstance* m_instance;
    QLineEdit* m_searchEdit;
    QComboBox* m_categoryBox;
    
    QListWidget* m_listWidget;
    QTextBrowser* m_descBrowser;
    QPushButton* m_installBtn;
    QLabel* m_statusLabel;
    struct WorldEntry { QString title, author, mcVersion, category, description, downloadUrl, projectId; };
    QList<WorldEntry> m_entries;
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
