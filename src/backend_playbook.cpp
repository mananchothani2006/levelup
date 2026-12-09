#include "backend.h"

#include <QDate>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

namespace {

struct PlaybookStateRow {
    bool pinned = false;
    bool muted = false;
    QString lastShownDate;
};

QStringList splitCsv(const QString &raw) {
    QStringList out;
    for (const QString &part : raw.split(',', Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty())
            out.append(trimmed);
    }
    return out;
}

bool matchesGuna(const QStringList &gunas, const QString &targetGuna) {
    if (targetGuna.isEmpty() || targetGuna.compare(QStringLiteral("any"), Qt::CaseInsensitive) == 0)
        return true;
    for (const QString &g : gunas) {
        if (g.compare(targetGuna, Qt::CaseInsensitive) == 0
            || g.compare(QStringLiteral("any"), Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

bool strictlyMatchesGuna(const QStringList &gunas, const QString &targetGuna) {
    if (targetGuna.isEmpty())
        return true;
    for (const QString &g : gunas) {
        if (g.compare(targetGuna, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

const QJsonArray &bundledPlaybookArray() {
    static const QJsonArray arr = []() {
        QFile f(QStringLiteral(":/lore/playbook.json"));
        if (!f.open(QIODevice::ReadOnly))
            return QJsonArray{};
        return QJsonDocument::fromJson(f.readAll()).array();
    }();
    return arr;
}

} // namespace

void Backend::reloadPlaybook() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    QMap<QString, PlaybookStateRow> stateMap;
    if (db.isOpen()) {
        QSqlQuery sq(db);
        if (sq.exec(QStringLiteral("SELECT entry_id, pinned, muted, COALESCE(last_shown_date, '') FROM playbook_state"))) {
            while (sq.next()) {
                PlaybookStateRow row;
                row.pinned = sq.value(1).toInt() != 0;
                row.muted = sq.value(2).toInt() != 0;
                row.lastShownDate = sq.value(3).toString();
                stateMap.insert(sq.value(0).toString(), row);
            }
        }
    }

    QVariantList entries;

    // 1. User-authored entries from SQLite
    if (db.isOpen()) {
        QSqlQuery uq(db);
        if (uq.exec(QStringLiteral(
                "SELECT id, kind, title, body, COALESCE(source, 'Personal'), COALESCE(gunas, 'any'), "
                "COALESCE(tags, ''), COALESCE(quick_action_type, ''), COALESCE(quick_action_minutes, 0), "
                "COALESCE(quick_action_template, '') "
                "FROM playbook_entries ORDER BY created_at DESC, id DESC"))) {
            while (uq.next()) {
                const QString id = uq.value(0).toString();
                const PlaybookStateRow st = stateMap.value(id);
                QVariantMap m;
                m["id"] = id;
                m["kind"] = uq.value(1).toString();
                m["title"] = uq.value(2).toString();
                m["body"] = uq.value(3).toString();
                m["source"] = uq.value(4).toString().isEmpty() ? QStringLiteral("Personal") : uq.value(4).toString();
                const QStringList gunas = splitCsv(uq.value(5).toString());
                m["gunas"] = gunas.isEmpty() ? QStringList{QStringLiteral("any")} : gunas;
                m["tags"] = splitCsv(uq.value(6).toString());
                m["quickActionType"] = uq.value(7).toString();
                m["quickActionMinutes"] = uq.value(8).toInt();
                m["quickActionTemplate"] = uq.value(9).toString();
                m["custom"] = true;
                m["pinned"] = st.pinned;
                m["muted"] = st.muted;
                m["lastShownDate"] = st.lastShownDate;
                entries.append(m);
            }
        }
    }

    // 2. Bundled seed entries from :/lore/playbook.json
    const QJsonArray &bundled = bundledPlaybookArray();
    for (const QJsonValue &val : bundled) {
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        const PlaybookStateRow st = stateMap.value(id);
        QVariantMap m;
        m["id"] = id;
        m["kind"] = obj.value(QStringLiteral("kind")).toString(QStringLiteral("idea"));
        m["title"] = obj.value(QStringLiteral("title")).toString();
        m["body"] = obj.value(QStringLiteral("body")).toString();
        m["source"] = obj.value(QStringLiteral("source")).toString();

        QStringList gunas;
        for (const QJsonValue &gv : obj.value(QStringLiteral("gunas")).toArray())
            gunas.append(gv.toString());
        if (gunas.isEmpty())
            gunas.append(QStringLiteral("any"));
        m["gunas"] = gunas;

        QStringList tags;
        for (const QJsonValue &tv : obj.value(QStringLiteral("tags")).toArray())
            tags.append(tv.toString());
        m["tags"] = tags;

        const QJsonObject qa = obj.value(QStringLiteral("quickAction")).toObject();
        m["quickActionType"] = qa.value(QStringLiteral("type")).toString();
        m["quickActionMinutes"] = qa.value(QStringLiteral("minutes")).toInt(0);
        m["quickActionTemplate"] = qa.value(QStringLiteral("template")).toString();

        m["custom"] = false;
        m["pinned"] = st.pinned;
        m["muted"] = st.muted;
        m["lastShownDate"] = st.lastShownDate;
        entries.append(m);
    }

    // Sort: pinned first, then unmuted before muted, preserving relative order
    std::stable_sort(entries.begin(), entries.end(), [](const QVariant &a, const QVariant &b) {
        const QVariantMap ma = a.toMap();
        const QVariantMap mb = b.toMap();
        const bool pa = ma.value(QStringLiteral("pinned")).toBool();
        const bool pb = mb.value(QStringLiteral("pinned")).toBool();
        if (pa != pb)
            return pa > pb;
        const bool muA = ma.value(QStringLiteral("muted")).toBool();
        const bool muB = mb.value(QStringLiteral("muted")).toBool();
        if (muA != muB)
            return !muA && muB;
        return false;
    });

    m_playbookEntries = entries;

    // Maintain active Tamas nudge tip (respects Mouna quiet mode)
    if (m_mounaEnabled) {
        m_tamasTip.clear();
    } else if (m_gunaState == QLatin1String("Tamas")) {
        const QString curId = m_tamasTip.value(QStringLiteral("id")).toString();
        QVariantMap refreshedCur;
        if (!curId.isEmpty()) {
            for (const QVariant &v : m_playbookEntries) {
                const QVariantMap em = v.toMap();
                if (em.value(QStringLiteral("id")).toString() == curId
                    && !em.value(QStringLiteral("muted")).toBool()) {
                    refreshedCur = em;
                    break;
                }
            }
        }
        if (!refreshedCur.isEmpty()) {
            m_tamasTip = refreshedCur;
        } else {
            m_tamasTip = randomPlaybookTip(QString(), QStringLiteral("Tamas"), QString());
        }
    } else {
        m_tamasTip.clear();
    }

    emit playbookChanged();
}

QVariantMap Backend::randomPlaybookTip(const QString &kind, const QString &guna, const QString &excludeId) {
    QList<QVariantMap> strictPool;
    QList<QVariantMap> fallbackPool;

    for (const QVariant &v : m_playbookEntries) {
        const QVariantMap em = v.toMap();
        if (em.value(QStringLiteral("muted")).toBool())
            continue;
        if (!kind.isEmpty() && em.value(QStringLiteral("kind")).toString() != kind)
            continue;
        const QString id = em.value(QStringLiteral("id")).toString();
        if (!excludeId.isEmpty() && id == excludeId)
            continue;

        const QStringList gunas = em.value(QStringLiteral("gunas")).toStringList();
        if (!guna.isEmpty()) {
            if (strictlyMatchesGuna(gunas, guna))
                strictPool.append(em);
            else if (matchesGuna(gunas, guna))
                fallbackPool.append(em);
        } else {
            strictPool.append(em);
        }
    }

    QList<QVariantMap> &pool = !strictPool.isEmpty() ? strictPool : fallbackPool;

    // If excludeId filtered out the only available entry, retry without excludeId
    if (pool.isEmpty() && !excludeId.isEmpty())
        return randomPlaybookTip(kind, guna, QString());

    if (pool.isEmpty())
        return {};

    // Prefer entries not shown today when possible
    const QString todayIso = QDate::currentDate().toString(Qt::ISODate);
    QList<QVariantMap> freshPool;
    for (const QVariantMap &em : pool) {
        if (em.value(QStringLiteral("lastShownDate")).toString() != todayIso)
            freshPool.append(em);
    }
    const QList<QVariantMap> &pickFrom = !freshPool.isEmpty() ? freshPool : pool;
    const int idx = QRandomGenerator::global()->bounded(pickFrom.size());
    return pickFrom.at(idx);
}

void Backend::shuffleTamasTip() {
    if (m_mounaEnabled) {
        m_tamasTip.clear();
        emit playbookChanged();
        return;
    }

    const QString curId = m_tamasTip.value(QStringLiteral("id")).toString();
    QVariantMap next = randomPlaybookTip(QString(), QStringLiteral("Tamas"), curId);
    if (next.isEmpty())
        return;

    m_tamasTip = next;

    // Record last_shown_date so subsequent shuffles rotate cleanly
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (db.isOpen()) {
        QSqlQuery q(db);
        q.prepare(QStringLiteral(
            "INSERT INTO playbook_state (entry_id, last_shown_date) VALUES (?, ?) "
            "ON CONFLICT(entry_id) DO UPDATE SET last_shown_date = excluded.last_shown_date"));
        q.addBindValue(next.value(QStringLiteral("id")).toString());
        q.addBindValue(QDate::currentDate().toString(Qt::ISODate));
        q.exec();
    }

    emit playbookChanged();
}

bool Backend::togglePinPlaybookEntry(const QString &entryId) {
    const QString id = entryId.trimmed();
    if (id.isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    bool curPinned = false;
    QSqlQuery sel(db);
    sel.prepare(QStringLiteral("SELECT pinned FROM playbook_state WHERE entry_id = ?"));
    sel.addBindValue(id);
    if (sel.exec() && sel.next())
        curPinned = sel.value(0).toInt() != 0;

    const int nextPinned = curPinned ? 0 : 1;
    QSqlQuery up(db);
    up.prepare(QStringLiteral(
        "INSERT INTO playbook_state (entry_id, pinned) VALUES (?, ?) "
        "ON CONFLICT(entry_id) DO UPDATE SET pinned = excluded.pinned"));
    up.addBindValue(id);
    up.addBindValue(nextPinned);
    if (!up.exec()) {
        setErrorMessage(tr("Could not update pin state: %1").arg(up.lastError().text()));
        return false;
    }

    reloadPlaybook();
    setStatusMessage(nextPinned ? tr("Pinned to Playbook") : tr("Unpinned from Playbook"));
    return true;
}

bool Backend::toggleMutePlaybookEntry(const QString &entryId) {
    const QString id = entryId.trimmed();
    if (id.isEmpty())
        return false;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    bool curMuted = false;
    QSqlQuery sel(db);
    sel.prepare(QStringLiteral("SELECT muted FROM playbook_state WHERE entry_id = ?"));
    sel.addBindValue(id);
    if (sel.exec() && sel.next())
        curMuted = sel.value(0).toInt() != 0;

    const int nextMuted = curMuted ? 0 : 1;
    QSqlQuery up(db);
    up.prepare(QStringLiteral(
        "INSERT INTO playbook_state (entry_id, muted) VALUES (?, ?) "
        "ON CONFLICT(entry_id) DO UPDATE SET muted = excluded.muted"));
    up.addBindValue(id);
    up.addBindValue(nextMuted);
    if (!up.exec()) {
        setErrorMessage(tr("Could not update mute state: %1").arg(up.lastError().text()));
        return false;
    }

    reloadPlaybook();
    setStatusMessage(nextMuted ? tr("Muted tip from random suggestions") : tr("Restored tip to suggestions"));
    return true;
}

bool Backend::addPlaybookEntry(const QString &kind,
                               const QString &title,
                               const QString &body,
                               const QString &source,
                               const QString &guna,
                               const QString &tags,
                               int quickDhyanaMins,
                               const QString &quickQuestTemplate) {
    const QString cleanTitle = title.trimmed();
    const QString cleanBody = body.trimmed();
    if (cleanTitle.isEmpty() || cleanBody.isEmpty()) {
        setErrorMessage(tr("Playbook entry needs both a title and text"));
        return false;
    }

    const QString cleanKind = (kind.trimmed().toLower() == QLatin1String("idea"))
        ? QStringLiteral("idea")
        : QStringLiteral("actionable");
    const QString cleanSource = source.trimmed().isEmpty() ? QStringLiteral("Personal") : source.trimmed();
    const QString cleanGuna = guna.trimmed().isEmpty() ? QStringLiteral("any") : guna.trimmed();
    const QString cleanTags = tags.trimmed();

    QString qaType;
    int qaMins = 0;
    QString qaTemplate;
    if (cleanKind == QLatin1String("actionable")) {
        if (quickDhyanaMins > 0) {
            qaType = QStringLiteral("dhyana");
            qaMins = qBound(1, quickDhyanaMins, 180);
        } else if (!quickQuestTemplate.trimmed().isEmpty()) {
            qaType = QStringLiteral("quest");
            qaTemplate = quickQuestTemplate.trimmed();
        }
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    const QString newId = QStringLiteral("user_") + QUuid::createUuid().toString(QUuid::Id128).left(12);
    QSqlQuery ins(db);
    ins.prepare(QStringLiteral(
        "INSERT INTO playbook_entries "
        "(id, kind, title, body, source, gunas, tags, quick_action_type, quick_action_minutes, quick_action_template) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    ins.addBindValue(newId);
    ins.addBindValue(cleanKind);
    ins.addBindValue(cleanTitle);
    ins.addBindValue(cleanBody);
    ins.addBindValue(cleanSource);
    ins.addBindValue(cleanGuna);
    ins.addBindValue(cleanTags);
    ins.addBindValue(qaType);
    ins.addBindValue(qaMins);
    ins.addBindValue(qaTemplate);
    if (!ins.exec()) {
        setErrorMessage(tr("Could not save Playbook entry: %1").arg(ins.lastError().text()));
        return false;
    }

    reloadPlaybook();
    setStatusMessage(tr("Added to Playbook: %1").arg(cleanTitle));
    return true;
}

bool Backend::deletePlaybookEntry(const QString &entryId) {
    const QString id = entryId.trimmed();
    if (!id.startsWith(QLatin1String("user_"))) {
        setErrorMessage(tr("Built-in entries cannot be deleted; mute them instead"));
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery del(db);
    del.prepare(QStringLiteral("DELETE FROM playbook_entries WHERE id = ?"));
    del.addBindValue(id);
    if (!del.exec() || del.numRowsAffected() == 0) {
        setErrorMessage(tr("Playbook entry not found"));
        return false;
    }

    QSqlQuery delState(db);
    delState.prepare(QStringLiteral("DELETE FROM playbook_state WHERE entry_id = ?"));
    delState.addBindValue(id);
    delState.exec();

    reloadPlaybook();
    setStatusMessage(tr("Deleted Playbook entry"));
    return true;
}

bool Backend::applyPlaybookQuickAction(const QString &entryId) {
    QVariantMap found;
    for (const QVariant &v : m_playbookEntries) {
        const QVariantMap em = v.toMap();
        if (em.value(QStringLiteral("id")).toString() == entryId) {
            found = em;
            break;
        }
    }
    if (found.isEmpty())
        return false;

    const QString qaType = found.value(QStringLiteral("quickActionType")).toString();
    const QString title = found.value(QStringLiteral("title")).toString();
    if (qaType == QLatin1String("dhyana")) {
        const int mins = found.value(QStringLiteral("quickActionMinutes")).toInt();
        if (mins <= 0)
            return false;
        int taskId = -1;
        if (m_selectedIndex >= 0 && m_selectedIndex < m_tasks.size())
            taskId = m_tasks.at(m_selectedIndex).toMap().value(QStringLiteral("id"), -1).toInt();
        if (startScreenSession(QStringLiteral("timed"), mins, taskId)) {
            setStatusMessage(tr("Playbook: started %1m Dhyana (%2)").arg(mins).arg(title));
            return true;
        }
        return false;
    }
    if (qaType == QLatin1String("quest")) {
        const QString tmpl = found.value(QStringLiteral("quickActionTemplate")).toString();
        if (tmpl.isEmpty())
            return false;
        if (addTask(tmpl)) {
            setStatusMessage(tr("Playbook: added activation quest (%1)").arg(title));
            return true;
        }
        return false;
    }
    return false;
}
