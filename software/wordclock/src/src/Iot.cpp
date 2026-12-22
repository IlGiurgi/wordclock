#include "logging.h"
#include "Iot.h"
#include <lwip/sockets.h>
#include <IotWebConfESP32HTTPUpdateServer.h>
#include "Timezones.h"
#include "clockfaces.h"
#include "Palette.h"
#include "EventLog.h"

#include <NeoPixelBus.h>
#include <WiFi.h>
#include <uri/UriBraces.h>
#include <MQTT.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <Preferences.h>
#include <string>
#include <ArduinoJson.h>

// Name of this IoT object.
#define THING_NAME "WordClock"
// Initial WiFi access point password.
#define INITIAL_WIFI_AP_PASSWORD "password"
// IoT configuration version. Change this whenever IotWebConf object's
// configuration structure changes.
#define CONFIG_VERSION "6"
// Port used by the IotWebConf HTTP server.
#define WEB_SERVER_PORT 80
// Default timezone index from Timezones.h (Paris).
#define DEFAULT_TIMEZONE "385"
// Default language (EN)
#define DEFAULT_CLOCKFACE_LANGUAGE "0"
// HTTP OK status code.
#define HTTP_OK 200
// NTP server.
#define NTP_SERVER "pool.ntp.org"
// LDR MQTT topic publish interval in ms.
#define MQTT_LDR_PUBLISH_INTERVAL 15000
// Sensors are only published when they change, and all of them this often.
#define MQTT_HEARTBEAT_INTERVAL 300000
// Smallest changes worth publishing.
#define MQTT_RSSI_MIN_CHANGE 3
// Live copy of the LEDs on the page: time between two frames, in ms.
#define LIVE_FRAME_INTERVAL 40
// A page that got nothing for this long gets an empty message, which finds
// out whether it is still there. One that takes nothing for longer is gone.
#define LIVE_KEEPALIVE_INTERVAL 2000
#define LIVE_TIMEOUT 5000
// Delay between MQTT connection attempts in ms, doubled after each failure.
#define MQTT_RETRY_MIN_DELAY 1000
#define MQTT_RETRY_MAX_DELAY 60000
// Accepted range for the LED current budget set over MQTT, in mA.
#define LED_LIMIT_MIN_MILLIAMPS 50
#define LED_LIMIT_MAX_MILLIAMPS 3000
// NVS namespace and key of the LED current budget, kept apart from the
// IotWebConf configuration so CONFIG_VERSION does not change.
#define PREFS_NAMESPACE "wordclock"
#define PREFS_LED_LIMIT_KEY "led_ma"
#define PREFS_EFFECT_KEY "effect"
#define PREFS_NIGHT_KEY "night"
#define PREFS_DISCOVERY_KEY "discovery"
#define PREFS_WLED_REALTIME_KEY "wled_rt"
#define PREFS_WLED_SYNC_KEY "wled_sync"
#define PREFS_WLED_OVERLAY_KEY "wled_ovl"
// Color set over MQTT, which overrides the one of the configuration page
// until that page is saved again.
#define PREFS_COLOR_KEY "color"
// Delay before saving a color set over MQTT, in ms.
#define COLOR_SAVE_DELAY 5000
// Home Assistant MQTT discovery prefix and birth topic.
#define HA_DISCOVERY_PREFIX "homeassistant"
#define HA_STATUS_TOPIC "homeassistant/status"
// Wait after a Home Assistant restart before publishing the states, in ms.
#define HA_REFRESH_DELAY 10000

// Set by the SNTP task, logged from the main loop.
volatile bool ntp_synced = false;
// Unix time received by the SNTP task, 0 when none is pending. The RTC is
// written from the main loop: an I2C write from the SNTP task could land
// between the two transactions of an RTC read and corrupt the time read.
volatile uint32_t ntp_pending_epoch = 0;
// Max accepted lenghth of text to scroll.
#define TICKER_MAX_LENGTH 200
// Versioning pulled from git by versioning.py script.
#ifndef AUTO_VERSION
#define AUTO_VERSION "Unknown"
#endif

namespace
{
  // An SVG logo for the WordClock.
  extern const uint8_t logo_svg_start[] asm("_binary_src_logo_svg_start");
  extern const uint8_t logo_svg_end[] asm("_binary_src_logo_svg_end");

  // Matrix paint webpage.
  extern const uint8_t paint_html_start[] asm("_binary_src_paint_html_start");
  extern const uint8_t paint_html_end[] asm("_binary_src_paint_html_end");

  // Custom meta tags to be inserted in the head.
  const char CUSTOM_HTML_META[] = "<meta name=\"theme-color\" content=\"#121212\" />\n<link rel=\"icon\" href=\"logo.svg\" type=\"image/svg+xml\" />\n<script src=\"control.js\" defer></script>\n";

  // Custom Javascript block that will be added to the header.
  extern const uint8_t customscript_js_start[] asm("_binary_src_customscript_js_start");
  extern const uint8_t customscript_js_end[] asm("_binary_src_customscript_js_end");

  // Control panel of the configuration page, loaded by the page.
  extern const uint8_t control_js_start[] asm("_binary_src_control_js_start");
  extern const uint8_t control_js_end[] asm("_binary_src_control_js_end");

  // Custom style added to the style tag.
  extern const uint8_t style_css_start[] asm("_binary_src_style_css_start");
  extern const uint8_t style_css_end[] asm("_binary_src_style_css_end");

  // Name of the reason for the last reset, to tell brownouts from crashes.
  const char *resetReasonName()
  {
    switch (esp_reset_reason())
    {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_EXT: return "EXTERNAL";
    case ESP_RST_SW: return "SOFTWARE";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: return "INT_WATCHDOG";
    case ESP_RST_TASK_WDT: return "TASK_WATCHDOG";
    case ESP_RST_WDT: return "WATCHDOG";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_SDIO: return "SDIO";
    default: return "UNKNOWN";
    }
  }

  // Seconds since boot, without the 49 days rollover of millis().
  uint32_t uptimeSeconds()
  {
    return esp_timer_get_time() / 1000000;
  }

  // Custom HTML element will be added at the beginning of the body element.
  const char CUSTOMHTML_BODY_INNER[] PROGMEM = "<header><div class=\"logoContainer\"><img class=\"logo\" src=\"logo.svg\"/></div></header><aside>Firmware version " AUTO_VERSION "</aside>\n";

  class CustomHtmlFormatProvider : public iotwebconf::HtmlFormatProvider
  {
  protected:
    String getHead() override
    {
      String head = iotwebconf::HtmlFormatProvider::getHead();
      head.replace("{v}", THING_NAME);
      return head + String(FPSTR(CUSTOM_HTML_META));
    }
    String getScriptInner() override
    {
      return iotwebconf::HtmlFormatProvider::getScriptInner() +
            String((char *)customscript_js_start);
    }
    String getStyleInner() override
    {
      return iotwebconf::HtmlFormatProvider::getStyleInner() +
            String((char *)style_css_start);
    }
    String getBodyInner() override
    {
      return String(FPSTR(CUSTOMHTML_BODY_INNER)) +
            "<aside>Last reset: " + resetReasonName() + ", uptime " + String(uptimeSeconds()) + " s</aside>\n" +
            iotwebconf::HtmlFormatProvider::getBodyInner();
    }
  };
  // An instance must be created from the class defined above.
  CustomHtmlFormatProvider customHtmlFormatProvider;

  // Attempts to parse `str` as a color in "#RRGGBB" format. If it succeeds,
  // returns the parsed value. If it fails, returns `default_value`.
  RgbColor parseColorValue(const char *str, const RgbColor &default_value)
  {
    bool has_error = strlen(str) != 7 || str[0] != '#';
    for (int i = 1; i <= 6 && !has_error; i++)
    {
      has_error |= !isxdigit(str[i]);
    }
    if (has_error)
    {
      DLOG("[INFO] Could not parse color value \"");
      DLOG(str);
      DLOGLN("\".");
      return default_value;
    }

    const int parsed_value = strtol(str + 1, nullptr, 16);
    const uint8_t red = (parsed_value >> 16) & 0xFF;
    const uint8_t green = (parsed_value >> 8) & 0xFF;
    const uint8_t blue = parsed_value & 0xFF;
    return RgbColor(red, green, blue);
  }

  // Attempts to parse `str` as a number in the interval `[min_value, max_value].
  // If it succeeds, returns the parsed value. If it fails, returns
  // `default_value`.
  int parseNumberValue(const char *str, int min_value, int max_value,
                       int default_value)
  {
    char *end_ptr = nullptr;
    int parsed_value = strtol(str, &end_ptr, 10);
    if (*end_ptr != 0 || parsed_value < min_value || parsed_value > max_value)
    {
      DLOG("[INFO] Could not parse number value \"");
      DLOG(str);
      DLOGLN("\".");
      return default_value;
    }
    return parsed_value;
  }

  // Attempts to parse `str` as a number 0 or 1 and casts it as a boolean. If it
  // fails, returns false.
  bool parseBooleanValue(const char *str)
  {
    return static_cast<bool>(parseNumberValue(str, 0, 1, 0));
  }

  // Attempts to parse `str` as a time in hh:mm:ss format. If it succeeds, returns
  // true and populates `hour`, `minute` and `second` with the corresponding time
  // values. If it fails, returns false and leaves other parameters unchanged.
  bool parseTimeValue(const char *str, uint8_t *hour, uint8_t *minute,
                      uint8_t *second)
  {
    unsigned int parsed_hour;
    unsigned int parsed_minute;
    unsigned int parsed_second;

    int result = sscanf(str, "%u:%u:%u", &parsed_hour, &parsed_minute,
                        &parsed_second);
    if (result != 3 || parsed_hour > 23 || parsed_minute > 59 ||
        parsed_second > 59)
    {
      DLOG("[INFO] Could not parse time value \"");
      DLOG(str);
      DLOGLN("\".");
      return false;
    }

    *hour = parsed_hour;
    *minute = parsed_minute;
    *second = parsed_second;
    return true;
  }

} // namespace

Iot::Iot(Display *display, RTC_DS3231 *rtc)
    : web_server_(WEB_SERVER_PORT), display_(display), rtc_(rtc), wled_(display),

      display_group_("display_group", "Display"),
      boot_animation_param_(
          "Show boot animation & IP address upon connection", "boot_animation_enabled", boot_animation_enabled_value_,
          IOT_CONFIG_VALUE_LENGTH, "1", 0, 1, 1, "style='width: 40px;' data-labels='Off|On'"),
      clockface_language_param_(
          "Clock face language", "clockface_language", clockface_language_value_, IOT_CONFIG_VALUE_LENGTH,
          DEFAULT_CLOCKFACE_LANGUAGE, DEFAULT_CLOCKFACE_LANGUAGE, "data-options='English|Dutch|French|Italian'"),
      show_ampm_param_(
          "AM/PM indicator", "show_ampm", show_ampm_value_,
          IOT_CONFIG_VALUE_LENGTH, "0", 0, 1, 1, "style='width: 40px;' data-labels='Off|On' data-controlledby='clockface_language' data-showon='0'"),
      ldr_sensitivity_param_(
          "Light sensor sensitivity", "ldr_sensitivity", ldr_sensitivity_value_,
          IOT_CONFIG_VALUE_LENGTH, "5", 0, 10, 1, "data-labels='Off'"),
      color_param_("Color", "color", color_value_,
                   IOT_CONFIG_VALUE_LENGTH, "#FFFFFF", "#RRGGBB",
                   "data-type='color' pattern='#[0-9a-fA-F]{6}' "
                   "style='border-width: 1px; padding: 1px;'"),

      time_group_("time_group", "Time"),
      ntp_enabled_param_(
          "Use network time (requires WiFi)", "ntp_enabled", ntp_enabled_value_,
          IOT_CONFIG_VALUE_LENGTH, "0", 0, 1, 1, "style='width: 40px;' data-labels='Off|On'"),
      timezone_param_(
          "Time zone", "timezone", timezone_value_, IOT_CONFIG_VALUE_LENGTH,
          DEFAULT_TIMEZONE, DEFAULT_TIMEZONE, locationOptions),
      manual_time_param_("Time", "time", manual_time_value_, IOT_CONFIG_VALUE_LENGTH,
                         "hh:mm:ss", nullptr, "data-type='time' pattern='\\d{1,2}:\\d{1,2}:\\d{1,2}' step='1' data-controlledby='ntp_enabled' data-showon='0'"),

      api_group_("api_group", "API"),
      api_enabled_param_(
          "Enable the (unsecure) API and <a href='/paint'>paint tool</a>", "api_enabled", api_enabled_value_,
          IOT_CONFIG_VALUE_LENGTH, "0", 0, 1, 1, "style='width: 40px;' data-labels='Off|On'"),
 
      mqtt_group_("mqtt_group", "MQTT"),
      mqtt_enabled_param_(
          "Note: when enabled, config updates trigger a reboot", "mqtt_enabled", mqtt_enabled_value_,
          IOT_CONFIG_VALUE_LENGTH, "0", 0, 1, 1, "style='width: 40px;' data-labels='Off|On'"),
      mqtt_server_param_("MQTT server", "mqtt_server", mqtt_server_value_, IOT_CONFIG_VALUE_LENGTH, nullptr, nullptr, "data-controlledby='mqtt_enabled' data-showon='1'"),
      mqtt_user_param_("MQTT user", "mqtt_user", mqtt_user_value_, IOT_CONFIG_VALUE_LENGTH, nullptr, nullptr, "data-controlledby='mqtt_enabled' data-showon='1'"),
      mqtt_password_param_("MQTT password", "mqtt_password", mqtt_password_value_, IOT_CONFIG_VALUE_LENGTH, nullptr, nullptr, "data-controlledby='mqtt_enabled' data-showon='1'"),

      iot_web_conf_(THING_NAME, &dns_server_, &web_server_,
                    INITIAL_WIFI_AP_PASSWORD, CONFIG_VERSION)
{
  this->show_ampm_value_[0] = '\0';
  this->ldr_sensitivity_value_[0] = '\0';
  this->color_value_[0] = '\0';
  this->ntp_enabled_value_[0] = '\0';
  this->timezone_value_[0] = '\0';
  this->api_enabled_value_[0] = '\0';
  this->mqtt_enabled_value_[0] = '\0';
  this->mqtt_server_value_[0] = '\0';
  this->mqtt_user_value_[0] = '\0';
  this->mqtt_password_value_[0] = '\0';

}

Iot::~Iot() {}

void Iot::clearTransientParams_()
{
  manual_time_value_[0] = '\0';
}

// Note that IotWebConf does not currently work with parameters that require an
// HTML checkbox input to set in the configuration portal, so we have to use the
// workaround of representing booleans as 0 or 1 integers.
void Iot::updateClockFromParams_()
{
  switch (parseNumberValue(clockface_language_value_, 0, 10, 0))
  {
  case 1:
  {
    display_->setClockFace(&clockFaceNL);
    DLOGLN("Language set to Dutch");
    break;
  }
  case 2:
  {
    display_->setClockFace(&clockFaceFR);
    DLOGLN("Language set to French");
    break;
  }
  case 3:
  {
    display_->setClockFace(&clockFaceIT);
    DLOGLN("Language set to Italian");
    break;
  }
  default:
  {
    display_->setClockFace(&clockFaceEN);
    DLOGLN("Language set to English");
    break;
  }
  }

  display_->setColor(
      parseColorValue(color_value_, RgbColor(255, 255, 255)));
  display_->setShowAmPm(parseBooleanValue(show_ampm_value_));
  display_->setSensorSentivity(parseNumberValue(ldr_sensitivity_value_, 0, 10, 5));
  
  updateClockRTCFromParams_();
}

void Iot::updateClockRTCFromParams_()
{
  if (parseBooleanValue(ntp_enabled_value_))
  {
    maybeSetRTCfromNTP_();
  }
  else
  {
    if (sntp_enabled())
    {
      sntp_stop();
    }
    setRTCfromConfig_();
  }
}

void Iot::setup()
{
  DCHECK(!initialized_, "[WARN] Trying to setup Iot multiple times.");

  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, true /* readOnly */);
  display_->setMaxMilliamps(prefs.getUShort(PREFS_LED_LIMIT_KEY, LED_MAX_MILLIAMPS));
  display_->setEffect(static_cast<Display::Effect>(prefs.getUChar(PREFS_EFFECT_KEY, Display::EFFECT_NONE)));
  NightMode night;
  if (prefs.getBytes(PREFS_NIGHT_KEY, &night, sizeof(night)) == sizeof(night))
  {
    night_ = night;
  }
  discovery_enabled_ = prefs.getBool(PREFS_DISCOVERY_KEY, false);
  wled_.setRealtimeEnabled(prefs.getBool(PREFS_WLED_REALTIME_KEY, true));
  wled_.setSyncEnabled(prefs.getBool(PREFS_WLED_SYNC_KEY, false));
  display_->setRealtimeOverlay(prefs.getBool(PREFS_WLED_OVERLAY_KEY, false));
  prefs.end();
  wled_.onSync([this](bool on, RgbColor color)
               { applyWledSync_(on, color); });

  eventLog(String("Boot ") + AUTO_VERSION + ", reset " + resetReasonName());

  this->show_ampm_value_[0] = '\0';
  this->ldr_sensitivity_value_[0] = '\0';
  this->color_value_[0] = '\0';
  this->ntp_enabled_value_[0] = '\0';
  this->timezone_value_[0] = '\0';
  this->api_enabled_value_[0] = '\0';
  this->mqtt_enabled_value_[0] = '\0';
  this->mqtt_server_value_[0] = '\0';
  this->mqtt_user_value_[0] = '\0';
  this->mqtt_password_value_[0] = '\0';

  iot_web_conf_.setupUpdateServer(
      [this](const char *updatePath)
      { http_updater_.setup(&web_server_, updatePath); },
      [this](const char *userName, char *password)
      { http_updater_.updateCredentials(userName, password); });

  display_group_.addItem(&boot_animation_param_);
  display_group_.addItem(&clockface_language_param_);
  display_group_.addItem(&show_ampm_param_);
  display_group_.addItem(&ldr_sensitivity_param_);
  display_group_.addItem(&color_param_);
  iot_web_conf_.addParameterGroup(&display_group_);

  time_group_.addItem(&ntp_enabled_param_);
  time_group_.addItem(&timezone_param_);
  time_group_.addItem(&manual_time_param_);
  iot_web_conf_.addParameterGroup(&time_group_);

  api_group_.addItem(&api_enabled_param_);
  iot_web_conf_.addParameterGroup(&api_group_);

  mqtt_group_.addItem(&mqtt_enabled_param_);
  mqtt_group_.addItem(&mqtt_server_param_);
  mqtt_group_.addItem(&mqtt_user_param_);
  mqtt_group_.addItem(&mqtt_password_param_);
  iot_web_conf_.addParameterGroup(&mqtt_group_);

  iot_web_conf_.setConfigSavedCallback([this]()
                                       { handleConfigSaved_(); });

  iot_web_conf_.setFormValidator([this](iotwebconf::WebRequestWrapper *webRequestWrapper)
                                 { return formValidator_(webRequestWrapper); });

  iot_web_conf_.setWifiConnectionCallback([this]()
                                          { handleWifiConnection_(); });

  iot_web_conf_.setHtmlFormatProvider(&customHtmlFormatProvider);

  iot_web_conf_.getSystemParameterGroup()->label = "Network";
  iot_web_conf_.getThingNameParameter()->label = "Clock name";
  iot_web_conf_.getApPasswordParameter()->label = "AP password (login: admin)";

  iot_web_conf_.init();

  clearTransientParams_();
  updateClockFromParams_();

  uint8_t rgb[3];
  prefs.begin(PREFS_NAMESPACE, true /* readOnly */);
  if (prefs.getBytes(PREFS_COLOR_KEY, rgb, sizeof(rgb)) == sizeof(rgb))
  {
    display_->setColor(RgbColor(rgb[0], rgb[1], rgb[2]));
  }
  prefs.end();

  web_server_.on("/", [this]  { handleHttpToRoot_(); });
  web_server_.onNotFound([this] { iot_web_conf_.handleNotFound(); });
  web_server_.on("/logo.svg", [this]() {
    web_server_.send(HTTP_OK, "image/svg+xml", (char *)logo_svg_start);
  });

  web_server_.on("/control.js", [this]() {
    web_server_.sendHeader("Cache-Control", "max-age=300");
    web_server_.send(HTTP_OK, "text/javascript", (char *)control_js_start);
  });
  web_server_.on("/state", HTTP_GET, [this]() { handleState_(); });
  // What the LEDs show, for the live copy of the clock on the page.
  web_server_.on("/frame", HTTP_GET, [this]() {
    if (!checkAdminOr401_())
    {
      return;
    }
    String body;
    display_->frameHex(body);
    web_server_.sendHeader("Cache-Control", "no-store");
    web_server_.send(HTTP_OK, "text/plain", body);
  });
  web_server_.on("/live", HTTP_GET, [this]() { addFrameViewer_(); });
  web_server_.on("/control", HTTP_POST, [this]() { handleControl_(); });

  web_server_.on(UriBraces("/api/text/set/{}"), [this]() {
    if (checkAPIEnabledOr403_()) {
      RgbColor textColor = web_server_.arg("color") != nullptr ? Palette::stringToFirstRgb(web_server_.arg("color"), display_->getColor()) : display_->getColor();
      int scrollSpeed =  web_server_.arg("delay") != nullptr ? web_server_.arg("delay").toInt() : 150;
      bool rtl = web_server_.arg("rtl") != nullptr;
      String payload = web_server_.urlDecode(web_server_.pathArg(0));
      if (display_->getMode() == Display::Mode::TICKER)
      {
        web_server_.send(503, "text/plain", "Error: already displaying text. Retry later.");
        return;
      }
      if (payload.length() >= TICKER_MAX_LENGTH)
      {
        web_server_.send(400, "text/plain", "Error: the text paylod cannot exceed 200 characters");
        return;
      }
      if (!display_->isOn())
      {
        web_server_.send(409, "text/plain", "Error: the display is off");
        return;
      }
      web_server_.send(HTTP_OK, "text/plain", "OK");
      scrollText_(payload, textColor, scrollSpeed, rtl);
    }
  });
  web_server_.on(UriBraces("/api/matrix/set/{}"), [this]() {
    if (checkAPIEnabledOr403_()) {    
      String payload = web_server_.pathArg(0);
      if (!display_->isOn())
      {
        web_server_.send(409, "text/plain", "Error: the display is off");
        return;
      }
      if (!setMatrixFromPayload_(payload))
      {
        web_server_.send(400, "text/plain", "Error: the drawing needs 110 characters");
        return;
      }
      web_server_.send(HTTP_OK, "text/plain", "OK");
    }
  });
  web_server_.on("/api/matrix/unset", [this]() {
    if (checkAPIEnabledOr403_()) {   
      display_->clearMatrix();
      web_server_.send(HTTP_OK, "text/plain", "OK");
    }
  });
  web_server_.on("/api/log", [this]() {
    if (checkAPIEnabledOr403_()) {
      web_server_.send(HTTP_OK, "text/plain", eventLogText());
    }
  });
  web_server_.on("/api/color/get", [this]() {
    if (checkAPIEnabledOr403_()) {
      char hexColor[10];
      HtmlColor(display_->getColor()).ToNumericalString(hexColor, 9);    
      web_server_.send(HTTP_OK, "text/plain", hexColor);
    }
  });
  web_server_.on("/paint", [this]() {
    if (checkAPIEnabledOr403_()) {    
      web_server_.send(HTTP_OK, "text/html", (char *)paint_html_start);
    }
  });
  web_server_.on("/wifilist", [this]() {
    long s = millis();

    int n = WiFi.scanComplete();
    DLOG("Scan complete: ");
    DLOGLN(n);
    if (n  == -2 ) {
      // not yet scanning.
      WiFi.scanNetworks(true);
      web_server_.send(202, "text/plain", (char *)"");
      DLOGLN("Scan started\n");
    } else if ( n == -1 ) {
      // still scanning.
      web_server_.send(202, "text/plain", (char *)"");
    } else {
      if (n == 0) {
        web_server_.send(HTTP_OK, "text/plain", (char *)"");
      } else {
        String str = "";
        for (int i = 0; i < n; ++i) {
          // Print SSID and RSSI for each network found
          str += WiFi.SSID(i) + "\n";
        }
        web_server_.send(HTTP_OK, "text/plain", (char *)str.c_str());
      }
      WiFi.scanDelete();
    }
    long e = millis();
    DLOGLN(e - s);
  });

  if (parseBooleanValue(mqtt_enabled_value_))
  {
    String prefix(iot_web_conf_.getThingName());
    prefix.toLowerCase();
    prefix.replace(" ", "");
    mqtt_topic_prefix_ = prefix;
    mqtt_client_.begin(mqtt_server_value_, net_);
    mqtt_client_.onMessage([this](String &topic, String &payload)
                           { mqttMessageReceived_(topic, payload); });
    String availabilityTopic = mqtt_topic_prefix_ + "/availability";
    mqtt_client_.setWill(availabilityTopic.c_str(), "offline");
  }

  if (parseBooleanValue(boot_animation_enabled_value_))
  {
    display_->runBootAnimation();
  }

  initialized_ = true;
}

void Iot::loop()
{
  DCHECK(initialized_, "[ERROR] Iot not initialized, loop aborted.");
  if (initialized_ && display_->getMode() != Display::Mode::BOOT)
  {
    iot_web_conf_.doLoop();
    streamFrames_();
    wled_.loop();

    if (parseBooleanValue(mqtt_enabled_value_))
    {
      mqtt_client_.loop();
      if (needs_mqtt_connect_)
      {
        if (connectMQTT_())
        {
          needs_mqtt_connect_ = false;
        }
      }
      else if (iot_web_conf_.getState() == iotwebconf::OnLine)
      {
        if (mqtt_client_.connected())
        {
          // The boot animation has its own mode.
          bool animating = display_->getMode() == Display::Mode::ANIMATION ||
                           display_->getMode() == Display::Mode::BOOT;
          if (animating_ && !animating)
          {
            mqtt_client_.publish(
                mqtt_topic_prefix_ + "/light/effect",
                Display::effectName(display_->getEffect()), false /* retained */, 0 /* QoS */);
          }
          animating_ = animating;
          bool streaming = display_->getMode() == Display::Mode::REALTIME;
          if (streaming != streaming_)
          {
            streaming_ = streaming;
            mqtt_client_.publish(mqtt_topic_prefix_ + "/wled/live", streaming ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
          }
          unsigned long now = millis();
          if (MQTT_LDR_PUBLISH_INTERVAL < now - last_mqtt_report_)
          {
            last_mqtt_report_ = now;
            bool heartbeat = now - last_mqtt_heartbeat_ >= MQTT_HEARTBEAT_INTERVAL;
            if (heartbeat)
            {
              publishStates_();
            }
            publishDiagnostics_(heartbeat);
          }
          if (ha_refresh_pending_ && now - ha_refresh_ms_ >= HA_REFRESH_DELAY)
          {
            ha_refresh_pending_ = false;
            publishStates_();
            publishDiagnostics_(true);
          }
        }
        else
        {
          DLOGLN("MQTT reconnect");
          connectMQTT_();
        }
      }
    }
  }

  applyPendingNTPTime_();

  if (color_save_pending_ && millis() - color_save_ms_ >= COLOR_SAVE_DELAY)
  {
    color_save_pending_ = false;
    RgbColor color = display_->getColor();
    uint8_t rgb[3] = {color.R, color.G, color.B};
    Preferences prefs;
    prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
    prefs.putBytes(PREFS_COLOR_KEY, rgb, sizeof(rgb));
    prefs.end();
  }

  static bool ntp_logged = false;
  if (ntp_synced && !ntp_logged)
  {
    ntp_logged = true;
    eventLog("NTP time sync");
  }

  if (needs_reboot_)
  {
    DLOGLN("Rebooting after 1 second.");
    iot_web_conf_.delay(1000);
    ESP.restart();
  }
}

/**
 * Small hack, to get access to rtc from inside this
 * lowlevel callback from sntp.
 */
Iot *iot_sntp_global = nullptr;
void time_sync_notification_cb(struct timeval *tv)
{
  DLOGLN("Notification of a time synchronization event");
  if (tv->tv_sec > 0)
  {
    ntp_synced = true;
    ntp_pending_epoch = tv->tv_sec;
    DLOG("Interval for sync: ");
    DLOGLN(sntp_get_sync_interval());
  }
}

void Iot::applyPendingNTPTime_()
{
  uint32_t epoch = ntp_pending_epoch;
  if (epoch == 0)
  {
    return;
  }
  ntp_pending_epoch = 0;
  // Add the time elapsed since the sync, then convert to local time.
  time_t now = max((time_t)epoch, time(nullptr));
  struct tm timeinfo;
  localtime_r(&now, &timeinfo);
  rtc_->adjust(DateTime(timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
                        timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec));
  rtc_changed_ = true;
}

void Iot::maybeSetRTCfromNTP_()
{
  if (!parseBooleanValue(ntp_enabled_value_))
  {
    DLOGLN("NTP time setting is disabled.");
    return;
  }

  if (WiFi.status() != WL_CONNECTED)
  {
    DLOGLN("Wifi not connected, cannot set time from NTP.");
    return;
  }

  int tz = parseNumberValue(timezone_value_, 0, 459, 0);

  esp_netif_init();
  if (sntp_enabled())
  {
    sntp_stop();
  }
  sntp_setoperatingmode(SNTP_OPMODE_POLL);
#if SNTP_GET_SERVERS_FROM_DHCP || SNTP_GET_SERVERS_FROM_DHCPV6
  DLOGLN("Enable from dhcp");
  sntp_servermode_dhcp(1);
#endif
  sntp_setservername(0, (char *)NTP_SERVER);
  sntp_init();
  setenv("TZ", posix[tz], 1);
  tzset();

  iot_sntp_global = this;
  sntp_set_time_sync_notification_cb(time_sync_notification_cb);
}

void Iot::setRTCfromConfig_()
{
  const DateTime now = rtc_->now();
  uint16_t year = now.year();
  uint8_t month = now.month();
  uint8_t day = now.day();
  uint8_t hour = now.hour();
  uint8_t minute = now.minute();
  uint8_t second = now.second();
  bool datetime_changed = false;

  if (manual_time_value_[0] != 0 && parseTimeValue(manual_time_value_, &hour, &minute, &second))
  {
    datetime_changed = true;
  }

  if (datetime_changed)
  {
    rtc_->adjust(DateTime(year, month, day, hour, minute, second));
    rtc_changed_ = true;
  }
}

void Iot::handleHttpToRoot_()
{
  // -- Let IotWebConf test and handle captive portal requests.
  if (iot_web_conf_.handleCaptivePortal())
  {
    // -- Captive portal request were already served.
    return;
  }

  clearTransientParams_();
  iot_web_conf_.handleConfig();
}

bool Iot::formValidator_(iotwebconf::WebRequestWrapper *webRequestWrapper)
{
  DLOGLN("Validating form.");
  bool valid = true;
  if (webRequestWrapper->arg(mqtt_enabled_param_.getId()).equals("1"))
  {
    int l = webRequestWrapper->arg(mqtt_server_param_.getId()).length();
    if (l < 3)
    {
      mqtt_server_param_.errorMessage = "Please provide at least 3 characters!";
      valid = false;
    }
  }
  return valid;
}

void Iot::handleConfigSaved_()
{
  DLOGLN("Configuration was updated.");
  // The color of the page applies again, until MQTT sets another one.
  color_save_pending_ = false;
  Preferences prefs;
  prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
  prefs.remove(PREFS_COLOR_KEY);
  prefs.end();
  if (parseBooleanValue(mqtt_enabled_value_))
  {
    updateClockRTCFromParams_();
    needs_reboot_ = true;
  }
  else
  {
    firstWifiConnection_ = true;
    updateClockFromParams_();
  }
}

void Iot::handleWifiConnection_()
{
  // Power saving delays every packet by up to some 400 ms, and the clock is
  // always plugged in.
  WiFi.setSleep(false);
  DLOGLN("Wifi connected.");
  eventLog("WiFi connected");
  if (parseBooleanValue(boot_animation_enabled_value_) && firstWifiConnection_)
  {
    scrollText_("WiFi: " + WiFi.SSID() + " IP: " + WiFi.localIP().toString(), display_->getColor(), 150, false);
  }
  if (parseBooleanValue(mqtt_enabled_value_))
  {
    needs_mqtt_connect_ = true;
  }
  maybeSetRTCfromNTP_();
  wled_.begin();
  firstWifiConnection_ = false;
}

bool Iot::connectMQTT_()
{
  if (millis() - last_mqtt_connection_attempt_ < mqtt_retry_delay_)
  {
    return false;
  }
  DLOGLN("Connecting to MQTT server...");
  if (!connectMqttOptions_())
  {
    eventLog("MQTT connection failed");
    // A failed attempt can block for seconds when the broker is unreachable,
    // freezing the display: wait longer after each failure.
    last_mqtt_connection_attempt_ = millis();
    mqtt_retry_delay_ = min(mqtt_retry_delay_ * 2, (unsigned long)MQTT_RETRY_MAX_DELAY);
    return false;
  }
  DLOGLN("Connected!");
  mqtt_retry_delay_ = MQTT_RETRY_MIN_DELAY;

  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/color/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/switch/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/matrix/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/matrix/unset");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/text/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/limit/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/effect/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/animation/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/light/notify/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/night/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/discovery/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/diag/log/get");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/wled/realtime/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/wled/sync/set");
  mqtt_client_.subscribe(mqtt_topic_prefix_ + "/wled/overlay/set");
  mqtt_client_.subscribe(HA_STATUS_TOPIC);

  // Update availability.
  mqtt_client_.publish(mqtt_topic_prefix_ + "/availability", "online", true /* retained */, 0 /* QoS */);
  // Publish the current switch state and color. After a reconnect they keep
  // what Home Assistant set, instead of switching the display back on and
  // reporting the color of the configuration page.
  mqtt_client_.publish(
      mqtt_topic_prefix_ + "/light/switch",
      display_->isOn() ? "ON" : "OFF", true /* retained */, 0 /* QoS */);
  mqtt_client_.publish(
      mqtt_topic_prefix_ + "/light/color",
      rgbToMqttString_(display_->getColor()), true /* retained */, 0 /* QoS */);
  publishStates_();
  if (discovery_enabled_)
  {
    publishDiscovery_(true);
  }
  publishDiagnostics_(true);

  return true;
}

bool Iot::connectMqttOptions_()
{
  bool result;
  if (mqtt_password_value_[0] != '\0')
  {
    result = mqtt_client_.connect(iot_web_conf_.getThingName(), mqtt_user_value_, mqtt_password_value_);
  }
  else if (mqtt_user_value_[0] != '\0')
  {
    result = mqtt_client_.connect(iot_web_conf_.getThingName(), mqtt_user_value_);
  }
  else
  {
    result = mqtt_client_.connect(iot_web_conf_.getThingName());
  }
  return result;
}

bool Iot::mqttStringToRgb_(String payload, RgbColor *color)
{
  int tokens[3];
  int tokenIndex = 0;
  for (int i = 0; i < 2; i++)
  {
    int nextComma = payload.indexOf(",");
    if (nextComma == -1)
    {
      return false;
    }
    String sub = payload.substring(0, nextComma);
    tokens[i] = sub.toInt();
    payload = payload.substring(nextComma + 1, payload.length());
  }
  if (payload.length() > 3)
  {
    return false;
  }
  tokens[2] = payload.toInt();
  // RgbColor keeps only the low byte: 300 would become 44.
  *color = RgbColor(constrain(tokens[0], 0, 255), constrain(tokens[1], 0, 255), constrain(tokens[2], 0, 255));
  return true;
}

void Iot::mqttMessageReceived_(String &topic, String &payload)
{
  DLOGLN("Incoming: " + topic + " - " + payload);
  if (topic == HA_STATUS_TOPIC)
  {
    // Home Assistant restarted: the configs are not retained, send them again.
    if (payload == "online" && discovery_enabled_)
    {
      publishDiscovery_(true);
      // The states that are not retained would stay unknown. Home Assistant
      // subscribes to them only after handling the configs: send them later.
      ha_refresh_pending_ = true;
      ha_refresh_ms_ = millis();
    }
    return;
  }
  String prefix = mqtt_topic_prefix_ + "/";
  if (topic.startsWith(prefix))
  {
    handleCommand_(topic.substring(prefix.length()), payload);
  }
}

void Iot::handleCommand_(const String &command, const String &payload)
{
  if (command == "light/color/set")
  {
    RgbColor color;
    if (mqttStringToRgb_(payload, &color))
    {
      setColor_(color);
    }
  }
  else if (command == "light/switch/set")
  {
    toggleDisplay_(payload);
  }
  else if (command == "light/matrix/set")
  {
    setMatrixFromPayload_(payload);
  }
  else if (command == "light/matrix/unset")
  {
    display_->clearMatrix();
  }
  else if (command == "light/limit/set")
  {
    long milliamps = payload.toInt();
    if (milliamps >= LED_LIMIT_MIN_MILLIAMPS && milliamps <= LED_LIMIT_MAX_MILLIAMPS &&
        milliamps != display_->getMaxMilliamps())
    {
      display_->setMaxMilliamps(milliamps);
      eventLog("LED limit set to " + String(milliamps) + " mA");
      Preferences prefs;
      prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
      prefs.putUShort(PREFS_LED_LIMIT_KEY, milliamps);
      prefs.end();
    }
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/light/limit",
        String(display_->getMaxMilliamps()), false /* retained */, 0 /* QoS */);
  }
  else if (command == "light/effect/set")
  {
    // Animations play once, then the effect state goes back to the current
    // effect (see loop()).
    Display::Animation animation = Display::animationFromName(payload);
    if (animation != Display::ANIMATION_COUNT)
    {
      display_->playAnimation(animation);
      animating_ = true;
      mqtt_client_.publish(
          mqtt_topic_prefix_ + "/light/effect",
          Display::animationName(animation), false /* retained */, 0 /* QoS */);
      return;
    }
    Display::Effect effect = Display::effectFromName(payload);
    if (effect != Display::EFFECT_COUNT && effect != display_->getEffect())
    {
      display_->setEffect(effect);
      Preferences prefs;
      prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
      prefs.putUChar(PREFS_EFFECT_KEY, effect);
      prefs.end();
    }
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/light/effect",
        Display::effectName(display_->getEffect()), false /* retained */, 0 /* QoS */);
  }
  else if (command == "light/animation/set")
  {
    // Payload: an animation name, optionally followed by ",<seconds>".
    int comma = payload.indexOf(',');
    String name = comma < 0 ? payload : payload.substring(0, comma);
    name.trim();
    if (name.equalsIgnoreCase("stop"))
    {
      display_->stopAnimation();
      return;
    }
    long seconds = comma < 0 ? 0 /* default length */ : payload.substring(comma + 1).toInt();
    if (comma < 0 || (seconds >= 1 && seconds <= 600))
    {
      display_->playAnimation(Display::animationFromName(name), seconds * 1000);
    }
  }
  else if (command == "light/notify/set")
  {
    // Payload: {"color": "R,G,B", "count": N}, both optional.
    JsonDocument doc;
    if (deserializeJson(doc, payload))
    {
      return;
    }
    RgbColor color = display_->getColor();
    if (doc["color"].is<const char *>() && !mqttStringToRgb_(doc["color"].as<const char *>(), &color))
    {
      return;
    }
    int count = doc["count"] | FLASH_DEFAULT_COUNT;
    if (count >= 1 && count <= 20)
    {
      display_->flash(color, count);
    }
  }
  else if (command == "night/set")
  {
    if (setNightFromJson_(payload))
    {
      Preferences prefs;
      prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
      prefs.putBytes(PREFS_NIGHT_KEY, &night_, sizeof(night_));
      prefs.end();
      eventLog("Night mode settings changed");
    }
    publishNight_();
  }
  else if (command == "discovery/set")
  {
    bool enabled = payload == "ON";
    if (enabled || payload == "OFF")
    {
      discovery_enabled_ = enabled;
      Preferences prefs;
      prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
      prefs.putBool(PREFS_DISCOVERY_KEY, enabled);
      prefs.end();
      publishDiscovery_(enabled);
    }
  }
  else if (command.startsWith("wled/") && command.endsWith("/set"))
  {
    // wled/<setting>/set with ON or OFF.
    String setting = command.substring(5, command.length() - 4);
    bool enabled = payload == "ON";
    const char *key = setting == "realtime" ? PREFS_WLED_REALTIME_KEY
                      : setting == "sync"   ? PREFS_WLED_SYNC_KEY
                      : setting == "overlay" ? PREFS_WLED_OVERLAY_KEY
                                             : nullptr;
    bool current = setting == "realtime" ? wled_.realtimeEnabled()
                   : setting == "sync"   ? wled_.syncEnabled()
                                         : display_->realtimeOverlay();
    if (key != nullptr && (enabled || payload == "OFF") && enabled != current)
    {
      if (setting == "realtime")
      {
        wled_.setRealtimeEnabled(enabled);
      }
      else if (setting == "sync")
      {
        wled_.setSyncEnabled(enabled);
      }
      else
      {
        display_->setRealtimeOverlay(enabled);
      }
      Preferences prefs;
      prefs.begin(PREFS_NAMESPACE, false /* readOnly */);
      prefs.putBool(key, enabled);
      prefs.end();
      eventLog("WLED " + setting + (enabled ? " on" : " off"));
    }
    publishWled_();
  }
  else if (command == "diag/log/get")
  {
    String log = eventLogText();
    int start = 0;
    while (start < log.length())
    {
      int end = log.indexOf('\n', start);
      mqtt_client_.publish(mqtt_topic_prefix_ + "/diag/log", log.substring(start, end), false /* retained */, 0 /* QoS */);
      start = end + 1;
    }
  }
  else if (command == "light/text/set")
  {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);
    if (error) {
      DLOG("deserializeJson() failed: ");
      DLOGLN(error.f_str());
      return;
    }
    const char *text = doc["text"];
    if (text == nullptr) {
      DLOGLN("no text in payload");
      return;
    }
    const char *color = doc["color"];
    RgbColor col = color != nullptr ? Palette::stringToFirstRgb(String(color), display_->getColor())
                                    : display_->getColor();
    int speed = doc["delay"];
    if (speed == 0) {
      speed = 200;
    }
    bool rtl = doc["rtl"].as<int>() == 1;
    String s = text;
    scrollText_(s, col, speed, rtl);
  }
}

bool Iot::checkAdminOr401_()
{
  if (iot_web_conf_.getState() == iotwebconf::OnLine &&
      !web_server_.authenticate(IOTWEBCONF_ADMIN_USER_NAME, iot_web_conf_.getApPasswordParameter()->valueBuffer))
  {
    web_server_.requestAuthentication();
    return false;
  }
  return true;
}

void Iot::handleState_()
{
  if (!checkAdminOr401_())
  {
    return;
  }
  static const char *const modeNames[] = {"boot", "clock", "matrix", "text", "animation", "stream"};
  JsonDocument doc;
  doc["version"] = AUTO_VERSION;
  doc["name"] = iot_web_conf_.getThingName();
  doc["uptime"] = uptimeSeconds();
  doc["reset"] = resetReasonName();
  doc["heap"] = ESP.getFreeHeap();
  doc["heap_min"] = ESP.getMinFreeHeap();
  doc["ssid"] = WiFi.SSID();
  doc["rssi"] = WiFi.RSSI();
  doc["ip"] = WiFi.localIP().toString();
  doc["mac"] = WiFi.macAddress();
  char text[20];
  const DateTime now = rtc_->now();
  snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d", now.year(), now.month(), now.day(), now.hour(), now.minute(), now.second());
  doc["time"] = text;
  doc["ntp"] = parseBooleanValue(ntp_enabled_value_);
  doc["ntp_synced"] = (bool)ntp_synced;
  if (!isnan(temperature_))
  {
    doc["temperature"] = round(temperature_ * 10) / 10;
  }
  doc["ldr"] = (int)display_->getRawSensorValue();
  doc["mqtt"] = parseBooleanValue(mqtt_enabled_value_);
  doc["mqtt_connected"] = mqtt_client_.connected();
  doc["discovery"] = discovery_enabled_;
  doc["api"] = parseBooleanValue(api_enabled_value_);

  doc["on"] = display_->isOn();
  doc["lang"] = parseNumberValue(clockface_language_value_, 0, 10, 0);
  HtmlColor(display_->getColor()).ToNumericalString(text, sizeof(text));
  doc["color"] = text;
  Display::Mode mode = display_->getMode();
  doc["mode"] = mode <= Display::Mode::REALTIME ? modeNames[mode] : "";
  doc["effect"] = Display::effectName(display_->getEffect());
  JsonArray effects = doc["effects"].to<JsonArray>();
  for (int effect = 0; effect < Display::EFFECT_COUNT; effect++)
  {
    effects.add(Display::effectName(static_cast<Display::Effect>(effect)));
  }
  JsonArray animations = doc["animations"].to<JsonArray>();
  for (int animation = 0; animation < Display::ANIMATION_COUNT; animation++)
  {
    animations.add(Display::animationName(static_cast<Display::Animation>(animation)));
  }
  doc["limit"] = display_->getMaxMilliamps();
  doc["limit_min"] = LED_LIMIT_MIN_MILLIAMPS;
  doc["limit_max"] = LED_LIMIT_MAX_MILLIAMPS;

  JsonObject night = doc["night"].to<JsonObject>();
  night["enabled"] = night_.enabled;
  snprintf(text, sizeof(text), "%02d:%02d", night_.start / 60, night_.start % 60);
  night["start"] = text;
  snprintf(text, sizeof(text), "%02d:%02d", night_.end / 60, night_.end % 60);
  night["end"] = text;
  String days;
  for (int day = 0; day < 7; day++)
  {
    if (night_.days & (1 << day))
    {
      days += char('1' + day);
    }
  }
  night["days"] = days;
  night["brightness"] = night_.brightness;
  night["active"] = night_active_;

  JsonObject wled = doc["wled"].to<JsonObject>();
  wled["realtime"] = wled_.realtimeEnabled();
  wled["sync"] = wled_.syncEnabled();
  wled["overlay"] = display_->realtimeOverlay();
  wled["live"] = mode == Display::Mode::REALTIME;

  if (web_server_.hasArg("log"))
  {
    doc["log"] = eventLogText();
  }

  String body;
  serializeJson(doc, body);
  web_server_.sendHeader("Cache-Control", "no-store");
  web_server_.send(HTTP_OK, "application/json", body);
}

void Iot::addFrameViewer_()
{
  if (!checkAdminOr401_())
  {
    return;
  }
  for (FrameViewer &viewer : frame_viewers_)
  {
    if (viewer.active)
    {
      continue;
    }
    // The web server lets go of the client after this, the copy keeps the
    // connection open.
    viewer.client = web_server_.client();
    viewer.client.setNoDelay(true);
    viewer.active = true;
    viewer.out = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
                 "Cache-Control: no-store\r\nConnection: close\r\n\r\nretry: 1000\n\n";
    viewer.sent = 0;
    viewer.version = frame_version_ - 1; // Send the current frame first.
    viewer.sentMs = millis();
    return;
  }
  // No room: tells the page to stop trying, it asks for /frame instead.
  web_server_.send(204, "text/plain", "");
}

void Iot::streamFrames_()
{
  bool active = false;
  for (const FrameViewer &viewer : frame_viewers_)
  {
    active |= viewer.active;
  }
  unsigned long now = millis();
  if (!active || now - frame_ms_ < LIVE_FRAME_INTERVAL)
  {
    return;
  }
  frame_ms_ = now;
  frame_next_ = "";
  display_->frameHex(frame_next_);
  if (frame_next_ != frame_)
  {
    std::swap(frame_, frame_next_);
    frame_version_++;
  }

  for (FrameViewer &viewer : frame_viewers_)
  {
    if (!viewer.active)
    {
      continue;
    }
    if (viewer.sent >= viewer.out.length())
    {
      if (viewer.version != frame_version_)
      {
        viewer.version = frame_version_;
        viewer.out = "data: ";
        viewer.out += frame_;
        viewer.out += "\n\n";
        viewer.sent = 0;
      }
      else if (now - viewer.sentMs >= LIVE_KEEPALIVE_INTERVAL)
      {
        viewer.out = ":\n\n";
        viewer.sent = 0;
      }
      else
      {
        continue;
      }
    }
    // WiFiClient::write() can wait for seconds on a slow page and would stop
    // the clock: send what fits now, the rest on the next rounds.
    int sent = lwip_send(viewer.client.fd(), viewer.out.c_str() + viewer.sent,
                         viewer.out.length() - viewer.sent, MSG_DONTWAIT);
    if (sent > 0)
    {
      viewer.sent += sent;
      viewer.sentMs = now;
    }
    else if ((errno != EAGAIN && errno != EWOULDBLOCK) || now - viewer.sentMs > LIVE_TIMEOUT)
    {
      viewer.client.stop();
      viewer.client = WiFiClient();
      viewer.active = false;
      viewer.out = "";
    }
  }
}

void Iot::handleControl_()
{
  if (!checkAdminOr401_())
  {
    return;
  }
  String command = web_server_.arg("cmd");
  if (command.length() == 0 || command.length() > 32)
  {
    web_server_.send(400, "text/plain", "Missing command");
    return;
  }
  handleCommand_(command, web_server_.arg("value"));
  web_server_.send(HTTP_OK, "text/plain", "OK");
}

bool Iot::checkAPIEnabledOr403_()
{
  if (parseBooleanValue(api_enabled_value_)) {
    return true;
  }  
  web_server_.send(403, "text/plain", "API not enabled");
  return false;
}

void Iot::toggleDisplay_(String payload)
{
  if (payload == "ON")
  {
    display_->setOn();
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/light/switch",
        "ON", true /* retained */, 0 /* QoS */);
  }
  else if (payload == "OFF")
  {
    display_->setOff();
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/light/switch",
        "OFF", true /* retained */, 0 /* QoS */);
  }
}

void Iot::setColor_(RgbColor color)
{
  display_->setColor(color);
  // Saved a few seconds later: a color picker sends many values.
  color_save_ms_ = millis();
  color_save_pending_ = true;
  mqtt_client_.publish(
      mqtt_topic_prefix_ + "/light/color",
      rgbToMqttString_(color), true /* retained */, 0 /* QoS */);
}

void Iot::applyWledSync_(bool on, RgbColor color)
{
  if (on != display_->isOn())
  {
    toggleDisplay_(on ? "ON" : "OFF");
  }
  // Black is how WLED sends a low brightness rounded down: keep the color.
  if (on && color != RgbColor(0) && color != display_->getColor())
  {
    setColor_(color);
  }
}

void Iot::publishWled_()
{
  mqtt_client_.publish(mqtt_topic_prefix_ + "/wled/realtime", wled_.realtimeEnabled() ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
  mqtt_client_.publish(mqtt_topic_prefix_ + "/wled/sync", wled_.syncEnabled() ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
  mqtt_client_.publish(mqtt_topic_prefix_ + "/wled/overlay", display_->realtimeOverlay() ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
  mqtt_client_.publish(mqtt_topic_prefix_ + "/wled/live", display_->getMode() == Display::Mode::REALTIME ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
}

bool Iot::setMatrixFromPayload_(const String &payload) {
  if (payload.length() < 110) {
    DLOG("Matrix payload is too short :");
    DLOGLN(payload.length());
    return false;
  }
  display_->setMatrix(Palette::stringToRgb(payload, display_->getColor()));
  return true;
}

void Iot::scrollText_(String &text, RgbColor color, int speed, bool rightToLeft) {
  if (display_->getMode() == Display::Mode::TICKER)
  {
    DLOGLN("Ticker already active, cancelling.");
    return;
    // TODO: queue up requests instead of dropping them ?
  }
  if (text.length() > 0 && text.length() <= TICKER_MAX_LENGTH) {
    display_->scrollText(text, color, speed, rightToLeft);
  } else {
    DLOG("Text length out of bounds");
    DLOGLN(text.length());
  }
}
void Iot::updateNight(uint32_t secondsOfDay, uint8_t weekday)
{
  bool active = night_.isActive(secondsOfDay, weekday);
  display_->setNightLevel(active ? night_.brightness : 100);
  if (active != night_active_)
  {
    night_active_ = active;
    if (mqtt_client_.connected())
    {
      mqtt_client_.publish(mqtt_topic_prefix_ + "/night/active", active ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
    }
  }
}

bool Iot::setNightFromJson_(const String &payload)
{
  JsonDocument doc;
  if (deserializeJson(doc, payload))
  {
    return false;
  }
  NightMode night = night_;
  if (doc["enabled"].is<bool>())
  {
    night.enabled = doc["enabled"];
  }
  // Times as "HH:MM".
  for (const char *key : {"start", "end"})
  {
    if (doc[key].is<const char *>())
    {
      int hour, minute;
      if (sscanf(doc[key].as<const char *>(), "%d:%d", &hour, &minute) != 2 || hour < 0 || hour > 23 || minute < 0 || minute > 59)
      {
        return false;
      }
      (strcmp(key, "start") == 0 ? night.start : night.end) = hour * 60 + minute;
    }
  }
  // Days as digits, 1 = Monday ... 7 = Sunday.
  if (doc["days"].is<const char *>())
  {
    night.days = 0;
    for (const char *day = doc["days"].as<const char *>(); *day; day++)
    {
      if (*day < '1' || *day > '7')
      {
        return false;
      }
      night.days |= 1 << (*day - '1');
    }
  }
  if (doc["brightness"].is<int>())
  {
    int brightness = doc["brightness"];
    if (brightness < 0 || brightness > 100)
    {
      return false;
    }
    night.brightness = brightness;
  }
  night_ = night;
  return true;
}

void Iot::publishNight_()
{
  JsonDocument doc;
  char time[6];
  doc["enabled"] = night_.enabled;
  snprintf(time, sizeof(time), "%02d:%02d", night_.start / 60, night_.start % 60);
  doc["start"] = time;
  snprintf(time, sizeof(time), "%02d:%02d", night_.end / 60, night_.end % 60);
  doc["end"] = time;
  String days;
  for (int day = 0; day < 7; day++)
  {
    if (night_.days & (1 << day))
    {
      days += char('1' + day);
    }
  }
  doc["days"] = days;
  doc["brightness"] = night_.brightness;
  String payload;
  serializeJson(doc, payload);
  mqtt_client_.publish(mqtt_topic_prefix_ + "/night", payload, false /* retained */, 0 /* QoS */);
  mqtt_client_.publish(mqtt_topic_prefix_ + "/night/active", night_active_ ? "ON" : "OFF", false /* retained */, 0 /* QoS */);
}

void Iot::publishStates_()
{
  mqtt_client_.publish(
      mqtt_topic_prefix_ + "/light/limit",
      String(display_->getMaxMilliamps()), false /* retained */, 0 /* QoS */);
  // During an animation the effect state is its name, until it ends.
  if (!animating_)
  {
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/light/effect",
        Display::effectName(display_->getEffect()), false /* retained */, 0 /* QoS */);
  }
  publishNight_();
  publishWled_();
}

void Iot::publishDiagnostics_(bool all)
{
  if (all)
  {
    last_mqtt_heartbeat_ = millis();
    // Not retained: a stale value must not survive a reboot.
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/diag/reset_reason",
        resetReasonName(), false /* retained */, 0 /* QoS */);
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/diag/uptime",
        String(uptimeSeconds()), false /* retained */, 0 /* QoS */);
  }

  int ldr = display_->getRawSensorValue();
  // Even averaged, the light sensor swings over most of its range within a
  // minute with a steady light, so a change says nothing: heartbeat only.
  if (all || published_ldr_ < 0)
  {
    published_ldr_ = ldr;
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/sensor/ldr",
        String(ldr), true /* retained */, 0 /* QoS */);
  }

  // The DS3231 measures in steps of 0.25 °C.
  if (!isnan(temperature_) &&
      (all || isnan(published_temperature_) || fabsf(temperature_ - published_temperature_) >= 0.2f))
  {
    published_temperature_ = temperature_;
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/sensor/temperature",
        String(temperature_, 2), false /* retained */, 0 /* QoS */);
  }

  int rssi = WiFi.RSSI();
  if (rssi != 0 && (all || abs(rssi - published_rssi_) >= MQTT_RSSI_MIN_CHANGE))
  {
    published_rssi_ = rssi;
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/diag/rssi",
        String(rssi), false /* retained */, 0 /* QoS */);
  }

  // Lowest free heap since boot: a slow fall points to a leak.
  uint32_t heapMin = ESP.getMinFreeHeap();
  if (all || heapMin != published_heap_min_)
  {
    published_heap_min_ = heapMin;
    mqtt_client_.publish(
        mqtt_topic_prefix_ + "/diag/heap_min",
        String(heapMin), false /* retained */, 0 /* QoS */);
  }
}

void Iot::publishDiscovery_(bool enabled)
{
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  mac.toLowerCase();
  const String id = "wordclock_" + mac;

  // One entry per entity: component, object id, then extra config.
  struct Entity
  {
    const char *component;
    const char *object;
  };
  const Entity entities[] = {
      {"light", "light"},
      {"sensor", "ldr"},
      {"sensor", "temperature"},
      {"sensor", "uptime"},
      {"sensor", "reset_reason"},
      {"sensor", "rssi"},
      {"sensor", "heap_min"},
      {"sensor", "led_limit"},
      {"binary_sensor", "night"},
      {"button", "notify"},
      {"switch", "wled_realtime"},
      {"switch", "wled_sync"},
      {"switch", "wled_overlay"},
      {"binary_sensor", "wled_live"},
  };

  for (const Entity &entity : entities)
  {
    String topic = String(HA_DISCOVERY_PREFIX) + "/" + entity.component + "/" + id + "/" + entity.object + "/config";
    if (!enabled)
    {
      // An empty config removes the entity from Home Assistant.
      mqtt_client_.publish(topic, "", false /* retained */, 0 /* QoS */);
      continue;
    }

    JsonDocument doc;
    doc["~"] = mqtt_topic_prefix_;
    doc["uniq_id"] = id + "_" + entity.object;
    doc["avty_t"] = "~/availability";
    JsonObject device = doc["dev"].to<JsonObject>();
    device["ids"].add(id);
    device["name"] = "Wordclock";
    device["mdl"] = "Wordclock";
    device["sw"] = AUTO_VERSION;

    String object = entity.object;
    if (object == "light")
    {
      doc["name"] = nullptr; // Named after the device.
      doc["obj_id"] = "wordclock";
      doc["stat_t"] = "~/light/switch";
      doc["cmd_t"] = "~/light/switch/set";
      doc["rgb_stat_t"] = "~/light/color";
      doc["rgb_cmd_t"] = "~/light/color/set";
      doc["fx_stat_t"] = "~/light/effect";
      doc["fx_cmd_t"] = "~/light/effect/set";
      JsonArray effects = doc["fx_list"].to<JsonArray>();
      for (int effect = 0; effect < Display::EFFECT_COUNT; effect++)
      {
        effects.add(Display::effectName(static_cast<Display::Effect>(effect)));
      }
      for (int animation = 0; animation < Display::ANIMATION_COUNT; animation++)
      {
        effects.add(Display::animationName(static_cast<Display::Animation>(animation)));
      }
    }
    else if (object == "ldr")
    {
      doc["name"] = "Light sensor";
      doc["stat_t"] = "~/sensor/ldr";
      doc["stat_cla"] = "measurement";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "temperature")
    {
      doc["name"] = "Temperature";
      doc["stat_t"] = "~/sensor/temperature";
      doc["dev_cla"] = "temperature";
      doc["unit_of_meas"] = "°C";
      doc["stat_cla"] = "measurement";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "uptime")
    {
      doc["name"] = "Uptime";
      doc["stat_t"] = "~/diag/uptime";
      doc["dev_cla"] = "duration";
      doc["unit_of_meas"] = "s";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "reset_reason")
    {
      doc["name"] = "Last reset";
      doc["stat_t"] = "~/diag/reset_reason";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "rssi")
    {
      doc["name"] = "WiFi signal";
      doc["stat_t"] = "~/diag/rssi";
      doc["dev_cla"] = "signal_strength";
      doc["unit_of_meas"] = "dBm";
      doc["stat_cla"] = "measurement";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "heap_min")
    {
      doc["name"] = "Lowest free memory";
      doc["stat_t"] = "~/diag/heap_min";
      doc["dev_cla"] = "data_size";
      doc["unit_of_meas"] = "B";
      doc["stat_cla"] = "measurement";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "led_limit")
    {
      doc["name"] = "LED limit";
      doc["stat_t"] = "~/light/limit";
      doc["dev_cla"] = "current";
      doc["unit_of_meas"] = "mA";
      doc["ent_cat"] = "diagnostic";
    }
    else if (object == "night")
    {
      doc["name"] = "Night mode";
      doc["stat_t"] = "~/night/active";
    }
    else if (object == "notify")
    {
      doc["name"] = "Flash";
      doc["cmd_t"] = "~/light/notify/set";
      doc["pl_prs"] = "{}";
    }
    else if (object == "wled_realtime")
    {
      doc["name"] = "WLED stream";
      doc["stat_t"] = "~/wled/realtime";
      doc["cmd_t"] = "~/wled/realtime/set";
      doc["ent_cat"] = "config";
    }
    else if (object == "wled_sync")
    {
      doc["name"] = "WLED sync";
      doc["stat_t"] = "~/wled/sync";
      doc["cmd_t"] = "~/wled/sync/set";
      doc["ent_cat"] = "config";
    }
    else if (object == "wled_overlay")
    {
      doc["name"] = "WLED on time only";
      doc["stat_t"] = "~/wled/overlay";
      doc["cmd_t"] = "~/wled/overlay/set";
      doc["ent_cat"] = "config";
    }
    else if (object == "wled_live")
    {
      doc["name"] = "WLED stream active";
      doc["stat_t"] = "~/wled/live";
    }

    String payload;
    serializeJson(doc, payload);
    mqtt_client_.publish(topic, payload, false /* retained */, 0 /* QoS */);
  }
}
