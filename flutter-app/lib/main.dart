import 'dart:convert';

import 'package:firebase_core/firebase_core.dart';
import 'package:firebase_messaging/firebase_messaging.dart';
import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';
import 'package:flutter_local_notifications/flutter_local_notifications.dart';
import 'package:material_ui/material_ui.dart';
import 'package:shared_preferences/shared_preferences.dart';
import 'package:webview_flutter/webview_flutter.dart';

const String kDefaultServerUrl = 'https://smart.itebaincubatortelur.cc.cd';
const String kFallbackServerUrl = 'https://app.itebaincubatortelur.cc.cd';
const String kPrefsServerUrlKey = 'server_url';
const String kFcmTopicAlerts = 'incubator_alerts';
const String kNotificationChannelId = 'smart_hatchery_alerts_v2';
const String kNotificationChannelName = 'Peringatan Inkubator Telur';
const String kNotificationChannelDesc =
    'Notifikasi darurat suhu, motor, koneksi ESP32, dan siklus inkubasi 21 hari.';

final FlutterLocalNotificationsPlugin localNotifications =
    FlutterLocalNotificationsPlugin();

final Int64List kAlertVibrationPattern = Int64List.fromList(<int>[
  0,
  400,
  200,
  400,
]);

Future<void> initLocalNotifications() async {
  const AndroidInitializationSettings androidInit =
      AndroidInitializationSettings('@drawable/ic_notif');
  const InitializationSettings initSettings = InitializationSettings(
    android: androidInit,
  );
  await localNotifications.initialize(settings: initSettings);

  final AndroidFlutterLocalNotificationsPlugin? androidPlugin =
      localNotifications
          .resolvePlatformSpecificImplementation<
            AndroidFlutterLocalNotificationsPlugin
          >();
  if (androidPlugin != null) {
    await androidPlugin.createNotificationChannel(
      AndroidNotificationChannel(
        kNotificationChannelId,
        kNotificationChannelName,
        description: kNotificationChannelDesc,
        importance: Importance.max,
        enableVibration: true,
        vibrationPattern: kAlertVibrationPattern,
        playSound: true,
      ),
    );
  }
}

Future<void> showHatcheryNotification({
  required String title,
  required String body,
  String? tag,
}) async {
  final String cleanTitle = title.trim().isEmpty ? 'Smart Hatchery' : title;
  final String cleanBody = body.trim();
  if (cleanBody.isEmpty) return;

  final int notifId = (tag != null && tag.trim().isNotEmpty)
      ? (tag.hashCode & 0x7FFFFFFF)
      : (DateTime.now().millisecondsSinceEpoch & 0x7FFFFFFF);

  final AndroidNotificationDetails androidDetails = AndroidNotificationDetails(
    kNotificationChannelId,
    kNotificationChannelName,
    channelDescription: kNotificationChannelDesc,
    icon: '@drawable/ic_notif',
    importance: Importance.max,
    priority: Priority.high,
    playSound: true,
    enableVibration: true,
    vibrationPattern: kAlertVibrationPattern,
    styleInformation: BigTextStyleInformation(
      cleanBody,
      contentTitle: cleanTitle,
    ),
  );

  await localNotifications.show(
    id: notifId,
    title: cleanTitle,
    body: cleanBody,
    notificationDetails: NotificationDetails(android: androidDetails),
  );
}

void extractAndShowRemoteMessage(RemoteMessage message) {
  String title = 'Smart Hatchery';
  String body = '';

  final RemoteNotification? notif = message.notification;
  if (notif != null) {
    if (notif.title != null && notif.title!.trim().isNotEmpty) {
      title = notif.title!;
    }
    if (notif.body != null && notif.body!.trim().isNotEmpty) {
      body = notif.body!;
    }
  }

  final Map<String, dynamic> data = message.data;
  if (data.isNotEmpty) {
    if (body.isEmpty && data['body'] != null) {
      body = data['body'].toString();
    }
    if (title == 'Smart Hatchery' && data['title'] != null) {
      title = data['title'].toString();
    }
  }

  if (body.isNotEmpty) {
    showHatcheryNotification(
      title: title,
      body: body,
      tag: data['alert_type']?.toString(),
    );
  }
}

@pragma('vm:entry-point')
Future<void> firebaseMessagingBackgroundHandler(RemoteMessage message) async {
  try {
    await Firebase.initializeApp();
    await initLocalNotifications();
    // Jika payload hanya berisi data (tanpa blok notification OS), tampilkan manual.
    if (message.notification == null && message.data.isNotEmpty) {
      extractAndShowRemoteMessage(message);
    }
  } catch (e) {
    debugPrint('[FCM Background] Error: $e');
  }
}

Future<void> main() async {
  WidgetsFlutterBinding.ensureInitialized();

  await SystemChrome.setEnabledSystemUIMode(SystemUiMode.edgeToEdge);
  SystemChrome.setSystemUIOverlayStyle(
    const SystemUiOverlayStyle(
      statusBarColor: Color(0xFF0F172A),
      statusBarIconBrightness: Brightness.light,
      systemNavigationBarColor: Color(0xFF0F172A),
      systemNavigationBarIconBrightness: Brightness.light,
    ),
  );

  bool firebaseReady = false;
  try {
    await Firebase.initializeApp();
    FirebaseMessaging.onBackgroundMessage(firebaseMessagingBackgroundHandler);
    firebaseReady = true;
  } catch (e) {
    debugPrint('[Firebase Init] Gagal inisialisasi Firebase: $e');
  }

  await initLocalNotifications();

  runApp(SmartHatcheryApp(firebaseReady: firebaseReady));
}

class SmartHatcheryApp extends StatelessWidget {
  const SmartHatcheryApp({super.key, this.firebaseReady = false});

  final bool firebaseReady;

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'Smart Hatchery',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        useMaterial3: true,
        brightness: Brightness.dark,
        scaffoldBackgroundColor: const Color(0xFF0F172A),
        colorScheme: ColorScheme.fromSeed(
          seedColor: const Color(0xFFF59E0B),
          brightness: Brightness.dark,
        ),
      ),
      home: HatcheryWebViewScreen(firebaseReady: firebaseReady),
    );
  }
}

class HatcheryWebViewScreen extends StatefulWidget {
  const HatcheryWebViewScreen({super.key, required this.firebaseReady});

  final bool firebaseReady;

  @override
  State<HatcheryWebViewScreen> createState() => _HatcheryWebViewScreenState();
}

class _HatcheryWebViewScreenState extends State<HatcheryWebViewScreen> {
  static const String _notificationBridgeJs = '''
(function(){
  if (window.__flutterNotifBridged) return;
  window.__flutterNotifBridged = true;
  function NativeNotification(title, options) {
    var body = (options && options.body) ? String(options.body) : '';
    var tag = (options && options.tag) ? String(options.tag) : '';
    if (window.FlutterNotifBridge && window.FlutterNotifBridge.postMessage) {
      window.FlutterNotifBridge.postMessage(JSON.stringify({
        title: String(title || 'Smart Hatchery'),
        body: body,
        tag: tag
      }));
    }
  }
  NativeNotification.permission = 'granted';
  NativeNotification.requestPermission = function(cb) {
    if (typeof cb === 'function') cb('granted');
    return Promise.resolve('granted');
  };
  window.Notification = NativeNotification;
})();
''';

  WebViewController? _webController;
  String _serverUrl = kDefaultServerUrl;
  int _loadingProgress = 0;
  bool _hasLoadError = false;
  String _errorMessage = '';
  bool _fcmSubscribed = false;

  @override
  void initState() {
    super.initState();
    _setupNotificationsAndFcm();
    _loadSavedUrlAndInitWebView();
  }

  Future<void> _setupNotificationsAndFcm() async {
    final AndroidFlutterLocalNotificationsPlugin? androidPlugin =
        localNotifications
            .resolvePlatformSpecificImplementation<
              AndroidFlutterLocalNotificationsPlugin
            >();
    await androidPlugin?.requestNotificationsPermission();

    if (!widget.firebaseReady) return;

    try {
      final FirebaseMessaging messaging = FirebaseMessaging.instance;
      await messaging.requestPermission(
        alert: true,
        badge: true,
        sound: true,
      );
      await messaging.setForegroundNotificationPresentationOptions(
        alert: true,
        badge: true,
        sound: true,
      );
      await messaging.subscribeToTopic(kFcmTopicAlerts);
      messaging.onRegistered.listen((_) {
        messaging.subscribeToTopic(kFcmTopicAlerts);
      });
      FirebaseMessaging.onMessage.listen(extractAndShowRemoteMessage);

      if (mounted) {
        setState(() {
          _fcmSubscribed = true;
        });
      }
    } catch (e) {
      debugPrint('[FCM Setup] Gagal subscribe ke topik: $e');
    }
  }

  Future<void> _loadSavedUrlAndInitWebView() async {
    final SharedPreferences prefs = await SharedPreferences.getInstance();
    final String savedUrl =
        prefs.getString(kPrefsServerUrlKey) ?? kDefaultServerUrl;

    final WebViewController controller = WebViewController()
      ..setJavaScriptMode(JavaScriptMode.unrestricted)
      ..setBackgroundColor(const Color(0xFF0F172A))
      ..addJavaScriptChannel(
        'FlutterNotifBridge',
        onMessageReceived: (JavaScriptMessage msg) {
          try {
            final dynamic decoded = jsonDecode(msg.message);
            if (decoded is Map<String, dynamic>) {
              showHatcheryNotification(
                title: decoded['title']?.toString() ?? 'Smart Hatchery',
                body: decoded['body']?.toString() ?? '',
                tag: decoded['tag']?.toString(),
              );
            }
          } catch (_) {
            showHatcheryNotification(
              title: 'Smart Hatchery',
              body: msg.message,
            );
          }
        },
      )
      ..setNavigationDelegate(
        NavigationDelegate(
          onProgress: (int progress) {
            if (mounted) {
              setState(() {
                _loadingProgress = progress;
              });
            }
          },
          onPageStarted: (String url) {
            if (mounted) {
              setState(() {
                _hasLoadError = false;
                _errorMessage = '';
              });
            }
            _injectNotificationBridge();
          },
          onPageFinished: (String url) {
            _injectNotificationBridge();
            if (mounted) {
              setState(() {
                _loadingProgress = 100;
              });
            }
          },
          onWebResourceError: (WebResourceError error) {
            if (error.isForMainFrame ?? true) {
              if (mounted) {
                setState(() {
                  _hasLoadError = true;
                  _errorMessage = error.description;
                });
              }
            }
          },
        ),
      );

    if (!mounted) return;
    setState(() {
      _serverUrl = savedUrl;
      _webController = controller;
    });

    await controller.loadRequest(Uri.parse(savedUrl));
  }

  Future<void> _injectNotificationBridge() async {
    try {
      await _webController?.runJavaScript(_notificationBridgeJs);
    } catch (_) {}
  }

  Future<void> _reloadPage() async {
    setState(() {
      _hasLoadError = false;
      _errorMessage = '';
      _loadingProgress = 0;
    });
    await _webController?.loadRequest(Uri.parse(_serverUrl));
  }

  Future<void> _saveAndLoadUrl(String rawUrl) async {
    String clean = rawUrl.trim();
    if (clean.isEmpty) return;
    if (!clean.startsWith('http://') && !clean.startsWith('https://')) {
      clean = 'https://$clean';
    }
    if (clean.endsWith('/')) {
      clean = clean.substring(0, clean.length - 1);
    }

    final SharedPreferences prefs = await SharedPreferences.getInstance();
    await prefs.setString(kPrefsServerUrlKey, clean);

    if (!mounted) return;
    setState(() {
      _serverUrl = clean;
      _hasLoadError = false;
      _errorMessage = '';
      _loadingProgress = 0;
    });

    await _webController?.loadRequest(Uri.parse(clean));
  }

  void _openQuickSettingsSheet() {
    final TextEditingController textCtrl = TextEditingController(
      text: _serverUrl,
    );
    showModalBottomSheet<void>(
      context: context,
      isScrollControlled: true,
      backgroundColor: const Color(0xFF1E293B),
      shape: const RoundedRectangleBorder(
        borderRadius: BorderRadius.vertical(top: Radius.circular(20)),
      ),
      builder: (BuildContext sheetCtx) {
        return Padding(
          padding: EdgeInsets.only(
            left: 20,
            right: 20,
            top: 20,
            bottom: MediaQuery.viewInsetsOf(sheetCtx).bottom + 24,
          ),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: <Widget>[
              Row(
                children: <Widget>[
                  const Icon(
                    Icons.egg_alt_rounded,
                    color: Color(0xFFF59E0B),
                    size: 24,
                  ),
                  const SizedBox(width: 10),
                  const Expanded(
                    child: Text(
                      'Pengaturan Aplikasi Smart Hatchery',
                      style: TextStyle(
                        fontSize: 16,
                        fontWeight: FontWeight.w700,
                        color: Colors.white,
                      ),
                    ),
                  ),
                  Container(
                    padding: const EdgeInsets.symmetric(
                      horizontal: 10,
                      vertical: 4,
                    ),
                    decoration: BoxDecoration(
                      color: _fcmSubscribed
                          ? const Color(0xFF065F46)
                          : const Color(0xFF78350F),
                      borderRadius: BorderRadius.circular(999),
                    ),
                    child: Text(
                      _fcmSubscribed ? 'FCM Aktif' : 'FCM Lokal',
                      style: const TextStyle(
                        fontSize: 11,
                        fontWeight: FontWeight.w600,
                        color: Colors.white,
                      ),
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 16),
              const Text(
                'Alamat Server VPS',
                style: TextStyle(
                  fontSize: 13,
                  fontWeight: FontWeight.w600,
                  color: Color(0xFFCBD5E1),
                ),
              ),
              const SizedBox(height: 8),
              TextField(
                controller: textCtrl,
                keyboardType: TextInputType.url,
                style: const TextStyle(color: Colors.white, fontSize: 14),
                decoration: InputDecoration(
                  hintText: kDefaultServerUrl,
                  filled: true,
                  fillColor: const Color(0xFF0F172A),
                  contentPadding: const EdgeInsets.symmetric(
                    horizontal: 14,
                    vertical: 12,
                  ),
                  border: OutlineInputBorder(
                    borderRadius: BorderRadius.circular(10),
                    borderSide: const BorderSide(color: Color(0xFF334155)),
                  ),
                ),
              ),
              const SizedBox(height: 10),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                children: <Widget>[
                  ActionChip(
                    label: const Text(
                      'smart.itebaincubatortelur.cc.cd',
                      style: TextStyle(fontSize: 12),
                    ),
                    onPressed: () => textCtrl.text = kDefaultServerUrl,
                  ),
                  ActionChip(
                    label: const Text(
                      'app.itebaincubatortelur.cc.cd',
                      style: TextStyle(fontSize: 12),
                    ),
                    onPressed: () => textCtrl.text = kFallbackServerUrl,
                  ),
                ],
              ),
              const SizedBox(height: 16),
              Row(
                children: <Widget>[
                  Expanded(
                    child: OutlinedButton.icon(
                      onPressed: () {
                        Navigator.pop(sheetCtx);
                        showHatcheryNotification(
                          title: 'Uji Notifikasi Smart Hatchery',
                          body:
                              'Notifikasi Android & langganan topik FCM ($kFcmTopicAlerts) berfungsi normal.',
                          tag: 'local_test',
                        );
                      },
                      icon: const Icon(Icons.notifications_active_outlined),
                      label: const Text('Tes Notif'),
                    ),
                  ),
                  const SizedBox(width: 10),
                  Expanded(
                    child: FilledButton.icon(
                      style: FilledButton.styleFrom(
                        backgroundColor: const Color(0xFFF59E0B),
                        foregroundColor: const Color(0xFF0F172A),
                      ),
                      onPressed: () {
                        final String nextUrl = textCtrl.text;
                        Navigator.pop(sheetCtx);
                        _saveAndLoadUrl(nextUrl);
                      },
                      icon: const Icon(Icons.check_rounded),
                      label: const Text('Simpan & Muat'),
                    ),
                  ),
                ],
              ),
            ],
          ),
        );
      },
    );
  }

  Widget _buildOfflineView() {
    return Container(
      color: const Color(0xFF0F172A),
      padding: const EdgeInsets.all(24),
      alignment: Alignment.center,
      child: ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 380),
        child: Container(
          padding: const EdgeInsets.all(24),
          decoration: BoxDecoration(
            color: const Color(0xFF1E293B),
            borderRadius: BorderRadius.circular(16),
            border: Border.all(color: const Color(0xFF334155)),
          ),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            children: <Widget>[
              const Icon(
                Icons.cloud_off_rounded,
                size: 48,
                color: Color(0xFFF59E0B),
              ),
              const SizedBox(height: 14),
              const Text(
                'Belum Terhubung ke Server',
                textAlign: TextAlign.center,
                style: TextStyle(
                  fontSize: 18,
                  fontWeight: FontWeight.w700,
                  color: Colors.white,
                ),
              ),
              const SizedBox(height: 10),
              Text(
                'Gagal membuka:\n$_serverUrl',
                textAlign: TextAlign.center,
                style: const TextStyle(
                  fontSize: 13,
                  color: Color(0xFFCBD5E1),
                ),
              ),
              if (_errorMessage.isNotEmpty) ...<Widget>[
                const SizedBox(height: 8),
                Text(
                  '($_errorMessage)',
                  textAlign: TextAlign.center,
                  style: const TextStyle(
                    fontSize: 12,
                    color: Color(0xFF94A3B8),
                  ),
                ),
              ],
              const SizedBox(height: 12),
              const Text(
                'Pastikan koneksi internet aktif dan DNS Cloudflare domain sudah berstatus Active.',
                textAlign: TextAlign.center,
                style: TextStyle(fontSize: 12, color: Color(0xFF94A3B8)),
              ),
              const SizedBox(height: 20),
              SizedBox(
                width: double.infinity,
                child: FilledButton.icon(
                  style: FilledButton.styleFrom(
                    backgroundColor: const Color(0xFFF59E0B),
                    foregroundColor: const Color(0xFF0F172A),
                    padding: const EdgeInsets.symmetric(vertical: 12),
                  ),
                  onPressed: _reloadPage,
                  icon: const Icon(Icons.refresh_rounded),
                  label: const Text('Coba Lagi'),
                ),
              ),
              const SizedBox(height: 10),
              SizedBox(
                width: double.infinity,
                child: OutlinedButton.icon(
                  style: OutlinedButton.styleFrom(
                    padding: const EdgeInsets.symmetric(vertical: 12),
                  ),
                  onPressed: _openQuickSettingsSheet,
                  icon: const Icon(Icons.dns_outlined),
                  label: const Text('Ganti Alamat Server'),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    return PopScope(
      canPop: false,
      onPopInvokedWithResult: (bool didPop, Object? result) async {
        if (didPop) return;
        final WebViewController? ctrl = _webController;
        if (ctrl != null && await ctrl.canGoBack()) {
          await ctrl.goBack();
        } else {
          await SystemNavigator.pop();
        }
      },
      child: Scaffold(
        backgroundColor: const Color(0xFF0F172A),
        body: SafeArea(
          child: Stack(
            children: <Widget>[
              if (_webController != null && !_hasLoadError)
                WebViewWidget(controller: _webController!)
              else if (_hasLoadError)
                _buildOfflineView()
              else
                const Center(
                  child: CircularProgressIndicator(color: Color(0xFFF59E0B)),
                ),

              if (_loadingProgress > 0 && _loadingProgress < 100 && !_hasLoadError)
                Positioned(
                  top: 0,
                  left: 0,
                  right: 0,
                  child: LinearProgressIndicator(
                    value: _loadingProgress / 100.0,
                    minHeight: 3,
                    backgroundColor: Colors.transparent,
                    color: const Color(0xFFF59E0B),
                  ),
                ),

              // Tab tipis di tepi kanan tengah untuk ganti URL server / reload / tes notif
              // tanpa menutupi header atas maupun 5 menu navigasi bawah SvelteKit.
              Positioned(
                right: 0,
                top: MediaQuery.sizeOf(context).height * 0.42,
                child: Material(
                  color: const Color(0xCC1E293B),
                  borderRadius: const BorderRadius.horizontal(
                    left: Radius.circular(12),
                  ),
                  child: InkWell(
                    borderRadius: const BorderRadius.horizontal(
                      left: Radius.circular(12),
                    ),
                    onTap: _openQuickSettingsSheet,
                    child: const Padding(
                      padding: EdgeInsets.symmetric(
                        horizontal: 6,
                        vertical: 10,
                      ),
                      child: Icon(
                        Icons.tune_rounded,
                        size: 18,
                        color: Color(0xFFF59E0B),
                      ),
                    ),
                  ),
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}
