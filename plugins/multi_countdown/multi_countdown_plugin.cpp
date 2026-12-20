// SPDX-License-Identifier: GPL-3.0-or-later
#include "multi_countdown_plugin.hpp"

#include <QElapsedTimer>
#include <QHBoxLayout>
#include <QLabel>
#include <QStackedLayout>
#include "common/skin_manager.hpp"
#include "skinned_widget.hpp"
#include <QMouseEvent>
#include <QSizeGrip>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QSettings>
#include <QFileDialog>
#include <QColorDialog>
#include <QFontDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QComboBox>
#include <QCheckBox>
#include <QSlider>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QUrl>
#include <QDir>
#include <QApplication>
#include <QScreen>
#include <QKeySequence>
#include <QMessageBox>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QColor>
#include <QFont>
#include <QHotkey>
#include <algorithm>
#include <array>
#include <memory>

namespace {
struct TimerOptions {
  QString name;
  QString format = "MM:SS";
  QString skinId;
  QColor color = QColor("#1687ff");
  QColor background = Qt::transparent;
  QFont font = QFont("Segoe UI", 42, QFont::Bold);
  QString sound, criticalSound;
  QString startKey, pauseKey, resetKey, showKey, hideKey;
  int volume = 80;
  int warningAt = 10;
  int criticalAt = 10;
  int criticalInterval = 1;
  int autoResetDelay = 3;
  int overlayWidth = 220;
  int overlayHeight = 90;
  bool alwaysOnTop = true;
  bool countUpAfterZero = false;
  bool flashOnComplete = true;
  bool clickThrough = false;
  bool locked = false;
  bool hideOnComplete = false;
  bool useSound = false;
  bool autoReset = false;
  bool autoStartAfterReset = false;
  bool criticalSoundEnabled = false;
  bool visible = false;
};

class TimerOverlay final : public QWidget {
public:
  explicit TimerOverlay(int index) : QWidget(nullptr), _label(new QLabel("00:60", this)), _skinDigits(new SkinnedTextWidget(this)) {
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground);
    _label->setAlignment(Qt::AlignCenter);
    _label->setAttribute(Qt::WA_TransparentForMouseEvents);
    _skinDigits->setAttribute(Qt::WA_TransparentForMouseEvents);
    _skinDigits->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(5, 2, 5, 2);
    _stack = new QStackedLayout;
    _stack->addWidget(_label);
    _stack->addWidget(_skinDigits);
    layout->addLayout(_stack);
    _grip = new QSizeGrip(this);
    _grip->setFixedSize(14, 14);
    layout->addWidget(_grip, 0, Qt::AlignRight | Qt::AlignBottom);
    resize(220, 90);
    move(80 + (index % 3) * 230, 80 + (index / 3) * 110);
    setWindowTitle(QString("MultiCountdown %1").arg(index + 1));
  }
  void display(qint64 seconds, const TimerOptions& o, bool warning = false) {
    const qint64 safe = std::max<qint64>(0, seconds);
    QString txt;
    if (o.format == "Seconds") txt = QString::number(safe);
    else if (o.format == "HH:MM:SS" || safe >= 3600)
      txt = QString("%1:%2:%3").arg(safe/3600, 2, 10, QLatin1Char('0')).arg((safe/60)%60, 2, 10, QLatin1Char('0')).arg(safe%60, 2, 10, QLatin1Char('0'));
    else if (o.format == "DD:HH:MM:SS")
      txt = QString("%1:%2:%3:%4").arg(safe/86400, 2, 10, QLatin1Char('0')).arg((safe/3600)%24, 2, 10, QLatin1Char('0')).arg((safe/60)%60, 2, 10, QLatin1Char('0')).arg(safe%60, 2, 10, QLatin1Char('0'));
    else txt = QString("%1:%2").arg(safe/60).arg(safe%60, 2, 10, QLatin1Char('0'));
    _label->setText(txt);
    _skinDigits->drawText(txt, {});
    QFont f=o.font;
    const qreal base = std::max(10, f.pointSize());
    const qreal byHeight = base * std::max(0.45, height() / 90.0);
    const qreal byWidth = std::max(10.0, width() / std::max(2.0, txt.size() * 0.66));
    f.setPointSizeF(std::max(10.0, std::min(byHeight, byWidth)));
    _label->setFont(f);
    _label->setStyleSheet(QString("QLabel { color:%1; background:transparent; padding:5px; }").arg((warning ? QColor(Qt::red) : o.color).name(QColor::HexArgb)));
    _stack->setCurrentWidget(_activeSkin ? static_cast<QWidget*>(_skinDigits) : static_cast<QWidget*>(_label));
    setStyleSheet(QString("QWidget { background-color:%1; }").arg(o.background.name(QColor::HexArgb)));
    setAttribute(Qt::WA_TransparentForMouseEvents, o.clickThrough);
    _grip->setVisible(!o.locked && !o.clickThrough);
    if (isVisible()) show();
  }
protected:
  void mousePressEvent(QMouseEvent* e) override {
    if (e->button()==Qt::LeftButton && !_locked) { _drag=e->globalPosition().toPoint()-frameGeometry().topLeft(); e->accept(); return; }
    QWidget::mousePressEvent(e);
  }
  void mouseMoveEvent(QMouseEvent* e) override {
    if ((e->buttons()&Qt::LeftButton) && !_locked) { move(e->globalPosition().toPoint()-_drag); e->accept(); return; }
    QWidget::mouseMoveEvent(e);
  }
public:
  void setLocked(bool v) { _locked=v; }
  void applyWindowOptions(bool alwaysOnTop, bool clickThrough, bool locked) {
    const bool wasVisible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, alwaysOnTop);
    setAttribute(Qt::WA_TransparentForMouseEvents, clickThrough);
    setLocked(locked);
    _grip->setVisible(!locked && !clickThrough);
    if (wasVisible) show();
  }
  void setSkin(std::shared_ptr<Skin> skin) { _activeSkin = static_cast<bool>(skin); _skinDigits->setSkin(std::move(skin)); _stack->setCurrentWidget(_activeSkin ? static_cast<QWidget*>(_skinDigits) : static_cast<QWidget*>(_label)); }
private:
  QLabel* _label; SkinnedTextWidget* _skinDigits; QStackedLayout* _stack; QSizeGrip* _grip; QPoint _drag; bool _locked=false; bool _activeSkin=false;
};

struct TimerState {
  qint64 duration=60, remaining=60, elapsedBeforePause=0;
  QElapsedTimer elapsed; bool running=false, completed=false;
  TimerOverlay* overlay=nullptr; QSpinBox* durationBox=nullptr;
  QLabel* status=nullptr; QLabel* nameLabel=nullptr; QLabel* remainingLabel=nullptr;
  TimerOptions opt;
  std::array<std::unique_ptr<QHotkey>,5> hotkeys;
  std::unique_ptr<QMediaPlayer> player;
  std::unique_ptr<QAudioOutput> audio;
  std::unique_ptr<QMediaPlayer> criticalPlayer;
  std::unique_ptr<QAudioOutput> criticalAudio;
  qint64 nextCriticalAt = 0;
  qint64 autoResetDeadline = 0;
};
}

class MultiCountdownInstance final : public ClockPluginInstance, public SkinSystemAccess {
  Q_OBJECT
public:
  void init(const SkinManager* manager) override { _skinManager = manager; }
  explicit MultiCountdownInstance(QObject* parent=nullptr) : ClockPluginInstance(parent) {
    _panel=new QWidget(nullptr, Qt::Window | Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint); _panel->setWindowTitle(tr("MultiCountdown — Operator Panel"));
    auto* root=new QVBoxLayout(_panel);
    auto* global=new QHBoxLayout();
    auto addGlobal=[&](const QString& text, auto fn){ auto* b=new QPushButton(text); global->addWidget(b); connect(b,&QPushButton::clicked,_panel,fn); };
    addGlobal(tr("Start All"),[this]{for(int i=0;i<5;++i)startTimer(i);});
    addGlobal(tr("Pause All"),[this]{for(int i=0;i<5;++i)pauseTimer(i);});
    addGlobal(tr("Reset All"),[this]{for(int i=0;i<5;++i)resetTimer(i);});
    addGlobal(tr("Show All"),[this]{for(auto& t:_timers){t.overlay->show();t.overlay->raise();}});
    addGlobal(tr("Hide All"),[this]{for(int i=0;i<5;++i)hideTimer(i);});
    addGlobal(tr("Minimize Panel"),[this]{_panel->showMinimized();});
    root->addLayout(global);
    for(int i=0;i<5;++i) {
      auto& t=_timers[static_cast<size_t>(i)];
      loadState(i,t);
      t.overlay=new TimerOverlay(i); t.overlay->applyWindowOptions(t.opt.alwaysOnTop,t.opt.clickThrough,t.opt.locked); t.overlay->resize(t.opt.overlayWidth,t.opt.overlayHeight);
      t.player=std::make_unique<QMediaPlayer>(); t.audio=std::make_unique<QAudioOutput>();
      t.player->setAudioOutput(t.audio.get()); t.audio->setVolume(t.opt.volume/100.0);
      t.criticalPlayer=std::make_unique<QMediaPlayer>(); t.criticalAudio=std::make_unique<QAudioOutput>();
      t.criticalPlayer->setAudioOutput(t.criticalAudio.get()); t.criticalAudio->setVolume(t.opt.volume/100.0);
      auto* row=new QHBoxLayout();
      t.nameLabel=new QLabel(t.opt.name.isEmpty()?tr("Timer %1").arg(i+1):t.opt.name);
      row->addWidget(t.nameLabel);
      t.durationBox=new QSpinBox(); t.durationBox->setRange(1,604800); t.durationBox->setValue(static_cast<int>(t.duration)); row->addWidget(t.durationBox);
      auto button=[&](const QString& text, auto fn){auto* b=new QPushButton(text);row->addWidget(b);connect(b,&QPushButton::clicked,_panel,fn);};
      button(tr("Start"),[this,i]{startTimer(i);});
      button(tr("Pause"),[this,i]{pauseTimer(i);});
      button(tr("Reset"),[this,i]{resetTimer(i);});
      button(tr("Show"),[this,i]{showTimer(i);});
      button(tr("Hide"),[this,i]{hideTimer(i);});
      button(tr("Settings"),[this,i]{editSettings(i);});
      t.status=new QLabel(tr("Ready"));row->addWidget(t.status);
      t.remainingLabel=new QLabel; row->addWidget(t.remainingLabel);
      root->addLayout(row);
      connect(t.durationBox,qOverload<int>(&QSpinBox::valueChanged),_panel,[this,i](int v){
        auto& s=_timers[static_cast<size_t>(i)]; s.duration=v;
        if(s.running){qint64 e=s.elapsedBeforePause+s.elapsed.elapsed();s.remaining=std::max<qint64>(0,s.duration-e/1000);}
        else{s.elapsedBeforePause=0;s.remaining=v;s.completed=false;}
        render(i);
      });
      t.remaining=t.duration; render(i); registerHotkeys(i);
    }
    _clock.start();
    _tick=new QTimer(this);_tick->setInterval(100);connect(_tick,&QTimer::timeout,this,[this]{updateTimers();});_tick->start();
    _panel->resize(1040,330);
  }
  ~MultiCountdownInstance() override { shutdown(); delete _panel; for(auto&t:_timers)delete t.overlay; }
public slots:
  void startup() override {if(_tick)_tick->start();for(int i=0;i<5;++i){applySkin(i);if(_timers[static_cast<size_t>(i)].opt.visible)showTimer(i);else _timers[static_cast<size_t>(i)].overlay->hide();}_panel->show();}
  void shutdown() override {if(_tick)_tick->stop();if(_panel)_panel->hide();for(int i=0;i<5;++i){auto&t=_timers[static_cast<size_t>(i)];saveState(i,t);t.running=false;if(t.overlay)t.overlay->hide();for(auto&h:t.hotkeys)h.reset();}}
  void update(const QDateTime&) override {}
private:
  QString key(int i,const QString& k) const{return QString("timers/%1/%2").arg(i).arg(k);}
  void loadState(int i,TimerState& t){
    QSettings s("DigitalClock5","MultiCountdown");
    t.duration=s.value(key(i,"duration"),60).toLongLong();t.remaining=s.value(key(i,"remaining"),t.duration).toLongLong();
    t.opt.name=s.value(key(i,"name"),QString("Timer %1").arg(i+1)).toString();
    t.opt.format=s.value(key(i,"format"),"MM:SS").toString();t.opt.skinId=s.value(key(i,"skin"),"").toString();t.opt.color=QColor(s.value(key(i,"color"),"#1687ff").toString());
    t.opt.background=QColor(s.value(key(i,"background"),"transparent").toString());t.opt.font.fromString(s.value(key(i,"font"),t.opt.font.toString()).toString());
    t.opt.sound=s.value(key(i,"sound")).toString();t.opt.criticalSound=s.value(key(i,"criticalSound")).toString();t.opt.volume=s.value(key(i,"volume"),80).toInt();
    t.opt.criticalAt=s.value(key(i,"criticalAt"),10).toInt();t.opt.criticalInterval=s.value(key(i,"criticalInterval"),1).toInt();
    t.opt.autoReset=s.value(key(i,"autoReset"),false).toBool();t.opt.autoResetDelay=s.value(key(i,"autoResetDelay"),3).toInt();
    t.opt.autoStartAfterReset=s.value(key(i,"autoStartAfterReset"),false).toBool();t.opt.criticalSoundEnabled=s.value(key(i,"criticalSoundEnabled"),false).toBool();
    t.opt.warningAt=s.value(key(i,"warning"),10).toInt();t.opt.alwaysOnTop=s.value(key(i,"top"),true).toBool();
    t.opt.countUpAfterZero=s.value(key(i,"countup"),false).toBool();t.opt.flashOnComplete=s.value(key(i,"flash"),true).toBool();
    t.opt.clickThrough=s.value(key(i,"clickthrough"),false).toBool();t.opt.locked=s.value(key(i,"locked"),false).toBool();
    t.opt.hideOnComplete=s.value(key(i,"hidecomplete"),false).toBool();
    t.opt.visible=s.value(key(i,"visible"),false).toBool();
    t.opt.overlayWidth=s.value(key(i,"overlayWidth"),220).toInt();
    t.opt.overlayHeight=s.value(key(i,"overlayHeight"),90).toInt();
    t.opt.startKey=s.value(key(i,"startkey")).toString();t.opt.pauseKey=s.value(key(i,"pausekey")).toString();
    t.opt.resetKey=s.value(key(i,"resetkey")).toString();t.opt.showKey=s.value(key(i,"showkey")).toString();t.opt.hideKey=s.value(key(i,"hidekey")).toString();
    t.elapsedBeforePause=s.value(key(i,"elapsed"),0).toLongLong();
  }
  void saveState(int i,const TimerState&t){
    QSettings s("DigitalClock5","MultiCountdown");
    s.setValue(key(i,"duration"),t.duration);s.setValue(key(i,"remaining"),t.remaining);s.setValue(key(i,"name"),t.opt.name);
    s.setValue(key(i,"format"),t.opt.format);s.setValue(key(i,"skin"),t.opt.skinId);s.setValue(key(i,"color"),t.opt.color.name(QColor::HexArgb));s.setValue(key(i,"background"),t.opt.background.name(QColor::HexArgb));
    s.setValue(key(i,"font"),t.opt.font.toString());s.setValue(key(i,"sound"),t.opt.sound);s.setValue(key(i,"criticalSound"),t.opt.criticalSound);s.setValue(key(i,"volume"),t.opt.volume);
    s.setValue(key(i,"criticalAt"),t.opt.criticalAt);s.setValue(key(i,"criticalInterval"),t.opt.criticalInterval);
    s.setValue(key(i,"autoReset"),t.opt.autoReset);s.setValue(key(i,"autoResetDelay"),t.opt.autoResetDelay);
    s.setValue(key(i,"autoStartAfterReset"),t.opt.autoStartAfterReset);s.setValue(key(i,"criticalSoundEnabled"),t.opt.criticalSoundEnabled);
    s.setValue(key(i,"warning"),t.opt.warningAt);s.setValue(key(i,"top"),t.opt.alwaysOnTop);s.setValue(key(i,"countup"),t.opt.countUpAfterZero);
    s.setValue(key(i,"flash"),t.opt.flashOnComplete);s.setValue(key(i,"clickthrough"),t.opt.clickThrough);s.setValue(key(i,"locked"),t.opt.locked);s.setValue(key(i,"hidecomplete"),t.opt.hideOnComplete);
    s.setValue(key(i,"overlayWidth"),t.opt.overlayWidth);s.setValue(key(i,"overlayHeight"),t.opt.overlayHeight);
    if(t.overlay){t.opt.overlayWidth=t.overlay->width();t.opt.overlayHeight=t.overlay->height();}
    s.setValue(key(i,"visible"),t.opt.visible);
    s.setValue(key(i,"startkey"),t.opt.startKey);s.setValue(key(i,"pausekey"),t.opt.pauseKey);s.setValue(key(i,"resetkey"),t.opt.resetKey);s.setValue(key(i,"showkey"),t.opt.showKey);s.setValue(key(i,"hidekey"),t.opt.hideKey);
    s.setValue(key(i,"elapsed"),t.elapsedBeforePause);s.sync();
  }
  void editSettings(int i){
    auto&t=_timers[static_cast<size_t>(i)]; QDialog d(_panel);d.setWindowTitle(tr("Timer %1 settings").arg(i+1));auto* form=new QFormLayout(&d);
    auto* name=new QLineEdit(t.opt.name);form->addRow(tr("Timer name"),name);
    auto* width=new QSpinBox; width->setRange(80,3000); width->setSuffix(tr(" px")); width->setValue(t.opt.overlayWidth); form->addRow(tr("Overlay width (X)"),width);
    auto* height=new QSpinBox; height->setRange(40,2000); height->setSuffix(tr(" px")); height->setValue(t.opt.overlayHeight); form->addRow(tr("Overlay height (Y)"),height);
    auto* format=new QComboBox();format->addItems({"Seconds","MM:SS","HH:MM:SS","DD:HH:MM:SS"});format->setCurrentText(t.opt.format);form->addRow(tr("Display format"),format);
    auto* skin=new QComboBox(); skin->addItem(tr("Use font"), QString());
    if(_skinManager) for(const auto& info : _skinManager->infoList()) skin->addItem(info.name, info.id);
    const int skinIndex=skin->findData(t.opt.skinId); if(skinIndex>=0) skin->setCurrentIndex(skinIndex); form->addRow(tr("DigitalClock5 skin"),skin);
    auto* color=new QPushButton(t.opt.color.name());form->addRow(tr("Digit colour"),color);
    connect(color,&QPushButton::clicked,&d,[&]{auto c=QColorDialog::getColor(t.opt.color,&d);if(c.isValid()){t.opt.color=c;color->setText(c.name());}});
    auto* bg=new QPushButton(t.opt.background.name(QColor::HexArgb));form->addRow(tr("Background colour"),bg);
    connect(bg,&QPushButton::clicked,&d,[&]{auto c=QColorDialog::getColor(t.opt.background,&d,tr("Overlay background"),QColorDialog::ShowAlphaChannel);if(c.isValid()){t.opt.background=c;bg->setText(c.name(QColor::HexArgb));}});
    auto* font=new QPushButton(t.opt.font.toString());form->addRow(tr("Digit font / skin style"),font);
    connect(font,&QPushButton::clicked,&d,[&]{bool ok=false;auto f=QFontDialog::getFont(&ok,t.opt.font,&d);if(ok){t.opt.font=f;font->setText(f.family()+" "+QString::number(f.pointSize()));}});
    auto* sound=new QLineEdit(t.opt.sound);auto* browse=new QPushButton(tr("Browse…"));auto* soundRow=new QWidget;auto* sh=new QHBoxLayout(soundRow);sh->setContentsMargins(0,0,0,0);sh->addWidget(sound);sh->addWidget(browse);form->addRow(tr("Completion sound"),soundRow);
    connect(browse,&QPushButton::clicked,&d,[&]{auto f=QFileDialog::getOpenFileName(&d,tr("Select sound"),QDir::homePath(),tr("Audio (*.wav *.mp3 *.ogg *.flac *.m4a)"));if(!f.isEmpty())sound->setText(f);});
    auto* criticalSound=new QLineEdit(t.opt.criticalSound);auto* criticalBrowse=new QPushButton(tr("Browse…"));auto* criticalRow=new QWidget;auto* ch=new QHBoxLayout(criticalRow);ch->setContentsMargins(0,0,0,0);ch->addWidget(criticalSound);ch->addWidget(criticalBrowse);form->addRow(tr("Critical tick sound"),criticalRow);
    connect(criticalBrowse,&QPushButton::clicked,&d,[&]{auto f=QFileDialog::getOpenFileName(&d,tr("Select critical sound"),QDir::homePath(),tr("Audio (*.wav *.mp3 *.ogg *.flac *.m4a)"));if(!f.isEmpty())criticalSound->setText(f);});
    auto* criticalEnabled=new QCheckBox;criticalEnabled->setChecked(t.opt.criticalSoundEnabled);form->addRow(tr("Enable repeating critical sound"),criticalEnabled);
    auto* criticalAt=new QSpinBox;criticalAt->setRange(1,3600);criticalAt->setValue(t.opt.criticalAt);form->addRow(tr("Critical threshold (seconds)"),criticalAt);
    auto* criticalInterval=new QSpinBox;criticalInterval->setRange(1,60);criticalInterval->setValue(t.opt.criticalInterval);form->addRow(tr("Critical repeat interval (seconds)"),criticalInterval);
    auto* autoReset=new QCheckBox;autoReset->setChecked(t.opt.autoReset);form->addRow(tr("Automatically reset on completion"),autoReset);
    auto* autoResetDelay=new QSpinBox;autoResetDelay->setRange(0,3600);autoResetDelay->setValue(t.opt.autoResetDelay);form->addRow(tr("Auto-reset delay (seconds)"),autoResetDelay);
    auto* autoStart=new QCheckBox;autoStart->setChecked(t.opt.autoStartAfterReset);form->addRow(tr("Start automatically after reset"),autoStart);
    auto* volume=new QSlider(Qt::Horizontal);volume->setRange(0,100);volume->setValue(t.opt.volume);form->addRow(tr("Sound volume"),volume);
    auto* warning=new QSpinBox;warning->setRange(0,3600);warning->setValue(t.opt.warningAt);form->addRow(tr("Warning threshold (seconds)"),warning);
    auto* top=new QCheckBox;top->setChecked(t.opt.alwaysOnTop);form->addRow(tr("Always on top"),top);
    auto* click=new QCheckBox;click->setChecked(t.opt.clickThrough);form->addRow(tr("Click-through overlay"),click);
    auto* lock=new QCheckBox;lock->setChecked(t.opt.locked);form->addRow(tr("Lock position"),lock);
    auto* countup=new QCheckBox;countup->setChecked(t.opt.countUpAfterZero);form->addRow(tr("Count up after zero"),countup);
    auto* flash=new QCheckBox;flash->setChecked(t.opt.flashOnComplete);form->addRow(tr("Flash at completion"),flash);
    auto* hide=new QCheckBox;hide->setChecked(t.opt.hideOnComplete);form->addRow(tr("Hide after completion"),hide);
    auto keyEdit=[&](const QString& label,const QString& val){auto* e=new QKeySequenceEdit(QKeySequence(val));form->addRow(label,e);return e;};
    auto* startK=keyEdit(tr("Start shortcut"),t.opt.startKey);auto* pauseK=keyEdit(tr("Pause shortcut"),t.opt.pauseKey);auto* resetK=keyEdit(tr("Reset shortcut"),t.opt.resetKey);auto* showK=keyEdit(tr("Show shortcut"),t.opt.showKey);auto* hideK=keyEdit(tr("Hide shortcut"),t.opt.hideKey);
    auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);form->addRow(buttons);connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if(d.exec()!=QDialog::Accepted)return;
    t.opt.name=name->text();t.nameLabel->setText(t.opt.name);t.opt.overlayWidth=width->value();t.opt.overlayHeight=height->value();t.overlay->resize(t.opt.overlayWidth,t.opt.overlayHeight);t.opt.format=format->currentText();t.opt.skinId=skin->currentData().toString();t.opt.sound=sound->text();t.opt.criticalSound=criticalSound->text();
    t.opt.criticalSoundEnabled=criticalEnabled->isChecked();t.opt.criticalAt=criticalAt->value();t.opt.criticalInterval=criticalInterval->value();
    t.opt.autoReset=autoReset->isChecked();t.opt.autoResetDelay=autoResetDelay->value();t.opt.autoStartAfterReset=autoStart->isChecked();
    t.opt.volume=volume->value();t.opt.warningAt=warning->value();t.opt.alwaysOnTop=top->isChecked();t.opt.clickThrough=click->isChecked();t.opt.locked=lock->isChecked();t.opt.countUpAfterZero=countup->isChecked();t.opt.flashOnComplete=flash->isChecked();t.opt.hideOnComplete=hide->isChecked();
    t.opt.startKey=startK->keySequence().toString();t.opt.pauseKey=pauseK->keySequence().toString();t.opt.resetKey=resetK->keySequence().toString();t.opt.showKey=showK->keySequence().toString();t.opt.hideKey=hideK->keySequence().toString();
    t.audio->setVolume(t.opt.volume/100.0);t.criticalAudio->setVolume(t.opt.volume/100.0);t.overlay->applyWindowOptions(t.opt.alwaysOnTop,t.opt.clickThrough,t.opt.locked);applySkin(i);render(i);registerHotkeys(i);saveState(i,t);
  }
  void applySkin(int i){
    auto& t=_timers[static_cast<size_t>(i)];
    if(!_skinManager || t.opt.skinId.isEmpty()){t.overlay->setSkin({});return;}
    auto loaded=_skinManager->load(t.opt.skinId);
    if(loaded) t.overlay->setSkin(std::shared_ptr<Skin>(std::move(loaded)));
    else t.overlay->setSkin({});
  }
  void registerHotkeys(int i){
    auto&t=_timers[static_cast<size_t>(i)];for(auto&h:t.hotkeys)h.reset();
    const std::array<QString,5> seq={t.opt.startKey,t.opt.pauseKey,t.opt.resetKey,t.opt.showKey,t.opt.hideKey};
    for(int n=0;n<5;++n)if(!seq[n].isEmpty()){
      t.hotkeys[n]=std::make_unique<QHotkey>(QKeySequence(seq[n]),true,this);
      connect(t.hotkeys[n].get(),&QHotkey::activated,this,[this,i,n]{switch(n){case 0:startTimer(i);break;case 1:pauseTimer(i);break;case 2:resetTimer(i);break;case 3:showTimer(i);break;case 4:hideTimer(i);break;}});
    }
  }
  void playSound(int i){auto&t=_timers[static_cast<size_t>(i)];if(t.opt.sound.isEmpty())return;t.player->stop();t.player->setSource(QUrl::fromLocalFile(t.opt.sound));t.player->play();}
  void playCriticalSound(int i){auto&t=_timers[static_cast<size_t>(i)];if(t.opt.criticalSound.isEmpty())return;t.criticalPlayer->stop();t.criticalPlayer->setSource(QUrl::fromLocalFile(t.opt.criticalSound));t.criticalPlayer->play();}
  void showTimer(int i){auto&t=_timers[static_cast<size_t>(i)];t.opt.visible=true;t.overlay->show();t.overlay->raise();saveState(i,t);}
  void hideTimer(int i){auto&t=_timers[static_cast<size_t>(i)];t.opt.visible=false;t.overlay->hide();saveState(i,t);}
  void render(int i){auto&t=_timers[static_cast<size_t>(i)];const bool warn=t.running&&t.remaining<=t.opt.warningAt;t.overlay->display(t.remaining,t.opt,warn);if(t.remainingLabel)t.remainingLabel->setText(tr("Remaining: %1 sec").arg(std::max<qint64>(0,t.remaining)));if(t.remaining==0&&t.opt.hideOnComplete)hideTimer(i);}
  void startTimer(int i){auto&t=_timers[static_cast<size_t>(i)];showTimer(i);if(t.running)return;if(t.remaining<=0){if(t.opt.countUpAfterZero){t.elapsed.start();t.running=true;t.completed=false;t.status->setText(tr("Running"));return;}if(t.completed){t.elapsedBeforePause=0;t.remaining=t.duration;t.completed=false;t.autoResetDeadline=0;t.nextCriticalAt=0;render(i);}else return;}t.elapsed.start();t.running=true;t.completed=false;t.status->setText(tr("Running"));}
  void pauseTimer(int i){auto&t=_timers[static_cast<size_t>(i)];if(!t.running)return;t.elapsedBeforePause+=t.elapsed.elapsed();t.running=false;t.status->setText(tr("Paused"));saveState(i,t);}
  void resetTimer(int i){auto&t=_timers[static_cast<size_t>(i)];t.running=false;t.completed=false;t.autoResetDeadline=0;t.nextCriticalAt=0;t.elapsedBeforePause=0;t.remaining=t.duration;t.status->setText(tr("Ready"));render(i);saveState(i,t);}
  void updateTimers(){
    for(int i=0;i<5;++i){
      auto&t=_timers[static_cast<size_t>(i)];
      if(t.completed && t.opt.autoReset && t.autoResetDeadline>0 && _clock.elapsed()>=t.autoResetDeadline){
        const bool restart=t.opt.autoStartAfterReset;
        resetTimer(i);
        if(restart)startTimer(i);
      }
      if(!t.running)continue;
      const qint64 elapsed=t.elapsedBeforePause+t.elapsed.elapsed();
      const qint64 delta=elapsed/1000;
      t.remaining=t.duration-delta;
      if(t.remaining>1 && t.opt.criticalSoundEnabled && t.remaining<=t.opt.criticalAt && !t.opt.criticalSound.isEmpty()){
        if(t.nextCriticalAt==0 || _clock.elapsed()>=t.nextCriticalAt){
          playCriticalSound(i);
          t.nextCriticalAt=_clock.elapsed()+t.opt.criticalInterval*1000LL;
        }
      } else if(t.remaining<=1){t.criticalPlayer->stop();t.nextCriticalAt=0;}
      else if(t.remaining>t.opt.criticalAt) t.nextCriticalAt=0;
      render(i);
      if(t.remaining<=0 && !t.opt.countUpAfterZero){
        t.remaining=0;t.running=false;t.completed=true;t.status->setText(tr("Complete"));
        t.autoResetDeadline=t.opt.autoReset?_clock.elapsed()+t.opt.autoResetDelay*1000LL:0;
        playSound(i);saveState(i,t);
      }
    }
  }
  const SkinManager* _skinManager=nullptr;
  QWidget* _panel=nullptr;QTimer* _tick=nullptr;QElapsedTimer _clock;std::array<TimerState,5> _timers;
};

MultiCountdownPluginFactory::~MultiCountdownPluginFactory(){delete _sharedInstance;_sharedInstance=nullptr;}
void MultiCountdownPluginFactory::init(Context&& ctx){
  Q_UNUSED(ctx);
  delete _sharedInstance;
  _sharedInstance=nullptr;
  _sharedId.reset();
}
ClockPluginInstance* MultiCountdownPluginFactory::instance(size_t idx){
  if(!_sharedInstance){_sharedInstance=new MultiCountdownInstance();_sharedId=idx;}
  return (_sharedId && *_sharedId==idx)?_sharedInstance:nullptr;
}
void MultiCountdownPluginFactory::configure(QWidget* parent,size_t idx){
  Q_UNUSED(parent);
  if(!_sharedInstance){_sharedInstance=new MultiCountdownInstance();_sharedId=idx;}
  if(_sharedId && *_sharedId==idx)_sharedInstance->startup();
}
#include "multi_countdown_plugin.moc"
