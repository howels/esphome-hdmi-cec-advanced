# esphome-hdmi-cec-advanced

ESPHome component `hdmi_avr` for an HDMI-CEC audio system. The adapter publishes a Home Assistant media player for power, volume, mute, play, pause, next and previous, plus an input select and renameable input names.

The repository is `https://github.com/howels/esphome-hdmi-cec-advanced`. Clone it with `git@github.com:howels/esphome-hdmi-cec-advanced.git`.

The example targets the SMLIGHT SLWF-08 and a Sony STR-DN1060. CEC receive, absolute volume stepping and the menu keys still live in the example YAML. The component owns the media player, the input names and the input select.

## Requirements

- ESPHome with the `hdmi_cec` component
- An HDMI-CEC adapter on the same bus as the amplifier
- `secrets.yaml` beside the example, with the keys named in that file

Copy `examples/secrets.yaml.example` to `examples/secrets.yaml` and fill in local values. Do not commit `secrets.yaml`.

## Example

From this repository:

```bash
esphome compile examples/slwf-08.yaml
```

The media player accepts a volume level from 0 to 100. At boot the component sends Set Audio Volume Level (`0x73`) with operand `0x7F`, which CEC 2.1 defines as no volume change. If the amplifier Feature Aborts that opcode, volume changes step Volume Up (`0x41`) and Volume Down (`0x42`) and read Report Audio Status (`0x7A`). If the probe is not aborted, later absolute sets use `0x73`. The tested STR-DN1060 Feature Aborts `0x73` with reason `0x00`, so that amplifier uses the volume keys.

Play, pause, next and previous are CEC User Control codes. Play is `0x44`, Pause is `0x46`, Forward is `0x4B` and Backward is `0x4C`. A play/pause toggle sends Pause-Play Function `0x61`. Those keys go to the logical address that last sent Active Source (`0x82`). If no Active Source has been seen, they go to the TV at logical address 0. They do not go to the audio system.

Input names are Home Assistant text entities. The Input select shows the friendly name when one is set, otherwise the physical address. Duplicate names fall back to the address.

`audio_address` defaults to CEC Audio System address 5. On the tested amplifier, menu keys go to Tuner address 3.

## Configuration

```yaml
external_components:
  - source: github://howels/esphome-hdmi-cec-advanced
    components: [hdmi_avr]

hdmi_avr:
  id: avr
  cec_id: cec
  audio_address: 0x05
  volume_script: amp_set_volume
  source_sensor: amp_source_sensor
  media_player:
    name: "STR-DN1060"
  source_select:
    name: "Input"
  inputs:
    - physical_address: "0.0.0.0"
      default: "TV (ARC)"
    - physical_address: "3.1.0.0"
      default: "SATV/CD"
```

`github://howels/esphome-hdmi-cec-advanced` is the ESPHome source for `git@github.com:howels/esphome-hdmi-cec-advanced.git`. A local checkout can replace that source with `type: local` and `path` set to the checkout `components` directory.

`volume_script` must accept one `int` level. The boot probe calls that script only when `0x73` is unavailable. `inputs` lists the physical addresses the select can choose. The component sends CEC frames from the logical address of `cec_id`. The example YAML must pass Feature Abort frames from the audio system to `note_feature_abort`, and Active Source frames to `note_active_source`.

## Licence

The C++ sources follow the ESPHome runtime licence, GPLv3. The Python configuration code follows the ESPHome Python licence, MIT. See `LICENSE`.

## Attributions

- [ESPHome](https://esphome.io/) provides the device framework, media player, select and text entities.
- [Palakis/esphome-hdmi-cec](https://github.com/Palakis/esphome-hdmi-cec) is the HDMI-CEC component used by the example. Palakis later marked that repository unmaintained. ESPHome 2026.11.0 and later include a native `hdmi_cec` component by Jos Van Eijndhoven.
- The example YAML follows the SLWF-08 pinout published by [SMLIGHT](https://smlight.tech/products/slwf-08): ESP8266, CEC on GPIO14.
- HDMI-CEC opcodes follow the HDMI CEC specification from the HDMI Forum.
- Sony and STR-DN1060 are trademarks of Sony Group Corporation. This repository is not affiliated with Sony.
- Home Assistant is a project of the Open Home Foundation. The media player is published so Music Assistant can set volume without a separate helper.
