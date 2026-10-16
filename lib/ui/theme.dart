import 'package:flutter/material.dart';
import 'package:google_fonts/google_fonts.dart';

/// LenMen: xanh teal + amber (đèn)
class LenMenTheme {
  static const Color deep = Color(0xFF0A1A14);
  static const Color panel = Color(0xFF122820);
  static const Color mist = Color(0xFF1E3F32);
  static const Color aqua = Color(0xFF2DB88A);
  static const Color ice = Color(0xFFB8F0D8);
  static const Color amber = Color(0xFFF0A202);
  static const Color soft = Color(0xFFE4F5EC);

  static ThemeData dark() {
    final display = GoogleFonts.syneTextTheme();
    final body = GoogleFonts.dmSansTextTheme();

    return ThemeData(
      useMaterial3: true,
      brightness: Brightness.dark,
      scaffoldBackgroundColor: deep,
      colorScheme: const ColorScheme.dark(
        primary: aqua,
        secondary: amber,
        surface: panel,
        onPrimary: deep,
        onSecondary: deep,
        onSurface: soft,
      ),
      textTheme: body.copyWith(
        displayMedium: display.displayMedium?.copyWith(
          color: soft,
          fontWeight: FontWeight.w800,
          letterSpacing: -0.8,
        ),
        titleLarge: display.titleLarge?.copyWith(
          color: soft,
          fontWeight: FontWeight.w700,
        ),
        bodyLarge: body.bodyLarge?.copyWith(color: soft),
        bodyMedium: body.bodyMedium?.copyWith(color: soft.withValues(alpha: 0.88)),
      ),
    );
  }
}
