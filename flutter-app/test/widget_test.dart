import 'package:flutter_test/flutter_test.dart';
import 'package:smarthatchery/main.dart';

void main() {
  testWidgets('SmartHatcheryApp smoke test', (WidgetTester tester) async {
    expect(kDefaultServerUrl, 'https://smart.itebaincubatortelur.cc.cd');
    expect(kFcmTopicAlerts, 'incubator_alerts');
  });
}
