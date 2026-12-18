// SPDX-License-Identifier: GPL-3.0-or-later
#include "multi_countdown_plugin.hpp"

#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QSizeGrip>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>
#include <array>

namespace {
class TimerOverlay final : public QWidget
{
public:
  explicit TimerOverlay(int index) : QWidget(nullptr), _label(new QLabel("00:00", this))
  {
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    _label->setAlignment(Qt::AlignCenter);
    _label->setAttribute(Qt::WA_TransparentForMouseEvents);
    _label->setStyleSheet("QLabel { color: #1687ff; background: transparent; "
                          "font: bold 42pt 'Segoe UI'; padding: 5px; }");
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 2, 6, 2);
    layout->addWidget(_label);
    auto* grip = new QSizeGrip(this);
    grip->setFixedSize(14, 14);
    layout->addWidget(grip, 0, Qt::AlignRight | Qt::AlignBottom);
    setMinimumSize(100, 48);
    resize(220, 90);
    move(80 + (index % 3) * 230, 80 + (index / 3) * 110);
    setWindowTitle(QString("MultiCountdown %1").arg(index + 1));
  }

  void display(qint64 seconds)
  {
    seconds = std::max<qint64>(0, seconds);
    const auto h = seconds / 3600;
    const auto m = (seconds / 60) % 60;
    const auto s = seconds % 60;
    _label->setText(h > 0 ? QString("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'))
                          : QString("%1:%2").arg(seconds / 60).arg(s, 2, 10, QLatin1Char('0')));
  }
protected:
  void mousePressEvent(QMouseEvent* event) override
  {
    if (event->button() == Qt::LeftButton) {
      _drag_offset = event->globalPosition().toPoint() - frameGeometry().topLeft();
      event->accept();
      return;
    }
    QWidget::mousePressEvent(event);
  }

  void mouseMoveEvent(QMouseEvent* event) override
  {
    if (event->buttons() & Qt::LeftButton) {
      move(event->globalPosition().toPoint() - _drag_offset);
      event->accept();
      return;
    }
    QWidget::mouseMoveEvent(event);
  }

private:
  QLabel* _label;
  QPoint _drag_offset;
};

struct TimerState {
  qint64 duration = 60;
  qint64 remaining = 60;
  qint64 elapsedBeforePause = 0;
  QElapsedTimer elapsed;
  bool running = false;
  TimerOverlay* overlay = nullptr;
  QSpinBox* durationBox = nullptr;
  QLabel* status = nullptr;
};
}

class MultiCountdownInstance final : public ClockPluginInstance
{
  Q_OBJECT
public:
  explicit MultiCountdownInstance(QObject* parent = nullptr) : ClockPluginInstance(parent)
  {
    _panel = new QWidget(nullptr);
    _panel->setWindowTitle(tr("MultiCountdown — Operator Panel"));
    auto* root = new QVBoxLayout(_panel);
    auto* global = new QHBoxLayout();
    auto* startAll = new QPushButton(tr("Start All"));
    auto* pauseAll = new QPushButton(tr("Pause All"));
    auto* resetAll = new QPushButton(tr("Reset All"));
    global->addWidget(startAll); global->addWidget(pauseAll); global->addWidget(resetAll);
    root->addLayout(global);
    for (int i = 0; i < 5; ++i) {
      auto& t = _timers[static_cast<size_t>(i)];
      t.overlay = new TimerOverlay(i);
      auto* row = new QHBoxLayout();
      row->addWidget(new QLabel(tr("Timer %1 (seconds)").arg(i + 1)));
      t.durationBox = new QSpinBox();
      t.durationBox->setRange(1, 604800);
      t.durationBox->setValue(60);
      row->addWidget(t.durationBox);
      auto* start = new QPushButton(tr("Start"));
      auto* pause = new QPushButton(tr("Pause"));
      auto* reset = new QPushButton(tr("Reset"));
      auto* show = new QPushButton(tr("Show"));
      t.status = new QLabel(tr("Ready"));
      row->addWidget(start); row->addWidget(pause); row->addWidget(reset);
      row->addWidget(show); row->addWidget(t.status);
      root->addLayout(row);
      QObject::connect(t.durationBox, qOverload<int>(&QSpinBox::valueChanged), _panel, [this, i](int v) {
        auto& state = _timers[static_cast<size_t>(i)];
        state.duration = v;
        if (state.running) {
          // Apply duration edits against the timer's existing elapsed time immediately.
          const qint64 elapsed = state.elapsedBeforePause + state.elapsed.elapsed();
          state.remaining = std::max<qint64>(0, state.duration - elapsed / 1000);
          state.overlay->display(state.remaining);
          if (state.remaining == 0) {
            state.running = false;
            state.status->setText(tr("Complete"));
          }
        } else {
          state.elapsedBeforePause = 0;
          state.remaining = v;
          state.overlay->display(v);
          state.status->setText(tr("Ready"));
        }
      });
      QObject::connect(start, &QPushButton::clicked, _panel, [this, i] { startTimer(i); });
      QObject::connect(pause, &QPushButton::clicked, _panel, [this, i] { pauseTimer(i); });
      QObject::connect(reset, &QPushButton::clicked, _panel, [this, i] { resetTimer(i); });
      QObject::connect(show, &QPushButton::clicked, _panel, [this, i] {
        auto* w = _timers[static_cast<size_t>(i)].overlay;
        w->show(); w->raise();
      });
      t.overlay->display(t.remaining);
    }
    QObject::connect(startAll, &QPushButton::clicked, _panel, [this] {
      for (int i = 0; i < 5; ++i) startTimer(i);
    });
    QObject::connect(pauseAll, &QPushButton::clicked, _panel, [this] {
      for (int i = 0; i < 5; ++i) pauseTimer(i);
    });
    QObject::connect(resetAll, &QPushButton::clicked, _panel, [this] {
      for (int i = 0; i < 5; ++i) resetTimer(i);
    });
    _tick = new QTimer(this);
    _tick->setInterval(100);
    QObject::connect(_tick, &QTimer::timeout, this, [this] { updateTimers(); });
    _tick->start();
    _panel->resize(720, 310);
  }

  ~MultiCountdownInstance() override
  {
    shutdown();
    delete _panel;
    _panel = nullptr;
    for (auto& t : _timers) {
      delete t.overlay;
      t.overlay = nullptr;
    }
  }

public slots:
  void startup() override {
    if (_tick) _tick->start();
    _panel->show();
    for (auto& t : _timers) t.overlay->show();
  }
  void shutdown() override {
    if (_tick) _tick->stop();
    if (_panel) _panel->hide();
    for (auto& t : _timers) {
      t.running = false;
      if (t.overlay) t.overlay->hide();
    }
  }
  void update(const QDateTime&) override {}

private:
  void startTimer(int i) {
    auto& t = _timers[static_cast<size_t>(i)];
    if (t.running || t.remaining <= 0) return;
    t.elapsed.start();
    t.running = true;
    t.status->setText(tr("Running"));
  }
  void pauseTimer(int i) {
    auto& t = _timers[static_cast<size_t>(i)];
    if (!t.running) return;
    t.elapsedBeforePause += t.elapsed.elapsed();
    t.remaining = std::max<qint64>(0, t.duration - t.elapsedBeforePause / 1000);
    t.running = false;
    t.status->setText(tr("Paused"));
  }
  void resetTimer(int i) {
    auto& t = _timers[static_cast<size_t>(i)];
    t.running = false; t.elapsedBeforePause = 0; t.remaining = t.duration;
    t.overlay->display(t.remaining); t.status->setText(tr("Ready"));
  }
  void updateTimers() {
    for (auto& t : _timers) {
      if (!t.running) continue;
      const qint64 elapsed = t.elapsedBeforePause + t.elapsed.elapsed();
      t.remaining = std::max<qint64>(0, t.duration - elapsed / 1000);
      t.overlay->display(t.remaining);
      if (t.remaining == 0) { t.running = false; t.status->setText(tr("Complete")); }
    }
  }

  QWidget* _panel = nullptr;
  QTimer* _tick = nullptr;
  std::array<TimerState, 5> _timers;
};

MultiCountdownPluginFactory::~MultiCountdownPluginFactory()
{
  for (auto& [id, inst] : _instances) { Q_UNUSED(id); delete inst; }
  _instances.clear();
}

void MultiCountdownPluginFactory::init(Context&& ctx)
{
  for (auto& [id, inst] : _instances) { Q_UNUSED(id); delete inst; }
  _instances.clear();
  for (const auto id : ctx.active_instances)
    _instances.emplace(id, new MultiCountdownInstance());
}

ClockPluginInstance* MultiCountdownPluginFactory::instance(size_t idx)
{
  auto it = _instances.find(idx);
  if (it == _instances.end())
    it = _instances.emplace(idx, new MultiCountdownInstance()).first;
  return it->second.get();
}

void MultiCountdownPluginFactory::configure(QWidget* parent, size_t idx)
{
  Q_UNUSED(parent);
  if (auto* inst = qobject_cast<MultiCountdownInstance*>(instance(idx))) {
    // The operator panel is also the configuration/control surface.
    inst->startup();
  }
}

#include "multi_countdown_plugin.moc"
