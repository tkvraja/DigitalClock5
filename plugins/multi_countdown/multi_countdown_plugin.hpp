// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "plugin/clock_plugin.hpp"
#include <map>
#include <optional>

class MultiCountdownInstance;

class MultiCountdownPluginFactory final : public ClockPlugin
{
  Q_OBJECT
  Q_PLUGIN_METADATA(IID ClockPlugin_IId FILE "multi_countdown.json")
  Q_INTERFACES(ClockPlugin)
public:
  ~MultiCountdownPluginFactory() override;
  void init(Context&& ctx) override;
  QString name() const override { return tr("MultiCountdown"); }
  QString description() const override {
    return tr("Five independent floating countdown overlays with an operator panel.");
  }
  ClockPluginInstance* instance(size_t idx) override;
  void configure(QWidget* parent, size_t idx) override;

private:
  MultiCountdownInstance* _sharedInstance = nullptr;
  std::optional<size_t> _sharedId;
};
