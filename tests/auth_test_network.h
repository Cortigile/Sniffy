#ifndef AUTH_TEST_NETWORK_H
#define AUTH_TEST_NETWORK_H

#include <QBuffer>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>

class AuthTestReply final : public QNetworkReply
{
public:
    explicit AuthTestReply(const QNetworkRequest &request, QObject *parent)
        : QNetworkReply(parent)
    {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly);
    }

    void complete(const QJsonObject &response)
    {
        completeRaw(QJsonDocument(response).toJson(QJsonDocument::Compact));
    }

    void completeRaw(const QByteArray &data, const QMap<QByteArray, QByteArray> &headers = {})
    {
        body.setData(data);
        body.open(QIODevice::ReadOnly);
        for (auto it = headers.cbegin(); it != headers.cend(); ++it)
            setRawHeader(it.key(), it.value());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 200);
        setFinished(true);
        emit finished();
    }

    void fail(NetworkError error = ConnectionRefusedError)
    {
        setError(error, QStringLiteral("Simulated network failure"));
        setFinished(true);
        emit finished();
    }

    void abort() override { fail(OperationCanceledError); }
    qint64 bytesAvailable() const override { return body.bytesAvailable() + QNetworkReply::bytesAvailable(); }

protected:
    qint64 readData(char *data, qint64 maxSize) override { return body.read(data, maxSize); }

private:
    QBuffer body;
};

class AuthTestNetwork final : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;
    QList<QByteArray> posts;
    QList<QPointer<AuthTestReply>> replies;

protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *outgoingData) override
    {
        posts.append(outgoingData ? outgoingData->readAll() : QByteArray());
        auto *reply = new AuthTestReply(request, this);
        replies.append(reply);
        return reply;
    }
};

inline QJsonObject authTestGrant(const QString &tier, const QByteArray &token = QByteArray(384, 'a'))
{
    return {{"valid_till", QDateTime::currentDateTime().addDays(7).toString(Qt::ISODate)},
            {"token", QString::fromLatin1(token)}, {"license", tier}};
}

#endif
