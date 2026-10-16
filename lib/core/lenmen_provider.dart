import 'dart:async';

import 'package:flutter/foundation.dart';

import 'config.dart';
import 'mqtt_service.dart';

class LenMenProvider extends ChangeNotifier {
  LenMenProvider({MqttService? mqtt}) : _mqtt = mqtt ?? MqttService();

  final MqttService _mqtt;
  StreamSubscription? _sub;

  bool connecting = false;
  bool online = false;
  DateTime? lastUpdate;

  bool chipVerified = false;
  String linkedChipId = '';
  bool chipBound = false;

  double? temperature;
  double? humidity;
  double? ph;
  bool lampOn = false;
  bool autoMode = true;
  String status = 'Chưa kết nối';

  bool get mqttConnected => _mqtt.isConnected;
  bool get hasTelemetry =>
      temperature != null || humidity != null || ph != null;

  bool get canEnterSystem =>
      chipBound &&
      mqttConnected &&
      chipVerified &&
      linkedChipId == AppConfig.chipId &&
      (online || hasTelemetry);

  Future<void> start({bool force = false}) async {
    connecting = true;
    if (force) {
      chipVerified = false;
      linkedChipId = '';
      online = false;
    }
    status = 'Đang kết nối chip ${AppConfig.chipId}...';
    notifyListeners();

    _sub ??= _mqtt.messages.listen(_onMessage);

    final ok = await _mqtt.connect(force: force);
    connecting = false;
    if (!ok) {
      status = 'Chưa kết nối được — kéo xuống để thử lại';
      notifyListeners();
      return;
    }
    status = 'MQTT OK — chờ chip ${AppConfig.chipId}...';
    notifyListeners();
  }

  Future<bool> connectWithChip(String rawChipId) async {
    final id = rawChipId.trim();
    if (id.isEmpty) {
      status = 'Vui lòng nhập Chip ID';
      notifyListeners();
      return false;
    }

    AppConfig.setChipId(id);
    chipBound = true;
    chipVerified = false;
    linkedChipId = '';
    online = false;
    temperature = null;
    humidity = null;
    ph = null;
    lampOn = false;
    autoMode = true;
    lastUpdate = null;
    status = 'Đang kết nối chip ${AppConfig.chipId}...';
    notifyListeners();

    await start(force: true);
    return mqttConnected;
  }

  void disconnectChip() {
    chipBound = false;
    chipVerified = false;
    linkedChipId = '';
    online = false;
    temperature = null;
    humidity = null;
    ph = null;
    status = 'Đã ngắt — nhập Chip ID để kết nối lại';
    notifyListeners();
  }

  bool _isOurChipTopic(String topic) {
    final id = AppConfig.chipId;
    return topic == 'tele/$id/status' || topic.startsWith('tele/${id}_');
  }

  void _markChipVerified() {
    chipVerified = true;
    linkedChipId = AppConfig.chipId;
  }

  void _onMessage(Map<String, dynamic> data) {
    final topic = data['topic'] as String? ?? '';
    final value = data['value'];
    if (!chipBound || !_isOurChipTopic(topic)) return;

    if (topic == AppConfig.topicOnline) {
      online = value.toString().toLowerCase() == 'online';
      if (online) {
        _markChipVerified();
        status = 'Chip ${AppConfig.chipId} online';
      } else {
        status = 'Chip ${AppConfig.chipId} offline';
      }
    } else if (topic == AppConfig.topicTemp) {
      temperature = _asDouble(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicHumi) {
      humidity = _asDouble(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicPh) {
      ph = _asDouble(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicLed) {
      lampOn = _asOn(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicMode) {
      // ON = AUTO, OFF = MANUAL
      autoMode = _asOn(value);
      _markChipVerified();
    } else {
      return;
    }

    lastUpdate = DateTime.now();
    notifyListeners();
  }

  void toggleLamp() {
    if (!_mqtt.isConnected) {
      status = 'Chưa kết nối MQTT';
      notifyListeners();
      return;
    }
    if (autoMode) {
      status = 'Đang AUTO — chuyển MANUAL để điều khiển đèn';
      notifyListeners();
      return;
    }
    final next = !lampOn;
    lampOn = next;
    status = next ? 'Bật đèn từ App' : 'Tắt đèn từ App';
    notifyListeners();
    _mqtt.setLamp(next);
  }

  void setAutoMode(bool auto) {
    if (!_mqtt.isConnected) {
      status = 'Chưa kết nối MQTT';
      notifyListeners();
      return;
    }
    autoMode = auto;
    status = auto
        ? 'AUTO: đèn theo nhiệt độ ${AppConfig.tempOnC.toInt()}–${AppConfig.tempOffC.toInt()}°C'
        : 'MANUAL: điều khiển đèn bằng tay';
    notifyListeners();
    _mqtt.setAutoMode(auto);
  }

  Future<void> reconnect() => start(force: true);

  double? _asDouble(dynamic v) {
    if (v == null) return null;
    if (v is num) return v.toDouble();
    return double.tryParse(v.toString().replaceAll(',', '.'));
  }

  bool _asOn(dynamic v) {
    final s = v.toString().toUpperCase();
    return s == 'ON' || s == '1' || s == 'TRUE';
  }

  @override
  void dispose() {
    _sub?.cancel();
    _mqtt.dispose();
    super.dispose();
  }
}
