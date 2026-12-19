#include <QApplication>
#include <QElapsedTimer>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QColorDialog>
#include <QScreen>
#include <QGuiApplication>
#include <array>
#include <algorithm>

class TimerDisplay final : public QWidget {
public:
    explicit TimerDisplay(int index) : _index(index) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        setAttribute(Qt::WA_TranslucentBackground);
        setMinimumSize(120, 60);
        resize(300, 120);
        _label = new QLabel("00:00", this);
        _label->setAlignment(Qt::AlignCenter);
        _label->setGeometry(rect());
        _label->setStyleSheet("QLabel { color: #168BFF; background: transparent; }");
        QFont f("Segoe UI", 48, QFont::Bold);
        _label->setFont(f);
        setWindowTitle(QString("MultiCountdown %1").arg(index + 1));
    }
    void setTime(qint64 milliseconds) {
        const qint64 seconds = std::max<qint64>(0, (milliseconds + 999) / 1000);
        _label->setText(QString("%1:%2").arg(seconds / 60, 2, 10, QChar(u'0')).arg(seconds % 60, 2, 10, QChar(u'0')));
    }
    void setDigitSize(int points) {
        QFont f = _label->font();
        f.setPointSize(points);
        _label->setFont(f);
    }
    void setDigitColor(const QColor& color) {
        _label->setStyleSheet(QString("QLabel { color: %1; background: transparent; }").arg(color.name()));
    }
protected:
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        _label->setGeometry(rect());
    }
private:
    int _index;
    QLabel* _label{};
};

struct TimerModel {
    qint64 durationMs{60000};
    qint64 remainingMs{60000};
    bool running{false};
    QElapsedTimer elapsed;
    TimerDisplay* display{};
    QLabel* status{};
    QLabel* remainingLabel{};
    QSpinBox* durationMinutes{};
    QSpinBox* durationSeconds{};
    QSpinBox* fontSize{};
};

class MainWindow final : public QMainWindow {
public:
    MainWindow() {
        setWindowTitle("MultiCountdown — Operator Panel");
        resize(1040, 620);
        auto* central = new QWidget(this);
        auto* root = new QVBoxLayout(central);
        auto* heading = new QLabel("MULTICOUNTDOWN  |  OPERATOR PANEL");
        heading->setStyleSheet("font-size: 20px; font-weight: 700; padding: 8px;");
        root->addWidget(heading);
        auto* note = new QLabel("Five independent countdowns. Audience clocks are separate floating windows.");
        note->setStyleSheet("color: #667085; padding: 0 8px 8px 8px;");
        root->addWidget(note);

        auto* headers = new QGridLayout;
        const QStringList titles{"Timer", "Duration", "Remaining", "State", "Digit size", "Controls"};
        for (int c = 0; c < titles.size(); ++c) {
            auto* label = new QLabel(titles[c]);
            label->setStyleSheet("font-weight: 700; padding: 7px;");
            headers->addWidget(label, 0, c);
        }
        root->addLayout(headers);

        for (int i = 0; i < 5; ++i) {
            auto& t = _timers[static_cast<size_t>(i)];
            auto* row = new QWidget;
            auto* grid = new QGridLayout(row);
            grid->setContentsMargins(4, 5, 4, 5);
            auto* name = new QLabel(QString("Timer %1").arg(i + 1));
            name->setMinimumWidth(90);
            t.durationMinutes = new QSpinBox;
            t.durationMinutes->setRange(0, 999);
            t.durationMinutes->setSuffix(" min");
            t.durationSeconds = new QSpinBox;
            t.durationSeconds->setRange(0, 59);
            t.durationSeconds->setSuffix(" sec");
            t.durationMinutes->setValue(1);
            auto* durationBox = new QWidget;
            auto* durationLayout = new QHBoxLayout(durationBox);
            durationLayout->setContentsMargins(0,0,0,0);
            durationLayout->addWidget(t.durationMinutes);
            durationLayout->addWidget(t.durationSeconds);
            t.remainingLabel = new QLabel("01:00");
            t.remainingLabel->setMinimumWidth(85);
            t.status = new QLabel("Ready");
            t.status->setMinimumWidth(70);
            t.fontSize = new QSpinBox;
            t.fontSize->setRange(12, 180);
            t.fontSize->setValue(48);
            t.fontSize->setSuffix(" pt");
            auto* controls = new QWidget;
            auto* buttons = new QHBoxLayout(controls);
            buttons->setContentsMargins(0,0,0,0);
            auto* start = new QPushButton("Start");
            auto* pause = new QPushButton("Pause");
            auto* reset = new QPushButton("Reset");
            auto* show = new QPushButton("Show");
            auto* hide = new QPushButton("Hide");
            for (auto* b : {start, pause, reset, show, hide}) buttons->addWidget(b);
            grid->addWidget(name, 0, 0);
            grid->addWidget(durationBox, 0, 1);
            grid->addWidget(t.remainingLabel, 0, 2);
            grid->addWidget(t.status, 0, 3);
            grid->addWidget(t.fontSize, 0, 4);
            grid->addWidget(controls, 0, 5);
            root->addWidget(row);
            auto* line = new QFrame;
            line->setFrameShape(QFrame::HLine);
            line->setStyleSheet("color: #D0D5DD;");
            root->addWidget(line);

            t.display = new TimerDisplay(i);
            t.display->setTime(t.remainingMs);
            connect(start, &QPushButton::clicked, this, [this, i] { startTimer(i); });
            connect(pause, &QPushButton::clicked, this, [this, i] { pauseTimer(i); });
            connect(reset, &QPushButton::clicked, this, [this, i] { resetTimer(i); });
            connect(show, &QPushButton::clicked, this, [this, i] { _timers[static_cast<size_t>(i)].display->show(); });
            connect(hide, &QPushButton::clicked, this, [this, i] { _timers[static_cast<size_t>(i)].display->hide(); });
            connect(t.durationMinutes, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int) { updateDuration(i); });
            connect(t.durationSeconds, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int) { updateDuration(i); });
            connect(t.fontSize, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int size) { _timers[static_cast<size_t>(i)].display->setDigitSize(size); });
            updateDuration(i);
            t.display->setDigitSize(t.fontSize->value());
        }

        auto* global = new QHBoxLayout;
        addGlobalButton(global, "Start All", [this] { for (int i=0;i<5;++i) startTimer(i); });
        addGlobalButton(global, "Pause All", [this] { for (int i=0;i<5;++i) pauseTimer(i); });
        addGlobalButton(global, "Reset All", [this] { for (int i=0;i<5;++i) resetTimer(i); });
        addGlobalButton(global, "Show All", [this] { for (auto& t : _timers) t.display->show(); });
        addGlobalButton(global, "Hide All", [this] { for (auto& t : _timers) t.display->hide(); });
        root->addLayout(global);
        auto* footer = new QLabel("Milestone 1 prototype • Timer controls and floating displays • Settings are saved locally");
        footer->setStyleSheet("color: #667085; padding: 8px;");
        root->addWidget(footer);
        setCentralWidget(central);

        _tick.setInterval(50);
        connect(&_tick, &QTimer::timeout, this, [this] { tick(); });
        _tick.start();

        for (int i = 0; i < 5; ++i) {
            auto* startKey = new QShortcut(QKeySequence(QString("Ctrl+%1").arg(i + 1)), this);
            connect(startKey, &QShortcut::activated, this, [this, i] { startTimer(i); });
            auto* pauseKey = new QShortcut(QKeySequence(QString("Alt+%1").arg(i + 1)), this);
            connect(pauseKey, &QShortcut::activated, this, [this, i] { pauseTimer(i); });
        }
        auto* startAllKey = new QShortcut(QKeySequence("Ctrl+Shift+S"), this);
        connect(startAllKey, &QShortcut::activated, this, [this] { for (int i=0;i<5;++i) startTimer(i); });
        auto* pauseAllKey = new QShortcut(QKeySequence("Ctrl+Shift+P"), this);
        connect(pauseAllKey, &QShortcut::activated, this, [this] { for (int i=0;i<5;++i) pauseTimer(i); });
        restoreSettings();
    }

    ~MainWindow() override { saveSettings(); }

private:
    void addGlobalButton(QHBoxLayout* layout, const QString& text, std::function<void()> action) {
        auto* button = new QPushButton(text);
        layout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [action] { action(); });
    }
    void updateDuration(int i) {
        auto& t = _timers[static_cast<size_t>(i)];
        t.durationMs = (static_cast<qint64>(t.durationMinutes->value()) * 60 + t.durationSeconds->value()) * 1000;
        if (!t.running) {
            t.remainingMs = t.durationMs;
            render(i);
        }
    }
    void startTimer(int i) {
        auto& t = _timers[static_cast<size_t>(i)];
        if (t.remainingMs <= 0) t.remainingMs = t.durationMs;
        if (!t.running && t.remainingMs > 0) {
            t.elapsed.restart();
            t.running = true;
            t.status->setText("Running");
        }
    }
    void pauseTimer(int i) {
        auto& t = _timers[static_cast<size_t>(i)];
        if (t.running) {
            t.remainingMs = std::max<qint64>(0, t.remainingMs - t.elapsed.elapsed());
            t.running = false;
            t.status->setText("Paused");
            render(i);
        }
    }
    void resetTimer(int i) {
        auto& t = _timers[static_cast<size_t>(i)];
        t.running = false;
        t.remainingMs = t.durationMs;
        t.status->setText("Ready");
        render(i);
    }
    void render(int i) {
        auto& t = _timers[static_cast<size_t>(i)];
        t.remainingLabel->setText(QString("%1:%2").arg(t.remainingMs / 60000, 2, 10, QChar(u'0')).arg((t.remainingMs / 1000) % 60, 2, 10, QChar(u'0')));
        t.display->setTime(t.remainingMs);
    }
    void tick() {
        for (int i = 0; i < 5; ++i) {
            auto& t = _timers[static_cast<size_t>(i)];
            if (!t.running) continue;
            const qint64 elapsed = t.elapsed.elapsed();
            t.remainingMs = std::max<qint64>(0, t.remainingMs - elapsed);
            t.elapsed.restart();
            if (t.remainingMs == 0) {
                t.running = false;
                t.status->setText("Complete");
            }
            render(i);
        }
    }
    void saveSettings() {
        QSettings s("MultiCountdown", "MultiCountdown");
        for (int i = 0; i < 5; ++i) {
            const auto& t = _timers[static_cast<size_t>(i)];
            s.setValue(QString("timer%1/minutes").arg(i), t.durationMinutes->value());
            s.setValue(QString("timer%1/seconds").arg(i), t.durationSeconds->value());
            s.setValue(QString("timer%1/fontSize").arg(i), t.fontSize->value());
            s.setValue(QString("timer%1/x").arg(i), t.display->x());
            s.setValue(QString("timer%1/y").arg(i), t.display->y());
            s.setValue(QString("timer%1/visible").arg(i), t.display->isVisible());
        }
        s.setValue("panel/geometry", saveGeometry());
    }
    void restoreSettings() {
        QSettings s("MultiCountdown", "MultiCountdown");
        for (int i = 0; i < 5; ++i) {
            auto& t = _timers[static_cast<size_t>(i)];
            t.durationMinutes->setValue(s.value(QString("timer%1/minutes").arg(i), 1).toInt());
            t.durationSeconds->setValue(s.value(QString("timer%1/seconds").arg(i), 0).toInt());
            t.fontSize->setValue(s.value(QString("timer%1/fontSize").arg(i), 48).toInt());
            t.display->move(s.value(QString("timer%1/x").arg(i), 80 + i * 40).toInt(),
                            s.value(QString("timer%1/y").arg(i), 80 + i * 35).toInt());
            if (s.value(QString("timer%1/visible").arg(i), false).toBool()) t.display->show();
            updateDuration(i);
        }
        const auto geometry = s.value("panel/geometry").toByteArray();
        if (!geometry.isEmpty()) restoreGeometry(geometry);
    }

    std::array<TimerModel, 5> _timers;
    QTimer _tick;
};

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("MultiCountdown");
    QApplication::setApplicationName("MultiCountdown");
    MainWindow window;
    window.show();
    return app.exec();
}
