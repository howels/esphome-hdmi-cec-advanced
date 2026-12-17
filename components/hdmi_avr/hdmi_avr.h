#pragma once

#include <string>
#include <vector>

#include "esphome/components/hdmi_cec/hdmi_cec.h"
#include "esphome/components/media_player/media_player.h"
#include "esphome/components/script/script.h"
#include "esphome/components/select/select.h"
#include "esphome/components/text/text.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

namespace esphome::hdmi_avr {

class HdmiAvr;

class HdmiAvrName : public text::Text, public Component {
 public:
  void set_parent(HdmiAvr *parent) { this->parent_ = parent; }
  void set_default_name(const char *name) { this->default_name_ = name; }
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE; }

 protected:
  void control(const std::string &value) override;
  HdmiAvr *parent_{nullptr};
  const char *default_name_{""};
  ESPPreferenceObject pref_;
};

class HdmiAvrSelect : public select::Select, public Component {
 public:
  void set_parent(HdmiAvr *parent) { this->parent_ = parent; }
  void dump_config() override;

 protected:
  void control(const std::string &value) override;
  HdmiAvr *parent_{nullptr};
};

class HdmiAvrPlayer : public media_player::MediaPlayer, public Component {
 public:
  void set_parent(HdmiAvr *parent) { this->parent_ = parent; }
  media_player::MediaPlayerTraits get_traits() override;
  bool is_muted() const override;
  void dump_config() override;

 protected:
  void control(const media_player::MediaPlayerCall &call) override;
  HdmiAvr *parent_{nullptr};
};

struct HdmiAvrInput {
  uint16_t physical_address{0};
  HdmiAvrName *name{nullptr};
  std::string address_text;
  std::string label;
};

class HdmiAvr : public Component {
 public:
  void set_cec(hdmi_cec::HDMICEC *cec) { this->cec_ = cec; }
  void set_audio_address(uint8_t address) { this->audio_address_ = address; }
  void set_player(HdmiAvrPlayer *player) { this->player_ = player; }
  void set_select(HdmiAvrSelect *select) { this->select_ = select; }
  void set_source_sensor(text_sensor::TextSensor *sensor) { this->source_sensor_ = sensor; }
  void set_volume_script(script::Script<int> *script) { this->volume_script_ = script; }
  void add_input(uint16_t physical_address, HdmiAvrName *name);

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  void note_physical_address(uint8_t hi, uint8_t lo);
  void note_active_source(uint8_t logical, uint8_t hi, uint8_t lo);
  void note_tv_arc();
  void set_status(bool power_on, int volume, bool muted);
  void rebuild_labels();
  void select_label(const std::string &label);
  void adopt_label(const std::string &label);
  void set_volume_level(float level);
  void volume_step(bool up);
  void set_muted(bool muted);
  void set_power(bool on);
  void play();
  void pause();
  void play_pause();
  void next_track();
  void previous_track();
  void note_feature_abort(uint8_t source, uint8_t opcode, uint8_t reason);
  bool is_muted() const { return this->muted_; }

 protected:
  std::string address_text_(uint16_t physical_address) const;
  std::string label_for_(const HdmiAvrInput &input) const;
  HdmiAvrInput *find_label_(const std::string &label);
  HdmiAvrInput *find_address_(uint16_t physical_address);
  void publish_source_();
  void save_physical_address_();
  void refresh_api_clients_();
  void send_(uint8_t destination, const std::vector<uint8_t> &data);
  void send_key_(uint8_t destination, uint8_t code);
  void transport_key_(uint8_t code);
  uint8_t source_address_();
  uint8_t playback_address_() const;
  void start_volume_probe_();
  void send_volume_probe_(uint8_t level);
  void finish_volume_probe_(bool supported);
  void set_volume_direct_(int level);
  void set_volume_stepped_(int level);

  hdmi_cec::HDMICEC *cec_{nullptr};
  uint8_t audio_address_{0x05};
  uint8_t probe_level_{0x7F};
  uint8_t probe_attempts_{0};
  HdmiAvrPlayer *player_{nullptr};
  HdmiAvrSelect *select_{nullptr};
  text_sensor::TextSensor *source_sensor_{nullptr};
  script::Script<int> *volume_script_{nullptr};
  std::vector<HdmiAvrInput> inputs_;
  std::vector<const char *> option_ptrs_;
  ESPPreferenceObject pa_pref_;
  std::string published_options_;
  uint16_t current_pa_{0xFFFF};
  uint8_t active_logical_{0xFF};
  uint8_t key_release_seq_{0};
  bool api_ready_{false};
  bool power_on_{false};
  bool muted_{false};
  bool probe_pending_{false};
  bool probe_done_{false};
  bool fast_volume_{false};
  int volume_{-1};
};

}  // namespace esphome::hdmi_avr
