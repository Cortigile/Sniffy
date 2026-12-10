#include "itransport.h"

#include "protocolcodec.h"

void ITransport::write(QByteArray module, QByteArray feature, QByteArray param)
{
    emit dataWrite(ProtocolCodec::encode(module, feature, param));
}

void ITransport::write(QByteArray module, QByteArray feature, int param)
{
    emit dataWrite(ProtocolCodec::encode(module, feature, param));
}

void ITransport::write(QByteArray module, QByteArray command)
{
    emit dataWrite(ProtocolCodec::encode(module, command));
}

void ITransport::write(QByteArray data)
{
    emit dataWrite(data);
}
