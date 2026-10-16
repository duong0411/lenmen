/// Cấu hình MQTT LenMen (chip 888)
class AppConfig {
  static const String apiBaseUrl = 'https://duynguyen.io.vn/api';
  static const String brokerUrl = 'wss://mqtt.duynguyen.io.vn/mqtt';
  static const String defaultChipId = '888';
  static const String deviceName = 'LenMen ESP32';

  /// AUTO: bật đèn khi T < 26°C, tắt khi T >= 32°C
  static const double tempOnC = 26.0;
  static const double tempOffC = 32.0;

  static String chipId = defaultChipId;

  static void setChipId(String id) {
    final cleaned = id.trim();
    chipId = cleaned.isEmpty ? defaultChipId : cleaned;
  }

  static String get topicOnline => 'tele/$chipId/status';
  static String get topicTemp => 'tele/${chipId}_temp_livingroom/status';
  static String get topicHumi => 'tele/${chipId}_humi_living_room/status';
  static String get topicPh => 'tele/${chipId}_ph_ferment/status';
  static String get topicLed => 'tele/${chipId}_led1/status';
  static String get topicMode => 'tele/${chipId}_fan_livingroom/status';

  static String get cmndLed => 'cmnd/${chipId}_led1/POWER';
  static String get cmndMode => 'cmnd/${chipId}_fan_livingroom/POWER';

  static List<String> get subscribeTopics => [
        topicOnline,
        topicTemp,
        topicHumi,
        topicPh,
        topicLed,
        topicMode,
      ];
}
