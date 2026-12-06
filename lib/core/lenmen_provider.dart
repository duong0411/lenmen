import 'dart:async';

import 'package:flutter/foundation.dart';

import 'config.dart';
import 'mqtt_service.dart';

class TelemetryPoint {
  TelemetryPoint({
    required this.at,
    this.temperature,
    this.humidity,
  });

  final DateTime at;
  final double? temperature;
  final double? humidity;
}

class LenMenProvider extends ChangeNotifier {
  LenMenProvider({MqttService? mqtt}) : _mqtt = mqtt ?? MqttService();

  final MqttService _mqtt;
  StreamSubscription? _sub;

  static const int maxHistory = 90;
  static const Duration _historyInterval = Duration(milliseconds: 800);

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

  /// Ngưỡng sưởi do người dùng gửi xuống ESP. Null = chưa setup.
  double? heatMin;
  double? heatMax;

  bool get heatConfigured => heatMin != null && heatMax != null;

  String status = 'Chưa kết nối';
  final List<TelemetryPoint> history = [];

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
    status = 'Đang kết nối LenMen ${AppConfig.chipId}...';
    notifyListeners();

    _sub ??= _mqtt.messages.listen(_onMessage);

    final ok = await _mqtt.connect(force: force);
    connecting = false;
    if (!ok) {
      status = 'Chưa kết nối được — kéo xuống để thử lại';
      notifyListeners();
      return;
    }
    status = 'MQTT OK — chờ cảm biến lên men...';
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
    heatMin = null;
    heatMax = null;
    history.clear();
    lastUpdate = null;
    status = 'Đang kết nối LenMen ${AppConfig.chipId}...';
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
    history.clear();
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

    var sensors = false;

    if (topic == AppConfig.topicOnline) {
      online = value.toString().toLowerCase() == 'online';
      if (online) {
        _markChipVerified();
        status = 'LenMen ${AppConfig.chipId} online';
      } else {
        status = 'LenMen ${AppConfig.chipId} offline';
      }
    } else if (topic == AppConfig.topicTemp) {
      temperature = _asDouble(value);
      sensors = true;
      _markChipVerified();
    } else if (topic == AppConfig.topicHumi) {
      humidity = _asDouble(value);
      sensors = true;
      _markChipVerified();
    } else if (topic == AppConfig.topicPh) {
      ph = _asDouble(value);
      sensors = true;
      _markChipVerified();
    } else if (topic == AppConfig.topicLed) {
      lampOn = _asOn(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicMode) {
      autoMode = _asOn(value);
      _markChipVerified();
    } else if (topic == AppConfig.topicHeatMin) {
      final v = _asDouble(value);
      if (v != null) heatMin = v;
      _markChipVerified();
    } else if (topic == AppConfig.topicHeatMax) {
      final v = _asDouble(value);
      if (v != null) heatMax = v;
      _markChipVerified();
    } else {
      return;
    }

    lastUpdate = DateTime.now();
    if (sensors && hasTelemetry) _pushHistory();
    notifyListeners();
  }

  TelemetryPoint _snapshot([DateTime? at]) => TelemetryPoint(
        at: at ?? DateTime.now(),
        temperature: temperature,
        humidity: humidity,
      );

  void _pushHistory() {
    final now = DateTime.now();
    if (history.isEmpty) {
      history.add(_snapshot(now.subtract(const Duration(seconds: 1))));
      history.add(_snapshot(now));
      return;
    }
    if (now.difference(history.last.at) < _historyInterval) {
      history[history.length - 1] = _snapshot(now);
      return;
    }
    history.add(_snapshot(now));
    while (history.length > maxHistory) {
      history.removeAt(0);
    }
  }

  void toggleLamp() {
    if (!_mqtt.isConnected) {
      status = 'Chưa kết nối MQTT';
      notifyListeners();
      return;
    }
    if (autoMode) {
      status = 'Đang AUTO — chuyển MANUAL để bật/tắt đèn sưởi';
      notifyListeners();
      return;
    }
    final next = !lampOn;
    lampOn = next;
    status = next ? 'Bật đèn sưởi từ App' : 'Tắt đèn sưởi từ App';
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
        ? (heatConfigured
            ? 'AUTO: <${heatMin!.toStringAsFixed(0)}°C bật · trong ngưỡng ${heatMin!.toStringAsFixed(0)}–${heatMax!.toStringAsFixed(0)}°C tắt'
            : 'AUTO: chưa có ngưỡng — hãy đặt và gửi xuống máy')
        : 'MANUAL: điều khiển đèn sưởi bằng tay';
    notifyListeners();
    _mqtt.setAutoMode(auto);
  }

  /// Gửi khoảng nhiệt độ lên men xuống ESP (lưu EEPROM trên board)
  void applyHeatRange(double minC, double maxC) {
    if (!_mqtt.isConnected) {
      status = 'Chưa kết nối MQTT';
      notifyListeners();
      return;
    }
    var lo = minC;
    var hi = maxC;
    if (lo > hi - 0.5) lo = hi - 0.5;
    if (lo < 5) lo = 5;
    if (hi > 45) hi = 45;
    heatMin = lo;
    heatMax = hi;
    status =
        'Đã gửi ngưỡng sưởi ${lo.toStringAsFixed(0)}–${hi.toStringAsFixed(0)}°C';
    notifyListeners();
    _mqtt.setHeatRange(lo, hi);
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
