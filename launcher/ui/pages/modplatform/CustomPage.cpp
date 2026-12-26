void CustomPage::filterChanged()
{
    QStringList out;
    if (ui->alphaFilter->isChecked())
        out << "(alpha|old_alpha)";
    if (ui->betaFilter->isChecked())
        out << "(beta|old_beta)";
    if (ui->snapshotFilter->isChecked())
        out << "(snapshot)";
    if (ui->releaseFilter->isChecked())
        out << "(release)";
    if (ui->experimentsFilter->isChecked())
        out << "(experiment)";
    if (ui->betacraftFilter->isChecked())
        out << "(betacraft|old_alpha|old_beta)";
    if (ui->omniarchiveFilter->isChecked())
        out << "(omniarchive|old_alpha|old_beta)";
    if (ui->aprilFoolsFilter->isChecked())
        out << "(april-fools)";

    const QString regexp = out.isEmpty() ? QStringLiteral("^$") : QString("^(%1)$").arg(out.join('|'));
    ui->versionList->setFilter(BaseVersionList::TypeRole, Filters::regexp(QRegularExpression(regexp)));

    const QString search = ui->versionSearchEdit->text().trimmed();
    const QString aprilFoolsPattern =
        "15w14a|1\\.RV-Pre1|3D Shareware v1\\.34|20w14infinite|20w14~|22w13oneblockatatime|23w13a_or_b|24w14potato|25w14craftmine";

    QString versionRegex;
    if (!ui->aprilFoolsFilter->isChecked() && !search.isEmpty()) {
        versionRegex = QString("^(?!(%1)$).*%2").arg(aprilFoolsPattern, QRegularExpression::escape(search));
    } else if (!ui->aprilFoolsFilter->isChecked()) {
        versionRegex = QString("^(?!(%1)$).*$").arg(aprilFoolsPattern);
    } else if (!search.isEmpty()) {
        versionRegex = QRegularExpression::escape(search);
    }

    ui->versionList->setFilter(BaseVersionList::VersionRole,
                               Filters::regexp(QRegularExpression(versionRegex, QRegularExpression::CaseInsensitiveOption)));
}

static QString normalizeWikiPageTitle(const QString& rawVer)
{
    QString clean = rawVer.trimmed();
    clean.remove("-lwjgl3", Qt::CaseInsensitive);
    clean.remove(QRegularExpression("^omni[-_]", QRegularExpression::CaseInsensitiveOption));
    clean.remove(QRegularExpression("^betacraft[-_]", QRegularExpression::CaseInsensitiveOption));

    if (clean.startsWith("inf-"))
        return "Java_Edition_Infdev_" + clean.mid(4);
    if (clean.startsWith("in-"))
        return "Java_Edition_Indev_" + clean.mid(3);
    if (clean.startsWith("rd-"))
        return "Java_Edition_pre-Classic_" + clean;
    if (clean.startsWith("c0."))
        return "Java_Edition_Classic_" + clean.mid(1);
    if (clean.startsWith('a') && clean.size() > 1 && clean[1].isDigit())
        return "Java_Edition_Alpha_v" + clean.mid(1);
    if (clean.startsWith('b') && clean.size() > 1 && clean[1].isDigit())
        return "Java_Edition_Beta_" + clean.mid(1);
    return "Java_Edition_" + clean;
}

void CustomPage::openOfficialChangelog()
{
    if (!m_selectedVersion)
        return;
    const QString ver = m_selectedVersion->descriptor();
    const QString type = m_selectedVersion->typeString();
    const QString wikiPage = normalizeWikiPageTitle(ver);
    const QString hostWiki = QStringLiteral("https://") + QStringLiteral("minecraft.wiki");
    const QString omniCatalog = QStringLiteral("https://") + QStringLiteral("omniarchive.net") + QStringLiteral("/index.html");

    const bool isArchive = (type == "omniarchive" || type == "betacraft" || type == "old_alpha" || type == "old_beta" ||
                            ver.contains("omni", Qt::CaseInsensitive) || ver.contains("betacraft", Qt::CaseInsensitive) ||
                            ver.contains("-lwjgl3", Qt::CaseInsensitive) || ver.startsWith("inf-") || ver.startsWith("in-") ||
                            ver.startsWith("rd-") || ver.startsWith("c0.") || ver.startsWith("a1.") || ver.startsWith("b1."));
    if (isArchive) {
        DesktopServices::openUrl(QUrl(omniCatalog));
        return;
    }

    DesktopServices::openUrl(QUrl(hostWiki + "/w/" + wikiPage));
}

void CustomPage::openInternalChangelog()
{
    if (!m_selectedVersion)
        return;

    const QString ver = m_selectedVersion->descriptor();
    const QString type = m_selectedVersion->typeString();
    const QString wikiPage = normalizeWikiPageTitle(ver);
    const QString omniUrl = QStringLiteral("https://") + QStringLiteral("omniarchive.net") + QStringLiteral("/index.html");
    const QString hostWiki = QStringLiteral("https://") + QStringLiteral("minecraft.wiki");
    const QString wikiUrl = hostWiki + "/w/" + wikiPage;

    auto* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("Подробный ченджлог — Minecraft %1").arg(ver));
    dlg->resize(820, 620);

    auto* layout = new QVBoxLayout(dlg);
    auto* browser = new QTextBrowser(dlg);
    browser->setOpenExternalLinks(true);
    browser->setHtml(QString::fromUtf8(R"(<h3>Minecraft %1</h3><p><b>Тип:</b> %2 | <a href="%3">Открыть на Minecraft Wiki</a> | <a href="%4">Каталог Omniarchive</a></p><p>Загрузка полного списка изменений с Minecraft Wiki...</p>)")
                         .arg(ver, type, wikiUrl, omniUrl));
    layout->addWidget(browser);

    auto* nam = new QNetworkAccessManager(dlg);

    auto renderHtml = [browser, ver, type, omniUrl, hostWiki](const QString& finalPageTitle, QString htmlText) {
        const QString actualWikiUrl = hostWiki + "/w/" + finalPageTitle;
        htmlText.remove(QRegularExpression(R"(<table[^>]*class="[^"]*infobox[^"]*"[^>]*>.*?</table>)",
                                           QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption));
        htmlText.remove(QRegularExpression(R"(<div[^>]*class="[^"]*navbox[^"]*"[^>]*>.*?</div>)",
                                           QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption));
        htmlText.replace(QStringLiteral("href=\"/w/"), QString("href=\"%1/w/").arg(hostWiki));
        htmlText.replace(QStringLiteral("href=\"/wiki/"), QString("href=\"%1/wiki/").arg(hostWiki));

        const QString header = QString::fromUtf8(R"(
            <style>
                body { font-family: sans-serif; line-height: 1.45; }
                h2, h3, h4 { margin-top: 14px; margin-bottom: 6px; }
                ul { margin-top: 4px; margin-bottom: 8px; }
                li { margin-bottom: 3px; }
                img { display: none; }
            </style>
            <h2>Minecraft %1 (%2)</h2>
            <p><a href="%3">Открыть статью (%4) на Minecraft Wiki</a> | <a href="%5">Каталог Omniarchive</a></p>
            <hr/>
        )").arg(ver, type, actualWikiUrl, finalPageTitle, omniUrl);

        browser->setHtml(header + htmlText);
    };

        auto fetchPage = [this, dlg, nam, browser, ver, type, wikiUrl, omniUrl, hostWiki, renderHtml](const QString& pageToLoad, bool allowFallbackSearch) {
        const QString encodedPage = QString::fromUtf8(QUrl::toPercentEncoding(pageToLoad));
        const QUrl apiUrl(hostWiki + "/api.php?action=parse&page=" + encodedPage + "&prop=text&disableeditsection=1&redirects=1&format=json");
        QNetworkRequest req(apiUrl);
        req.setHeader(QNetworkRequest::UserAgentHeader, "BetterPrismLauncher/1.1");
        auto* reply = nam->get(req);

        QObject::connect(reply, &QNetworkReply::finished, dlg, [this, dlg, nam, reply, browser, ver, type, wikiUrl, omniUrl, hostWiki, pageToLoad, allowFallbackSearch, renderHtml]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                browser->setHtml(QString::fromUtf8(R"(<h3>Minecraft %1</h3><p>Ошибка сети: %2</p><p><a href="%3">Открыть Minecraft Wiki</a> | <a href="%4">Каталог Omniarchive</a></p>)")
                                     .arg(ver, reply->errorString().toHtmlEscaped(), wikiUrl, omniUrl));
                return;
            }
            const auto doc = QJsonDocument::fromJson(reply->readAll());
            const auto obj = doc.object();
            const QString htmlText = obj["parse"].toObject()["text"].toObject()["*"].toString();
            const QString resolvedTitle = obj["parse"].toObject()["title"].toString().replace(' ', '_');

            if (!htmlText.isEmpty()) {
                renderHtml(resolvedTitle.isEmpty() ? pageToLoad : resolvedTitle, htmlText);
                return;
            }

            if (allowFallbackSearch) {
                QString searchTerm = ver;
                searchTerm.remove("-lwjgl3", Qt::CaseInsensitive);
                const QString encSearch = QString::fromUtf8(QUrl::toPercentEncoding("Java Edition " + searchTerm));
                const QUrl searchUrl(hostWiki + "/api.php?action=query&list=search&srsearch=" + encSearch + "&srlimit=1&format=json");
                QNetworkRequest sReq(searchUrl);
                sReq.setHeader(QNetworkRequest::UserAgentHeader, "BetterPrismLauncher/1.1");
                auto* sReply = nam->get(sReq);

             QObject::connect(sReply, &QNetworkReply::finished, dlg, [dlg, nam, sReply, browser, ver, type, wikiUrl, omniUrl, hostWiki, renderHtml]() {
                    sReply->deleteLater();
                    const auto sDoc = QJsonDocument::fromJson(sReply->readAll());
                    const auto arr = sDoc.object()["query"].toObject()["search"].toArray();
                    if (!arr.isEmpty()) {
                        const QString foundTitle = arr[0].toObject()["title"].toString().replace(' ', '_');
                        if (!foundTitle.isEmpty()) {
                            const QString encFound = QString::fromUtf8(QUrl::toPercentEncoding(foundTitle));
                            const QUrl pUrl(hostWiki + "/api.php?action=parse&page=" + encFound + "&prop=text&disableeditsection=1&redirects=1&format=json");
                            QNetworkRequest pReq(pUrl);
                            pReq.setHeader(QNetworkRequest::UserAgentHeader, "BetterPrismLauncher/1.1");
                            auto* pReply = nam->get(pReq);
QObject::connect(pReply, &QNetworkReply::finished, dlg, [pReply, browser, ver, type, wikiUrl, omniUrl, foundTitle, renderHtml]() {
pReply->deleteLater();
const auto pDoc = QJsonDocument::fromJson(pReply->readAll());
const QString pHtml = pDoc.object()["parse"].toObject()["text"].toObject()["*"].toString();
if (!pHtml.isEmpty()) {
renderHtml(foundTitle, pHtml);
return;
}
browser->setHtml(QString::fromUtf8(R"(<h2>Minecraft %1 (%2)</h2><p>Статья не найдена на Wiki.</p><p><a href="%3">Открыть Minecraft Wiki</a> | <a href="%4">Каталог Omniarchive</a></p>)")
.arg(ver, type, wikiUrl, omniUrl));
});
return;
}
}
browser->setHtml(QString::fromUtf8(R"(<h2>Minecraft %1 (%2)</h2><p>Отдельная страница ченджлога не найдена.</p><p><a href="%3">Открыть Minecraft Wiki</a> | <a href="%4">Каталог Omniarchive</a></p>)")
.arg(ver, type, wikiUrl, omniUrl));
});
}
});
};
fetchPage(wikiPage, true);
dlg->show();
}







