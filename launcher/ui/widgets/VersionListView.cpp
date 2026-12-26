// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://gnu.org>.
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://apache.org
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "VersionListView.h"
#include <QApplication>
#include <QDrag>
#include <QHeaderView>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QStyledItemDelegate>

#include "Application.h"
#include "settings/SettingsObject.h"

namespace {
QString formatVersionDisplay(const QString& raw, int mode)
{
    if (mode <= 0 || raw.isEmpty())
        return raw;

    const bool cap = (mode == 1);
    auto kw = [cap](const QString& titleCase) -> QString {
        return cap ? titleCase : titleCase.toLower();
    };

    QString res = raw;

    // 1. Старые эпохи (a1.2.6, b1.7.3, c0.30, inf-..., in-..., rd-...)
    if (res.startsWith("inf-")) {
        res = kw("Infdev") + " " + res.mid(4);
    } else if (res.startsWith("in-")) {
        res = kw("Indev") + " " + res.mid(3);
    } else if (res.startsWith("rd-")) {
        res = kw("Pre-Classic") + " " + res;
    } else if (res.startsWith("c0.")) {
        res = kw("Classic") + " " + res.mid(1);
    } else if (res.startsWith('a') && res.size() > 1 && res[1].isDigit()) {
        res = kw("Alpha") + " " + res.mid(1);
    } else if (res.startsWith('b') && res.size() > 1 && res[1].isDigit()) {
        res = kw("Beta") + " " + res.mid(1);
    }

    // 2. Экспериментальные снапшоты (1.18_experimental-snapshot-1 -> Experimental 1.18 (Snapshot 1))
    QRegularExpression expRx(R"(^(.+?)_experimental-snapshot-(\d+)(.*)$)", QRegularExpression::CaseInsensitiveOption);
    auto expMatch = expRx.match(res);
    if (expMatch.hasMatch()) {
        res = QString("%1 %2 (%3 %4)%5")
                  .arg(kw("Experimental"), expMatch.captured(1), kw("Snapshot"), expMatch.captured(2), expMatch.captured(3));
        return res;
    }
    if (res.contains("experimental", Qt::CaseInsensitive) && !res.startsWith("experimental", Qt::CaseInsensitive)) {
        res = kw("Experimental") + " " + res;
    }

    // 3. Пре-релизы и релиз-кандидаты (1.21.4-pre1 / 1.21.4-rc1)
    res.replace(QRegularExpression(R"(-pre(\d+))", QRegularExpression::CaseInsensitiveOption),
                QString(" %1 \\1").arg(kw("Pre-Release")));
    res.replace(QRegularExpression(R"(-rc(\d+))", QRegularExpression::CaseInsensitiveOption),
                QString(" %1 \\1").arg(kw("Release Candidate")));

    // 4. Снапшоты (24w14a или 26.1-snapshot-1)
    if (res.contains("-snapshot-", Qt::CaseInsensitive)) {
        res.replace(QRegularExpression(R"(-snapshot-(\d+))", QRegularExpression::CaseInsensitiveOption),
                    QString(" %1 \\1").arg(kw("Snapshot")));
    } else {
        QRegularExpression snapRx(R"(^\d{2}w\d{2}[a-z].*$)");
        if (snapRx.match(res).hasMatch()) {
            res = kw("Snapshot") + " " + res;
        }
    }

    return res;
}

class VersionFormatDelegate : public QStyledItemDelegate {
   public:
    using QStyledItemDelegate::QStyledItemDelegate;

   protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        if (index.column() == 0 && APPLICATION && APPLICATION->settings()) {
            const int mode = APPLICATION->settings()->get("VersionDisplayFormat", 0).toInt();
            if (mode > 0) {
                option->text = formatVersionDisplay(option->text, mode);
            }
        }
    }
};
}  // namespace

VersionListView::VersionListView(QWidget* parent) : QTreeView(parent)
{
    m_emptyString = tr("No versions are currently available.");
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setItemDelegateForColumn(0, new VersionFormatDelegate(this));
}

void VersionListView::rowsInserted(const QModelIndex& parent, int start, int end)
{
    m_itemCount += end - start + 1;
    updateEmptyViewPort();
    QTreeView::rowsInserted(parent, start, end);
}

void VersionListView::rowsAboutToBeRemoved(const QModelIndex& parent, int start, int end)
{
    m_itemCount -= end - start + 1;
    updateEmptyViewPort();
    QTreeView::rowsInserted(parent, start, end);
}

void VersionListView::setModel(QAbstractItemModel* model)
{
    m_itemCount = model->rowCount();
    updateEmptyViewPort();
    QTreeView::setModel(model);
}

void VersionListView::reset()
{
    if (model()) {
        m_itemCount = model()->rowCount();
    } else {
        m_itemCount = 0;
    }
    updateEmptyViewPort();
    QTreeView::reset();
}

void VersionListView::setEmptyString(QString emptyString)
{
    m_emptyString = emptyString;
    updateEmptyViewPort();
}

void VersionListView::setEmptyErrorString(QString emptyErrorString)
{
    m_emptyErrorString = emptyErrorString;
    updateEmptyViewPort();
}

void VersionListView::setEmptyMode(VersionListView::EmptyMode mode)
{
    m_emptyMode = mode;
    updateEmptyViewPort();
}

void VersionListView::updateEmptyViewPort()
{
#ifndef QT_NO_ACCESSIBILITY
    setAccessibleDescription(currentEmptyString());
#endif /* !QT_NO_ACCESSIBILITY */

    if (!m_itemCount) {
        viewport()->update();
    }
}

void VersionListView::paintEvent(QPaintEvent* event)
{
    if (m_itemCount) {
        QTreeView::paintEvent(event);
    } else {
        paintInfoLabel(event);
    }
}

QString VersionListView::currentEmptyString() const
{
    switch (m_emptyMode) {
        default:
        case VersionListView::String:
            return m_emptyString;
        case VersionListView::ErrorString:
            return m_emptyErrorString;
    }
}

void VersionListView::paintInfoLabel(QPaintEvent* event) const
{
    QString emptyString = currentEmptyString();

    // calculate the rect for the overlay
    QPainter painter(viewport());
    painter.setRenderHint(QPainter::Antialiasing, true);
    QFont font("sans", 20);
    font.setBold(true);

    QRect bounds = viewport()->geometry();
    bounds.moveTop(0);
    auto innerBounds = bounds;
    innerBounds.adjust(10, 10, -10, -10);

    QColor background = QApplication::palette().color(QPalette::WindowText);
    QColor foreground = QApplication::palette().color(QPalette::Base);
    foreground.setAlpha(190);
    painter.setFont(font);
    auto fontMetrics = painter.fontMetrics();
    auto textRect = fontMetrics.boundingRect(innerBounds, Qt::AlignHCenter | Qt::TextWordWrap, emptyString);
    textRect.moveCenter(bounds.center());

    auto wrapRect = textRect;
    wrapRect.adjust(-10, -10, 10, 10);

    // check if we are allowed to draw in our area
    if (!event->rect().intersects(wrapRect)) {
        return;
    }

    painter.setBrush(QBrush(background));
    painter.setPen(foreground);
    painter.drawRoundedRect(wrapRect, 5.0, 5.0);

    painter.setPen(foreground);
    painter.setFont(font);
    painter.drawText(textRect, Qt::AlignHCenter | Qt::TextWordWrap, emptyString);
}
