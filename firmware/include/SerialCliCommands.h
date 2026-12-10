/**
 * @file SerialCliCommands.h
 * @brief GNSSpot serial CLI commands
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <DevicePortal.h>
#include <SerialCli.h>

class AppConfig;
class BiosBoot;
class GPSDataHub;
class MqttPublisher;
class NmeaServer;
class StatusCollector;
class TftDisplay;
class WiFiManager;

/// Modules the serial commands read and control
struct CliContext {
    AppConfig &config;
    WiFiManager &wifi;
    portal::DevicePortal &portal;
    GPSDataHub &gps;
    MqttPublisher &mqtt;
    NmeaServer &nmea;
    StatusCollector &status;
    BiosBoot &biosBoot;
    TftDisplay &display;
    void (*connectMqtt)();
};

/// Register the ConfigStore commands and the GNSSpot commands; ctx must outlive cli
void registerSerialCliCommands(cli::SerialCli &cli, const CliContext &ctx);
