"""Lazy Invaders - hidden game for the Lazy Desk Buddy screen builds.

Hold the left and right buttons together for 2 seconds to start it, and again to leave.
"""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome import automation
from esphome.components import binary_sensor, display
from esphome.const import CONF_ID, CONF_TRIGGER_ID

CODEOWNERS = ["@LazyTechGeek"]
DEPENDENCIES = ["display"]
AUTO_LOAD = []

CONF_DISPLAY = "display"
CONF_LEFT = "left_button"
CONF_RIGHT = "right_button"
CONF_FIRE = "fire_button"
CONF_SOUND = "sound"
CONF_COMBO_TIME = "combo_time"
CONF_FRAME_TIME = "frame_time"
CONF_ON_GAME_START = "on_game_start"
CONF_ON_GAME_END = "on_game_end"

lazy_invaders_ns = cg.esphome_ns.namespace("lazy_invaders")
LazyInvaders = lazy_invaders_ns.class_("LazyInvaders", cg.Component)
GameStartTrigger = lazy_invaders_ns.class_("GameStartTrigger", automation.Trigger.template())
GameEndTrigger = lazy_invaders_ns.class_("GameEndTrigger", automation.Trigger.template())
IsActiveCondition = lazy_invaders_ns.class_("IsActiveCondition", automation.Condition)
StartAction = lazy_invaders_ns.class_("StartAction", automation.Action)
StopAction = lazy_invaders_ns.class_("StopAction", automation.Action)

rtttl_ns = cg.esphome_ns.namespace("rtttl")
Rtttl = rtttl_ns.class_("Rtttl", cg.Component)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(LazyInvaders),
        cv.Required(CONF_DISPLAY): cv.use_id(display.Display),
        cv.Required(CONF_LEFT): cv.use_id(binary_sensor.BinarySensor),
        cv.Required(CONF_RIGHT): cv.use_id(binary_sensor.BinarySensor),
        cv.Required(CONF_FIRE): cv.use_id(binary_sensor.BinarySensor),
        cv.Optional(CONF_SOUND): cv.use_id(Rtttl),
        cv.Optional(CONF_COMBO_TIME, default="2s"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_FRAME_TIME, default="40ms"): cv.positive_time_period_milliseconds,
        cv.Optional(CONF_ON_GAME_START): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(GameStartTrigger)}
        ),
        cv.Optional(CONF_ON_GAME_END): automation.validate_automation(
            {cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(GameEndTrigger)}
        ),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_display(await cg.get_variable(config[CONF_DISPLAY])))
    cg.add(
        var.set_buttons(
            await cg.get_variable(config[CONF_LEFT]),
            await cg.get_variable(config[CONF_FIRE]),
            await cg.get_variable(config[CONF_RIGHT]),
        )
    )
    cg.add(var.set_combo_time(config[CONF_COMBO_TIME]))
    cg.add(var.set_frame_time(config[CONF_FRAME_TIME]))
    if CONF_SOUND in config:
        cg.add_define("USE_LAZY_INVADERS_SOUND")
        cg.add(var.set_sound(await cg.get_variable(config[CONF_SOUND])))
    for conf in config.get(CONF_ON_GAME_START, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [], conf)
    for conf in config.get(CONF_ON_GAME_END, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(trigger, [], conf)


LAZY_INVADERS_ACTION_SCHEMA = automation.maybe_simple_id({cv.GenerateID(): cv.use_id(LazyInvaders)})


@automation.register_condition("lazy_invaders.is_active", IsActiveCondition, LAZY_INVADERS_ACTION_SCHEMA)
async def is_active_to_code(config, condition_id, template_arg, args):
    var = cg.new_Pvariable(condition_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


@automation.register_action("lazy_invaders.start", StartAction, LAZY_INVADERS_ACTION_SCHEMA, synchronous=True)
async def start_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


@automation.register_action("lazy_invaders.stop", StopAction, LAZY_INVADERS_ACTION_SCHEMA, synchronous=True)
async def stop_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var
