#include <QProcess>
#include <QFileSystemWatcher>
#include <QStandardPaths>
#include <QDateTime>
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
#include <QStyledItemDelegate>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QScrollBar>
#include <QTimer>

class WorldCardDelegate : public QStyledItemDelegate {
public:
    explicit WorldCardDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}
    QSize sizeHint(const QStyleOptionViewItem& opt, const QModelIndex&) const override {
        return QSize(opt.rect.width(), 64);
    }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        p->save();
        if (opt.state & QStyle::State_Selected) p->fillRect(opt.rect, opt.palette.highlight());
        QRect iconRect(opt.rect.left() + 8, opt.rect.top() + 8, 48, 48);
        qvariant_cast<QIcon>(idx.data(Qt::DecorationRole)).paint(p, iconRect);
        QString title = idx.data(Qt::DisplayRole).toString();
        QString sub = idx.data(Qt::UserRole).toString();
        QFont tf = opt.font; tf.setBold(true); tf.setPointSize(tf.pointSize() + 1);
        p->setFont(tf);
        p->setPen((opt.state & QStyle::State_Selected) ? opt.palette.highlightedText().color() : opt.palette.text().color());
        QRect tr(iconRect.right() + 12, opt.rect.top() + 8, opt.rect.width() - 76, 24);
        p->drawText(tr, Qt::AlignLeft | Qt::AlignVCenter, title);
        p->setFont(opt.font);
        p->setPen((opt.state & QStyle::State_Selected) ? opt.palette.highlightedText().color() : opt.palette.placeholderText().color());
        QRect sr(iconRect.right() + 12, tr.bottom() + 2, opt.rect.width() - 76, 22);
        p->drawText(sr, Qt::AlignLeft | Qt::AlignTop, sub);
        p->restore();
    }
};

WorldSourcePage::WorldSourcePage(SourceType type, BaseInstance* instance, QWidget* parent)
    : QWidget(parent), m_type(type), m_instance(instance)
{
    auto* mainLayout = new QVBoxLayout(this);
    auto* topBar = new QHBoxLayout();
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(tr("Search worlds by name, author, tag or version...")); m_searchEdit->setClearButtonEnabled(true);
    m_categoryBox = new QComboBox(this);
    m_categoryBox->addItem(tr("All Servers"), "");
    if (m_type == SourceType::Discord) {
        m_categoryBox->addItem("Gauntlet TierList", "Gauntlet");
        m_categoryBox->addItem("Clutching TierList", "Clutching");
        m_categoryBox->addItem("Fruitbridging TierList", "Fruitbridging");
        m_categoryBox->addItem("Theo's Flock", "Theo");
    } else {
        m_categoryBox->hide();
    }
    auto* searchBtn = new QPushButton(tr("Search"), this);
    topBar->addWidget(m_searchEdit, 1);
    if (m_type != SourceType::CurseForge) {
        topBar->addWidget(m_categoryBox);
        auto *verFilter = new QComboBox(this);
        verFilter->setObjectName("verFilterBox");
        verFilter->addItem(tr("All Versions"), QString());
        for (const char *v : {"26.3", "26.2", "26.1.2", "1.21.11", "1.21.8", "1.21.4", "1.20.4", "1.20.1", "1.16.1", "1.14.4", "1.8.9", "Bedrock"}) {
            verFilter->addItem(v, v);
        }
        topBar->addWidget(verFilter);
        connect(verFilter, &QComboBox::currentIndexChanged, this, [this](int) { onNewSearch(); });

                auto *modeFilter = new QComboBox(this);
        modeFilter->setObjectName("modeFilterBox");
        modeFilter->addItem(tr("All Modes"), QString());
        modeFilter->addItem(tr("Singleplayer"), "Singleplayer");
        modeFilter->addItem(tr("Multiplayer"), "Multiplayer");
        topBar->addWidget(modeFilter);
        connect(modeFilter, &QComboBox::currentIndexChanged, this, [this](int) { onNewSearch(); });

        if (m_type == SourceType::MinecraftMaps) {
            auto *langFilter = new QComboBox(this);
            langFilter->setObjectName("langFilterBox");
            langFilter->addItem(tr("All Languages"), QString());
            for (const char *lg : {"English", "Russian", "Spanish", "German", "French", "Portuguese", "Chinese", "Japanese", "Korean", "Italian", "Polish"}) {
                langFilter->addItem(lg, lg);
            }
            topBar->addWidget(langFilter);
            connect(langFilter, &QComboBox::currentIndexChanged, this, [this](int) { onNewSearch(); });
        }
    }
    topBar->addWidget(searchBtn);
    mainLayout->addLayout(topBar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    auto* leftBox = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftBox);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    m_listWidget = new QListWidget(leftBox);
    m_listWidget->setItemDelegate(new WorldCardDelegate(m_listWidget));
    m_listWidget->setIconSize(QSize(48, 48));
    connect(m_listWidget->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int val) {
        if (m_type == SourceType::CurseForge && m_loadMoreBtn->isVisible() && this->m_loadMoreBtn->isEnabled() && val >= m_listWidget->verticalScrollBar()->maximum() - 2) onLoadMore();
    });
    m_loadMoreBtn = new QPushButton(tr("Load More Worlds..."), leftBox);
    m_loadMoreBtn->setVisible(m_type == SourceType::CurseForge);
    leftLayout->addWidget(m_listWidget, 1);
    leftLayout->addWidget(m_loadMoreBtn);

    m_descBrowser = new QTextBrowser(splitter);
    m_descBrowser->setOpenExternalLinks(true);
    m_descBrowser->setMinimumWidth(250);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setCollapsible(0, false);
    splitter->setCollapsible(1, false);
    splitter->setSizes({560, 380});
    mainLayout->addWidget(splitter, 1);

    auto* bottomBar = new QHBoxLayout();
    m_sortBox = new QComboBox(this);
    m_sortBox->addItem(tr("Sort by Popularity"), "2");
    m_sortBox->addItem(tr("Sort by Downloads"), "6");
    m_sortBox->addItem(tr("Sort by Last Updated"), "3");
    m_sortBox->addItem(tr("Sort by Name"), "4");
    m_sortBox->setVisible(true);

    m_statusLabel = new QLabel(tr("Ready"), this);
    m_versionBox = new QComboBox(this);
    m_versionBox->setMinimumWidth(180);
    m_installBtn = new QPushButton(tr("Install World"), this);
    m_installBtn->setEnabled(false);
    bottomBar->addWidget(m_sortBox);
    bottomBar->addWidget(m_statusLabel, 1);
    bottomBar->addWidget(m_versionBox);
    bottomBar->addWidget(m_installBtn);
    mainLayout->addLayout(bottomBar);

    connect(searchBtn, &QPushButton::clicked, this, &WorldSourcePage::onNewSearch);
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &WorldSourcePage::onNewSearch);
    auto *searchDebounce = new QTimer(this);
    searchDebounce->setSingleShot(true);
    searchDebounce->setInterval(300);
    connect(searchDebounce, &QTimer::timeout, this, &WorldSourcePage::onNewSearch);
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this, searchDebounce](const QString &txt) {
        if (m_type != SourceType::CurseForge) { onNewSearch(); return; }
        if (txt.trimmed().length() == 1) return;
        searchDebounce->start();
    });
    connect(m_categoryBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &WorldSourcePage::onNewSearch);
    connect(m_sortBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &WorldSourcePage::onNewSearch);
    connect(m_categoryBox, &QComboBox::currentIndexChanged, this, &WorldSourcePage::onNewSearch);
    connect(m_sortBox, &QComboBox::currentIndexChanged, this, &WorldSourcePage::onNewSearch);
    connect(m_loadMoreBtn, &QPushButton::clicked, this, &WorldSourcePage::onLoadMore);
    connect(m_listWidget, &QListWidget::currentRowChanged, this, &WorldSourcePage::onSelectionChanged);
    connect(m_installBtn, &QPushButton::clicked, this, &WorldSourcePage::onInstallClicked);

    onNewSearch();
}

QString WorldSourcePage::displayName() const {
    switch (m_type) {
        case SourceType::CurseForge: return "CurseForge";
        case SourceType::PlanetMinecraft: return "PlanetMinecraft";
        case SourceType::MinecraftMaps: return "MinecraftMaps";
        case SourceType::Discord: return "Discord";
        case SourceType::Speedrunning: return "Speedrunning";
        case SourceType::Draftout: return "Draftout";
    }
    return "Worlds";
}

QIcon WorldSourcePage::icon() const {
    switch (m_type) {
        case SourceType::CurseForge: return QIcon::fromTheme("flame");
        case SourceType::PlanetMinecraft: return QIcon::fromTheme("planetmc_worlds");
        case SourceType::MinecraftMaps: return QIcon::fromTheme("worlds");
        case SourceType::Discord: return QIcon::fromTheme("discord_worlds");
        case SourceType::Speedrunning: return QIcon::fromTheme("speedrun_worlds");
        case SourceType::Draftout: return QIcon::fromTheme("draftout_worlds");
    }
    return QIcon::fromTheme("worlds");
}

QString WorldSourcePage::id() const { return displayName().toLower(); }

void WorldSourcePage::fetchIcon(int row, const QString& rawUrl) {
    if (row < 0 || row >= m_listWidget->count()) return;
    QString url = rawUrl.trimmed();
        QString mHost = QString("minecraft") + "maps.com";
    if (url.startsWith("https://" + mHost) && !url.startsWith("https://" + mHost + "/")) {
        url.replace("https://" + mHost, "https://www." + mHost + "/");
    }

    if (url.isEmpty() || url == "https://minecraft.wiki") {
        m_listWidget->item(row)->setIcon(icon());
        return;
    }
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    if (url.contains("planetminecraft.com")) {
        req.setRawHeader("Referer", "https://planetminecraft.com");
    } else if (url.contains("minecraftmaps.com")) {
        req.setRawHeader("Referer", "https://minecraftmaps.com");
    }
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, row, url]() {
        reply->deleteLater();
        if (row >= m_listWidget->count()) return;
        QPixmap px;
        if (reply->error() == QNetworkReply::NoError && px.loadFromData(reply->readAll())) {
            m_listWidget->item(row)->setIcon(QIcon(px));
            m_descBrowser->document()->addResource(QTextDocument::ImageResource, QUrl(url), px);
            if (row == m_listWidget->currentRow()) onSelectionChanged();
        } else {
            m_listWidget->item(row)->setIcon(icon());
        }
    });
}
void WorldSourcePage::onNewSearch() {
    m_listWidget->clear();
    m_entries.clear();
    m_versionBox->clear();
    m_installBtn->setEnabled(false);
    m_cfOffset = 0;
    QString q = m_searchEdit->text().trimmed();
    QString base = QString("https://raw.") + "github" + "usercontent" + ".com";
    base += "/serafumsc/meta/main/worlds/";
    if (m_type == SourceType::CurseForge) searchCurseForge(q, 0);
    else if (m_type == SourceType::PlanetMinecraft) loadCustomJson(base + "planetminecraft.json");
    else if (m_type == SourceType::MinecraftMaps) loadCustomJson(base + "minecraftmaps.json");
    else if (m_type == SourceType::Discord) loadCustomJson(base + "discord.json");
    else if (m_type == SourceType::Speedrunning) loadCustomJson(base + "speedrun.json");
    else if (m_type == SourceType::Draftout) loadCustomJson(base + "draftout.json");
}

void WorldSourcePage::onLoadMore() {
    if (m_type == SourceType::CurseForge) searchCurseForge(m_searchEdit->text().trimmed(), m_cfOffset);
}




void WorldSourcePage::loadCustomJson(const QString& url) {
    QString query = m_searchEdit->text().trimmed();
    auto applyFilter = [this, query](const QByteArray& raw) {
        QJsonDocument doc = QJsonDocument::fromJson(raw);
        QJsonArray arr = doc.isObject() ? doc.object().value("worlds").toArray() : doc.array();

        QString selCat = m_categoryBox->currentData().toString();
        QStringList catList;
        QSet<QString> seenCats;

        m_entries.clear();
        m_listWidget->clear();

                struct SortableWorld {
            WorldEntry entry;
            int downloads = 0;
            double rating = 0.0;
            QString updatedAt;
        };
        QVector<SortableWorld> collected;

        auto *mf = findChild<QComboBox*>("modeFilterBox");
        QString selMode = mf ? mf->currentData().toString().trimmed() : QString();

        QStringList terms = query.trimmed().toLower().split(' ', Qt::SkipEmptyParts);
        for (const auto& v : arr) {
            QJsonObject o = v.toObject();
            QString cat = o.value("category").toString().trimmed();
            QStringList itemCats;
            if (!cat.isEmpty()) itemCats.append(cat);
            for (const auto& cVal : o.value("categories").toArray()) {
                QString sc = cVal.toString().trimmed();
                if (!sc.isEmpty() && !itemCats.contains(sc, Qt::CaseInsensitive)) itemCats.append(sc);
            }
            for (const QString& c : itemCats) {
                if (!seenCats.contains(c)) {
                    seenCats.insert(c);
                    catList.append(c);
                }
            }
            if (!selCat.isEmpty()) {
                bool catOk = false;
                for (const QString& c : itemCats) {
                    if (c.compare(selCat, Qt::CaseInsensitive) == 0) { catOk = true; break; }
                }
                if (!catOk) continue;
            }

            if (!selMode.isEmpty()) {
                QString pm = o.value("play_mode").toString().trimmed();
                QStringList tagList;
                for (const auto& t : o.value("tags").toArray()) tagList.append(t.toString());
                QString combined = (pm + " " + tagList.join(" ")).toLower();
                if (selMode == "Multiplayer") {
                    if (!combined.contains("multiplayer") && !combined.contains("co-op") && !combined.contains("coop") && !combined.contains("both") && !combined.contains("pvp")) continue;
                } else if (selMode == "Singleplayer") {
                    if (!pm.isEmpty() && !combined.contains("singleplayer") && !combined.contains("both")) continue;
                }
            }

            auto *vf = findChild<QComboBox*>("verFilterBox");
            QString selVer = vf ? vf->currentData().toString().trimmed() : QString();
            if (!selVer.isEmpty()) {
                QString mv = o.value("mc_version").toString().trimmed();
                bool isModernSel = selVer.startsWith("26.") || (selVer.startsWith("1.") && selVer.section('.', 1, 1).toInt() >= 8);
                bool verMatch = mv.contains(selVer, Qt::CaseInsensitive)
                    || (mv.compare("Latest", Qt::CaseInsensitive) == 0 && isModernSel)
                    || (mv.contains("1.21+") && isModernSel);
                if (!verMatch && mv.contains("1.8") && mv.contains("1.21") && selVer.startsWith("1.")) {
                    int minor = selVer.section('.', 1, 1).toInt();
                    if (minor >= 8 && minor <= 21) verMatch = true;
                }
                for (const auto& vv : o.value("versions").toArray()) {
                    if (vv.toObject().value("label").toString().contains(selVer, Qt::CaseInsensitive)) { verMatch = true; break; }
                }
                if (!verMatch) continue;
            }
            auto *lf = findChild<QComboBox*>("langFilterBox");
            QString selLang = lf ? lf->currentData().toString().trimmed() : QString();
            if (!selLang.isEmpty()) {
                QString langVal = o.value("language").toString("English").trimmed();
                if (langVal.compare(selLang, Qt::CaseInsensitive) != 0) continue;
            }

            auto fixRawUrl = [](QString u) {
                QString bad = QString("https://") + "github" + "https://usercontent.com";
                QString good = QString("https://raw.") + "github" + "https://usercontent.com";
                if (u.startsWith(bad)) {
                    u.replace(bad, good);
                }
                return u;
            };

            WorldEntry e;
            e.title = o.value("title").toString();
            e.author = o.value("author").toString();
            e.verifiedBy = o.value("verified_by").toString();
            e.mcVersion = o.value("mc_version").toString();
            e.category = itemCats.join(", ");
            e.summary = o.value("description").toString();
            e.description = o.value("description").toString();
            e.pageUrl = o.value("page_url").toString();
            e.iconUrl = o.value("image_url").toString();
            for (const auto& t : o.value("tags").toArray()) e.tags.append(t.toString());
            QString pmVal = o.value("play_mode").toString().trimmed();
            if (!pmVal.isEmpty() && !e.tags.contains(pmVal, Qt::CaseInsensitive)) e.tags.prepend(pmVal);

            QString directUrl = fixRawUrl(o.value("url").toString());
            QJsonArray verArr = o.value("versions").toArray();
            if (!verArr.isEmpty()) {
                for (const auto& vv : verArr) {
                    QJsonObject vo = vv.toObject();
                    e.versions.append({vo.value("label").toString(), fixRawUrl(vo.value("url").toString(directUrl))});
                }
            } else if (!e.mcVersion.isEmpty()) {
                QStringList parts = e.mcVersion.split(QRegularExpression("[,;/]+"), Qt::SkipEmptyParts);
                for (QString part : parts) {
                    part = part.trimmed();
                    if (!part.isEmpty()) e.versions.append({part, directUrl});
                }
            }
            if (e.versions.isEmpty() && !directUrl.isEmpty()) {
                e.versions.append({e.mcVersion.isEmpty() ? "Latest" : e.mcVersion, directUrl});
            }

            if (!terms.isEmpty()) {
                QString hay = (e.title + " " + e.author + " " + e.verifiedBy + " " + e.category + " " + e.mcVersion + " " + e.description + " " + e.tags.join(" ")).toLower();
                bool ok = true;
                for (const QString& term : terms) {
                    if (!hay.contains(term)) { ok = false; break; }
                }
                if (!ok) continue;
            }

            SortableWorld sw;
            sw.entry = e;
            sw.downloads = o.value("downloads").toInt(0);
            sw.rating = o.value("rating").toDouble(0.0);
            sw.updatedAt = o.value("updated_at").toString(o.value("date").toString());
            collected.append(sw);
        }

        QString sortMode = m_sortBox->currentData().toString();
        if (sortMode == "6") {
            std::sort(collected.begin(), collected.end(), [](const SortableWorld& a, const SortableWorld& b) { return a.downloads > b.downloads; });
        } else if (sortMode == "3") {
            std::sort(collected.begin(), collected.end(), [](const SortableWorld& a, const SortableWorld& b) { return a.updatedAt > b.updatedAt; });
        } else if (sortMode == "4") {
            std::sort(collected.begin(), collected.end(), [](const SortableWorld& a, const SortableWorld& b) { return a.entry.title.compare(b.entry.title, Qt::CaseInsensitive) < 0; });
        } else if (sortMode == "2") {
            std::sort(collected.begin(), collected.end(), [](const SortableWorld& a, const SortableWorld& b) {
                if (!qFuzzyCompare(a.rating, b.rating)) return a.rating > b.rating;
                return a.downloads > b.downloads;
            });
        }

        for (const auto& sw : collected) {
            const auto& e = sw.entry;
            m_entries.append(e);
            QString sub = e.category;
            if (!e.mcVersion.isEmpty()) sub += (sub.isEmpty() ? "" : " • ") + e.mcVersion;
            if (!e.author.isEmpty()) sub += " • by " + e.author;
            if (!e.verifiedBy.isEmpty()) sub += " (Verified: " + e.verifiedBy + ")";
            auto *item = new QListWidgetItem(e.title + (sub.isEmpty() ? "" : "\n" + sub));
            item->setIcon(icon());
            item->setData(Qt::UserRole, e.summary);
            m_listWidget->addItem(item);
            if (m_entries.size() <= 120) fetchIcon(m_entries.size() - 1, e.iconUrl);
        }

if (!catList.isEmpty()) {            QString curData = m_categoryBox->currentData().toString();
            m_categoryBox->blockSignals(true);
            m_categoryBox->clear();
            m_categoryBox->addItem(m_type == SourceType::Discord ? tr("All Servers") : tr("All Categories"), QString());
            std::sort(catList.begin(), catList.end());
            for (const QString& c : catList) m_categoryBox->addItem(c, c);
            int idx = m_categoryBox->findData(curData);
            m_categoryBox->setCurrentIndex(idx >= 0 ? idx : 0);
            m_categoryBox->blockSignals(false);
        }
        m_categoryBox->setVisible(m_categoryBox->count() > 1);
        m_descBrowser->setVisible(true);
        m_statusLabel->setText(tr("Found %1 worlds").arg(m_entries.size()));
        if (m_listWidget->count() > 0) {
            m_listWidget->setCurrentRow(0);
            onSelectionChanged();
        }
    };

    static QHash<QString, QByteArray> s_jsonCache;
    if (s_jsonCache.contains(url)) {
        applyFilter(s_jsonCache.value(url));
        return;
    }

    m_statusLabel->setText(tr("Loading catalog..."));
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("User-Agent", "PineconeMC/1.0");
    auto *reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, applyFilter]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_statusLabel->setText(tr("Failed to load catalog: %1").arg(reply->errorString()));
            return;
        }
        QByteArray raw = reply->readAll();
        s_jsonCache.insert(url, raw);
        applyFilter(raw);
    });
}

void WorldSourcePage::searchCurseForge(const QString& query, int offset) {
    m_statusLabel->setText(tr("Searching CurseForge..."));
    QUrl url("https://api.curseforge.com/v1/mods/search");
    QUrlQuery q; q.addQueryItem("gameId", "432"); q.addQueryItem("classId", "17");
    if (!query.isEmpty()) q.addQueryItem("searchFilter", query);
    q.addQueryItem("sortField", m_sortBox->currentData().toString()); q.addQueryItem("sortOrder", "desc");
    q.addQueryItem("pageSize", "50"); q.addQueryItem("index", QString::number(offset));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setRawHeader("x-api-key", APPLICATION->getFlameAPIKey().toUtf8());
    req.setRawHeader("Accept", "application/json");
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, offset, query]() { if (m_searchEdit->text().trimmed() != query) { reply->deleteLater(); return; }
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        auto doc = QJsonDocument::fromJson(reply->readAll()).object();
        auto data = doc.value("data").toArray();
        for (const auto& item : data) {
            auto obj = item.toObject();
            WorldEntry e; e.title = obj.value("name").toString(); e.summary = obj.value("summary").toString();
            e.description = e.summary; e.iconUrl = obj.value("logo").toObject().value("thumbnailUrl").toString();
            e.pageUrl = obj.value("links").toObject().value("websiteUrl").toString();
            auto authors = obj.value("authors").toArray();
            if (!authors.isEmpty()) e.author = authors.first().toObject().value("name").toString();
            for (const auto& f : obj.value("latestFiles").toArray()) {
                auto fo = f.toObject(); QString du = fo.value("downloadUrl").toString();
                if (!du.isEmpty()) e.versions.append(WorldVersionItem{fo.value("displayName").toString(), du});
            }
            if (!e.versions.isEmpty()) {
                int row = m_entries.size(); m_entries.append(e);
                auto* it = new QListWidgetItem(icon(), e.title, m_listWidget);
                it->setData(Qt::UserRole, e.summary); fetchIcon(row, e.iconUrl);
            }
        }
        m_cfOffset = offset + data.size();
        int total = doc.value("pagination").toObject().value("totalCount").toInt();
        m_loadMoreBtn->setVisible(m_cfOffset < total); 
        m_statusLabel->setText(tr("Loaded %1 of %2 worlds").arg(m_entries.size()).arg(total)); if (m_listWidget->count() > 0 && m_listWidget->currentRow() < 0) m_listWidget->setCurrentRow(0); onSelectionChanged();
    });
}

void WorldSourcePage::searchPlanetMinecraft(const QString& query) {
    m_statusLabel->setText(tr("Loading PlanetMinecraft feed..."));
    QNetworkRequest req{QUrl("https://planetminecraft.com")};
    req.setRawHeader("User-Agent", "Mozilla/5.0"); req.setRawHeader("Referer", req.url().toEncoded());
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, query]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        QString xml = QString::fromUtf8(reply->readAll());
        QRegularExpression re(QStringLiteral("<item>.*?<title><!\\[CDATA\\[(.*?)\\]\\]></title>.*?<link>(.*?)</link>.*?<description><!\\[CDATA\\[(.*?)\\]\\]></description>.*?</item>"), QRegularExpression::DotMatchesEverythingOption);
        auto it = re.globalMatch(xml); QString flt = query.toLower();
        while (it.hasNext()) {
            auto m = it.next();
            WorldEntry e; e.title = m.captured(1).trimmed(); e.pageUrl = m.captured(2).trimmed();
            QString descHtml = m.captured(3);
            QRegularExpression imgRe(QStringLiteral("src=\"([^\"]+)\""));
            auto im = imgRe.match(descHtml); if (im.hasMatch()) e.iconUrl = im.captured(1);
            e.summary = descHtml.remove(QRegularExpression(QStringLiteral("<[^>]*>"))).trimmed().left(160);
            e.description = e.summary; e.versions.append(WorldVersionItem{"Open on PlanetMinecraft.com", ""});
            if (!flt.isEmpty() && !e.title.toLower().contains(flt) && !e.summary.toLower().contains(flt)) continue;
            int row = m_entries.size(); m_entries.append(e);
            auto* item = new QListWidgetItem(icon(), e.title, m_listWidget);
            item->setData(Qt::UserRole, e.summary); fetchIcon(row, e.iconUrl);
        }
        m_statusLabel->setText(tr("Found %1 maps on PlanetMinecraft").arg(m_entries.size()));
    });
}

void WorldSourcePage::searchMinecraftMaps(const QString& query) {
    m_statusLabel->setText(tr("Searching MinecraftMaps.com..."));
    QUrl url("https://minecraftmaps.com");
    if (!query.isEmpty()) { url = QUrl("https://minecraftmaps.com"); QUrlQuery q; q.addQueryItem("option", "com_jdownloads"); q.addQueryItem("view", "search"); q.addQueryItem("searchword", query); url.setQuery(q); }
    QNetworkRequest req(url); req.setRawHeader("User-Agent", "Mozilla/5.0");
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        QString html = QString::fromUtf8(reply->readAll());
        QRegularExpression re(QStringLiteral("<a[^>]+href=\"(/[^\"]+maps/[^\"]+)\"[^>]*>([^<]{3,80})</a>"));
        auto it = re.globalMatch(html);
        while (it.hasNext()) {
            auto m = it.next(); QString href = m.captured(1); QString title = m.captured(2).trimmed();
            if (title.contains("Download") || title.contains("Maps")) continue;
            WorldEntry e; e.title = title; e.pageUrl = "https://minecraftmaps.com" + href;
            e.summary = "MinecraftMaps.com — " + e.pageUrl; e.description = e.summary;
            e.versions.append(WorldVersionItem{"Open on MinecraftMaps.com", ""});
            m_entries.append(e);
            auto* item = new QListWidgetItem(icon(), e.title, m_listWidget);
            item->setData(Qt::UserRole, e.summary);
        }
        m_statusLabel->setText(tr("Found %1 maps on MinecraftMaps").arg(m_entries.size()));
    });
}

void WorldSourcePage::onSelectionChanged() {
    if (m_descBrowser) m_descBrowser->setVisible(true);
    int row = m_listWidget->currentRow();
    m_versionBox->clear();
    if (row < 0 || row >= m_entries.size()) {
        m_installBtn->setEnabled(false);
        m_descBrowser->clear();
        return;
    }
    const auto& e = m_entries[row];
    for (const auto& v : e.versions) m_versionBox->addItem(v.label, v.downloadUrl);
    if (m_versionBox->count() == 0) m_versionBox->addItem(e.mcVersion.isEmpty() ? tr("Latest") : e.mcVersion, QString());
    m_installBtn->setEnabled(true);

    QString html = QString("<h3>%1</h3>").arg(e.title.toHtmlEscaped());
    QStringList meta;
    if (!e.category.isEmpty()) meta << QString("<b>Category:</b> %1").arg(e.category.toHtmlEscaped());
    if (!e.mcVersion.isEmpty()) meta << QString("<b>Version:</b> %1").arg(e.mcVersion.toHtmlEscaped());
    if (!e.author.isEmpty()) meta << QString("<b>Author:</b> %1").arg(e.author.toHtmlEscaped());
    if (!e.verifiedBy.isEmpty()) meta << QString("<b>Verified by:</b> %1").arg(e.verifiedBy.toHtmlEscaped());
    if (!meta.isEmpty()) html += QString("<p>%1</p>").arg(meta.join("<br>"));
    if (!e.tags.isEmpty()) html += QString("<p><b>Tags:</b> %1</p>").arg(e.tags.join(", ").toHtmlEscaped());
    QString body = !e.description.isEmpty() ? e.description : e.summary;
    if (!body.isEmpty()) html += QString("<hr><p>%1</p>").arg(body.toHtmlEscaped().replace("\n", "<br>"));
    if (!e.pageUrl.isEmpty()) html += QString("<p><a href=\"%1\">Open Source / Download Page</a></p>").arg(e.pageUrl.toHtmlEscaped());
    m_descBrowser->setHtml(html);
}

void WorldSourcePage::onInstallClicked() {
    int row = m_listWidget->currentRow();
    if (row < 0 || row >= m_entries.size()) return;
    auto e = m_entries[row];
    QString directUrl = m_versionBox->currentData().toString();
    if (!directUrl.isEmpty()) { installZipUrl(directUrl, e.title); return; }
    if (e.pageUrl.isEmpty()) return;
    m_statusLabel->setText(tr("Resolving direct download link..."));
    m_installBtn->setEnabled(false);

    QString probeUrl = e.pageUrl;
    bool isMM = false;
    QRegularExpression mmRx(QStringLiteral(R"(minecraftmaps\.com/(?:[^/]+/)?(\d+)-)"), QRegularExpression::CaseInsensitiveOption);
    auto mmMatch = mmRx.match(probeUrl);
    if (mmMatch.hasMatch()) {
        probeUrl = QString("https://minecraftmaps.com").arg(mmMatch.captured(1));
        isMM = true;
    } else if (probeUrl.contains("https://planetminecraft.com")) {
        if (!probeUrl.endsWith('/')) probeUrl += '/';
        probeUrl += "download/worldmap/file/";
    }

    QNetworkRequest req{QUrl(probeUrl)};
    req.setRawHeader("User-Agent", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36");
    req.setRawHeader("Accept", "application/json, text/html, application/zip, */*");
    if (isMM) {
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setRawHeader("Origin", "https://minecraftmaps.com");
        req.setRawHeader("Referer", e.pageUrl.toUtf8());
    } else if (probeUrl.contains("planetminecraft.com")) {
        QString ref = e.pageUrl;
        if (!ref.endsWith('/')) ref += '/';
        req.setRawHeader("Referer", (ref + "download/worldmap/").toUtf8());
    }
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto *reply = isMM ? APPLICATION->network()->post(req, QByteArray("{}")) : APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, e, isMM, probeUrl]() {
        reply->deleteLater();
        m_installBtn->setEnabled(true);
        QString ct = reply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
        QUrl finalUrl = reply->url();
        QByteArray raw = reply->readAll();

        if (reply->error() == QNetworkReply::NoError && (ct.contains("zip") || ct.contains("octet-stream") || finalUrl.toString().endsWith(".zip", Qt::CaseInsensitive))) {
            installZipUrl(finalUrl.toString(), e.title);
            return;
        }
        if (reply->error() == QNetworkReply::NoError && isMM) {
            QJsonDocument doc = QJsonDocument::fromJson(raw);
            if (doc.isObject()) {
                QJsonObject obj = doc.object();
                QString dl = obj.value("downloadUrl").toString(obj.value("url").toString(obj.value("download_url").toString(obj.value("link").toString())));
                if (!dl.isEmpty()) {
                    if (dl.startsWith('/')) dl = "https://minecraftmaps.com" + dl;
                    installZipUrl(dl, e.title);
                    return;
                }
            }
        }
        if (reply->error() == QNetworkReply::NoError) {
            QString content = QString::fromUtf8(raw);
            QRegularExpression rx(QStringLiteral(R"((?:href=|"downloadUrl":\s*|"url":\s*)['"]((?:https?://|/)[^'"]+(?:\.zip|/api/download/|/download/worldmap/file|/download|mediafire\.com/file|drive\.google\.com|dropbox\.com)[^'"]*)['"])"), QRegularExpression::CaseInsensitiveOption);
            auto m = rx.match(content);
            if (m.hasMatch()) {
                QString found = m.captured(1);
                if (found.startsWith('/')) found = QUrl(e.pageUrl).resolved(QUrl(found)).toString();
                installZipUrl(found, e.title);
                return;
            }
        }
        m_statusLabel->setText(tr("Trying direct curl download..."));
        QString tmpZip = FS::PathCombine(QDir::tempPath(), QString("pmc_world_%1.zip").arg(QDateTime::currentMSecsSinceEpoch()));
        auto *proc = new QProcess(this);
        QString curlTarget = probeUrl;
        QStringList args = {"-sSL", "-A", "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36", "-e", e.pageUrl, "-o", tmpZip};
        if (isMM) {
            args << "-X" << "POST" << "-H" << "Content-Type: application/json" << "-H" << "Origin: https://minecraftmaps.com" << "-d" << "{}";
        }
        args << curlTarget;
        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc, tmpZip, e, isMM](int, QProcess::ExitStatus) {
            proc->deleteLater();
            QFile f(tmpZip);
            if (f.open(QIODevice::ReadOnly)) {
                QByteArray head = f.read(512);
                f.close();
                if (head.startsWith("PK\x03\x04")) {
                    installLocalZip(tmpZip, e.title);
                    QFile::remove(tmpZip);
                    return;
                }
                if (isMM && head.trimmed().startsWith('{')) {
                    QString dl; QFile f2(tmpZip); if (f2.open(QIODevice::ReadOnly)) { QJsonObject obj = QJsonDocument::fromJson(f2.readAll()).object(); f2.close(); dl = obj.value("downloadUrl").toString(obj.value("url").toString()); }
                    if (!dl.isEmpty()) {
                        if (dl.startsWith('/')) dl = "https://minecraftmaps.com" + dl;
                        auto *proc2 = new QProcess(this);
                        connect(proc2, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc2, tmpZip, e](int, QProcess::ExitStatus) {
                            proc2->deleteLater();
                            QFile f3(tmpZip);
                            if (f3.open(QIODevice::ReadOnly) && f3.read(4).startsWith("PK\x03\x04")) {
                                f3.close();
                                installLocalZip(tmpZip, e.title);
                                QFile::remove(tmpZip);
                                return;
                            }
                            f3.close(); QFile::remove(tmpZip);
                            #ifdef Q_OS_WIN
        m_statusLabel->setText(tr("Downloading in background via headless Edge..."));
        QString edgeDlDir = FS::PathCombine(QDir::tempPath(), QString("pmc_edge_%1").arg(QDateTime::currentMSecsSinceEpoch()));
        QDir().mkpath(edgeDlDir);
        QString edgeProfile = FS::PathCombine(edgeDlDir, "profile");
        QString targetPage = e.pageUrl;
        if (targetPage.contains("https://planetminecraft.com") && !targetPage.contains("/download/")) {
            if (!targetPage.endsWith('/')) targetPage += '/';
            targetPage += "download/worldmap/file/";
        }
        QString edgeExe = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe";
        if (!QFileInfo::exists(edgeExe)) edgeExe = "C:/Program Files/Microsoft/Edge/Application/msedge.exe";
        QString psCmd = QString("$p = Start-Process -FilePath '%1' -ArgumentList '--headless=new','--no-sandbox','--disable-gpu','--user-data-dir=%2','%3' -PassThru; "
                                "$end = (Get-Date).AddSeconds(25); "
                                "while ((Get-Date) -lt $end) { "
                                "  $z = Get-ChildItem -Path '%4' -Filter '*.zip' -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.Length -gt 1024 } | Select-Object -First 1; "
                                "  if ($z) { Start-Sleep -Milliseconds 600; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Write-Output $z.FullName; exit 0 }; "
                                "  Start-Sleep -Milliseconds 500 "
                                "}; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue")
                            .arg(edgeExe, edgeProfile, targetPage, QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
        auto *edgeProc = new QProcess(this);
        connect(edgeProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, edgeProc, edgeDlDir, e](int, QProcess::ExitStatus) {
            QString foundZip = QString::fromLocal8Bit(edgeProc->readAllStandardOutput()).trimmed();
            edgeProc->deleteLater();
            if (!foundZip.isEmpty() && QFileInfo::exists(foundZip)) {
                installLocalZip(foundZip, e.title);
                QFile::remove(foundZip);
            } else {
                m_statusLabel->setText(tr("Download blocked by site protection — try Open Source link in description."));
            }
            QDir(edgeDlDir).removeRecursively();
        });
        edgeProc->start("powershell", QStringList() << "-NoProfile" << "-WindowStyle" << "Hidden" << "-Command" << psCmd);
#else
        m_statusLabel->setText(tr("Site requires interactive verification — use Open Source link in description."));
#endif
                        });
                        QStringList a2; a2 << "-sSL" << "-A" << "Mozilla/5.0" << "-e" << e.pageUrl << "-o" << tmpZip << dl; proc2->start("curl", a2);
                        return;
                    }
                }
            }
            QFile::remove(tmpZip);

            // Auto-watch Downloads folder for 3 minutes when browser opens
            QString dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
            if (!dlDir.isEmpty()) {
                qint64 startMs = QDateTime::currentMSecsSinceEpoch();
                auto *watcher = new QFileSystemWatcher({dlDir}, this);
                auto *timer = new QTimer(this);
                timer->setInterval(1500);
                connect(timer, &QTimer::timeout, this, [this, watcher, timer, dlDir, startMs, e]() {
                    if (QDateTime::currentMSecsSinceEpoch() - startMs > 180000) {
                        timer->stop(); timer->deleteLater(); watcher->deleteLater();
                        return;
                    }
                    QDir d(dlDir);
                    for (const QFileInfo &fi : d.entryInfoList({"*.zip"}, QDir::Files, QDir::Time)) {
                        if (fi.lastModified().toMSecsSinceEpoch() >= startMs - 2000 && fi.size() > 1024) {
                            QFile testF(fi.absoluteFilePath());
                            if (testF.open(QIODevice::ReadOnly) && testF.read(4).startsWith("PK\x03\x04")) {
                                testF.close();
                                timer->stop(); timer->deleteLater(); watcher->deleteLater();
                                installLocalZip(fi.absoluteFilePath(), e.title);
                                return;
                            }
                        }
                    }
                });
                timer->start();
            }

            m_statusLabel->setText(tr("Browser opened — download the zip and launcher will auto-install it!"));
            QString openTarget = e.pageUrl;
            if (openTarget.contains("https://planetminecraft.com") && !openTarget.contains("/download/")) {
                if (!openTarget.endsWith('/')) openTarget += '/';
                openTarget += "download/worldmap/";
            }
            #ifdef Q_OS_WIN
        m_statusLabel->setText(tr("Downloading in background via headless Edge..."));
        QString edgeDlDir = FS::PathCombine(QDir::tempPath(), QString("pmc_edge_%1").arg(QDateTime::currentMSecsSinceEpoch()));
        QDir().mkpath(edgeDlDir);
        QString edgeProfile = FS::PathCombine(edgeDlDir, "profile");
        QString targetPage = e.pageUrl;
        if (targetPage.contains("https://planetminecraft.com") && !targetPage.contains("/download/")) {
            if (!targetPage.endsWith('/')) targetPage += '/';
            targetPage += "download/worldmap/file/";
        }
        QString edgeExe = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe";
        if (!QFileInfo::exists(edgeExe)) edgeExe = "C:/Program Files/Microsoft/Edge/Application/msedge.exe";
        dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        QString psCmd = QString("$p = Start-Process -FilePath '%1' -ArgumentList '--headless=new','--no-sandbox','--disable-gpu','--user-data-dir=%2','%3' -PassThru; $start = Get-Date; $end = $start.AddSeconds(25); while ((Get-Date) -lt $end) { $z = Get-ChildItem -Path '%4' -Filter '*.zip' -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -ge $start.AddSeconds(-2) -and $_.Length -gt 1024 } | Sort-Object LastWriteTime -Descending | Select-Object -First 1; if ($z) { Start-Sleep -Milliseconds 700; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Write-Output $z.FullName; exit 0 }; Start-Sleep -Milliseconds 500 }; Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue").arg(edgeExe, edgeProfile, targetPage, dlDir);
        auto *edgeProc = new QProcess(this);
        connect(edgeProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, edgeProc, edgeDlDir, e](int, QProcess::ExitStatus) {
            QString foundZip = QString::fromLocal8Bit(edgeProc->readAllStandardOutput()).trimmed();
            edgeProc->deleteLater();
            if (!foundZip.isEmpty() && QFileInfo::exists(foundZip)) { installLocalZip(foundZip, e.title); QFile::remove(foundZip); }
            else {
                m_statusLabel->setText(tr("Opening download page — save the zip and launcher will auto-install it!"));
                QString dlFolder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
                if (!dlFolder.isEmpty()) {
                    qint64 t0 = QDateTime::currentMSecsSinceEpoch();
                    auto *tmr = new QTimer(this);
                    tmr->setInterval(1500);
                    connect(tmr, &QTimer::timeout, this, [this, tmr, dlFolder, t0, e]() {
                        if (QDateTime::currentMSecsSinceEpoch() - t0 > 180000) { tmr->stop(); tmr->deleteLater(); return; }
                        for (const QFileInfo &fi : QDir(dlFolder).entryInfoList({"*.zip"}, QDir::Files, QDir::Time)) {
                            if (fi.lastModified().toMSecsSinceEpoch() >= t0 - 2000 && fi.size() > 1024) {
                                QFile f(fi.absoluteFilePath());
                                if (f.open(QIODevice::ReadOnly) && f.read(4).startsWith("PK\x03\x04")) {
                                    f.close(); tmr->stop(); tmr->deleteLater();
                                    installLocalZip(fi.absoluteFilePath(), e.title);
                                    return;
                                }
                            }
                        }
                    });
                    tmr->start();
                }
                QString openUrl = e.pageUrl;
                if (openUrl.contains("https://planetminecraft.com") && !openUrl.contains("/download/")) {
                    if (!openUrl.endsWith('/')) openUrl += '/';
                    openUrl += "download/worldmap/";
                }
                QDesktopServices::openUrl(QUrl(openUrl));
            }
            QDir(edgeDlDir).removeRecursively();
        });
        edgeProc->start("powershell", QStringList() << "-NoProfile" << "-WindowStyle" << "Hidden" << "-Command" << psCmd);
#else
        m_statusLabel->setText(tr("Use Open Source link in description."));
#endif
        });
        proc->start("curl", args);
    });
}

void WorldSourcePage::installLocalZip(const QString& zipPath, const QString& worldFolderName) {
    QTemporaryDir tmpDir;
    if (!tmpDir.isValid()) return;
    if (!MMCZip::extractDir(zipPath, tmpDir.path())) {
        m_statusLabel->setText(tr("Failed to extract world archive"));
        return;
    }
    QString srcDir = tmpDir.path();
    if (!QFileInfo::exists(FS::PathCombine(srcDir, "level.dat"))) {
        QDirIterator it(srcDir, {"level.dat"}, QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) { it.next(); srcDir = QFileInfo(it.filePath()).absolutePath(); }
        else { m_statusLabel->setText(tr("No level.dat found in zip")); return; }
    }
    QString savesDir = FS::PathCombine(m_instance->gameRoot(), "saves"); FS::ensureFolderPathExists(savesDir);
    QString name = FS::RemoveInvalidFilenameChars(worldFolderName, '_'); if (name.isEmpty()) name = "World";
    QString dstDir = FS::PathCombine(savesDir, name); int i = 1; while (QDir(dstDir).exists()) dstDir = FS::PathCombine(savesDir, QString("%1_%2").arg(name).arg(i++));
    if (FS::copy(srcDir, dstDir)()) {
        m_statusLabel->setText(tr("Installed!"));
        QMessageBox::information(this, tr("World Installed"), tr("World '%1' installed!").arg(worldFolderName));
    }
}

void WorldSourcePage::installZipUrl(const QString& url, const QString& worldFolderName) {
    m_installBtn->setEnabled(false); m_statusLabel->setText(tr("Downloading %1...").arg(worldFolderName));
    QNetworkRequest req{QUrl(url)}; req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = APPLICATION->network()->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, worldFolderName]() {
        reply->deleteLater(); m_installBtn->setEnabled(true);
        if (reply->error() != QNetworkReply::NoError) { m_statusLabel->setText(reply->errorString()); return; }
        QTemporaryDir tempDir; if (!tempDir.isValid()) return;
        QString zipPath = tempDir.filePath("world.zip"); QFile f(zipPath);
        if (!f.open(QIODevice::WriteOnly)) { return; }
        f.write(reply->readAll()); f.close();
        QString extractDir = tempDir.filePath("extracted");
        if (!MMCZip::extractDir(zipPath, extractDir)) { m_statusLabel->setText(tr("Failed to extract zip")); return; }
        QString srcDir; QDirIterator it(extractDir, QStringList() << "level.dat", QDir::Files, QDirIterator::Subdirectories);
        if (it.hasNext()) { it.next(); srcDir = QFileInfo(it.filePath()).absolutePath(); }
        else { m_statusLabel->setText(tr("No level.dat found in zip")); return; }
        QString savesDir = FS::PathCombine(m_instance->gameRoot(), "saves"); FS::ensureFolderPathExists(savesDir);
        QString name = FS::RemoveInvalidFilenameChars(worldFolderName, '_'); if (name.isEmpty()) name = "World";
        QString destDir = FS::PathCombine(savesDir, name); int i = 1; while (QDir(destDir).exists()) destDir = FS::PathCombine(savesDir, QString("%1_%2").arg(name).arg(i++));
        if (FS::copy(srcDir, destDir)()) { m_statusLabel->setText(tr("Installed!")); QMessageBox::information(this, tr("World Installed"), tr("World '%1' installed!").arg(worldFolderName)); }
    });
}

WorldDownloadDialog::WorldDownloadDialog(BaseInstance* instance, QWidget* parent) : QDialog(parent), m_instance(instance) {
    setWindowTitle(tr("Download Worlds")); resize(980, 640);
    auto* layout = new QVBoxLayout(this); layout->addWidget(new PageContainer(this, QString(), this), 1);
    auto* box = new QDialogButtonBox(QDialogButtonBox::Close, this); connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject); layout->addWidget(box);
}

QList<BasePage*> WorldDownloadDialog::getPages() {
    return { new WorldSourcePage(WorldSourcePage::SourceType::CurseForge, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::PlanetMinecraft, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::MinecraftMaps, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Discord, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Speedrunning, m_instance, this), new WorldSourcePage(WorldSourcePage::SourceType::Draftout, m_instance, this) };
}
