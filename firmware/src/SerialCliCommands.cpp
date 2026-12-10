/**
 * @file SerialCliCommands.cpp
 * @brief GNSSpot serial CLI commands — implementation
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "SerialCliCommands.h"

#include "Version.h"

#include "AppConfig.h"
#include "BiosBoot.h"
#include "GpsDataHub.h"
#include "MqttPublisher.h"
#include "NmeaServer.h"
#include "StatusCollector.h"
#include "TftDisplay.h"
#include "WiFiManager.h"

#include <ConfigStoreCli.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_system.h>

#include <cstring>
#include <vector>

namespace {

    const char *wifiStateString(WiFiState state) {
        switch (state) {
            case WiFiState::Disconnected:
                return "disconnected";
            case WiFiState::Connecting:
                return "connecting";
            case WiFiState::Connected:
                return "connected";
            case WiFiState::Reconnecting:
                return "reconnecting";
        }
        return "unknown";
    }

    const char *fixString(GPSData::GpsFixType fix) {
        switch (fix) {
            case GPSData::GpsFixType::NONE:
                return "none";
            case GPSData::GpsFixType::D2:
                return "2D";
            case GPSData::GpsFixType::D3:
                return "3D";
        }
        return "unknown";
    }

    char taskStateChar(eTaskState state) {
        switch (state) {
            case eRunning:
            case eReady:
                return 'R';
            case eBlocked:
                return 'B';
            case eSuspended:
                return 'S';
            case eDeleted:
                return 'D';
            default:
                return '?';
        }
    }

    /// Parse argv[2] as on|off; print the usage and return false for any other value
    bool parseOnOff(cli::SerialCli &cli, int argc, char **argv, bool &on, const char *usage) {
        if (argc >= 3 && (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "off") == 0)) {
            on = strcmp(argv[2], "on") == 0;
            return true;
        }
        cli.writef("usage: %s\r\n", usage);
        return false;
    }

    void cmdStatus(cli::SerialCli &cli, const CliContext &ctx) {
        cli.writef("hostname: %s\r\n", ctx.config.store().hostname());
        cli.writef("wifi: %s\r\n", wifiStateString(ctx.wifi.getState()));
        if (ctx.wifi.isConnected()) {
            cli.writef("ip: %s\r\n", WiFi.localIP().toString().c_str());
            cli.writef("ip6: %s\r\n", WiFi.globalIPv6().toString().c_str());
        }
        cli.writef("config ap: %s\r\n", ctx.portal.isApActive() ? ctx.portal.apName() : "off");
        cli.writef("mqtt: %s\r\n", ctx.mqtt.isConnected() ? "connected" : "disconnected");
        cli.writef("nmea: %s, clients %d/%d\r\n", ctx.nmea.isRunning() ? "running" : "stopped",
                   ctx.nmea.getClientCount(), ctx.nmea.getMaxClients());
        const GPSData gps = ctx.gps.getLatestData();
        cli.writef("gnss: fix %s, satellites %u, hdop %.1f\r\n", fixString(gps.FixType),
                   static_cast<unsigned>(gps.Satellites), static_cast<double>(gps.Hdop));
    }

    void cmdWifi(cli::SerialCli &cli, const CliContext &ctx, int argc, char **argv) {
        if (argc < 2 || strcmp(argv[1], "status") == 0) {
            const config::ConfigStore &store = ctx.config.store();
            cli.writef("wifi state: %s\r\n", wifiStateString(ctx.wifi.getState()));
            cli.writef("configured networks: %u\r\n", static_cast<unsigned>(store.wifiNetworkCount()));
            for (size_t i = 0; i < store.wifiNetworkCount(); i++) {
                cli.writef("  [%u] '%s'\r\n", static_cast<unsigned>(i), store.wifiNetwork(i).ssid);
            }
            if (ctx.wifi.isConnected()) {
                cli.writef("sta: ssid='%s', channel=%d, rssi=%d\r\n", WiFi.SSID().c_str(),
                           static_cast<int>(WiFi.channel()), static_cast<int>(WiFi.RSSI()));
                cli.writef("ip: %s\r\n", WiFi.localIP().toString().c_str());
                cli.writef("ip6: %s\r\n", WiFi.globalIPv6().toString().c_str());
                cli.writef("ip6 link-local: %s\r\n", WiFi.linkLocalIPv6().toString().c_str());
            }
            return;
        }
        if (strcmp(argv[1], "scan") == 0) {
            cli.write("scanning...\r\n");
            const int16_t count = WiFi.scanNetworks();
            for (int16_t i = 0; i < count; i++) {
                cli.writef("  %-32s ch %2d rssi %d\r\n", WiFi.SSID(i).c_str(), static_cast<int>(WiFi.channel(i)),
                           static_cast<int>(WiFi.RSSI(i)));
            }
            cli.writef("%d networks\r\n", count < 0 ? 0 : count);
            WiFi.scanDelete();
            return;
        }
        if (strcmp(argv[1], "connect") == 0) {
            ctx.wifi.reconnect();
            cli.write("connect requested\r\n");
            return;
        }
        if (strcmp(argv[1], "disconnect") == 0) {
            ctx.wifi.disconnect();
            cli.write("disconnected; the manager reconnects with the stored networks\r\n");
            return;
        }
        cli.write("usage: wifi status|scan|connect|disconnect\r\n");
    }

    void cmdPortal(cli::SerialCli &cli, const CliContext &ctx, int argc, char **argv) {
        if (argc >= 2 && strcmp(argv[1], "on") == 0) {
            cli.write(ctx.portal.startConfigAp() ? "config AP started\r\n" : "config AP failed\r\n");
        } else if (argc >= 2 && strcmp(argv[1], "off") == 0) {
            ctx.portal.stopConfigAp();
            cli.write("config AP stopped\r\n");
        } else {
            cli.write("usage: portal on|off\r\n");
        }
    }

    void cmdMqtt(cli::SerialCli &cli, const CliContext &ctx, int argc, char **argv) {
        if (argc < 2 || strcmp(argv[1], "status") == 0) {
            cli.writef("mqtt: %s\r\n", ctx.mqtt.isConnected() ? "connected" : "disconnected");
            cli.writef("broker: %s:%d\r\n", ctx.config.getMqttBroker().c_str(), ctx.config.getMqttPort());
            return;
        }
        if (strcmp(argv[1], "connect") == 0) {
            cli.write("connecting MQTT...\r\n");
            ctx.connectMqtt();
            return;
        }
        cli.write("usage: mqtt status|connect\r\n");
    }

    void cmdDisplay(cli::SerialCli &cli, const CliContext &ctx, int argc, char **argv) {
        bool on = false;
        if (argc >= 2 && strcmp(argv[1], "doxfree") == 0) {
            if (parseOnOff(cli, argc, argv, on, "display doxfree on|off")) {
                ctx.status.setDoxFreeEnabled(on);
                cli.write("ok\r\n");
            }
        } else if (argc >= 2 && strcmp(argv[1], "apscreen") == 0) {
            if (parseOnOff(cli, argc, argv, on, "display apscreen on|off")) {
                ctx.status.setShowAPScreen(on);
                cli.write("ok\r\n");
            }
        } else if (argc >= 2 && strcmp(argv[1], "bios") == 0) {
            ctx.biosBoot.begin(ctx.display);
            cli.write("ok\r\n");
        } else {
            cli.write("usage: display doxfree on|off | apscreen on|off | bios\r\n");
        }
    }

    void cmdInfo(cli::SerialCli &cli) {
        cli.writef("version: %s\r\n", Version::FullLabel);
        cli.writef("build: %s\r\n", Version::BuildDate);
        cli.writef("chip: %s rev %u\r\n", ESP.getChipModel(), static_cast<unsigned>(ESP.getChipRevision()));
        cli.writef("idf: %s\r\n", esp_get_idf_version());
    }

    void cmdHeap(cli::SerialCli &cli) {
        cli.writef("free heap: %u\r\n", static_cast<unsigned>(esp_get_free_heap_size()));
        cli.writef("min free heap: %u\r\n", static_cast<unsigned>(esp_get_minimum_free_heap_size()));
        cli.writef("largest block: %u\r\n",
                   static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
    }

    void cmdTasks(cli::SerialCli &cli) {
        std::vector<TaskStatus_t> tasks(uxTaskGetNumberOfTasks());
        configRUN_TIME_COUNTER_TYPE totalRuntime = 0;
        tasks.resize(uxTaskGetSystemState(tasks.data(), tasks.size(), &totalRuntime));

        // Sum the task counters; the 32-bit total wraps on a long uptime
        uint64_t total = 0;
        for (const TaskStatus_t &task : tasks) {
            total += task.ulRunTimeCounter;
        }

        cli.write("name             state  cpu%  prio  stack free\r\n");
        for (const TaskStatus_t &task : tasks) {
            const double cpu = total > 0 ? task.ulRunTimeCounter * 100.0 / total : 0.0;
            cli.writef("%-16s %c     %5.1f%% %4u  %6u\r\n", task.pcTaskName, taskStateChar(task.eCurrentState), cpu,
                       static_cast<unsigned>(task.uxCurrentPriority),
                       static_cast<unsigned>(task.usStackHighWaterMark));
        }
    }

} // namespace

void registerSerialCliCommands(cli::SerialCli &cli, const CliContext &ctx) {
    // hostname and time come from ConfigStore; wifi and factoryreset are replaced below
    config::registerConfigCommands(cli, ctx.config.store());

    cli.registerCommand({"status", [&cli, &ctx](int, char **) { cmdStatus(cli, ctx); },
                         "WiFi, config AP, MQTT, NMEA and GNSS status"});
    cli.registerCommand({"reboot", [&cli](int, char **) {
                             cli.write("rebooting...\r\n");
                             delay(100);
                             ESP.restart();
                         },
                         "Reboot the device"});
    cli.registerCommand({"factoryreset", [&cli, &ctx](int argc, char **argv) {
                             if (argc < 2 || strcmp(argv[1], "confirm") != 0) {
                                 cli.write("erases all settings; run 'factoryreset confirm' to proceed\r\n");
                                 return;
                             }
                             cli.write("erasing settings and rebooting...\r\n");
                             ctx.config.store().factoryReset();
                             delay(100);
                             ESP.restart();
                         },
                         "Erase all settings and reboot: factoryreset confirm"});
    cli.registerCommand({"portal", [&cli, &ctx](int argc, char **argv) { cmdPortal(cli, ctx, argc, argv); },
                         "Start/stop the config AP: portal on|off"});
    cli.registerCommand({"mqtt", [&cli, &ctx](int argc, char **argv) { cmdMqtt(cli, ctx, argc, argv); },
                         "MQTT control: mqtt status|connect"});
    cli.registerCommand({"wifi", [&cli, &ctx](int argc, char **argv) { cmdWifi(cli, ctx, argc, argv); },
                         "WiFi: wifi status|scan|connect|disconnect"});
    cli.registerCommand({"display", [&cli, &ctx](int argc, char **argv) { cmdDisplay(cli, ctx, argc, argv); },
                         "TFT: display doxfree on|off | apscreen on|off | bios"});
    cli.registerCommand({"info", [&cli](int, char **) { cmdInfo(cli); }, "Firmware version and build info"});
    cli.registerCommand({"heap", [&cli](int, char **) { cmdHeap(cli); }, "Free heap overview"});
    cli.registerCommand({"tasks", [&cli](int, char **) { cmdTasks(cli); }, "Per-task CPU usage and stack watermarks"});
}
