#include "mainwindow.h"
#include <QVBoxLayout>
#include <QMessageBox>
#include <QStatusBar>
#include <QSerialPortInfo>
#include <QScrollBar>
#include <QHeaderView>
#include <QDebug>
#include <QRegularExpression>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <cmath>
#include <QGraphicsLayout>
#include <QFileDialog>
#include <QDir>
#include <QLocale>

SerialMonitor::SerialMonitor(QWidget *parent)
    : QMainWindow(parent), serial(nullptr)
{
    setupUI();
    setupSerialPort();
    setupChart();

    bufferTimer = new QTimer(this);
    bufferTimer->setInterval(100); // Увеличенный интервал для стабильности
    bufferTimer->setSingleShot(true);
    connect(bufferTimer, &QTimer::timeout, this, &SerialMonitor::processBuffer);

    // Инициализация буфера
    readBuffer.reserve(maxBufferSize);
}

SerialMonitor::~SerialMonitor()
{
    if (serial && serial->isOpen()) {
        serial->close();
    }
    stopRecording();
}

void SerialMonitor::setupUI()
{
    // Центральный виджет
    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

    // Виджет для переключения между таблицей и графиком
    stackedWidget = new QStackedWidget();

    // Таблица для отображения данных
    dataTable = new QTableWidget();
    dataTable->setColumnCount(4);
    dataTable->setHorizontalHeaderLabels({"Время", "Датчик", "Размерность", "Значение"});
    dataTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    dataTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    dataTable->verticalHeader()->setVisible(false);
    dataTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    dataTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    dataTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    dataTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);

    // Добавляем таблицу в stackedWidget
    stackedWidget->addWidget(dataTable);

    // Кнопки управления
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    connectButton = new QPushButton("Подключить");
    viewToggleButton = new QPushButton("График");
    recordButton = new QPushButton("Начать запись");

    buttonLayout->addWidget(connectButton);
    buttonLayout->addWidget(viewToggleButton);
    buttonLayout->addWidget(recordButton);
    buttonLayout->addStretch();

    // Компоновка
    mainLayout->addWidget(stackedWidget);
    mainLayout->addLayout(buttonLayout);

    // Настройка главного окна
    setCentralWidget(centralWidget);
    resize(1000, 600);
    setWindowTitle("Монитор давления");
    statusBar()->showMessage("Готово к подключению");

    // Соединение сигналов
    connect(connectButton, &QPushButton::clicked, this, &SerialMonitor::toggleConnection);
    connect(viewToggleButton, &QPushButton::clicked, this, &SerialMonitor::toggleView);
    connect(recordButton, &QPushButton::clicked, this, &SerialMonitor::toggleRecording);
}

void SerialMonitor::setupChart()
{
    // Создаем график
    chart = new QChart();
    chart->setTitle("Динамика давления");
    chart->setTheme(QChart::ChartThemeLight);
    chart->layout()->setContentsMargins(0, 0, 0, 0);
    chart->setBackgroundBrush(Qt::white);

    // Создаем серию данных
    series = new QLineSeries();
    series->setName("Давление");

    // Настраиваем внешний вид линии
    QPen pen(Qt::blue);
    pen.setWidth(2);
    series->setPen(pen);

    // Добавляем серию в график
    chart->addSeries(series);

    // Настройка осей
    axisX = new QDateTimeAxis();
    axisX->setTitleText("Время");
    axisX->setFormat("hh:mm:ss");
    axisX->setLabelsAngle(-45);
    chart->addAxis(axisX, Qt::AlignBottom);
    series->attachAxis(axisX);

    axisY = new QValueAxis();
    axisY->setTitleText("Значение");
    axisY->setLabelFormat("%.0f");
    chart->addAxis(axisY, Qt::AlignLeft);
    series->attachAxis(axisY);

    // Создаем виджет для отображения графика
    chartView = new QChartView(chart);
    chartView->setRenderHint(QPainter::Antialiasing);

    // Добавляем график в stackedWidget
    stackedWidget->addWidget(chartView);
}

void SerialMonitor::setupSerialPort()
{
    serial = new QSerialPort(this);

    // Поиск доступных портов
    const auto ports = QSerialPortInfo::availablePorts();
    if (!ports.isEmpty()) {
        // Пытаемся найти порт с именем COM3, если нет - берем первый доступный
        bool com3Found = false;
        foreach (const QSerialPortInfo &port, ports) {
            if (port.portName() == "COM3") {
                serial->setPortName("COM3");
                com3Found = true;
                break;
            }
        }

        if (!com3Found) {
            serial->setPortName(ports.first().portName());
        }
    } else {
        statusBar()->showMessage("Нет доступных COM-портов!");
        return;
    }

    serial->setBaudRate(QSerialPort::Baud115200);
    serial->setDataBits(QSerialPort::Data8);
    serial->setParity(QSerialPort::NoParity);
    serial->setStopBits(QSerialPort::OneStop);
    serial->setFlowControl(QSerialPort::NoFlowControl);

    // Обработка ошибок порта
    connect(serial, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error != QSerialPort::NoError) {
            QMessageBox::critical(this, "Ошибка порта", serial->errorString());
            toggleConnection();
        }
    });
}

double SerialMonitor::convertScientificToDouble(const QString& sciValue)
{
    // Создаем копию строки для обработки
    QString value = sciValue.trimmed();

    // Заменяем возможные запятые на точки
    value.replace(',', '.');

    // Удаляем все пробелы (на случай, если число вида "3.87 E-02")
    value.remove(' ');

    // Используем локаль C для гарантии правильного преобразования
    QLocale locale(QLocale::C);
    bool ok;
    double result = locale.toDouble(value, &ok);

    if (!ok) {
        qWarning() << "Ошибка преобразования числа:" << sciValue;
        return 0.0;
    }
    return result;
}

void SerialMonitor::updateChart(double value, const QDateTime& timestamp)
{
    // Добавляем новую точку данных
    qint64 msecs = timestamp.toMSecsSinceEpoch();
    series->append(msecs, value);

    // Если это первая точка данных
    if (series->points().size() == 1) {
        // Устанавливаем начальный диапазон
        axisY->setRange(value * 0.9, value * 1.1);
        axisX->setRange(
            timestamp.addSecs(-5),
            timestamp.addSecs(5)
            );
        return;
    }

    // Автоматическое масштабирование по X
    qreal minX = series->points().first().x();
    qreal maxX = series->points().last().x();
    axisX->setRange(
        QDateTime::fromMSecsSinceEpoch(minX),
        QDateTime::fromMSecsSinceEpoch(maxX)
        );

    // Находим min/max значений для оси Y
    qreal minY = series->points().first().y();
    qreal maxY = series->points().first().y();
    for (const QPointF &point : series->points()) {
        if (point.y() < minY) minY = point.y();
        if (point.y() > maxY) maxY = point.y();
    }

    // Добавляем 10% запаса по вертикали
    double range = maxY - minY;
    if (range < 0.1) {
        minY = minY - 0.1;
        maxY = maxY + 0.1;
    } else {
        minY = minY - range * 0.1;
        maxY = maxY + range * 0.1;
    }

    axisY->setRange(minY, maxY);
}

QByteArray SerialMonitor::removeSpecialChars(const QByteArray &data)
{
    QByteArray result;
    result.reserve(data.size());

    for (char c : data) {
        unsigned char uc = static_cast<unsigned char>(c);

        if (uc >= 32 && uc < 127) {
            result.append(c);
        }
        else if (uc == '\t' || uc == '\n' || uc == '\r') {
            result.append(c);
        }
    }

    return result;
}

void SerialMonitor::parseAndDisplayData(const QString& line, const QDateTime& timestamp)
{
    // Обновленное регулярное выражение для обработки чисел и статуса OFF
    static QRegularExpression regex(
        R"((\w+):(\w+)\s*:\s*([-+]?[\d.]+(?:[Ee][-+]?\d+)?|OFF))"
        );

    QRegularExpressionMatch match = regex.match(line);
    if (match.hasMatch()) {
        QString sensor = match.captured(1);
        QString unit = match.captured(2);
        QString valueStr = match.captured(3);

        // Пропускаем данные если датчик выключен
        if (valueStr.compare("OFF", Qt::CaseInsensitive) == 0) {
            qDebug() << "Skipping OFF sensor:" << sensor;
            return;
        }

        // Для таблицы и файла используем исходное значение
        QString displayValue = valueStr;

        // Для графика преобразуем в число
        double valueForChart = convertScientificToDouble(valueStr);

        // Добавляем строку в таблицу
        int row = dataTable->rowCount();
        dataTable->insertRow(row);

        QString time = timestamp.toString("hh:mm:ss.zzz");
        dataTable->setItem(row, 0, new QTableWidgetItem(time));
        dataTable->setItem(row, 1, new QTableWidgetItem(sensor));
        dataTable->setItem(row, 2, new QTableWidgetItem(unit));
        dataTable->setItem(row, 3, new QTableWidgetItem(displayValue));

        // Автопрокрутка к последней строке
        dataTable->scrollToBottom();

        // Обновляем график, если мы в режиме графика
        if (stackedWidget->currentIndex() == 1) {
            updateChart(valueForChart, timestamp);
        }

        // Запись в файл (если запись активна)
        if (isRecording && logFile && logFile->isOpen()) {
            *logStream << timestamp.toString("hh:mm:ss.zzz") << ","
                       << sensor << ","
                       << unit << ","
                       << displayValue << "\n";
            logStream->flush();
        }
    } else {
        qDebug() << "No match for line:" << line;
    }
}

void SerialMonitor::readData()
{
    QByteArray newData = serial->readAll();
    qDebug() << "Received data:" << newData;
    readBuffer.append(newData);

    // Проверка и обрезка буфера при необходимости
    if (readBuffer.size() > maxBufferSize) {
        readBuffer = readBuffer.right(maxBufferSize / 2);
    }

    bufferTimer->start();
}

void SerialMonitor::processBuffer()
{
    if (readBuffer.isEmpty()) return;

    // Нормализуем окончания строк
    readBuffer.replace("\r\n", "\n");
    readBuffer.replace('\r', '\n');

    // Обработка всех полных строк в буфере
    int endIndex;
    while ((endIndex = readBuffer.indexOf('\n')) != -1) {
        QByteArray lineData = readBuffer.left(endIndex).trimmed();
        readBuffer = readBuffer.mid(endIndex + 1);

        if (!lineData.isEmpty()) {
            processLine(lineData);
        }
    }

    // Если буфер становится слишком большим, обрезаем его
    if (readBuffer.size() > maxBufferSize) {
        readBuffer = readBuffer.right(maxBufferSize / 2);
    }
}

void SerialMonitor::processLine(const QByteArray &lineData)
{
    // Удаление специальных символов
    QByteArray cleaned = removeSpecialChars(lineData);
    QString line = QString::fromLatin1(cleaned);
    line.remove('\r');

    if (!line.isEmpty()) {
        QDateTime timestamp = QDateTime::currentDateTime();
        parseAndDisplayData(line, timestamp);
    }
}

void SerialMonitor::toggleConnection()
{
    if (serial->isOpen()) {
        // Отключаем сигнал перед закрытием
        disconnect(serial, &QSerialPort::readyRead, this, &SerialMonitor::readData);
        serial->close();
        bufferTimer->stop();
        readBuffer.clear();
        connectButton->setText("Подключить");
        statusBar()->showMessage("Порт отключен");
    } else {
        if (serial->open(QIODevice::ReadOnly)) {
            readBuffer.clear();
            // Подключаем сигнал с гарантией однократного соединения
            connect(serial, &QSerialPort::readyRead, this, &SerialMonitor::readData, Qt::UniqueConnection);
            connectButton->setText("Отключить");
            statusBar()->showMessage("Подключено к " + serial->portName() +
                                     " | " + QString::number(serial->baudRate()) + " бод");

            // Очистка таблицы и графика
            dataTable->setRowCount(0);
            series->clear();
        } else {
            QMessageBox::critical(this, "Ошибка подключения",
                                  "Не удалось открыть порт:\n" + serial->errorString());
        }
    }
}

void SerialMonitor::toggleView()
{
    if (stackedWidget->currentIndex() == 0) {
        // Переключаемся на график
        stackedWidget->setCurrentIndex(1);
        viewToggleButton->setText("Таблица");

        // Обновляем график для отображения текущих данных
        if (dataTable->rowCount() > 0) {
            series->clear();
            for (int i = 0; i < dataTable->rowCount(); ++i) {
                QString timeStr = dataTable->item(i, 0)->text();
                double value = dataTable->item(i, 3)->text().toDouble();
                QDateTime timestamp = QDateTime::fromString(timeStr, "hh:mm:ss.zzz");
                timestamp.setDate(QDate::currentDate());
                series->append(timestamp.toMSecsSinceEpoch(), value);
            }

            // Обновляем масштабирование
            if (!series->points().isEmpty()) {
                QDateTime firstTime = QDateTime::fromMSecsSinceEpoch(series->points().first().x());
                QDateTime lastTime = QDateTime::fromMSecsSinceEpoch(series->points().last().x());
                axisX->setRange(firstTime, lastTime);

                double minY = series->points().first().y();
                double maxY = series->points().first().y();
                for (const QPointF &point : series->points()) {
                    if (point.y() < minY) minY = point.y();
                    if (point.y() > maxY) maxY = point.y();
                }
                double range = maxY - minY;
                axisY->setRange(minY - range * 0.1, maxY + range * 0.1);
            }
        }
    } else {
        // Переключаемся на таблицу
        stackedWidget->setCurrentIndex(0);
        viewToggleButton->setText("График");
    }
}

void SerialMonitor::toggleRecording()
{
    if (isRecording) {
        stopRecording();
    } else {
        startRecording();
    }
}

void SerialMonitor::startRecording()
{
    QString fileName = QFileDialog::getSaveFileName(
        this,
        "Выберите файл для записи",
        QDir::homePath(),
        "Текстовые файлы (*.txt);;Все файлы (*)"
        );

    if (fileName.isEmpty()) {
        return;
    }

    logFile = new QFile(fileName);
    if (!logFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл для записи");
        delete logFile;
        logFile = nullptr;
        return;
    }

    logStream = new QTextStream(logFile);
    *logStream << "Время,Датчик,Размерность,Значение\n";

    isRecording = true;
    recordButton->setText("Остановить запись");
    statusBar()->showMessage("Запись в файл: " + fileName);
}

void SerialMonitor::stopRecording()
{
    if (!isRecording) return;

    if (logStream) {
        delete logStream;
        logStream = nullptr;
    }

    if (logFile) {
        logFile->close();
        delete logFile;
        logFile = nullptr;
    }

    isRecording = false;
    recordButton->setText("Начать запись");
    statusBar()->showMessage("Запись остановлена");
}
