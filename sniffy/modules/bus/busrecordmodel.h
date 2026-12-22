#ifndef BUSRECORDMODEL_H
#define BUSRECORDMODEL_H

#include <QAbstractTableModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QVector>
#include <deque>

#include "buswire.h"

// Bounded host history of Bus results. Rows are kept in arrival order for cursor paging
// (automation) and shown merged by MCU time, never reordering rows of the same bus.
class BusRecordModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum class Filter { All, I2c, Spi };
    enum class RowType { Record, Manual, Note };
    enum Column { ColTime, ColBus, ColKind, ColSeq, ColTarget, ColData, ColStatus, ColFlags, ColumnCount };
    enum Role { SeverityRole = Qt::UserRole + 1, CursorRole };

    struct Row {
        quint64 cursor = 0;
        quint32 hostEpoch = 0;
        RowType type = RowType::Note;
        quint8 bus = 0;
        bool hasMcuTime = false;
        quint64 sortTime = 0;
        BusWire::Record record;
        QString title;    // Manual: READ/WRITE/XFER/SCAN, Note: GAP/EPOCH/...
        QString target;
        QByteArray tx;
        QByteArray rx;
        QString status;
        QString detail;
        int severity = 0; // 0 normal, 1 warning, 2 error
        qint64 bytes = 0;
    };

    explicit BusRecordModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    void setLimits(int maxRows, qint64 maxBytes);
    int maxRows() const { return m_maxRows; }
    qint64 maxBytes() const { return m_maxBytes; }
    void setFilter(Filter filter);
    Filter filter() const { return m_filter; }

    quint32 hostEpoch() const { return m_hostEpoch; }
    void beginEpoch(const QString &reason);
    void addRecords(quint8 bus, const QList<BusWire::Record> &records);
    void addManual(quint8 bus, const QString &title, const QString &target, const QByteArray &tx,
                   const QByteArray &rx, const QString &status, const QString &detail, int severity);
    void addNote(quint8 bus, const QString &title, const QString &detail, int severity);
    void noteMcuTime(quint64 nowUs);
    void clearView();

    int storedRows() const { return int(m_rows.size()); }
    qint64 storedBytes() const { return m_bytes; }
    quint64 evictedRows() const { return m_evicted; }
    quint64 clearedRows() const { return m_cleared; }
    quint64 oldestCursor() const;
    quint64 latestCursor() const { return m_nextCursor - 1; }
    const Row *rowForCursor(quint64 cursor) const;
    const Row *visibleRow(int row) const;
    QString details(const Row &row) const;

    // Bounded read in arrival order, never consuming rows. busFilter 0 = both.
    QJsonObject page(quint64 afterCursor, int limit, quint8 busFilter, qint64 expectedHostEpoch = -1) const;
    static QJsonObject rowToJson(const Row &row);

signals:
    void historyChanged();

private:
    struct Key {
        quint32 epoch;
        quint64 time;
        quint64 cursor;
        bool operator<(const Key &other) const;
    };

    std::deque<Row> m_rows;
    QVector<Key> m_visible;
    Filter m_filter = Filter::All;
    int m_maxRows = 50000;
    qint64 m_maxBytes = 16 * 1024 * 1024;
    qint64 m_bytes = 0;
    quint64 m_nextCursor = 1;
    quint64 m_evicted = 0;
    quint64 m_cleared = 0;
    quint32 m_hostEpoch = 1;
    quint64 m_lastTime[3] = {0, 0, 0};
    quint64 m_latestTime = 0;

    static Key keyOf(const Row &row);
    bool accepts(const Row &row) const;
    void append(Row row);
    void evict();
    void rebuildVisible();
    QString targetText(const Row &row) const;
    QString dataText(const Row &row) const;
    QString kindText(const Row &row) const;
};

#endif // BUSRECORDMODEL_H
