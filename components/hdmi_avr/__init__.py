import esphome.codegen as cg
from esphome.components import hdmi_cec, media_player, script, select, text, text_sensor
import esphome.config_validation as cv
from esphome.const import (
    CONF_DEFAULT,
    CONF_ID,
    CONF_NAME,
    ENTITY_CATEGORY_CONFIG,
)
from esphome.core import ID

DEPENDENCIES = ["hdmi_cec", "api"]
AUTO_LOAD = ["media_player", "select", "text", "text_sensor"]

CONF_CEC_ID = "cec_id"
CONF_AUDIO_ADDRESS = "audio_address"
CONF_VOLUME_SCRIPT = "volume_script"
CONF_SOURCE_SENSOR = "source_sensor"
CONF_INPUTS = "inputs"
CONF_PHYSICAL_ADDRESS = "physical_address"
CONF_MEDIA_PLAYER = "media_player"
CONF_SOURCE_SELECT = "source_select"

hdmi_avr_ns = cg.esphome_ns.namespace("hdmi_avr")
HdmiAvr = hdmi_avr_ns.class_("HdmiAvr", cg.Component)
HdmiAvrName = hdmi_avr_ns.class_("HdmiAvrName", text.Text, cg.Component)
HdmiAvrSelect = hdmi_avr_ns.class_("HdmiAvrSelect", select.Select, cg.Component)
HdmiAvrPlayer = hdmi_avr_ns.class_("HdmiAvrPlayer", media_player.MediaPlayer, cg.Component)


def _physical_address(value):
    value = cv.string_strict(value)
    parts = value.split(".")
    if len(parts) != 4:
        raise cv.Invalid("physical_address must look like 3.1.0.0")
    digits = []
    for part in parts:
        if len(part) != 1 or part.upper() not in "0123456789ABCDEF":
            raise cv.Invalid("physical_address must look like 3.1.0.0")
        digits.append(int(part, 16))
    return (digits[0] << 12) | (digits[1] << 8) | (digits[2] << 4) | digits[3]


INPUT_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(HdmiAvrName),
        cv.Required(CONF_PHYSICAL_ADDRESS): _physical_address,
        cv.Optional(CONF_DEFAULT, default=""): cv.string,
        cv.Optional(CONF_NAME): cv.string,
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(HdmiAvr),
        cv.Required(CONF_CEC_ID): cv.use_id(hdmi_cec.HDMICEC),
        cv.Optional(CONF_AUDIO_ADDRESS, default=0x05): cv.hex_int_range(min=0, max=15),
        cv.Required(CONF_VOLUME_SCRIPT): cv.use_id(script.Script),
        cv.Required(CONF_SOURCE_SENSOR): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_MEDIA_PLAYER): media_player.media_player_schema(HdmiAvrPlayer),
        cv.Required(CONF_SOURCE_SELECT): select.select_schema(HdmiAvrSelect),
        cv.Required(CONF_INPUTS): cv.ensure_list(INPUT_SCHEMA),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    hub = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(hub, config)

    cec = await cg.get_variable(config[CONF_CEC_ID])
    cg.add(hub.set_cec(cec))
    cg.add(hub.set_audio_address(config[CONF_AUDIO_ADDRESS]))
    volume_script = await cg.get_variable(config[CONF_VOLUME_SCRIPT])
    cg.add(hub.set_volume_script(volume_script))
    source_sensor = await cg.get_variable(config[CONF_SOURCE_SENSOR])
    cg.add(hub.set_source_sensor(source_sensor))

    player_config = config[CONF_MEDIA_PLAYER]
    player = cg.new_Pvariable(player_config[CONF_ID])
    cg.add(player.set_parent(hub))
    await cg.register_component(player, player_config)
    await media_player.register_media_player(player, player_config)
    cg.add(hub.set_player(player))

    select_config = config[CONF_SOURCE_SELECT]
    source_select = cg.new_Pvariable(select_config[CONF_ID])
    cg.add(source_select.set_parent(hub))
    await cg.register_component(source_select, select_config)
    options = []
    for item in config[CONF_INPUTS]:
        pa = item[CONF_PHYSICAL_ADDRESS]
        dotted = f"{(pa >> 12) & 0xF:X}.{(pa >> 8) & 0xF:X}.{(pa >> 4) & 0xF:X}.{pa & 0xF:X}"
        options.append(item.get(CONF_DEFAULT) or dotted)
    await select.register_select(source_select, select_config, options=options or ["unknown"])
    cg.add(hub.set_select(source_select))

    for item in config[CONF_INPUTS]:
        pa = item[CONF_PHYSICAL_ADDRESS]
        dotted = f"{(pa >> 12) & 0xF:X}.{(pa >> 8) & 0xF:X}.{(pa >> 4) & 0xF:X}.{pa & 0xF:X}"
        name_schema = text.text_schema(
            HdmiAvrName, entity_category=ENTITY_CATEGORY_CONFIG, mode="TEXT"
        )
        name_config = name_schema(
            {
                CONF_ID: item[CONF_ID],
                CONF_NAME: item.get(CONF_NAME) or f"Input name {dotted}",
            }
        )
        name_var = cg.new_Pvariable(item[CONF_ID])
        cg.add(name_var.set_parent(hub))
        cg.add(name_var.set_default_name(item[CONF_DEFAULT]))
        await cg.register_component(name_var, name_config)
        await text.register_text(name_var, name_config, min_length=0, max_length=32)
        cg.add(hub.add_input(pa, name_var))
