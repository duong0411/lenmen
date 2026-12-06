import 'package:flutter/material.dart';
import 'package:flutter_animate/flutter_animate.dart';
import 'package:provider/provider.dart';

import '../core/auth_provider.dart';
import '../core/config.dart';
import '../core/lenmen_provider.dart';
import 'charts.dart';
import 'theme.dart';
import 'widgets/feedback.dart';

class HomePage extends StatefulWidget {
  const HomePage({super.key});

  @override
  State<HomePage> createState() => _HomePageState();
}

class _HomePageState extends State<HomePage> {
  RangeValues? _draftRange;

  Future<void> _changeDevice() async {
    context.read<LenMenProvider>().disconnectChip();
    await context.read<AuthProvider>().clearBoundChip();
    if (mounted) {
      showAppSnack(context, message: 'Nhập Chip ID khác để kết nối lại');
    }
  }

  @override
  Widget build(BuildContext context) {
    final d = context.watch<LenMenProvider>();
    final auth = context.watch<AuthProvider>();
    final live = d.mqttConnected && d.hasTelemetry;
    final configured = d.heatConfigured;
    final range = _draftRange ??
        (configured
            ? RangeValues(d.heatMin!, d.heatMax!)
            : const RangeValues(10, 40));

    return Scaffold(
      body: Container(
        width: double.infinity,
        height: double.infinity,
        decoration: const BoxDecoration(
          gradient: LinearGradient(
            begin: Alignment.topLeft,
            end: Alignment.bottomRight,
            colors: [Color(0xFF06140F), LenMenTheme.deep, Color(0xFF142A18)],
          ),
        ),
        child: SafeArea(
          child: RefreshIndicator(
            color: LenMenTheme.aqua,
            onRefresh: d.reconnect,
            child: ListView(
              physics: const AlwaysScrollableScrollPhysics(
                parent: BouncingScrollPhysics(),
              ),
              padding: const EdgeInsets.fromLTRB(20, 8, 20, 40),
              children: [
                Row(
                  children: [
                    Expanded(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Text(
                            'Xin chào${auth.user?.name.isNotEmpty == true ? ', ${auth.user!.name.split(' ').last}' : ''}',
                            style: Theme.of(context)
                                .textTheme
                                .titleLarge
                                ?.copyWith(fontSize: 15),
                          ),
                          const SizedBox(height: 4),
                          Row(
                            children: [
                              Container(
                                width: 8,
                                height: 8,
                                decoration: BoxDecoration(
                                  color: live
                                      ? LenMenTheme.aqua
                                      : LenMenTheme.amber,
                                  shape: BoxShape.circle,
                                ),
                              ),
                              const SizedBox(width: 8),
                              Flexible(
                                child: Text(
                                  live
                                      ? 'Chip ${AppConfig.chipId} · lên men đang chạy'
                                      : 'Chip ${AppConfig.chipId} · đang kết nối',
                                  style: TextStyle(
                                    fontSize: 12,
                                    color: LenMenTheme.soft
                                        .withValues(alpha: 0.75),
                                  ),
                                ),
                              ),
                            ],
                          ),
                        ],
                      ),
                    ),
                    IconButton(
                      tooltip: 'Đổi Chip ID',
                      onPressed: _changeDevice,
                      icon: const Icon(Icons.link_off_rounded,
                          color: LenMenTheme.ice),
                    ),
                    IconButton(
                      tooltip: 'Đăng xuất',
                      onPressed: () async {
                        final device = context.read<LenMenProvider>();
                        final authP = context.read<AuthProvider>();
                        device.disconnectChip();
                        await authP.clearBoundChip();
                        await authP.logout();
                      },
                      icon: Icon(Icons.logout_rounded,
                          color: LenMenTheme.soft.withValues(alpha: 0.8)),
                    ),
                  ],
                ),
                const SizedBox(height: 16),
                Text(
                  'LENMEN',
                  style: Theme.of(context).textTheme.displayMedium?.copyWith(
                        fontSize: 40,
                        height: 0.95,
                        letterSpacing: -1.2,
                      ),
                ).animate().fadeIn(duration: 400.ms),
                const SizedBox(height: 6),
                Text(
                  'Giám sát lên men · đèn sưởi tự động theo nhiệt độ',
                  style: TextStyle(
                    color: LenMenTheme.ice.withValues(alpha: 0.85),
                    fontSize: 14,
                    height: 1.35,
                  ),
                ),
                const SizedBox(height: 10),
                Text(
                  d.status,
                  style: TextStyle(
                    color: LenMenTheme.soft.withValues(alpha: 0.7),
                    fontSize: 12,
                  ),
                ),
                const SizedBox(height: 18),

                // Cảm biến
                Row(
                  children: [
                    Expanded(
                      child: _MetricTile(
                        label: 'Nhiệt độ',
                        value: d.temperature == null
                            ? '--'
                            : '${d.temperature!.toStringAsFixed(1)}°C',
                        icon: Icons.thermostat_rounded,
                        color: LenMenTheme.amber,
                      ),
                    ),
                    const SizedBox(width: 10),
                    Expanded(
                      child: _MetricTile(
                        label: 'Độ ẩm',
                        value: d.humidity == null
                            ? '--'
                            : '${d.humidity!.toStringAsFixed(0)}%',
                        icon: Icons.water_drop_rounded,
                        color: LenMenTheme.aqua,
                      ),
                    ),
                  ],
                ),
                const SizedBox(height: 10),
                _MetricTile(
                  label: 'pH lên men',
                  value: d.ph == null ? '--' : d.ph!.toStringAsFixed(2),
                  icon: Icons.science_rounded,
                  color: LenMenTheme.ice,
                  wide: true,
                ),
                const SizedBox(height: 18),

                // Ngưỡng nhiệt chỉnh trên app
                _HeatRangeCard(
                  range: range,
                  configured: configured,
                  appliedMin: d.heatMin,
                  appliedMax: d.heatMax,
                  onChanged: (v) => setState(() => _draftRange = v),
                  onApply: () {
                    d.applyHeatRange(range.start, range.end);
                    setState(() => _draftRange = null);
                    showAppSnack(
                      context,
                      message:
                          'Đã gửi ngưỡng ${range.start.toStringAsFixed(0)}–${range.end.toStringAsFixed(0)}°C xuống máy',
                      success: true,
                    );
                  },
                ),
                const SizedBox(height: 12),

                // AUTO / MANUAL
                _ModeCard(
                  autoMode: d.autoMode,
                  heatMin: d.heatMin,
                  heatMax: d.heatMax,
                  onChanged: d.setAutoMode,
                ),
                const SizedBox(height: 12),

                // Đèn sưởi
                _HeaterCard(
                  lampOn: d.lampOn,
                  autoMode: d.autoMode,
                  onToggle: d.toggleLamp,
                ),
                const SizedBox(height: 22),

                LenMenCharts(d: d),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _MetricTile extends StatelessWidget {
  const _MetricTile({
    required this.label,
    required this.value,
    required this.icon,
    required this.color,
    this.wide = false,
  });

  final String label;
  final String value;
  final IconData icon;
  final Color color;
  final bool wide;

  @override
  Widget build(BuildContext context) {
    return Container(
      width: wide ? double.infinity : null,
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: color.withValues(alpha: 0.3)),
      ),
      child: Row(
        children: [
          Icon(icon, color: color, size: 26),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  label,
                  style: TextStyle(
                    fontSize: 12,
                    color: LenMenTheme.soft.withValues(alpha: 0.65),
                  ),
                ),
                Text(
                  value,
                  style: TextStyle(
                    fontSize: 24,
                    fontWeight: FontWeight.w800,
                    color: color,
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _HeatRangeCard extends StatelessWidget {
  const _HeatRangeCard({
    required this.range,
    required this.configured,
    required this.appliedMin,
    required this.appliedMax,
    required this.onChanged,
    required this.onApply,
  });

  final RangeValues range;
  final bool configured;
  final double? appliedMin;
  final double? appliedMax;
  final ValueChanged<RangeValues> onChanged;
  final VoidCallback onApply;

  @override
  Widget build(BuildContext context) {
    final dirty = !configured ||
        (range.start - appliedMin!).abs() > 0.05 ||
        (range.end - appliedMax!).abs() > 0.05;

    return Container(
      padding: const EdgeInsets.fromLTRB(16, 14, 16, 12),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(18),
        border: Border.all(color: LenMenTheme.amber.withValues(alpha: 0.35)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              const Icon(Icons.tune_rounded, color: LenMenTheme.amber),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  'Ngưỡng nhiệt lên men',
                  style: Theme.of(context).textTheme.titleLarge?.copyWith(
                        fontSize: 16,
                      ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 6),
          Text(
            configured
                ? 'Dưới ${range.start.toStringAsFixed(0)}°C → bật đèn sưởi\n'
                    'Trong ngưỡng ${range.start.toStringAsFixed(0)}–${range.end.toStringAsFixed(0)}°C → tắt (tiết kiệm điện)'
                : 'Chưa có ngưỡng trên máy. Kéo chọn khoảng rồi gửi xuống.\n'
                    'Dưới ${range.start.toStringAsFixed(0)}°C → bật · ${range.start.toStringAsFixed(0)}–${range.end.toStringAsFixed(0)}°C → tắt',
            style: TextStyle(
              fontSize: 12,
              height: 1.4,
              color: LenMenTheme.soft.withValues(alpha: 0.7),
            ),
          ),
          const SizedBox(height: 8),
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Text(
                '${range.start.toStringAsFixed(0)}°C',
                style: const TextStyle(
                  color: LenMenTheme.amber,
                  fontWeight: FontWeight.w800,
                  fontSize: 18,
                ),
              ),
              Text(
                '${range.end.toStringAsFixed(0)}°C',
                style: const TextStyle(
                  color: LenMenTheme.ice,
                  fontWeight: FontWeight.w800,
                  fontSize: 18,
                ),
              ),
            ],
          ),
          RangeSlider(
            values: range,
            min: 10,
            max: 40,
            divisions: 60,
            activeColor: LenMenTheme.amber,
            inactiveColor: LenMenTheme.mist,
            labels: RangeLabels(
              '${range.start.toStringAsFixed(0)}°C',
              '${range.end.toStringAsFixed(0)}°C',
            ),
            onChanged: onChanged,
          ),
          SizedBox(
            width: double.infinity,
            child: FilledButton(
              onPressed: dirty ? onApply : null,
              style: FilledButton.styleFrom(
                backgroundColor: LenMenTheme.amber,
                foregroundColor: LenMenTheme.deep,
                disabledBackgroundColor:
                    LenMenTheme.mist.withValues(alpha: 0.5),
              ),
              child: Text(
                !configured
                    ? 'Gửi ngưỡng xuống máy'
                    : (dirty ? 'Áp dụng xuống máy' : 'Đã đồng bộ với máy'),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _ModeCard extends StatelessWidget {
  const _ModeCard({
    required this.autoMode,
    required this.heatMin,
    required this.heatMax,
    required this.onChanged,
  });

  final bool autoMode;
  final double? heatMin;
  final double? heatMax;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(16),
      ),
      child: Row(
        children: [
          Icon(
            autoMode ? Icons.auto_mode_rounded : Icons.touch_app_rounded,
            color: autoMode ? LenMenTheme.aqua : LenMenTheme.amber,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Chế độ điều khiển',
                    style: TextStyle(fontWeight: FontWeight.w700)),
                Text(
                  autoMode
                      ? (heatMin == null || heatMax == null
                          ? 'AUTO · chưa có ngưỡng trên máy'
                          : 'AUTO sưởi · ${heatMin!.toStringAsFixed(0)}–${heatMax!.toStringAsFixed(0)}°C')
                      : 'MANUAL · chỉnh đèn bằng tay',
                  style: TextStyle(
                    fontSize: 12,
                    color: LenMenTheme.soft.withValues(alpha: 0.7),
                  ),
                ),
              ],
            ),
          ),
          Switch(
            value: autoMode,
            activeThumbColor: LenMenTheme.deep,
            activeTrackColor: LenMenTheme.aqua,
            onChanged: onChanged,
          ),
        ],
      ),
    );
  }
}

class _HeaterCard extends StatelessWidget {
  const _HeaterCard({
    required this.lampOn,
    required this.autoMode,
    required this.onToggle,
  });

  final bool lampOn;
  final bool autoMode;
  final VoidCallback onToggle;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(16),
        border: Border.all(
          color: lampOn
              ? LenMenTheme.amber.withValues(alpha: 0.55)
              : LenMenTheme.mist,
        ),
      ),
      child: Row(
        children: [
          Icon(
            lampOn ? Icons.local_fire_department_rounded : Icons.power_settings_new,
            color: lampOn ? LenMenTheme.amber : LenMenTheme.soft,
            size: 30,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Đèn sưởi lên men',
                    style: TextStyle(fontWeight: FontWeight.w700)),
                Text(
                  lampOn ? 'ĐANG SƯỞI' : 'ĐÃ TẮT',
                  style: TextStyle(
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                    color: lampOn ? LenMenTheme.amber : LenMenTheme.soft,
                  ),
                ),
              ],
            ),
          ),
          FilledButton(
            onPressed: autoMode
                ? () => showAppSnack(
                      context,
                      message: 'Tắt AUTO (chuyển MANUAL) để bật/tắt sưởi',
                    )
                : onToggle,
            style: FilledButton.styleFrom(
              backgroundColor: lampOn ? LenMenTheme.amber : LenMenTheme.aqua,
              foregroundColor: LenMenTheme.deep,
            ),
            child: Text(lampOn ? 'TẮT' : 'BẬT'),
          ),
        ],
      ),
    );
  }
}
