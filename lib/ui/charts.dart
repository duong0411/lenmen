import 'package:fl_chart/fl_chart.dart';
import 'package:flutter/material.dart';

import '../core/lenmen_provider.dart';
import 'theme.dart';

class LenMenCharts extends StatelessWidget {
  const LenMenCharts({super.key, required this.d});
  final LenMenProvider d;

  @override
  Widget build(BuildContext context) {
    final points = d.history;
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          'Diễn biến nhiệt độ lên men',
          style: Theme.of(context).textTheme.titleLarge?.copyWith(fontSize: 18),
        ),
        const SizedBox(height: 6),
        Text(
          'Dưới ngưỡng dưới → bật sưởi; trong ngưỡng → tắt tiết kiệm điện',
          style: TextStyle(
            color: LenMenTheme.soft.withValues(alpha: 0.6),
            fontSize: 12,
          ),
        ),
        const SizedBox(height: 12),
        _ChartCard(
          child: !points.any((p) => p.temperature != null)
              ? const _Empty(text: 'Đang ghi nhận nhiệt độ...')
              : _LineChart(
                  points: points,
                  pick: (p) => p.temperature,
                  color: LenMenTheme.amber,
                  unit: '°C',
                  bandMin: d.heatMin,
                  bandMax: d.heatMax,
                ),
        ),
        const SizedBox(height: 20),
        Text(
          'Diễn biến độ ẩm',
          style: Theme.of(context).textTheme.titleLarge?.copyWith(fontSize: 18),
        ),
        const SizedBox(height: 12),
        _ChartCard(
          child: !points.any((p) => p.humidity != null)
              ? const _Empty(text: 'Đang ghi nhận độ ẩm...')
              : _LineChart(
                  points: points,
                  pick: (p) => p.humidity,
                  color: LenMenTheme.aqua,
                  unit: '%',
                ),
        ),
      ],
    );
  }
}

class _ChartCard extends StatelessWidget {
  const _ChartCard({required this.child});
  final Widget child;

  @override
  Widget build(BuildContext context) {
    return Container(
      height: 200,
      padding: const EdgeInsets.fromLTRB(8, 16, 16, 8),
      decoration: BoxDecoration(
        color: LenMenTheme.panel.withValues(alpha: 0.85),
        borderRadius: BorderRadius.circular(18),
        border: Border.all(color: Colors.white.withValues(alpha: 0.08)),
      ),
      child: child,
    );
  }
}

class _Empty extends StatelessWidget {
  const _Empty({required this.text});
  final String text;

  @override
  Widget build(BuildContext context) {
    return Center(
      child: Text(
        text,
        style: TextStyle(color: LenMenTheme.soft.withValues(alpha: 0.5)),
      ),
    );
  }
}

class _LineChart extends StatelessWidget {
  const _LineChart({
    required this.points,
    required this.pick,
    required this.color,
    required this.unit,
    this.bandMin,
    this.bandMax,
  });

  final List<TelemetryPoint> points;
  final double? Function(TelemetryPoint) pick;
  final Color color;
  final String unit;
  final double? bandMin;
  final double? bandMax;

  @override
  Widget build(BuildContext context) {
    final spots = <FlSpot>[];
    for (var i = 0; i < points.length; i++) {
      final v = pick(points[i]);
      if (v != null) spots.add(FlSpot(i.toDouble(), v));
    }
    if (spots.isEmpty) return const _Empty(text: 'Chưa có dữ liệu');

    var minY = spots.map((e) => e.y).reduce((a, b) => a < b ? a : b) - 2;
    var maxY = spots.map((e) => e.y).reduce((a, b) => a > b ? a : b) + 2;
    if (bandMin != null && bandMin! < minY) minY = bandMin! - 1;
    if (bandMax != null && bandMax! > maxY) maxY = bandMax! + 1;

    return LineChart(
      LineChartData(
        minY: minY,
        maxY: maxY,
        gridData: FlGridData(
          show: true,
          drawVerticalLine: false,
          getDrawingHorizontalLine: (_) => FlLine(
            color: Colors.white.withValues(alpha: 0.06),
            strokeWidth: 1,
          ),
        ),
        borderData: FlBorderData(show: false),
        titlesData: FlTitlesData(
          topTitles: const AxisTitles(sideTitles: SideTitles(showTitles: false)),
          rightTitles:
              const AxisTitles(sideTitles: SideTitles(showTitles: false)),
          bottomTitles:
              const AxisTitles(sideTitles: SideTitles(showTitles: false)),
          leftTitles: AxisTitles(
            sideTitles: SideTitles(
              showTitles: true,
              reservedSize: 36,
              getTitlesWidget: (v, _) => Text(
                '${v.toStringAsFixed(0)}$unit',
                style: TextStyle(
                  fontSize: 10,
                  color: LenMenTheme.soft.withValues(alpha: 0.55),
                ),
              ),
            ),
          ),
        ),
        extraLinesData: ExtraLinesData(
          horizontalLines: [
            if (bandMin != null)
              HorizontalLine(
                y: bandMin!,
                color: LenMenTheme.amber.withValues(alpha: 0.45),
                strokeWidth: 1,
                dashArray: [6, 4],
                label: HorizontalLineLabel(
                  show: true,
                  alignment: Alignment.topRight,
                  style: TextStyle(
                    fontSize: 10,
                    color: LenMenTheme.amber.withValues(alpha: 0.8),
                  ),
                  labelResolver: (_) => 'Bật sưởi',
                ),
              ),
            if (bandMax != null)
              HorizontalLine(
                y: bandMax!,
                color: LenMenTheme.ice.withValues(alpha: 0.45),
                strokeWidth: 1,
                dashArray: [6, 4],
                label: HorizontalLineLabel(
                  show: true,
                  alignment: Alignment.topRight,
                  style: TextStyle(
                    fontSize: 10,
                    color: LenMenTheme.ice.withValues(alpha: 0.8),
                  ),
                  labelResolver: (_) => 'Trong ngưỡng',
                ),
              ),
          ],
        ),
        lineBarsData: [
          LineChartBarData(
            spots: spots,
            isCurved: true,
            color: color,
            barWidth: 2.5,
            isStrokeCapRound: true,
            dotData: const FlDotData(show: false),
            belowBarData: BarAreaData(
              show: true,
              color: color.withValues(alpha: 0.12),
            ),
          ),
        ],
      ),
    );
  }
}
