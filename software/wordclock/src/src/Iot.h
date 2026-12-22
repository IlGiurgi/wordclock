#ifndef _IOT_H_
#define _IOT_H_

#include "Display.h"
#include "ClockFace.h"
#include "IotRangeValueParameter.h"
#include "NightMode.h"
#include "WledReceiver.h"

#include <MQTT.h>
#include <IotWebConf.h>
#include <IotWebConfESP32HTTPUpdateServer.h>
#include <RTClib.h>

// Maximum length of a single IoT configuration value.
#define IOT_CONFIG_VALUE_LENGTH 16

// Browsers open spare connections and leave them silent. The stock server
// waits 5 s on each one before it serves the next client: drop a silent
// client early when another one is waiting.
class ImpatientWebServer : public WebServer
{
public:
  using WebServer::WebServer;
  void handleClient() override
  {
    if (_currentStatus == HC_WAIT_READ && !_currentClient.available() &&
        millis() - _statusChange > SILENT_CLIENT_WAIT_MS && _server.hasClient())
    {
      _currentClient = WiFiClient();
      _currentStatus = HC_NONE;
    }
    WebServer::handleClient();
  }

private:
  static const unsigned long SILENT_CLIENT_WAIT_MS = 150;
};

class Iot
{
public:
  Iot(Display *display, RTC_DS3231 *rtc);
  ~Iot();

  Iot(const Iot &) = delete;
  Iot &operator=(const Iot &) = delete;

  Iot(Iot &&) = delete;
  Iot &operator=(Iot &&) = delete;

  void setup();
  void loop();

  // Applies the night mode for the given time of day. weekday: 0 = Sunday.
  void updateNight(uint32_t secondsOfDay, uint8_t weekday);

  // Temperature of the RTC chip in °C, NAN when unknown. It runs warmer than
  // the room, heated by the LEDs and the ESP32.
  void setTemperature(float celsius) { temperature_ = celsius; }

  // Whether the RTC was set since the last call, so the shown time is
  // re-read from it right away.
  bool takeRtcChanged()
  {
    bool changed = rtc_changed_;
    rtc_changed_ = false;
    return changed;
  }

private:
  // Writes the time received by the SNTP task to the RTC.
  void applyPendingNTPTime_();
  // Clears the values of transient parameters.
  void clearTransientParams_();
  // Updates word clock's state to match the current configuration values.
  void updateClockFromParams_();
  // Updates the RTC based on current configuration
  void updateClockRTCFromParams_();
  // Checks for NTP setting and if enabled, attempts to update the RTC.
  void maybeSetRTCfromNTP_();
  // Sets the RTC from manual input
  void setRTCfromConfig_();
  // Connects to MQTT server.
  bool connectMQTT_();
  // Sends a 403 on the web server if the API is not enabled.
  bool checkAPIEnabledOr403_();
  // Toggles the display if payload is "ON" or "OFF".
  void toggleDisplay_(String payload);
  // Sets the color of the letters, saves it a few seconds later and reports it.
  void setColor_(RgbColor color);
  // Follows the on/off state and color of another WLED device.
  void applyWledSync_(bool on, RgbColor color);
  // Publishes the WLED settings and whether a stream is showing.
  void publishWled_();
  // Convenience method to format RgbColor for MQTT publication.
  static String rgbToMqttString_(RgbColor color)
  {
    return String(color.R) + "," + String(color.G) + "," + String(color.B);
  }
  // Convenience method to convert an MQTT payload into RgbColor.
  static bool mqttStringToRgb_(String payload, RgbColor *color);

  // Handles HTTP requests to web server's "/" path.
  void handleHttpToRoot_();
  // Handles form verification before saving.
  bool formValidator_(iotwebconf::WebRequestWrapper* webRequestWrapper);
  // Handles configuration changes.
  void handleConfigSaved_();
  // Handles wifi connexion success.
  void handleWifiConnection_();
  // Keep track of he first wifi connection callback.
  bool firstWifiConnection_ = true;
  // Connects to MQTT server using provided credentials.
  bool connectMqttOptions_();
  // Publishes (or removes) the Home Assistant MQTT discovery configs.
  void publishDiscovery_(bool enabled);
  // Publishes the sensors and diagnostics that changed, or all when all is
  // true.
  void publishDiagnostics_(bool all);
  // Publishes the night mode settings.
  void publishNight_();
  // Publishes the states that are not retained: LED limit, effect, night mode
  // and WLED settings.
  void publishStates_();
  // Updates the night mode from a JSON payload, returns false if invalid.
  bool setNightFromJson_(const String &payload);
  // Handles incoming MQTT messages.
  void mqttMessageReceived_(String &topic, String &payload);
  // Runs a command, named after its MQTT topic without the prefix (such as
  // "light/effect/set"). Shared by MQTT and the control panel of the page.
  void handleCommand_(const String &command, const String &payload);
  // Keeps the current HTTP client to send it the LEDs as they change.
  void addFrameViewer_();
  // Sends the LEDs to the pages that are open. Never waits for the network.
  void streamFrames_();
  // Asks for the admin login of the configuration page when online, like
  // IotWebConf does for it. Returns false when the request was answered.
  bool checkAdminOr401_();
  // Sends the state shown by the control panel of the page, as JSON.
  void handleState_();
  // Runs a command posted by the control panel of the page.
  void handleControl_();
  // Updates the display with an arbitrary payload.
  // Returns false when the payload is too short for a drawing.
  bool setMatrixFromPayload_(const String &payload);
  // Scrolls an arbirary text payload on the display.
  void scrollText_(String &text, RgbColor color, int speed, bool rightToLeft);

  // Whether IoT configuration was initialized.
  bool initialized_ = false;
  // Last MQTT connection attempt.;
  unsigned long last_mqtt_connection_attempt_ = 0;
  // Current delay between two MQTT connection attempts, in ms.
  unsigned long mqtt_retry_delay_ = 1000;

  // Configuration portal's DNS server.
  DNSServer dns_server_;
  // Configuration portal's web server.
  ImpatientWebServer web_server_;

  // An open page that follows the LEDs (server-sent events on /live).
  struct FrameViewer
  {
    WiFiClient client;
    bool active = false;
    String out;               // Message being sent.
    size_t sent = 0;          // Bytes of it already sent.
    uint32_t version = 0;     // Frame last put in out.
    unsigned long sentMs = 0; // Last time the network took some data.
  };
  static const int MAX_FRAME_VIEWERS = 3;
  FrameViewer frame_viewers_[MAX_FRAME_VIEWERS];
  String frame_;
  String frame_next_;
  uint32_t frame_version_ = 0;
  unsigned long frame_ms_ = 0;
  // Server for OTA firmware update.
  HTTPUpdateServer http_updater_;
  // MQTT client.
  // Large enough for the Home Assistant discovery configs.
  MQTTClient mqtt_client_ = MQTTClient(1024);
  // WiFi client (for MQTT).
  WiFiClient net_;

  // Word clock display.
  Display *display_ = nullptr;

  // RTC.
  RTC_DS3231 *rtc_ = nullptr;

  // Whether to reboot the ESP (after config updates if MQTT is enabled).
  bool needs_reboot_ = false;

  // Whether to attempt connecting to MQTT server.
  bool needs_mqtt_connect_ = false;

  // Timestamp of last MQTT push.
  unsigned long last_mqtt_report_ = 0;
  // When all sensors were last published, changed or not.
  unsigned long last_mqtt_heartbeat_ = 0;
  // Last values published, to send only changes.
  int published_ldr_ = -1;
  float published_temperature_ = NAN;
  int published_rssi_ = 0;
  uint32_t published_heap_min_ = 0;
  // Whether an animation was playing, to report the effect again when it ends.
  bool animating_ = false;
  // Set when Home Assistant restarted, to publish the states again once it
  // has subscribed to them.
  bool ha_refresh_pending_ = false;
  unsigned long ha_refresh_ms_ = 0;

  // Receives DDP and WLED streams and sync notifications.
  WledReceiver wled_;
  // Whether a stream was showing, to report when it starts and ends.
  bool streaming_ = false;

  // Last temperature read from the RTC, in °C.
  float temperature_ = NAN;

  // Whether the RTC was set from NTP or the configuration page.
  bool rtc_changed_ = false;

  // Pending save of a color set over MQTT, and when it was set.
  bool color_save_pending_ = false;
  unsigned long color_save_ms_ = 0;

  // Night mode settings and whether the night slot is active.
  NightMode night_;
  bool night_active_ = false;

  // Whether to publish the Home Assistant MQTT discovery configs.
  bool discovery_enabled_ = false;

  // MQTT topic prefix, derived from the clock name defined in the web UI.
  String mqtt_topic_prefix_;

  // Enables the boot animation.
  IotRangeValueParameter boot_animation_param_;
  // Value of the boot animation setting option.
  char boot_animation_enabled_value_[IOT_CONFIG_VALUE_LENGTH];
  
  // Clockface language selctor.
  iotwebconf::NumberParameter clockface_language_param_;
  // Value of the language parameter.
  char clockface_language_value_[IOT_CONFIG_VALUE_LENGTH];

  // Enable AM/PM display.
  IotRangeValueParameter show_ampm_param_;
  // Value of the AM/PM option.
  char show_ampm_value_[IOT_CONFIG_VALUE_LENGTH];

  // Sensitivity parameter for the LDR.
  IotRangeValueParameter ldr_sensitivity_param_;
  // Value of the LDR sensitivity parameter.
  char ldr_sensitivity_value_[IOT_CONFIG_VALUE_LENGTH];

  // Text color parameter.
  iotwebconf::TextParameter color_param_;
  // Value of the color parameter.
  char color_value_[IOT_CONFIG_VALUE_LENGTH];

  // Enables NTP time setting.
  IotRangeValueParameter ntp_enabled_param_;
  // Value of the NTP setting option.
  char ntp_enabled_value_[IOT_CONFIG_VALUE_LENGTH];

  // The timezone index from available options.
  iotwebconf::NumberParameter timezone_param_;
  // Index of the selected timezone.
  char timezone_value_[IOT_CONFIG_VALUE_LENGTH];

  // Manual time setting. Transient.
  iotwebconf::TextParameter manual_time_param_;
  // Time parameter value.
  char manual_time_value_[IOT_CONFIG_VALUE_LENGTH];

  // Enables API.
  IotRangeValueParameter api_enabled_param_;
  // Value of the API setting option.
  char api_enabled_value_[IOT_CONFIG_VALUE_LENGTH];

  // Enables MQTT client.
  IotRangeValueParameter mqtt_enabled_param_;
  // Value of the MQTT setting option.
  char mqtt_enabled_value_[IOT_CONFIG_VALUE_LENGTH];

  // MQTT server setting.
  iotwebconf::TextParameter mqtt_server_param_;
  // MQTT server value.
  char mqtt_server_value_[IOT_CONFIG_VALUE_LENGTH];

  // MQTT username setting.
  iotwebconf::TextParameter mqtt_user_param_;
  // MQTT username value.
  char mqtt_user_value_[IOT_CONFIG_VALUE_LENGTH];

  // MQTT password setting.
  iotwebconf::PasswordParameter mqtt_password_param_;
  // MQTT password value.
  char mqtt_password_value_[IOT_CONFIG_VALUE_LENGTH];

  // Config form groups.
  iotwebconf::ParameterGroup time_group_;
  iotwebconf::ParameterGroup display_group_;
  iotwebconf::ParameterGroup api_group_;
  iotwebconf::ParameterGroup mqtt_group_;

  // IotWebConf interface handle.
  IotWebConf iot_web_conf_;
};

#endif // _IOT_H_
