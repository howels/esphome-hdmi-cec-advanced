#include "hdmi_avr.h"

#include <cstdio>
#include <cstring>

#include "esphome/components/api/api_server.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome::hdmi_avr {

static const char *const TAG = "hdmi_avr";

void HdmiAvrName::setup() {
  char stored[33];
  memset(stored, 0, sizeof(stored));
  this->pref_ = global_preferences->make_preference<char[33]>(this->get_object_id_hash());
  std::string value = this->default_name_ == nullptr ? "" : this->default_name_;
  if (this->pref_.load(&stored)) {
    stored[32] = '\0';
    value = stored;
  }
  this->publish_state(value);
}

void HdmiAvrName::dump_config() { LOG_TEXT("", "HDMI AVR input name", this); }

void HdmiAvrName::control(const std::string &value) {
  std::string trimmed = value;
  if (trimmed.size() > 32) {
    trimmed.resize(32);
  }
  char stored[33];
  memset(stored, 0, sizeof(stored));
  strncpy(stored, trimmed.c_str(), 32);
  this->pref_.save(&stored);
  this->publish_state(trimmed);
  if (this->parent_ != nullptr) {
    this->parent_->rebuild_labels();
  }
}

void HdmiAvrSelect::dump_config() { LOG_SELECT("", "HDMI AVR input", this); }

void HdmiAvrSelect::control(const std::string &value) {
  if (this->parent_ != nullptr) {
    this->parent_->select_label(value);
  }
}

media_player::MediaPlayerTraits HdmiAvrPlayer::get_traits() {
  auto traits = media_player::MediaPlayerTraits();
  traits.clear_feature_flags(media_player::MediaPlayerEntityFeature::PLAY_MEDIA |
                             media_player::MediaPlayerEntityFeature::BROWSE_MEDIA |
                             media_player::MediaPlayerEntityFeature::STOP |
                             media_player::MediaPlayerEntityFeature::MEDIA_ANNOUNCE);
  traits.add_feature_flags(media_player::MediaPlayerEntityFeature::VOLUME_STEP |
                           media_player::MediaPlayerEntityFeature::PLAY |
                           media_player::MediaPlayerEntityFeature::PAUSE |
                           media_player::MediaPlayerEntityFeature::NEXT_TRACK |
                           media_player::MediaPlayerEntityFeature::PREVIOUS_TRACK);
  traits.set_supports_turn_off_on(true);
  return traits;
}

bool HdmiAvrPlayer::is_muted() const { return this->parent_ != nullptr && this->parent_->is_muted(); }

void HdmiAvrPlayer::dump_config() { ESP_LOGCONFIG(TAG, "HDMI AVR media player"); }

void HdmiAvrPlayer::control(const media_player::MediaPlayerCall &call) {
  if (this->parent_ == nullptr) {
    return;
  }
  if (call.get_volume().has_value()) {
    this->parent_->set_volume_level(*call.get_volume());
  }
  if (!call.get_command().has_value()) {
    return;
  }
  switch (*call.get_command()) {
    case media_player::MEDIA_PLAYER_COMMAND_VOLUME_UP:
      this->parent_->volume_step(true);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_VOLUME_DOWN:
      this->parent_->volume_step(false);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_MUTE:
      this->parent_->set_muted(true);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_UNMUTE:
      this->parent_->set_muted(false);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_TURN_ON:
      this->parent_->set_power(true);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_TURN_OFF:
      this->parent_->set_power(false);
      break;
    case media_player::MEDIA_PLAYER_COMMAND_PLAY:
      this->parent_->play();
      break;
    case media_player::MEDIA_PLAYER_COMMAND_PAUSE:
      this->parent_->pause();
      break;
    case media_player::MEDIA_PLAYER_COMMAND_TOGGLE:
      this->parent_->play_pause();
      break;
    case media_player::MEDIA_PLAYER_COMMAND_NEXT:
      this->parent_->next_track();
      break;
    case media_player::MEDIA_PLAYER_COMMAND_PREVIOUS:
      this->parent_->previous_track();
      break;
    default:
      break;
  }
}

void HdmiAvr::add_input(uint16_t physical_address, HdmiAvrName *name) {
  HdmiAvrInput input;
  input.physical_address = physical_address;
  input.name = name;
  input.address_text = this->address_text_(physical_address);
  this->inputs_.push_back(input);
}

void HdmiAvr::setup() {
  this->pa_pref_ = global_preferences->make_preference<uint16_t>(0xA7C0A001);
  uint16_t stored = 0xFFFF;
  if (this->pa_pref_.load(&stored)) {
    this->current_pa_ = stored;
  }
  this->rebuild_labels();
  this->api_ready_ = true;
  // CEC is up after the hardware components. Probe after the amplifier has answered status.
  this->set_timeout("volume_probe", 2500, [this]() { this->start_volume_probe_(); });
}

void HdmiAvr::dump_config() {
  ESP_LOGCONFIG(TAG, "HDMI AVR CEC controller");
  ESP_LOGCONFIG(TAG, "  Audio address: 0x%02X", this->audio_address_);
  ESP_LOGCONFIG(TAG, "  Fast volume: %s", this->probe_done_ ? (this->fast_volume_ ? "yes" : "no") : "probing");
}

std::string HdmiAvr::address_text_(uint16_t physical_address) const {
  char buf[16];
  snprintf(buf, sizeof(buf), "%X.%X.%X.%X", (physical_address >> 12) & 0x0F, (physical_address >> 8) & 0x0F,
           (physical_address >> 4) & 0x0F, physical_address & 0x0F);
  return buf;
}

std::string HdmiAvr::label_for_(const HdmiAvrInput &input) const {
  if (input.name != nullptr && !input.name->state.empty()) {
    return input.name->state;
  }
  return input.address_text;
}

HdmiAvrInput *HdmiAvr::find_address_(uint16_t physical_address) {
  for (auto &input : this->inputs_) {
    if (input.physical_address == physical_address) {
      return &input;
    }
  }
  return nullptr;
}

HdmiAvrInput *HdmiAvr::find_label_(const std::string &label) {
  for (auto &input : this->inputs_) {
    if (input.label == label || input.address_text == label) {
      return &input;
    }
  }
  return nullptr;
}

void HdmiAvr::rebuild_labels() {
  std::vector<std::string> labels;
  labels.reserve(this->inputs_.size());
  for (auto &input : this->inputs_) {
    input.label = this->label_for_(input);
    labels.push_back(input.label);
  }
  // Duplicate friendly names cannot be selected, so fall back to the address.
  for (size_t i = 0; i < this->inputs_.size(); i++) {
    size_t matches = 0;
    for (const auto &label : labels) {
      if (label == labels[i]) {
        matches++;
      }
    }
    if (matches > 1) {
      this->inputs_[i].label = this->inputs_[i].address_text;
    }
  }

  this->option_ptrs_.clear();
  for (const auto &input : this->inputs_) {
    this->option_ptrs_.push_back(input.label.c_str());
  }
  if (this->select_ != nullptr) {
    this->select_->traits.set_options(
        select::SelectOptions(this->option_ptrs_.data(), this->option_ptrs_.size()));
  }
  std::string joined;
  for (const auto &input : this->inputs_) {
    if (!joined.empty()) {
      joined.push_back('\n');
    }
    joined += input.label;
  }
  const bool options_changed = joined != this->published_options_;
  this->published_options_ = joined;
  this->publish_source_();
  // Home Assistant reads select options only when the API reconnects.
  if (options_changed && this->api_ready_) {
    this->set_timeout("refresh_api", 400, [this]() { this->refresh_api_clients_(); });
  }
}

void HdmiAvr::refresh_api_clients_() {
#ifdef USE_API
  if (api::global_api_server == nullptr) {
    return;
  }
  for (const auto &conn : api::global_api_server->active_clients()) {
    if (conn) {
      conn->on_fatal_error();
    }
  }
#endif
}

void HdmiAvr::publish_source_() {
  HdmiAvrInput *input = this->find_address_(this->current_pa_);
  std::string shown;
  if (input != nullptr) {
    shown = input->label;
    if (this->select_ != nullptr) {
      this->select_->publish_state(shown);
    }
  } else if (this->current_pa_ != 0xFFFF) {
    shown = this->address_text_(this->current_pa_);
  } else {
    shown = "unknown";
  }
  if (this->source_sensor_ != nullptr) {
    this->source_sensor_->publish_state(shown);
  }
}

void HdmiAvr::save_physical_address_() {
  if (this->current_pa_ != 0xFFFF) {
    this->pa_pref_.save(&this->current_pa_);
  }
}

void HdmiAvr::note_physical_address(uint8_t hi, uint8_t lo) {
  this->current_pa_ = (static_cast<uint16_t>(hi) << 8) | lo;
  this->save_physical_address_();
  this->publish_source_();
}

void HdmiAvr::note_active_source(uint8_t logical, uint8_t hi, uint8_t lo) {
  if (logical < 0x0F) {
    this->active_logical_ = logical;
  }
  this->note_physical_address(hi, lo);
}

void HdmiAvr::note_tv_arc() { this->note_active_source(0x00, 0x00, 0x00); }

void HdmiAvr::select_label(const std::string &label) {
  HdmiAvrInput *input = this->find_label_(label);
  if (input == nullptr) {
    ESP_LOGW(TAG, "Unknown input %s", label.c_str());
    return;
  }
  this->current_pa_ = input->physical_address;
  this->active_logical_ = 0xFF;
  this->save_physical_address_();
  this->send_(0x0F, {0x86, static_cast<uint8_t>((input->physical_address >> 8) & 0xFF),
                    static_cast<uint8_t>(input->physical_address & 0xFF)});
  this->publish_source_();
}

void HdmiAvr::adopt_label(const std::string &label) {
  if (this->current_pa_ != 0xFFFF || label.empty() || label == "unknown") {
    return;
  }
  HdmiAvrInput *input = this->find_label_(label);
  if (input == nullptr) {
    return;
  }
  this->current_pa_ = input->physical_address;
  this->save_physical_address_();
  this->publish_source_();
}

void HdmiAvr::note_feature_abort(uint8_t source, uint8_t opcode, uint8_t reason) {
  if (source != this->audio_address_ || opcode != 0x73) {
    return;
  }
  if (!this->probe_pending_) {
    if (this->fast_volume_) {
      ESP_LOGI(TAG, "Late Feature Abort for Set Audio Volume Level, reason 0x%02X", reason);
      this->finish_volume_probe_(false);
    }
    return;
  }
  this->cancel_timeout("volume_probe_wait");
  // 0x01 is "not in correct mode". Retry when the amplifier is on.
  if (reason == 0x01 && this->probe_attempts_ < 3) {
    this->probe_pending_ = false;
    ESP_LOGI(TAG, "Set Audio Volume Level not ready, retrying probe");
    this->set_timeout("volume_probe", 2000, [this]() { this->start_volume_probe_(); });
    return;
  }
  // 0x03 is an invalid operand. CEC 2.1 uses 0x7F as a no-change probe; retry with the current level.
  if (reason == 0x03 && this->probe_level_ == 0x7F && this->volume_ >= 0 && this->volume_ <= 100) {
    this->probe_pending_ = false;
    ESP_LOGI(TAG, "Set Audio Volume Level rejected 0x7F, probing with the current level");
    this->send_volume_probe_(static_cast<uint8_t>(this->volume_));
    return;
  }
  ESP_LOGI(TAG, "Set Audio Volume Level aborted, reason 0x%02X", reason);
  this->finish_volume_probe_(false);
}

void HdmiAvr::start_volume_probe_() {
  if (this->probe_done_ || this->probe_pending_) {
    return;
  }
  this->send_(this->audio_address_, {0x71});
  this->set_timeout("volume_probe_status", 400, [this]() {
    if (this->probe_done_ || this->probe_pending_) {
      return;
    }
    this->send_volume_probe_(0x7F);
  });
}

void HdmiAvr::send_volume_probe_(uint8_t level) {
  this->probe_pending_ = true;
  this->probe_level_ = level;
  this->probe_attempts_++;
  ESP_LOGI(TAG, "Probing Set Audio Volume Level with 0x%02X", level);
  this->send_(this->audio_address_, {0x73, level});
  this->set_timeout("volume_probe_wait", 1000, [this]() {
    if (!this->probe_pending_) {
      return;
    }
    // A follower that does not support a directed message shall Feature Abort.
    this->finish_volume_probe_(true);
  });
}

void HdmiAvr::finish_volume_probe_(bool supported) {
  this->probe_pending_ = false;
  this->probe_done_ = true;
  this->fast_volume_ = supported;
  ESP_LOGI(TAG, "Fast volume %s", supported ? "enabled" : "disabled, using volume up/down");
}

void HdmiAvr::set_status(bool power_on, int volume, bool muted) {
  this->power_on_ = power_on;
  this->volume_ = volume;
  this->muted_ = muted;
  if (this->player_ == nullptr) {
    return;
  }
  this->player_->state = power_on ? media_player::MEDIA_PLAYER_STATE_ON : media_player::MEDIA_PLAYER_STATE_OFF;
  if (volume >= 0) {
    this->player_->volume = volume / 100.0f;
  }
  this->player_->publish_state();
}

void HdmiAvr::set_volume_direct_(int level) {
  this->send_(this->audio_address_, {0x73, static_cast<uint8_t>(level)});
  this->set_timeout("volume_status", 250, [this]() { this->send_(this->audio_address_, {0x71}); });
}

void HdmiAvr::set_volume_stepped_(int level) {
  if (this->volume_script_ != nullptr) {
    this->volume_script_->execute(level);
  }
}

void HdmiAvr::set_volume_level(float level) {
  int target = static_cast<int>(level * 100.0f + 0.5f);
  if (target < 0) {
    target = 0;
  }
  if (target > 100) {
    target = 100;
  }
  if (this->fast_volume_) {
    this->set_volume_direct_(target);
    return;
  }
  this->set_volume_stepped_(target);
}

void HdmiAvr::volume_step(bool up) {
  this->send_key_(this->audio_address_, up ? 0x41 : 0x42);
  this->set_timeout("volume_status", 250, [this]() { this->send_(this->audio_address_, {0x71}); });
}

void HdmiAvr::set_muted(bool muted) {
  if (this->muted_ == muted) {
    return;
  }
  this->send_key_(this->audio_address_, 0x43);
  this->set_timeout("mute_status", 250, [this]() { this->send_(this->audio_address_, {0x71}); });
}

void HdmiAvr::play() { this->transport_key_(0x44); }

void HdmiAvr::pause() { this->transport_key_(0x46); }

void HdmiAvr::play_pause() { this->transport_key_(0x61); }

void HdmiAvr::next_track() { this->transport_key_(0x4B); }

void HdmiAvr::previous_track() { this->transport_key_(0x4C); }

void HdmiAvr::set_power(bool on) {
  if (on) {
    this->send_(this->audio_address_, {0x44, 0x6D});
    this->set_timeout("power_on_release", 120, [this]() { this->send_(this->audio_address_, {0x45}); });
  } else {
    this->send_(this->audio_address_, {0x36});
  }
  this->set_timeout("power_status", 400, [this]() { this->send_(this->audio_address_, {0x8F}); });
}

uint8_t HdmiAvr::source_address_() {
  if (this->cec_ != nullptr) {
    return this->cec_->address();
  }
  return 0x0F;
}

void HdmiAvr::send_(uint8_t destination, const std::vector<uint8_t> &data) {
  if (this->cec_ != nullptr) {
    this->cec_->send(this->source_address_(), destination, data);
  }
}

void HdmiAvr::send_key_(uint8_t destination, uint8_t code) {
  this->send_(destination, {0x44, code});
  // A shared timeout name would cancel the previous release if two keys overlap.
  char timeout_name[16];
  snprintf(timeout_name, sizeof(timeout_name), "key_rel_%u", this->key_release_seq_++);
  this->set_timeout(timeout_name, 120, [this, destination]() { this->send_(destination, {0x45}); });
}

void HdmiAvr::transport_key_(uint8_t code) {
  const uint8_t destination = this->playback_address_();
  ESP_LOGI(TAG, "Transport key 0x%02X to logical address 0x%02X", code, destination);
  this->send_key_(destination, code);
}

uint8_t HdmiAvr::playback_address_() const {
  // Playback keys belong to the active source. The TV is the fallback remote target.
  if (this->active_logical_ < 0x0F) {
    return this->active_logical_;
  }
  return 0x00;
}

}  // namespace esphome::hdmi_avr
