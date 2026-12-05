#include "WorldDownloadDialog.h"
#include "ui/widgets/PageContainer.h"
#include "Application.h"
#include "MMCZip.h"
#include "FileSystem.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <QTemporaryDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QMessageBox>
#include <QDialogButtonBox>

WorldSourcePage::WorldSourcePage(SourceType type, BaseInstance* instance, QWidget* parent)
    : QWidget(parent), m_type(type), m_instance(instance)
{
    auto* mainLayout = new QVBoxLayout(this);
    auto* topBar = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Search worlds..."));
    m_categoryBox = new QComboBox(this);
    m_categoryBox->addItem(tr("All Categories"), "");
    if (m_type == SourceType::Discord) {
        m_categoryBox->addItem("Clutching TierList", "Clutching");
        m_categoryBox->addItem("Gauntlet TierList", "Gauntlet");
        m_categoryBox->addItem("Fruitbridging TierList", "Fruitbridging");
        m_categoryBox->addItem("Theo's Flock (Practice)", "Theo");
    } else {
        m_categoryBox->hide();
    }
    auto* searchBtn = new QPushButton(tr("Search"), this);
    topBar->addWidget(m_searchEdit, 1);
    if (m_type == SourceType::Discord) topBar->addWidget(m_categoryBox);
    topBar->addWidget(searchBtn);
    mainLayout->addLayout(topBar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_listWidget = new QListWidget(splitter);
    m_descBrowser = new QTextBrowser(splitter);
    m_descBrowser->setOpenExternalLinks(true);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    mainLayout->addWidget(splitter, 1);

    auto* bottomBar = new QHBoxLayout();
    m_statusLabel = new QLabel(tr("Ready"), this);
    m_installBtn = new QPushButton(tr("Install World"), this);
    m_installBtn->setEnabled(false);
    bottomBar->addWidget(m_statusLabel, 1);
    bottomBar->addWidget(m_installBtn);
    mainLayout->addLayout(bottomBar);

    connect(searchBtn, &QPushButton::clicked, this, &WorldSourcePage::onSearch);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &WorldSourcePage::onSearch);
    connect(m_categoryBox, &QComboBox::currentIndexChanged, this, &WorldSourcePage::onSearch);
    connect(m_listWidget, &QListWidget::currentRowChanged, this, &WorldSourcePage::onSelectionChanged);
    connect(m_installBtn, &QPushButton::clicked, this, &WorldSourcePage::onInstallClicked);

    onSearch();
}
QString WorldSourcePage::displayName() const {
    switch (m_type) {
        case SourceType::Modrinth: return "Modrinth";
        case SourceType::CurseForge: return "CurseForge";
        case SourceType::PlanetMinecraft: return "PlanetMinecraft";
        case SourceType::Discord: return "Discord";
        case SourceType::Speedrunning: return "Speedrunning";
        case SourceType::Draftout: return "Draftout";
    }
    return "Worlds";
}

QIcon WorldSourcePage::icon() const {
    switch (m_type) {
        case SourceType::Modrinth: return QIcon::fromTheme("modrinth");
        case SourceType::CurseForge: return QIcon::fromTheme("flame");
        case SourceType::PlanetMinecraft: return QIcon::fromTheme("planetmc_worlds");
        case SourceType::Discord: return QIcon::fromTheme("discord_worlds");
        case SourceType::Speedrunning: return QIcon::fromTheme("speedrun_worlds");
        case SourceType::Draftout: return QIcon::fromTheme("draftout_worlds");
    }
    return QIcon::fromTheme("worlds");
}

QString WorldSourcePage::id() const { return displayName().toLower(); }

void WorldSourcePage::onSearch() {
    m_listWidget->clear();
    m_entries.clear();
    m_installBtn->setEnabled(false);
    QString q = m_searchEdit->text().trimmed();
    if (m_type == SourceType::Modrinth) searchModrinth(q);
    else if (m_type == SourceType::CurseForge) searchCurseForge(q);
    else if (m_type == SourceType::PlanetMinecraft) loadCustomJson("https://serafumsc.github.io/meta/worlds/planetminecraft.json");
    else if (m_type == SourceType::Discord) loadCustomJson("https://serafumsc.github.io/meta/worlds/discord.json");
    else if (m_type == SourceType::Speedrunning) loadCustomJson("https://serafumsc.github.io/meta/worlds/speedrun.json");
    else if (m_type == SourceType::Draftout) loadCustomJson("https://serafumsc.github.io/meta/worlds/draftout.json");
}

void WorldSourcePage::loadCustomJson(const QString& url) {
    m_statusLabel->setText(tr("Loading catalog..."));
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("User-Agent", "PineconeMC/1.0");
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QnetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        auto arr = QJsonDocument::fromJson(reply->readAll()).object().value("worlds").toArray();
        QString filter = m_searchEdit->text().trimmed().toLower();
        QString cat = m_categoryBox->currentData().toString().toLower();
        for (const auto& val : arr) {
            auto obj = val.toObject();
            WorldEntry e;
            e.title = obj.value("title").toString();
            e.author = obj.value("author").toString();
            e.mcVersion = obj.value("mc_version").toString();
            e.category = obj.value("category").toString();
            e.description = obj.value("description").toString();
            e.downloadUrl = obj.value("url").toString();
            if (!filter.isEmpty() && !e.title.toLower().contains(filter) && !e.description.toLower().contains(filter)) continue;
            if (!cat.isEmpty() && !e.category.toLower().contains(cat)) continue;
            m_entries.append(e);
            m_listWidget->addItem(e.title + (e.mcVersion.isEmpty() ? "" : " [" + e.mcVersion + "]"));
        }
        m_statusLabel->setText(tr("Found %1 worlds").arg(m_entries.size()));
    });
}
void WorldSourcePage::searchModrinth(const QString& query) {
    m_statusLabel->setText(tr("Searching Modrinth..."));
    QUrl url("https://api.modrinth.com/v2/search");
    QUrlQuery q; q.addQueryItem("query", query.isEmpty() ? "map" : query); q.addQueryItem("limit", "30");
    url.setQuery(q);
    QNetworkRequest req(url); req.setRawHeader("User-Agent", "PineconeMC/1.0");
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QnetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        auto hits = QJsonDocument::fromJson(reply->readAll()).object().value("hits").toArray();
        for (const auto& h : hits) {
            auto obj = h.toObject();
            WorldEntry e;
            e.title = obj.value("title").toString();
            e.author = obj.value("author").toString();
            e.description = obj.value("description").toString();
            e.projectId = obj.value("project_id").toString();
            m_entries.append(e);
            m_listWidget->addItem(e.title + " (by " + e.author + ")");
        }
        m_statusLabel->setText(tr("Found %1 worlds").arg(m_entries.size()));
    });
}

void WorldSourcePage::searchCurseForge(const QString& query) {
    m_statusLabel->setText(tr("Searching CurseForge..."));
    QUrl url("https://api.curseforge.com/v1/mods/search");
    QUrlQuery q; q.addQueryItem("gameId", "432"); q.addQueryItem("classId", "17");
    if (!query.isEmpty()) q.addQueryItem("searchFilter", query);
    url.setQuery(q);
    QNetworkRequest req(url); req.setRawHeader("x-api-key", "$2a$10$bL4bIL5pUWqfcO7KfTNrxReak/d2P/2R2.p72b.0J5l.0q/5O4jG");
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        auto data = QJsonDocument::fromJson(reply->readAll()).object().value("data").toArray();
        for (const auto& item : data) {
            auto obj = item.toObject();
            WorldEntry e;
            e.title = obj.value("name").toString();
            e.description = obj.value("summary").toString();
            auto files = obj.value("latestFiles").toArray();
            if (!files.isEmpty()) e.downloadUrl = files.first().toObject().value("downloadUrl").toString();
            if (!e.downloadUrl.isEmpty()) { m_entries.append(e); m_listWidget->addItem(e.title); }
        }
        m_statusLabel->setText(tr("Found %1 worlds").arg(m_entries.size()));
    });
}
void WorldSourcePage::onSelectionChanged() {
    int row = m_listWidget->currentRow();
    if (row < 0 || row >= m_entries.size()) { m_installBtn->setEnabled(false); return; }
    const auto& e = m_entries[row];
    m_descBrowser->setHtml(QString("<h3>%1</h3><p>%2</p>").arg(e.title.toHtmlEscaped(), e.description.toHtmlEscaped()));
    m_installBtn->setEnabled(true);
}

void WorldSourcePage::onInstallClicked() {
    int row = m_listWidget->currentRow();
    if (row < 0 || row >= m_entries.size()) return;
    auto e = m_entries[row];
    if (!e.downloadUrl.isEmpty()) { installZipUrl(e.downloadUrl, e.title); return; }
    if (m_type == SourceType::Modrinth && !e.projectId.isEmpty()) {
        QNetworkRequest req{QUrl(QString("https://api.modrinth.com/v2/project/%1/version").arg(e.projectId))};
        req.setRawHeader("User-Agent", "PineconeMC/1.0");
        auto* reply = APPLICATION->network()->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, e]() {
            reply->deleteLater();
            auto arr = QJsonDocument::fromJson(reply->readAll()).toArray();
            if (!arr.isEmpty()) {
                auto files = arr.first().toObject().value("files").toArray();
                if (!files.isEmpty()) installZipUrl(files.first().toObject().value("url").toString(), e.title);
            }
        });
    }
}

void WorldSourcePage::installZipUrl(const QString& url, const QString& worldFolderName) {
    m_installBtn->setEnabled(false);
    m_statusLabel->setText(tr("Downloading %1...").arg(worldFolderName));
    QNetworkRequest req{QUrl(url)};
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, worldFolderName]() {
        reply->deleteLater();
        m_installBtn->setEnabled(true);
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        QTemporaryDir tempDir;
        if (!tempDir.isValid()) return;
        QString zipPath = tempDir.filePath("world.zip");
        QFile f(zipPath);
        if (!f.open(QIODevice::WriteOnly)) return;
        f.write(reply->readAll());
        f.close();
        QString extractDir = tempDir.filePath("extracted");
        if (!MMCZip::extractDir(zipPath, extractDir)) { m_statusLabel->setText(tr("Failed to extract zip")); return; }
        QString srcDir;
        QDirIterator it(extractDir, QStringList() << "level.dat", QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) { it.next(); srcDir = QFileInfo(it.filePath()).absolutePath(); }
        else { m_statusLabel->setText(tr("No level.dat found in zip")); return; }
        QString savesDir = FS::PathCombine(m_instance->gameRoot(), "saves");
        FS::ensureFolderPathExists(savesDir);
        QString name = FS::RemoveInvalidFilenameChars(worldFolderName, '_');
        if (name.isEmpty()) name = "World";
        QString destDir = FS::PathCombine(savesDir, name);
        int i = 1;
        while (QDir(destDir).exists()) destDir = FS::PathCombine(savesDir, QString("%1_%2").arg(name).arg(i++));
        if (FS::copy(srcDir, destDir)()) { m_statusLabel->setText(tr("Installed!")); QMessageBox::information(this, tr("World Installed"), tr("World '%1' installed!").arg(worldFolderName)); }
    });
}

WorldDownloadDialog::WorldDownloadDialog(BaseInstance* instance, QWidget* parent) : QDialog(parent), m_instance(instance) {
    setWindowTitle(tr("Download Worlds")); resize(860, 560);
    auto* layout = new QVBoxLayout(this); layout->addWidget(new PageContainer(this, QString(), this), 1);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, this); connect(box, &QDIalogButtonBox::rejected, this, &QDialogButtonBox::reject); layout->addWidget(box);
}

QList<BasePage*> WorldDownloadDialog::getPages() {
    return { new WorldSourcePage(WorldSourcePage::SourceType::Modrinth, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::CurseForge, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::PlanetMinecraft, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Discord, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Speedrunning, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Draftout, m_instance, this) };
}
