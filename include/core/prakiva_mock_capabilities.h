#pragma once

#include <Arduino.h>

namespace prakiva
{
    const String mock_capabilities_for_testing = R"(
{
  "request_id": "__REQUEST_ID__",
  "protocol_version": "0.1",
  "status": "ok",
  "data": {
    "device_id": "__DEVICE_ID__",
    "controller": {
      "product": "Prakiva",
      "firmware_version": "0.1.0",
      "hardware_family": "ESP32-S3",
      "flash_mb": 16,
      "psram_mb": 8
    },
    "interfaces": [
      "http_json_api",
      "udp_discovery",
      "wifi_ap_sta",
      "owner_authentication",
      "rtc_time",
      "ntp_time_sync",
      "persistent_json_configuration"
    ],
    "operations": {
      "get_capabilities": true,
      "set_configuration": true,
      "get_configuration": true,
      "get_timestamp": true,
      "get_time_status": true,
      "sync_time_phone": true,
      "sync_time_ntp": true
    },
    "capabilities": [
      {
        "id": "analog_channel_1",
        "name": "Lighting Fixture",
        "kind": "actuator",
        "icon": "sunny-outline",
        "channels": [
          {
            "id": "white",
            "label": "White",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "red",
            "label": "Red",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "green",
            "label": "Green",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "blue",
            "label": "Blue",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          }
        ]
      },
      {
        "id": "analog_channel_2",
        "name": "Wavemaker",
        "kind": "actuator",
        "icon": "water-outline",
        "channels": [
          {
            "id": "pump_speed",
            "label": "Pump Speed",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "oscillation",
            "label": "Oscillation",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "analog_channel_3",
        "name": "Fountain",
        "kind": "actuator",
        "icon": "sunny-outline",
        "channels": [
          {
            "id": "xaxis",
            "label": "X-Axis",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "yaxis",
            "label": "Y-Axis",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "zaxis",
            "label": "Z-Axis",
            "valueType": "analog",
            "unit": "%",
            "min": 0,
            "max": 100,
            "supportedPolicies": [
              "analog_curve"
            ]
          },
          {
            "id": "flow",
            "label": "Flow",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "relay_channel_1",
        "name": "Relay 1",
        "kind": "actuator",
        "icon": "cloud-outline",
        "channels": [
          {
            "id": "output",
            "label": "Relay Output",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "relay_channel_2",
        "name": "Relay 2",
        "kind": "actuator",
        "icon": "cloud-outline",
        "channels": [
          {
            "id": "output",
            "label": "Relay Output",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "relay_channel_3",
        "name": "Relay 3",
        "kind": "actuator",
        "icon": "cloud-outline",
        "channels": [
          {
            "id": "output",
            "label": "Relay Output",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "relay_channel_4",
        "name": "Relay 4",
        "kind": "actuator",
        "icon": "cloud-outline",
        "channels": [
          {
            "id": "output",
            "label": "Relay Output",
            "valueType": "binary",
            "supportedPolicies": [
              "manual_binary",
              "binary_curve",
              "threshold_rules",
              "periodic_pulse"
            ]
          }
        ]
      },
      {
        "id": "sensor_channel_1",
        "name": "Temperature",
        "kind": "sensor",
        "icon": "thermometer-outline",
        "channels": [
          {
            "id": "value",
            "label": "Temperature",
            "valueType": "analog",
            "unit": "°C",
            "min": -10,
            "max": 60,
            "supportedPolicies": []
          }
        ]
      },
      {
        "id": "sensor_channel_2",
        "name": "pH Sensor",
        "kind": "sensor",
        "icon": "flask-outline",
        "channels": [
          {
            "id": "value",
            "label": "pH",
            "valueType": "analog",
            "unit": "pH",
            "min": 0,
            "max": 14,
            "supportedPolicies": []
          }
        ]
      }
    ]
  }
}
  )";
}