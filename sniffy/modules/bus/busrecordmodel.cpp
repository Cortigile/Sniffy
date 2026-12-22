#include "busrecordmodel.h"

#include <QCoreApplication>
#include <algorithm>
#include <tuple>

namespace {

constexpr int displayBytes = 48;
constexpr qint64 rowOverhead = 192;

int busIndex(quint8 bus)
{
    return (bus == BusWire::busI2c || bus == BusWire::busSpi) ? bus : 0;
}

QString hexLimited(const QByteArray &data)
{
    if (data.size() <= displayBytes)
        return BusWire::toHex(data);
    return BusWire::toHex(data.left(displayBytes)) + QStringLiteral(" \u2026 (%1 B)").arg(data.size());
}

QString spiWords(const QByteArray &data, quint8 width, bool preview)
{
    const int step = width > 8 ? 2 : 1;
    const int size = preview ? qMin(int(data.size()), displayBytes) : int(data.size());
    QStringList words;
    for (int i = 0; i < size; i += step)
        words.append(QString::fromLatin1(data.mid(i, step).toHex().toUpper()));
    if (size < data.size())
        words.append(QStringLiteral("\u2026"));
    return words.join(QLatin1Char(' '));
}

QString formatUs(quint64 us)
{
    return QStringLiteral("%1.%2").arg(us / 1000000u).arg(us % 1000000u, 6, 10, QLatin1Char('0'));
}

QString hex8(quint32 value)
{
    return QStringLiteral("0x%1").arg(value, 2, 16, QLatin1Char('0')).toUpper().replace(QLatin1String("0X"), QLatin1String("0x"));
}

QString hex16(quint32 value)
{
    return QStringLiteral("0x%1").arg(value, 4, 16, QLatin1Char('0')).toUpper().replace(QLatin1String("0X"), QLatin1String("0x"));
}

QList<int> nackIndexes(const BusWire::Record &record)
{
    QList<int> result;
    for (int i = 0; i < record.rx.size(); ++i) {
        const bool acked = i / 8 < record.ack.size() && (static_cast<quint8>(record.ack.at(i / 8)) & (1u << (i % 8)));
        if (!acked)
            result.append(i);
    }
    return result;
}

QString busKey(quint8 bus)
{
    switch (bus) {
    case BusWire::busI2c: return QStringLiteral("i2c");
    case BusWire::busSpi: return QStringLiteral("spi");
    default: return QStringLiteral("all");
    }
}

QString tr(const char *text)
{
    return QCoreApplication::translate("BusRecordModel", text);
}

} // namespace

bool BusRecordModel::Key::operator<(const Key &other) const
{
    return std::tie(epoch, time, cursor) < std::tie(other.epoch, other.time, other.cursor);
}

BusRecordModel::BusRecordModel(QObject *parent) : QAbstractTableModel(parent) {}

int BusRecordModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_visible.size();
}

int BusRecordModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant BusRecordModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case ColTime: return tr("MCU time (s)");
    case ColBus: return tr("Bus");
    case ColKind: return tr("Kind");
    case ColSeq: return tr("Seq");
    case ColTarget: return tr("Address / CS");
    case ColData: return tr("Data");
    case ColStatus: return tr("Status");
    case ColFlags: return tr("Flags / loss");
    default: return {};
    }
}

QVariant BusRecordModel::data(const QModelIndex &index, int role) const
{
    const Row *row = index.isValid() ? visibleRow(index.row()) : nullptr;
    if (!row)
        return {};
    if (role == SeverityRole)
        return row->severity;
    if (role == CursorRole)
        return QVariant::fromValue<qulonglong>(row->cursor);
    if (role == Qt::ToolTipRole)
        return details(*row);
    if (role == Qt::TextAlignmentRole && (index.column() == ColTime || index.column() == ColSeq))
        return QVariant(Qt::AlignRight | Qt::AlignVCenter);
    if (role != Qt::DisplayRole)
        return {};
    const bool record = row->type == RowType::Record;
    switch (index.column()) {
    case ColTime: return row->hasMcuTime ? formatUs(row->record.timeUs) : QStringLiteral("\u2014");
    case ColBus: return row->bus ? BusWire::busName(row->bus) : QStringLiteral("\u2014");
    case ColKind: return kindText(*row);
    case ColSeq: return record ? QString::number(row->record.seq) : QStringLiteral("\u2014");
    case ColTarget: return targetText(*row);
    case ColData: return dataText(*row);
    case ColStatus: {
        if (record && row->record.kind == BusWire::Kind::I2cSniff) {
            const QList<int> nacks = nackIndexes(row->record);
            if (nacks.isEmpty())
                return QStringLiteral("ACK");
            return nacks.first() == 0 && (row->record.flags & BusWire::FlagHasAddr)
                       ? QStringLiteral("NACK addr")
                       : QStringLiteral("NACK @%1").arg(nacks.first());
        }
        return row->status;
    }
    case ColFlags: {
        if (!record)
            return row->type == RowType::Note ? row->detail : QString();
        QStringList parts = BusWire::flagNames(row->record.flags);
        if (row->record.partialBits)
            parts.append(tr("+%1 bits").arg(row->record.partialBits));
        if (row->record.kind == BusWire::Kind::Marker)
            parts.append(tr("%1 x%2").arg(BusWire::markerReasonName(row->record.markerReason)).arg(row->record.markerCount));
        return parts.join(QLatin1Char(' '));
    }
    default: return {};
    }
}

void BusRecordModel::setLimits(int maxRows, qint64 maxBytes)
{
    m_maxRows = qMax(100, maxRows);
    m_maxBytes = qMax<qint64>(64 * 1024, maxBytes);
    evict();
    emit historyChanged();
}

void BusRecordModel::setFilter(Filter filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    rebuildVisible();
}

void BusRecordModel::beginEpoch(const QString &reason)
{
    ++m_hostEpoch;
    std::fill(std::begin(m_lastTime), std::end(m_lastTime), 0);
    m_latestTime = 0;
    if (!m_rows.empty())
        addNote(0, QStringLiteral("EPOCH"), reason, 1);
}

void BusRecordModel::addRecords(quint8 bus, const QList<BusWire::Record> &records)
{
    for (const BusWire::Record &record : records) {
        Row row;
        row.type = RowType::Record;
        row.bus = bus;
        row.hasMcuTime = true;
        quint64 &last = m_lastTime[busIndex(bus)];
        row.sortTime = qMax(record.timeUs, last);
        last = row.sortTime;
        m_latestTime = qMax(m_latestTime, row.sortTime);
        row.record = record;
        row.status = BusWire::recordStatusName(record.status);
        if (record.status != 0 || (record.flags & BusWire::FlagError))
            row.severity = 2;
        else if (record.kind == BusWire::Kind::Marker || (record.flags & (BusWire::FlagGap | BusWire::FlagUncertainAlign)))
            row.severity = 1;
        else if (record.kind == BusWire::Kind::I2cSniff && !nackIndexes(record).isEmpty())
            row.severity = 1;
        append(row);
    }
    if (!records.isEmpty())
        emit historyChanged();
}

void BusRecordModel::addManual(quint8 bus, const QString &title, const QString &target, const QByteArray &tx,
                               const QByteArray &rx, const QString &status, const QString &detail, int severity)
{
    Row row;
    row.type = RowType::Manual;
    row.bus = bus;
    row.sortTime = m_latestTime;
    row.title = title;
    row.target = target;
    row.tx = tx;
    row.rx = rx;
    row.status = status;
    row.detail = detail;
    row.severity = severity;
    append(row);
    emit historyChanged();
}

void BusRecordModel::addNote(quint8 bus, const QString &title, const QString &detail, int severity)
{
    Row row;
    row.type = RowType::Note;
    row.bus = bus;
    row.sortTime = m_latestTime;
    row.title = title;
    row.detail = detail;
    row.status = title;
    row.severity = severity;
    append(row);
    emit historyChanged();
}

void BusRecordModel::noteMcuTime(quint64 nowUs)
{
    m_latestTime = qMax(m_latestTime, nowUs);
}

void BusRecordModel::clearView()
{
    beginResetModel();
    m_cleared += m_rows.size();
    m_rows.clear();
    m_visible.clear();
    m_bytes = 0;
    endResetModel();
    emit historyChanged();
}

quint64 BusRecordModel::oldestCursor() const
{
    return m_rows.empty() ? m_nextCursor : m_rows.front().cursor;
}

const BusRecordModel::Row *BusRecordModel::rowForCursor(quint64 cursor) const
{
    if (m_rows.empty() || cursor < m_rows.front().cursor || cursor > m_rows.back().cursor)
        return nullptr;
    return &m_rows[cursor - m_rows.front().cursor];
}

const BusRecordModel::Row *BusRecordModel::visibleRow(int row) const
{
    if (row < 0 || row >= m_visible.size())
        return nullptr;
    return rowForCursor(m_visible.at(row).cursor);
}

BusRecordModel::Key BusRecordModel::keyOf(const Row &row)
{
    return {row.hostEpoch, row.sortTime, row.cursor};
}

bool BusRecordModel::accepts(const Row &row) const
{
    switch (m_filter) {
    case Filter::I2c: return row.bus == BusWire::busI2c || row.bus == 0;
    case Filter::Spi: return row.bus == BusWire::busSpi || row.bus == 0;
    default: return true;
    }
}

void BusRecordModel::append(Row row)
{
    row.cursor = m_nextCursor++;
    row.hostEpoch = m_hostEpoch;
    row.bytes = rowOverhead + row.tx.size() + row.rx.size() + row.record.tx.size() + row.record.rx.size()
                + row.record.ack.size() + 2 * (row.title.size() + row.target.size() + row.status.size() + row.detail.size());
    m_bytes += row.bytes;
    m_rows.push_back(row);
    if (accepts(row)) {
        const Key key = keyOf(row);
        const int pos = int(std::upper_bound(m_visible.begin(), m_visible.end(), key) - m_visible.begin());
        beginInsertRows(QModelIndex(), pos, pos);
        m_visible.insert(pos, key);
        endInsertRows();
    }
    evict();
}

void BusRecordModel::evict()
{
    while (m_rows.size() > 1 && (int(m_rows.size()) > m_maxRows || m_bytes > m_maxBytes)) {
        const Row &front = m_rows.front();
        if (accepts(front)) {
            const Key key = keyOf(front);
            const auto it = std::lower_bound(m_visible.begin(), m_visible.end(), key);
            if (it != m_visible.end() && it->cursor == front.cursor) {
                const int pos = int(it - m_visible.begin());
                beginRemoveRows(QModelIndex(), pos, pos);
                m_visible.remove(pos);
                endRemoveRows();
            }
        }
        m_bytes -= front.bytes;
        m_rows.pop_front();
        ++m_evicted;
    }
}

void BusRecordModel::rebuildVisible()
{
    beginResetModel();
    m_visible.clear();
    for (const Row &row : m_rows)
        if (accepts(row))
            m_visible.append(keyOf(row));
    std::sort(m_visible.begin(), m_visible.end());
    endResetModel();
}

QString BusRecordModel::kindText(const Row &row) const
{
    if (row.type == RowType::Manual)
        return tr("manual %1").arg(row.title.toLower());
    if (row.type == RowType::Note)
        return tr("note");
    switch (row.record.kind) {
    case BusWire::Kind::I2cPeriodic:
    case BusWire::Kind::SpiPeriodic:
        return tr("periodic");
    case BusWire::Kind::I2cSniff:
    case BusWire::Kind::SpiSniff:
        return tr("sniff");
    case BusWire::Kind::Marker:
        return tr("marker");
    }
    return {};
}

QString BusRecordModel::targetText(const Row &row) const
{
    if (row.type != RowType::Record)
        return row.target;
    const BusWire::Record &r = row.record;
    switch (r.kind) {
    case BusWire::Kind::I2cPeriodic:
        return r.regSize ? QStringLiteral("%1 R reg %2").arg(hex8(r.addr), r.regSize == 2 ? hex16(r.reg) : hex8(r.reg))
                         : QStringLiteral("%1 R").arg(hex8(r.addr));
    case BusWire::Kind::I2cSniff:
        if ((r.flags & BusWire::FlagHasAddr) && !r.rx.isEmpty()) {
            const quint8 raw = static_cast<quint8>(r.rx.at(0));
            if ((raw >> 1) < 0x08 || (raw >> 1) > 0x77)
                return tr("Reserved/raw %1").arg(hex8(raw));
            return QStringLiteral("%1 %2").arg(hex8(raw >> 1), (raw & 1) ? QStringLiteral("R") : QStringLiteral("W"));
        }
        return QStringLiteral("\u2014");
    case BusWire::Kind::SpiPeriodic:
        return QStringLiteral("CS%1").arg(r.cs);
    case BusWire::Kind::SpiSniff:
        return r.cs == BusWire::noChipSelect ? tr("no CS") : QStringLiteral("CS%1").arg(r.cs);
    case BusWire::Kind::Marker:
        return QStringLiteral("\u2014");
    }
    return {};
}

QString BusRecordModel::dataText(const Row &row) const
{
    if (row.type == RowType::Note)
        return row.title;
    if (row.type == RowType::Manual) {
        QStringList parts;
        if (!row.tx.isEmpty())
            parts.append(QStringLiteral("TX %1").arg(hexLimited(row.tx)));
        if (!row.rx.isEmpty())
            parts.append(QStringLiteral("RX %1").arg(hexLimited(row.rx)));
        if (parts.isEmpty())
            parts.append(row.detail);
        return parts.join(QStringLiteral("  "));
    }
    const BusWire::Record &r = row.record;
    switch (r.kind) {
    case BusWire::Kind::I2cPeriodic:
        return hexLimited(r.rx);
    case BusWire::Kind::I2cSniff:
        return hexLimited((r.flags & BusWire::FlagHasAddr) ? r.rx.mid(1) : r.rx);
    case BusWire::Kind::SpiPeriodic:
        return QStringLiteral("TX %1  RX %2").arg(hexLimited(r.tx), hexLimited(r.rx));
    case BusWire::Kind::SpiSniff:
        return tr("%1-bit MOSI %2  MISO %3").arg(r.wordBits)
            .arg(spiWords(r.tx, r.wordBits, true), spiWords(r.rx, r.wordBits, true));
    case BusWire::Kind::Marker:
        return r.markerReason == 1 ? tr("capture overrun: %1 lost").arg(r.markerCount) : tr("manual resync");
    }
    return {};
}

QString BusRecordModel::details(const Row &row) const
{
    QStringList lines;
    lines << tr("Cursor %1, connection epoch %2").arg(row.cursor).arg(row.hostEpoch);
    if (row.type == RowType::Note) {
        lines << tr("%1 note: %2").arg(row.bus ? BusWire::busName(row.bus) : tr("Instrument"), row.title);
        lines << row.detail;
        return lines.join(QLatin1Char('\n'));
    }
    if (row.type == RowType::Manual) {
        lines << tr("%1 manual %2 %3").arg(BusWire::busName(row.bus), row.title, row.target);
        lines << tr("Status: %1").arg(row.status);
        if (!row.tx.isEmpty())
            lines << tr("TX (%1 B): %2").arg(row.tx.size()).arg(BusWire::toHex(row.tx));
        if (!row.rx.isEmpty())
            lines << tr("RX (%1 B): %2").arg(row.rx.size()).arg(BusWire::toHex(row.rx));
        if (!row.detail.isEmpty())
            lines << row.detail;
        lines << tr("Manual results carry no MCU timestamp; the row is placed after the latest known MCU time.");
        return lines.join(QLatin1Char('\n'));
    }
    const BusWire::Record &r = row.record;
    lines << tr("%1 %2, MCU epoch %3, seq %4").arg(BusWire::busName(r.bus), BusWire::kindName(r.kind)).arg(r.epoch).arg(r.seq);
    lines << tr("MCU time: %1 us").arg(r.timeUs);
    if (r.kind == BusWire::Kind::I2cPeriodic || r.kind == BusWire::Kind::SpiPeriodic)
        lines << tr("Scheduled: %1 us (start lag %2 us), task revision %3")
                     .arg(r.scheduledUs).arg(qint64(r.timeUs - r.scheduledUs)).arg(r.revision);
    lines << tr("Status: %1   Flags: %2").arg(BusWire::recordStatusName(r.status), BusWire::flagNames(r.flags).join(QLatin1Char(' ')));
    switch (r.kind) {
    case BusWire::Kind::I2cPeriodic:
        lines << tr("Address %1, register width %2, register %3, length %4")
                     .arg(hex8(r.addr)).arg(r.regSize).arg(hex16(r.reg)).arg(r.length);
        lines << tr("Data (%1 B): %2").arg(r.rx.size()).arg(BusWire::toHex(r.rx));
        break;
    case BusWire::Kind::SpiPeriodic:
        lines << tr("CS%1").arg(r.cs);
        lines << tr("TX (%1 B): %2").arg(r.tx.size()).arg(BusWire::toHex(r.tx));
        lines << tr("RX (%1 B): %2").arg(r.rx.size()).arg(BusWire::toHex(r.rx));
        break;
    case BusWire::Kind::I2cSniff: {
        lines << tr("Transaction %1, %2").arg(r.sequenceId).arg(targetText(row));
        lines << tr("Bytes (%1): %2").arg(r.rx.size()).arg(BusWire::toHex(r.rx));
        QStringList acks;
        for (int i = 0; i < r.rx.size(); ++i) {
            const bool acked = i / 8 < r.ack.size() && (static_cast<quint8>(r.ack.at(i / 8)) & (1u << (i % 8)));
            acks << (acked ? QStringLiteral("A") : QStringLiteral("N"));
        }
        lines << tr("ACK bits: %1").arg(acks.join(QLatin1Char(' ')));
        if (r.flags & BusWire::FlagRestart)
            lines << tr("Phase begins with a repeated START.");
        if (r.partialBits)
            lines << tr("Partial trailing byte: %1 bits, value %2").arg(r.partialBits).arg(hex8(r.partialMosi));
        lines << tr("Duration: %1 us").arg(r.durationUs);
        break;
    }
    case BusWire::Kind::SpiSniff:
        lines << tr("Burst %1, %2").arg(r.sequenceId).arg(targetText(row));
        lines << tr("Word width: %1 bits").arg(r.wordBits);
        lines << tr("MOSI: %1").arg(spiWords(r.tx, r.wordBits, false));
        lines << tr("MISO: %1").arg(spiWords(r.rx, r.wordBits, false));
        if (r.partialBits)
            lines << tr("Partial trailing word: %1 bits, MOSI %2, MISO %3")
                         .arg(r.partialBits).arg(hex16(r.partialMosi), hex16(r.partialMiso));
        if (r.flags & BusWire::FlagUncertainAlign)
            lines << tr("Word alignment is uncertain (no CS reference at burst start).");
        lines << tr("Duration: %1 us").arg(r.durationUs);
        break;
    case BusWire::Kind::Marker:
        lines << tr("Marker %1, count %2").arg(BusWire::markerReasonName(r.markerReason)).arg(r.markerCount);
        break;
    }
    return lines.join(QLatin1Char('\n'));
}

QJsonObject BusRecordModel::rowToJson(const Row &row)
{
    QJsonObject out{{QStringLiteral("cursor"), double(row.cursor)},
                    {QStringLiteral("host_epoch"), double(row.hostEpoch)},
                    {QStringLiteral("bus"), busKey(row.bus)}};
    if (row.type == RowType::Note) {
        out[QStringLiteral("type")] = QStringLiteral("note");
        out[QStringLiteral("title")] = row.title;
        out[QStringLiteral("detail")] = row.detail;
        out[QStringLiteral("severity")] = row.severity;
        return out;
    }
    if (row.type == RowType::Manual) {
        out[QStringLiteral("type")] = QStringLiteral("manual");
        out[QStringLiteral("operation")] = row.title;
        out[QStringLiteral("target")] = row.target;
        out[QStringLiteral("status")] = row.status;
        out[QStringLiteral("tx_hex")] = QString::fromLatin1(row.tx.toHex());
        out[QStringLiteral("rx_hex")] = QString::fromLatin1(row.rx.toHex());
        if (!row.detail.isEmpty())
            out[QStringLiteral("detail")] = row.detail;
        return out;
    }
    const BusWire::Record &r = row.record;
    out[QStringLiteral("type")] = QStringLiteral("record");
    out[QStringLiteral("kind")] = BusWire::kindName(r.kind);
    out[QStringLiteral("mcu_epoch")] = double(r.epoch);
    out[QStringLiteral("seq")] = double(r.seq);
    out[QStringLiteral("t_us")] = QString::number(r.timeUs);
    out[QStringLiteral("status")] = BusWire::recordStatusName(r.status);
    QJsonArray flags;
    for (const QString &flag : BusWire::flagNames(r.flags))
        flags.append(flag);
    out[QStringLiteral("flags")] = flags;
    switch (r.kind) {
    case BusWire::Kind::I2cPeriodic:
        out[QStringLiteral("t_sched_us")] = QString::number(r.scheduledUs);
        out[QStringLiteral("rev")] = r.revision;
        out[QStringLiteral("addr")] = r.addr;
        out[QStringLiteral("reg_size")] = r.regSize;
        out[QStringLiteral("reg")] = r.reg;
        out[QStringLiteral("length")] = r.length;
        out[QStringLiteral("data_hex")] = QString::fromLatin1(r.rx.toHex());
        break;
    case BusWire::Kind::SpiPeriodic:
        out[QStringLiteral("t_sched_us")] = QString::number(r.scheduledUs);
        out[QStringLiteral("rev")] = r.revision;
        out[QStringLiteral("cs")] = r.cs;
        out[QStringLiteral("tx_hex")] = QString::fromLatin1(r.tx.toHex());
        out[QStringLiteral("rx_hex")] = QString::fromLatin1(r.rx.toHex());
        break;
    case BusWire::Kind::I2cSniff:
        out[QStringLiteral("txn_id")] = double(r.sequenceId);
        out[QStringLiteral("bytes_hex")] = QString::fromLatin1(r.rx.toHex());
        out[QStringLiteral("ack_hex")] = QString::fromLatin1(r.ack.toHex());
        out[QStringLiteral("partial_bits")] = r.partialBits;
        out[QStringLiteral("partial_value")] = r.partialMosi;
        out[QStringLiteral("duration_us")] = double(r.durationUs);
        break;
    case BusWire::Kind::SpiSniff:
        out[QStringLiteral("burst_id")] = double(r.sequenceId);
        out[QStringLiteral("word_bits")] = r.wordBits;
        out[QStringLiteral("cs")] = r.cs == BusWire::noChipSelect ? QJsonValue() : QJsonValue(r.cs);
        out[QStringLiteral("mosi_hex")] = QString::fromLatin1(r.tx.toHex());
        out[QStringLiteral("miso_hex")] = QString::fromLatin1(r.rx.toHex());
        out[QStringLiteral("partial_bits")] = r.partialBits;
        out[QStringLiteral("partial_mosi")] = r.partialMosi;
        out[QStringLiteral("partial_miso")] = r.partialMiso;
        out[QStringLiteral("duration_us")] = double(r.durationUs);
        break;
    case BusWire::Kind::Marker:
        out[QStringLiteral("reason")] = BusWire::markerReasonName(r.markerReason);
        out[QStringLiteral("count")] = double(r.markerCount);
        break;
    }
    return out;
}

QJsonObject BusRecordModel::page(quint64 afterCursor, int limit, quint8 busFilter, qint64 expectedHostEpoch) const
{
    limit = qBound(1, limit, 1000);
    const quint64 oldest = oldestCursor();
    const quint64 latest = latestCursor();
    QJsonArray rows;
    quint64 next = afterCursor;
    for (quint64 cursor = qMax(afterCursor + 1, oldest); cursor <= latest && rows.size() < limit; ++cursor) {
        next = cursor;
        const Row *row = rowForCursor(cursor);
        if (!row || (busFilter && row->bus != busFilter && row->bus != 0))
            continue;
        rows.append(rowToJson(*row));
    }
    return QJsonObject{{QStringLiteral("rows"), rows},
                       {QStringLiteral("next_cursor"), double(next)},
                       {QStringLiteral("oldest_cursor"), double(oldest)},
                       {QStringLiteral("latest_cursor"), double(latest)},
                       {QStringLiteral("more"), next < latest},
                       {QStringLiteral("evicted"), afterCursor + 1 < oldest},
                       {QStringLiteral("evicted_rows"), double(m_evicted)},
                       {QStringLiteral("cleared_rows"), double(m_cleared)},
                       {QStringLiteral("host_epoch"), double(m_hostEpoch)},
                       {QStringLiteral("stale"), expectedHostEpoch >= 0 && quint64(expectedHostEpoch) != m_hostEpoch}};
}
