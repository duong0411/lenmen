import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import 'package:provider/provider.dart';

import 'core/auth_provider.dart';
import 'core/lenmen_provider.dart';
import 'ui/connect_page.dart';
import 'ui/home_page.dart';
import 'ui/login_page.dart';
import 'ui/theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  SystemChrome.setSystemUIOverlayStyle(
    const SystemUiOverlayStyle(
      statusBarColor: Colors.transparent,
      statusBarIconBrightness: Brightness.light,
    ),
  );
  runApp(const LenMenApp());
}

class LenMenApp extends StatefulWidget {
  const LenMenApp({super.key});

  @override
  State<LenMenApp> createState() => _LenMenAppState();
}

class _LenMenAppState extends State<LenMenApp> {
  late final AuthProvider _auth = AuthProvider()..bootstrap();
  late final LenMenProvider _device = LenMenProvider();

  @override
  void dispose() {
    _device.dispose();
    _auth.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return MultiProvider(
      providers: [
        ChangeNotifierProvider.value(value: _auth),
        ChangeNotifierProvider.value(value: _device),
      ],
      child: MaterialApp(
        title: 'LenMen',
        debugShowCheckedModeBanner: false,
        theme: LenMenTheme.dark(),
        home: const _AuthGate(),
      ),
    );
  }
}

class _AuthGate extends StatelessWidget {
  const _AuthGate();

  @override
  Widget build(BuildContext context) {
    final auth = context.watch<AuthProvider>();

    if (auth.booting) {
      return const Scaffold(
        backgroundColor: LenMenTheme.deep,
        body: Center(child: CircularProgressIndicator(color: LenMenTheme.aqua)),
      );
    }

    if (!auth.isLoggedIn) return const LoginPage();

    final device = context.watch<LenMenProvider>();
    if (!device.canEnterSystem) return const ConnectPage();
    return const HomePage();
  }
}
