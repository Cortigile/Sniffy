/*
Class for buttons.
- The first eight buttons come from the UI file.
- Buttons can be Normal type, Checkable or Radio
- Each button can have its own color and text
- Possible to show text label on the left

*/
#include "widgetbuttons.h"
#include "ui_widgetbuttons.h"
#include "stylehelper.h"
#include <QGridLayout>

WidgetButtons::WidgetButtons(QWidget *parent, int buttonCount, ButtonTypes buttonType, QString labelName, int defaultSelectedIndex, int optionalEmitParam) :
    QWidget(parent),
    ui(new Ui::WidgetButtons),
    optionalEmitParam(optionalEmitParam)
{
    ui->setupUi(this);
    setObjectName(labelName);

    this->type = buttonType;
    if(labelName != ""){
        ui->label->setText(labelName);
    }else{
        ui->label->hide();
    }

    pushButtonsList.append(ui->pushButton_1);
    pushButtonsList.append(ui->pushButton_2);
    pushButtonsList.append(ui->pushButton_3);
    pushButtonsList.append(ui->pushButton_4);
    pushButtonsList.append(ui->pushButton_5);
    pushButtonsList.append(ui->pushButton_6);
    pushButtonsList.append(ui->pushButton_7);
    pushButtonsList.append(ui->pushButton_8);
    for (int i = pushButtonsList.size(); i < buttonCount; ++i) {
        auto *button = new QPushButton(this);
        button->setSizePolicy(ui->pushButton_1->sizePolicy());
        ui->horizontalLayout->addWidget(button);
        pushButtonsList.append(button);
        connect(button, &QPushButton::clicked, this, [this, i] { clickedInternal(i); });
    }

    buttonColors.fill(QString(), pushButtonsList.size());


    if(buttonCount<=1)
        ui->pushButton_2->hide();
    if(buttonCount<=2)
        ui->pushButton_3->hide();
    if(buttonCount<=3)
        ui->pushButton_4->hide();
    if(buttonCount<=4)
        ui->pushButton_5->hide();
    if(buttonCount<=5)
        ui->pushButton_6->hide();
    if(buttonCount<=6)
        ui->pushButton_7->hide();
    if(buttonCount<=7)
        ui->pushButton_8->hide();

    if(buttonType==ButtonTypes::CHECKABLE || buttonType==ButtonTypes::RADIO){
        for (QPushButton *btn : pushButtonsList) {
            if(btn) btn->setCheckable(true);
        }
        setChecked(true,defaultSelectedIndex);
    }

    for(int i = 0; i < pushButtonsList.size(); i++){
    setColor(Graphics::palette().controls,i);
    }

    connect(ui->pushButton_1,SIGNAL(clicked()),this,SLOT(button_1_Clicked()));
    connect(ui->pushButton_2,SIGNAL(clicked()),this,SLOT(button_2_Clicked()));
    connect(ui->pushButton_3,SIGNAL(clicked()),this,SLOT(button_3_Clicked()));
    connect(ui->pushButton_4,SIGNAL(clicked()),this,SLOT(button_4_Clicked()));
    connect(ui->pushButton_5,SIGNAL(clicked()),this,SLOT(button_5_Clicked()));
    connect(ui->pushButton_6,SIGNAL(clicked()),this,SLOT(button_6_Clicked()));
    connect(ui->pushButton_7,SIGNAL(clicked()),this,SLOT(button_7_Clicked()));
    connect(ui->pushButton_8,SIGNAL(clicked()),this,SLOT(button_8_Clicked()));
}

WidgetButtons::~WidgetButtons()
{
    delete ui;
}

QByteArray WidgetButtons::saveGeometry()
{
    return  QByteArray::number(getStatus());
}

void WidgetButtons::restoreGeometry(QByteArray geom)
{
    uncheckAll();
    if(type == ButtonTypes::RADIO){
        int index = 0;
        if(geom.toInt()>2){
            index = (int)(qLn(geom.toInt())/qLn(2)+0.01);
        }else{
            index = geom.toInt()-1;
        }
        setChecked(true,index);
    }else{
        int status = geom.toInt();
        for (int i = 0; i < pushButtonsList.size(); ++i)
            if (status & (1 << i)) setChecked(true, i);
    }
}

void WidgetButtons::setText(QString text, int index){
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index))
        pushButtonsList.at(index)->setText(text);
}

QString WidgetButtons::getText(int index){
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index))
        return pushButtonsList.at(index)->text();
    return QString();
}

void WidgetButtons::setColor(QString text, int index){
    QString tempStyleSheet = "";
    if (index>=0 && index<pushButtonsList.size()){
        const auto &p = Graphics::palette();
        const QString originalColor = text;
        if(p.styleTransparencyUsed)
            text = text.remove("#");
        if(type == ButtonTypes::CHECKABLE || type == ButtonTypes::RADIO){
            tempStyleSheet = QString(p.styleCheckButton).arg(text);
        }else{
            tempStyleSheet = QString(p.stylePushButton).arg(text);
        }
        QString tc = Graphics::channelTextColorForBg(originalColor);
        if (!tc.isEmpty()) {
            if (type == ButtonTypes::CHECKABLE || type == ButtonTypes::RADIO)
                tempStyleSheet += QStringLiteral("QPushButton:checked{color:%1;}QPushButton:checked:hover{color:%1;}").arg(tc);
            else
                tempStyleSheet += QStringLiteral("QPushButton{color:%1;}").arg(tc);
        }
        pushButtonsList.at(index)->setStyleSheet(tempStyleSheet);
        buttonColors[index] = originalColor;
        if (!pushButtonsList.at(index)->isEnabled() && Graphics::palette().isEmberTheme)
            pushButtonsList.at(index)->setGraphicsEffect(nullptr);
        else
            StyleHelper::applyGlowEffect(pushButtonsList.at(index), originalColor, StyleHelper::GLOW_BLUR_RADIUS_BUTTONS);
    }
}

void WidgetButtons::clickedInternal (int index){
    if(type==ButtonTypes::RADIO){
        uncheckAll();
        setChecked(true, index);
    }
    emit clicked(index,optionalEmitParam);

    emit statusChanged(getStatus(), optionalEmitParam);
}

bool WidgetButtons::isChecked (int index){
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index))
        return pushButtonsList.at(index)->isChecked();
    return false;
}

int WidgetButtons::getSelectedIndex(){
    for (QPushButton *pb : pushButtonsList) {
        if(pb && pb->isChecked())
            return pushButtonsList.indexOf(pb);
    }
    return -1;
}

int WidgetButtons::getStatus(){
    int status = 0;

    for(int i=0;i<pushButtonsList.size();i++) {
        if(isChecked(i)){
            status |= 1 << i;
        }
    }
    return status;
}

void WidgetButtons::setDisabledButton(bool disabled, int index){
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index)) {
        pushButtonsList.at(index)->setDisabled(disabled);
        if (Graphics::palette().isEmberTheme) {
            if (disabled)
                pushButtonsList.at(index)->setGraphicsEffect(nullptr);
            else if (index < buttonColors.size() && !buttonColors[index].isEmpty())
                StyleHelper::applyGlowEffect(pushButtonsList.at(index), buttonColors[index], StyleHelper::GLOW_BLUR_RADIUS_BUTTONS);
        }
    }
}
void WidgetButtons::disableAll(){
    for (int i=0;i<pushButtonsList.size();i++) {
        setDisabledButton(true, i);
    }
}

void WidgetButtons::setEnabledButton(bool enable, int index){
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index)) {
        pushButtonsList.at(index)->setEnabled(enable);
        if (Graphics::palette().isEmberTheme) {
            if (!enable)
                pushButtonsList.at(index)->setGraphicsEffect(nullptr);
            else if (index < buttonColors.size() && !buttonColors[index].isEmpty())
                StyleHelper::applyGlowEffect(pushButtonsList.at(index), buttonColors[index], StyleHelper::GLOW_BLUR_RADIUS_BUTTONS);
        }
    }
}
void WidgetButtons::enableAll(bool enable){
    for (int i=0;i<pushButtonsList.size();i++) {
        setEnabledButton(enable, i);
    }
}

void WidgetButtons::button_1_Clicked(){
    clickedInternal(0);
}
void WidgetButtons::button_2_Clicked(){
    clickedInternal(1);
}
void WidgetButtons::button_3_Clicked(){
    clickedInternal(2);
}
void WidgetButtons::button_4_Clicked(){
    clickedInternal(3);
}
void WidgetButtons::button_5_Clicked(){
    clickedInternal(4);
}
void WidgetButtons::button_6_Clicked(){
    clickedInternal(5);
}
void WidgetButtons::button_7_Clicked(){
    clickedInternal(6);
}
void WidgetButtons::button_8_Clicked(){
    clickedInternal(7);
}

void WidgetButtons::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::EnabledChange && Graphics::palette().isEmberTheme)
    {
        updateGlowForDisabledState(!isEnabled());
    }
}

void WidgetButtons::updateGlowForDisabledState(bool disabled)
{
    for (int i = 0; i < pushButtonsList.size(); ++i)
    {
        if (!pushButtonsList.at(i))
        {
            continue;
        }

        if (disabled)
        {
            pushButtonsList.at(i)->setGraphicsEffect(nullptr);
        }
        else if (i < buttonColors.size() && !buttonColors[i].isEmpty())
        {
            StyleHelper::applyGlowEffect(pushButtonsList.at(i), buttonColors[i], StyleHelper::GLOW_BLUR_RADIUS_BUTTONS);
        }
    }
}

void WidgetButtons::uncheckAll(){
    for (QPushButton *btn : pushButtonsList) {
        if(btn) btn->setChecked(false);
    }
}

void WidgetButtons::setChecked (bool checked, int index){
    if(type==ButtonTypes::RADIO){
        uncheckAll();
    }
    if(index >=0 && index < pushButtonsList.size() && pushButtonsList.at(index))
        pushButtonsList.at(index)->setChecked(checked);
}

bool WidgetButtons::isButtonAvailable(int index) const
{
    const auto *button = pushButtonsList.value(index);
    return button && !button->isHidden() && button->isEnabled();
}

void WidgetButtons::arrangeRows(int columns)
{
    auto *grid = new QGridLayout;
    grid->setSpacing(3);
    for (int i = 0; i < pushButtonsList.size(); ++i) {
        auto *button = pushButtonsList[i];
        ui->horizontalLayout->removeWidget(button);
        grid->addWidget(button, i / columns, i % columns, 1,
                        i == pushButtonsList.size() - 1 ? columns - i % columns : 1);
    }
    ui->horizontalLayout->addLayout(grid);
    setMaximumHeight(QWIDGETSIZE_MAX);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void WidgetButtons::setButtonHidden(bool hidden, int index)
{
    if (index < 0 || index >= pushButtonsList.size()) return;
    if (QPushButton *btn = pushButtonsList.at(index)) {
        if(hidden){
            btn->hide();
        }else{
            btn->show();
        }
    }
}
