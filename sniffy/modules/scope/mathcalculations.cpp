#include "mathcalculations.h"
#include "scopedefs.h"

#include <QTimer>

MathCalculations::MathCalculations(QObject *parent) : QThread(parent)
{
    restart = false;
    abort = false;
}

MathCalculations::~MathCalculations()
{
    mutex.lock();
    abort = true;
    condition.wakeOne();
    mutex.unlock();
    wait();
}

void MathCalculations::calculate(QVector<QVector<QPointF> > scopeData, qint32 samplingFreq, QString expression)
{
    QMutexLocker locker(&mutex);

    data = scopeData;
    this->expression = expression;
    this->samplingFreq = samplingFreq;
#if QT_CONFIG(thread)
    if (!isRunning()) {
        start(NormalPriority);
    } else {
        restart = true;
        condition.wakeOne();
    }
#else
    // Without thread support (single-threaded WebAssembly) QThread::start() never calls run().
    // Compute one pass on the GUI thread from the event loop, coalescing repeated requests.
    if (!runQueued) {
        runQueued = true;
        QTimer::singleShot(0, this, [this] {
            runQueued = false;
            run();
        });
    }
#endif
}

QVector<QPointF> MathCalculations::getCalculatedMathTrace()
{
    return  outputData;
}

void MathCalculations::run()
{
    QVector<QPointF> tmpTrace;
    forever {
        mutex.lock();
        QVector<QVector<QPointF>> data = this->data;
        tmpTrace.clear();
        QString expression = this->expression;
        mutex.unlock();

        if(expression == ""){
            outputData = tmpTrace;
            return;
        }
        // qDebug () << expression;

        this->errorPosition=calcSymbolic(data,tmpTrace,expression);

        if (abort)
            return;

        if (!restart){
            outputData = tmpTrace;
            emit mathCalculated(errorPosition);
        }
#if !QT_CONFIG(thread)
        return;
#endif
        mutex.lock();
        if (!restart)
            condition.wait(&mutex);
        restart = false;
        mutex.unlock();
    }
}


int MathCalculations::calcSymbolic(QVector<QVector<QPointF> > inData, QVector<QPointF>  &outData,QString expression){
    QVector<QPointF>  tmpData;
    static constexpr const char *names[MAX_SCOPE_CHANNELS] = {"a","b","c","d","ch5","ch6","ch7","ch8"};
    double t, values[MAX_SCOPE_CHANNELS] = {};

    if(inData.isEmpty() || inData.size() > MAX_SCOPE_CHANNELS){
        return -1;
    }

    std::vector<te_variable> vars;
    vars.push_back(te_variable{"t", &t, TE_VARIABLE, nullptr});
    for (int ch = 0; ch < inData.size(); ++ch)
        if (!inData[ch].isEmpty())
            vars.push_back(te_variable{names[ch], &values[ch], TE_VARIABLE, nullptr});

    std::string ex = expression.toStdString();
    const char *expChar = ex.data();
    int err;
    te_expr *n = te_compile(expChar, vars.data(), static_cast<int>(vars.size()), &err);

    if(err!=0){
        te_free(n);
        outData.clear();
        return  err;
    }

    for (int i = 0;i<inData[0].length();i++) {
        t = inData[0][i].x();
        for (int ch = 0; ch < inData.size(); ++ch)
            if (!inData[ch].isEmpty()) values[ch] = inData[ch][i].y();

        tmpData.append(QPointF(inData[0][i].x(),te_eval(n)));
    }
    te_free(n);
    outData = tmpData;
    return  err;
}
