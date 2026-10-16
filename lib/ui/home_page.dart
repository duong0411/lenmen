import 'package:flutter/material.dart';
import 'package:flutter_animate/flutter_animate.dart';
import 'package:provider/provider.dart';

import '../core/auth_provider.dart';
import '../core/config.dart';
import '../core/lenmen_provider.dart';
import 'theme.dart';
import 'widgets/feedback.dart';

class HomePage extends StatelessWidget {
  const HomePage({super.key});

  Future<void> _changeDevice(BuildContext context) async {
    context.read<LenMenProvider>().disconnectChip();
    await context.read<AuthProvider>().clearBoundChip();
    if (context.mounted) {
      showAppSnack(context, message: 'Nhập Chip ID khác để kết nối lại');
    }
  }

  @override
  Widget build(BuildContext context) {
    final d = context.watch<LenMenProvider>();
    final auth = context.watch<AuthProvider>();
    final live = d.mqttConnected && d.hasTelemetry;

    return Scaffold(
      body: Container(
        width: double.infinity,
        height: double.infinity,
        decoration: const BoxDecoration(
          gradient: LinearGradient(
            begin: Alignment.topLeft,
            end: Alignment.bottomRight,
            colors: [Color(0xFF06140F), LenMenTheme.deep, Color(0xFF0F2A20)],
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
              padding: const EdgeInsets.fromLTRB(22, 8, 22, 36),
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
                                      ? 'Chip ${AppConfig.chipId} · đang hoạt động'
                                      : 'Chip ${AppConfig.chipId} · đang kết nối',
                                  style: TextStyle(
                                    fontSize: 12,
                                    color: LenMenTheme.soft.withValues(alpha: 0.75),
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
                      onPressed: () => _changeDevice(context),
                      icon: const Icon(Icons.link_off_rounded,
                          color: LenMenTheme.ice),
                    ),
                    IconButton(
                      tooltip: 'Đăng xuất',
                      onPressed: () async {
                        context.read<LenMenProvider>().disconnectChip();
                        await context.read<AuthProvider>().clearBoundChip();
                        await context.read<AuthProvider>().logout();
                      },
                      icon: Icon(Icons.logout_rounded,
                          color: LenMenTheme.soft.withValues(alpha: 0.8)),
                    ),
                  ],
                ),
                const SizedBox(height: 20),
                Text(
                  'LENMEN',
                  style: Theme.of(context).textTheme.displayMedium?.copyWith(
                        fontSize: 42,
                        height: 0.95,
                        letterSpacing: -1.2,
                      ),
                ).animate().fadeIn(duration: 400.ms),
                const SizedBox(height: 8),
                Text(
                  'Giám sát pH · độ ẩm · nhiệt độ · đèn AUTO/MAN',
                  style: TextStyle(
                    color: LenMenTheme.soft.withValues(alpha: 0.75),
                    fontSize: 14,
                  ),
                ),
                const SizedBox(height: 22),
                Text(
                  d.status,
                  style: TextStyle(
                    color: LenMenTheme.ice.withValues(alpha: 0.9),
                    fontSize: 13,
                  ),
                ),
                const SizedBox(height: 18),
                Row(
                  children: [
                    Expanded(
                      child: _SensorCard(
                        label: 'Nhiệt độ',
                        value: d.temperature == null
                            ? '--'
                            : '${d.temperature!.toStringAsFixed(1)}°C',
                        icon: Icons.thermostat_rounded,
                        color: LenMenTheme.amber,
                      ),
                    ),
                    const SizedBox(width: 12),
                    Expanded(
                      child: _SensorCard(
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
                const SizedBox(height: 12),
                _SensorCard(
                  label: 'pH',
                  value: d.ph == null ? '--' : d.ph!.toStringAsFixed(2),
                  icon: Icons.science_rounded,
                  color: LenMenTheme.ice,
                  wide: true,
                ),
                const SizedBox(height: 20),
                _ModeCard(
                  autoMode: d.autoMode,
                  onChanged: d.setAutoMode,
                ),
                const SizedBox(height: 12),
                _LampCard(
                  lampOn: d.lampOn,
                  autoMode: d.autoMode,
                  onToggle: d.toggleLamp,
                ),
                const SizedBox(height: 16),
                Container(
                  padding: const EdgeInsets.all(14),
                  decoration: BoxDecoration(
                    color: LenMenTheme.panel.withValues(alpha: 0.7),
                    borderRadius: BorderRadius.circular(14),
                    border: Border.all(
                      color: LenMenTheme.mist.withValues(alpha: 0.6),
                    ),
                  ),
                  child: Text(
                    'AUTO: bật đèn khi T < ${AppConfig.tempOnC.toInt()}°C, '
                    'tắt khi T ≥ ${AppConfig.tempOffC.toInt()}°C '
                    '(giữ trạng thái trong khoảng ${AppConfig.tempOnC.toInt()}–${AppConfig.tempOffC.toInt()}°C). '
                    'MANUAL: bật/tắt đèn bằng nút bên trên.',
                    style: TextStyle(
                      fontSize: 12,
                      height: 1.4,
                      color: LenMenTheme.soft.withValues(alpha: 0.7),
                    ),
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _SensorCard extends StatelessWidget {
  const _SensorCard({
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
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(18),
        border: Border.all(color: color.withValues(alpha: 0.35)),
      ),
      child: Row(
        children: [
          Icon(icon, color: color, size: 28),
          const SizedBox(width: 12),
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
                const SizedBox(height: 4),
                Text(
                  value,
                  style: TextStyle(
                    fontSize: 26,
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

class _ModeCard extends StatelessWidget {
  const _ModeCard({required this.autoMode, required this.onChanged});

  final bool autoMode;
  final ValueChanged<bool> onChanged;

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(18),
      ),
      child: Row(
        children: [
          Icon(
            autoMode ? Icons.auto_mode_rounded : Icons.touch_app_rounded,
            color: autoMode ? LenMenTheme.aqua : LenMenTheme.amber,
          ),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Chế độ điều khiển',
                    style: TextStyle(fontWeight: FontWeight.w700)),
                Text(
                  autoMode ? 'AUTO theo nhiệt độ' : 'MANUAL bằng tay',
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

class _LampCard extends StatelessWidget {
  const _LampCard({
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
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: LenMenTheme.panel,
        borderRadius: BorderRadius.circular(18),
        border: Border.all(
          color: lampOn
              ? LenMenTheme.amber.withValues(alpha: 0.5)
              : LenMenTheme.mist,
        ),
      ),
      child: Row(
        children: [
          Icon(
            lampOn ? Icons.lightbulb_rounded : Icons.lightbulb_outline_rounded,
            color: lampOn ? LenMenTheme.amber : LenMenTheme.soft,
            size: 32,
          ),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('Đèn / Relay',
                    style: TextStyle(fontWeight: FontWeight.w700)),
                Text(
                  lampOn ? 'ĐANG BẬT' : 'ĐANG TẮT',
                  style: TextStyle(
                    fontSize: 13,
                    color: lampOn ? LenMenTheme.amber : LenMenTheme.soft,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ],
            ),
          ),
          FilledButton(
            onPressed: autoMode
                ? () => showAppSnack(
                      context,
                      message: 'Tắt AUTO (chuyển MANUAL) để bật/tắt đèn',
                    )
                : onToggle,
            style: FilledButton.styleFrom(
              backgroundColor:
                  lampOn ? LenMenTheme.amber : LenMenTheme.aqua,
              foregroundColor: LenMenTheme.deep,
            ),
            child: Text(lampOn ? 'TẮT' : 'BẬT'),
          ),
        ],
      ),
    );
  }
}
