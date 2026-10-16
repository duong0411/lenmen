import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:flutter_animate/flutter_animate.dart';
import 'package:provider/provider.dart';

import '../core/auth_provider.dart';
import '../core/lenmen_provider.dart';
import '../core/config.dart';
import 'theme.dart';
import 'widgets/feedback.dart';

/// Nhập tên chip → kết nối thiết bị → vào màn cảm biến / biểu đồ.
class ConnectPage extends StatefulWidget {
  const ConnectPage({super.key});

  @override
  State<ConnectPage> createState() => _ConnectPageState();
}

class _ConnectPageState extends State<ConnectPage> {
  late final TextEditingController _chip;
  bool _bannerShown = false;
  String? _successStatus;

  @override
  void initState() {
    super.initState();
    _chip = TextEditingController(
      text: AppConfig.chipId == AppConfig.defaultChipId ? AppConfig.defaultChipId : AppConfig.chipId,
    );
    WidgetsBinding.instance.addPostFrameCallback((_) => _showPendingBanner());
  }

  void _showPendingBanner() {
    if (!mounted || _bannerShown) return;
    final msg = context.read<AuthProvider>().consumeSuccessBanner();
    if (msg != null) {
      _bannerShown = true;
      setState(() => _successStatus = msg);
    }
  }

  @override
  void dispose() {
    _chip.dispose();
    super.dispose();
  }

  Future<void> _connect() async {
    final id = _chip.text.trim();
    if (id.isEmpty) {
      showAppSnack(context, message: 'Vui lòng nhập tên chip của máy');
      return;
    }

    final auth = context.read<AuthProvider>();
    final condenser = context.read<LenMenProvider>();

    await auth.bindChip(id);
    final ok = await condenser.connectWithChip(id);
    if (!mounted) return;

    if (!ok) {
      showAppSnack(context, message: 'Chưa kết nối được — kiểm tra mạng rồi thử lại');
      return;
    }

    showAppSnack(
      context,
      message: 'Đang tìm máy $id...',
      success: true,
    );
  }

  String _friendlyHint(LenMenProvider c, String chip) {
    if (c.connecting) return 'Đang kết nối với máy của bạn...';
    if (!c.chipBound) return 'Nhập tên chip rồi bấm Tiếp tục để xem nước và biểu đồ.';
    if (!c.mqttConnected) return 'Chưa kết nối được — hãy thử lại.';
    if (!c.chipVerified || c.linkedChipId != AppConfig.chipId) {
      return 'Đang chờ máy $chip phản hồi...';
    }
    if (!c.online && !c.hasTelemetry) return 'Máy $chip chưa sẵn sàng — hãy bật thiết bị.';
    return 'Đã tìm thấy máy — đang mở bảng theo dõi...';
  }

  @override
  Widget build(BuildContext context) {
    final c = context.watch<LenMenProvider>();
    final auth = context.watch<AuthProvider>();
    final chip = _chip.text.trim().isEmpty ? AppConfig.defaultChipId : _chip.text.trim();
    final waiting = c.chipBound && !c.canEnterSystem;

    return Scaffold(
      body: Container(
        width: double.infinity,
        height: double.infinity,
        decoration: const BoxDecoration(
          gradient: LinearGradient(
            begin: Alignment.topLeft,
            end: Alignment.bottomRight,
            colors: [Color(0xFF04181F), LenMenTheme.deep, Color(0xFF0C2A33)],
          ),
        ),
        child: Stack(
          children: [
            Positioned(
              top: -80,
              right: -50,
              child: _orb(220, LenMenTheme.aqua.withValues(alpha: 0.12))
                  .animate(onPlay: (a) => a.repeat(reverse: true))
                  .scale(
                    begin: const Offset(0.96, 0.96),
                    end: const Offset(1.06, 1.06),
                    duration: 5.seconds,
                  ),
            ),
            Positioned(
              bottom: 120,
              left: -60,
              child: _orb(180, LenMenTheme.ice.withValues(alpha: 0.07)),
            ),
            SafeArea(
              child: ListView(
                padding: const EdgeInsets.fromLTRB(28, 12, 28, 32),
                children: [
                  Row(
                    children: [
                      Text(
                        'Chọn máy',
                        style: Theme.of(context).textTheme.titleLarge?.copyWith(
                              fontSize: 16,
                              color: LenMenTheme.soft.withValues(alpha: 0.85),
                            ),
                      ),
                      const Spacer(),
                      IconButton(
                        tooltip: 'Đăng xuất',
                        onPressed: () async {
                          context.read<LenMenProvider>().disconnectChip();
                          await auth.clearBoundChip();
                          await auth.logout();
                        },
                        icon: Icon(
                          Icons.logout_rounded,
                          color: LenMenTheme.soft.withValues(alpha: 0.75),
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 20),
                  Text(
                    'LENMEN',
                    style: Theme.of(context).textTheme.displayMedium?.copyWith(
                          fontSize: 44,
                          height: 0.95,
                          letterSpacing: -1.2,
                        ),
                  ).animate().fadeIn(duration: 400.ms).slideY(begin: 0.08),
                  const SizedBox(height: 10),
                  Text(
                    'Nhập Chip ID máy LenMen để theo dõi lên men, đèn sưởi và biểu đồ.',
                    style: Theme.of(context).textTheme.bodyLarge?.copyWith(
                          color: LenMenTheme.ice.withValues(alpha: 0.9),
                          height: 1.45,
                          fontSize: 16,
                        ),
                  ),
                  const SizedBox(height: 24),
                  if (_successStatus != null) ...[
                    Container(
                      width: double.infinity,
                      padding: const EdgeInsets.all(14),
                      margin: const EdgeInsets.only(bottom: 18),
                      decoration: BoxDecoration(
                        borderRadius: BorderRadius.circular(16),
                        color: LenMenTheme.aqua.withValues(alpha: 0.14),
                        border: Border.all(color: LenMenTheme.aqua.withValues(alpha: 0.35)),
                      ),
                      child: Row(
                        children: [
                          const Icon(Icons.check_circle_rounded, color: LenMenTheme.aqua, size: 22),
                          const SizedBox(width: 10),
                          Expanded(
                            child: Text(
                              _successStatus!,
                              style: const TextStyle(
                                color: LenMenTheme.soft,
                                fontWeight: FontWeight.w700,
                                fontSize: 14,
                              ),
                            ),
                          ),
                        ],
                      ),
                    ).animate().fadeIn(duration: 350.ms),
                  ],
                  Container(
                    padding: const EdgeInsets.fromLTRB(20, 22, 20, 22),
                    decoration: BoxDecoration(
                      borderRadius: BorderRadius.circular(24),
                      color: LenMenTheme.panel.withValues(alpha: 0.65),
                      border: Border.all(color: Colors.white.withValues(alpha: 0.08)),
                    ),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          'Tên chip',
                          style: Theme.of(context).textTheme.titleLarge?.copyWith(fontSize: 17),
                        ),
                        const SizedBox(height: 6),
                        Text(
                          'Dùng đúng mã gắn trên máy ESP32 của bạn.',
                          style: Theme.of(context).textTheme.bodyMedium?.copyWith(
                                color: LenMenTheme.soft.withValues(alpha: 0.6),
                                fontSize: 13,
                              ),
                        ),
                        const SizedBox(height: 18),
                        TextField(
                          controller: _chip,
                          keyboardType: TextInputType.number,
                          textInputAction: TextInputAction.done,
                          onSubmitted: (_) {
                            if (!c.connecting) _connect();
                          },
                          inputFormatters: [
                            FilteringTextInputFormatter.allow(RegExp(r'[0-9A-Za-z_\-]')),
                          ],
                          style: Theme.of(context).textTheme.displayMedium?.copyWith(
                                fontSize: 32,
                                color: LenMenTheme.aqua,
                                letterSpacing: 2,
                              ),
                          decoration: InputDecoration(
                            hintText: 'Ví dụ ${AppConfig.defaultChipId}',
                            hintStyle: TextStyle(
                              color: LenMenTheme.aqua.withValues(alpha: 0.28),
                              fontSize: 22,
                              fontWeight: FontWeight.w700,
                              letterSpacing: 0.5,
                            ),
                            prefixIcon: const Padding(
                              padding: EdgeInsets.only(left: 8),
                              child: Icon(Icons.memory_rounded, color: LenMenTheme.ice, size: 28),
                            ),
                            filled: true,
                            fillColor: Colors.white.withValues(alpha: 0.05),
                            contentPadding: const EdgeInsets.symmetric(horizontal: 16, vertical: 20),
                            enabledBorder: OutlineInputBorder(
                              borderRadius: BorderRadius.circular(18),
                              borderSide: BorderSide(color: Colors.white.withValues(alpha: 0.08)),
                            ),
                            focusedBorder: OutlineInputBorder(
                              borderRadius: BorderRadius.circular(18),
                              borderSide: const BorderSide(color: LenMenTheme.aqua, width: 1.5),
                            ),
                          ),
                          onChanged: (_) => setState(() {}),
                        ),
                        const SizedBox(height: 14),
                        Wrap(
                          spacing: 8,
                          runSpacing: 8,
                          children: [
                            _ChipSuggestion(
                              label: AppConfig.defaultChipId,
                              selected: _chip.text.trim() == AppConfig.defaultChipId,
                              onTap: () {
                                setState(() => _chip.text = AppConfig.defaultChipId);
                              },
                            ),
                          ],
                        ),
                      ],
                    ),
                  ).animate().fadeIn(delay: 80.ms).slideY(begin: 0.05),
                  const SizedBox(height: 18),
                  AnimatedSwitcher(
                    duration: const Duration(milliseconds: 250),
                    child: Text(
                      _friendlyHint(c, chip),
                      key: ValueKey(_friendlyHint(c, chip)),
                      style: Theme.of(context).textTheme.bodyMedium?.copyWith(
                            fontSize: 14,
                            color: LenMenTheme.soft.withValues(alpha: 0.78),
                            height: 1.4,
                          ),
                    ),
                  ),
                  if (waiting) ...[
                    const SizedBox(height: 16),
                    const LinearProgressIndicator(
                      color: LenMenTheme.aqua,
                      backgroundColor: Color(0x332EC4B6),
                      minHeight: 3,
                      borderRadius: BorderRadius.all(Radius.circular(99)),
                    ),
                  ],
                  const SizedBox(height: 28),
                  SizedBox(
                    height: 56,
                    width: double.infinity,
                    child: FilledButton(
                      onPressed: c.connecting ? null : _connect,
                      style: FilledButton.styleFrom(
                        backgroundColor: LenMenTheme.aqua,
                        foregroundColor: LenMenTheme.deep,
                        disabledBackgroundColor: LenMenTheme.aqua.withValues(alpha: 0.4),
                        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(18)),
                      ),
                      child: c.connecting
                          ? const SizedBox(
                              width: 22,
                              height: 22,
                              child: CircularProgressIndicator(
                                strokeWidth: 2.2,
                                color: LenMenTheme.deep,
                              ),
                            )
                          : Text(
                              waiting ? 'Thử lại' : 'Tiếp tục',
                              style: const TextStyle(fontWeight: FontWeight.w800, fontSize: 16),
                            ),
                    ),
                  ),
                  if (auth.user?.email != null) ...[
                    const SizedBox(height: 20),
                    Text(
                      auth.user!.email,
                      textAlign: TextAlign.center,
                      style: Theme.of(context).textTheme.bodyMedium?.copyWith(
                            fontSize: 12,
                            color: LenMenTheme.soft.withValues(alpha: 0.45),
                          ),
                    ),
                  ],
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }

  Widget _orb(double size, Color color) {
    return Container(
      width: size,
      height: size,
      decoration: BoxDecoration(
        shape: BoxShape.circle,
        gradient: RadialGradient(colors: [color, color.withValues(alpha: 0)]),
      ),
    );
  }
}

class _ChipSuggestion extends StatelessWidget {
  const _ChipSuggestion({
    required this.label,
    required this.selected,
    required this.onTap,
  });

  final String label;
  final bool selected;
  final VoidCallback onTap;

  @override
  Widget build(BuildContext context) {
    return Material(
      color: Colors.transparent,
      child: InkWell(
        onTap: onTap,
        borderRadius: BorderRadius.circular(14),
        child: Ink(
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
          decoration: BoxDecoration(
            borderRadius: BorderRadius.circular(14),
            color: selected
                ? LenMenTheme.aqua.withValues(alpha: 0.18)
                : Colors.white.withValues(alpha: 0.04),
            border: Border.all(
              color: selected
                  ? LenMenTheme.aqua.withValues(alpha: 0.55)
                  : Colors.white.withValues(alpha: 0.1),
            ),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(
                selected ? Icons.check_rounded : Icons.devices_rounded,
                size: 16,
                color: selected ? LenMenTheme.aqua : LenMenTheme.soft.withValues(alpha: 0.55),
              ),
              const SizedBox(width: 8),
              Text(
                'Máy $label',
                style: TextStyle(
                  color: selected ? LenMenTheme.soft : LenMenTheme.soft.withValues(alpha: 0.75),
                  fontWeight: FontWeight.w700,
                  fontSize: 13,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
