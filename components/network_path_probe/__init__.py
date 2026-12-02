"""Opt-in laboratory instrumentation. Never part of release firmware."""
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

DEPENDENCIES = ["wifi", "web_server"]
AUTO_LOAD = ["json", "web_server_base"]
ns = cg.esphome_ns.namespace("network_path_probe")
NetworkPathProbe = ns.class_("NetworkPathProbe", cg.Component)
CONFIG_SCHEMA = cv.Schema({
    cv.GenerateID(): cv.declare_id(NetworkPathProbe),
    cv.Optional("load_gateway_wifi", default=False): cv.boolean,
    cv.Optional("mirror_gateway_paths", default=False): cv.boolean,
    cv.Optional("protocols", default=0): cv.int_range(min=0, max=7),
}).extend(cv.COMPONENT_SCHEMA)

async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_load_gateway_wifi(config["load_gateway_wifi"]))
    cg.add(var.set_mirror_gateway_paths(config["mirror_gateway_paths"]))
    cg.add(var.set_protocols(config["protocols"]))
    for symbol in ["esp_netif_receive", "esp_netif_transmit", "esp_netif_transmit_wrap", "ethernet_input"]:
        cg.add_build_flag(f"-Wl,--wrap={symbol}")
