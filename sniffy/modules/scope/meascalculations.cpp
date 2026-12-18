#include "meascalculations.h"

#include <QTimer>

MeasCalculations::MeasCalculations(QObject *parent): QThread(parent)
{
    restart = false;
    abort = false;
}

MeasCalculations::~MeasCalculations(){
    mutex.lock();
    abort = true;
    condition.wakeOne();
    mutex.unlock();
    wait();
}

void MeasCalculations::calculate(QVector<QVector<QPointF>> scopeData, QList<Measurement*> scopeMeas, qint32 samplingFreq){
    QMutexLocker locker(&mutex);

    if(scopeMeas.length()>0){
        data = scopeData;
        meas = scopeMeas;
        this->samplingFreq = samplingFreq;
#if QT_CONFIG(thread)
        if (!isRunning()) {
            start(LowPriority);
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
}

void MeasCalculations::run()
{
  //  qDebug()<< "thread vypoctu"<<this->thread(); //todo chceck if it is really done in separate thread
    forever {
        mutex.lock();
        QVector<QVector<QPointF>> data = this->data;
        QList<Measurement *> meas = this->meas;
        qint32 samplingFreq = this->samplingFreq;
        qint32 channA = -1;
        qint32 channB = -1;
        for (int i = 0;i<8;i++) {
            isVoltCalculated[i] = 0;
            isTimeCalculated[i] = 0;
        }
        mutex.unlock();

        for (Measurement* m : meas) {
            qint8 channelIndex = m->getChannelIndex();

            if(m->getType()!=MeasurementType::PHASE &&
               (channelIndex < 0 || channelIndex >= data.length() || data[channelIndex].isEmpty())){
                m->setLabel("N/A");
                m->setValueString({});
                m->setValue(qQNaN());
                continue;
            }

            switch (m->getType()) {
            case MeasurementType::LOW:
                calculateTime(data[channelIndex],channelIndex,samplingFreq);
                m->setLabel("Duty Low");
                {
                    const qreal duty = qIsFinite(High[channelIndex])
                        ? 100 - High[channelIndex] * 100 : High[channelIndex];
                    m->setValueString(LabelFormator::formatOutout(duty, "%"));
                    m->setValue(duty);
                }
                break;
            case MeasurementType::HIGH:
                calculateTime(data[channelIndex],channelIndex,samplingFreq);
                m->setLabel("Duty High");
                m->setValueString(LabelFormator::formatOutout(High[channelIndex]*100,"%"));
                m->setValue(High[channelIndex]*100);
                break;
            case MeasurementType::MIN:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("Min");
                m->setValueString(LabelFormator::formatOutout(Min[channelIndex],"V"));
                m->setValue(Min[channelIndex]);
                break;
            case MeasurementType::MAX:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("Max");
                m->setValueString(LabelFormator::formatOutout(Max[channelIndex],"V"));
                m->setValue(Max[channelIndex]);
                break;
            case MeasurementType::DUTY:
                calculateTime(data[channelIndex],channelIndex,samplingFreq);
                m->setLabel("Duty");
                m->setValueString(LabelFormator::formatOutout(High[channelIndex]*100,"%"));
                m->setValue(High[channelIndex]*100);
                break;
            case MeasurementType::RMS:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("RMS");
                m->setValueString(LabelFormator::formatOutout(RMS[channelIndex],"V"));
                m->setValue(RMS[channelIndex]);
                break;
            case MeasurementType::RMS_AC:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("RMS (AC)");
                {
                    qreal val = 0;
                    if(RMS[channelIndex]*RMS[channelIndex] - Mean[channelIndex]*Mean[channelIndex] > 0)
                        val = qSqrt(RMS[channelIndex]*RMS[channelIndex] - Mean[channelIndex]*Mean[channelIndex]);
                    m->setValueString(LabelFormator::formatOutout(val,"V"));
                    m->setValue(val);
                }
                break;
            case MeasurementType::MEAN:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("Mean");
                m->setValueString(LabelFormator::formatOutout(Mean[channelIndex],"V"));
                m->setValue(Mean[channelIndex]);
                break;
            case MeasurementType::PKPK:
                calculateVolt(data[channelIndex],channelIndex);
                m->setLabel("Pk Pk");
                m->setValueString(LabelFormator::formatOutout(Max[channelIndex] - Min[channelIndex] ,"V"));
                m->setValue(Max[channelIndex] - Min[channelIndex]);
                break;
            case MeasurementType::PHASE:
                channA = m->getChannelIndex()/10;
                channB = m->getChannelIndex()%10;
                if(channA < 0 || channB < 0 || channA >= data.length() || channB >= data.length() ||
                   data[channA].isEmpty() || data[channB].isEmpty()){
                    m->setLabel("N/A");
                    m->setValueString({});
                    m->setValue(qQNaN());
                    break;
                }else{
                    m->setLabel("Phase ("+QString::number(channA+1)+"->"+QString::number(channB+1)+")");
                    
                    calculateTime(data[channA],channA,samplingFreq);
                    calculateTime(data[channB],channB,samplingFreq);

                    if (Freq[channA] == std::numeric_limits<qreal>::infinity() || Freq[channB] == std::numeric_limits<qreal>::infinity() || ZeroCrossingCount[channA] == 0 || ZeroCrossingCount[channB] == 0) {
                         m->setValueString("N/A");
                         m->setValue(0);
                    } else {
                        double totalPhaseDiff = 0;
                        int count = 0;
                        double periodSamples = samplingFreq / Freq[channA];

                        for (int i = 0; i < ZeroCrossingCount[channA]; i++) {
                            int tA = ZeroCrossingTimes[channA][i];
                            int bestTB = -1;
                            int minDiff = 1000000;
                            
                            for (int j = 0; j < ZeroCrossingCount[channB]; j++) {
                                int tB = ZeroCrossingTimes[channB][j];
                                int diff = tB - tA;
                                if (abs(diff) < minDiff) {
                                    minDiff = abs(diff);
                                    bestTB = tB;
                                }
                            }
                            
                            if (bestTB != -1) {
                                double diff = bestTB - tA;
                                double phase = (diff / periodSamples) * 360.0;
                                while (phase > 180) phase -= 360;
                                while (phase < -180) phase += 360;
                                totalPhaseDiff += phase;
                                count++;
                            }
                        }
                        
                        if (count > 0) {
                            double avgPhase = totalPhaseDiff / count;
                            m->setValueString(LabelFormator::formatOutout(avgPhase, "°"));
                            m->setValue(avgPhase);
                        } else {
                            m->setValueString("N/A");
                            m->setValue(0);
                        }
                    }
                }
                break;
            case MeasurementType::PERIOD:
                calculateTime(data[channelIndex],channelIndex,samplingFreq);
                m->setLabel("Period");
                m->setValueString(LabelFormator::formatOutout(Period[channelIndex],"s"));
                m->setValue(Period[channelIndex]);
                break;
            case MeasurementType::FREQUENCY:
                calculateTime(data[channelIndex],channelIndex,samplingFreq);
                m->setLabel("Freq.");
                m->setValueString(LabelFormator::formatOutout(Freq[channelIndex],"Hz"));
                m->setValue(Freq[channelIndex]);
                break;
            }
        }

        if (abort)
            return;
        if (!restart)
            emit measCalculated(meas);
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

void MeasCalculations::calculateVolt(const QVector<QPointF> &data, qint32 ch){
    if (isVoltCalculated[ch])
        return;
    RMS[ch] = 0;
    Mean[ch] = 0;
    Max[ch] = std::numeric_limits<qreal>::lowest();
    Min[ch] = std::numeric_limits<qreal>::max();
    for (const QPointF &pt : data) {

        RMS[ch] += qPow(pt.y(),2);
        Mean[ch] += pt.y();
        if(pt.y()>Max[ch])
            Max[ch]= pt.y();
        if(pt.y()<Min[ch])
            Min[ch]= pt.y();
    }
    RMS[ch] = qSqrt(RMS[ch] / data.length());
    Mean[ch] = (Mean[ch] / data.length());
    isVoltCalculated[ch] = true;
}


void MeasCalculations::calculateTime(const QVector<QPointF> &data, qint32 ch, qint32 sampling){
    calculateVolt(data,ch);
    if(!isTimeCalculated[ch]){
        double middleValue = ((double)(Max[ch]) + Min[ch]) / 2;

        int state = 0;
        int up = 0;
        int down = 0;
        bool below = false;
        int periods = 0;
        double frq = 0;
        qreal lowPass = data[0].y();
        int totalUp = 0;
        int totalDown = 0;
        int zerocrossindex = 0;

        if (data[0].y() < middleValue) {
            below = true;
        }

        for (int i = 3; i < data.length()-4; i++){
            //LP = (samples[ch, i] + samples[ch, i + 1] + samples[ch, i - 1] + samples[ch, i + 2] + samples[ch, i - 2] + samples[ch, i + 3] + samples[ch, i - 3] + samples[ch, i +4]) / 8;
            lowPass = 0.9 * lowPass + 0.1 * data[i].y();
            if (state == 0){
                if ((below && lowPass >= middleValue)){
                    state = 1; ;
                    if (zerocrossindex < MAX_ZERO_CROSS){
                        ZeroCrossingTimes[ch][zerocrossindex] = i;
                        zerocrossindex++;
                    }
                }else if ((!below && lowPass < middleValue)){
                    state = 2;
                }
            }
            else if (state == 1){ //signal was below and now is above
                if (lowPass < middleValue){
                    state = 3;
                }
                up++;
            }
            else if (state == 2){ //signal was above and now is below
                if (lowPass > middleValue){
                    state = 4;
                    if (zerocrossindex<MAX_ZERO_CROSS){
                        ZeroCrossingTimes[ch][zerocrossindex] = i;
                        zerocrossindex++;
                    }
                }
                down++;
            }
            else if (state == 3){ //signal was above and now is below
                if (lowPass > middleValue){
                    state = 5;
                    if (zerocrossindex<MAX_ZERO_CROSS){
                        ZeroCrossingTimes[ch][zerocrossindex] = i;
                        zerocrossindex++;
                    }
                }
                down++;
            }
            else if (state == 4){ //signal was below and now is above
                if (lowPass < middleValue){
                    state = 6;
                }
                up++;
            }
            else if (state >= 5){
                if (up > 3 && down > 3){
                    periods++;
                    frq += (double)sampling / (up + down);
                }
                state -= 4;

                totalUp += up;
                totalDown += down;
                up = 0;
                down = 0;
            }
        }

        if (periods >= 1){
            Freq[ch] = frq / periods;
            Period[ch] = 1 / Freq[ch];
            High[ch] = qRound((double)totalUp*1000 / (totalUp + totalDown))/1000.0;
        }else{
            Freq[ch] = std::numeric_limits<qreal>::infinity();
            Period[ch] = std::numeric_limits<qreal>::infinity();
            High[ch] = std::numeric_limits<qreal>::infinity();
        }
        ZeroCrossingCount[ch] = zerocrossindex;
        isTimeCalculated[ch] = true;
    }
}



